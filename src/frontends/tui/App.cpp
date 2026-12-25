#include "base/ApiLevel.h"
#include "App.h"

#include "base/Strings.h"

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <sys/epoll.h>
#include <unistd.h>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

Theme Theme::make(bool light)
{
    Theme t;
    t.light = light;
    if (light) {
        t.accent = 0x5B43C9;
        t.dim = 0x6E6E73;
        t.selBg = 0xE4DEFA;
        t.rule = 0xC7C7CC;
        t.red = 0xC4173F;
        t.cover = 0xE5E5EA;
    } else {
        t.accent = 0xA896F2;
        t.dim = 0x8E8E93;
        t.selBg = 0x2F2A47;
        t.rule = 0x48484A;
        t.red = 0xFF5C7A;
        t.cover = 0x2C2C2E;
    }
    return t;
}

void ListState::clamp(int count, int visible)
{
    if (count <= 0) {
        sel = 0;
        top = 0;
        return;
    }
    sel = std::clamp(sel, 0, count - 1);
    visible = std::max(1, visible);
    if (sel < top)
        top = sel;
    if (sel >= top + visible)
        top = sel - visible + 1;
    top = std::clamp(top, 0, std::max(0, count - visible));
}

void ListState::move(int delta, int count)
{
    if (count <= 0)
        return;
    sel = std::clamp(sel + delta, 0, count - 1);
}

App::App(Options o)
    : m_o(std::move(o))
    , m_loop(base::Loop::instance())
    , m_ipc(m_loop)
    , m_store(m_ipc)
    , m_http(m_loop, 4, 15000)
    , m_escTimer(m_loop)
    , m_tick(m_loop)
    , m_lyricTimer(m_loop)
    , m_msgTimer(m_loop)
    , m_suggestTimer(m_loop)
{
    m_suggestTimer.setSingleShot(true);
    m_suggestTimer.setCallback([this] {
        const std::string t = base::trimmed(m_searchText);
        if (m_searchEditing && !t.empty())
            m_ipc.call("searchSuggest", Json{{"terms", t}});
    });
    m_escTimer.setSingleShot(true);
    m_escTimer.setCallback([this] {
        std::vector<InputEvent> evs;
        m_input.flushEscape(evs);
        for (const auto &e : evs)
            handle(e);
    });
    m_tick.setSingleShot(true);
    m_tick.setCallback([this] { scheduleRender(); });
    m_lyricTimer.setSingleShot(true);
    m_lyricTimer.setCallback([this] { scheduleRender(); });
    m_msgTimer.setSingleShot(true);
    m_msgTimer.setCallback([this] {
        m_message.clear();
        scheduleRender();
    });
}

App::~App()
{
    m_life.reset();
}

void App::scheduleRender()
{
    if (m_renderQueued || m_quit)
        return;
    m_renderQueued = true;
    m_loop.invokeLater([this] {
        m_renderQueued = false;
        render();
    }, m_life.guard());
}

void App::showMessage(const std::string &text, int ms)
{
    m_message = client2::sanitize(text);
    m_msgTimer.start(ms);
    scheduleRender();
}

std::string App::art(const std::string &key, int size) const
{
    return client2::artUrl(m_store.propStr("artBase"), key, size);
}

int App::coverCols(int rows) const
{
    const int cw = m_caps.cellW > 0 ? m_caps.cellW : 8, ch = m_caps.cellH > 0 ? m_caps.cellH : 16;
    return std::max(1, int(std::lround(double(rows) * ch / cw)));
}

void App::reloadLyrics()
{
    m_lines = client2::parseLrc(m_store.lyricsLrc());
    if (m_lines.empty())
        for (const std::string &l : base::split(m_store.lyricsPlain(), '\n'))
            m_lines.push_back({-1, base::trimmed(l)});
    while (!m_lines.empty() && m_lines.back().text.empty() && m_lines.back().time < 0)
        m_lines.pop_back();
    m_lyricIdx = -1;
    m_lyrics = {};
}

void App::armTick()
{
    // Redraw when the shown second changes (position text and bar); nothing runs while paused.
    m_tick.stop();
    if (!m_store.playing() || !m_ipc.ready())
        return;
    const double pos = m_store.position();
    const double next = std::floor(pos) + 1.0 - pos;
    m_tick.start(std::max(20, int(next * 1000) + 5));
}

void App::armLyricTimer()
{
    m_lyricTimer.stop();
    if (!m_store.playing() || m_lines.empty() || m_lines.front().time < 0)
        return;
    const double pos = m_store.position();
    const int idx = client2::lyricIndexAt(m_lines, pos);
    const size_t next = size_t(idx + 1);
    if (next < m_lines.size())
        m_lyricTimer.start(std::max(10, int((m_lines[next].time - pos) * 1000) + 5));
}

void App::onResize()
{
    m_term.updateSize(m_caps);
    m_screen.resize(m_caps.cols, m_caps.rows);
    m_screen.invalidate();
    if (m_images)
        m_images->invalidate();
    // Pixel size per cell may change with the font size.
    if (m_caps.cellW > 0)
        m_images->setCellSize(m_caps.cellW, m_caps.cellH);
    scheduleRender();
}

int App::run()
{
    client2::initLocale();
    if (!m_term.enter()) {
        std::fprintf(stderr, "loom-tui: needs a terminal (stdin and stdout must be a tty)\n");
        return 2;
    }
    m_term.probe(m_caps);
    // Image protocol: the override, else the best the terminal answered for.
    ImageProtocol proto = ImageProtocol::Symbols;
    if (m_o.images)
        proto = *m_o.images;
    else if (m_caps.inTmux)
        proto = ImageProtocol::Symbols;   // tmux needs passthrough wrapping; blocks always work
    else if (m_caps.kittyGraphics)
        proto = ImageProtocol::Kitty;
    else if (m_caps.iterm)
        proto = ImageProtocol::Iterm;
    else if (m_caps.sixel)
        proto = ImageProtocol::Sixel;
    if (m_caps.cellW <= 0 || m_caps.cellH <= 0) {
        m_caps.cellW = 8;
        m_caps.cellH = 16;
    }
    // Theme: the override, else the background the terminal reported (OSC 11), else COLORFGBG.
    bool light = false;
    if (m_o.theme == "light")
        light = true;
    else if (m_o.theme == "dark")
        light = false;
    else if (m_caps.haveBg) {
        const double r = (m_caps.bg >> 16 & 0xff) / 255.0, g = (m_caps.bg >> 8 & 0xff) / 255.0, b = (m_caps.bg & 0xff) / 255.0;
        light = 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.5;
    } else {
        const std::string fgbg = base::envString("COLORFGBG");
        const size_t semi = fgbg.rfind(';');
        if (semi != std::string::npos) {
            const int bg = base::parseInt32(fgbg.substr(semi + 1)).value_or(0);
            light = bg == 7 || bg == 15;
        }
    }
    m_theme = Theme::make(light);

    if (m_o.probeOnly) {
        m_term.leave();
        std::printf("terminal      TERM=%s TERM_PROGRAM=%s%s\n", m_caps.termName.c_str(), m_caps.termProgram.c_str(), m_caps.inTmux ? " (tmux)" : "");
        std::printf("size          %dx%d cells, cell %dx%d px\n", m_caps.cols, m_caps.rows, m_caps.cellW, m_caps.cellH);
        std::printf("kitty         %s\n", m_caps.kittyGraphics ? "yes" : "no");
        std::printf("iterm2        %s\n", m_caps.iterm ? "yes" : "no");
        std::printf("sixel         %s%s\n", m_caps.sixel ? "yes" : "no",
                    m_caps.sixelMaxW ? (" (max " + std::to_string(m_caps.sixelMaxW) + "x" + std::to_string(m_caps.sixelMaxH) + ")").c_str() : "");
        std::printf("truecolor     %s\n", m_caps.truecolor ? "yes" : "no");
        if (m_caps.haveBg)
            std::printf("background    #%06x\n", m_caps.bg);
        std::printf("theme         %s\n", light ? "light" : "dark");
        std::printf("images        %s%s\n", protocolName(proto), m_o.images ? " (override)" : "");
        for (const auto &n : m_caps.notes)
            std::printf("  %s\n", n.c_str());
        return 0;
    }

    m_screen.resize(m_caps.cols, m_caps.rows);
    m_screen.setTruecolor(m_caps.truecolor);
    m_images = std::make_unique<Images>(m_loop, m_http, proto, m_caps);
    m_images->setTruecolor(m_caps.truecolor);
    m_images->onLoaded = [this] { scheduleRender(); };

    m_loop.quitOnSignals({SIGINT, SIGTERM, SIGHUP, SIGWINCH}, [this](int sig) {
        if (sig == SIGWINCH) {
            onResize();
            return false;
        }
        m_quit = true;
        return true;
    });
    m_stdin = std::make_unique<base::IoWatch>(STDIN_FILENO, EPOLLIN, [this](uint32_t ev) { onInput(ev); }, m_loop);

    m_store.propChanged.connect([this](const std::string &name) {
        if (arcMode())
            arcPropChanged(name);
        if (name == "onboarding")
            onboardingChanged();
        if (name == "yearOnRecord")
            yearOnRecordChanged();
        if (name == "nowPlaying") {
            m_lyricIdx = -1;
        }
        if (name == "album" && m_view == View::Album)
            m_album.clamp(int(jget(m_store.prop("album"), "tracks").size()), 1);
        if (name == "playFeedback")
            playFeedbackChanged();
        if (name == "alerts")
            alertsChanged();
        if (name == "folderInfo" && m_folderWait && !m_store.prop("folderInfo").empty()) {
            m_folderWait = false;
            openFolders(jstr(m_store.prop("folderInfo"), "location"), jstr(m_store.prop("folderInfo"), "path"));
        }
        if (name == "browserJump") {
            const Json &bj = m_store.prop("browserJump");
            if (jstr(bj, "status") == "cannotJump" || jstr(bj, "status") == "invalid") {
                showMessage(jstr(bj, "message").empty() ? "You can't quick jump using this sort method." : jstr(bj, "message"), 4000);
            } else if (jint(bj, "index") >= 0 && m_view == View::Library) {
                (m_libTab == 0 ? m_albums : m_libTab == 1 ? m_artists : m_libTab == 2 ? m_tracks : m_libTab == 3 ? m_composers : m_works).sel = jint(bj, "index");
            }
        }
        if (name == "bookmarkOpen")
            bookmarkOpened();
        if (name == "trackMenu" && m_menuWait) {
            const std::string req = jstr(m_store.prop("trackMenu"), "req");
            if (req.empty() || req == m_menuReq) {   // only the answer to our own request
                m_menuWait = false;
                showItemMenu();
            }
        }
        if (name == "trackSheet" && !jstr(m_store.prop("trackSheet"), "kind").empty() && !m_sheetOpen) {
            m_sheetOpen = true;
            openTextSheet();
        }
        if (name == "deletePreview" && jbool(m_store.prop("deletePreview"), "open") && !m_deleteOpen) {
            m_deleteOpen = true;
            openDeleteFlow();
        }
        if (name == "deleteResult" && jget(m_store.prop("deleteResult"), "failed").is_array() && !jget(m_store.prop("deleteResult"), "failed").empty() && !m_resultOpen) {
            m_resultOpen = true;
            pushPanel("Some tracks were not deleted", [this](std::vector<PRow> &rows) {
                const Json &d = m_store.prop("deleteResult");
                addWrapped(rows, jstr(d, "text"), true);
                for (const auto &f : jget(d, "failed"))
                    rows.push_back(pItem(sanitize(jstr(f, "title")), sanitize(jstr(f, "reason")), nullptr));
                rows.push_back(pItem("OK", "", [this] { popPanel(); }));
            }, {}, [this] { m_resultOpen = false; });
        }
        if (name == "albumizer" && jbool(m_store.prop("albumizer"), "saved")) {
            const std::string key = jstr(m_store.prop("albumizer"), "albumKey");
            closePanels();   // the panel's close sends albumizerClear
            if (!key.empty())
                openAlbum(key);
        }
        if (name == "identify" && jbool(m_store.prop("identify"), "saved") && m_identifyDepth && m_panels.size() >= m_identifyDepth) {
            const size_t keep = m_identifyDepth - 1;
            while (m_panels.size() > keep)
                popPanel();
        }
        if (name == "importStatus" && !m_importDupsOpen && jget(m_store.prop("importStatus"), "duplicates").is_array() && !jget(m_store.prop("importStatus"), "duplicates").empty()) {
            m_importDupsOpen = true;
            openImportDuplicates();
        }
        if (name == "playlistDuplicates")
            playlistDuplicatesAnswered();
        if (name == "searchView")
            m_search.sel = std::min(m_search.sel, std::max(0, int(searchRows().size()) - 1));
        if (name == "artist" && !m_pendingArtistPlay.empty() && jstr(m_store.prop("artist"), "key") == m_artistKey
            && !jstr(m_store.prop("artist"), "name").empty()) {
            m_ipc.call("playArtist", Json{{"how", m_pendingArtistPlay}});
            m_pendingArtistPlay.clear();
        }
        scheduleRender();
    });
    m_store.modelChanged.connect([this](const std::string &, const client2::ModelChange &) { scheduleRender(); });
    m_store.event.connect([this](const std::string &ev, const Json &msg) {
        if (ev == "message")
            showMessage(jstr(msg, "text"));
        else if (ev == "lyrics" || ev == "snapshot")
            reloadLyrics();
        scheduleRender();
    });

    client2::ConnectOptions co;
    co.kind = arcMode() ? backend::Kind::Arcd : backend::Kind::Loomd;
    const std::string daemon = backend::daemonName(co.kind);
    co.socketName = m_o.socket;
    co.clientName = "loom-tui";
    co.role = "cli";   // a terminal can't be raised: open requests go to the GUI frontends
    co.subscribe = "full";
    co.spawn = !m_o.noSpawn;
    co.reconnect = true;
    co.connectTimeoutMs = 10000;
    m_status = "Connecting to " + daemon + "…";
    m_ipc.onEvent = [this](const std::string &ev, const Json &msg) { m_store.handle(ev, msg); };
    m_ipc.onConnection = [this, daemon](bool up) {
        m_status = up ? std::string() : daemon + " went away; reconnecting…";
        // A loomd older than this loom-tui (base/ApiLevel.h): the warning stays on the status line.
        if (up && !arcMode() && m_ipc.daemonApiLevel() < loom::kApiLevel)
            m_status = std::string(loom::kOutdatedDaemonText) + " (loomd API level " + std::to_string(m_ipc.daemonApiLevel())
                       + ", this app needs " + std::to_string(loom::kApiLevel) + ")";
        scheduleRender();
    };
    m_ipc.onFailure = [this](const std::string &why) {
        m_status = why;
        scheduleRender();
    };
    m_ipc.onRefused = [this](const std::string &method, const Json &why) {   // arcd only
        const std::string w = jstr(why);
        showMessage(w == "notInArc" ? "Roon ARC can't do that (" + method + ")." : w.empty() ? "arcd refused " + method + "." : w);
    };
    m_ipc.start(co);

    render();
    const int r = m_loop.run();
    m_quit = true;
    std::string out = m_images ? m_images->clearAll() : std::string();
    Term::write(out);
    m_term.leave();
    return r;
}

void App::onInput(uint32_t revents)
{
    // One read per wakeup (the watch is level-triggered). VMIN=0 makes an empty read return 0,
    // so only a hang-up means the terminal is gone.
    char buf[4096];
    std::vector<InputEvent> evs;
    const ssize_t n = ::read(STDIN_FILENO, buf, sizeof buf);
    if (n > 0) {
        m_input.feed(buf, size_t(n), evs);
    } else if ((revents & (EPOLLHUP | EPOLLERR)) || (n < 0 && errno == EIO)) {
        m_quit = true;
        m_loop.quit(0);
        return;
    }
    if (m_input.pendingEscape())
        m_escTimer.start(30);
    else
        m_escTimer.stop();
    for (const auto &e : evs) {
        handle(e);
        if (m_quit)
            return;
    }
}

void App::handle(const InputEvent &e)
{
    if (e.type == InputEvent::Response) {
        // A theme change answers OSC 11 again in some terminals; adopt it.
        Caps c = m_caps;
        bool da = false;
        parseResponses(e.raw, c, da);
        if (c.haveBg && m_o.theme == "auto" && (c.bg != m_caps.bg || !m_caps.haveBg)) {
            m_caps.bg = c.bg;
            m_caps.haveBg = true;
            const double r = (c.bg >> 16 & 0xff) / 255.0, g = (c.bg >> 8 & 0xff) / 255.0, b = (c.bg & 0xff) / 255.0;
            m_theme = Theme::make(0.2126 * r + 0.7152 * g + 0.0722 * b > 0.5);
            scheduleRender();
        }
        return;
    }
    if (e.type == InputEvent::Mouse) {
        if (!e.press && e.button < 64)
            return;
        if (e.drag)
            return;
        for (auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
            if (it->r.contains(e.x, e.y)) {
                auto fn = it->fn;   // the handler may rebuild m_hits
                fn(e);
                scheduleRender();
                return;
            }
        // A click outside an overlay closes it.
        if (e.button == 0 && m_help) {
            m_help = false;
            scheduleRender();
        }
        return;
    }
    // Keys.
    if (!m_confirmText.empty()) {
        if (e.key == 'y' || e.key == 'Y') {
            auto yes = std::move(m_confirmYes);
            m_confirmText.clear();
            if (yes)
                yes();
        } else {
            m_confirmText.clear();
            m_confirmYes = nullptr;
        }
        scheduleRender();
        return;
    }
    if (e.key == 'c' && (e.mods & ModCtrl)) {
        m_quit = true;
        m_loop.quit(0);
        return;
    }
    if (m_help) {   // the key list scrolls; any other key closes it
        const int k = e.key;
        if (k == KeyDown || k == 'j')
            ++m_helpTop;
        else if (k == KeyUp || k == 'k')
            m_helpTop = std::max(0, m_helpTop - 1);
        else if (k == KeyPageDown || k == ' ')
            m_helpTop += 10;
        else if (k == KeyPageUp)
            m_helpTop = std::max(0, m_helpTop - 10);
        else if (k == 'g' || k == KeyHome)
            m_helpTop = 0;
        else {
            m_help = false;
            m_helpTop = 0;
        }
        scheduleRender();
        return;
    }
    if (!m_menu.empty()) {
        handleMenu(e);
        scheduleRender();
        return;
    }
    if (m_prompt.active) {
        handleText(e, m_prompt.text, [this] {
            auto fn = std::move(m_prompt.submit);
            const std::string t = m_prompt.text;
            m_prompt = {};
            if (fn)
                fn(t);
        }, [this] { m_prompt = {}; });
        scheduleRender();
        return;
    }
    if (!m_panels.empty()) {
        handlePanel(e) || handleGlobal(e);
        scheduleRender();
        return;
    }
    if (m_browseFilterEditing) {
        handleText(e, m_browseFilter, [this] {
            m_browseFilterEditing = false;
            const std::string page = browsePage();
            if (!page.empty()) {
                Json v = jget(m_store.prop("browserViews"), page);
                if (!v.is_object())
                    v = Json::object();
                v["filter"] = base::trimmed(m_browseFilter);
                m_ipc.call("browserView", Json{{"page", page}, {"view", v}});
            }
            m_browse = {};
        }, [this] { m_browseFilterEditing = false; });
        scheduleRender();
        return;
    }
    if (m_searchEditing) {
        const std::vector<Json> sug = searchSuggestions();
        if ((e.key == KeyDown || (e.key == 'n' && (e.mods & ModCtrl))) && !sug.empty()) {
            m_suggestSel = std::min(int(sug.size()) - 1, m_suggestSel + 1);
            scheduleRender();
            return;
        }
        if ((e.key == KeyUp || (e.key == 'p' && (e.mods & ModCtrl))) && !sug.empty()) {
            m_suggestSel = std::max(-1, m_suggestSel - 1);
            scheduleRender();
            return;
        }
        if (e.key == KeyEnter && m_suggestSel >= 0 && m_suggestSel < int(sug.size())) {
            const Json x = sug[size_t(m_suggestSel)];
            const std::string kind = jstr(x, "suggestKind");
            m_searchEditing = false;
            if (kind.empty() || kind == "text" || kind == "recent" || jstr(x, "key").empty()) {
                m_searchText = jstr(x, "title");
                m_ipc.call("search", Json{{"terms", base::trimmed(m_searchText)}});
                m_ipc.call("addRecentSearch", Json{{"kind", "query"}, {"title", base::trimmed(m_searchText)}});
                m_search = {};
            } else {
                Json row = x;
                row["kind"] = kind == "track" ? "track" : kind;
                searchOpenRow(row);
            }
            m_ipc.call("searchSuggestClear");
            scheduleRender();
            return;
        }
        const std::string before = m_searchText;
        handleText(e, m_searchText, [this] {
            m_searchEditing = false;
            if (!base::trimmed(m_searchText).empty()) {
                m_ipc.call("search", Json{{"terms", base::trimmed(m_searchText)}});
                m_ipc.call("addRecentSearch", Json{{"kind", "query"}, {"title", base::trimmed(m_searchText)}});
                m_search = {};
            }
            m_ipc.call("searchSuggestClear");
        }, [this] {
            m_searchEditing = false;
            m_ipc.call("searchSuggestClear");
        });
        if (m_searchEditing && m_searchText != before)
            searchTyped();
        scheduleRender();
        return;
    }
    if (m_filterEditing) {
        handleText(e, m_filterText, [this] {
            m_filterEditing = false;
            applyFilter();
        }, [this] {
            m_filterEditing = false;
            m_filterText = currentFilter();
        });
        scheduleRender();
        return;
    }
    if (selKey(e) || handleGlobal(e) || handleView(e))
        scheduleRender();
}

bool App::handleText(const InputEvent &e, std::string &text, std::function<void()> submit, std::function<void()> cancel)
{
    if (e.key == KeyEnter) {
        submit();
    } else if (e.key == KeyEscape) {
        cancel();
    } else if (e.key == KeyBackspace) {
        // Drop the last code point.
        size_t i = text.size();
        while (i > 0 && (static_cast<unsigned char>(text[i - 1]) & 0xc0) == 0x80)
            --i;
        if (i > 0)
            text.erase(i - 1);
    } else if (e.key == 'u' && (e.mods & ModCtrl)) {
        text.clear();
    } else if (e.key == 'w' && (e.mods & ModCtrl)) {
        while (!text.empty() && text.back() == ' ')
            text.pop_back();
        while (!text.empty() && text.back() != ' ')
            text.pop_back();
    } else if (e.key >= 0x20 && e.key < 0x110000 && !(e.mods & (ModCtrl | ModAlt))) {
        base::appendUtf8(text, char32_t(e.key));
    } else {
        return false;
    }
    return true;
}

void App::confirm(const std::string &text, std::function<void()> yes)
{
    m_confirmText = text;
    m_confirmYes = std::move(yes);
}

void App::go(View v)
{
    if (m_arcSetup || m_setup)   // nothing to show before there is a library
        return;
    closePanels();
    if (v != m_view && (v == View::Queue || m_view == View::Queue)) {
        m_ipc.call("radioRecommendation", Json{{"on", v == View::Queue}});   // Roon builds its swim browser only while the page shows
        m_radioAdded.clear();
    }
    if (v != m_view)
        clearMarks();
    if (v == m_view)
        return;
    m_backStack.clear();
    m_view = v;
    if (v == View::Muse)
        openMuse();
    if (v == View::Search && m_searchText.empty())
        m_searchEditing = true;
    if (v == View::Library)
        m_filterText = currentFilter();
    if (v == View::Browse)
        browseLoad();
}

void App::back()
{
    if (m_backStack.empty())
        return;
    m_view = m_backStack.back();
    m_backStack.pop_back();
}

void App::openAlbum(const std::string &key)
{
    if (key.empty())
        return;
    m_albumKey = key;
    m_album = {};
    if (m_view != View::Album)
        m_backStack.push_back(m_view);
    m_view = View::Album;
    if (jstr(m_store.prop("album"), "key") != key)
        m_ipc.call("openAlbum", Json{{"key", key}});
}

void App::openArtist(const std::string &key)
{
    if (key.empty())
        return;
    m_artistKey = key;
    m_artist = {};
    if (m_view != View::Artist)
        m_backStack.push_back(m_view);
    m_view = View::Artist;
    if (jstr(m_store.prop("artist"), "key") != key)
        m_ipc.call("openArtist", Json{{"key", key}});
}

void App::playItem(const Json &row, const std::string &kind, const std::string &how)
{
    if (kind == "album") {
        m_ipc.call("playAlbum", Json{{"key", jstr(row, "key")}, {"how", how}});
    } else if (kind == "artist") {
        const std::string key = jstr(row, "key");
        if (jstr(m_store.prop("artist"), "key") == key && !jstr(m_store.prop("artist"), "name").empty()) {
            m_ipc.call("playArtist", Json{{"how", how}});
        } else {
            m_artistKey = key;
            m_pendingArtistPlay = how;
            m_ipc.call("openArtist", Json{{"key", key}});
        }
    } else if (kind == "playlist") {
        if (how == "radio") {
            showMessage("Roon can't start radio from a playlist.");
            return;
        }
        m_ipc.call("playHome", Json{{"kind", "playlist"}, {"oid", jstr(row, "oid")}, {"how", how}});
    } else if (kind == "mix") {
        m_ipc.call("playHome", Json{{"kind", "mix"}, {"oid", jstr(row, "oid")}, {"how", how}});
    } else if (kind == "work") {
        m_ipc.call("playWork", Json{{"how", how}, {"oid", jstr(row, "oid")}});
    } else if (kind == "genre") {
        m_ipc.call("playGenre", Json{{"name", client2::firstStr(row, {"key", "title"})}, {"how", how}});
    } else if (kind == "tag") {
        m_ipc.call("playTag", Json{{"id", jstr(row, "key")}, {"how", how}});
    } else if (kind == "track") {
        m_ipc.call("trackAction", Json{{"oid", jstr(row, "oid")}, {"action", how == "shuffle" ? std::string("now") : how}});
    } else {
        return;
    }
    static const std::map<std::string, std::string> words = {
        {"now", "Playing"}, {"next", "Added next:"}, {"queue", "Queued:"}, {"shuffle", "Shuffling"}, {"radio", "Starting radio from"}};
    showMessage(words.at(how) + " " + client2::firstStr(row, {"title", "name"}), 3000);
}

void App::transport(const std::string &method)
{
    // A stream that can only skip (no Next): Roon's Skip button.
    if (method == "next" && jget(zone(), "canSkip").is_boolean() && jbool(zone(), "canSkip") && jget(zone(), "canNext").is_boolean() && !jbool(zone(), "canNext")) {
        m_ipc.call("skip", Json{{"zone", jstr(zone(), "id")}});
        return;
    }
    m_ipc.call(method);
}

void App::changeVolume(double delta)
{
    const Json &z = zone();
    for (const auto &out : jget(z, "outputs")) {
        if (!jbool(out, "hasVolume"))
            continue;
        const double step = jdouble(out, "step") > 0 ? jdouble(out, "step") : 1;
        double v = jdouble(out, "volume") + delta * step;
        const double mn = jdouble(out, "min"), mx = jdouble(out, "max");
        if (mx > mn)
            v = std::clamp(v, mn, mx);
        m_ipc.call("volume", Json{{"output", jstr(out, "id")}, {"value", v}, {"zone", jstr(z, "id")}});
        showMessage("Volume " + base::formatDouble(v), 1500);   // Roon's volume feedback panel
    }
}

void App::toggleMute()
{
    const Json &z = zone();
    bool anyUnmuted = false;
    for (const auto &out : jget(z, "outputs"))
        if (jbool(out, "hasVolume") && !jbool(out, "muted"))
            anyUnmuted = true;
    for (const auto &out : jget(z, "outputs"))
        if (jbool(out, "hasVolume") && jbool(out, "muted") != anyUnmuted)
            m_ipc.call("mute", Json{{"output", jstr(out, "id")}, {"zone", jstr(z, "id")}});
}

void App::seekTo(double sec)
{
    const Json &z = zone();
    if (z.contains("canSeek") && !jbool(z, "canSeek"))
        return;
    const double len = jdouble(jget(z, "nowPlaying"), "length");
    if (len > 0)
        sec = std::min(sec, len - 1);
    sec = std::max(0.0, sec);
    m_ipc.call("seek", Json{{"seconds", std::round(sec)}, {"zone", jstr(z, "id")}});
    m_store.seekLocal(std::round(sec));
}

void App::seekBy(double delta)
{
    seekTo(m_store.position() + delta);
}

const char *App::libPage(int tab)
{
    static const char *pages[] = {"albums", "artists", "tracks", "composers", "works"};
    return pages[std::clamp(tab, 0, 4)];
}

std::string App::currentFilter() const
{
    if (m_libTab == 0)
        return jstr(m_store.prop("albumsView"), "filter");
    return jstr(jget(m_store.prop("browserViews"), libPage(m_libTab)), "filter");
}

void App::applyFilter()
{
    // The same view state the GUI frontends use: loomd reruns the library query with it.
    const std::string filter = base::trimmed(m_filterText);
    if (m_libTab == 0) {
        Json v = m_store.prop("albumsView");
        if (!v.is_object())
            v = Json::object();
        v["filter"] = filter;
        m_ipc.setProp("albumsView", v);
        m_albums = {};
    } else {
        const std::string page = libPage(m_libTab);
        Json v = jget(m_store.prop("browserViews"), page);
        if (!v.is_object())
            v = Json::object();
        v["filter"] = filter;
        m_ipc.call("browserView", Json{{"page", page}, {"view", v}});
        (m_libTab == 1 ? m_artists : m_libTab == 2 ? m_tracks : m_libTab == 3 ? m_composers : m_works) = {};
    }
}

bool App::handleGlobal(const InputEvent &e)
{
    const int k = e.key;
    if (e.mods & ModAlt)
        return false;
    switch (k) {
    case 'q':
        m_quit = true;
        m_loop.quit(0);
        return false;
    case '?':
    case KeyF1:
        openHelp();
        return true;
    case '1': go(View::NowPlaying); return true;
    case '2': go(View::Queue); return true;
    case '3': go(View::Library); return true;
    case '4': go(View::Search); return true;
    case '5': go(View::Lyrics); return true;
    case '6': go(View::Muse); return true;
    case '7': go(View::Browse); return true;
    case KeyTab:
    case KeyBackTab: {
        static const View order[] = {View::NowPlaying, View::Queue, View::Library, View::Search, View::Lyrics, View::Muse, View::Browse};
        int i = 0;
        for (int j = 0; j < 7; ++j)
            if (order[j] == m_view)
                i = j;
        if (m_view == View::Album || m_view == View::Artist)
            i = 2;
        go(order[(i + (k == KeyTab ? 1 : 6)) % 7]);
        return true;
    }
    case ' ':
        if (e.mods & ModCtrl)
            return false;
        transport("playpause");
        return true;
    case '>':
    case '.':
        transport("next");
        return true;
    case '<':
    case ',':
        transport("previous");
        return true;
    case '+':
    case '=':
        changeVolume(2);
        return true;
    case '-':
    case '_':
        changeVolume(-2);
        return true;
    case 'm':
        toggleMute();
        return true;
    case 'z':
        arcMode() ? openOutputs() : openZoneList();
        return true;
    case 'x':
        if (!m_comingTrack.empty() && m_comingDismissed != jstr(zone(), "nowPlaying") + jstr(jget(zone(), "nowPlaying"), "title")) {
            m_comingDismissed = jstr(zone(), "nowPlaying") + jstr(jget(zone(), "nowPlaying"), "title");
            return true;
        }
        return false;
    case 's':
        m_ipc.call("stop", Json{{"zone", jstr(zone(), "id")}});
        return true;
    case 'L':
        cycleLoop();
        return true;
    case 'X':
        toggleShuffle();
        return true;
    case 'u':
        if (jbool(zone(), "canUndo")) {
            m_ipc.call("undo", Json{{"zone", jstr(zone(), "id")}});
            return true;
        }
        return false;
    case ':':
        openSettings();
        return true;
    case KeyF5:
        arcMode() ? openDownloads() : openBookmarks();
        return true;
    case KeyF10:
        openShellMenu();
        return true;
    case KeyF8:
        openBrowseMenu();
        return true;
    case KeyF9:
        openLiveRadio();
        return true;
    case KeyF2:
        openVolumePanel();
        return true;
    case KeyF3:
        openSignalPath();
        return true;
    case KeyF4:
        if (!feature("zones"))
            return false;
        openSleepTimer();
        return true;
    case KeyF6:
        openAlerts();
        return true;
    case KeyF7:
        if (!feature("coreMessages"))
            return false;
        openMessages();
        return true;
    case '[':
        seekBy(-10);
        return true;
    case ']':
        seekBy(10);
        return true;
    case 'f': {
        const Json &info = m_store.prop("nowPlayingInfo");
        if (!jstr(info, "oid").empty())
            m_ipc.call("trackAction", Json{{"oid", jstr(info, "oid")}, {"action", jbool(info, "favorite") ? "unfavorite" : "favorite"}});
        return true;
    }
    case KeyUp:
    case KeyDown:
        if (e.mods & ModCtrl) {   // Roon's Ctrl+Up / Ctrl+Down
            changeVolume(k == KeyUp ? 2 : -2);
            return true;
        }
        return false;
    case KeyEscape:
    case KeyBackspace:
        if (!m_backStack.empty()) {
            back();
            return true;
        }
        return false;
    default:
        return false;
    }
}

} // namespace loom::tui
