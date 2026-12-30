#include "Browser.h"

#include "AlbumParts.h"
#include "App.h"
#include "Dates.h"
#include "Focus.h"
#include "Library.h"
#include "PageBar.h"
#include "Sheets.h"
#include "Preferences.h"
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

const int kHeader = 34, kSecond = 28, kStatus = 17, kSources = 160, kStrip = 46;

std::function<std::string(const Json &)> field(const char *name)
{
    return [name](const Json &row) { return jstr(row, name); };
}

std::string number(const Json &row, const char *name)
{
    const int n = jint(row, name);
    return n > 0 ? std::to_string(n) : std::string();
}

std::string names(const Json &row, const char *list)
{
    std::string out;
    for (const Json &p : daemon2::asArray(jget(row, list)))
        out += (out.empty() ? "" : between(jget(row, list))) + (p.is_string() ? p.get<std::string>() : jstr(p, "name"));
    return out;
}

// A track's title and what is special about it.
std::string marked(const Json &row)
{
    std::string t = jstr(row, "title");
    if (jbool(row, "corrupt"))
        t += " (Corrupt)";
    else if (row.contains("available") && !jbool(row, "available"))
        t += " (Unavailable)";
    if (jbool(row, "isLive") && base::toLowerAscii(t).find("live") == std::string::npos)
        t += " (Live)";
    return t;
}

// Whether it is a favorite or banned.
Column heart()
{
    return {"Fav", 38, [](const Json &r) { return std::string(jbool(r, "banned") ? "✕" : jbool(r, "favorite") ? "♥" : ""); }, {}, teCenter};
}

// What else Roon shows as small pictures.
Column marks()
{
    return {"Marks", 110, [](const Json &r) {
                std::string out;
                const auto say = [&](const std::string &what) { out += what.empty() ? "" : (out.empty() ? "" : ", ") + what; };
                static const std::map<std::string, const char *> services = {{"tidal", "TIDAL"}, {"qobuz", "Qobuz"}, {"kkbox", "KKBOX"}, {"nugs", "nugs"}};
                say(jbool(r, "banned") ? "Banned" : "");
                say(jbool(r, "hasLrc") || jbool(r, "hasLyrics") ? "Lyrics" : "");
                say(jbool(r, "listenLater") ? "Listen Later" : "");
                if (const auto s = services.find(firstOf(r, {"service", "source"})); s != services.end())
                    say(s->second);
                say(jint(r, "parts") > 1 ? std::to_string(jint(r, "parts")) + " parts" : "");
                return out;
            }, {}, teFlushLeft, false};
}

Column length() { return {"Time", 58, [](const Json &r) { return timeOf(r); }, "length", teFlushRight}; }

} // namespace

struct Browser::Spec {
    std::string page, title, model;
    std::string singular, plural;         // for the status line
    std::string kind;                     // what a row opens
    std::string sorts;                    // the page of `sorts`, `browserViews` and `browserJump`; empty: none
    std::string list;                     // loadList, when the rows aren't there by themselves
    std::vector<Column> columns = {};     // of the list
    std::string empty = "Nothing here yet";
    bool covers = false;                  // icons, unless a list is wanted
};

const std::vector<Browser::Spec> &Browser::specs()
{
    static const std::vector<Spec> all = {
        {"albums", "Albums", "albums", "album", "albums", "album", "albums", "", {{"Album", 220, field("title"), "title"}, {"Artist", 170, field("artist"), "artist"}, {"Format", 130, field("format")}}, "No albums", true},
        {"artists", "Artists", "artists", "artist", "artists", "artist", "artists", "", {{"Artist", 220, [](const Json &r) { return cellOf(r).title; }}, {"Contents", 200, [](const Json &r) { return cellOf(r).subtitle; }}}, "No artists", true},
        {"composers", "Composers", "library:composers", "composer", "composers", "composer", "composers", "", {{"Composer", 220, [](const Json &r) { return cellOf(r).title; }}, {"Contents", 200, [](const Json &r) { return cellOf(r).subtitle; }}}, "No composers", true},
        {"genres", "Genres", "list:genres", "genre", "genres", "genre", "genres", "genres", {{"Genre", 220, [](const Json &r) { return cellOf(r).title; }}, {"Contents", 200, [](const Json &r) { return cellOf(r).subtitle; }}}, "We didn't find any genres in your library.", true},
        {"tags", "Tags", "list:tags", "tag", "tags", "tag", "tags", "tags", {{"Tag", 220, [](const Json &r) { return cellOf(r).title; }}, {"Contents", 200, [](const Json &r) { return cellOf(r).subtitle; }}}, "You have no tags.", true},
        {"playlists", "Playlists", "playlists", "playlist", "playlists", "playlist", "playlists", "", {{"Playlist", 220, [](const Json &r) { return cellOf(r).title; }}, {"Contents", 200, [](const Json &r) { return cellOf(r).subtitle; }}, {"Kind", 90, playlistKind}}, "Your playlists will go here. Create one to get started!", true},
        {"myliveradio", "My Live Radio", "list:myliveradio", "station", "stations", "station", "", "myliveradio", {{"Station", 220, [](const Json &r) { return cellOf(r).title; }}, {"Details", 200, [](const Json &r) { return cellOf(r).subtitle; }}}, "You have no radio stations.", true},
        {"tracks", "Tracks", "library:tracks", "track", "tracks", "track", "tracks", "",
         {{"Track", 170, marked, "title"},
          length(),
          heart(),
          marks(),
          {"Number", 50, field("number"), "track_number", teFlushRight, false},
          {"Album Artist", 120, field("artist"), "album_artist"},
          {"Album", 140, field("albumTitle"), "album"},
          {"Date", 60, field("date"), "date"},
          {"Plays", 44, [](const Json &r) { return number(r, "plays"); }, "plays", teFlushRight},
          {"Track Artist", 120, [](const Json &r) { return names(r, "artists"); }, "artist", teFlushLeft, false},
          {"Composer", 120, field("composer"), "composer", teFlushLeft, false},
          {"Added", 80, field("dateAdded"), "added", teFlushLeft, false},
          {"Last Played", 80, field("lastPlayed"), "last_played", teFlushLeft, false},
          {"Dynamic Range", 60, field("dynamicRange"), "dynamic_range", teFlushRight, false},
          {"Path", 200, field("path"), "path", teFlushLeft, false}},
         "No tracks"},
        {"compositions", "Compositions", "library:works", "composition", "compositions", "work", "works", "",
         {{"Composition", 190, field("title"), "title"},
          heart(),
          {"Composer", 130, field("subtitle"), "composer"},
          {"Date", 60, field("date"), "date"},
          {"Form", 90, field("form"), "form"},
          {"Recordings", 64, [](const Json &r) { const std::string t = jstr(r, "trailing"); return t.substr(0, t.find(' ')); }, "recordings", teFlushRight},
          {"Period", 90, field("period"), "period", teFlushLeft, false},
          {"Instrumentation", 120, field("instrumentation"), "instrumentation", teFlushLeft, false}},
         "No compositions"},
        {"history", "History", "library:history", "play", "plays", "track", "history", "",
         {{"Track", 180, marked},
          heart(),
          marks(),
          {"Artist", 130, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 130, field("albumTitle")},
          {"Played", 130, [](const Json &r) {
               const std::string when = agoText(jstr(r, "playedAt")), much = jstr(r, "playedText");
               return when.empty() ? firstOf(r, {"when", "trailing"}) : when + (much.empty() ? "" : "  " + much);
           }}},
         "Nothing has been played yet"},
        {"listenlater", "Listen Later", "list:listenlater", "item", "items", "", "", "listenlater",
         {{"Name", 200, field("title")}, {"Artist", 160, [](const Json &r) { return firstOf(r, {"subtitle", "artist"}); }}, {"Kind", 80, field("kind")}},
         "Your musical to do list. Drag albums, artists or tracks to Listen Later in the source list, or choose Add to Listen Later from the Item menu."},
        {"folders", "Folders", "list:folderRoots", "folder", "folders", "folder", "", "folders",
         {{.title = "Name", .width = 220, .text = [](const Json &r) { return firstOf(r, {"title", "name"}); }, .icon = [](const Json &) { return Icon::Folder; }}, {"Path", 220, field("path")}},
         "No folders"},
        {"playlist", "Playlist", "list:playlist", "track", "tracks", "track", "", "",
         {{.title = "#", .width = 44, .text = field("number"), .just = teFlushRight, .place = true},
          {"Track", 180, marked},
          {"Time", 58, [](const Json &r) { return timeOf(r); }, {}, teFlushRight},
          heart(),
          marks(),
          {"Release Date", 80, field("date"), {}, teFlushLeft, false},
          {"Artist", 120, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 130, [](const Json &r) { return firstOf(r, {"albumTitle", "album"}); }},
          {"Album Artist", 120, field("albumArtist"), {}, teFlushLeft, false},
          {"Composer", 120, field("composer"), {}, teFlushLeft, false},
          {"Format", 90, field("format"), {}, teFlushLeft, false},
          {"Dynamic Range", 60, field("dynamicRange"), {}, teFlushRight, false},
          {"Added", 80, field("dateAdded"), {}, teFlushLeft, false},
          {"Plays", 44, [](const Json &r) { return number(r, "plays"); }, {}, teFlushRight, false},
          {"Last Played", 80, field("lastPlayed"), {}, teFlushLeft, false},
          {"Path", 200, field("path"), {}, teFlushLeft, false}},
         "This playlist is empty"},
        {"mix", "Daily Mix", "list:mixItems", "track", "tracks", "track", "", "",
         {{"Track", 200, marked},
          {"Time", 58, [](const Json &r) { return timeOf(r); }, {}, teFlushRight},
          heart(),
          marks(),
          {"Artist", 140, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 140, [](const Json &r) { return firstOf(r, {"albumTitle", "album"}); }}},
         "This mix is empty"},
        {"folder", "Folder", "library:folderItems", "item", "items", "", "", "",
         {{.title = "Name", .width = 190, .text = [](const Json &r) { return jstr(r, "kind") == "track" ? marked(r) : firstOf(r, {"title", "name"}); }, .sort = "1",
           .picture = [](const Json &r) { return App::get().prefs.boolValue("folderCovers") ? jstr(r, "image") : std::string(); },
           .icon = [](const Json &r) { return jstr(r, "kind") == "folder" ? Icon::Folder : jstr(r, "kind") == "track" ? Icon::Track : Icon::History; }},   // a page, for documents
          heart(),
          marks(),
          {"Artist", 120, [](const Json &r) { return jstr(r, "kind") == "skipped" ? jstr(r, "reasonText") : jstr(r, "artist"); }, "4"},
          {"Album", 120, [](const Json &r) { return firstOf(r, {"albumTitle", "album"}); }, "6"},
          {"Time", 58, timeOf, "2", teFlushRight},
          {"Size", 124, [](const Json &r) { return jstr(r, "kind") == "folder" ? jstr(r, "subtitle") : jstr(r, "size"); }, "11", teFlushRight},
          {"Format", 90, field("format"), "7", teFlushLeft, false},
          {"Release Date", 80, field("date"), "8", teFlushLeft, false},
          {"Number", 50, field("number"), "0", teFlushRight, false},
          {"Album Artist", 110, field("albumArtist"), "3", teFlushLeft, false},
          {"Composer", 110, field("composer"), "5", teFlushLeft, false},
          {"Date Added", 80, field("added"), "9", teFlushLeft, false},
          {"Date Modified", 80, field("modified"), "10", teFlushLeft, false},
          {"Plays", 44, [](const Json &r) { return number(r, "plays"); }, "12", teFlushRight, false},
          {"Last Played", 80, field("lastPlayed"), "13", teFlushLeft, false}},
         "This folder is empty"},
        // One whole shelf of a service; its model, kind and title come with the arguments.
        {"all", "", "", "item", "items", "", "", "", {{"Name", 220, [](const Json &r) { return cellOf(r).title; }}, {"Details", 200, [](const Json &r) { return cellOf(r).subtitle; }}}, "No items", true},
        {"alltracks", "", "", "track", "tracks", "track", "", "",
         {{"Track", 200, field("title")},
          {"Time", 58, [](const Json &r) { return timeOf(r); }, {}, teFlushRight},
          {"Artist", 140, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
          {"Album", 140, [](const Json &r) { return firstOf(r, {"albumTitle", "detail", "album"}); }}},
         "No tracks"},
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

Browser::Browser(Rect where) : Window(Kind::Document, "Loom Legacy", where), m_pages([this] { remake(); })
{
    minWidth = 420;
    minHeight = 220;
    m_back = add<BevelButton>(Glyph::Back, [this] { back(); });
    m_forward = add<BevelButton>(Glyph::Forward, [this] { forward(); });
    m_heading = add<Label>(kThemeEmphasizedSystemFont);
    m_search = add<TextField>();
    m_search->entered = [this] {
        m_suggestSoon.stop();
        Backend::get().call("searchSuggestClear");
        Json a{{"terms", m_search->text()}};
        if (searchesRadio())
            a["radio"] = true;
        go("search", a);
    };
    m_search->escaped = [this] {   // empties it
        if (m_search->text().empty())
            return false;
        m_search->set("");
        m_suggestSoon.stop();
        Backend::get().call("searchSuggestClear");
        return true;
    };
    m_search->below = [this] {   // into what the page suggests
        if (m_place.page != "search" || !m_page->start())
            return false;
        focus(m_page);
        return true;
    };
    m_suggestSoon.setSingleShot(true);
    m_suggestSoon.setInterval(250);
    m_suggestSoon.setCallback([this] {
        const std::string terms = base::trimmed(m_search->text());
        terms.empty() ? Backend::get().call("searchSuggestClear") : Backend::get().call("searchSuggest", Json{{"terms", terms}});
    });
    m_search->changed = [this] {
        const std::string text = m_search->text();
        if (m_place.page != "search" || !jstr(m_place.args, "terms").empty()) {   // the suggestions have a page, as with Find
            if (text.empty())
                return;
            Backend::get().call("searchSuggestClear");
            go("search", searchesRadio() ? Json{{"radio", true}} : Json::object());
            m_search->set(text);
            focus(m_search);
        }
        m_suggestSoon.start();
    };
    m_sortLabel = add<Label>(kThemeSmallSystemFont, teFlushRight);
    m_sortLabel->set("Sort by:");
    m_sort = add<PopUp>([this](int i) {
        if (m_spec && i >= 0 && i < int(m_sortKeys.size()))
            Backend::get().call("chooseSort", Json{{"page", m_spec->sorts}, {"key", m_sortKeys[size_t(i)]}});
    });
    m_focusOn = add<Button>("Focus…", [this] { run(Command::Focus); });
    for (size_t i = 0; i < 3; ++i) {
        m_buttons.push_back(add<Button>("", [this, i] {
            if (i >= m_actions.size())
                return;
            const Action a = m_actions[i];
            a.run();
        }));
        m_buttons[i]->show(false);
    }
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
    m_filter->escaped = [this] {   // empties it; a page puts it away again
        if (m_filter->text().empty() && !m_filtering)
            return false;
        m_filterSoon.stop();
        m_filter->set("");
        filter("");
        if (m_filtering) {
            m_filtering = false;
            focus(m_page);
            layout();
            const Rect all = size();
            InvalWindowRect(ref(), &all);
        }
        return true;
    };
    m_list = add<SourceList>();
    m_list->open = [this](const Source &s, bool apart) { App::get().open(s.id.substr(0, s.id.starts_with("playlist:") ? 8 : std::string::npos), s.args, apart); };
    m_list->takes = [](const Source &s, const Dragged &d) {
        static const std::set<std::string> later = {"album", "track", "artist", "composer"};
        return !d.what.oids.empty() && ((s.id.starts_with("playlist:") && s.icon == Icon::Playlist && d.what.kind != "station") || (s.id == "listenlater" && later.contains(d.what.kind)));
    };
    m_list->take = [](const Source &s, const Dragged &d) {
        // Not inside the drag: a question may come first.
        base::Loop::instance().invokeLater([s, what = d.what] {
            if (s.id == "listenlater")
                act(what.kind == "composer" ? "artist" : what.kind, what.oids, "listenLater");
            else
                addTo(what.kind, what.oids, s.id.substr(9));
        }, App::get().life());
    };
    m_showSources = App::get().prefs.value("sourceList", true) != Json(false);
    m_head = add<PageHead>();
    m_grid = add<Grid>();
    m_grid->show(false);
    m_grid->cell = [this](const Json &r) {
        CellText t = cellOf(r);
        if (m_spec && m_spec->kind == "album")
            t.note = albumNote(r, m_place.page != "albums");
        return t;
    };
    m_grid->open = [this](int i, bool apart) { openRow(m_grid->rows.row(i), m_spec ? m_spec->kind : "", apart); };
    m_grid->selectionChanged = [this] { status(); };
    m_grid->jump = [this](const std::string &typed) { jump(typed); };
    m_grid->rows.reset.connect(m_life, [this] { status(); });
    m_grid->rows.changed.connect(m_life, [this](int, int) { status(); });
    m_page = add<Page>();
    m_page->show(false);
    m_page->selectionChanged = [this] { status(); };
    m_page->needsRows = [this] { remake(); };
    m_pages.toTop = [this] { m_page->scrollTo(0); };
    m_pages.whole = [this](const std::string &block) { return m_page->whole(block); };
    m_page->menu = m_grid->menu = [this](Point p) { App::get().item.contextual(chosen(), p); };
    m_status = add<Label>(kThemeSmallSystemFont, teCenter);
    m_awayTitle = add<Label>(kThemeSmallEmphasizedSystemFont);
    m_awayText = add<Label>(kThemeSmallSystemFont);
    m_choose = add<Button>("Choose a Roon Server…", chooseServer);
    m_trouble = add<Page>();
    m_awaySoon.setSingleShot(true);
    m_awaySoon.setCallback([this] {
        m_awayDue = true;
        connection();
    });
    m_unsay.setSingleShot(true);
    m_unsay.setCallback([this] {
        m_said.clear();
        status();
    });
    Backend::get().changed.connect(m_life, [this](const std::set<std::string> &names) { changed(names); });
    m_back->help = "Goes back to the page you saw before this one.";
    m_forward->help = "Goes forward again after you went back.";
    m_search->help = "Type what you are looking for and press Return. This searches your library and your streaming services.";
    m_sort->help = "Choose what this page is sorted by.";
    m_focusOn->help = "Narrows this page down: by genre, date, performer, format and more.";
    m_filter->help = "Shows only the items with this text in them.";
    m_list->help = "Click a page to go to it. You can drag albums and tracks to Listen Later or to a playlist.";
    m_grid->help = "Double-click an item to open it. Hold down the Control key and click for everything you can do with it.";
    m_playlists.setModel("railPlaylists");
    m_playlists.reset.connect(m_life, [this] { fillSources(); });
    m_playlists.changed.connect(m_life, [this](int, int) { fillSources(); });
    fillSources();
    connection();
}

// ---- places

void Browser::keepPlace()
{
    m_history[size_t(m_at)].offset = offset();
    m_history[size_t(m_at)].choices = m_pages.choices();
}

// From a radio page, stations are looked for first.
bool Browser::searchesRadio() const
{
    static const std::set<std::string> stations = {"liveradio", "stations", "station", "myliveradio"};
    return stations.contains(m_place.page) || jbool(m_place.args, "radio");
}

void Browser::go(const std::string &page, const Json &args)
{
    if (m_at >= 0) {
        if (m_place.page == page && m_place.args == args)
            return;
        keepPlace();
        if (page == "search" && m_place.page == "search" && jstr(m_place.args, "terms").empty())
            --m_at;   // what was found takes the place of the empty page: Back leads to where the search began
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
    keepPlace();
    showPlace(m_history[size_t(--m_at)]);
}

// The last pages, with where they were scrolled to. One that is named by an object is gone with the connection: it is left out.
Json Browser::saved() const
{
    const auto lasts = [](const Place &p) { return p.args.empty() || !jstr(p.args, "key").empty() || p.args.contains("terms") || !jstr(p.args, "location").empty() || (p.page == "genre" && !jstr(p.args, "name").empty()); };
    Json pages = Json::array();
    int at = 0;
    for (int i = std::max(0, m_at - 20); i < int(m_history.size()); ++i) {
        const Place &p = m_history[size_t(i)];
        if (!lasts(p))
            continue;
        if (i <= m_at)
            at = int(pages.size());
        Json args = p.args;
        args.erase("oid");
        pages.push_back(Json{{"page", p.page}, {"args", args}, {"offset", i == m_at ? offset() : p.offset}});
    }
    return Json{{"pages", pages}, {"at", at}, {"core", jstr(Backend::get().prop("coreId"))}};
}

void Browser::restore(const Json &saved)
{
    m_history.clear();
    const std::string core = jstr(Backend::get().prop("coreId")), was = jstr(saved, "core");
    const bool same = core.empty() || was.empty() || core == was;   // another Server has other albums under these keys
    for (const Json &p : daemon2::asArray(jget(saved, "pages")))
        if (!jstr(p, "page").empty() && (same || jget(p, "args").empty()))
            m_history.push_back({jstr(p, "page"), daemon2::asObject(jget(p, "args")), jint(p, "offset")});
    if (m_history.empty()) {
        m_at = -1;
        return go("albums");
    }
    m_at = std::clamp(jint(saved, "at"), 0, int(m_history.size()) - 1);
    showPlace(m_history[size_t(m_at)]);
}

void Browser::forward()
{
    if (!canForward())
        return;
    keepPlace();
    showPlace(m_history[size_t(++m_at)]);
}

void Browser::showPlace(const Place &p)
{
    const Still still(*this);
    m_place = p;
    m_spec = spec(p.page == "all" && jstr(p.args, "kind") == "track" ? "alltracks" : p.page);
    if (p.page == "all") {
        m_own = std::make_shared<Spec>(*m_spec);
        const std::string kind = jstr(p.args, "kind");
        m_own->title = jstr(p.args, "title");
        m_own->model = "shelf:" + jstr(p.args, "key");
        static const std::map<std::string, std::pair<const char *, const char *>> words = {{"album", {"album", "albums"}}, {"artist", {"artist", "artists"}}, {"playlist", {"playlist", "playlists"}}, {"genre", {"genre", "genres"}}, {"mood", {"mood", "moods"}}, {"year", {"year", "years"}}, {"decade", {"decade", "decades"}}};
        if (const auto w = words.find(kind); w != words.end())
            m_own->singular = w->second.first, m_own->plural = w->second.second;
        m_own->empty = "No " + m_own->plural;
        m_own->kind = kind;
        m_spec = m_own.get();
        m_moreFrom = 0;
    }
    m_back->enable(canBack());
    m_forward->enable(canForward());
    m_search->set(p.page == "search" ? jstr(p.args, "terms") : std::string());
    m_grid->setNoted(m_spec && (m_spec->kind == "album" || m_spec->page == "playlists"));
    m_grid->icon = !m_spec ? Icon::Album : m_spec->kind == "artist" ? Icon::Artist : m_spec->kind == "playlist" || m_spec->kind == "mix" ? Icon::Playlist : m_spec->kind == "album" ? Icon::Album : Icon::Genre;
    m_list->mark(p.page == "playlist" ? "playlist:" + jstr(p.args, "oid") : p.page);
    if (m_table)
        m_table->show(false);
    m_table = nullptr;
    m_filterSoon.stop();
    if (!(focus() == m_filter))
        m_filter->set("");
    const bool blocks = Pages::has(p.page);
    m_page->restart();
    m_pages.open(p.page, p.args);
    m_pages.setChoices(p.choices);
    m_filtering = blocks && !m_pages.filterText().empty();
    if (m_filtering)
        m_filter->set(m_pages.filterText());
    if (!blocks)
        load();
    const bool grid = icons();
    if (m_spec && !grid) {
        Table *&t = m_tables[m_spec->page];
        if (!t) {
            std::vector<Column> columns = m_spec->columns;
            t = add<Table>(std::move(columns));
            if (const std::string kept = App::get().prefs.stringValue("columns/" + m_spec->page); kept.find('|') != std::string::npos)
                t->setLayout(kept);
            t->columnsMoved = [t, page = m_spec->page] { keepColumns(page, t); };
            t->open = [this](int i, bool apart) { openRow(m_table->rows.row(i), m_spec->kind, apart); };
            t->sort = [this](const std::string &key) {
                if (m_place.page == "folder") {
                    const Json now = Backend::get().prop("folderView");
                    const int by = base::parseInt32(key).value_or(1), dir = jint(now, "direction");
                    Backend::get().setFolderView(Json{{"sort", by}, {"direction", by == jint(now, "sort") ? (dir == 2 ? 1 : 2) : 0}});
                    return;
                }
                Backend::get().call("chooseSort", Json{{"page", m_spec->sorts}, {"key", key}});
            };
            t->selectionChanged = [this] { status(); };
            t->menu = [this](Point p) { App::get().item.contextual(chosen(), p); };
            t->drags = [this, t] {
                Dragged d{chosen(), t};
                for (const Json &r : chosenRows())
                    d.rows.push_back(jstr(r, "key"));
                return d;
            };
            t->takes = [this, t](const Dragged &d) {
                const Json &info = Backend::get().prop("playlistInfo");
                return m_place.page == "playlist" && jbool(info, "editable") && !jbool(info, "smart") && (d.from != t || t->rows.filter().empty());
            };
            t->take = [this, t](const Dragged &d, int row) {
                if (d.from != t)
                    return addTo(d.what.kind, d.what.oids, jstr(m_place.args, "oid"));
                const std::string on = jstr(t->rows.row(row < 0 ? t->rows.count() - 1 : row), "key");
                for (const std::string &key : d.rows)
                    if (key != on)
                        Backend::get().call("movePlaylistItem", Json{{"item", key}, {"on", on}});
            };
            t->jump = [this](const std::string &typed) { jump(typed); };
            t->dimmed = [later = m_spec->page == "listenlater"](const Json &r) { return (later && jbool(r, "played")) || (jget(r, "available").is_boolean() && !jbool(r, "available")); };
            t->rows.reset.connect(m_life, [this] { status(); });
            t->rows.changed.connect(m_life, [this](int, int) { status(); });
        }
        m_table = t;
        t->empty = m_spec->empty;
        t->rows.filter("");
        t->rows.setModel(m_spec->model);
        t->about(p.args.dump());
        folderRows();
    }
    if (grid) {
        m_grid->empty = m_spec->empty;
        for (const Source &s : m_sources)
            if (s.id == m_spec->page)
                m_grid->icon = s.icon;
        m_grid->rows.filter("");
        m_grid->rows.setModel(m_spec->model);
        folderRows();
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
    m_show = p.offset || p.page != "album" ? "" : jstr(p.args, "track");
    m_from = p.offset || p.page != "artist" || jstr(p.args, "form").empty() ? "" : "worksview";
    m_fromAt = m_page->offset();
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
    if (m_page->offset() != m_fromAt)
        m_from.clear();
    m_page->set(m_pages.blocks());
    if (const int top = m_from.empty() || !m_pages.mine() ? -1 : m_page->topOf(m_from); top >= 0)
        m_page->scrollTo(top);
    m_fromAt = m_page->offset();
    if (m_offset) {   // back to where the page was left, once it is long enough
        m_page->scrollTo(m_offset);
        if (m_page->offset() == m_offset)
            m_offset = 0;
    }
    if (!m_show.empty() && m_pages.mine() && m_page->revealRow("tracks", m_show))
        m_show.clear();
    retitle();
    status();
}

void Browser::load()
{
    Backend &b = Backend::get();
    if (Pages::has(m_place.page))
        m_pages.load();
    else if (m_place.page == "playlist")
    {
        b.call("openPlaylist", m_place.args);
        b.call("playlistExtras", m_place.args);
        b.call("smartPlaylistFocus", m_place.args);
    }
    else if (m_place.page == "mix")
        b.call("openMix", m_place.args);
    else if (m_place.page == "folder")
        b.call("openFolder", Json{{"location", jstr(m_place.args, "location")}, {"path", jstr(m_place.args, "path")}, {"filter", ""}});
    else if (m_place.page == "all") {
        Json a = jget(m_place.args, "more").is_object() ? jget(m_place.args, "more") : Json::object();
        for (const char *k : {"service", "method", "key"})
            a[k] = jget(m_place.args, k);
        a["count"] = 100;
        b.call("shelf", a);
    }
    else if (m_spec && !m_spec->list.empty())
        b.call("loadList", Json{{"name", m_spec->list}});
}

void Browser::openRow(const Json &row, const std::string &kind, bool apart)
{
    if (m_place.page == "playlist" && !row.empty())
        Backend::get().call("playPlaylist", Json{{"how", "now"}, {"from", jstr(row, "key")}, {"playlist", ""}});
    else if (m_place.page == "all")
        openOfService(jstr(m_place.args, "service"), row, kind, apart);
    else if (const std::string type = jstr(row, "auxType"); m_place.page == "folder" && !type.empty())
        openFile(row);
    else
        openItem(row, kind, apart);
}

// A booklet opens in the web browser. A picture opens here, and goes on to the folder's others.
void Browser::openFile(const Json &row) const
{
    const auto url = [](const Json &r) { return Backend::get().state.artBase() + "/auxfile/" + jstr(r, "auxFileId"); };
    if (jstr(row, "auxType") != "image") {
        openInBrowser(url(row));
        return;
    }
    std::vector<Picture> all;
    size_t at = 0;
    for (int i = 0; rows() && i < rows()->count(); ++i) {
        const Json r = rows()->row(i);
        if (jstr(r, "auxType") != "image")
            continue;
        if (jstr(r, "auxFileId") == jstr(row, "auxFileId"))
            at = all.size();
        all.push_back({url(r), firstOf(r, {"title", "name"}), jstr(r, "size")});
    }
    showPictures(std::move(all), at);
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
    const bool listed = b.prop("playlistsInRail") != Json(false);
    if (listed)
        m_playlists.want(0, m_playlists.count());
    for (int i = 0; listed && i < m_playlists.count(); ++i) {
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
    if (names.contains("services") || names.contains("playlistsInRail") || names.contains("railPlaylistsSort") || names.contains("internalLink"))
        fillSources();
    if (names.contains("internalLink") || names.contains("libraryStatus") || names.contains("coreVersionMismatch"))
        connection();
    // The Server came back and numbered its playlists anew: the open one keeps its page, and the places to go back to keep theirs.
    if (names.contains("playlistInfo"))
        if (const Json &info = Backend::get().prop("playlistInfo"); !jstr(info, "was").empty()) {
            const auto follow = [&info](Place &p) {
                if (p.page == "playlist" && jstr(p.args, "oid") == jstr(info, "was"))
                    p.args["oid"] = jstr(info, "oid");
            };
            follow(m_place);
            std::ranges::for_each(m_history, follow);
        }
    if (names.contains("playlistInfo") || names.contains("mix") || names.contains("folderInfo") || names.contains("playlistFolders") || names.contains("tagsView") || names.contains("browserViews"))
        retitle();
    if (names.contains("playlistRows"))
        folderRows();
    static const std::set<std::string> forBar = {"playlistInfo", "playlistExtras", "smartPlaylistFocus", "mix", "folderInfo", "tagsView", "playlistFolders", "listenLaterOnHome"};
    if (std::any_of(names.begin(), names.end(), [](const std::string &n) { return forBar.contains(n); }))
        status();
    m_pages.changed(names);
    if (names.contains("prefs") && m_grid->shown())   // the badges under the covers
        m_grid->redraw();
    if (names.contains("prefs") && m_page->shown())
        remake();
    if (!m_spec || m_spec->sorts.empty())
        return;
    const Backend &b = Backend::get();
    if (names.contains("browserJump") && m_jumping) {
        const Json &j = b.prop("browserJump");
        if (jstr(j, "page") == m_spec->sorts && jget(j, "index").is_number() && jint(j, "index") >= 0) {
            m_jumping = false;
            const int i = jint(j, "index");
            if (m_table) {
                m_table->select(i);
                m_table->reveal(i);
            } else {
                m_grid->select(i);
                m_grid->reveal(i);
            }
        }
    }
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
        const int was = m_sort->width();
        const bool any = m_sort->shown();
        m_sort->set(titles, current);
        if (m_sort->width() != was || any == titles.empty())
            layout();
        if (m_table)
            m_table->showSort(jstr(now, "key"), jbool(now, "asc"));
    }
    if ((names.contains("browserViews") || names.contains("albumsView")) && focus() != m_filter && library() != "playlists")
        m_filter->set(jstr(viewOf(m_spec->sorts), "filter"));
    if (names.contains("browserViews") || names.contains("albumsView"))
        status();
}

void Browser::filter(const std::string &text)
{
    if (library() == "tags")
        Backend::get().setTagsView(Json{{"filter", text}});
    else if (m_place.page == "folder")
        Backend::get().call("openFolder", Json{{"location", jstr(m_place.args, "location")}, {"path", jstr(m_place.args, "path")}, {"filter", text}});
    else if (!library().empty() && library() != "playlists")   // those are all here and nothing narrows them on the way
        changeView(library(), "filter", text);
    else if (!m_spec)
        m_pages.filter(base::trimmed(text));
    else if (hasFilter())
        (m_table ? m_table->rows : m_grid->rows).filter(text);
}

std::string Browser::library() const { return m_spec ? m_spec->sorts : std::string(); }
bool Browser::icons() const { return m_spec && m_spec->covers && !App::get().prefs.boolValue("list/" + m_spec->page); }
bool Browser::favorites() const { return m_spec ? !library().empty() && jbool(viewOf(library()), "favorites") : m_pages.onlyFavorites(); }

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
    m_jumping = !m_spec->sorts.empty();
    if (m_jumping)
        return void(Backend::get().call("browserJump", Json{{"page", m_spec->sorts}, {"text", std::string(text)}}));
    // A list in no such order: the first name that begins so.
    const std::string start = base::toLowerAscii(text);
    const Rows *in = rows();
    for (int i = 0; in && i < in->count(); ++i)
        if (base::toLowerAscii(firstOf(in->row(i), {"title", "name"})).starts_with(start)) {
            if (m_table) {
                m_table->select(i);
                m_table->reveal(i);
            } else {
                m_grid->select(i);
                m_grid->reveal(i);
            }
            return;
        }
}

// ---- header and status line

void Browser::retitle()
{
    std::string t = m_spec ? m_spec->title : m_pages.title();
    const char *prop = m_place.page == "playlist" ? "playlistInfo" : m_place.page == "mix" ? "mix" : m_place.page == "folder" ? "folderInfo" : nullptr;
    if (const std::string folder = m_place.page == "playlists" ? jstr(m_place.args, "folder") : ""; !folder.empty())
        for (const Json &f : daemon2::asArray(Backend::get().prop("playlistFolders")))
            if (jstr(f, "id") == folder)
                t = jstr(f, "name");
    if (m_place.page == "tags") {
        t = "My Tags";
        if (const std::string of = jstr(Backend::get().prop("tagsView"), "profile"); !of.empty())
            for (const Json &p : daemon2::asArray(Backend::get().prop("profiles")))
                if (jstr(p, "id") == of)
                    t = jstr(p, "name") + "'s Tags";
    } else if (library() == "works" && jbool(viewOf("works"), "classical")) {
        t = "Classical Compositions";
    }
    if (prop)
        if (const std::string name = jstr(Backend::get().prop(prop), "title"); !name.empty())
            t = name;
    m_title = t;
    m_heading->set(t);
    setTitle(t, m_spec ? m_spec->title : m_pages.kindTitle());
}

void Browser::say(const std::string &text)
{
    m_said = text;
    m_unsay.start(6000);
    status();
}

// What is selected in a folder, folders with everything in them.
std::string Browser::chosenTracks() const
{
    int n = 0;
    for (const Json &r : chosenRows())
        n += jstr(r, "kind") == "folder" ? std::atoi(jstr(r, "subtitle").c_str()) : jstr(r, "kind") == "track";
    return std::to_string(n) + (n == 1 ? " track" : " tracks");
}

void Browser::showRow(const std::function<bool(const Json &)> &is)
{
    for (int i = 0; m_table && i < m_table->rows.count(); ++i)
        if (is(m_table->rows.row(i)))
            return m_table->reveal(i, 0);
}

Rows *Browser::rows() const { return m_table ? &m_table->rows : m_grid->shown() ? &m_grid->rows : nullptr; }
std::vector<int> Browser::selection() const { return m_table ? m_table->selection() : std::vector<int>(m_grid->selection().begin(), m_grid->selection().end()); }

void Browser::status()
{
    bar();
    std::string text = m_said;
    if (const Rows *r = rows(); r && text.empty() && m_spec) {
        const int n = r->total(), chosen = m_table ? m_table->selected() : int(m_grid->selection().size());
        // The next part of a shelf, once the last one is there.
        if (m_place.page == "all" && r->filter().empty() && r->count() < std::min(n, 1000) && r->count() > m_moreFrom) {
            m_moreFrom = r->count();
            Json a = jget(m_place.args, "more").is_object() ? jget(m_place.args, "more") : Json::object();
            for (const char *k : {"service", "method", "key"})
                a[k] = jget(m_place.args, k);
            a["more"] = true;
            Backend::get().call("shelf", a);
        }
        text = std::to_string(n) + " " + (n == 1 ? m_spec->singular : m_spec->plural);
        if (!n)
            text = r->message(text);
        static const std::map<std::string, const char *> counts = {{"albums", "albums"}, {"artists", "artists"}, {"tracks", "tracks"}, {"composers", "composers"}};
        const Json view = library().empty() ? Json() : viewOf(library());
        const std::string filter = jstr(view, "filter"), focused = library().empty() ? "" : focusText(view);
        if (const auto c = counts.find(m_spec->page); c != counts.end()) {
            // Home's numbers count hidden albums and tracks too; the whole list, once seen, says how many it leaves out.
            static std::map<std::string, int> leftOut;
            const int home = jint(jget(Backend::get().prop("home"), "stats"), c->second);
            if (filter.empty() && r->filter().empty() && !favorites() && focused.empty()) {
                if (n > 0 && home >= n)
                    leftOut[m_spec->page] = home - n;
            } else if (const int all = home - leftOut[m_spec->page]; all > n && text != "Loading…") {
                text = std::format("{} of {} {}", n, all, all == 1 ? m_spec->singular : m_spec->plural);
            }
        }
        // Why there is nothing.
        std::string none = m_spec->empty;
        if (!filter.empty() || !r->filter().empty())
            none = std::format("No {} match “{}”.", m_spec->plural, filter.empty() ? r->filter() : filter);
        else if (favorites() || !focused.empty())
            none = "No " + m_spec->plural + ".";
        if (favorites() || !focused.empty())
            none += favorites() && !focused.empty() ? " Try turning off favorites, or remove some focus criteria." : favorites() ? " Try turning off favorites." : " Try removing some focus criteria.";
        else if (static const std::set<std::string> own = {"albums", "artists", "tracks", "composers", "compositions", "folders"}; own.contains(m_spec->page) && filter.empty() && r->filter().empty()) {
            none = "You don't have any " + (m_spec->page == "folders" ? "watched folders" : m_spec->plural) + " in your library. Choose Preferences from the Edit menu, then Storage, to add music.";
            for (const Json &l : daemon2::asArray(jget(Backend::get().prop("storage"), "locations")))
                if (jbool(l, "isEnabled") && !jbool(l, "isOnline"))
                    none = "It looks like one of your storage locations could be offline. Look at Storage in Preferences and make sure everything is connected.";
        }
        else if (m_spec->page == "playlist" && jbool(Backend::get().prop("playlistInfo"), "onlyDuplicates") && r->filter().empty())
            none = "Nothing is in this playlist twice.";
        if (std::string &shown = m_table ? m_table->empty : m_grid->empty; shown != none) {
            shown = none;
            if (!n)
                m_table ? m_table->redraw() : m_grid->redraw();
        }
        if (chosen)
            text += ", " + (m_place.page == "folder" ? chosenTracks() : std::to_string(chosen)) + " selected";
        if (!m_note.empty())
            text += ", " + m_note;
        if (!library().empty()) {
            text += (favorites() ? ", only favorites" : "") + (focused.empty() ? "" : ", in Focus: " + focused);
        }
    } else if (text.empty() && m_page->shown()) {
        if (const size_t n = m_page->selection().size())
            text = std::to_string(n) + " selected";
    }
    m_status->set(text);
    if (Window::front() == this)
        App::get().item.about(chosen());
}

void Browser::layout()
{
    const Rect r = size();
    const int grow = metric(kThemeMetricScrollBarWidth), head = kHeader + (m_away ? kStrip : 0);
    m_back->place(box(8, 5, 24, 24));
    m_forward->place(box(34, 5, 24, 24));
    const int search = std::min(170, widthOf(r) / 3);
    m_heading->place(rect(68, 8, r.right - search - 36, 26));
    m_search->place(rect(r.right - search - 8, 6, r.right - 8, 28));
    const bool pop = m_spec && icons() && !m_sortKeys.empty() && !m_spec->sorts.empty(), second = pop || hasFilter() || !m_actions.empty();
    const int left = m_showSources ? kSources : 0, top = head + (second ? kSecond : 0), bottom = r.bottom - kStatus;
    for (View *v : {static_cast<View *>(m_filterLabel), static_cast<View *>(m_filter)})
        v->show(hasFilter());
    m_focusOn->show(m_spec && can(Command::Focus));
    // The filter keeps its label and some room, a long sort title is cut instead.
    int others = (m_focusOn->shown() ? 72 : 0) + (hasFilter() ? 46 + 88 : 0) + 16;
    for (size_t i = 0; i < std::min(m_actions.size(), m_buttons.size()); ++i)
        others += m_buttons[i]->width() + 8;
    // So does what it sorts by, before "Sort by:" does.
    const int free = r.right - left - others, by = m_sort->width() + 52 <= free ? 60 : 8, sort = std::max(90, std::min(m_sort->width(), free - by + 8));
    const int popped = pop ? by + sort + 8 : 10;
    m_focusOn->place(box(left + popped, head + 4, 66, 20));
    for (View *v : {static_cast<View *>(m_sortLabel), static_cast<View *>(m_sort)})
        v->show(pop && (v == m_sort || by == 60));
    int x = left + (m_focusOn->shown() ? 72 : 0) + popped;
    for (size_t i = 0; i < m_buttons.size(); ++i) {
        const bool there = i < m_actions.size();
        m_buttons[i]->show(there);
        if (!there)
            continue;
        const int w = m_buttons[i]->width();
        m_buttons[i]->place(box(x, head + 4, w, 20));
        x += w + 8;
    }
    if (hasFilter()) {
        // Too narrow for both: the field explains itself.
        const bool named = r.right - 8 - (x + 46) >= 80;
        const int field = std::max<int>(r.right - 168, named ? x + 46 : x);
        m_filterLabel->show(named);
        m_filterLabel->place(rect(field - 46, head + 6, field - 4, head + 22));
        m_filter->place(rect(field, head + 3, r.right - 8, head + 25));
    }
    if (pop) {
        m_sortLabel->place(box(left + 8, head + 6, 48, 16));
        m_sort->place(box(left + by, head + 4, sort, 20));
    }
    m_list->show(m_showSources);
    if (m_showSources)
        m_list->place(rect(0, head + 1, kSources - 1, bottom));
    m_awayTitle->show(m_away);
    m_awayText->show(m_away);
    m_choose->show(m_away);
    m_awayTitle->place(rect(12, kHeader + 6, r.right - 12, kHeader + 22));
    m_awayText->place(rect(12, kHeader + 24, r.right - m_choose->width() - 20, kHeader + 40));
    m_choose->place(rect(r.right - m_choose->width() - 10, kHeader + 20, r.right - 10, kHeader + 40));
    // A library that can't be shown: the reason has the whole place.
    const bool trouble = !m_away && !m_troubled.empty();
    m_trouble->show(trouble);
    m_trouble->place(rect(left, top + 1, r.right, bottom));
    const bool about = !m_head->empty() && !trouble;
    m_head->show(about);
    m_head->place(rect(left, top, r.right, top + PageHead::kHeight));
    const Rect content = rect(left, top + 1 + (about ? PageHead::kHeight : 0), trouble ? left : r.right, trouble ? top + 1 : bottom);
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
    // A magnifying glass says what the field is for.
    const RGBColor lens = active() ? RGBColor{0x4444, 0x4444, 0x4444} : RGBColor{0x9999, 0x9999, 0x9999};
    const int x = m_search->frame.left - 20, y = 10;
    RGBForeColor(&lens);
    PenSize(2, 2);
    const Rect glass = box(x, y, 10, 10);
    FrameOval(&glass);
    MoveTo(short(x + 8), short(y + 8));
    LineTo(short(x + 11), short(y + 11));
    PenNormal();
    ForeColor(blackColor);
    const int head = kHeader + (m_away ? kStrip : 0);
    if (m_away) {
        const Rect strip = rect(-1, kHeader, r.right + 1, head + 1);
        DrawThemeWindowHeader(&strip, state);
    }
    if (m_showSources) {
        ForeColor(blackColor);
        MoveTo(kSources - 1, head + 1);
        LineTo(kSources - 1, short(r.bottom - kStatus - 1));
    }
}

// Roon's windows for a Server that isn't there, in a strip under the header; nothing is said about the first seconds.
void Browser::connection()
{
    static bool known = false;   // there was a connection since Loom Legacy was opened
    const Backend &b = Backend::get();
    const bool there = jstr(b.prop("internalLink")) == "connected";
    known |= there;
    int away = m_away;
    if (there || jbool(b.prop("coreVersionMismatch"), "active")) {
        m_awaySoon.stop();
        m_waiting = false;
        away = 0;
    } else if (!m_waiting) {
        m_waiting = true;
        m_awaySoon.start(3000);
    } else if (m_awayDue) {
        away = std::min(m_away + 1, 2);
        if (away == 1)
            m_awaySoon.start(30000);
    }
    m_awayDue = false;
    if (away) {
        m_awayTitle->set(!known ? "Looking for your Roon Server" : away == 2 ? "Uh oh, something’s not right" : "Waiting for your Roon Server");
        m_awayText->set(!known      ? "Make sure it is turned on and connected to your network."
                        : away == 2 ? "Make sure it is turned on and on the same network."
                                    : "Loom Legacy goes on as soon as it is available.");
    }
    // Its database can't be shown: what Roon says about it.
    std::vector<Block> blocks;
    const Json &l = b.prop("libraryStatus");
    static const std::set<std::string> bad = {"failed", "incompatible", "cannotOpen", "corrupt", "storageUnavailable"}, busy = {"upgrading", "cleaning"};
    const std::string state = there ? jstr(l, "state") : std::string();
    if (bad.contains(state) || busy.contains(state)) {
        std::string text;
        for (const Json &line : daemon2::asArray(jget(l, "lines")))
            if (line.is_string())
                text += (text.empty() ? "" : "\n") + line.get<std::string>();
        blocks.push_back({.kind = Block::Kind::Text, .id = "why", .title = jstr(l, "title").empty() ? (busy.contains(state) ? "One moment" : "There was an issue loading your library") : jstr(l, "title"), .text = {{text}}});
        std::vector<Action> ways;
        if (state == "corrupt")
            ways.push_back({"Backups…", [] { preferences("Backups"); }});
        if (bad.contains(state))
            ways.push_back({"Choose a Different Roon Server…", chooseServer});
        if (!ways.empty())
            blocks.push_back({.kind = Block::Kind::Buttons, .id = "ways", .actions = std::move(ways)});
    }
    const std::string troubled = blocks.empty() ? std::string() : state + l.dump();
    if (away == m_away && troubled == m_troubled)
        return;
    if (troubled != m_troubled)
        m_trouble->set(std::move(blocks));
    m_away = away;
    m_troubled = troubled;
    layout();
    const Rect all = size();
    InvalWindowRect(ref(), &all);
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

// ---- the Item menu

Chosen Browser::chosen() const
{
    const std::string &page = m_place.page;
    const Backend &b = Backend::get();
    std::vector<Json> rows;
    if (m_page->shown())
        rows = m_page->selection();
    else if (const Rows *r = this->rows())
    {
        static const std::set<std::string> whole = {"albums", "tracks", "artists", "composers", "works"};
        if (const int n = m_table ? m_table->selected() : int(m_grid->selection().size()); n > 1 && n == r->total() && whole.contains(library()))
            return {.kind = m_spec->kind, .hint = Json{{"context", library() == "tracks" ? "tracks" : "grid"}}, .all = library()};
        const std::vector<int> at = selection();
        for (const int i : at) {
            Json row = r->row(i);
            if (row.empty()) {   // not until it has come
                m_table ? m_table->rows.want(i, 1) : m_grid->rows.want(i, 1);
                return {};
            }
            rows.push_back(std::move(row));
        }
    }
    Chosen c;
    if (page == "folders")   // the storage: a folder's tracks are the business of the folder it is in
        return c;
    if (rows.empty()) {   // the page itself
        const std::string oid = page == "playlist" ? jstr(m_place.args, "oid") : page == "genre" ? jstr(b.prop("genre"), "oid") : page == "tag" ? jstr(b.prop("tagInfo"), "oid") : std::string();
        if ((page == "album" || page == "artist" || page == "work" || !oid.empty()) && (!m_page->shown() || (m_pages.mine() && !m_page->blank()))) {
            c.kind = page;
            c.of = m_place.args.dump();
            if (!oid.empty())
                c.oids = {oid};
            c.hint = Json{{"context", page + "Page"}};
        }
        return c;
    }
    static const std::map<std::string, std::string> contexts = {{"tracks", "tracks"}, {"playlist", "playlistItem"}, {"mix", "tracks"}, {"history", "history"}, {"listenlater", "listenLater"},
                                                                {"folder", "folder"}, {"home", "home"}, {"search", "search"}, {"tag", "tagItem"}};
    const auto context = contexts.find(page);
    c.hint = Json{{"context", context == contexts.end() ? "grid" : context->second}};
    if (page == "folder" && std::any_of(rows.begin(), rows.end(), [](const Json &r) { return jstr(r, "kind") == "folder"; })) {
        c.kind = "folder";
        for (const Json &r : rows)
            if ((jstr(r, "kind") == "folder" || jstr(r, "kind") == "track") && !jstr(r, "oid").empty())
                c.oids.push_back(jstr(r, "oid"));
        return c.oids.empty() ? Chosen() : c;
    }
    for (const Json &r : rows) {   // of one kind: the first one's
        std::string kind = m_page->shown() || m_spec->kind.empty() ? jstr(r, "kind") : m_spec->kind;
        const bool ofAlbum = kind == "albumTrack";
        if (ofAlbum)
            kind = "track";
        if (kind == "show")
            kind = "album";
        const std::string oid = jstr(r, "oid");
        if (oid.empty() || kind.empty() || (!c.kind.empty() && kind != c.kind))
            continue;
        c.kind = kind;
        c.oids.push_back(oid);
        if (rows.size() > 1)
            continue;
        c.hint["title"] = firstOf(r, {"title", "name"});
        if (ofAlbum) {
            c.hint["context"] = "albumTrack";
            c.hint["trackIndex"] = jget(r, "_i");
            Json credited = Json::array();
            for (const char *list : {"performedBy", "composedBy"})
                for (const Json &p : daemon2::asArray(jget(r, list)))
                    if (!jstr(p, "oid").empty() && std::none_of(credited.begin(), credited.end(), [&](const Json &x) { return jstr(x, "oid") == jstr(p, "oid"); }))
                        credited.push_back(p);
            c.hint["credited"] = std::move(credited);
        }
        if (const std::string list = jstr(r, "_dismiss"); !list.empty())
            c.hint["dismissList"] = list;
        if (kind == "station")
            c.hint["stationKey"] = jstr(r, "key");
        if (page == "playlist")
            c.hint["playlistItem"] = jstr(r, "key");
    }
    if (page == "tag")
        c.hint["tagOid"] = jstr(b.prop("tagInfo"), "oid");
    return c.oids.empty() ? Chosen() : c;
}

std::vector<Json> Browser::chosenRows() const
{
    std::vector<Json> out;
    if (const Rows *r = rows()) {
        const std::vector<int> at = selection();
        for (const int i : at)
            if (Json row = r->row(i); !row.empty())
                out.push_back(std::move(row));
        if (out.size() < at.size()) {
            for (const int i : at)
                if (r->row(i).empty())
                    m_table ? m_table->rows.want(i, 1) : m_grid->rows.want(i, 1);
            return {};
        }
    }
    return out;
}

bool Browser::choseAll() const
{
    const Rows *r = rows();
    const int n = !r ? 0 : m_table ? m_table->selected() : int(m_grid->selection().size());
    return n && n == r->total() && r->filter().empty();   // not what a filter left
}

bool Browser::hasFilter() const
{
    static const std::set<std::string> own = {"all", "alltracks", "playlist", "listenlater", "folder", "myliveradio"};
    if (!m_spec)
        return m_pages.filterable() && m_filtering;
    return !m_spec->sorts.empty() || own.contains(m_spec->page);
}

// Called whenever the page or its selection changed; the window is only laid out when a button did.
void Browser::bar()
{
    PageBar b = m_spec ? pageBar(*this) : PageBar();
    m_actions = std::move(b.actions);
    m_note = std::move(b.note);
    std::vector<std::string> titles;
    for (const Action &a : m_actions)
        titles.push_back(a.title);
    for (size_t i = 0; i < m_actions.size() && i < m_buttons.size(); ++i) {
        if (i >= m_titles.size() || m_titles[i] != titles[i])
            m_buttons[i]->setTitle(titles[i]);
        m_buttons[i]->setMenu(m_actions[i].menu);
        m_buttons[i]->enable(m_actions[i].enabled);
    }
    const bool had = !m_head->empty();
    m_head->set(b.pictures, b.about, std::move(b.press));
    if (titles == m_titles && had != m_head->empty())
        return;
    m_titles = std::move(titles);
    layout();
    const Rect all = size();
    InvalWindowRect(ref(), &all);
}

void Browser::folderRows()
{
    const std::string folder = m_place.page == "playlists" ? jstr(m_place.args, "folder") : std::string();
    if (folder.empty()) {
        if (m_place.page == "playlists" && !(Backend::get().prop("playlistsError").is_string() && Backend::get().prop("playlistsError").get<std::string>().empty()) && Backend::get().prop("playlistsError").is_string())
            (m_table ? m_table->empty : m_grid->empty) = "An error has occurred.";
        return;
    }
    Json in = Json::array();
    for (const Json &p : daemon2::asArray(Backend::get().prop("playlistRows")))
        if (jstr(p, "folderId") == folder)
            in.push_back(p);
    const Json folders = daemon2::asArray(Backend::get().prop("playlistFolders"));
    const auto at = std::find_if(folders.begin(), folders.end(), [&](const Json &f) { return jstr(f, "id") == folder; });
    std::string none = "No playlists here yet! Create a new playlist, or browse to another folder.";
    if (at == folders.end()) {
        none = folders.empty() ? "Loading…" : "This folder has been deleted. Please select another.";
    } else if (const int type = jint(*at, "folderType"); type >= 5) {   // of a service, which shows nothing without its account
        static const std::map<int, const char *> services = {{5, "tidal"}, {6, "qobuz"}, {7, "kkbox"}};
        if (const auto s = services.find(type); s != services.end())
            for (const Json &l : daemon2::asArray(Backend::get().prop("serviceLogins")))
                if (jstr(l, "id") == s->second && l.contains("signedIn") && !jbool(l, "signedIn"))
                    none = "You aren't signed in to " + jstr(l, "name") + ". Sign in under Services in Preferences.";
    }
    (m_table ? m_table->empty : m_grid->empty) = none;
    (m_table ? m_table->rows : m_grid->rows).setList(std::move(in));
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
    case Command::Filter: return hasFilter() || (!m_spec && m_pages.filterable());
    case Command::Find:
    case Command::SourceList:
    case Command::Refresh: return true;
    case Command::FilterColumns: return library() == "tracks" || library() == "works";
    case Command::Focus: return (!m_spec && m_place.page == "album") || !library().empty() && library() != "genres" && library() != "tags" && library() != "playlists" && library() != "history";
    case Command::Favorites: return (!m_spec && m_place.page == "album") || (!library().empty() && library() != "genres" && library() != "history" && library() != "tags");
    case Command::Columns: return m_table != nullptr;
    case Command::AsIcons:
    case Command::AsList: return m_spec && m_spec->covers;
    case Command::Clear: return m_place.page == "playlist" && jbool(Backend::get().prop("playlistInfo"), "editable") && !jbool(Backend::get().prop("playlistInfo"), "smart") && !selection().empty();
    default: return false;
    }
}

bool Browser::otherKey(char c)
{
    if ((c != kBackspaceCharCode && c != kDeleteCharCode) || !can(Command::Clear))
        return false;
    run(Command::Clear);
    return true;
}

void Browser::run(Command c)
{
    switch (c) {
    case Command::Back: back(); break;
    case Command::Forward: forward(); break;
    case Command::Find:   // the Search page, with what was looked for lately
        if (m_place.page != "search" || !jstr(m_place.args, "terms").empty()) {
            Backend::get().call("searchSuggestClear");
            go("search");
        }
        focus(m_search);
        m_search->selectAll();
        break;
    case Command::Filter:
        if (!hasFilter()) {
            m_filtering = true;
            layout();
            const Rect all = size();
            InvalWindowRect(ref(), &all);
        }
        focus(m_filter);
        m_filter->selectAll();
        break;
    case Command::SourceList: {
        m_showSources = !m_showSources;
        App::get().prefs.setValue("sourceList", m_showSources);   // the next windows are like this one
        App::get().prefs.sync();
        layout();
        const Rect r = size();
        InvalWindowRect(ref(), &r);
        break;
    }
    case Command::Refresh: load(); break;
    case Command::Clear: {
        std::vector<std::string> items;
        for (const Json &r : chosenRows())
            if (!jstr(r, "key").empty())
                items.push_back(jstr(r, "key"));
        if (!items.empty())
            removeFromPlaylist(items);
        break;
    }
    case Command::Focus: m_spec ? focusDialog(library()) : m_pages.albumFocus(); break;
    case Command::FilterColumns: columnFilters(library()); break;
    case Command::Favorites:
        if (!m_spec) {
            m_pages.onlyFavorites(!m_pages.onlyFavorites());
            break;
        }
        changeView(library(), "favorites", !favorites()); break;
    case Command::Columns: columnsDialog(m_spec->page, m_table); break;
    case Command::AsIcons:
    case Command::AsList:
        App::get().prefs.setValue("list/" + m_spec->page, c == Command::AsList);
        App::get().prefs.sync();
        showPlace(m_place);
        break;
    default: break;
    }
}

} // namespace loom::macos9
