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
        rows.push_back(pItem("Bookmarks", "F5", [this] { openBookmarks(); }));
        std::string me;
        for (const auto &p : m_store.prop("profiles"))
            if (jstr(p, "id") == m_store.propStr("profileId"))
                me = s(p, "name");
        rows.push_back(pItem("Profile", me, [this] { openProfileMenu(); }));
        rows.push_back(pItem("Roon Server", sanitize(m_store.propStr("coreName")), [this] { openCores(); }));
        rows.push_back(pItem("Alerts and background work", jint(al, "count") ? std::to_string(jint(al, "count")) : std::string(), [this] { openAlerts(); }));
        rows.push_back(pItem("Messages", jbool(cm, "unread") ? "unread" : "", [this] { openMessages(); }));
        rows.push_back(pItem("New playlist...", "", [this] { openNewPlaylistMenu(); }));
        rows.push_back(pItem("Settings", ":", [this] { openSettings(); }));
        rows.push_back(pItem("Keyboard shortcuts", "?", [this] {
            closePanels();
            m_help = true;
        }));
    }, "Enter: open   Esc: close");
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
