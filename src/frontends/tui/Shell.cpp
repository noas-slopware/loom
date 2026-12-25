// The shell's menus: bookmarks, profile, Roon Server, notifications, the "new playlist" menu, library and
// connection states.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::sanitize;

namespace {
std::string s(const Json &j, const char *k) { return sanitize(jstr(j, k)); }
}

// The line under the page: loomd's connection state, else the library's (loading, upgrading, corrupt, storage gone ...).
std::string App::statusLine() const
{
    if (!m_status.empty())
        return m_status;
    const Json &ls = m_store.prop("libraryStatus");
    if (!ls.is_object() || jstr(ls, "state") == "ready" || jstr(ls, "state").empty())
        return {};
    std::string t = sanitize(jstr(ls, "title"));
    for (const auto &l : jget(ls, "lines"))
        t += (t.empty() ? "" : " · ") + sanitize(l.is_string() ? l.get<std::string>() : jstr(l, "text"));
    if (jbool(ls, "databaseCorrupt") && t.empty())
        t = "The database is corrupt.";
    if (jbool(ls, "storageUnavailable") && t.empty())
        t = "The database storage is unavailable.";
    if (jbool(ls, "upgradingDatabase") && t.empty())
        t = "Upgrading the database…";
    if (jbool(ls, "libraryLoading") && t.empty())
        t = "Loading your library…";
    if (jbool(ls, "loadFailed") && t.empty())
        t = "The library failed to load.";
    return t;
}

// Toasts of the alerts prop (streaming playlist sync, limits ...): shown once each.
void App::alertsChanged()
{
    for (const auto &t : jget(m_store.prop("alerts"), "toasts")) {
        const std::string id = jstr(t, "id").empty() ? jstr(t, "text") : jstr(t, "id");
        if (m_toastsSeen.insert(id).second)
            showMessage(sanitize(jstr(t, "text").empty() ? jstr(t, "title") : jstr(t, "text")), 7000);
    }
}

void App::openShellMenu()
{
    pushPanel("Menu", [this](std::vector<PRow> &rows) {
        const Json &al = m_store.prop("alerts");
        const Json &cm = m_store.prop("coreMessages");
        rows.push_back(pItem("Search", "4", [this] {
            closePanels();
            go(View::Search);
        }));
        rows.push_back(pItem("Browse", "F8", [this] { openBrowseMenu(); }));
        if (arcMode()) {
            rows.push_back(pItem("Downloads", "F5", [this] { openDownloads(); }));
            rows.push_back(pItem("Outputs", "z", [this] { openOutputs(); }));
            rows.push_back(pToggle("Offline mode", jbool(arc("offline"), "forced"), [this, on = jbool(arc("offline"), "forced")] { arcCall("setOfflineMode", Json{{"on", !on}}); }));
        }
        if (feature("bookmarks"))
            rows.push_back(pItem("Bookmarks", "F5", [this] { openBookmarks(); }));
        std::string me;
        for (const auto &p : m_store.prop("profiles"))
            if (jstr(p, "id") == m_store.propStr("profileId"))
                me = s(p, "name");
        rows.push_back(pItem("Profile", me, [this] { openProfileMenu(); }));
        rows.push_back(pItem("Roon Server", sanitize(m_store.propStr("coreName")), [this] { arcMode() ? openSettingsAccount() : openCores(); }));
        if (yearOnRecordOffered())
            rows.push_back(pItem("Your Year On Record", "", [this] { openYearOnRecord(); }));
        rows.push_back(pItem("Alerts and background work", jint(al, "count") ? std::to_string(jint(al, "count")) : std::string(), [this] { openAlerts(); }));
        if (feature("coreMessages"))
            rows.push_back(pItem("Messages", jbool(cm, "unread") ? "unread" : "", [this] { openMessages(); }));
        if (feature("files")) {
            const Json &ex = m_store.prop("exports");
            const size_t n = (jget(ex, "active").is_array() ? jget(ex, "active").size() : 0) + (jget(ex, "failed").is_array() ? jget(ex, "failed").size() : 0);
            rows.push_back(pItem("Exports", n ? std::to_string(n) + " running or failed" : std::string(), [this] { openExports(); }));
        }
        rows.push_back(pItem("New playlist...", "", [this] { openNewPlaylistMenu(); }));
        rows.push_back(pItem("Settings", ":", [this] { openSettings(); }));
        rows.push_back(pItem("Keyboard shortcuts", "?", [this] { openHelp(); }));
    }, "Enter: open   Esc: close");
}

// ED-140: Roon's Exports list (`dialog_exports`): failed, then active, then completed groups of the client's export queue.
void App::openExports()
{
    pushPanel("Exports", [this](std::vector<PRow> &rows) {
        const Json &ex = m_store.prop("exports");
        const Json &failed = jget(ex, "failed"), &active = jget(ex, "active"), &completed = jget(ex, "completed");
        const bool any = (failed.is_array() && !failed.empty()) || (active.is_array() && !active.empty()) || (completed.is_array() && !completed.empty());
        if (completed.is_array() && !completed.empty())
            rows.push_back(pItem("Clean up", "", [this] { m_ipc.call("exportCleanUp"); }));
        if (jbool(ex, "isActive"))
            rows.push_back(pItem("Pause all", "", [this] { m_ipc.call("exportPauseAll"); }));
        bool paused = false;
        for (const auto &r : active)
            paused = paused || jstr(r, "statusText") == "Paused";
        if ((failed.is_array() && !failed.empty()) || paused)
            rows.push_back(pItem("Resume all", "", [this] { m_ipc.call("exportResumeAll"); }));
        if (!any) {
            rows.push_back(pText("No current exports.", true));
            return;
        }
        auto list = [&](const Json &rs) {
            for (const auto &r : rs) {
                std::string right = s(r, "progressText");
                if (!s(r, "failedText").empty())
                    right += "  " + s(r, "failedText");
                rows.push_back(pItem((s(r, "statusText").empty() ? std::string("Done") : s(r, "statusText")) + "  " + s(r, "location"), right, nullptr));
                rows.back().err = jstr(r, "status") == "Failed";
            }
        };
        list(failed);
        list(active);
        list(completed);
    }, "Enter: choose   Esc: close");
}

void App::bookmarkOpened()
{
    const Json &b = m_store.prop("bookmarkOpen");
    const std::string page = jstr(b, "page");
    if (page.empty() || jbool(b, "failed")) {
        if (jbool(b, "failed"))
            showMessage("That bookmark can't be opened any more.");
        return;
    }
    closePanels();
    const std::string key = jstr(b, "key");
    if (page == "album") openAlbum(key);
    else if (page == "artist") openArtist(key);
    else if (page == "work") openWork(key);
    else if (page == "genre") openGenreByName(jstr(b, "genre"));
    else if (page == "search") {
        m_searchText = jstr(b, "terms");
        go(View::Search);
        m_ipc.call("search", Json{{"terms", m_searchText}});
    } else if (page == "queue") go(View::Queue);
    else if (page == "nowPlaying") go(View::NowPlaying);
    else if (page == "albums" || page == "artists" || page == "tracks" || page == "composers" || page == "works") {
        m_libTab = page == "albums" ? 0 : page == "artists" ? 1 : page == "tracks" ? 2 : page == "composers" ? 3 : 4;
        go(View::Library);
    } else if (page == "tidal" || page == "qobuz" || page == "kkbox" || page == "nugs") openService(page, page);
    else if (page == "radio") openLiveRadio();
    else if (page == "settings") openSettings();
    else {
        m_browseTab = page == "history" ? 1 : page == "genres" ? 3 : page == "tags" ? 4 : page == "playlists" ? 5 : 0;
        go(View::Browse);
        browseLoad();
    }
}

// The key list: a scrollable panel, grouped as the pages are.
void App::openHelp()
{
    static const std::vector<std::pair<const char *, const char *>> keys = {
        {"", "Everywhere"},
        {"1-7  Tab", "Now Playing, Queue, Library, Search, Lyrics, MUSE, Browse"},
        {"Space  n  p", "Play / pause, next, previous (also > < . ,)"},
        {"[ ]  Left Right", "Seek 10 s (Now Playing, Lyrics)"},
        {"+ - m  F2", "Volume, mute; F2 the volume panel (endpoints, Sleep timer, Zone settings ...)"},
        {"s  L  X", "Stop, loop (off, all, one), shuffle"},
        {"u", "Undo the last play, while the toast shows it"},
        {"z", "Zones: Enter select, Space play / pause, M zone menu, Group..."},
        {"f", "Heart the playing track"},
        {"F3  F4", "Signal path, Sleep timer"},
        {"F5  F6  F7", "Bookmarks, Alerts and background work, Messages"},
        {"F8  F9  F10", "Browse (services, Live Radio ...), Live Radio, the menu (profile, server, new playlist)"},
        {":", "Settings"},
        {"?  q  Ctrl+C", "This list, quit"},
        {"", "Lists"},
        {"j k  g G  PgUp PgDn", "Move; first / last; page"},
        {"Enter", "Open an album or artist, play a track, play from here"},
        {"P N Q S R", "Play now, add next, queue, shuffle, start radio"},
        {"M  right click", "The item menu of the row (Roon's three dots): tiles, entries, Share, Export, Edit, Delete"},
        {"v  Ctrl+A  Esc", "Mark a row, mark the whole query, clear; with marks M, P N Q S R and g (merge) D (delete) act on them"},
        {"Esc  Backspace", "Back"},
        {"", "Library"},
        {"a i t C w", "Albums, Artists, Tracks, Composers, Compositions"},
        {"/  F  J", "Filter by text, the Focus panel, jump to a name or date"},
        {"o  *  V", "Sort menu, favorites only, play everything in view"},
        {"", "Album and artist pages"},
        {"i  c  o  A", "Info, Credits, the page's menu, go to the artist (Now Playing: its pages, Left / Right)"},
        {"", "Browse"},
        {"h l  Left Right", "Home, History, Listen Later, Genres, Tags, Playlists"},
        {"i  o  V", "Info of a tag, playlist or genre (and a mix on Home), its menu, play it"},
        {"u  x", "Listen Later: Mark all as unplayed, Clear all played"},
        {"c  F", "Tags and Playlists tabs: new tag / playlist; Playlists: folders (rename, move, delete)"},
        {"c", "Composers / Compositions in the Library: classical only"},
        {"", "Queue"},
        {"Enter  w  M", "Play from here, the row menu (play now, remove, parts), the track menu"},
        {"v  V  N E  d", "Mark, select menu, move to next / end, remove"},
        {"o  c  r  ;  b", "Queue menu, clear, Roon Radio on / off, Radio menu, library only"},
        {"a  A  B  l  J K", "Radio pick: add, another; Be the DJ; lyrics; move down / up"},
        {"", "Search"},
        {"/  Enter", "Type (suggestions and recents show), search; Up / Down pick a suggestion"},
        {"F  O", "Filter the results, library only"},
        {"", "MUSE (6)"},
        {"Enter  Space  M", "Open a filter, turn it on / off, its menu (move, remove)"},
        {"b  e", "Bypass all / restore, on / off"},
        {"", "Panels and forms"},
        {"Enter  Space", "Choose, tick"},
        {"M", "The row's own menu"},
        {"Esc  Left", "Back"},
        {"", "Mouse"},
        {"Click", "Select, again to open; right click the item menu; wheel scrolls; the bar seeks; the dot opens the signal path; volume opens the volume panel"},
    };
    // Loom ARC: other words for some keys, and none for what Roon ARC doesn't have.
    static const std::map<std::string, std::pair<const char *, const char *>> arcKeys = {
        {"+ - m  F2", {"+ - m  F2", "Volume, mute; F2 the volume panel"}},
        {"u", {"", ""}},
        {"z", {"z", "Outputs of this machine, and Bit-perfect"}},
        {"F3  F4", {"F3", "Signal path"}},
        {"F5  F6  F7", {"F5  F6", "Downloads (Smart Downloads, the queue), Alerts and background work"}},
        {"F8  F9  F10", {"F8  F9  F10", "Browse (services, Live Radio ...), Live Radio, the menu (Downloads, Outputs, Offline mode, profile, server)"}},
        {"M  right click", {"M  right click", "The item menu of the row (Roon's three dots): Download, Add to playlist, Share, Delete"}},
        {"v  Ctrl+A  Esc", {"v  Ctrl+A  Esc", "Mark a row, mark the whole query, clear; with marks M, P N Q S R and D (delete) act on them"}},
        {"h l  Left Right", {"h l  Left Right", "Home, Listen Later, Genres, Tags, Playlists"}},
        {"Enter  w  M", {"Enter  w  M", "Play from here, the row menu (play now, remove), the track menu"}},
        {"Enter  Space  M", {"Enter  Space  M", "Open a part of MUSE, turn it on / off, a preset's menu"}},
        {"b  e", {"", ""}},
    };
    pushPanel("Keys", [this](std::vector<PRow> &rows) {
        for (auto [k, d] : keys) {
            if (const auto it = arcKeys.find(k); arcMode() && it != arcKeys.end()) {
                if (!*it->second.first)
                    continue;
                std::tie(k, d) = it->second;
            }
            if (!k[0]) {
                rows.push_back(pHead(d));
                continue;
            }
            const std::vector<std::string> lines = wrap(d, m_screen.cols() - 28);
            for (size_t i = 0; i < lines.size(); ++i) {
                std::string key = i == 0 ? k : "";
                key.resize(std::max<size_t>(key.size(), 0));
                rows.push_back(pText((i == 0 ? std::string(k) + std::string(size_t(std::max(1, 22 - client2::displayWidth(k))), ' ') : std::string(22, ' ')) + lines[i]));
            }
        }
    }, "j/k scroll   Esc: close");
}

void App::openNewPlaylistMenu()
{
    std::vector<MenuItem> items;
    items.push_back({"New playlist", 0, [this] {
                         openPrompt("New playlist", "", [this](const std::string &n) {
                             if (!base::trimmed(n).empty())
                                 m_ipc.call("createPlaylist", Json{{"name", base::trimmed(n)}});
                         });
                     }});
    items.push_back({"New folder", 0, [this] {
                         openPrompt("New folder", "", [this](const std::string &n) {
                             if (!base::trimmed(n).empty())
                                 m_ipc.call("createPlaylistFolder", Json{{"name", base::trimmed(n)}});
                         });
                     }});
    openMenu("New playlist", std::move(items));
}

void App::openProfileMenu()
{
    pushPanel("Profile", [this](std::vector<PRow> &rows) {
        const std::string cur = m_store.propStr("profileId");
        for (const auto &p : m_store.prop("profiles")) {
            const std::string id = jstr(p, "id");
            rows.push_back(pItem((id == cur ? "● " : "  ") + s(p, "name"), "", [this, id] {
                m_ipc.call("profile", Json{{"id", id}});
                popPanel();
            }));
        }
    }, "Enter: switch to this profile   Esc: close");
}

void App::openCores()
{
    m_ipc.call("rescan");
    pushPanel("Choose a Roon Server", [this](std::vector<PRow> &rows) {
        const Json &cores = m_store.prop("cores");
        const std::string cur = m_store.propStr("coreId");
        if (!cores.is_array() || cores.empty()) {
            rows.push_back(pText("No Roon Server found.", true));
            addWrapped(rows, "Make sure your Roon Server is running and on the same network, then press Find Cores. Or enter its address.", true);
        }
        for (const auto &c : cores) {
            const std::string id = jstr(c, "id");
            rows.push_back(pItem((id == cur ? "● " : "  ") + s(c, "name"), s(c, "statusText") + "  " + s(c, "host") + "  " + s(c, "version"), [this, id] { m_ipc.call("chooseCore", Json{{"id", id}}); }));
            rows.back().err = jstr(c, "status") == "connectionFailed";
        }
        rows.push_back(pItem("Find Cores", "", [this] { m_ipc.call("rescan"); }));
        rows.push_back(pItem("Enter an address…", "", [this] {
            openPrompt("Roon Server address", "", [this](const std::string &h) { m_ipc.call("connectManualCore", Json{{"host", base::trimmed(h)}}); });
        }));
        rows.push_back(pItem("Disconnect", "", [this] { m_ipc.call("disconnectCore"); }));
        const Json &mm = m_store.prop("coreVersionMismatch");
        if (mm.is_object() && !mm.empty())
            addWrapped(rows, "The server and this client are not on the same version: " + jstr(mm, "text"), false);
    }, "Enter: connect   Esc: close");
}

// --- bookmarks ---------------------------------------------------------------------------------------------------------------

void App::openBookmarks()
{
    pushPanel("Bookmarks", [this](std::vector<PRow> &rows) {
        const Json &bm = m_store.prop("bookmarks");
        if (!jbool(bm, "supported")) {
            rows.push_back(pText("This Server has no bookmarks.", true));
            return;
        }
        rows.push_back(pItem("Add bookmark…", "", [this] { addBookmarkHere(); }));
        rows.push_back(pItem("Manage bookmarks", "", [this] { openManageBookmarks(); }));
        if (!jget(bm, "items").is_array() || jget(bm, "items").empty())
            rows.push_back(pText("No bookmarks yet.", true));
        for (const auto &b : jget(bm, "items")) {
            const std::string id = jstr(b, "id");
            rows.push_back(pItem(s(b, "name"), s(jget(b, "target"), "page"), [this, id] {
                m_ipc.call("bookmarkOpen", Json{{"id", id}});
                popPanel();
            }));
        }
    }, "Enter: open   Esc: close");
}

void App::addBookmarkHere()
{
    std::string name, page;
    Json extra = Json::object();
    if (m_view == View::Album) {
        name = jstr(m_store.prop("album"), "title");
        page = "album";
        extra["oid"] = jstr(m_store.prop("album"), "oid");
    } else if (m_view == View::Artist) {
        name = jstr(m_store.prop("artist"), "name");
        page = "artist";
        extra["oid"] = jstr(m_store.prop("artist"), "oid");
    } else if (m_view == View::Search) {
        name = "Search: " + jstr(m_store.prop("searchView"), "terms");
        page = "search";
        extra["terms"] = jstr(m_store.prop("searchView"), "terms");
    } else if (m_view == View::Queue) {
        name = "Queue";
        page = "queue";
    } else if (m_view == View::NowPlaying) {
        name = "Now Playing";
        page = "nowPlaying";
    } else {
        name = "Home";
        page = "home";
    }
    openPrompt("Add bookmark", name, [this, page, extra](const std::string &n) {
        Json a = extra;
        a["name"] = base::trimmed(n);
        a["page"] = page;
        m_ipc.call("bookmarkAddPage", a);
    });
}

void App::openManageBookmarks()
{
    auto sel = std::make_shared<std::set<std::string>>();
    pushPanel("Manage bookmarks", [this, sel](std::vector<PRow> &rows) {
        for (const auto &b : jget(m_store.prop("bookmarks"), "items")) {
            const std::string id = jstr(b, "id"), name = jstr(b, "name");
            PRow r = pToggle(sanitize(name), sel->count(id) > 0, [sel, id] {
                if (!sel->erase(id))
                    sel->insert(id);
            });
            r.alt = [this, id, name] {
                openPrompt("Rename bookmark", name, [this, id](const std::string &n) { m_ipc.call("bookmarkRename", Json{{"id", id}, {"name", base::trimmed(n)}}); });
            };
            rows.push_back(r);
        }
        rows.push_back(pItem("Delete selected", "", [this, sel] {
            Json ids = Json::array();
            for (const auto &i : *sel)
                ids.push_back(i);
            m_ipc.call("bookmarkDelete", Json{{"ids", ids}});
            sel->clear();
        }));
    }, "Space: select   M: rename   Esc: back");
}

} // namespace loom::tui
