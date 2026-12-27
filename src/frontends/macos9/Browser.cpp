#include "Browser.h"

#include "App.h"
#include "Text.h"

#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const int kHeader = 34, kSecond = 28, kStatus = 17, kSources = 160;

std::function<std::string(const Json &)> field(const char *name)
{
    return [name](const Json &row) { return jstr(row, name); };
}

std::string number(const Json &row, const char *name)
{
    const int n = jint(row, name);
    return n > 0 ? std::to_string(n) : std::string();
}

Column length() { return {"Time", 46, [](const Json &r) { return clock(jint(r, "length")); }, "length", teFlushRight}; }

} // namespace

struct Browser::Spec {
    std::string page, title, model;
    std::string singular, plural;         // for the status line
    std::string kind;                     // what a row opens
    std::string sorts;                    // the page of `sorts`, `browserViews` and `browserJump`; empty: none
    std::string list;                     // loadList, when the rows aren't there by themselves
    std::vector<Column> columns = {};     // none: a grid
    std::string empty = "Nothing here yet";
};

const std::vector<Browser::Spec> &Browser::specs()
{
    static const std::vector<Spec> all = {
        {"albums", "Albums", "albums", "album", "albums", "album", "albums", "", {}, "No albums"},
        {"artists", "Artists", "artists", "artist", "artists", "artist", "artists", "", {}, "No artists"},
        {"composers", "Composers", "library:composers", "composer", "composers", "artist", "composers", "", {}, "No composers"},
        {"genres", "Genres", "list:genres", "genre", "genres", "genre", "genres", "genres", {}, "No genres"},
        {"tags", "Tags", "list:tags", "tag", "tags", "tag", "tags", "tags", {}, "No tags"},
        {"playlists", "Playlists", "playlists", "playlist", "playlists", "playlist", "playlists", "", {}, "No playlists"},
        {"myliveradio", "My Live Radio", "list:myliveradio", "station", "stations", "station", "", "myliveradio", {}, "No stations"},
        {"tracks", "Tracks", "library:tracks", "track", "tracks", "track", "tracks", "",
         {{"Track", 170, field("title"), "title"},
          length(),
          {"Album Artist", 120, field("artist"), "album_artist"},
          {"Album", 140, field("albumTitle"), "album"},
          {"Date", 60, field("date"), "date"},
          {"Plays", 36, [](const Json &r) { return number(r, "plays"); }, "plays", teFlushRight}},
         "No tracks"},
        {"compositions", "Compositions", "library:works", "composition", "compositions", "work", "works", "",
         {{"Composition", 190, field("title"), "title"},
          {"Composer", 130, field("subtitle"), "composer"},
          {"Date", 60, field("date"), "date"},
          {"Form", 90, field("form"), "form"},
          {"Recordings", 64, [](const Json &r) { const std::string t = jstr(r, "trailing"); return t.substr(0, t.find(' ')); }, "recordings", teFlushRight}},
         "No compositions"},
        {"history", "History", "library:history", "play", "plays", "track", "", "",
         {{"Track", 180, field("title")},
          {"Artist", 130, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 130, field("albumTitle")},
          {"Played", 110, [](const Json &r) { return firstOf(r, {"when", "trailing"}); }}},
         "Nothing has been played yet"},
        {"listenlater", "Listen Later", "list:listenlater", "item", "items", "", "", "listenlater",
         {{"Name", 200, field("title")}, {"Artist", 160, [](const Json &r) { return firstOf(r, {"subtitle", "artist"}); }}, {"Kind", 80, field("kind")}},
         "Nothing saved for later"},
        {"folders", "Folders", "list:folderRoots", "folder", "folders", "folder", "", "folders",
         {{"Name", 220, [](const Json &r) { return firstOf(r, {"title", "name"}); }}, {"Path", 220, field("path")}},
         "No folders"},
        {"playlist", "Playlist", "list:playlist", "track", "tracks", "track", "", "",
         {{"#", 28, field("number"), {}, teFlushRight},
          {"Track", 180, field("title")},
          {"Time", 46, [](const Json &r) { return clock(jint(r, "length")); }, {}, teFlushRight},
          {"Artist", 120, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 130, [](const Json &r) { return firstOf(r, {"albumTitle", "album"}); }}},
         "This playlist is empty"},
        {"mix", "Daily Mix", "list:mixItems", "track", "tracks", "track", "", "",
         {{"Track", 200, field("title")},
          {"Time", 46, [](const Json &r) { return clock(jint(r, "length")); }, {}, teFlushRight},
          {"Artist", 140, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 140, [](const Json &r) { return firstOf(r, {"albumTitle", "album"}); }}},
         "This mix is empty"},
        {"folder", "Folder", "list:folderItems", "item", "items", "", "", "",
         {{"Name", 220, [](const Json &r) { return firstOf(r, {"title", "name"}); }},
          {"Artist", 140, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 140, [](const Json &r) { return firstOf(r, {"albumTitle", "album"}); }},
          {"Time", 46, [](const Json &r) { return clock(jint(r, "length")); }, {}, teFlushRight}},
         "This folder is empty"},
    };
    return all;
}

const Browser::Spec *Browser::spec(const std::string &page)
{
    for (const Spec &s : specs())
        if (s.page == page)
            return &s;
    return nullptr;
}

Browser::Browser(Rect where) : Window(Kind::Document, "Loom", where), m_pages([this] { remake(); })
{
    minWidth = 420;
    minHeight = 220;
    m_back = add<BevelButton>(Glyph::Back, [this] { back(); });
    m_forward = add<BevelButton>(Glyph::Forward, [this] { forward(); });
    m_heading = add<Label>(kThemeEmphasizedSystemFont);
    m_search = add<TextField>();
    m_search->entered = [this] { go("search", Json{{"terms", m_search->text()}}); };
    m_sortLabel = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_sortLabel->set("Sort by:");
    m_sort = add<PopUp>([this](int i) {
        if (m_spec && i >= 0 && i < int(m_sortKeys.size()))
            Backend::get().call("chooseSort", Json{{"page", m_spec->sorts}, {"key", m_sortKeys[size_t(i)]}});
    });
    m_filterLabel = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_filterLabel->set("Filter:");
    m_filter = add<TextField>();
    m_filterSoon.setSingleShot(true);
    m_filterSoon.setInterval(400);
    m_filterSoon.setCallback([this] { filter(m_filter->text()); });
    m_filter->changed = [this] { m_filterSoon.start(); };
    m_filter->entered = [this] {
        m_filterSoon.stop();
        filter(m_filter->text());
    };
    m_list = add<SourceList>();
    m_list->open = [this](const Source &s, bool apart) { App::get().open(s.id.substr(0, s.id.starts_with("playlist:") ? 8 : std::string::npos), s.args, apart); };
    m_grid = add<Grid>();
    m_grid->show(false);
    m_grid->cell = cellOf;
    m_grid->open = [this](int i, bool apart) { openRow(m_grid->rows.row(i), m_spec ? m_spec->kind : "", apart); };
    m_grid->selectionChanged = [this] { status(); };
    m_grid->jump = [this](const std::string &typed) { jump(typed); };
    m_grid->rows.reset.connect(m_life, [this] { status(); });
    m_grid->rows.changed.connect(m_life, [this](int, int) { status(); });
    m_page = add<Page>();
    m_page->show(false);
    m_page->selectionChanged = [this] { status(); };
    m_status = add<Label>(kThemeSmallSystemFont, teCenter);
    m_unsay.setSingleShot(true);
    m_unsay.setCallback([this] {
        m_said.clear();
        status();
    });
    Backend::get().changed.connect(m_life, [this](const std::set<std::string> &names) { changed(names); });
    m_playlists.setModel("railPlaylists");
    m_playlists.reset.connect(m_life, [this] { fillSources(); });
    m_playlists.changed.connect(m_life, [this](int, int) { fillSources(); });
    fillSources();
}

// ---- places

void Browser::go(const std::string &page, const Json &args)
{
    if (m_at >= 0) {
        if (m_place.page == page && m_place.args == args)
            return;
        m_history[size_t(m_at)].offset = offset();
    }
    m_history.resize(size_t(m_at + 1));
    m_history.push_back({page, args});
    ++m_at;
    showPlace(m_history.back());
}

void Browser::back()
{
    if (!canBack())
        return;
    m_history[size_t(m_at)].offset = offset();
    showPlace(m_history[size_t(--m_at)]);
}

void Browser::forward()
{
    if (!canForward())
        return;
    m_history[size_t(m_at)].offset = offset();
    showPlace(m_history[size_t(++m_at)]);
}

void Browser::showPlace(const Place &p)
{
    m_place = p;
    m_spec = spec(p.page);
    m_back->enable(canBack());
    m_forward->enable(canForward());
    if (p.page == "search")
        m_search->set(jstr(p.args, "terms"));
    m_list->mark(p.page == "playlist" ? "playlist:" + jstr(p.args, "oid") : p.page);
    if (m_table)
        m_table->show(false);
    m_table = nullptr;
    const bool blocks = Pages::has(p.page);
    m_page->restart();
    m_pages.open(p.page, p.args);
    if (!blocks)
        load();
    const bool grid = m_spec && m_spec->columns.empty();
    if (m_spec && !grid) {
        Table *&t = m_tables[m_spec->page];
        if (!t) {
            t = add<Table>(m_spec->columns);
            t->open = [this](int i, bool apart) { openRow(m_table->rows.row(i), m_spec->kind, apart); };
            t->sort = [this](const std::string &key) { Backend::get().call("chooseSort", Json{{"page", m_spec->sorts}, {"key", key}}); };
            t->selectionChanged = [this] { status(); };
            t->jump = [this](const std::string &typed) { jump(typed); };
            t->dimmed = [](const Json &r) { return jget(r, "available").is_boolean() && !jbool(r, "available"); };
            t->rows.reset.connect(m_life, [this] { status(); });
            t->rows.changed.connect(m_life, [this](int, int) { status(); });
        }
        m_table = t;
        t->rows.setModel(m_spec->model);
    }
    if (grid) {
        m_grid->empty = m_spec->empty;
        for (const Source &s : m_sources)
            if (s.id == m_spec->page)
                m_grid->icon = s.icon;
        m_grid->rows.setModel(m_spec->model);
    } else {
        m_grid->rows.setList(Json::array());
    }
    m_grid->show(grid);
    m_page->show(blocks);
    if (m_table)
        m_table->show(true);
    layout();
    if (grid)
        m_grid->scrollTo(p.offset);
    focus(grid ? static_cast<View *>(m_grid) : blocks ? static_cast<View *>(m_page) : m_table);
    m_offset = p.offset;
    if (blocks)
        remake();
    changed({"sorts", "browserViews", "albumsView"});
    retitle();
    status();
    const Rect all = size();
    InvalWindowRect(ref(), &all);
}

int Browser::offset() const { return m_grid->shown() ? m_grid->offset() : m_page->shown() ? m_page->offset() : 0; }

// The blocks of the page as the backend has them now.
void Browser::remake()
{
    if (!Pages::has(m_place.page))
        return;
    m_page->empty = m_pages.waiting();
    m_page->set(m_pages.blocks());
    if (m_offset) {   // back to where the page was left, once it is long enough
        m_page->scrollTo(m_offset);
        if (m_page->offset() == m_offset)
            m_offset = 0;
    }
    retitle();
    status();
}

void Browser::load()
{
    Backend &b = Backend::get();
    if (Pages::has(m_place.page))
        m_pages.load();
    else if (m_place.page == "playlist")
        b.call("openPlaylist", m_place.args);
    else if (m_place.page == "mix")
        b.call("openMix", m_place.args);
    else if (m_place.page == "folder")
        b.call("openFolder", Json{{"location", jstr(m_place.args, "location")}, {"path", jstr(m_place.args, "path")}, {"filter", ""}});
    else if (m_spec && !m_spec->list.empty())
        b.call("loadList", Json{{"name", m_spec->list}});
}

void Browser::openRow(const Json &row, const std::string &kind, bool apart)
{
    if (m_place.page == "playlist" && !row.empty())
        Backend::get().call("playPlaylist", Json{{"how", "now"}, {"from", jstr(row, "key")}, {"playlist", ""}});
    else
        openItem(row, kind, apart);
}

void Browser::fillSources()
{
    const Backend &b = Backend::get();
    std::vector<Source> s = {{"", "Browse", Icon::Home, 0}, {"home", "Home", Icon::Home}, {"genres", "Genres", Icon::Genre}};
    if (const Json &services = b.prop("services"); services.is_array())
        for (const Json &v : services)
            s.push_back({"service:" + jstr(v, "id"), jstr(v, "name"), Icon::Service});
    s.push_back({"liveradio", "Live Radio", Icon::Radio});
    s.push_back({"listenlater", "Listen Later", Icon::Clock});
    s.push_back({"tags", "Tags", Icon::Tag});
    if (jbool(b.prop("features"), "history"))
        s.push_back({"history", "History", Icon::History});
    s.insert(s.end(), {{"", "My Library", Icon::Home, 0},
                       {"albums", "Albums", Icon::Album},
                       {"artists", "Artists", Icon::Artist},
                       {"tracks", "Tracks", Icon::Track},
                       {"composers", "Composers", Icon::Composer},
                       {"compositions", "Compositions", Icon::Work},
                       {"myliveradio", "My Live Radio", Icon::MyRadio},
                       {"folders", "Folders", Icon::Folder}});
    s.push_back({"playlists", "Playlists", Icon::Playlist, 0});
    m_playlists.want(0, m_playlists.count());
    for (int i = 0; i < m_playlists.count(); ++i) {
        const Json row = m_playlists.row(i);
        const std::string oid = jstr(row, "oid");
        if (!oid.empty())
            s.push_back({"playlist:" + oid, jstr(row, "title"), jbool(row, "smart") ? Icon::SmartPlaylist : Icon::Playlist, 1, Json{{"oid", oid}}});
    }
    if (s == m_sources)
        return;
    m_sources = s;
    m_list->set(std::move(s));
}

// ---- what the backend says

void Browser::changed(const std::set<std::string> &names)
{
    if (names.contains("services") || names.contains("features") || names.contains("railPlaylistsSort") || names.contains("internalLink"))
        fillSources();
    if (names.contains("playlistInfo") || names.contains("mix") || names.contains("folderInfo"))
        retitle();
    m_pages.changed(names);
    if (!m_spec || m_spec->sorts.empty())
        return;
    const Backend &b = Backend::get();
    if (names.contains("sorts") || names.contains("sortOptionsAll")) {
        const Json now = jget(b.prop("sorts"), m_spec->sorts);
        std::vector<std::string> titles;
        int current = -1;
        m_sortKeys.clear();
        for (const Json &o : daemon2::asArray(jget(b.prop("sortOptionsAll"), m_spec->sorts))) {
            if (jstr(o, "key") == jstr(now, "key"))
                current = int(titles.size());
            m_sortKeys.push_back(jstr(o, "key"));
            titles.push_back(jstr(o, "text"));
        }
        m_sort->set(titles, current);
        if (m_table)
            m_table->showSort(jstr(now, "key"), jbool(now, "asc"));
    }
    if ((names.contains("browserViews") || names.contains("albumsView")) && focus() != m_filter)
        m_filter->set(jstr(m_spec->sorts == "albums" ? b.prop("albumsView") : jget(b.prop("browserViews"), m_spec->sorts), "filter"));
}

void Browser::filter(const std::string &text)
{
    if (!m_spec || m_spec->sorts.empty())
        return;
    Backend &b = Backend::get();
    if (m_spec->sorts == "albums") {
        Json view = daemon2::asObject(b.prop("albumsView"));
        view["filter"] = text;
        b.state.setAlbumsView(view);
    } else {
        Json view = daemon2::asObject(jget(b.prop("browserViews"), m_spec->sorts));
        view["filter"] = text;
        b.call("browserView", Json{{"page", m_spec->sorts}, {"view", view}});
    }
}

void Browser::jump(const std::string &typed)
{
    if (!m_spec)
        return;
    // Typed in the Mac's own encoding.
    const CFStringRef s = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(typed.data()), CFIndex(typed.size()), GetApplicationTextEncoding(), false);
    if (!s)
        return;
    char text[256] = {};
    CFStringGetCString(s, text, sizeof text, kCFStringEncodingUTF8);
    CFRelease(s);
    if (!m_spec->sorts.empty())
        Backend::get().call("browserJump", Json{{"page", m_spec->sorts}, {"text", std::string(text)}});
}

// ---- header and status line

void Browser::retitle()
{
    std::string t = m_spec ? m_spec->title : m_pages.title();
    const char *prop = m_place.page == "playlist" ? "playlistInfo" : m_place.page == "mix" ? "mix" : m_place.page == "folder" ? "folderInfo" : nullptr;
    if (prop)
        if (const std::string name = jstr(Backend::get().prop(prop), "title"); !name.empty())
            t = name;
    m_heading->set(t);
    setTitle(t, m_spec ? m_spec->title : m_pages.kindTitle());
}

void Browser::say(const std::string &text)
{
    m_said = text;
    m_unsay.start(6000);
    status();
}

Rows *Browser::rows() const { return m_table ? &m_table->rows : m_grid->shown() ? &m_grid->rows : nullptr; }
std::vector<int> Browser::selection() const { return m_table ? m_table->selection() : std::vector<int>(m_grid->selection().begin(), m_grid->selection().end()); }

void Browser::status()
{
    std::string text = m_said;
    if (const Rows *r = rows(); r && text.empty() && m_spec) {
        const int n = r->total(), chosen = int(selection().size());
        text = !n && r->loading() ? "Loading…" : std::to_string(n) + " " + (n == 1 ? m_spec->singular : m_spec->plural);
        if (chosen)
            text += ", " + std::to_string(chosen) + " selected";
    } else if (text.empty() && m_page->shown()) {
        if (const size_t n = m_page->selection().size())
            text = std::to_string(n) + " selected";
    }
    m_status->set(text);
}

void Browser::layout()
{
    const Rect r = size();
    const int grow = metric(kThemeMetricScrollBarWidth);
    m_back->place(box(8, 5, 24, 24));
    m_forward->place(box(34, 5, 24, 24));
    const int search = std::min(170, widthOf(r) / 3);
    m_heading->place(rect(68, 8, r.right - search - 20, 26));
    m_search->place(rect(r.right - search - 8, 6, r.right - 8, 28));
    const bool second = m_spec && !m_spec->sorts.empty(), pop = second && m_spec->columns.empty();
    const int left = m_showSources ? kSources : 0, top = kHeader + (second ? kSecond : 0), bottom = r.bottom - kStatus;
    for (View *v : {static_cast<View *>(m_filterLabel), static_cast<View *>(m_filter)})
        v->show(second);
    for (View *v : {static_cast<View *>(m_sortLabel), static_cast<View *>(m_sort)})
        v->show(pop);
    if (second) {
        m_filterLabel->place(rect(r.right - 214, kHeader + 6, r.right - 172, kHeader + 22));
        m_filter->place(rect(r.right - 168, kHeader + 3, r.right - 8, kHeader + 25));
    }
    if (pop) {
        m_sortLabel->place(box(left + 8, kHeader + 6, 48, 16));
        m_sort->place(box(left + 60, kHeader + 4, 130, 20));
    }
    m_list->show(m_showSources);
    if (m_showSources)
        m_list->place(rect(0, kHeader + 1, kSources - 1, bottom));
    const Rect content = rect(left, top + 1, r.right, bottom);
    m_grid->place(content);
    m_page->place(content);
    if (m_table)
        m_table->place(content);
    m_status->place(rect(8, bottom + 2, r.right - grow - 4, r.bottom - 1));
}

void Browser::background()
{
    const Rect r = size();
    EraseRect(&r);
    const ThemeDrawState state = active() ? kThemeStateActive : kThemeStateInactive;
    const Rect header = rect(-1, -1, r.right + 1, kHeader + 1), foot = rect(-1, r.bottom - kStatus, r.right + 1, r.bottom + 1);
    DrawThemeWindowHeader(&header, state);
    DrawThemePlacard(&foot, state);
    if (m_showSources) {
        ForeColor(blackColor);
        MoveTo(kSources - 1, kHeader + 1);
        LineTo(kSources - 1, short(r.bottom - kStatus - 1));
    }
}

void Browser::opened()
{
    if (m_at < 0)
        return;
    // The backend has one open playlist: this window's again.
    if (m_place.page == "playlist" && jstr(Backend::get().prop("playlistInfo"), "oid") != jstr(m_place.args, "oid"))
        load();
    else if (Pages::has(m_place.page) && !m_pages.mine())
        load();
}

// ---- commands

Entries Browser::sortEntries()
{
    Entries out;
    if (!m_spec || m_spec->sorts.empty())
        return out;
    const Backend &b = Backend::get();
    const std::string page = m_spec->sorts, now = jstr(jget(b.prop("sorts"), page), "key");
    for (const Json &o : daemon2::asArray(jget(b.prop("sortOptionsAll"), page))) {
        const std::string key = jstr(o, "key");
        out.push_back({.text = jstr(o, "text"), .run = [page, key] { Backend::get().call("chooseSort", Json{{"page", page}, {"key", key}}); }, .checked = key == now});
    }
    return out;
}

bool Browser::can(Command c) const
{
    switch (c) {
    case Command::Back: return canBack();
    case Command::Forward: return canForward();
    case Command::Filter: return m_spec && !m_spec->sorts.empty();
    case Command::Find:
    case Command::SourceList:
    case Command::Refresh:
    case Command::Close: return true;
    default: return false;
    }
}

void Browser::run(Command c)
{
    switch (c) {
    case Command::Back: back(); break;
    case Command::Forward: forward(); break;
    case Command::Find:
        focus(m_search);
        m_search->selectAll();
        break;
    case Command::Filter:
        focus(m_filter);
        m_filter->selectAll();
        break;
    case Command::SourceList: {
        m_showSources = !m_showSources;
        layout();
        const Rect r = size();
        InvalWindowRect(ref(), &r);
        break;
    }
    case Command::Refresh: load(); break;
    case Command::Close: App::get().close(this); break;
    default: break;
    }
}

} // namespace loom::macos9
