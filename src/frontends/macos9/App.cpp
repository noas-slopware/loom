#include "App.h"

#include "Bookmarks.h"
#include "Transfer.h"

#include "Browser.h"
#include "Devices.h"
#include "Dialog.h"
#include "Focus.h"
#include "FormRows.h"
#include "Info.h"
#include "Library.h"
#include "Muse.h"
#include "Player.h"
#include "Preferences.h"
#include "Queue.h"
#include "RadioNotice.h"
#include "Sheets.h"
#include "Text.h"
#include "YearOnRecord.h"
#include "Zones.h"

#include "base/Log.h"
#include "daemon2/Ipc.h"
#include "base/Loop.h"
#include "base/Paths.h"
#include "base/System.h"
#include "base/os9/Syscalls.h"
#include "base/os9/Tls.h"

#include <algorithm>
#include <cstdio>
#include <format>

#ifdef LOOM_TEST
// Test builds: a profile of its own and no writes, before anything starts; then what is to be tried.
void loomTestPrepare();
void loomTestStarted(loom::macos9::App &app);
#endif

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

App *g_app;

// The room for pictures: a quarter of what is free now, and no more than a screenful needs a few times over.
size_t pictureRoom() { return size_t(std::clamp<long>(FreeMem() / 4, 2 << 20, 32 << 20)); }

// Files and folders dropped on Loom's icon.
pascal OSErr openFiles(const AppleEvent *e, AppleEvent *, long)
{
    AEDescList list;
    if (const OSErr err = AEGetParamDesc(e, keyDirectObject, typeAEList, &list); err != noErr)
        return err;
    long n = 0;
    AECountItems(&list, &n);
    std::vector<std::string> paths;
    for (long i = 1; i <= n; ++i) {
        AEKeyword key;
        DescType type;
        FSSpec spec;
        FSRef ref;
        Size size;
        if (AEGetNthPtr(&list, i, typeFSS, &key, &type, &spec, sizeof spec, &size) == noErr && FSpMakeFSRef(&spec, &ref) == noErr)
            if (std::string path = base::os9::pathOf(ref); !path.empty())
                paths.push_back(std::move(path));
    }
    AEDisposeDesc(&list);
    base::Loop::instance().invokeLater([paths] { importMusic(paths); }, App::get().life());
    return noErr;
}

// A link another application hands over: roon:// ones, once the Internet control panel names Loom Legacy for them.
pascal OSErr getUrl(const AppleEvent *e, AppleEvent *, long)
{
    char url[2048];
    DescType type;
    Size size;
    if (const OSErr err = AEGetParamPtr(e, keyDirectObject, typeChar, &type, url, sizeof url, &size))
        return err;
    base::Loop::instance().invokeLater([link = std::string(url, size_t(std::min<Size>(size, sizeof url)))] { App::get().openLink(link); }, App::get().life());
    return noErr;
}

pascal OSErr appleEvent(const AppleEvent *e, AppleEvent *, long)
{
    AEEventID id = 0;
    DescType type;
    Size size;
    AEGetAttributePtr(e, keyEventIDAttr, typeType, &type, &id, sizeof id, &size);
    if (id == kAEQuitApplication)
        base::Loop::instance().quit();
    else if ((id == kAEOpenApplication || id == kAEReopenApplication) && !Window::front())
        App::get().browser()->bring();
    return noErr;
}

} // namespace

App::App() : prefs(base::paths::stateDir() + "/Mac OS.conf"), backend(base::paths::configFile()), images(pictureRoom())
{
    g_app = this;
    RegisterAppearanceClient();
    static const AEEventHandlerUPP handler = NewAEEventHandlerUPP(appleEvent);
    for (const AEEventID id : {AEEventID(kAEOpenApplication), AEEventID(kAEReopenApplication), AEEventID(kAEQuitApplication)})
        AEInstallEventHandler(kCoreEventClass, id, handler, 0, false);
    AEInstallEventHandler(kCoreEventClass, kAEOpenDocuments, NewAEEventHandlerUPP(openFiles), 0, false);
    AEInstallEventHandler('GURL', 'GURL', NewAEEventHandlerUPP(getUrl), 0, false);
    filesDropped = [this](std::vector<std::string> paths) { base::Loop::instance().invokeLater([paths = std::move(paths)] { importMusic(paths); }, life()); };
    setMenuBar(menus());
    m_radio = std::make_unique<RadioNotice>();
    backend.state.message.connect(m_life, [this](const std::string &text) {
        if (text == "HQPlayer added!")
            ask(text, "To configure your HQPlayer zone, open Audio in Preferences.", {{"OK"}, {"Audio…", [] { preferences("Audio"); }}});
        else if (text.starts_with("No Audio device selected!"))
            ask("No Audio device selected!", "Choose an output in the Zones window, then try again.", {{"Zones", [this] { showZones(); }}, {"Cancel"}});
        else if (const std::string_view loading = "Null Tracks: "; text.starts_with(loading))
            ask(text.substr(loading.size()), "", {{"OK"}});
        else
            message(text);
    });
    backend.state.folderResolved.connect(m_life, [this](const std::string &location, const std::string &path) { open("folder", Json{{"location", location}, {"path", path}}); });
    backend.state.playlistDeleted.connect(m_life, [this](const std::string &oid) {
        for (const auto &b : m_browsers)
            if (b->page() == "playlist" && jstr(b->args(), "oid") == oid)
                b->go("playlists");
    });
    backend.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (m_sayVolume && names.contains("zones"))
            sayVolume();
        if (names.contains("playFeedback"))
            message(jstr(backend.prop("playFeedback"), "text"));
        sheetsChanged(names);
        bookmarksChanged(names);
        transferChanged(names);
        if (names.contains("alerts"))
            toasts();
        if (names.contains("onboarding"))
            onboardingChanged();
        if (names.contains("coreVersionMismatch"))
            if (const bool is = base::jbool(backend.prop("coreVersionMismatch"), "active"); is != std::exchange(m_mismatch, is) && is)
                versionMismatch();
        if (names.contains("coreMessages"))
            hero();
        // Roon's dialogs for playlist folders stay open with these; the names are asked for one at a time here.
        if (const Json &r = backend.prop("callResult"); names.contains("callResult") && !base::jbool(r, "ok") && jstr(r, "call").find("laylistFolder") != std::string::npos && !jstr(r, "text").empty())
            ask(jstr(r, "text"), "", {{"OK"}});
        if (const Json &r = backend.prop("callResult"); names.contains("callResult") && (jstr(r, "call") == "albumCopyEdits" || jstr(r, "call") == "trackPlayCount") && !jstr(r, "text").empty())
            ask(jstr(r, "text"), "", {{"OK"}}, !base::jbool(r, "ok"));
        if (const Json &r = backend.prop("callResult"); names.contains("callResult") && base::jbool(r, "ok") && jstr(r, "call") == "versionsGroup" && !jstr(r, "albumKey").empty())
            openVersions(jstr(r, "albumKey"));
        if (names.contains("shareLinkOpen"))
            shareLink(backend.prop("shareLinkOpen"));
    });
}

void App::openLink(const std::string &url)
{
    m_link.clear();
    backend.call("openShareLink", Json{{"url", base::trimmed(url)}});
}

// Where a share link leads, once the Server has told.
void App::shareLink(const Json &l)
{
    if (l.empty() || base::jbool(l, "loading") || jstr(l, "url") == std::exchange(m_link, jstr(l, "url")))
        return;
    const std::string album = jstr(l, "albumKey"), artist = jstr(l, "artistKey");
    const Json &e = jget(l, "error");
    if (!album.empty())
        open("album", Json{{"key", album}, {"track", jstr(l, "trackKey")}});
    else if (!artist.empty())
        open("artist", Json{{"key", artist}});
    if (!jstr(e, "title").empty() || (album.empty() && artist.empty()))   // the page can be there and still not play here
        ask(jstr(e, "title").empty() ? "Loom Legacy can’t open this link." : jstr(e, "title"), jstr(e, "text"), {{"OK"}});
}

App::~App()
{
    m_life.reset();
    m_radio.reset();
    m_dialogs.clear();
    m_others.clear();
    m_infos.clear();
    m_nowPlaying.reset();
    m_muse.reset();
    m_zones.reset();
    m_queue.reset();
    m_player.reset();
    m_browsers.clear();
    g_app = nullptr;
}

App &App::get() { return *g_app; }

void App::run()
{
    base::Loop &loop = base::Loop::instance();
    loop.setEventHandler([this](const EventRecord &e) { handle(e); });
    restore();
    backend.start();
#ifdef LOOM_TEST
    loomTestStarted(*this);
#endif
    loop.run();
    loop.setEventHandler({});
    keepPlaces();
    backend.stop();
}

// ---- events

void App::handle(const EventRecord &e)
{
    switch (e.what) {
    case mouseDown:
        clicked(e);
        break;
    case keyDown:
    case autoKey: {
        if (e.modifiers & cmdKey) {
            if (char(e.message & charCodeMask) == '.' && !m_dialogs.empty())
                m_dialogs.back()->cancel();
            else if (e.what == keyDown)
                menuKey(e);
            break;
        }
        Window *w = Window::front();
        if (w && w->handle(e))
            break;
        if (char(e.message & charCodeMask) == ' ' && e.what == keyDown)
            playPause();
        break;
    }
    case updateEvt:
    case activateEvt:
        if (Window *w = Window::of(reinterpret_cast<WindowRef>(e.message)))
            w->handle(e);
        break;
    case osEvt:
        if ((UInt32(e.message) >> 24) == suspendResumeMessage) {
            m_behind = !(e.message & resumeFlag);
            m_behind ? HideFloatingWindows() : ShowFloatingWindows();
            if (!m_behind && std::exchange(m_calling, false))
                NMRemove(&m_call);
            if (!m_behind)
                message(std::exchange(m_missed, {}));
        }
        break;
    case kHighLevelEvent:
        AEProcessAppleEvent(&e);
        break;
    default:
        break;
    }
    if (e.what == mouseDown || e.what == keyDown || e.what == activateEvt)
        if (Window *w = Window::front(); w && m_dialogs.empty())
            item.about(w->chosen());
}

// Loom's icon blinks in the corner of the menu bar until the user comes to it.
void App::callUser()
{
    if (!m_behind || m_calling)
        return;
    static Handle icon = nullptr;
    if (!icon)
        GetIconSuite(&icon, 128, kSelectorAllSmallData);
    m_call = {};
    m_call.qType = nmType;
    m_call.nmMark = 1;
    m_call.nmIcon = icon;
    m_calling = NMInstall(&m_call) == noErr;
}

// Straight from the menus, so the list is never behind them.
void App::shortcuts()
{
    Json rows = Json::array();
    const std::function<void(const Entries &)> add = [&](const Entries &entries) {
        for (const Entry &e : entries) {
            const char *glyph = e.glyph == kMenuLeftArrowGlyph ? "Left Arrow" : e.glyph == kMenuRightArrowGlyph ? "Right Arrow" : e.glyph == kMenuUpArrowGlyph ? "Up Arrow" : e.glyph == kMenuDownArrowGlyph ? "Down Arrow" : nullptr;
            if (e.key || glyph)
                rows.push_back(Json{{"what", e.text}, {"keys", std::string("Command-") + (e.modifiers & kMenuOptionModifier ? "Option-" : "") + (e.modifiers & kMenuShiftModifier ? "Shift-" : "") + (glyph ? std::string(glyph) : std::string(1, e.key))}});
            add(e.sub);
        }
    };
    for (const Entries &m : {fileMenu(), editMenu(), viewMenu(), goMenu(), item.entries(), controlsMenu(), zoneMenu(), windowMenu()})
        add(m);
    for (const auto &[what, keys] : {std::pair{"Play or pause", "Space"}, {"Open what is selected", "Return"}, {"Open it in a new window", "Command-Return"}, {"Find by name", "Type its first letters"}})
        rows.push_back(Json{{"what", what}, {"keys", keys}});
    const ListDialog l = listDialog("Keyboard Shortcuts", 420, 300, {{"Command", 200, [](const Json &r) { return jstr(r, "what"); }}, {"Keys", 170, [](const Json &r) { return jstr(r, "keys"); }}}, false);
    l.note->show(false);
    l.dialog->arrange = [t = l.table](Rect r) { t->place(r); };
    l.table->rows.setList(rows);
    l.dialog->button("Done", {});
    l.dialog->layout();
}

void App::clicked(const EventRecord &e)
{
    WindowRef ref = nullptr;
    const short part = FindWindow(e.where, &ref);
    if (part == inMenuBar) {
        clickMenuBar(e.where);
        return;
    }
    Window *w = Window::of(ref);
    if (!w)
        return;
    if (!m_dialogs.empty() && w != m_dialogs.back().get()) {   // the dialog wants its answer first
        SysBeep(1);
        return;
    }
    switch (part) {
    case inContent:
        // The first click in a window behind only brings it to the front.
        if (w != Window::front() && !w->floats())
            SelectWindow(ref);
        else
            w->handle(e);
        break;
    case inDrag: w->drag(e.where); break;
    case inGrow: w->grow(e.where); break;
    case inZoomIn:
    case inZoomOut: w->zoom(e.where, part); break;
    case inGoAway:
        if (TrackGoAway(ref, e.where) && w->closing())
            close(w);
        break;
    default: break;
    }
}

// ---- windows

namespace {

std::string placeText(const Window *w)
{
    Rect r;
    GetWindowBounds(w->ref(), kWindowContentRgn, &r);
    return std::format("{} {} {} {}", r.left, r.top, widthOf(r), heightOf(r));
}

Rect placeFrom(const std::string &text, const Rect &otherwise)
{
    int x, y, w, h;
    return std::sscanf(text.c_str(), "%d %d %d %d", &x, &y, &w, &h) == 4 ? box(x, y, w, h) : otherwise;
}

} // namespace

Rect App::place(const std::string &name, const Rect &otherwise) const { return placeFrom(prefs.stringValue("windows/" + name), otherwise); }

void App::keepPlace(const Window *w)
{
    const char *name = w == m_player.get() ? "player" : w == m_queue.get() ? "queue" : w == m_zones.get() ? "zones" : w == m_nowPlaying.get() ? "nowPlaying" : w == m_muse.get() ? "muse" : nullptr;
    for (const auto &[which, i] : m_infos)
        if (i.get() == w)
            name = which.c_str();
    if (name)
        prefs.setValue(std::string("windows/") + name, placeText(w));
}

// What is open, for the next launch.
void App::keepPlaces()
{
    std::string open;
    for (const auto &[which, i] : m_infos)
        keepPlace(i.get());
    for (const Window *w : {static_cast<Window *>(m_player.get()), static_cast<Window *>(m_queue.get()), static_cast<Window *>(m_zones.get()), static_cast<Window *>(m_nowPlaying.get()), static_cast<Window *>(m_muse.get())})
        if (w) {
            keepPlace(w);
            open += w == m_player.get() ? "player " : w == m_queue.get() ? "queue " : w == m_zones.get() ? "zones " : w == m_muse.get() ? "muse " : "now ";
        }
    prefs.setValue("windows/open", open);
    Json browsers = Json::array();
    for (WindowRef r = GetFrontWindowOfClass(kDocumentWindowClass, false); r; r = GetNextWindowOfClass(r, kDocumentWindowClass, false))
        if (const auto *b = dynamic_cast<Browser *>(Window::of(r))) {
            browsers.push_back(b->saved());
            browsers.back()["place"] = placeText(b);
        }
    prefs.setValue("windows/browsers", browsers.dump());
    prefs.sync();
}

void App::restore()
{
    const Json browsers = Json::parse(prefs.stringValue("windows/browsers"), nullptr, false);
    if (browsers.is_array())
        for (size_t i = browsers.size(); i-- > 0;) {   // the front one last
            m_browsers.push_back(std::make_unique<Browser>(placeFrom(jstr(browsers[i], "place"), box(12, 44, 760, 540))));
            m_browsers.back()->restore(browsers[i]);
            m_browsers.back()->bring();
        }
    if (m_browsers.empty()) {
        browser()->go("albums");
        browser()->bring();
    }
    Browser *front = browser();
    const std::string open = prefs.stringValue("windows/open", "player");
    if (open.find("queue") != std::string::npos)
        showQueue();
    if (open.find("zones") != std::string::npos)
        showZones();
    if (open.find("muse ") != std::string::npos)
        showMuse();
    if (open.find("now ") != std::string::npos)
        showNowPlaying();
    if (open.find("player") != std::string::npos)
        showPlayer();
    front->bring();
}

Browser *App::newBrowser()
{
    const int n = int(m_browsers.size()) * 18;
    m_browsers.push_back(std::make_unique<Browser>(box(12 + n, 44 + n, 760, 540)));
    return m_browsers.back().get();
}

Browser *App::browser()
{
    // From the front to the back.
    for (WindowRef r = GetFrontWindowOfClass(kDocumentWindowClass, false); r; r = GetNextWindowOfClass(r, kDocumentWindowClass, false))
        if (auto *b = dynamic_cast<Browser *>(Window::of(r)))
            return b;
    return m_browsers.empty() ? newBrowser() : m_browsers.front().get();
}

void App::open(const std::string &page, const Json &args, bool newWindow)
{
    Browser *b = newWindow ? newBrowser() : browser();
    b->go(page, args);
    b->bring();
}

void App::showPlayer()
{
    if (!m_player)
    {
        const Rect r = place("player", box(200, 420, 0, 0));
        m_player = std::make_unique<PlayerWindow>(Point{r.top, r.left});
    }
    m_player->bring();
}

void App::showQueue()
{
    if (!m_queue)
        m_queue = std::make_unique<QueueWindow>(place("queue", box(120, 80, 440, 340)));
    m_queue->bring();
}

void App::showZones()
{
    if (!m_zones)
        m_zones = std::make_unique<ZonesWindow>(place("zones", box(70, 110, 540, 280)));
    m_zones->bring();
}

void App::showNowPlaying()
{
    if (!m_nowPlaying)
        m_nowPlaying = std::make_unique<NowPlayingWindow>(place("nowPlaying", box(60, 70, 720, 460)));
    m_nowPlaying->bring();
}

void App::showMuse()
{
    if (!m_muse)
        m_muse = std::make_unique<MuseWindow>(place("muse", box(14, 60, 612, 380)));
    m_muse->bring();
}

// What Roon says for a moment goes to the status line, each once.
void App::toasts()
{
    for (const Json &t : daemon2::asArray(jget(backend.prop("alerts"), "toasts")))
        if (const std::string id = jget(t, "id").is_string() ? jstr(t, "id") : jget(t, "id").dump(); m_toasted.insert(id).second && !jstr(t, "text").empty()) {
            message(jstr(t, "text"));
            if (const std::string kind = jstr(t, "kind"); kind.starts_with("playlist_sync") || kind.find("limit") != std::string::npos)
                ask(jstr(t, "text"), jstr(t, "detail"), {{"OK"}});   // Roon keeps these until they are clicked
            if (m_behind)
                m_missed = jstr(t, "text");   // again when the user is back
            callUser();
        }
}

void App::showInfo(const std::string &which)
{
    auto &w = m_infos[which];
    if (!w) {
        const Rect at = place(which, box(140, 100, 420, 300));
        if (which == "signalPath")
            w = std::make_unique<BlockWindow>("Signal Path", at, std::set<std::string>{"signalPath"}, signalPathBlocks, "Nothing is playing.");
        else if (which == "activity")
            w = std::make_unique<BlockWindow>("Activity", at, std::set<std::string>{"alerts", "exports", "updates", "backups"}, activityBlocks, "Nothing needs your attention.");
        else if (which == "year")
            w = std::make_unique<YearWindow>(place(which, box(60, 60, 540, 380)));
        else {
            auto messages = std::make_unique<BlockWindow>("Messages", at, std::set<std::string>{"coreMessages"}, messageBlocks, "No messages.");
            messages->closed = [] { Backend::get().call("messagesSeen"); };   // new until they have been looked at
            w = std::move(messages);
        }
    }
    w->bring();
}

// Roon's large message: shown once, and gone for good after either answer.
void App::hero()
{
    const Json &m = base::jget(backend.prop("coreMessages"), "hero"), &h = base::jget(m, "hero");
    const std::string oid = jstr(m, "oid"), url = jstr(h, "actionUrl"), label = jstr(h, "actionLabel");
    if (oid.empty() || oid == m_hero)
        return;
    m_hero = oid;
    callUser();
    backend.call("messageSeen", Json{{"oid", oid}});
    const auto gone = [oid] { Backend::get().call("messageDismiss", Json{{"oid", oid}}); };
    std::vector<Answer> answers;
    if (!url.empty())
        answers.push_back({label.empty() ? "Open" : label, [=] {
                               openInBrowser(url);
                               Backend::get().call("messageEngaged", Json{{"oid", oid}});
                               gone();
                           }});
    answers.push_back({"Close", gone});
    ask(jstr(h, "title"), jstr(h, "body"), std::move(answers), false);
}

void App::show(std::unique_ptr<Dialog> d)
{
    m_dialogs.push_back(std::move(d));
    m_dialogs.back()->bring();
}

void App::show(std::unique_ptr<Window> w)
{
    m_others.push_back(std::move(w));
    m_others.back()->bring();
}

void App::close(Window *w)
{
    keepPlace(w);
    // Not while one of its own controls is still at work.
    HideWindow(w->ref());
    base::Loop::instance().invokeLater([this, w] {
        if (m_player.get() == w)
            m_player.reset();
        else if (m_queue.get() == w)
            m_queue.reset();
        else if (m_zones.get() == w)
            m_zones.reset();
        else if (m_nowPlaying.get() == w)
            m_nowPlaying.reset();
        else if (m_muse.get() == w)
            m_muse.reset();
        std::erase_if(m_infos, [w](const auto &i) { return i.second.get() == w; });
        std::erase_if(m_browsers, [w](const auto &b) { return b.get() == w; });
        std::erase_if(m_dialogs, [w](const auto &d) { return d.get() == w; });
        std::erase_if(m_others, [w](const auto &o) { return o.get() == w; });
    }, m_life.guard());
}

void App::message(const std::string &text)
{
    if (!text.empty() && !m_browsers.empty())
        browser()->say(text);
}

// ---- playing

void App::playPause() { backend.call("playpause"); }

// After a key: how loud it is now, in the status line.
void App::sayVolume()
{
    m_sayVolume = false;
    std::vector<std::string> levels;
    if (const Json z = zone(), outputs = jget(z, "outputs"); outputs.is_array())
        for (const Json &o : outputs)
            if (jbool(o, "hasVolume"))
                levels.push_back(jbool(o, "muted") ? "Muted" : base::formatDouble(base::jdouble(o, "volume")) + (jstr(o, "volumeType") == "db" ? " dB" : ""));
    if (!levels.empty())
        message("Volume: " + base::join(levels, ", "));
}

void App::volumeStep(bool up)
{
    m_sayVolume = true;
    if (const Json z = zone(), outputs = jget(z, "outputs"); outputs.is_array())
        for (const Json &o : outputs) {
            if (!jbool(o, "hasVolume") && jstr(o, "controlType") != "Incremental")
                continue;
            const bool soft = up && base::jdouble(o, "volume") < base::jdouble(o, "softLimit") && base::jdouble(o, "softLimit") < base::jdouble(o, "max");
            backend.call("volumeStep", Json{{"output", jstr(o, "id")}, {"dir", up ? "up" : "down"}, {"limit", soft ? "softlimit" : "hardlimit"}});
        }
}

void App::mute()
{
    m_sayVolume = true;
    bool all = true;
    if (const Json z = zone(), outputs = jget(z, "outputs"); outputs.is_array())
        for (const Json &o : outputs)
            all = all && jbool(o, "muted");
    backend.call("muteAll", Json{{"on", !all}});
}

// ---- menus

Entry App::command(const std::string &text, Command c, char key, UInt8 modifiers, short glyph)
{
    Window *w = Window::front();
    return {.text = text, .run = [c] {
                if (Window *front = Window::front())
                    front->runCommand(c);
            }, .enabled = w && w->canRun(c), .key = key, .modifiers = modifiers, .glyph = glyph};
}

static void about()
{
    auto d = std::make_unique<Dialog>("About Loom Legacy", 320, 150);
    Dialog *raw = d.get();
    auto *name = raw->add<Label>(kThemeSystemFont, teCenter);
    auto *more = raw->add<Paragraph>("A remote for Roon. Not made by Roon Labs, nor with their help.\nFree software under the GPL, version 3 or later.");
    name->set(std::string("Loom Legacy ") + LOOM_VERSION);
    raw->button("OK", {});
    raw->arrange = [=](Rect r) {
        name->place(rect(r.left, r.top + 4, r.right, r.top + 22));
        more->place(box(r.left, r.top + 32, widthOf(r), more->fit(widthOf(r))));
    };
    App::get().show(std::move(d));
}

std::vector<MenuTitle> App::menus()
{
    std::vector<MenuTitle> all = {{"", [] { return Entries{{"About Loom Legacy…", [] { about(); }}}; }},
            {"File", [this] { return fileMenu(); }},
            {"Edit", [this] { return editMenu(); }},
            {"View", [this] { return viewMenu(); }},
            {"Go", [this] { return goMenu(); }},
            {"Item", [this] { return item.entries(); }},
            {"Controls", [this] { return controlsMenu(); }},
            {"Zone", [this] { return zoneMenu(); }},
            {"Window", [this] { return windowMenu(); }},
            {"Help", [this] { return Entries{{.text = "Keyboard Shortcuts…", .run = [this] { shortcuts(); }}}; }}};
    // While a dialog is open only the Edit menu is of use.
    for (MenuTitle &t : all)
        if (t.title != "Edit")
            t.entries = [this, entries = std::move(t.entries)] {
                Entries e = entries();
                if (!m_dialogs.empty())
                    for (Entry &x : e)
                        x.enabled = false;
                return e;
            };
    return all;
}

Entries App::fileMenu()
{
    // What the Item menu has for the selection.
    const auto of = [this](const char *text, const char *as, char key) {
        Entry e{.text = as, .run = {}, .enabled = false};
        for (Entry &x : item.entries())
            if (x.text == text)
                e = x, e.text = as;
        if (key && item.pending()) {
            e.enabled = true;
            e.run = [this, text = std::string(text)] { item.whenReady(text); };
        }
        e.key = key;
        return e;
    };
    const auto smart = [this](const char *page) { return [this, page] {
        open(page, Json::object());
        focusDialog(page);
    }; };
    Entries who;
    for (const Json &p : daemon2::asArray(backend.prop("profiles")))
        who.push_back({.text = jstr(p, "name"), .run = [this, id = jstr(p, "id")] { backend.call("profile", Json{{"id", id}}); }, .checked = jget(p, "id") == backend.prop("profileId")});
    who.push_back(line());
    who.push_back({.text = "Manage Profiles…", .run = [] { preferences("Profiles"); }});
    return {{.text = "New Playlist…", .run = [] { newPlaylist(); }, .key = 'N'},
            {.text = "New Smart Playlist", .run = {}, .sub = {{.text = "Of Tracks…", .run = smart("tracks")}, {.text = "Of Albums…", .run = smart("albums")}}},
            {.text = "New Browser Window", .run = [this] {
                 Browser *b = newBrowser();
                 b->go("albums");
                 b->bring();
             }, .key = 'N', .modifiers = kMenuOptionModifier},
            command("Open", Command::Open, 'O'),
            command("Open in New Window", Command::OpenNew, 'O', kMenuShiftModifier),
            {.text = "Close", .run = [this] {
                 if (Window *w = Window::front(); w && w->closing())
                     close(w);
             }, .enabled = Window::front() != nullptr, .key = 'W'},
            line(),
            of("Edit…", "Edit…", 'I'),
            of("Share…", "Share…", 0),
            of("Export…", "Export…", 0),
            line(),
            {.text = "Import Music…", .run = [] { chooseMusic(false); }, .key = 'I', .modifiers = kMenuShiftModifier},
            {.text = "Import Folder…", .run = [] { chooseMusic(true); }},
            line(),
            {.text = "Open Share Link…", .run = [this] { askText("Open Share Link", "Link:", "", "Open", [this](const std::string &l) { openLink(l); }); }},
            {.text = "Profile", .run = {}, .sub = who},
            {.text = "Choose Roon Server…", .run = [] { chooseServer(); }},
            line(),
            {.text = "Quit", .run = [] { base::Loop::instance().quit(); }, .key = 'Q'}};
}

Entries App::editMenu()
{
    const bool playUndo = jbool(backend.prop("playFeedback"), "undo") && jbool(zone(), "canUndo");
    Entry undo = command("Undo", Command::Undo, 'Z');
    if (!undo.enabled && playUndo) {
        undo.enabled = true;
        undo.run = [this] { backend.call("undo", Json{{"zone", jstr(zone(), "id")}}); };
    }
    return {undo,
            line(),
            command("Cut", Command::Cut, 'X'),
            command("Copy", Command::Copy, 'C'),
            command("Paste", Command::Paste, 'V'),
            command("Clear", Command::Clear),
            command("Select All", Command::SelectAll, 'A'),
            command("Select None", Command::SelectNone, 'A', kMenuShiftModifier),
            line(),
            command("Find…", Command::Find, 'F'),
            command("Filter This Page", Command::Filter, 'F', kMenuShiftModifier),
            line(),
            {.text = "Preferences…", .run = [] { preferences(); }, .enabled = m_dialogs.empty(), .key = ';'}};
}

Entries App::viewMenu()
{
    auto *b = dynamic_cast<Browser *>(Window::front());
    Entries sorts = b ? b->sortEntries() : Entries();
    const bool any = !sorts.empty();
    const bool classical = backend.prop("composersClassicalOnly") == Json(true);
    return {{.text = "as Icons", .run = [b] { b->run(Command::AsIcons); }, .enabled = b && b->can(Command::AsIcons), .checked = b && b->icons()},
            {.text = "as List", .run = [b] { b->run(Command::AsList); }, .enabled = b && b->can(Command::AsList), .checked = b && b->can(Command::AsList) && !b->icons()},
            line(),
            {.text = "Sort By", .run = {}, .enabled = any, .sub = std::move(sorts)},
            command("Columns…", Command::Columns),
            {.text = "Show Only Favorites", .run = [b] { b->run(Command::Favorites); }, .enabled = b && b->can(Command::Favorites), .checked = b && b->favorites()},
            {.text = "Show Only Classical Composers", .run = [classical] { Backend::get().call("setSetting", Json{{"key", "composersClassicalOnly"}, {"value", !classical}}); }, .enabled = b && b->library() == "composers", .checked = b && b->library() == "composers" && classical},
            {.text = "Show Only Classical Compositions", .run = [on = jbool(viewOf("works"), "classical")] { changeView("works", "classical", !on); }, .enabled = b && b->library() == "works", .checked = b && b->library() == "works" && jbool(viewOf("works"), "classical")},
            command("Focus…", Command::Focus, 'J'),
            command("Filter by Column…", Command::FilterColumns),
            line(),
            command(b && !b->showsSources() ? "Show Source List" : "Hide Source List", Command::SourceList),
            command("Refresh", Command::Refresh, 'R')};
}

Entries App::goMenu()
{
    Entries out = {command("Back", Command::Back, '['), command("Forward", Command::Forward, ']'), line(),
                   {.text = "Now Playing", .run = [this] { showNowPlaying(); }, .key = 'L'}, line()};
    if (yearOnRecordOffered())
        out.insert(out.end() - 1, {.text = "Your Year On Record", .run = [this] { showInfo("year"); }});
    out.insert(out.end() - 1, {.text = "Add Bookmark…", .run = addBookmark, .enabled = jbool(backend.prop("bookmarks"), "supported") && !m_browsers.empty(), .key = 'D'});
    out.insert(out.end() - 1, {.text = "Bookmarks", .run = {}, .sub = bookmarksMenu()});
    if (!m_browsers.empty())
        for (const Source &s : browser()->sources()) {
            if (s.id.empty() || s.id.starts_with("playlist:"))
                continue;
            if (s.id == "albums" || s.id == "playlists")
                out.push_back(line());
            out.push_back({.text = s.title, .run = [this, id = s.id, args = s.args] { open(id, args); }, .checked = browser()->page() == s.id});
        }
    return out;
}

Entries App::controlsMenu()
{
    const Json z = zone();
    const bool some = !z.empty(), plays = jstr(z, "state") == "playing";
    const std::string id = jstr(z, "id"), loop = jstr(z, "loop");
    const auto to = [this](const char *method) { return [this, method] { backend.call(method); }; };
    const auto repeat = [&](const char *text, const char *mode) {
        return Entry{.text = text, .run = [this, mode] { backend.call("loop", Json{{"mode", mode}}); }, .checked = loop == mode};
    };
    const bool skips = !jbool(z, "canNext") && jbool(z, "canSkip");   // a stream that has no next track
    Entries all;
    if (auto *b = dynamic_cast<Browser *>(Window::front()); b && !b->library().empty())
        for (const auto &[how, text] : {std::pair{"now", "Play Now"}, {"shuffle", "Shuffle"}, {"next", "Add Next"}, {"queue", "Queue"}, {"radio", "Start Radio"}})
            if (b->library() != "albums" || std::string(how) != "radio")
                all.push_back({.text = text, .run = [page = b->library(), how = std::string(how)] { playView(page, how); }});
    const bool shuffle = jbool(z, "shuffle"), radio = jbool(backend.prop("radioInfo"), "auto");
    // The track that plays.
    const Json &info = backend.prop("nowPlayingInfo");
    const std::string track = jstr(info, "oid");
    const bool liked = jbool(info, "favorite"), banned = jbool(info, "banned");
    const auto mark = [this, track](const char *what) { return [this, track, what] { backend.call("itemAction", Json{{"kind", "track"}, {"oid", track}, {"action", what}, {"args", Json::object()}}); }; };
    Entries out = {{.text = plays ? "Pause" : "Play", .run = [this] { playPause(); }, .enabled = some},
            {.text = "Stop", .run = to("stop"), .enabled = some, .key = '.'},
            {.text = skips ? "Skip" : "Next", .run = to(skips ? "skip" : "next"), .enabled = jbool(z, "canNext") || skips, .key = char(kRightArrowCharCode), .glyph = kMenuRightArrowGlyph},
            {.text = "Previous", .run = to("previous"), .enabled = jbool(z, "canPrevious"), .key = char(kLeftArrowCharCode), .glyph = kMenuLeftArrowGlyph},
            line(),
            {.text = "Volume Up", .run = [this] { volumeStep(true); }, .enabled = some, .key = char(kUpArrowCharCode), .glyph = kMenuUpArrowGlyph},
            {.text = "Volume Down", .run = [this] { volumeStep(false); }, .enabled = some, .key = char(kDownArrowCharCode), .glyph = kMenuDownArrowGlyph},
            {.text = "Mute", .run = [this] { mute(); }, .enabled = some, .key = char(kDownArrowCharCode), .modifiers = kMenuOptionModifier, .glyph = kMenuDownArrowGlyph},
            line(),
            {.text = "Play Everything in View", .run = {}, .enabled = !all.empty(), .sub = all},
            line(),
            {.text = "Shuffle", .run = [this, shuffle] { backend.call("shuffle", Json{{"on", !shuffle}}); }, .enabled = some, .checked = shuffle},
            {.text = "Repeat", .run = {}, .enabled = some, .sub = {repeat("Off", "disabled"), repeat("All", "loop"), repeat("One", "loop_one")}},
            {.text = "Roon Radio", .run = [this, id, radio] { backend.call("radio", Json{{"on", !radio}, {"zone", id}}); }, .enabled = some && !jbool(backend.prop("radioInfo"), "paused"), .checked = radio},
            {.text = "Clear Queue", .run = to("clearQueueAuto"), .enabled = !jstr(backend.prop("queueInfo"), "clearLabel").empty()},
            line(),
            {.text = "Favorite This Track", .run = mark(liked ? "unfavorite" : "favorite"), .enabled = !track.empty(), .checked = liked},
            {.text = "Ban This Track", .run = mark(banned ? "unban" : "ban"), .enabled = !track.empty(), .checked = banned}};
    // What Roon Radio chose can be judged.
    const int at = jget(backend.prop("queueInfo"), "currentIndex").is_number() ? jint(backend.prop("queueInfo"), "currentIndex") : -1;
    if (const Model *queue = backend.model("queue"); queue && at >= 0 && jbool(backend.prop("radioInfo"), "supportsFeedback"))
        if (const Json row = queue->get(at); jbool(row, "fromRadio"))
            out.push_back({.text = "Thumbs Down…", .run = [id = jstr(row, "id"), title = jstr(row, "title")] { thumbDown(id, title); }});
    return out;
}

Entries App::zoneMenu()
{
    Entries out;
    const std::string now = jstr(zone(), "id");
    if (const Json &zones = backend.prop("zones"); zones.is_array())
        for (const Json &z : zones)
            out.push_back({.text = jstr(z, "name"), .run = [this, id = jstr(z, "id")] { backend.selectZone(id); }, .checked = jstr(z, "id") == now});
    if (out.empty())
        out.push_back({.text = "No Zones", .run = {}, .enabled = false});
    out.push_back(line());
    const bool some = !now.empty(), more = asArray(backend.prop("zones")).size() > 1 || asArray(jget(zone(), "outputs")).size() > 1;
    out.push_back({.text = "Group Zones…", .run = [] { groupZones(); }, .enabled = some && more});
    out.push_back({.text = "Transfer to Zone…", .run = [] { transferZone(); }, .enabled = some && more});
    out.push_back({.text = "Zone Settings…", .run = [] { zoneSettings(); }, .enabled = some});
    out.push_back({.text = "Device Setup…", .run = [] { deviceSetup(); }, .enabled = some});
    out.push_back({.text = "MUSE", .run = [this] { showMuse(); }, .enabled = some});
    out.push_back({.text = "Sleep Timer…", .run = [] { sleepTimer(); }, .enabled = some});
    std::vector<Json> sleepers;
    if (const Json z = zone(), outputs = jget(z, "outputs"); outputs.is_array())
        for (const Json &o : outputs)
            if (jbool(o, "supportsStandby"))
                sleepers.push_back(o);
    for (const Json &o : sleepers)
        out.push_back({.text = sleepers.size() == 1 ? "Standby" : "Standby: " + jstr(o, "name"), .run = [this, id = jstr(o, "id")] { backend.call("standby", Json{{"output", id}}); }, .checked = jbool(o, "isStandby")});
    out.push_back({.text = "Displays…", .run = [] { displays(); }});
    const bool here = jbool(backend.prop("raatEndpoint"), "enabled");
    out.push_back({.text = "Play on This Mac", .run = [this, here] { backend.call("setRaatEndpoint", Json{{"enabled", !here}}); }, .checked = here});
    out.push_back(line());
    out.push_back({.text = "Pause All Zones", .run = [this] { backend.call("pauseAllZones"); }});
    return out;
}

Entries App::windowMenu()
{
    const int attention = needAttention();
    Entries out = {{.text = "Player", .run = [this] { showPlayer(); }, .key = '1'},
                   {.text = "Browser", .run = [this] {
                        const bool made = m_browsers.empty();
                        Browser *b = browser();
                        if (made)
                            b->go("albums");
                        b->bring();
                    }, .key = '2'},
                   {.text = "Now Playing", .run = [this] { showNowPlaying(); }, .key = '3'},
                   {.text = "Queue", .run = [this] { showQueue(); }, .key = '4'},
                   {.text = "Zones", .run = [this] { showZones(); }, .key = '5'},
                   {.text = "MUSE", .run = [this] { showMuse(); }, .key = '6'},
                   {.text = attention ? std::format("Activity ({})", attention) : "Activity", .run = [this] { showInfo("activity"); }, .key = '7'},
                   {.text = jbool(backend.prop("coreMessages"), "unread") ? "Messages (New)" : "Messages", .run = [this] { showInfo("messages"); }, .key = '8'},
                   {.text = "Signal Path", .run = [this] { showInfo("signalPath"); }}};
    if (m_browsers.size() > 1) {
        out.push_back(line());
        for (const auto &b : m_browsers)
            out.push_back({.text = b->title(), .run = [w = b.get()] { w->bring(); }, .checked = Window::front() == b.get()});
    }
    return out;
}

} // namespace loom::macos9

int main()
{
    InitCursor();
#ifdef LOOM_TEST
    loomTestPrepare();
#endif
    for (const std::string &dir : {loom::base::paths::stateDir(), loom::base::paths::cacheDir(), loom::base::paths::tempDir()})
        loom::base::mkpath(dir);
    {
        loom::macos9::App app;
        app.run();
    }
    loom::base::endTls();
    return 0;
}
