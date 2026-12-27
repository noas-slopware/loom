#include "App.h"

#include "Browser.h"
#include "Player.h"
#include "Queue.h"
#include "Text.h"
#include "Zones.h"

#include "base/Log.h"
#include "base/Loop.h"
#include "base/Paths.h"
#include "base/System.h"
#include "base/os9/Tls.h"

#include <algorithm>

#ifdef LOOM_TEST
// Test builds: a profile of its own and no writes, before anything starts; then what is to be tried.
void loomTestPrepare();
void loomTestStarted(loom::macos9::App &app);
#endif

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jstr;

namespace {

App *g_app;

// The room for pictures: a quarter of what is free now, and no more than a screenful needs a few times over.
size_t pictureRoom() { return size_t(std::clamp<long>(FreeMem() / 4, 2 << 20, 32 << 20)); }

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

App::App() : backend(base::paths::configFile()), images(pictureRoom())
{
    g_app = this;
    RegisterAppearanceClient();
    static const AEEventHandlerUPP handler = NewAEEventHandlerUPP(appleEvent);
    for (const AEEventID id : {AEEventID(kAEOpenApplication), AEEventID(kAEReopenApplication), AEEventID(kAEQuitApplication)})
        AEInstallEventHandler(kCoreEventClass, id, handler, 0, false);
    setMenuBar(menus());
    backend.state.message.connect(m_life, [this](const std::string &text) { message(text); });
    backend.changed.connect(m_life, [this](const std::set<std::string> &names) {
        if (names.contains("playFeedback"))
            message(jstr(backend.prop("playFeedback"), "text"));
    });
}

App::~App()
{
    m_life.reset();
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
    browser()->go("albums");
    browser()->bring();
    showPlayer();
    browser()->bring();
    backend.start();
#ifdef LOOM_TEST
    loomTestStarted(*this);
#endif
    loop.run();
    loop.setEventHandler({});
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
            if (e.what == keyDown)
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
    case kHighLevelEvent:
        AEProcessAppleEvent(&e);
        break;
    default:
        break;
    }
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
    switch (part) {
    case inContent:
        // The first click in a window behind only brings it to the front.
        if (ref != FrontWindow())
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
        m_player = std::make_unique<PlayerWindow>(Point{420, 200});
    m_player->bring();
}

void App::showQueue()
{
    if (!m_queue)
        m_queue = std::make_unique<QueueWindow>(box(120, 80, 440, 340));
    m_queue->bring();
}

void App::showZones()
{
    if (!m_zones)
        m_zones = std::make_unique<ZonesWindow>(box(100, 110, 460, 280));
    m_zones->bring();
}

void App::close(Window *w)
{
    // Not while one of its own controls is still at work.
    HideWindow(w->ref());
    base::Loop::instance().invokeLater([this, w] {
        if (m_player.get() == w)
            m_player.reset();
        else if (m_queue.get() == w)
            m_queue.reset();
        else if (m_zones.get() == w)
            m_zones.reset();
        else
            std::erase_if(m_browsers, [w](const auto &b) { return b.get() == w; });
    }, m_life.guard());
}

void App::message(const std::string &text)
{
    if (!text.empty() && !m_browsers.empty())
        browser()->say(text);
}

// ---- playing

void App::playPause() { backend.call("playpause"); }

void App::volumeStep(bool up)
{
    if (const Json z = zone(), outputs = jget(z, "outputs"); outputs.is_array())
        for (const Json &o : outputs) {
            const bool soft = up && base::jdouble(o, "volume") < base::jdouble(o, "softLimit") && base::jdouble(o, "softLimit") < base::jdouble(o, "max");
            backend.call("volumeStep", Json{{"output", jstr(o, "id")}, {"dir", up ? "up" : "down"}, {"limit", soft ? "softlimit" : "hardlimit"}});
        }
}

void App::mute()
{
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

std::vector<MenuTitle> App::menus()
{
    return {{"", [] { return Entries{{"About Loom…", [] { SysBeep(1); }}}; }},
            {"File", [this] { return fileMenu(); }},
            {"Edit", [this] { return editMenu(); }},
            {"View", [this] { return viewMenu(); }},
            {"Go", [this] { return goMenu(); }},
            {"Controls", [this] { return controlsMenu(); }},
            {"Zone", [this] { return zoneMenu(); }},
            {"Window", [this] { return windowMenu(); }}};
}

Entries App::fileMenu()
{
    return {{.text = "New Browser Window", .run = [this] {
                 Browser *b = newBrowser();
                 b->go("albums");
                 b->bring();
             }, .key = 'N', .modifiers = kMenuOptionModifier},
            command("Open", Command::Open, 'O'),
            command("Open in New Window", Command::OpenNew, 'O', kMenuShiftModifier),
            command("Close", Command::Close, 'W'),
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
            command("Filter This Page", Command::Filter, 'F', kMenuShiftModifier)};
}

Entries App::viewMenu()
{
    auto *b = dynamic_cast<Browser *>(Window::front());
    Entries sorts = b ? b->sortEntries() : Entries();
    const bool any = !sorts.empty();
    return {{.text = "Sort By", .run = {}, .enabled = any, .sub = std::move(sorts)},
            line(),
            command("Hide or Show Source List", Command::SourceList),
            command("Refresh", Command::Refresh, 'R')};
}

Entries App::goMenu()
{
    Entries out = {command("Back", Command::Back, '['), command("Forward", Command::Forward, ']'), line()};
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
    const bool shuffle = jbool(z, "shuffle"), radio = jbool(backend.prop("radioInfo"), "auto");
    return {{.text = plays ? "Pause" : "Play", .run = [this] { playPause(); }, .enabled = some},
            {.text = "Stop", .run = to("stop"), .enabled = some, .key = '.'},
            {.text = "Next", .run = to("next"), .enabled = jbool(z, "canNext"), .key = char(kRightArrowCharCode), .glyph = kMenuRightArrowGlyph},
            {.text = "Previous", .run = to("previous"), .enabled = jbool(z, "canPrevious"), .key = char(kLeftArrowCharCode), .glyph = kMenuLeftArrowGlyph},
            line(),
            {.text = "Volume Up", .run = [this] { volumeStep(true); }, .enabled = some, .key = char(kUpArrowCharCode), .glyph = kMenuUpArrowGlyph},
            {.text = "Volume Down", .run = [this] { volumeStep(false); }, .enabled = some, .key = char(kDownArrowCharCode), .glyph = kMenuDownArrowGlyph},
            {.text = "Mute", .run = [this] { mute(); }, .enabled = some, .key = char(kDownArrowCharCode), .modifiers = kMenuOptionModifier, .glyph = kMenuDownArrowGlyph},
            line(),
            {.text = "Shuffle", .run = [this, shuffle] { backend.call("shuffle", Json{{"on", !shuffle}}); }, .enabled = some, .checked = shuffle},
            {.text = "Repeat", .run = {}, .enabled = some, .sub = {repeat("Off", "disabled"), repeat("All", "loop"), repeat("One", "loop_one")}},
            {.text = "Roon Radio", .run = [this, id, radio] { backend.call("radio", Json{{"on", !radio}, {"zone", id}}); }, .enabled = some && !jbool(backend.prop("radioInfo"), "paused"), .checked = radio},
            {.text = "Clear Queue", .run = to("clearQueueAuto"), .enabled = !jstr(backend.prop("queueInfo"), "clearLabel").empty()}};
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
    out.push_back({.text = "Pause All Zones", .run = [this] { backend.call("pauseAllZones"); }});
    return out;
}

Entries App::windowMenu()
{
    Entries out = {{.text = "Player", .run = [this] { showPlayer(); }, .key = '1'},
                   {.text = "Browser", .run = [this] {
                        const bool made = m_browsers.empty();
                        Browser *b = browser();
                        if (made)
                            b->go("albums");
                        b->bring();
                    }, .key = '2'},
                   {.text = "Queue", .run = [this] { showQueue(); }, .key = '4'},
                   {.text = "Zones", .run = [this] { showZones(); }, .key = '5'}};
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
