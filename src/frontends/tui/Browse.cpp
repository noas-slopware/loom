// The Browse view (Home, History, Listen Later, Genres, Tags, Playlists), the sort and "play everything
// in view" menus, and the pick-one overlay they share.
#include "App.h"

#include "base/Strings.h"

#include <algorithm>

namespace loom::tui {

using base::jbool;
using base::jdouble;
using base::jget;
using base::jint;
using base::jstr;
using client2::displayWidth;
using client2::sanitize;

namespace {

const Json kNullRow;

std::string str(const Json &row, const char *k) { return sanitize(jstr(row, k)); }

struct TabSpec {
    const char *name;
    const char *model;   // "" = built from the `home` prop
    const char *page;    // browserViews / sorts page ("" = none)
    const char *list;    // loadList name ("" = none)
};

const TabSpec kTabs[] = {
    {"Home", "", "", ""},
    {"History", "library:history", "history", ""},
    {"Listen Later", "list:listenlater", "", "listenlater"},
    {"Genres", "list:genres", "genres", "genres"},
    {"Tags", "list:tags", "tags", "tags"},
    {"Playlists", "playlists", "playlists", ""},
};
constexpr int kTabCount = int(sizeof kTabs / sizeof kTabs[0]);

void addSection(std::vector<Json> &out, const std::string &title, const Json &rows, const std::string &kindDefault = {})
{
    if (!rows.is_array() || rows.empty())
        return;
    out.push_back(Json{{"_header", title}});
    for (const auto &r : rows) {
        Json x = r;
        if (!x.contains("kind") && !kindDefault.empty())
            x["kind"] = kindDefault;
        out.push_back(std::move(x));
    }
}

} // namespace

// --- the pick-one overlay -----------------------------------------------------------------------------

void App::openMenu(const std::string &title, std::vector<MenuItem> items)
{
    m_menuTitle = title;
    m_menu = std::move(items);
    m_menuSel = 0;
    while (m_menuSel < int(m_menu.size()) - 1 && (m_menu[size_t(m_menuSel)].heading || !m_menu[size_t(m_menuSel)].enabled))
        ++m_menuSel;
}

void App::drawMenu()
{
    const int W = m_screen.cols(), H = m_screen.rows();
    int w = displayWidth(m_menuTitle) + 6;
    for (const auto &it : m_menu)
        w = std::max(w, displayWidth(it.label) + 8);
    w = std::min(W - 2, w);
    const int h = std::min(H - 2, int(m_menu.size()) + 2);
    const Rect box{(W - w) / 2, std::max(1, (H - h) / 2), w, h};
    // Scroll so the selection stays visible in a tall menu.
    const int first = std::clamp(m_menuSel - (h - 2) + 1, 0, std::max(0, int(m_menu.size()) - (h - 2)));
    m_images->addOccluder(box);
    m_screen.fill(box, Style{});
    m_screen.box(box, Style{}.withFg(m_theme.rule));
    m_screen.text(box.x + 2, box.y, " " + m_menuTitle + " ", Style{}.with(AttrBold), w - 4);
    for (int j = 0; j < h - 2; ++j) {
        const int i = first + j;
        if (i >= int(m_menu.size()))
            break;
        const MenuItem &mi = m_menu[size_t(i)];
        const bool sel = i == m_menuSel && !mi.heading;
        const Rect row{box.x + 1, box.y + 1 + j, w - 2, 1};
        if (sel)
            m_screen.fill(row, Style{}.withBg(m_theme.selBg));
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        if (mi.heading) {
            m_screen.text(row.x + 1, row.y, mi.label, Style{}.withFg(m_theme.dim).with(AttrBold), w - 4);
            continue;
        }
        m_screen.text(row.x + 1, row.y, mi.key ? std::string(1, char(mi.key)) : std::string(" "), base.withFg(m_theme.accent), 1);
        m_screen.text(row.x + 3, row.y, mi.label, !mi.enabled ? base.withFg(m_theme.dim) : sel ? base.with(AttrBold) : base, w - 6);
        if (!mi.enabled)
            continue;
        m_hits.push_back({row, [this, i](const InputEvent &e) {
                              if (e.button != 0)
                                  return;
                              auto fn = m_menu[size_t(i)].fn;
                              m_menu.clear();
                              if (fn)
                                  fn();
                          }});
    }
    // A click outside closes it.
    m_hits.insert(m_hits.begin(), Hit{{0, 0, W, H}, [this](const InputEvent &e) {
                                          if (e.button == 0)
                                              m_menu.clear();
                                      }});
}

bool App::handleMenu(const InputEvent &e)
{
    const int n = int(m_menu.size());
    auto usable = [this](int i) { return i >= 0 && i < int(m_menu.size()) && m_menu[size_t(i)].enabled && !m_menu[size_t(i)].heading; };
    auto step = [&](int dir) {
        int i = m_menuSel + dir;
        while (i >= 0 && i < n && !usable(i))
            i += dir;
        if (i >= 0 && i < n)
            m_menuSel = i;
    };
    auto run = [this](int i) {
        auto fn = m_menu[size_t(i)].fn;
        m_menu.clear();
        if (fn)
            fn();
    };
    if (e.key == KeyEscape || e.key == 'q') {
        m_menu.clear();
    } else if (e.key == KeyDown || e.key == 'j') {
        step(1);
    } else if (e.key == KeyUp || e.key == 'k') {
        step(-1);
    } else if (e.key == KeyEnter) {
        if (usable(m_menuSel))
            run(m_menuSel);
    } else {
        for (int i = 0; i < n; ++i)
            if (usable(i) && m_menu[size_t(i)].key && m_menu[size_t(i)].key == e.key) {
                run(i);
                break;
            }
    }
    return true;
}

void App::openSortMenu(const std::string &page)
{
    const Json &opts = jget(m_store.prop("sortOptionsAll"), page);
    if (!opts.is_array() || opts.empty()) {
        showMessage("Nothing to sort here.");
        return;
    }
    const Json &cur = jget(m_store.prop("sorts"), page);
    std::vector<MenuItem> items;
    int sel = 0;
    for (const auto &o : opts) {
        const std::string key = jstr(o, "key");
        const bool on = key == jstr(cur, "key");
        std::string label = sanitize(jstr(o, "text"));
        if (on) {
            label += jbool(cur, "asc") ? "  ▲" : "  ▼";
            sel = int(items.size());
        }
        items.push_back({label, 0, [this, page, key] { m_ipc.call("chooseSort", Json{{"page", page}, {"key", key}}); }});
    }
    openMenu("Sort by", std::move(items));
    m_menuSel = sel;
}

void App::openPlayViewMenu(const std::string &page)
{
    auto how = [this, page](const std::string &h) {
        return [this, page, h] {
            if (page == "albums")
                m_ipc.call("playAlbumsView", Json{{"how", h}});
            else
                m_ipc.call("playBrowserView", Json{{"page", page}, {"how", h}});
            showMessage("Playing everything in view", 3000);
        };
    };
    std::vector<MenuItem> items = {{"Play now", 'p', how("now")}, {"Shuffle", 's', how("shuffle")}, {"Add next", 'n', how("next")}, {"Queue", 'q', how("queue")}};
    if (page != "albums")
        items.push_back({"Start radio", 'r', how("radio")});
    openMenu("Play everything in view", std::move(items));
}

// --- generic rows --------------------------------------------------------------------------------------

void App::drawRows(const Rect &r, ListState &st, int count, const std::function<const Json &(int)> &rowAt, const std::function<void(const Json &)> &activate)
{
    st.clamp(count, r.h);
    for (int i = 0; i < r.h && st.top + i < count; ++i) {
        const int idx = st.top + i;
        const Json &row = rowAt(idx);
        const int y = r.y + i;
        if (row.contains("_header")) {
            m_screen.text(1, y, sanitize(jstr(row, "_header")), Style{}.with(AttrBold).withFg(m_theme.accent), r.w - 2);
            continue;
        }
        const bool sel = idx == st.sel;
        listRow({0, y, r.w, 1}, sel, st, idx, [activate, copy = row] { activate(copy); });
        const Style base = sel ? Style{}.withBg(m_theme.selBg) : Style{};
        if (row.is_null() || (row.is_object() && row.empty())) {
            m_screen.text(2, y, "…", base.withFg(m_theme.dim));
            continue;
        }
        const bool played = jbool(row, "played");
        std::string title = str(row, "title");
        if (title.empty())
            title = str(row, "name");
        std::string sub = str(row, "subtitle");
        if (sub.empty())
            sub = str(row, "artist");
        if (!str(row, "albumTitle").empty() && jstr(row, "kind") == "track")
            sub += (sub.empty() ? "" : " · ") + str(row, "albumTitle");
        std::string trail = str(row, "when");
        if (trail.empty())
            trail = str(row, "trailing");
        if (m_browseTab == 1 && m_drillModel.empty() && !str(row, "playedText").empty())   // HM-71: "x% / m:ss" played of the length
            trail += (trail.empty() ? "" : "  ") + str(row, "playedText");
        if (trail.empty() && m_drillKind == "tag" && !str(row, "kind").empty())   // DT-103: a tag holds items of every kind
            trail = str(row, "kind") == "work" ? "composition" : str(row, "kind");
        if (!str(row, "section").empty() && jstr(row, "kind") == "track" && jstr(row, "playedAt") != "")
            trail = str(row, "section") + " " + trail;
        const int tw = displayWidth(trail);
        const int avail = r.w - 4 - (tw ? tw + 2 : 0);
        const int titleW = std::min(avail, std::max(avail / 2, displayWidth(title)));
        int x = 2;
        if (isMarked(jstr(row, "oid")))
            m_screen.text(0, y, "✓", base.withFg(m_theme.accent).with(AttrBold));
        if (played)
            x += m_screen.text(x, y, "✓ ", base.withFg(m_theme.dim));
        const Style ts = played ? base.withFg(m_theme.dim) : sel ? base.with(AttrBold) : base;
        // Roon's track row marks: unavailable / corrupt, Live, favorite, ban, Listen Later.
        std::string tmarks;
        if (jget(row, "available").is_boolean() && !jbool(row, "available"))
            tmarks += " Unavailable";
        if (jbool(row, "corrupt"))
            tmarks += " Corrupt";
        if (jbool(row, "isLive") && title.find("Live") == std::string::npos)
            tmarks += " Live";
        if (jbool(row, "favorite"))
            tmarks += " ♥";
        if (jbool(row, "banned"))
            tmarks += " ⊘";
        if (jbool(row, "listenLater"))
            tmarks += " ⏲";
        const int used0 = m_screen.text(x, y, client2::truncateCols(title, std::max(1, titleW - (x - 2))), ts);
        int used = used0;
        if (!tmarks.empty() && used0 + displayWidth(tmarks) < titleW - (x - 2))
            used += m_screen.text(x + used0, y, tmarks, base.withFg(m_theme.accent));
        if (!sub.empty() && avail - used - (x - 2) > 4)
            m_screen.text(x + used + 2, y, client2::truncateCols(sub, avail - used - (x - 2) - 2), base.withFg(m_theme.dim));
        if (tw)
            m_screen.text(r.w - tw - 2, y, trail, base.withFg(m_theme.dim));
    }
}

// --- Browse ---------------------------------------------------------------------------------------------

std::string App::browsePage() const
{
    return m_drillModel.empty() ? std::string(kTabs[m_browseTab].page) : std::string();
}

int App::browseCount()
{
    if (!m_drillModel.empty()) {
        const client2::Model *m = m_store.findModel(m_drillModel);
        return m ? m->count() : 0;
    }
    if (m_browseTab == 0) {
        m_browseFlat.clear();
        const Json &h = m_store.prop("home");
        m_browseFlat.push_back(Json{{"_header", jstr(h, "greeting").empty() ? std::string("Home") : jstr(h, "greeting")}});
        if (arcMode())
            arcHomeRows(m_browseFlat);
        // Every kind of RecentItem (album, show, track, artist, work, playlist, tag, station, genre), newest first.
        addSection(m_browseFlat, "Recent activity: played", jget(jget(h, "recents"), "played").is_array() && !jget(jget(h, "recents"), "played").empty() ? jget(jget(h, "recents"), "played") : jget(h, "recentPlayed"));
        addSection(m_browseFlat, "Recent activity: added", jget(jget(h, "recents"), "added").is_array() && !jget(jget(h, "recents"), "added").empty() ? jget(jget(h, "recents"), "added") : jget(h, "recentAdded"));
        addSection(m_browseFlat, "Your Daily Mixes", jget(h, "mixes"), "mix");
        addSection(m_browseFlat, "New releases for you", jget(h, "newAlbums"), "album");
        addSection(m_browseFlat, "New singles for you", jget(h, "newSingles"), "album");
        addSection(m_browseFlat, "Playlists by Roon", jget(h, "roonPlaylists"), "playlist");
        const Json &radio = jget(h, "radio");
        addSection(m_browseFlat, jstr(radio, "recentHeading").empty() ? std::string("Recently played stations") : jstr(radio, "recentHeading"), jget(radio, "recent"), "station");
        addSection(m_browseFlat, jstr(radio, "localHeading").empty() ? std::string("Popular local stations") : jstr(radio, "localHeading"), jget(radio, "local"), "station");
        addSection(m_browseFlat, "Your recent artists", jget(h, "recentArtists"), "artist");
        addSection(m_browseFlat, "Genres for you", jget(h, "genresForYou"), "genre");
        addSection(m_browseFlat, "Recommended artists", jget(h, "recommendedArtists"), "artist");
        homeExtras(m_browseFlat);
        return int(m_browseFlat.size());
    }
    if (m_browseTab == 2) {
        // Listen Later: the waiting items, then the played ones under their own marker.
        m_browseFlat.clear();
        const client2::Model *m = m_store.findModel("list:listenlater");
        std::vector<Json> wait, done;
        for (int i = 0; m && i < m->count(); ++i)
            if (m->hasRow(i))
                (jbool(m->row(i), "played") ? done : wait).push_back(m->row(i));
        for (auto &r : wait)
            m_browseFlat.push_back(r);
        if (!done.empty()) {
            m_browseFlat.push_back(Json{{"_header", std::to_string(done.size()) + (done.size() == 1 ? " played item" : " played items")}});
            for (auto &r : done)
                m_browseFlat.push_back(r);
        }
        return int(m_browseFlat.size());
    }
    const client2::Model *m = m_store.findModel(kTabs[m_browseTab].model);
    return m ? m->count() : 0;
}

const Json &App::browseRow(int i)
{
    if (!m_drillModel.empty() || (m_browseTab != 0 && m_browseTab != 2)) {
        const client2::Model *m = m_store.findModel(m_drillModel.empty() ? kTabs[m_browseTab].model : m_drillModel);
        return m && i >= 0 && i < m->count() ? m->row(i) : kNullRow;
    }
    return i >= 0 && i < int(m_browseFlat.size()) ? m_browseFlat[size_t(i)] : kNullRow;
}

void App::browseLoad()
{
    m_browse = {};
    if (m_browseTab == 0)
        m_browse.sel = 1;   // row 0 is the greeting
    m_drillModel.clear();
    m_browseFilter.clear();
    const TabSpec &t = kTabs[m_browseTab];
    if (m_browseTab == 0)
        m_ipc.call("loadHome");
    if (*t.list)
        m_ipc.call("loadList", Json{{"name", t.list}});
}

void App::browseOpenRow(const Json &row)
{
    const std::string kind = jstr(row, "kind");
    if (row.contains("_header"))
        return;
    if (kind == "action") {
        homeAction(jstr(row, "action"), row);
        return;
    }
    if (!m_drillModel.empty()) {
        if (kind == "album" || kind == "show")
            openAlbum(jstr(row, "key"));
        else if (kind == "artist")
            openArtist(jstr(row, "key"));
        else if (m_drillKind == "playlist")
            m_ipc.call("playPlaylist", Json{{"how", "now"}, {"from", jstr(row, "key")}, {"playlist", ""}});
        else
            playItem(row, "track", "now");
        return;
    }
    if (kind == "album" || kind == "show") {
        openAlbum(jstr(row, "key"));
    } else if (kind == "artist" || kind == "composer") {
        openArtist(jstr(row, "key"));
    } else if (kind == "track") {
        playItem(row, "track", "now");
    } else if (kind == "playlist" && m_browseTab != 5) {
        playItem(row, "playlist", "now");
    } else if (kind == "mix") {
        playItem(row, "mix", "now");
    } else if (m_browseTab == 3 || kind == "genre") {
        // A genre opens as its album list.
        const std::string name = jstr(row, "key").empty() ? jstr(row, "title") : jstr(row, "key");
        m_drillModel = "library:genreAlbums";
        m_drillKind = "genre";
        m_drillKey = name;
        m_drillTitle = sanitize(jstr(row, "title").empty() ? name : jstr(row, "title"));
        m_browse = {};
        m_ipc.call("openGenre", Json{{"name", name}});
        m_ipc.call("genreAlbums", Json{{"name", name}});
    } else if (m_browseTab == 4) {
        m_drillModel = "list:tagItems";
        m_drillKind = "tag";
        m_drillKey = jstr(row, "key");
        m_drillTitle = sanitize(jstr(row, "title"));
        m_browse = {};
        m_ipc.call("openTag", Json{{"id", m_drillKey}});
    } else if (m_browseTab == 5) {
        m_drillModel = "list:playlist";
        m_drillKind = "playlist";
        m_drillKey = jstr(row, "oid");
        m_drillTitle = sanitize(jstr(row, "title"));
        m_browse = {};
        m_ipc.call("openPlaylist", Json{{"oid", m_drillKey}});
    } else if (m_browseTab == 2) {
        // Listen Later items that aren't albums or tracks go through Roon's own row action.
        m_ipc.call("activateRow", row);
    } else {
        m_ipc.call("activateRow", row);
    }
}

void App::browsePlay(const std::string &how)
{
    // The whole open genre / tag / playlist (the header's play split).
    if (m_drillKind == "genre")
        m_ipc.call("playGenre", Json{{"name", m_drillKey}, {"how", how}});
    else if (m_drillKind == "tag")
        m_ipc.call("playTag", Json{{"id", m_drillKey}, {"how", how}});
    else if (m_drillKind == "playlist")
        m_ipc.call("playPlaylist", Json{{"how", how}, {"from", ""}, {"playlist", m_drillKey}});
    showMessage("Playing " + m_drillTitle, 3000);
}

void App::drawBrowse(const Rect &r)
{
    const Style dim = Style{}.withFg(m_theme.dim);
    // Tab line.
    int x = 1;
    for (int i = 0; i < kTabCount; ++i) {
        if (i == 1 && !feature("history"))
            continue;
        const bool on = i == m_browseTab;
        const int w = m_screen.text(x, r.y, kTabs[i].name, on ? Style{}.withFg(m_theme.accent).with(AttrBold | AttrUnderline) : dim);
        m_hits.push_back({{x, r.y, w, 1}, [this, i](const InputEvent &e) {
                              if (e.button == 0 && m_browseTab != i) {
                                  m_browseTab = i;
                                  browseLoad();
                              }
                          }});
        x += w + 3;
    }
    const TabSpec &t = kTabs[m_browseTab];
    const bool drill = !m_drillModel.empty();
    // Second line: title and counts, filter, sort.
    const int count = browseCount();
    std::string line;
    if (drill) {
        line = "‹ " + m_drillTitle + (count ? "  " + std::to_string(count) + (count == 1 ? " item" : " items") : std::string()) + "   V play  i info" + (m_drillKind == "playlist" ? "  J/K move" : "") + "  Esc back";
    } else if (m_browseTab == 0) {
        line = "";
    } else {
        const client2::Model *m = m_store.findModel(t.model);
        const int total = m && m->known ? m->total : 0;
        switch (m_browseTab) {
        case 1: line = std::to_string(total) + (total == 1 ? " play" : " plays"); break;
        case 2: {
            int waiting = 0;
            for (const auto &rw : m_browseFlat)
                if (!rw.contains("_header") && !jbool(rw, "played"))
                    ++waiting;
            line = waiting == 0 && total == 0 ? "No items" : std::to_string(waiting) + (waiting == 1 ? " item" : " items");
            line += "   p played  b back to my list  u mark all as unplayed  x clear all played";
            break;
        }
        case 3: line = std::to_string(total) + (total == 1 ? " genre" : " genres"); break;
        case 4: line = std::to_string(total) + (total == 1 ? " tag" : " tags") + "   / filter  O owner and sort  c new tag  v select"; break;
        default: line = std::to_string(total) + (total == 1 ? " playlist" : " playlists"); break;
        }
        const Json &sort = jget(m_store.prop("sorts"), t.page);
        for (const auto &o : jget(m_store.prop("sortOptionsAll"), t.page))
            if (jstr(o, "key") == jstr(sort, "key"))
                line += "   " + sanitize(jstr(o, "button")) + (jbool(sort, "asc") ? " ▲" : " ▼") + "  o";
        if (m_browseTab == 1 || m_browseTab == 3)
            line += "   / filter";
    }
    if (m_browseFilterEditing)
        line = "Filter: " + m_browseFilter + "█";
    else if (!drill && (m_browseTab == 1 || m_browseTab == 3)) {
        const std::string f = jstr(jget(m_store.prop("browserViews"), t.page), "filter");
        if (!f.empty())
            line = "Filter: " + sanitize(f) + "  (Esc clears)   " + line;
    }
    m_screen.text(1, r.y + 1, client2::truncateCols(line, r.w - 2), m_browseFilterEditing ? Style{}.withFg(m_theme.accent) : dim);
    if (!drill && *t.page && m_browseTab != 1)
        m_hits.push_back({{1, r.y + 1, std::min(r.w - 2, displayWidth(line)), 1}, [this](const InputEvent &e) {
                              if (e.button == 0)
                                  openSortMenu(kTabs[m_browseTab].page);
                          }});
    const Rect body{0, r.y + 3, r.w, r.h - 3};
    if (drill && m_drillKind == "tag") {   // DT-100: Roon's load, not-found and error states of a tag
        const Json &ti = m_store.prop("tagInfo");
        const std::string state = jstr(ti, "id") == m_drillKey ? jstr(ti, "state") : std::string();
        if (state == "notfound" || state == "error" || jbool(ti, "smart")) {
            m_screen.text(2, body.y, state == "notfound" ? "This tag was not found in your library." : state == "error" ? "Roon couldn\u2019t open this tag (" + sanitize(jstr(ti, "status")) + ")." : "Roon fills this smart tag from its rules. Play it to hear what it holds right now.",
                          state == "ready" || state.empty() ? dim : Style{}.withFg(m_theme.red), r.w - 4);
            return;
        }
    }
    if (drill && m_drillKind == "playlist") {   // DT-107: a deleted playlist or one that failed to load
        const Json &pi = m_store.prop("playlistInfo");
        const std::string st = jstr(pi, "oid") == m_drillKey ? jstr(pi, "status") : std::string();
        if (st == "Deleted" || st == "Error") {
            m_screen.text(2, body.y, !jstr(pi, "statusText").empty() ? sanitize(jstr(pi, "statusText")) : st == "Deleted" ? "This playlist has been deleted." : "The playlist could not be loaded.", Style{}.withFg(m_theme.red), r.w - 4);
            return;
        }
    }
    const client2::Model *m = m_store.findModel(drill ? m_drillModel : std::string(t.model));
    if (m_browseTab != 0 && (!m || !m->known || (!count && m->loading))) {
        m_screen.text(2, body.y, "Loading…", dim);
        return;
    }
    if (!count) {
        const char *empty = drill ? "Nothing here." : m_browseTab == 1 ? "What you listen to shows up here." : m_browseTab == 2 ? "You're all caught up. Go find more stuff to add to Listen Later."
                            : m_browseTab == 3 ? "No genres." : m_browseTab == 4 ? "No tags." : m_browseTab == 5 ? "No playlists." : "Nothing on Home yet.";
        m_screen.text(2, body.y, empty, dim);
        return;
    }
    scrollTarget(body, m_browse, count);
    if (m)
        m_store.ensureRows(drill ? m_drillModel : std::string(t.model), m_browse.top, body.h + 10);
    drawRows(body, m_browse, count, [this](int i) -> const Json & { return browseRow(i); }, [this](const Json &row) { browseOpenRow(row); });
}

bool App::handleBrowse(const InputEvent &e)
{
    const int k = e.key;
    const bool ctrl = e.mods & ModCtrl;
    const bool drill = !m_drillModel.empty();
    const int pageH = std::max(1, m_screen.rows() - 10);
    const int count = browseCount();
    if (!m_browseFlat.empty() && !drill && (m_browseTab == 0 || m_browseTab == 2) && m_browse.sel >= count)
        m_browse.sel = std::max(0, count - 1);
    // Tabs.
    if (!drill && (k == KeyLeft || k == 'h' || k == KeyRight || k == 'l')) {
        const int step = (k == KeyRight || k == 'l') ? 1 : kTabCount - 1;
        m_browseTab = (m_browseTab + step) % kTabCount;
        if (m_browseTab == 1 && !feature("history"))
            m_browseTab = (m_browseTab + step) % kTabCount;
        browseLoad();
        return true;
    }
    if (k == KeyEscape || k == KeyBackspace) {
        if (drill) {
            m_drillModel.clear();
            m_drillKind.clear();
            m_browse = {};
            return true;
        }
        if (m_browseTab == 1 || m_browseTab == 3) {
            if (!jstr(jget(m_store.prop("browserViews"), kTabs[m_browseTab].page), "filter").empty()) {
                m_browseFilter.clear();
                Json v = jget(m_store.prop("browserViews"), kTabs[m_browseTab].page);
                v["filter"] = "";
                m_ipc.call("browserView", Json{{"page", kTabs[m_browseTab].page}, {"view", v}});
                return true;
            }
        }
        return false;
    }
    if (k == '/' && !drill && (m_browseTab == 1 || m_browseTab == 3)) {
        m_browseFilterEditing = true;
        m_browseFilter = jstr(jget(m_store.prop("browserViews"), kTabs[m_browseTab].page), "filter");
        return true;
    }
    if (!drill && m_browseTab == 4 && (k == '/' || k == 'O')) {   // LB-89 filter, LB-90 owner and shared tags, sort
        const Json tv = m_store.prop("tagsView").is_object() ? m_store.prop("tagsView") : Json::object();
        if (k == '/') {
            openPrompt("Filter tags", jstr(tv, "filter"), [this](const std::string &t) { m_ipc.setProp("tagsView", Json{{"filter", base::trimmed(t)}}); });
            return true;
        }
        std::vector<MenuItem> items;
        items.push_back({"Tags of", 0, nullptr, true, true});
        items.push_back({"  My Tags", 0, [this] { m_ipc.setProp("tagsView", Json{{"profile", ""}}); }});
        for (const auto &p : m_store.prop("profiles"))
            if (jstr(p, "id") != m_store.propStr("profileId"))
                items.push_back({"  " + sanitize(jstr(p, "name")), 0, [this, id = jstr(p, "id")] { m_ipc.setProp("tagsView", Json{{"profile", id}}); }});
        const bool shared = !tv.contains("shared") || jbool(tv, "shared");
        items.push_back({std::string(shared ? "[x] " : "[ ] ") + "Shared Tags", 's', [this, shared] { m_ipc.setProp("tagsView", Json{{"shared", !shared}}); }});
        items.push_back({"Sort by", 0, nullptr, true, true});
        for (const auto &[label, key] : std::vector<std::pair<const char *, const char *>>{{"Name", "name"}, {"Date created", "created"}, {"Date modified", "modified"}})
            items.push_back({std::string("  ") + label, 0, [this, key = std::string(key)] { m_ipc.setProp("tagsView", Json{{"sort", key}}); }});
        openMenu("Tags", std::move(items));
        return true;
    }
    if (k == 'o' && !drill && *kTabs[m_browseTab].page && m_browseTab != 1) {
        openSortMenu(kTabs[m_browseTab].page);
        return true;
    }
    if (k == 'V' && drill) {
        const std::string kind = m_drillKind;
        auto how = [this](const std::string &h) { return [this, h] { browsePlay(h); }; };
        std::vector<MenuItem> items = {{"Play now", 'p', how("now")}, {"Shuffle", 's', how("shuffle")}, {"Add next", 'n', how("next")}, {"Queue", 'q', how("queue")}};
        if (kind != "playlist")
            items.push_back({"Start radio", 'r', how("radio")});
        openMenu("Play " + m_drillTitle, std::move(items));
        return true;
    }
    if (k == 'i' && drill) {
        openDrillInfo();
        return true;
    }
    if (k == 'F' && !drill && m_browseTab == 5) {
        openPlaylistFolders();
        return true;
    }
    if (k == 'c' && !drill && (m_browseTab == 4 || m_browseTab == 5)) {
        const bool tag = m_browseTab == 4;
        openPrompt(tag ? "New tag" : "New playlist", "", [this, tag](const std::string &n) {
            if (base::trimmed(n).empty())
                return;
            if (tag)
                m_ipc.call("createTag", Json{{"name", base::trimmed(n)}, {"forAlbum", false}});
            else
                m_ipc.call("createPlaylist", Json{{"name", base::trimmed(n)}});
        });
        return true;
    }
    if (k == 'o' && drill) {
        openItemMenu(m_drillKind, "", Json{{"context", m_drillKind == "tag" ? "tagItem" : "grid"}, {"title", m_drillTitle}});
        return true;
    }
    if (!drill && m_browseTab == 2 && (k == 'p' || k == 'b')) {   // HM-64: "Jump to played items" / "Back to my list"
        int header = -1;
        for (int i = 0; i < int(m_browseFlat.size()); ++i)
            if (m_browseFlat[size_t(i)].contains("_header"))
                header = i;
        if (k == 'p' && header >= 0 && m_browse.sel < header)
            m_browse.sel = std::min(count - 1, header + 1);
        else if (k == 'b' && header >= 0 && m_browse.sel > header)
            m_browse.sel = 0;
        else
            showMessage(header < 0 ? "No played items." : k == 'p' ? "You are already in the played items." : "You are already at the top of your list.", 2500);
        return true;
    }
    if (k == 'u' && !drill && m_browseTab == 2) {
        m_ipc.call("listenLaterMarkAllUnplayed");
        return true;
    }
    if (k == 'x' && !drill && m_browseTab == 2) {
        m_ipc.call("listenLaterClearPlayed");
        return true;
    }
    // DT-116: J / K move a playlist's row down / up (the drag handle), when the playlist can be edited by hand.
    if ((k == 'J' || k == 'K') && drill && m_drillKind == "playlist" && jbool(m_store.prop("playlistInfo"), "editable") && !jbool(m_store.prop("playlistInfo"), "smart")) {
        const int to = m_browse.sel + (k == 'J' ? 1 : -1);
        if (to >= 0 && to < count && m_browse.sel < count) {
            const std::string from = jstr(browseRow(m_browse.sel), "key"), on = jstr(browseRow(to), "key");
            if (!from.empty() && !on.empty()) {
                m_ipc.call("movePlaylistItem", Json{{"item", from}, {"on", on}});
                m_browse.sel = to;
            }
        }
        return true;
    }
    // Movement.
    auto skip = [&](int dir) {
        while (m_browse.sel >= 0 && m_browse.sel < count && browseRow(m_browse.sel).contains("_header")) {
            if (m_browse.sel + dir < 0 || m_browse.sel + dir >= count)
                dir = -dir;
            m_browse.sel += dir;
        }
    };
    const int before = m_browse.sel;
    if (k == KeyDown || k == 'j')
        m_browse.move(1, count);
    else if (k == KeyUp || k == 'k')
        m_browse.move(-1, count);
    else if (k == KeyPageDown || (ctrl && k == 'd'))
        m_browse.move(pageH, count);
    else if (k == KeyPageUp || (ctrl && k == 'u'))
        m_browse.move(-pageH, count);
    else if (k == 'g' || k == KeyHome)
        m_browse.sel = 0;
    else if (k == 'G' || k == KeyEnd)
        m_browse.sel = std::max(0, count - 1);
    else
        goto actions;
    skip(m_browse.sel >= before ? 1 : -1);
    return true;
actions:
    if (m_browse.sel >= count)
        return false;
    const Json &row = browseRow(m_browse.sel);
    if (row.contains("_header") || row.is_null())
        return false;
    if (k == KeyEnter) {
        browseOpenRow(row);
        return true;
    }
    if (k == 'i' && jstr(row, "kind") == "mix") {
        openMix(jstr(row, "oid"));
        return true;
    }
    std::string how;
    switch (k) {
    case 'P': how = "now"; break;
    case 'N': how = "next"; break;
    case 'Q': how = "queue"; break;
    case 'S': how = "shuffle"; break;
    case 'R': how = "radio"; break;
    default: break;
    }
    if (!how.empty()) {
        std::string kind = jstr(row, "kind");
        if (kind.empty())
            kind = m_browseTab == 3 ? "genre" : m_browseTab == 4 ? "tag" : m_browseTab == 5 ? "playlist" : m_browseTab == 1 ? "track" : "";
        if (kind == "show")
            kind = "album";
        if (kind == "composer")
            kind = "artist";
        if (m_browseTab == 4 && !drill)
            kind = "tag";
        if (m_browseTab == 5 && !drill)
            kind = "playlist";
        if (m_browseTab == 3 && !drill)
            kind = "genre";
        if (kind == "genre" || kind == "tag") {
            if (how == "radio") {
                showMessage("Roon can't start radio from here.");
                return true;
            }
        }
        if (kind == "album" || kind == "artist" || kind == "track" || kind == "playlist" || kind == "mix" || kind == "genre" || kind == "tag" || kind == "work")
            playItem(row, kind, how);
        return true;
    }
    return false;
}

} // namespace loom::tui
