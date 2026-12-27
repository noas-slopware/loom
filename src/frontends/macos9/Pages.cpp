#include "Pages.h"

#include "App.h"

#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using daemon2::asArray;
using daemon2::asObject;

std::string clock(int seconds)
{
    if (seconds <= 0)
        return {};
    return seconds >= 3600 ? std::format("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60) : std::format("{}:{:02}", seconds / 60, seconds % 60);
}

std::string firstOf(const Json &row, std::initializer_list<const char *> keys)
{
    for (const char *k : keys)
        if (std::string s = jstr(row, k); !s.empty())
            return s;
    return {};
}

CellText cellOf(const Json &row)
{
    CellText t;
    t.image = firstOf(row, {"image", "coverImage"});
    if (const Json &some = jget(row, "images"); t.image.empty() && some.is_array() && !some.empty() && some[0].is_string())
        t.image = some[0].get<std::string>();
    t.title = firstOf(row, {"title", "name"});
    t.subtitle = firstOf(row, {"artist", "subtitle", "trailing"});
    return t;
}

namespace {

std::map<std::string, const Pages *> g_owner;   // by kind of page

void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }

void openAlbumsFocused(const std::string &column, const std::string &id, const std::string &text, bool apart)
{
    Backend::get().state.setAlbumsView(Json{{"focus", Json::array({Json{{"column", column}, {"id", id}, {"text", text}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}});
    App::get().open("albums", Json::object(), apart);
}

Span artistLink(const std::string &name, const std::string &key, const std::string &oid)
{
    if (key.empty() && oid.empty())
        return {name};
    return {name, [key, oid](bool apart) { App::get().open("artist", key.empty() ? Json{{"oid", oid}} : Json{{"key", key}}, apart); }};
}

Rich people(const Json &list, size_t most = 1000)
{
    Rich out;
    size_t n = 0;
    for (const Json &p : asArray(list)) {
        if (n == most) {
            out.push_back({" + " + std::to_string(list.size() - most) + " more"});
            break;
        }
        if (n++)
            out.push_back({", "});
        out.push_back(p.is_string() ? Span{p.get<std::string>()} : artistLink(jstr(p, "name"), jstr(p, "key"), jstr(p, "oid")));
    }
    return out;
}

Rich genres(const Json &list)
{
    Rich out;
    for (const Json &g : asArray(list)) {
        if (!g.is_string())
            continue;
        if (!out.empty())
            out.push_back({", "});
        out.push_back({g.get<std::string>(), [name = g.get<std::string>()](bool apart) { App::get().open("genre", Json{{"name", name}}, apart); }});
    }
    return out;
}

Rich tags(const Json &list)
{
    Rich out;
    for (const Json &t : asArray(list)) {
        if (!out.empty())
            out.push_back({", "});
        out.push_back({jstr(t, "name"), [id = jstr(t, "key")](bool apart) { App::get().open("tag", Json{{"id", id}}, apart); }});
    }
    return out;
}

std::string joined(std::initializer_list<std::string> parts, const char *between = " · ")
{
    std::string out;
    for (const std::string &p : parts)
        if (!p.empty())
            out += (out.empty() ? "" : between) + p;
    return out;
}

// "1 album", "3 albums"
std::string count(int n, const char *one, const char *more) { return std::to_string(n) + " " + (n == 1 ? one : more); }

std::string hours(int m) { return m >= 60 ? std::to_string(m / 60) + " hr " + std::to_string(m % 60) + " min" : std::to_string(m) + " min"; }

std::string lengthText(int s)
{
    if (s < 60)
        return count(s, "second", "seconds");
    if (const int m = (s + 30) / 60; m < 60)
        return count(m, "minute", "minutes");
    const int h = s / 3600, m = (s % 3600 + 30) / 60;
    return m ? std::to_string(h) + "hr " + std::to_string(m) + "min" : count(h, "hour", "hours");
}

std::string stars(int halves) { return halves % 2 ? std::to_string(halves / 2) + ".5 stars" : count(halves / 2, "star", "stars"); }

// Roon's texts are in a kind of Markdown: its words, with the links that lead to something here.
Rich editorial(const Json &source)
{
    const std::string md = jstr(source, "text");
    const auto target = [&](const std::string &name) -> std::function<void(bool)> {
        for (const char *list : {"links", "mentions"})
            for (const Json &l : asArray(jget(source, list)))
                if (jstr(l, "name") == name && !jstr(l, "key").empty())
                    return [kind = jstr(l, "kind"), key = jstr(l, "key")](bool apart) { openItem(Json{{"key", key}, {"kind", kind.empty() ? "artist" : kind}}, "", apart); };
        return {};
    };
    Rich out = {{""}};
    const auto say = [&](std::string_view s) {
        if (out.back().run)
            out.push_back({""});
        out.back().text += s;
    };
    for (size_t i = 0; i < md.size();) {
        const char c = md[i];
        const bool begins = i == 0 || md[i - 1] == '\n';
        if (c == '\r') {
            ++i;
        } else if (begins && c == '#') {
            while (i < md.size() && (md[i] == '#' || md[i] == ' '))
                ++i;
        } else if (c == '*' || (c == '_' && i + 1 < md.size() && md[i + 1] == '_') || c == '`') {
            i += c == '_' ? 2 : 1;
        } else if (c == '[' || (c == '!' && i + 1 < md.size() && md[i + 1] == '[')) {
            const size_t from = md.find('[', i) + 1, mid = md.find("](", from), nl = md.find('\n', i);
            if (mid == std::string::npos || mid > nl) {
                say(md.substr(i++, 1));
                continue;
            }
            size_t end = mid + 2;
            for (int depth = 1; end < md.size() && depth; ++end)
                depth += md[end] == '(' ? 1 : md[end] == ')' ? -1 : 0;
            if (const std::string label = md.substr(from, mid - from); c == '[') {
                if (auto run = target(label))
                    out.push_back({label, std::move(run)});
                else
                    say(label);
            }
            i = end;
        } else {
            size_t end = md.find_first_of("\r\n*_`[!#", i + 1);
            end = std::min(end, md.size());
            say(std::string_view(md).substr(i, end - i));
            i = end;
        }
    }
    std::string by = joined({jstr(source, "author"), jstr(source, "source")}, ", ");
    if (!by.empty())
        say("\n" + by);
    return out;
}

Block covers(std::string id, std::string title, const Json &rows, std::string kind, Icon icon = Icon::Album, int show = 1)
{
    Block b{.kind = Block::Kind::Covers, .id = std::move(id), .title = std::move(title), .icon = icon, .show = show, .rows = asArray(rows), .rowKind = kind, .cell = cellOf};
    b.open = [kind = std::move(kind)](const Json &row, bool apart) { openItem(row, kind, apart); };
    return b;
}

void add(std::vector<Block> &out, Block b)
{
    if ((b.kind == Block::Kind::Covers || b.kind == Block::Kind::Tracks) ? !b.rows.empty() : b.kind == Block::Kind::Text ? !b.text.empty() : b.kind == Block::Kind::Facts ? !b.facts.empty() : true)
        out.push_back(std::move(b));
}

std::function<std::string(const Json &)> field(const char *name)
{
    return [name](const Json &row) { return jstr(row, name); };
}

Block tracks(std::string id, std::string title, const Json &rows)
{
    Block b{.kind = Block::Kind::Tracks, .id = std::move(id), .title = std::move(title), .rows = asArray(rows), .rowKind = "track"};
    b.columns = {{"", 200, field("title")},
                 {"", 140, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
                 {"", 140, [](const Json &r) { return firstOf(r, {"albumTitle", "detail", "album"}); }},
                 {"", 46, [](const Json &r) { return clock(jint(r, "length")); }, {}, teFlushRight}};
    b.open = [](const Json &row, bool apart) { openItem(row, "track", apart); };
    return b;
}

Json head(const Json &rows, size_t n)
{
    Json out = Json::array();
    for (const Json &r : asArray(rows)) {
        if (out.size() == n)
            break;
        out.push_back(r);
    }
    return out;
}

Block facts(std::string id, std::string title, std::vector<std::pair<std::string, Rich>> all)
{
    Block b{.kind = Block::Kind::Facts, .id = std::move(id), .title = std::move(title)};
    for (auto &f : all) {
        std::string text;
        for (const Span &s : f.second)
            text += s.text;
        if (!text.empty())
            b.facts.push_back(std::move(f));
    }
    return b;
}

Rich plain(std::string s) { return {{std::move(s)}}; }

} // namespace

void openItem(const Json &row, const std::string &kind, bool apart)
{
    if (row.empty())
        return;
    const std::string k = kind.empty() ? jstr(row, "kind") : kind, key = jstr(row, "key"), oid = jstr(row, "oid"), title = firstOf(row, {"title", "name"});
    App &app = App::get();
    if (k == "album" || k == "show")
        app.open("album", Json{{"key", key}}, apart);
    else if (k == "artist" || k == "composer")
        app.open("artist", key.empty() ? Json{{"oid", oid}} : Json{{"key", key}}, apart);
    else if (k == "work")
        app.open("work", Json{{"key", key}}, apart);
    else if (k == "playlist")
        app.open("playlist", Json{{"oid", oid}}, apart);
    else if (k == "genre")
        app.open("genre", Json{{"name", title}}, apart);
    else if (k == "tag")
        app.open("tag", Json{{"id", key}}, apart);
    else if (k == "mix")
        app.open("mix", Json{{"oid", oid}}, apart);
    else if (k == "folder")
        app.open("folder", Json{{"location", jstr(row, "location")}, {"path", jstr(row, "path")}}, apart);
    else if (k == "label")
        openAlbumsFocused("labels", oid.empty() ? key : oid, title, apart);
    else if (k == "track")
        call("trackAction", Json{{"oid", oid}, {"action", "now"}});
    else
        call("activateRow", row);
}

// ---- which page, whose

Pages::Pages(std::function<void()> remake)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(0);
    m_soon.setCallback(std::move(remake));
}

Pages::~Pages()
{
    std::erase_if(g_owner, [this](const auto &o) { return o.second == this; });
}

const std::map<std::string, Pages::Kind> &Pages::kinds()
{
    static const std::map<std::string, Kind> all = {
        {"album", {"album", &Pages::album}},   {"artist", {"artist", &Pages::artist}},       {"work", {"work", &Pages::work}},
        {"genre", {"genre", &Pages::genre}},   {"tag", {"tagInfo", &Pages::tag}},             {"search", {"searchView", &Pages::search}},
        {"home", {"home", &Pages::home}},      {"service", {"", &Pages::service}},            {"liveradio", {"", &Pages::radio}},
        {"discover", {"discover", &Pages::discover}}, {"shelves", {"", &Pages::shelves}},  {"stations", {"", &Pages::stations}},
    };
    return all;
}

std::string Pages::family(const std::string &page) { return page.substr(0, page.find(':')); }
bool Pages::has(const std::string &page) { return kinds().contains(family(page)); }
const Json &Pages::prop() const { return Backend::get().prop(kinds().at(m_kind).prop); }

void Pages::open(const std::string &page, const Json &args)
{
    m_page = page;
    m_kind = has(page) ? family(page) : std::string();
    m_args = args;
    m_chosen.clear();
    m_rows.clear();
    m_asked.clear();
    m_soon.stop();
    if (!m_kind.empty())
        load();
}

void Pages::load()
{
    const std::string id = m_kind == "tag" ? "id" : m_kind == "genre" ? "name" : m_kind == "search" ? "terms" : "key";
    const bool alone = m_kind == "home" || kinds().at(m_kind).prop.empty();
    const std::string want = jstr(m_args, id.c_str());
    m_fresh = alone || (!want.empty() && jstr(prop(), id.c_str()) == want);
    g_owner[m_kind] = this;
    m_asked.clear();
    if (m_kind == "album")
        call("openAlbum", Json{{"key", want}});
    else if (m_kind == "artist")
        call("openArtist", m_args);
    else if (m_kind == "work")
        call("openWork", Json{{"key", want}});
    else if (m_kind == "genre")
        call("openGenre", Json{{"name", want}});
    else if (m_kind == "tag")
        call("openTag", Json{{"id", want}});
    else if (m_kind == "search")
        call("search", Json{{"terms", want}});
    else if (m_kind == "home")
        call("loadHome");
    else if (m_kind == "discover")
        call("discoverLoad", Json{{"birthYear", 0}, {"maxCount", 0}});
    else if (m_kind == "liveradio")
        for (const char *list : {"recentradio", "liveradio", "localradio", "radiocategories"})
            call("loadList", Json{{"name", list}});
    else if (m_kind == "stations")
        for (const char *list : {"radiocategorylocal", "radiocategorychildren", "radiocategorystations"})
            call("loadList", Json{{"name", list}, {"category", jstr(m_args, "category")}});
}

bool Pages::mine() const
{
    if (m_kind.empty() || kinds().at(m_kind).prop.empty())
        return true;
    const auto o = g_owner.find(m_kind);
    return o != g_owner.end() && o->second == this;
}

void Pages::changed(const std::set<std::string> &names)
{
    if (m_kind.empty() || !mine())
        return;
    if (const std::string &p = kinds().at(m_kind).prop; !p.empty() && names.contains(p)) {
        m_fresh = true;
        m_soon.start();
    }
    if ((m_kind == "home" || m_kind == "service") && (names.contains("services") || names.contains("features")))
        m_soon.start();
    if (names.contains("playActions") || (names.contains("modelStatus") && m_kind == "service"))
        m_soon.start();
}

std::string Pages::title() const
{
    if (m_kind == "service") {
        for (const Json &s : asArray(Backend::get().prop("services")))
            if ("service:" + jstr(s, "id") == m_page)
                return jstr(s, "name");
        return "Streaming";
    }
    if (m_kind == "home")
        return "Home";
    if (m_kind == "liveradio")
        return "Live Radio";
    if (m_kind == "discover")
        return "Discover";
    if (m_kind == "search")
        return "Search";
    if (m_kind == "genre" || m_kind == "shelves")
        return jstr(m_args, "name");
    if (m_kind == "stations")
        return jstr(m_args, "title");
    if (m_fresh)
        if (const std::string t = firstOf(prop(), {"title", "name"}); !t.empty())
            return t;
    return kindTitle();
}

std::string Pages::kindTitle() const
{
    return m_kind == "album" ? "Album" : m_kind == "artist" ? "Artist" : m_kind == "work" ? "Composition" : m_kind == "tag" ? "Tag" : m_kind == "genre" ? "Genre" : "Loom";
}

std::string Pages::waiting() const
{
    if (m_kind.empty())
        return {};
    if (m_fresh && !kinds().at(m_kind).prop.empty())
        if (const std::string s = jstr(prop(), "statusText"); !s.empty())
            return s;
    if (m_kind == "search" && m_fresh && jstr(prop(), "state") != "loading")
        return jstr(m_args, "terms").empty() ? "Type what to look for in the field above" : "No results found";
    return m_kind == "search" ? "Searching…" : "Loading…";
}

std::vector<Block> Pages::blocks()
{
    if (m_kind.empty() || !m_fresh)
        return {};
    return (this->*kinds().at(m_kind).make)();
}

// ---- helpers of the pages

Json Pages::rowsOf(const std::string &model, int most)
{
    auto &r = m_rows[model];
    if (!r) {
        r = std::make_unique<Rows>();
        r->setModel(model);
        r->reset.connect(m_life, [this] { m_soon.start(); });
        r->changed.connect(m_life, [this](int, int) { m_soon.start(); });
    }
    const int n = std::min(most, r->count());
    r->want(0, n);
    Json out = Json::array();
    for (int i = 0; i < n; ++i)
        if (Json row = r->row(i); !row.empty())
            out.push_back(std::move(row));
    return out;
}

bool Pages::known(const std::string &model) { return !m_rows.contains(model) || !m_rows[model]->loading(); }

void Pages::shelf(const std::string &service, const std::string &method, int n, const Json &more)
{
    const std::string path = jstr(more, "path"), key = service + "/" + method + (path.empty() ? "" : "/" + path);
    if (!m_asked.insert(key).second)
        return;
    Json c = more;
    c["service"] = service;
    c["method"] = method;
    c["key"] = key;
    if (n)
        c["count"] = n;
    call("shelf", c);
}

std::string Pages::chosen(const std::string &what, const std::string &otherwise) const
{
    const auto c = m_chosen.find(what);
    return c == m_chosen.end() ? otherwise : c->second;
}

// A button with the current choice; its menu has the others.
Action Pages::choice(const std::string &what, const std::string &otherwise, std::vector<std::pair<std::string, std::string>> options)
{
    const std::string now = chosen(what, otherwise);
    std::string title;
    for (const auto &[id, text] : options)
        if (id == now)
            title = text;
    return {.title = title, .run = {}, .menu = [this, what, now, options = std::move(options)] {
                Entries e;
                for (const auto &[id, text] : options)
                    e.push_back({.text = text, .run = [this, what, id] {
                                     m_chosen[what] = id;
                                     m_soon.start();
                                 }, .checked = id == now});
                return e;
            }};
}

// Settings > Play actions: the first is a button, the others are in the menu beside it.
std::vector<Action> Pages::playActions(const std::string &category, std::function<void(const std::string &how)> play) const
{
    const Json &pa = Backend::get().prop("playActions"), &labels = jget(pa, "labels");
    std::vector<std::string> items;
    bool found = false;
    for (const Json &c : asArray(jget(pa, "categories")))
        if (jstr(c, "id") == category) {
            found = true;
            for (const Json &i : asArray(jget(c, "items")))
                items.push_back(i.get<std::string>());
        }
    if (!found)
        items = {"now", "shuffle", "next", "queue", "radio"};
    const auto label = [&](const std::string &how) {
        const std::string l = jstr(labels, how.c_str());
        return !l.empty() ? l : how == "now" ? "Play now" : how == "shuffle" ? "Shuffle" : how == "next" ? "Add next" : how == "queue" ? "Queue" : "Start radio";
    };
    std::vector<Action> out;
    if (items.empty())
        return out;
    out.push_back({.title = label(items[0]), .run = [play, how = items[0]] { play(how); }});
    if (items.size() > 1) {
        std::vector<std::pair<std::string, std::string>> others;
        for (size_t i = 1; i < items.size(); ++i)
            others.emplace_back(items[i], label(items[i]));
        out.push_back({.title = "Play", .run = {}, .menu = [play, others] {
                           Entries e;
                           for (const auto &[how, text] : others)
                               e.push_back({.text = text, .run = [play, how] { play(how); }});
                           return e;
                       }});
    }
    return out;
}

// ---- album

Pages::Blocks Pages::album()
{
    const Json &a = prop();
    Blocks out;
    if (jstr(a, "title").empty())
        return out;
    const std::string key = jstr(a, "key"), oid = jstr(a, "oid"), source = jstr(a, "source");
    const bool banned = jbool(a, "banned"), favorite = jbool(a, "favorite"), later = jbool(a, "listenLater"), pick = jbool(a, "isPick");

    Block h{.kind = Block::Kind::Head, .id = "head", .image = jstr(a, "image"), .name = jstr(a, "title"), .icon = Icon::Album};
    const auto line = [&](Rich r) {
        if (!r.empty() && (r.size() > 1 || !r[0].text.empty()))
            h.lines.push_back(std::move(r));
    };
    const Json &artists = jget(a, "artists");
    line(artists.is_array() && !artists.empty() ? people(artists, 6) : plain(jstr(a, "artist")));
    line(plain(joined({jstr(a, "date"), jstr(a, "typeName"), jbool(a, "hidden") ? "Hidden" : "", jget(a, "identified").is_boolean() && !jbool(a, "identified") ? "Unidentified" : "",
                       jbool(a, "isDuplicate") ? "Duplicate" : "", banned ? "Banned" : favorite ? "Favorite" : "", pick ? "Album pick" : "", later ? "Listen Later" : ""})));
    line(genres(jget(a, "genres")));
    line(tags(jget(a, "tags")));
    const int mineStars = jint(a, "profileRating"), theirs = jint(a, "rating");
    line(plain(mineStars > 0 ? "Your rating: " + stars(mineStars) : theirs > 0 ? "Rating: " + stars(theirs) : ""));

    h.actions = playActions("albums", [key](const std::string &how) { call("playAlbum", Json{{"key", key}, {"how", how}}); });
    const auto act = [](const char *what) { return [what] { call("albumAction", Json{{"action", what}}); }; };
    if (!jbool(a, "inLibrary") && source != "local" && !jbool(a, "isShow") && !banned && !key.empty())
        h.actions.push_back({.title = "Add to Library", .run = act("addLibrary")});
    h.actions.push_back({.title = "Album", .run = {}, .menu = [=] {
                             Entries e;
                             e.push_back({.text = "Favorite", .run = act(favorite ? "unfavorite" : "favorite"), .checked = favorite});
                             if (source != "local")
                                 e.push_back({.text = "Banned", .run = act(banned ? "unban" : "ban"), .checked = banned});
                             e.push_back({.text = "Listen Later", .run = act(later ? "removeListenLater" : "listenLater"), .checked = later});
                             if (!oid.empty()) {
                                 e.push_back({.text = "Album Pick", .run = [oid, pick] { call("albumPick", Json{{"oid", oid}, {"on", !pick}}); }, .checked = pick});
                                 Entry rate{.text = "Rating", .run = {}};
                                 rate.sub.push_back({.text = "None", .run = [oid] { call("albumRating", Json{{"oid", oid}, {"clear", true}}); }, .checked = mineStars <= 0});
                                 for (int s = 1; s <= 10; ++s)
                                     rate.sub.push_back({.text = stars(s), .run = [oid, s] { call("albumRating", Json{{"oid", oid}, {"stars", s}}); }, .checked = mineStars == s});
                                 e.push_back(std::move(rate));
                             }
                             return e;
                         }});
    out.push_back(std::move(h));

    if (jbool(a, "missingTracks")) {
        Rich r;
        for (const Json &c : asArray(jget(a, "completeAlbum")))
            r.push_back({jstr(c, "text") + "\n", [c](bool) { call("openStreamingAlbum", Json{{"service", jstr(c, "service")}, {"id", jget(c, "id")}}); }});
        add(out, {.kind = Block::Kind::Text, .id = "complete", .text = std::move(r)});
    }
    const Json &reviews = jget(a, "reviews");
    for (size_t i = 0; reviews.is_array() && i < reviews.size(); ++i)
        add(out, {.kind = Block::Kind::Text, .id = "review" + std::to_string(i), .title = "Review", .closed = i > 0, .text = editorial(reviews[i]), .show = 6});

    // The tracks, with a heading for each disc, composition and section.
    const bool discs = jbool(a, "multiDisc"), mixed = jbool(a, "mixedFormats");
    Block t{.kind = Block::Kind::Tracks, .id = "tracks", .title = "Tracks", .rowKind = "albumTrack"};
    t.rows = Json::array();
    std::string disc, work;
    const Json &list = jget(a, "tracks");
    const int only = std::atoi(chosen("disc", "0").c_str());
    for (size_t i = 0; list.is_array() && i < list.size(); ++i) {
        Json r = list[i];
        const int d = std::max(1, jint(r, "disc"));
        if (only && d != only)
            continue;
        if (discs && std::to_string(d) != disc) {
            disc = std::to_string(d);
            const Json &meta = jget(jget(a, "discHeaders"), disc.c_str());
            const std::string name = jstr(meta, "title");
            const int n = jint(meta, "tracks");
            t.rows.push_back(Json{{"_head", joined({name.empty() ? "Disc " + disc : name, jstr(meta, "date"), n ? count(n, "song", "songs") : "", clock(jint(meta, "lengthSeconds"))})}, {"_link", t.links.size()}});
            t.links.push_back({"Play disc", [d](bool) { call("playAlbumDisc", Json{{"disc", d}, {"how", "now"}}); }});
            work.clear();
        }
        const std::string w = jstr(r, "partName").empty() ? "" : joined({jstr(r, "sectionName")});
        if (!w.empty() && w != work)
            t.rows.push_back(Json{{"_head", w}});
        work = w;
        r["_i"] = i;
        t.rows.push_back(std::move(r));
    }
    if (Backend::get().prop("showTrackNumbers") == Json(true))
        t.columns.push_back({"", 28, field("number"), {}, teFlushRight});
    t.columns.push_back({"", 200, [](const Json &r) { return firstOf(r, {"partName", "title"}); }});
    t.columns.push_back({"", 150, field("artist")});
    if (mixed)
        t.columns.push_back({"", 64, field("format")});
    t.columns.push_back({"", 20, [](const Json &r) { return std::string(jbool(r, "favorite") ? "♥" : ""); }, {}, teCenter});
    t.columns.push_back({"", 30, [](const Json &r) { const int n = jint(r, "plays"); return n > 0 ? std::to_string(n) : std::string(); }, {}, teFlushRight});
    t.columns.push_back({"", 46, [](const Json &r) { return clock(jint(r, "length")); }, {}, teFlushRight});
    t.dimmed = [](const Json &r) { return jbool(r, "hidden") || (jget(r, "available").is_boolean() && !jbool(r, "available")); };
    t.bold = [](const Json &r) {
        const std::string k = jstr(r, "key");
        return !k.empty() && k == jstr(Backend::get().prop("nowPlayingInfo"), "trackKey");
    };
    t.open = [](const Json &r, bool) { call("playAlbumTrack", Json{{"index", jget(r, "_i")}, {"how", "from"}}); };
    add(out, std::move(t));

    // Credits, a line for each person.
    const Json &credited = jget(a, "credited");
    std::vector<std::pair<std::string, Rich>> credits;
    for (const Json &c : asArray(credited)) {
        Rich r = {artistLink(jstr(c, "name"), jstr(c, "key"), jstr(c, "oid"))};
        const int n = jint(c, "trackCount");
        r.push_back({" (" + count(n, "track", "tracks") + ")"});
        credits.emplace_back(jstr(c, "role"), std::move(r));
    }
    Block cr = facts("credits", "Credits", std::move(credits));
    cr.closed = true;
    add(out, std::move(cr));

    static const std::map<std::string, std::string> services = {{"tidal", "TIDAL"}, {"qobuz", "Qobuz"}, {"kkbox", "KKBOX"}, {"nugs", "nugs"}};
    const auto sv = services.find(source);
    const std::string from = jstr(a, "recordingStartDate"), to = jstr(a, "recordingEndDate"), first = jstr(a, "originalReleaseDate");
    Rich labels;
    for (const Json &l : asArray(jget(a, "labels"))) {
        const std::string name = l.is_string() ? l.get<std::string>() : jstr(l, "name");
        if (!labels.empty())
            labels.push_back({", "});
        labels.push_back({name, [name](bool apart) { openAlbumsFocused("labels", name, name, apart); }});
    }
    const double range = jget(a, "loudnessRange").is_number() ? jget(a, "loudnessRange").get<double>() : 0;
    const int seconds = jint(a, "lengthSeconds");
    add(out, facts("facts", "Information",
                   {{"Length", plain(seconds ? lengthText(seconds) : "")},
                    {"Type", plain(jstr(a, "typeLine"))},
                    {"Format", plain(joined({sv == services.end() ? "" : sv->second, firstOf(a, {"formatLong", "formatName", "formatString"}), jbool(a, "explicit") ? "Explicit" : ""}))},
                    {"Dynamic range", plain(range > 0 ? std::to_string(int(range + 0.5)) : "")},
                    {"Version", plain(jstr(a, "version"))},
                    {"Released", plain(jstr(a, "releaseDate"))},
                    {"Originally released", plain(first == jstr(a, "releaseDate") ? "" : first)},
                    {"Recorded", plain(to.empty() || to == from ? from : from.empty() ? to : from + " - " + to)},
                    {"Added", plain(jstr(a, "added"))},
                    {"Label", labels},
                    {"Country", plain(jstr(a, "country"))},
                    {"Product", plain(jstr(a, "productCode"))},
                    {"Catalog", plain(jstr(a, "catalogNumber"))}}));

    if (const Json &v = jget(a, "versions"); v.is_array() && v.size() > 1) {
        Block b{.kind = Block::Kind::Tracks, .id = "versions", .title = "Versions", .closed = true, .rows = v, .rowKind = "album"};
        b.columns = {{"", 200, field("title")}, {"", 100, field("version")}, {"", 130, [](const Json &r) { return firstOf(r, {"formatText", "format"}); }}, {"", 62, field("tracksText"), {}, teFlushRight}};
        b.bold = [](const Json &r) { return jbool(r, "current"); };
        b.open = [](const Json &r, bool apart) { openItem(r, "album", apart); };
        add(out, std::move(b));
    }
    const std::string who = jstr(a, "artist");
    if (const std::string line2 = jstr(a, "moreFromArtistTimelineTitle"); !line2.empty())
        add(out, covers("timeline", line2, jget(a, "moreFromArtistTimeline"), "album"));
    add(out, covers("more", "More from " + (who.empty() ? "this artist" : who) + " in your library", jget(a, "moreFromArtist"), "album"));
    add(out, covers("recommended", "Recommended for you", jget(a, "recommended"), "album"));
    add(out, covers("similar", "Similar albums", jget(a, "similar"), "album"));
    add(out, covers("collaborators", "More from collaborators", jget(jget(a, "moreFromCollaborators"), "albums"), "album"));
    add(out, covers("performers", "Similar performers", jget(a, "similarPerformers"), "artist", Icon::Artist));
    return out;
}

// ---- artist

Pages::Blocks Pages::artist()
{
    const Json &a = prop();
    Blocks out;
    const std::string name = jstr(a, "name"), oid = jstr(a, "oid"), key = jstr(a, "key");
    if (name.empty())
        return out;
    const bool favorite = jbool(a, "favorite"), banned = jbool(a, "banned"), later = jbool(a, "listenLater"), group = jbool(a, "isGroup");
    Block h{.kind = Block::Kind::Head, .id = "head", .image = firstOf(a, {"image", "avatar"}), .name = name, .icon = Icon::Artist};
    for (Rich r : {plain(jstr(a, "nativeName")), plain(joined({banned ? "Banned" : favorite ? "Favorite" : "", later ? "Listen Later" : ""})), genres(jget(a, "genres")), tags(jget(a, "tags"))})
        if (!r.empty() && !r[0].text.empty())
            h.lines.push_back(std::move(r));
    h.actions = playActions("composers_artists", [](const std::string &how) { call("playArtist", Json{{"how", how}}); });
    h.actions.push_back({.title = "Artist", .run = {}, .menu = [=] {
                             const auto act = [oid](const char *what) { return [oid, what] { call("itemAction", Json{{"kind", "artist"}, {"oid", oid}, {"action", what}, {"args", Json::object()}}); }; };
                             Entries e = {{.text = "Favorite", .run = act(favorite ? "unfavorite" : "favorite"), .checked = favorite},
                                          {.text = "Banned", .run = act(banned ? "unban" : "ban"), .checked = banned},
                                          {.text = "Listen Later", .run = later ? std::function<void()>([oid, name] { call("removeListenLater", Json{{"kind", "artist"}, {"oid", oid}, {"title", name}}); }) : act("listenLater"), .checked = later}};
                             e.push_back(line());
                             e.push_back({.text = "View All Albums", .run = [oid, name] { openAlbumsFocused("performers", oid, name, false); }});
                             return e;
                         }});
    out.push_back(std::move(h));

    const Json &sources = jget(a, "bioSources");
    if (sources.is_array() && !sources.empty()) {
        for (size_t i = 0; i < sources.size(); ++i)
            add(out, {.kind = Block::Kind::Text, .id = "bio" + std::to_string(i), .title = i ? "Biography (" + jstr(sources[i], "source") + ")" : "Biography", .closed = i > 0, .text = editorial(sources[i]), .show = 6});
    } else if (jget(a, "bio").is_object() && !jstr(jget(a, "bio"), "text").empty()) {
        add(out, {.kind = Block::Kind::Text, .id = "bio0", .title = "Biography", .text = editorial(jget(a, "bio")), .show = 6});
    }
    std::vector<std::pair<std::string, Rich>> f = {
        {group ? "Formed" : "Born", plain(joined({jstr(a, "born"), jstr(a, "from")}))},
        {group ? "Disbanded" : "Died", plain(joined({jstr(a, "died"), jstr(a, "agedText"), jstr(a, "diedPlace")}))},
        {"Also known as", plain(jstr(a, "aka"))},
        {"Member of", people(jget(a, "memberOf"))}};
    for (const Json &r : asArray(jget(a, "relatives")))
        if (jstr(r, "heading") != "Member of")
            f.emplace_back(jstr(r, "heading"), people(jget(r, "people")));
    add(out, facts("facts", "Information", std::move(f)));

    const Json &popular = jget(a, "popularTracks"), &own = jget(a, "libraryTracks");
    if ((popular.is_array() && !popular.empty()) || (own.is_array() && !own.empty())) {
        const bool none = !popular.is_array() || popular.empty(), both = !none && own.is_array() && !own.empty();
        const std::string which = chosen("tracks", none ? "library" : "popular");
        if (both)
            out.push_back({.kind = Block::Kind::Buttons, .id = "whichtracks", .actions = {choice("tracks", "popular", {{"popular", "Popular tracks"}, {"library", "Tracks in my library"}})}});
        const Json &rows = which == "library" ? own : popular;
        const bool all = chosen("alltracks", "").size();
        Block b = tracks("tracks", "Tracks", all ? rows : head(rows, 6));
        if (rows.size() > 6)
            b.link = {all ? "Show less" : "View all", [this, all](bool) {
                          m_chosen["alltracks"] = all ? "" : "1";
                          m_soon.start();
                      }};
        add(out, std::move(b));
    }
    int n = 0;
    for (const Json &g : asArray(jget(a, "libraryGroups"))) {
        const std::string t = jstr(g, "title");
        add(out, covers("library" + std::to_string(n), n ? t + " from my library" : "Albums in my library", jget(g, "albums"), "album", Icon::Album, n ? 1 : 2));
        ++n;
    }
    add(out, covers("libraryworks", "Compositions in your library", jget(a, "libraryWorks"), "work", Icon::Work));
    n = 0;
    for (const Json &g : asArray(jget(a, "discography")))
        add(out, covers("disco" + std::to_string(n++), jstr(g, "title"), jget(g, "albums"), "album"));
    if (jbool(a, "discographyLoading"))
        add(out, {.kind = Block::Kind::Text, .id = "discoloading", .text = plain("Loading the discography…")});
    add(out, covers("latest", "Latest releases", jget(a, "latest"), "album"));
    add(out, covers("new", "New releases for fans of " + name, jget(a, "newReleases"), "album"));
    add(out, covers("appears", "Appears on", jget(a, "appearsOn"), "album"));
    add(out, covers("recommended", "Recommended for you", jget(a, "recommended"), "album"));
    n = 0;
    for (const Json &g : asArray(jget(a, "worksByForm"))) {
        const std::string form = jstr(g, "form");
        add(out, covers("form" + std::to_string(n++), "Notable compositions" + (form.empty() ? "" : ": " + form), jget(g, "works"), "work", Icon::Work));
    }
    const auto persons = [&](const char *id, const std::string &title, const Json &rows) { add(out, covers(id, title, rows, "artist", Icon::Artist)); };
    persons("composers", "Similar composers", jget(a, "similarComposers"));
    persons("conductors", "Top conductors", jget(a, "topConductors"));
    persons("performers", "Top performers", jget(a, "topPerformers"));
    persons("ensembles", "Top ensembles", jget(a, "topEnsembles"));
    persons("members", "Members", jget(a, "members"));
    persons("similar", "Similar artists", jget(a, "similar"));
    if (const Json &p = jget(a, "heyday"); p.is_object()) {
        const std::string title = jstr(p, "title");
        const int from = jint(p, "startYear"), to = jint(p, "endYear");
        add(out, covers("heyday", (title.empty() ? "In their prime" : title) + " " + name + (from ? " (" + std::to_string(from) + "-" + (to ? std::to_string(to) : "") + ")" : ""), jget(p, "albums"), "album"));
    }
    persons("also", jstr(jget(a, "alsoFrom"), "title"), jget(jget(a, "alsoFrom"), "people"));
    persons("featured", "Featured collaboration", jget(jget(a, "featuredCollaboration"), "people"));
    add(out, tracks("featuredtracks", "Featured collaboration", head(jget(jget(a, "featuredCollaboration"), "tracks"), 6)));
    n = 0;
    for (const Json &r : asArray(jget(a, "related")))
        persons(("related" + std::to_string(n++)).c_str(), jstr(r, "heading"), jget(r, "people"));
    return out;
}

// ---- composition

Pages::Blocks Pages::work()
{
    const Json &w = prop();
    Blocks out;
    if (jstr(w, "title").empty())
        return out;
    const std::string oid = jstr(w, "oid");
    const bool favorite = jbool(w, "favorite");
    Block h{.kind = Block::Kind::Head, .id = "head", .image = jstr(w, "image"), .name = jstr(w, "title"), .icon = Icon::Work};
    const int minutes = jint(w, "minutes"), recordings = jint(w, "recordings");
    for (Rich r : {people(jget(w, "composers")), plain(firstOf(w, {"compositionDates", "year"})),
                   plain(joined({jstr(w, "period"), jstr(w, "instrumentation"), jstr(w, "form"), minutes ? count(minutes, "minute", "minutes") : ""})),
                   plain(joined({recordings ? count(recordings, "recording", "recordings") : "", favorite ? "Favorite" : ""})), tags(jget(w, "tags"))})
        if (!r.empty() && !r[0].text.empty())
            h.lines.push_back(std::move(r));
    h.actions = playActions("compositions", [oid](const std::string &how) { call("playWork", Json{{"how", how}, {"oid", oid}}); });
    h.actions.push_back({.title = "Composition", .run = {}, .menu = [oid, favorite] {
                             return Entries{{.text = "Favorite", .run = [oid, favorite] { call("itemAction", Json{{"kind", "work"}, {"oid", oid}, {"action", favorite ? "unfavorite" : "favorite"}, {"args", Json::object()}}); }, .checked = favorite}};
                         }});
    out.push_back(std::move(h));
    const Json &about = jget(w, "descriptions");
    if (about.is_array() && !about.empty())
        add(out, {.kind = Block::Kind::Text, .id = "about", .title = "Description", .text = editorial(about[0]), .show = 6});
    else if (!jstr(w, "blurb").empty())
        add(out, {.kind = Block::Kind::Text, .id = "about", .title = "Description", .text = editorial(Json{{"text", jstr(w, "blurb")}}), .show = 6});
    if (const Json &parts = jget(w, "parts"); parts.is_array() && !parts.empty()) {
        Block b{.kind = Block::Kind::Tracks, .id = "parts", .title = "Parts", .closed = parts.size() > 8, .rows = Json::array()};
        std::string section;
        for (const Json &p : parts) {
            if (const std::string s = jstr(p, "section"); !s.empty() && s != section)
                b.rows.push_back(Json{{"_head", section = s}});
            b.rows.push_back(p);
        }
        b.columns = {{"", 260, field("title")}, {"", 200, [](const Json &p) { const std::string l = jstr(p, "firstLine"); return joined({jstr(p, "role"), l.empty() ? "" : "“" + l + "”"}); }}};
        b.open = [](const Json &, bool) {};
        add(out, std::move(b));
    }
    add(out, covers("conductors", "Top conductors", jget(w, "topConductors"), "artist", Icon::Artist));
    add(out, covers("ensembles", "Top ensembles", jget(w, "topEnsembles"), "artist", Icon::Artist));
    add(out, covers("performers", "Top performers", jget(w, "topPerformers"), "artist", Icon::Artist));

    const Json &view = jget(w, "view");
    const std::string how = jstr(view, "view") == "albums" ? "albums" : "recordings", order = jstr(view, "ordering");
    const auto change = [view](const char *what, const Json &value) {
        return [view, what, value] {
            Json v = asObject(view);
            v[what] = value;
            call("workView", v);
        };
    };
    using Orders = std::vector<std::pair<std::string, std::string>>;
    const Orders orders = how == "albums" ? Orders{{"ReleaseDate", "Date"}, {"Popularity", "Popularity"}, {"Title", "Title"}}
                                          : Orders{{"Date", "Recording date"}, {"ReleaseDate", "Release date"}, {"Popularity", "Popularity"}, {"AlbumTitle", "Album"}};
    std::string sorted = "Popularity";
    for (const auto &[id, text] : orders)
        if (id == order)
            sorted = text;
    out.push_back({.kind = Block::Kind::Buttons, .id = "view", .actions = {
                       {.title = how == "albums" ? "Albums" : "Recordings", .run = {}, .menu = [how, change] {
                            return Entries{{.text = "Albums", .run = change("view", "albums"), .checked = how == "albums"}, {.text = "Recordings", .run = change("view", "recordings"), .checked = how != "albums"}};
                        }},
                       {.title = "By " + sorted, .run = {}, .menu = [orders, order, change] {
                            Entries e;
                            for (const auto &[id, text] : orders)
                                e.push_back({.text = text, .run = change("ordering", id), .checked = id == order});
                            return e;
                        }}}});
    if (how == "albums")
        add(out, covers("albums", "All recordings", jget(w, "albums"), "album", Icon::Album, 0));
    Block b{.kind = Block::Kind::Tracks, .id = "recordings", .title = "All recordings", .rows = how == "albums" ? Json::array() : asArray(jget(w, "rows")), .rowKind = "performance"};
    b.columns = {{"", 180, [](const Json &r) { return firstOf(r, {"performers", "title"}); }},
                 {"", 150, field("album")},
                 {"", 110, [](const Json &r) { return firstOf(r, {"performed", "released"}); }},
                 {"", 50, [](const Json &r) { return std::string(jget(r, "complete").is_boolean() && !jbool(r, "complete") ? "partial" : ""); }},
                 {"", 46, [](const Json &r) { return clock(jint(r, "length")); }, {}, teFlushRight}};
    b.open = [](const Json &r, bool) { call("playRecording", Json{{"index", jget(r, "index")}, {"how", "now"}}); };
    add(out, std::move(b));
    if (jbool(w, "more"))
        out.push_back({.kind = Block::Kind::Buttons, .id = "more", .actions = {{.title = "More Recordings", .run = [] { call("workMore"); }}}});
    else if (jbool(w, "loading"))
        add(out, {.kind = Block::Kind::Text, .id = "loading", .text = plain("Loading…")});
    const Json &others = jget(w, "moreByComposer");
    add(out, covers("others", "More by this composer", jget(others, "works"), "work", Icon::Work));
    return out;
}

// ---- genre, tag

Pages::Blocks Pages::genre()
{
    const Json &g = prop();
    Blocks out;
    const std::string name = jstr(m_args, "name");
    if (jbool(g, "loading") || jstr(g, "name").empty())
        return out;
    Block h{.kind = Block::Kind::Head, .id = "head", .image = jstr(g, "image"), .name = name, .icon = Icon::Genre};
    if (const std::string parent = jstr(g, "parent"); !parent.empty())
        h.lines.push_back({{"Subgenre of "}, {parent, [parent](bool apart) { App::get().open("genre", Json{{"name", parent}}, apart); }}});
    const auto browse = [name](const char *page) {
        return [name, page](bool apart) {
            const Json view{{"focus", Json::array({Json{{"column", "genres"}, {"id", name}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}};
            if (std::string_view(page) == "albums")
                Backend::get().state.setAlbumsView(view);
            else
                call("browserView", Json{{"page", page}, {"view", view}});
            App::get().open(page, Json::object(), apart);
        };
    };
    const int albums = jint(g, "albumCount"), artists = jint(g, "artistCount");
    if (albums > 0)
        h.lines.push_back({{count(albums, "album", "albums") + " in your library", browse("albums")}});
    if (artists > 0)
        h.lines.push_back({{count(artists, "artist", "artists") + " in your library", browse("artists")}});
    h.actions = playActions("uncounted", [name](const std::string &how) { call("playGenre", Json{{"name", name}, {"how", how}}); });
    out.push_back(std::move(h));
    if (const std::string d = jstr(g, "description"); !d.empty())
        add(out, {.kind = Block::Kind::Text, .id = "about", .title = "Description", .text = editorial(Json{{"text", d}}), .show = 6});
    add(out, covers("sub", "Subgenres", jget(g, "subgenres"), "genre", Icon::Genre));
    add(out, covers("artists", "Recommended artists", jget(g, "recommendedArtists"), "artist", Icon::Artist));
    add(out, covers("composers", "Composers", jget(g, "topComposers"), "artist", Icon::Composer));
    int n = 0;
    for (const Json &f : asArray(jget(g, "worksByForm"))) {
        const std::string t = jstr(f, "title");
        add(out, covers("form" + std::to_string(n++), t.empty() ? "Notable compositions" : t, jget(f, "works"), "work", Icon::Work));
    }
    add(out, covers("new", "New releases for fans of " + name, jget(g, "newReleases"), "album"));
    add(out, covers("recommended", "Recommended albums", jget(g, "recommended"), "album"));
    add(out, covers("stations", "Live Radio", jget(g, "stations"), "station", Icon::Radio));
    return out;
}

Pages::Blocks Pages::tag()
{
    const Json &t = prop();
    Blocks out;
    const std::string id = jstr(m_args, "id");
    if (firstOf(t, {"title", "name"}).empty())
        return out;
    Block h{.kind = Block::Kind::Head, .id = "head", .name = firstOf(t, {"title", "name"}), .icon = Icon::Tag};
    if (const Json &some = jget(t, "sampleImages"); some.is_array() && !some.empty() && some[0].is_string())
        h.image = some[0].get<std::string>();
    if (const std::string c = jstr(t, "countsText"); !c.empty())
        h.lines.push_back(plain(c));
    h.actions = playActions("tags", [id](const std::string &how) { call("playTag", Json{{"id", id}, {"how", how}}); });
    out.push_back(std::move(h));
    std::map<std::string, Json> by;
    for (const Json &r : rowsOf("list:tagItems", 1000)) {
        Json &to = by.try_emplace(jstr(r, "kind"), Json::array()).first->second;
        to.push_back(r);
    }
    const auto shelfOf = [&](const char *kind, const char *title, Icon icon) { add(out, covers(kind, title, by[kind], kind, icon, 0)); };
    shelfOf("album", "Albums", Icon::Album);
    shelfOf("artist", "Artists", Icon::Artist);
    shelfOf("composer", "Composers", Icon::Composer);
    add(out, tracks("track", "Tracks", by["track"]));
    shelfOf("genre", "Genres", Icon::Genre);
    shelfOf("work", "Compositions", Icon::Work);
    shelfOf("tag", "Tags", Icon::Tag);
    shelfOf("playlist", "Playlists", Icon::Playlist);
    return out;
}

// ---- search

Pages::Blocks Pages::search()
{
    const Json &s = prop();
    Blocks out;
    if (jstr(m_args, "terms").empty())
        return out;
    const bool library = chosen("where", "all") == "library";
    const auto kept = [&](const Json &rows) {
        Json r = Json::array();
        for (const Json &x : asArray(rows))
            if (!library || !jget(x, "lib").is_boolean() || jbool(x, "lib"))
                r.push_back(x);
        return r;
    };
    if (const Json &top = jget(s, library ? "libTop" : "top"); top.is_object() && !firstOf(top, {"title", "name"}).empty()) {
        Block b = covers("top", "Top result", Json::array({top}), jstr(top, "kind"));
        out.push_back(std::move(b));
    }
    struct Section {
        const char *field, *title, *kind;
        Icon icon;
    };
    const std::vector<Section> middle = {{"artists", "Artists", "artist", Icon::Artist}, {"albums", "Albums", "album", Icon::Album},          {"tracks", "Tracks", "track", Icon::Track},
                                         {"playlists", "Playlists", "playlist", Icon::Playlist}, {"tags", "Tags", "tag", Icon::Tag}, {"genres", "Genres", "genre", Icon::Genre}};
    const std::vector<Section> classical = {{"composers", "Composers", "composer", Icon::Composer}, {"works", "Compositions", "work", Icon::Work}}, radio = {{"stations", "Live Radio", "station", Icon::Radio}};
    std::vector<Section> all = jbool(s, "isClassical") ? classical : std::vector<Section>();
    all.insert(all.end(), radio.begin(), radio.end());
    all.insert(all.end(), middle.begin(), middle.end());
    if (!jbool(s, "isClassical"))
        all.insert(all.end(), classical.begin(), classical.end());
    all.push_back({"labels", "Labels", "label", Icon::Album});
    for (const Section &x : all) {
        const Json rows = kept(jget(s, x.field));
        if (std::string_view(x.kind) != "track") {
            add(out, covers(x.field, x.title, rows, x.kind, x.icon));
            continue;
        }
        const bool more = !chosen("alltracks", "").empty();
        Block b = tracks("tracks", "Tracks", more ? rows : head(rows, 6));
        if (rows.size() > 6)
            b.link = {more ? "Show less" : "Show all " + std::to_string(rows.size()), [this, more](bool) {
                          m_chosen["alltracks"] = more ? "" : "1";
                          m_soon.start();
                      }};
        add(out, std::move(b));
    }
    if (!out.empty() || library)
        out.insert(out.begin(), {.kind = Block::Kind::Buttons, .id = "where", .actions = {choice("where", "all", {{"all", "Everything"}, {"library", "Only My Library"}})}});
    return out;
}

// ---- home

Pages::Blocks Pages::home()
{
    const Backend &b = Backend::get();
    const Json &h = prop();
    Blocks out;
    if (!h.is_object() || h.empty())
        return out;
    const Json &st = jget(h, "stats");
    Rich counts;
    const auto counted = [&](const char *name, const char *one, const char *more, const char *page) {
        if (!counts.empty())
            counts.push_back({", "});
        counts.push_back({count(jint(st, name), one, more), [page](bool apart) { App::get().open(page, Json::object(), apart); }});
    };
    if (st.is_object()) {
        counted("albums", "album", "albums", "albums");
        counted("artists", "artist", "artists", "artists");
        counted("composers", "composer", "composers", "composers");
        counted("tracks", "track", "tracks", "tracks");
    }
    const std::string hello = jstr(h, "greeting");
    add(out, {.kind = Block::Kind::Text, .id = "library", .title = hello.empty() ? "My Library" : hello, .text = std::move(counts)});
    if (jbool(b.prop("features"), "discover"))
        out.push_back({.kind = Block::Kind::Buttons, .id = "discover", .actions = {{.title = "Discover", .run = [] { App::get().open("discover", Json::object(), false); }}}});
    for (const auto &[id, method, title] : {std::tuple{"qobuz", "GetAllEditorPickPlaylists", "Qobuz Playlists"}, {"tidal", "GetRecommendedPlaylists", "TIDAL Playlists"}})
        for (const Json &s : asArray(b.prop("services")))
            if (jstr(s, "id") == id) {
                shelf(id, method, 30);
                add(out, covers(id, title, rowsOf("shelf:" + std::string(id) + "/" + method, 30), "playlist", Icon::Playlist));
            }
    const Json &recents = jget(h, "recents");
    const std::string tab = chosen("recents", "played");
    if (Block r = covers("recents", "Recent activity", jget(recents, tab.c_str()), ""); !r.rows.empty()) {
        r.link = {tab == "played" ? "Added" : "Played", [this, tab](bool) {
                      m_chosen["recents"] = tab == "played" ? "added" : "played";
                      m_soon.start();
                  }};
        out.push_back(std::move(r));
    }
    if (b.prop("listenLaterOnHome") == Json(true)) {
        if (m_asked.insert("listenlater").second)
            call("loadList", Json{{"name", "listenlater"}});
        Json rows = Json::array();
        for (Json &r : rowsOf("list:listenlater", 30))
            if (!jbool(r, "played"))
                rows.push_back(std::move(r));
        Block l = covers("later", "Listen Later", rows, "");
        l.link = {"View all", [](bool apart) { App::get().open("listenlater", Json::object(), apart); }};
        add(out, std::move(l));
    }
    int n = 0;
    for (const Json &p : asArray(jget(h, "dailyPicksBoxes"))) {
        const Json &some = jget(p, "displayAlbums"), &performers = jget(p, "performers"), &album = jget(p, "seedAlbum");
        const bool persons = jstr(p, "itemType") == "performer" || (asArray(some).empty() && asArray(jget(p, "albums")).empty());
        const std::string seed = album.is_object() ? jstr(album, "title") : jstr(jget(p, "seedPerformer"), "name");
        const std::string why = joined({firstOf(p, {"reason"}), seed}, ": ");
        add(out, covers("picks" + std::to_string(n++), "Daily Picks" + (why.empty() ? "" : ": " + why), persons ? performers : asArray(some).empty() ? jget(p, "albums") : some, persons ? "artist" : "album", persons ? Icon::Artist : Icon::Album));
    }
    const std::string kind = chosen("releases", "newAlbums");
    if (!asArray(jget(h, "newAlbums")).empty() || !asArray(jget(h, "newSingles")).empty()) {
        Block r = covers("new", "New releases for you", jget(h, kind.c_str()), "album");
        r.link = {kind == "newAlbums" ? "Singles" : "Albums", [this, kind](bool) {
                      m_chosen["releases"] = kind == "newAlbums" ? "newSingles" : "newAlbums";
                      m_soon.start();
                  }};
        out.push_back(std::move(r));
    }
    add(out, covers("mixes", "Your Daily Mixes", jget(h, "mixes"), "mix", Icon::Playlist));
    add(out, covers("roon", "Playlists by Roon", jget(h, "roonPlaylists"), "playlist", Icon::Playlist));
    if (const Json &l = jget(h, "listening"); l.is_object() && jint(l, "total")) {
        std::vector<std::pair<std::string, Rich>> f = {{"Last 4 weeks", plain(hours(jint(l, "total")))}};
        int week = 0;
        for (const Json &w : asArray(jget(l, "weeks"))) {
            ++week;
            const std::string label = jstr(w, "label");
            f.emplace_back(label.empty() ? "Week " + std::to_string(week) : label, plain(hours(jint(w, "minutes"))));
        }
        add(out, facts("listening", "Recent listening", std::move(f)));
    }
    if (const Json &s7 = jget(h, "stats7"); s7.is_object() && !jbool(s7, "isProfileEmpty")) {
        static const std::vector<std::pair<std::string, std::string>> periods = {{"week", "Last week"}, {"month", "Last month"}, {"year", "Last year"}, {"alltime", "All time"}};
        const Json &p = b.prop("homeStatsPeriod");
        const std::string now = p.is_string() ? p.get<std::string>() : "week";
        std::string title;
        for (const auto &[id, text] : periods)
            if (id == now)
                title = text;
        out.push_back({.kind = Block::Kind::Buttons, .id = "period", .title = "What you've been listening to", .actions = {{.title = title, .run = {}, .menu = [now] {
                           Entries e;
                           for (const auto &[id, text] : periods)
                               e.push_back({.text = text, .run = [id] { call("setSetting", Json{{"key", "homeStatsPeriod"}, {"value", id}}); }, .checked = id == now});
                           return e;
                       }}}});
        std::vector<std::pair<std::string, Rich>> g;
        for (const Json &x : asArray(jget(s7, "genresDonut"))) {
            const std::string name = jbool(x, "isOther") ? "Other" : jstr(x, "title");
            g.emplace_back(name, plain(hours(jint(x, "minutes"))));
        }
        add(out, facts("topgenres", "Genres", std::move(g)));
        const auto withTime = [](const Json &r) {
            CellText t = cellOf(r);
            t.subtitle = hours(jint(r, "minutes"));
            return t;
        };
        Block who = covers("topartists", "Your top artists", jget(s7, "artists"), "artist", Icon::Artist), what = covers("topalbums", "Your top releases", jget(s7, "albums"), "album");
        who.cell = what.cell = withTime;
        add(out, std::move(who));
        add(out, std::move(what));
    }
    if (const Json &r = jget(h, "radio"); r.is_object()) {
        const bool recent = !asArray(jget(r, "recent")).empty();
        const std::string heading = jstr(r, recent ? "recentHeading" : "localHeading");
        add(out, covers("radio", heading.empty() ? recent ? "Recently played stations" : "Popular local stations" : heading, jget(r, recent ? "recent" : "local"), "station", Icon::Radio));
    }
    add(out, covers("artists", "Your recent artists", jget(h, "recentArtists"), "artist", Icon::Artist));
    add(out, covers("genres", "Genres for you", jget(h, "genresForYou"), "genre", Icon::Genre));
    add(out, covers("forartists", "Recommended artists", jget(h, "recommendedArtists"), "artist", Icon::Artist));
    n = 0;
    for (const Json &f : asArray(jget(h, "featured"))) {
        const std::string label = jstr(f, "label");
        Block x = covers("featured" + std::to_string(n++), joined({label.empty() ? "Featured" : label, jstr(f, "title")}, ": "), jget(f, "people"), "artist", Icon::Artist);
        x.link = {"Play tracks", [oids = jget(f, "tracks")](bool) { call("playSelection", Json{{"kind", "track"}, {"oids", oids}, {"how", "now"}}); }};
        add(out, std::move(x));
    }
    return out;
}

// ---- discover

Pages::Blocks Pages::discover()
{
    const Json &d = prop();
    Blocks out;
    if (jbool(d, "loading") || !d.is_object())
        return out;
    if (jbool(d, "failed")) {
        add(out, {.kind = Block::Kind::Text, .id = "failed", .text = plain("Discover isn't available right now.")});
        return out;
    }
    struct Shelf {
        const char *key, *title, *kind;
    };
    for (const Shelf &s : {Shelf{"mainPerformers", "Featured Artist", "artist"}, {"collaborators", "Featured Performer", "artist"}, {"works", "Featured Composition", "work"},
                           {"fromMuchPlayedStyle", "You've been listening to a lot of this style", "album"}, {"blastFromPast", "Blast from your past", "album"},
                           {"releasedInThePast", "Released this week or month in the past", "album"}, {"recentlyImported", "Recently added", "album"}, {"recentlyReleased", "Recently released", "album"},
                           {"decades", "Decades", "album"}, {"hotTracks", "Hot Track", "track"}, {"trackCollaborations", "Featured Collaboration", "track"}, {"labels", "Labels", "album"}, {"styles", "Genre", "album"}}) {
        const Json &rows = jget(jget(d, "shelves"), s.key);
        Block b = std::string_view(s.kind) == "track" ? tracks(s.key, s.title, rows) : covers(s.key, s.title, rows, s.kind, std::string_view(s.kind) == "artist" ? Icon::Artist : std::string_view(s.kind) == "work" ? Icon::Work : Icon::Album);
        if (b.kind == Block::Kind::Covers)
            b.cell = [](const Json &r) {
                CellText t = cellOf(r);
                if (const std::string c = jstr(r, "caption"); !c.empty())
                    t.subtitle = c;
                return t;
            };
        add(out, std::move(b));
    }
    out.push_back({.kind = Block::Kind::Buttons, .id = "again", .actions = {{.title = "Reload", .run = [this] { load(); }}}});
    return out;
}

// ---- streaming services, live radio

namespace {

struct Shelf {
    const char *title, *method, *kind, *empty = "";   // without `empty` a shelf with nothing isn't shown
};
struct Tab {
    const char *id, *title;
    std::vector<Shelf> shelves;
};

// Roon's tabs of each service.
const std::vector<Tab> &tabsOf(const std::string &service)
{
    static const std::map<std::string, std::vector<Tab>> all = {
#include "Services.inc"
    };
    static const std::vector<Tab> none;
    const auto t = all.find(service);
    return t == all.end() ? none : t->second;
}

Icon iconOf(std::string_view kind)
{
    return kind == "artist" ? Icon::Artist : kind == "playlist" || kind == "mix" ? Icon::Playlist : kind == "genre" || kind == "mood" ? Icon::Genre : Icon::Album;
}

} // namespace

Pages::Blocks Pages::service()
{
    const std::string id = m_page.substr(m_page.find(':') + 1);
    const std::vector<Tab> &tabs = tabsOf(id);
    Blocks out;
    if (tabs.empty()) {
        add(out, {.kind = Block::Kind::Text, .id = "none", .text = plain("Loom has no page for this service.")});
        return out;
    }
    std::vector<std::pair<std::string, std::string>> names;
    for (const Tab &t : tabs)
        names.emplace_back(t.id, t.title);
    const std::string now = chosen("tab", tabs[0].id);
    out.push_back({.kind = Block::Kind::Buttons, .id = "tabs", .actions = {choice("tab", tabs[0].id, std::move(names))}});
    bool waits = false, some = false;
    const Json &status = Backend::get().prop("modelStatus");
    for (const Tab &t : tabs)
        if (now == t.id)
            for (const Shelf &s : t.shelves) {
                const std::string model = "shelf:" + id + "/" + s.method, kind = s.kind;
                shelf(id, s.method, 12);
                const Json rows = rowsOf(model, 60);
                if (jbool(jget(status, model.c_str()), "failed")) {
                    add(out, {.kind = Block::Kind::Text, .id = s.method, .title = s.title, .text = plain("Error loading content")});
                } else if (!rows.empty()) {
                    some = true;
                    Block b = kind == "track" ? tracks(s.method, s.title, rows) : covers(s.method, s.title, rows, kind, iconOf(kind));
                    if (kind != "track" && kind != "album" && kind != "artist" && kind != "playlist" && kind != "mix")
                        b.open = [this, id, kind](const Json &r, bool apart) {
                            App::get().open("shelves", Json{{"service", id}, {"kind", kind}, {"name", firstOf(r, {"name", "title"})}, {"path", jstr(r, "path")}}, apart);
                        };
                    out.push_back(std::move(b));
                } else if (!known(model)) {
                    waits = true;
                } else if (*s.empty) {
                    add(out, {.kind = Block::Kind::Text, .id = s.method, .title = s.title, .text = plain(s.empty)});
                }
            }
    if (waits)
        add(out, {.kind = Block::Kind::Text, .id = "loading", .text = plain("Loading…")});
    else if (!some)
        add(out, {.kind = Block::Kind::Text, .id = "none", .text = plain("No results")});
    return out;
}

Pages::Blocks Pages::radio()
{
    Blocks out;
    add(out, covers("recent", "Recently played stations", rowsOf("list:recentradio", 30), "station", Icon::Radio));
    add(out, covers("local", "Popular local stations", rowsOf("list:localradio", 60), "station", Icon::Radio));
    add(out, covers("popular", "Popular stations", rowsOf("list:liveradio", 60), "station", Icon::Radio));
    Block b = covers("categories", "Categories", rowsOf("list:radiocategories", 60), "", Icon::Radio);
    b.open = [](const Json &r, bool apart) { App::get().open("stations", Json{{"category", jstr(r, "key")}, {"title", firstOf(r, {"title", "name"})}}, apart); };
    add(out, std::move(b));
    return out;
}

// What is behind a genre, a mood or a year of a service.
Pages::Blocks Pages::shelves()
{
    const std::string id = jstr(m_args, "service"), kind = jstr(m_args, "kind"), name = jstr(m_args, "name"), path = jstr(m_args, "path");
    Blocks out;
    const auto one = [&](const char *method, const char *title, const char *of, const Json &more, const std::string &end) {
        shelf(id, method, 60, more);
        const Json rows = rowsOf("shelf:" + id + "/" + method + (end.empty() ? "" : "/" + end), 200);
        add(out, std::string_view(of) == "track" ? tracks(method, title, rows) : covers(method, title, rows, of, iconOf(of), 0));
    };
    if (kind == "year" || kind == "decade") {
        one("GetArtistsByYear", "Artists", "artist", Json{{"year", std::atoi(name.c_str())}, {"path", name}}, name);
    } else {
        const Json more{{"kind", kind}, {"name", name}, {"path", path}};
        one(kind == "mood" ? "GetMoodPlaylists" : "GetGenrePlaylists", "New playlists", "playlist", more, path);
        if (kind != "mood") {
            one("GetGenreAlbums", "New albums", "album", more, path);
            one("GetGenreTracks", "New tracks", "track", more, path);
        }
    }
    return out;
}

Pages::Blocks Pages::stations()
{
    Blocks out;
    add(out, covers("local", "Local stations", rowsOf("list:radiocategorylocal", 200), "station", Icon::Radio));
    Block b = covers("children", "Categories", rowsOf("list:radiocategorychildren", 200), "", Icon::Radio, 0);
    b.open = [](const Json &r, bool apart) { App::get().open("stations", Json{{"category", jstr(r, "key")}, {"title", firstOf(r, {"title", "name"})}}, apart); };
    add(out, std::move(b));
    add(out, covers("stations", "Stations", rowsOf("list:radiocategorystations", 200), "station", Icon::Radio, 0));
    return out;
}

} // namespace loom::macos9
