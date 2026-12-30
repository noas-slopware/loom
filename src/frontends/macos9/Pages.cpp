#include "Pages.h"

#include "App.h"
#include "Dates.h"
#include "AlbumParts.h"
#include "Editors.h"
#include "Extras.h"
#include "Focus.h"
#include "Preferences.h"
#include "Sheets.h"

#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>
#include <map>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using daemon2::asObject;

std::string clock(int seconds)
{
    if (seconds <= 0)
        return {};
    return seconds >= 3600 ? std::format("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60) : std::format("{}:{:02}", seconds / 60, seconds % 60);
}
std::string timeOf(const Json &row)
{
    const Json &l = jget(row, "length");
    return l.is_string() ? l.get<std::string>() : clock(l.is_number() ? int(l.get<double>()) : 0);
}

std::string queueTime()
{
    const std::string left = clock(int(base::jdouble(Backend::get().prop("queueInfo"), "lengthSecondsRemaining")));
    return left.empty() ? "" : " (" + left + ")";
}

std::string firstOf(const Json &row, std::initializer_list<const char *> keys)
{
    for (const char *k : keys)
        if (std::string s = jstr(row, k); !s.empty())
            return s;
    return {};
}

std::string playlistKind(const Json &row)
{
    std::string out = jbool(row, "smart") ? "Smart" : jstr(row, "service");
    if (jbool(row, "shared") && jstr(row, "service").empty())
        out += out.empty() ? "Shared" : ", shared";
    return out;
}

CellText cellOf(const Json &row)
{
    CellText t;
    t.image = firstOf(row, {"image", "coverImage"});
    if (const Json &some = jget(row, "images"); t.image.empty() && some.is_array() && !some.empty() && some[0].is_string())
        t.image = some[0].get<std::string>();
    t.title = firstOf(row, {"title", "name"});
    t.subtitle = firstOf(row, {"artist", "subtitle", "trailing"});
    if (row.contains("playlistType"))
        t.note = playlistKind(row);
    return t;
}

void rowsDialog(const std::string &title, const Json &rows, const std::string &kind);

namespace {

std::map<std::string, const Pages *> g_owner;
void narrowed(std::vector<Block> &all, const std::string &words);   // by kind of page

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

// Rows with "Dismiss from This List" in their menu.
Json dismissable(Json rows, const char *list)
{
    if (rows.is_array())
        for (Json &r : rows)
            r["_dismiss"] = list;
    return rows;
}

Rich people(const Json &list, size_t most = 1000, std::function<void(bool)> rest = {})
{
    Rich out;
    size_t n = 0;
    const size_t all = list.is_array() ? size_t(std::count_if(list.begin(), list.end(), [](const Json &p) { return !joiner(p); })) : 0;
    const std::string and_ = between(list);
    for (const Json &p : asArray(list)) {
        if (n == most && all > most) {
            out.push_back({" + " + std::to_string(all - most) + " more", rest});
            break;
        }
        if (joiner(p)) {
            out.push_back({jstr(p, "name")});
            continue;
        }
        if (n++ && !and_.empty())
            out.push_back({and_});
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

const std::function<bool(const std::string &)> *g_whole = nullptr;   // of the page that is being made

Block covers(std::string id, std::string title, const Json &rows, std::string kind, Icon icon = Icon::Album, int show = 1)
{
    Block b{.kind = Block::Kind::Covers, .id = std::move(id), .title = std::move(title), .icon = icon, .show = show, .rowKind = kind, .cell = [kind](const Json &r) {
        CellText t = cellOf(r);
        if ((kind.empty() ? jstr(r, "kind") : kind) == "album")
            t.note = albumNote(r);
        return t;
    }};
    const Json &all = asArray(rows);
    b.total = all.size();
    const size_t most = show && g_whole && *g_whole && !(*g_whole)(b.id) ? std::min(b.total, size_t(show) * 32) : b.total;   // 32: more than fit in a row
    b.rows.get_ref<Json::array_t &>().assign(all.begin(), all.begin() + ptrdiff_t(most));
    b.open = [kind = std::move(kind)](const Json &row, bool apart) {
        // The cover of a track is its album's, which opens with the track selected.
        if (const std::string album = firstOf(row, {"albumKey", "key"}); (kind.empty() ? jstr(row, "kind") : kind) == "track" && !album.empty())
            App::get().open("album", Json{{"key", album}, {"track", jstr(row, "oid")}}, apart);
        else
            openItem(row, kind, apart);
    };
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
                 {"", 56, [](const Json &r) { return timeOf(r); }, {}, teFlushRight}};
    b.open = [](const Json &row, bool apart) { openItem(row, "track", apart); };
    return b;
}

// Whose a search result is, where the album setting for that service doesn't hide it.
std::string serviceOf(const Json &r)
{
    static const std::map<std::string, std::pair<const char *, const char *>> all = {{"tidal", {"TIDAL", "albumTidal"}}, {"qobuz", {"Qobuz", "albumQobuz"}}, {"kkbox", {"KKBOX", "albumKkbox"}}, {"nugs", {"nugs", ""}}};
    std::string out;
    for (const Json &x : asArray(jget(r, "sources")))
        if (const auto s = all.find(x.is_string() ? x.get<std::string>() : ""); s != all.end() && jget(Backend::get().prop("prefs"), s->second.second) != Json(false))
            out += (out.empty() ? "" : ", ") + std::string(s->second.first);
    return out;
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

// `died` comes with an age counted by calendar years; Roon's own count is in `agedText`, " (aged 25)".
std::string withAge(const std::string &date, const std::string &aged) { return date.empty() || aged.empty() ? date : date.substr(0, date.find(" (aged ")) + aged; }

// "Review (TiVo, English)" where there is more than one to choose from.
std::string reviewTitle(const std::string &title, const Json &all, size_t i)
{
    if (all.size() < 2)
        return title;
    static const std::map<std::string, std::string> names = {{"en", "English"}, {"de", "German"}, {"fr", "French"}, {"es", "Spanish"}, {"it", "Italian"}, {"ja", "Japanese"}, {"ko", "Korean"}, {"nl", "Dutch"}, {"pt", "Portuguese"}, {"zh", "Chinese"}, {"ru", "Russian"}, {"pl", "Polish"}, {"sv", "Swedish"}};
    const std::string code = base::toLowerAscii(jstr(all[i], "language"));
    const auto n = names.find(code.substr(0, 2));
    const std::string from = joined({jstr(all[i], "source"), n == names.end() ? code : n->second}, ", ");
    return from.empty() ? title : title + " (" + from + ")";
}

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
        // Where a picture was, its empty lines go with it.
        const std::string &before = out.back().text;
        while (!s.empty() && s.front() == '\n' && ((out.size() == 1 && before.empty()) || before.ends_with("\n\n")))
            s.remove_prefix(1);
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

void openItem(const Json &row, const std::string &kind, bool apart)
{
    if (row.empty())
        return;
    const std::string k = kind.empty() ? jstr(row, "kind") : kind, key = jstr(row, "key"), oid = jstr(row, "oid"), title = firstOf(row, {"title", "name"});
    App &app = App::get();
    if (const std::string guest = jstr(row, "openFrom"); (k == "album" || k == "show") && !guest.empty())
        app.open("album", Json{{"key", key}, {"performer", guest}}, apart);   // from the page of an artist who is a guest on it
    else if (k == "album" || k == "show")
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
    else if (k == "station")
        app.open("station", Json{{"key", key}}, apart);
    else if (k == "nugsSong")
        app.open("all", Json{{"service", "nugs"}, {"method", "GetSongReleases"}, {"key", "nugs/GetSongReleases/" + title}, {"kind", "album"}, {"title", title}, {"more", Json{{"song", title}, {"path", title}}}}, apart);
    else if (k == "nugsVenue")
        app.open("all", Json{{"service", "nugs"}, {"method", "GetReleasesByVenues"}, {"key", "nugs/GetReleasesByVenues/" + key}, {"kind", "album"}, {"title", title}, {"more", Json{{"venues", Json::array({jget(row, "id")})}, {"path", key}}}}, apart);
    else
        call("activateRow", row);
}

// An album's badges.
std::string albumNote(const Json &row, bool inLibrary)
{
    const Json &prefs = Backend::get().prop("prefs");
    const auto on = [&](const char *key, bool otherwise) { return jget(prefs, key).is_boolean() ? jbool(prefs, key) : otherwise; };
    std::string out;
    const auto say = [&](const std::string &what) { out += what.empty() ? "" : (out.empty() ? "" : ", ") + what; };
    if (const int r = jint(row, "rating"); r > 0 && on("albumRating", false))
        say(stars(r));
    struct Badge {
        const char *field, *pref;
        bool otherwise;
        const char *text;
    };
    static constexpr Badge badges[] = {{"favorite", "albumFavorite", true, "♥"}, {"isPick", "albumPick", false, "Pick"}, {"banned", "albumBanned", true, "Banned"}, {"listenLater", "albumListenLater", true, "Listen Later"},
                                       {"isTidal", "albumTidal", true, "TIDAL"}, {"isQobuz", "albumQobuz", true, "Qobuz"}, {"isKkbox", "albumKkbox", true, "KKBOX"}, {"isShow", "albumNugs", true, "nugs"},
                                       {"isMqa", "albumMqa", false, "MQA"}, {"explicit", "albumExplicit", true, "Explicit"}, {"compilation", "albumCompilation", false, "Compilation"}, {"isLive", "albumLive", false, "Live"},
                                       {"isBootleg", "albumBootleg", false, "Bootleg"}};
    const std::string format = jstr(row, "format");   // empty unless it is wanted
    for (const Badge &b : badges)
        if (jbool(row, b.field) && on(b.pref, b.otherwise) && !format.starts_with(b.text))   // "MQA 48/24" says it already
            say(b.text);
    if (inLibrary && jbool(row, "inLibrary") && on("albumInLibrary", true))
        say("In library");
    say(format);
    if (on("albumVersion", false))
        say(jstr(row, "version"));
    return out;
}

// What a service has under a genre, a mood or a year.
void openOfService(const std::string &service, const Json &row, const std::string &kind, bool apart)
{
    const std::string name = firstOf(row, {"name", "title"}), path = jstr(row, "path");
    if (const Json years = asArray(jget(row, "years")); kind != "genre" && years.size() > 1) {
        const ListDialog l = listDialog(name, 240, 240, {{"Year", 180, [](const Json &r) { return jstr(r, "title"); }}}, false);
        Json rows = Json::array();
        for (const Json &y : years)
            rows.push_back(Json{{"title", y.is_string() ? y.get<std::string>() : y.dump()}});
        l.note->set("Artists who played in:");
        l.table->rows.setList(std::move(rows));
        const auto open = [l, service] {
            const Json r = chosenRow(l.table);
            if (r.empty())
                return false;
            openOfService(service, r, "year", false);
            return true;
        };
        l.table->open = [open, d = l.dialog](int, bool) {
            if (open())
                App::get().close(d);
        };
        l.dialog->button("Open", open);
        l.dialog->needs(l.table);
        l.dialog->cancelButton();
        l.dialog->layout();
    } else if (kind == "year" || kind == "decade")
        App::get().open("all", Json{{"service", service}, {"method", "GetArtistsByYear"}, {"key", service + "/GetArtistsByYear/" + name}, {"kind", "artist"}, {"title", name}, {"more", Json{{"year", std::atoi(name.c_str())}, {"path", name}}}}, apart);
    else if (kind == "genre" || kind == "mood")
        App::get().open("shelves", Json{{"service", service}, {"kind", kind}, {"name", name}, {"path", path}}, apart);
    else
        openItem(row, kind, apart);
}

// ---- which page, whose

Pages::Pages(std::function<void()> remake)
{
    m_soon.setSingleShot(true);
    m_soon.setInterval(0);
    m_soon.setCallback(std::move(remake));
}

// The Core keeps what a station's or category's page showed until it is told that nobody looks any more.
void Pages::leave() const
{
    if ((m_kind == "station" || m_kind == "stations") && mine())
        call(m_kind == "station" ? "radioStationClose" : "radioCategoryClose");
}

Pages::~Pages()
{
    leave();
    std::erase_if(g_owner, [this](const auto &o) { return o.second == this; });
}

const std::map<std::string, Pages::Kind> &Pages::kinds()
{
    static const std::map<std::string, Kind> all = {
        {"album", {"album", &Pages::album}},   {"artist", {"artist", &Pages::artist}},       {"work", {"work", &Pages::work}},
        {"genre", {"genre", &Pages::genre}},   {"tag", {"tagInfo", &Pages::tag}},             {"search", {"searchView", &Pages::search}},
        {"home", {"home", &Pages::home}},      {"service", {"", &Pages::service}},            {"liveradio", {"", &Pages::radio}},
        {"discover", {"discover", &Pages::discover}}, {"shelves", {"", &Pages::shelves}},  {"stations", {"radioCategory", &Pages::stations}},
        {"station", {"radioStation", &Pages::station}},
    };
    return all;
}

std::string Pages::family(const std::string &page) { return page.substr(0, page.find(':')); }
bool Pages::has(const std::string &page) { return kinds().contains(family(page)); }
const Json &Pages::prop() const { return Backend::get().prop(kinds().at(m_kind).prop); }

void Pages::open(const std::string &page, const Json &args)
{
    leave();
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
    const std::string want = jstr(m_args, m_kind == "stations" ? "category" : id.c_str());
    g_owner[m_kind] = this;
    if (m_kind == "search" && want.empty()) {
        m_fresh = true;
        call("loadRecentSearches");
        return;
    }
    m_fresh = alone || (!want.empty() && jstr(prop(), id.c_str()) == want);
    m_asked.clear();
    if (m_kind == "album")
        call("openAlbum", m_args.contains("performer") ? Json{{"key", want}, {"performer", jstr(m_args, "performer")}} : Json{{"key", want}});
    else if (m_kind == "artist")
        call("openArtist", m_args);
    else if (m_kind == "work")
        call("openWork", Json{{"key", want}});
    else if (m_kind == "genre")
        call("openGenre", Json{{"name", want}});
    else if (m_kind == "tag")
        call("openTag", Json{{"id", want}});
    else if (m_kind == "search")
    {
        call("search", Json{{"terms", want}});
        call("addRecentSearch", Json{{"kind", "query"}, {"title", want}});
    }
    else if (m_kind == "home")
        call("loadHome");
    else if (m_kind == "discover")
        call("discoverLoad", Json{{"birthYear", 0}, {"maxCount", 0}});
    else if (m_kind == "liveradio")
        m_soon.start();   // it asks for its lists itself
    else if (m_kind == "station")
        call("radioStationOpen", Json{{"key", want}});
    else if (m_kind == "stations") {
        call("radioCategoryOpen", Json{{"key", want}});
    }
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
    if ((m_kind == "home" || m_kind == "service") && names.contains("services"))
        m_soon.start();
    if (m_kind == "home" && names.contains("continueListening"))
        m_soon.start();
    if (m_kind == "artist" && (names.contains("artistExtras") || names.contains("artistLibrarySort")))
        m_soon.start();
    if (m_kind == "liveradio" && names.contains("liveRadio"))
        m_soon.start();
    if (m_kind == "search" && (names.contains("recentSearches") || names.contains("searchSuggest")) && jstr(m_args, "terms").empty())
        m_soon.start();
    if (names.contains("playActions") || (names.contains("modelStatus") && (m_kind == "service" || m_kind == "liveradio")))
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
    return m_kind == "album" ? "Album" : m_kind == "artist" ? "Artist" : m_kind == "work" ? "Composition" : m_kind == "tag" ? "Tag" : m_kind == "genre" ? "Genre" : "Loom Legacy";
}

std::string Pages::waiting() const
{
    if (m_kind.empty())
        return {};
    if (m_fresh && !kinds().at(m_kind).prop.empty())
        if (const std::string s = jstr(prop(), "statusText"); !s.empty())
            return s;
    if (m_kind == "search" && m_fresh && jstr(prop(), "state") != "searching" && !jstr(m_args, "terms").empty())
        return jstr(prop(), "state") == "error" ? "There was a problem with your search." : "No results found for “" + jstr(m_args, "terms") + "”. Check the spelling, or try fewer words.";
    if (m_kind == "search" && m_fresh && jstr(prop(), "state") != "searching")
        return jstr(m_args, "terms").empty() ? "Type what to look for in the field above." : "No results found.";
    return m_kind == "search" ? "Searching…" : "Loading…";
}

std::vector<Block> Pages::blocks()
{
    if (m_kind.empty() || !m_fresh)
        return {};
    const bool narrow = (m_kind == "album" || m_kind == "artist" || m_kind == "work" || m_kind == "genre") && !filterText().empty();
    g_whole = narrow ? nullptr : &whole;   // the filter goes through all of them
    Blocks out = (this->*kinds().at(m_kind).make)();
    g_whole = nullptr;
    if (narrow)
        narrowed(out, filterText());
    return out;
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

// The next page of a shelf that shows everything it has.
void Pages::moreOf(const std::string &model, const std::string &block, Json args)
{
    const auto r = m_rows.find(model);
    if (r == m_rows.end() || !whole || !whole(block) || r->second->count() >= std::min(200, r->second->total()) || !m_asked.insert(model + "+" + std::to_string(r->second->count())).second)
        return;
    args["more"] = true;
    call("shelf", args);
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

// What is remembered beyond the page.
static const std::set<std::string> kKept = {"recents", "releasesby", "localsort", "localflip", "popularsort", "popularflip", "radius", "where"};

std::string Pages::chosen(const std::string &what, const std::string &otherwise) const
{
    if (const auto c = m_chosen.find(what); c != m_chosen.end())
        return c->second;
    const std::string kept = kKept.contains(what) ? App::get().prefs.stringValue("choices/" + what) : std::string();
    return kept.empty() ? otherwise : kept;
}

void Pages::choose(const std::string &what, const std::string &id)
{
    m_chosen[what] = id;
    if (kKept.contains(what))
        App::get().prefs.setValue("choices/" + what, id);
    m_soon.start();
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
                                     choose(what, id);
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
        return !l.empty() ? capitals(l) : how == "now" ? "Play Now" : how == "shuffle" ? "Shuffle" : how == "next" ? "Add Next" : how == "queue" ? "Queue" : "Start Radio";
    };
    std::vector<Action> out;
    if (items.empty()) {
        out.push_back({.title = "Play", .run = [] { ask("No Play actions are available.", "Choose some in Preferences, under Play Actions.", {{"Preferences…", [] { preferences("Play Actions"); }}, {"Cancel"}}); }});
        return out;
    }
    out.push_back({.title = label(items[0]), .run = [play, how = items[0]] { play(how); }});
    if (items.size() > 1) {
        std::vector<std::pair<std::string, std::string>> others;
        for (size_t i = 1; i < items.size(); ++i)
            others.emplace_back(items[i], label(items[i]));
        out.push_back({.title = "Play", .run = {}, .menu = [play, others] {
                           Entries e;
                           for (const auto &[how, text] : others)
                               e.push_back({.text = text + (how == "queue" ? queueTime() : ""), .run = [play, how] { play(how); }});
                           return e;
                       }});
    }
    return out;
}

// ---- album

// Roon's word for a format.
std::string qualityOf(const std::string &f)
{
    if (f.find("MQA") != std::string::npos)
        return "MQA";
    if (f.find("DSD") != std::string::npos)
        return "DSD";
    const std::string low = base::toLowerAscii(f);
    for (const char *lossy : {"kbps", "mp3", "aac", "ogg", "vorbis", "opus"})
        if (low.find(lossy) != std::string::npos)
            return "Lossy";
    const size_t k = low.find("khz"), b = low.find("bit");
    if (k == std::string::npos || b == std::string::npos)
        return {};
    // The number that ends before `end`.
    const auto before = [&](size_t end) {
        while (end > 0 && !std::isdigit(static_cast<unsigned char>(low[end - 1])))
            --end;
        size_t from = end;
        while (from > 0 && (std::isdigit(static_cast<unsigned char>(low[from - 1])) || low[from - 1] == '.'))
            --from;
        return std::atof(low.substr(from, end - from).c_str());
    };
    return before(k) > 48 || before(b) > 16 ? "Hi-Res" : "CD Quality";
}

// What the settings want said under a track: who made it, where it is and what it is in.
std::string trackLine(const Json &t, const std::string &albumArtist)
{
    const auto &backend = Backend::get();
    const std::string level = backend.prop("composerCredits").is_string() ? backend.prop("composerCredits").get<std::string>() : "";
    const auto named = [&](const char *list) {
        std::string out;
        for (const Json &p : asArray(jget(t, list)))
            if (const std::string n = p.is_string() ? p.get<std::string>() : firstOf(p, {"name", "title"}); !n.empty())
                out += (out.empty() ? "" : ", ") + n;
        return out;
    };
    std::vector<std::string> parts;
    const auto say = [&](const char *label, const std::string &who) {
        if (!who.empty())
            parts.push_back(label + who);
    };
    const std::string composed = named("composedBy"), lyrics = named("lyricsBy");
    if (const std::string by = named("performedBy"); by != albumArtist && by != jstr(t, "artist"))
        say("Performed by ", by);
    if (level == "more" || level == "always") {
        say(lyrics == composed ? "Composed and lyrics by " : "Composed by ", composed);
        say("Arranged by ", named("arrangedBy"));
        say("Lyrics by ", lyrics == composed ? "" : lyrics);
    }
    say("Libretto by ", named("librettistsBy"));
    say("Conducted by ", named("conductedBy"));
    say("Ensemble ", named("ensembles"));
    say("", jstr(t, "location"));
    say("", jstr(t, "performanceDate"));
    const bool own = jbool(backend.prop("prefs"), "libraryCounts");
    if (const int n = jint(t, own ? "libraryRecordings" : "recordings"); n > 1)
        parts.push_back(std::to_string(n) + (own ? " recordings in your library" : " recordings"));
    if (backend.prop("showPlaylistLinks") == Json(true))
        say("Playlists: ", named("playlists"));
    if (backend.prop("showTagLinks") == Json(true))
        say("Tags: ", named("tags"));
    std::string out;
    for (const std::string &p : parts)
        out += (out.empty() ? "" : " · ") + p;
    return out;
}

std::vector<std::pair<std::string, Rich>> albumFacts(const Json &a, const std::string &source)
{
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
    return {{"Length", plain(seconds ? lengthText(seconds) : "")},
            {"Type", plain(jstr(a, "typeLine"))},
            {"Format", plain(joined({sv == services.end() ? "" : sv->second, firstOf(a, {"formatLong", "formatName", "formatString"}), qualityOf(firstOf(a, {"formatLong", "formatName", "format"})), jbool(a, "explicit") ? "Explicit" : ""}))},
            {"Dynamic range", plain(range > 0 ? std::to_string(int(range + 0.5)) : "")},
            {"Version", plain(jstr(a, "version"))},
            {"Released", plain(jstr(a, "releaseDate"))},
            {"Originally released", plain(first == jstr(a, "releaseDate") ? "" : first)},
            {"Recorded", plain(to.empty() || to == from ? from : from.empty() ? to : from + " - " + to)},
            {"Added", plain(jstr(a, "added"))},
            {"Label", labels},
            {"Country", plain(jstr(a, "country"))},
            {"Product", plain(jstr(a, "productCode"))},
            {"Catalog", plain(jstr(a, "catalogNumber"))}};
}

// Has `r` the words of a page's filter in it, or in the names of its people?
bool matches(const Json &r, const std::string &words)
{
    const std::string w = base::toLowerAscii(base::trimmed(words));
    if (w.empty())
        return true;
    const auto has = [&](const std::string &s) { return base::toLowerAscii(s).find(w) != std::string::npos; };
    for (const char *key : {"title", "name", "subtitle", "artist", "album", "partName", "workTitle"})
        if (has(jstr(r, key)))
            return true;
    for (const char *list : {"performedBy", "composedBy", "arrangedBy", "lyricsBy", "conductedBy", "ensembles"})
        for (const Json &p : asArray(jget(r, list)))
            if (has(p.is_string() ? p.get<std::string>() : firstOf(p, {"name", "title"})))
                return true;
    return false;
}

namespace {

// Only what has `words` in it.
void narrowed(std::vector<Block> &all, const std::string &words)
{
    std::vector<Block> out;
    bool some = false;
    for (Block &b : all) {
        if (b.kind == Block::Kind::Head) {
            out.push_back(std::move(b));
            continue;
        }
        if (b.kind == Block::Kind::Text || b.kind == Block::Kind::Buttons)
            continue;
        if (b.kind == Block::Kind::Facts) {
            if (!b.id.starts_with("credits"))
                continue;
            std::erase_if(b.facts, [&](const auto &f) {
                std::string text = f.first;
                for (const Span &s : f.second)
                    text += s.text;
                return !matches(Json{{"title", text}}, words);
            });
        } else if (b.id != "tracks" || b.rowKind != "albumTrack") {   // an album's are chosen already
            Json rows = Json::array(), heading;
            for (Json &r : b.rows) {
                if (r.contains("_head")) {
                    heading = std::move(r);
                } else if (matches(r, words)) {
                    if (!heading.is_null())
                        rows.push_back(std::exchange(heading, Json()));
                    rows.push_back(std::move(r));
                }
            }
            b.rows = std::move(rows);
            b.total = b.rows.size();
        }
        if (b.rows.empty() && b.facts.empty())
            continue;
        some = true;
        b.closed = false;
        b.show = 0;
        out.push_back(std::move(b));
    }
    if (!some)
        out.push_back({.kind = Block::Kind::Text, .id = "nomatch", .text = plain("Nothing on this page matches “" + words + "”.")});
    all = std::move(out);
}

// What the text mentions, as links.
void addMentions(std::vector<Block> &out, const Json &source, const std::string &title)
{
    Rich named;
    for (const Json &m : asArray(jget(source, "mentions"))) {
        if (jstr(m, "key").empty())
            continue;
        if (!named.empty())
            named.push_back({", "});
        named.push_back({jstr(m, "name"), [m](bool apart) { openItem(m, jstr(m, "kind").empty() ? "artist" : jstr(m, "kind"), apart); }});
    }
    add(out, {.kind = Block::Kind::Text, .id = "mentions", .title = title, .closed = true, .text = std::move(named)});
}

// The parts of a chosen "part": people by oid, "live" and "pick"; "!" before one leaves it out.
std::map<std::string, bool> partsOf(const std::string &chosen)
{
    std::map<std::string, bool> out;
    for (const std::string &p : base::split(chosen, ','))
        if (!p.empty())
            out[p[0] == '!' ? p.substr(1) : p] = p[0] != '!';
    return out;
}

} // namespace

// Whose tracks the album page shows. Opened from the page of an artist who is a guest on it: theirs.
std::string Pages::whosePart() const
{
    const Json &guest = jget(prop(), "openFocus");
    const std::string who = jstr(m_args, "performer");
    return chosen("part", !who.empty() && jstr(guest, "key") == who ? jstr(guest, "oid") : std::string());
}

void Pages::albumFocus()
{
    auto d = std::make_unique<Dialog>("Focus on This Album", 400, 300);
    Dialog *raw = d.get();
    auto *about = raw->add<Label>(kThemeSmallSystemFont);
    about->set("Click once to show only their tracks, twice to leave them out.");
    auto *list = raw->add<CheckList>();
    const auto ids = std::make_shared<std::vector<std::string>>();
    const auto fill = [this, list, ids] {
        const auto now = partsOf(whosePart());
        std::vector<CheckList::Line> lines;
        ids->clear();
        const auto line = [&](const std::string &id, const std::string &text, const std::string &note) {
            const auto at = now.find(id);
            ids->push_back(id);
            lines.push_back({text, at != now.end() && !at->second ? "left out" : note, at == now.end() ? 0 : at->second ? 1 : 2});
        };
        const Json songs = asArray(jget(prop(), "tracks"));
        if (std::any_of(songs.begin(), songs.end(), [](const Json &r) { return jbool(r, "isLive"); }))
            line("live", "Live", "");
        if (std::any_of(songs.begin(), songs.end(), [](const Json &r) { return jbool(r, "pick") || jbool(r, "isPick"); }))
            line("pick", "Picks", "");
        for (const Json &c : asArray(jget(prop(), "credited")))
            if (std::find(ids->begin(), ids->end(), jstr(c, "oid")) == ids->end())
                line(jstr(c, "oid"), jstr(c, "name"), joined({count(jint(c, "trackCount"), "track", "tracks"), jstr(c, "role")}));
        list->set(std::move(lines));
    };
    list->toggle = [this, ids, fill](int i) {
        auto now = partsOf(whosePart());
        const std::string &id = (*ids)[size_t(i)];
        if (const auto at = now.find(id); at == now.end())
            now[id] = true;
        else if (at->second)
            at->second = false;
        else
            now.erase(at);
        std::string all;
        for (const auto &[who, with] : now)
            all += (all.empty() ? "" : ",") + std::string(with ? "" : "!") + who;
        choose("part", all);
        fill();
    };
    raw->button("Done", [] { return true; });
    raw->sideButton("Show Everything", [this, fill] {
        choose("part", "");
        fill();
        return false;
    });
    raw->framed = {list};
    raw->arrange = [=](Rect r) {
        about->place(rect(r.left, r.top, r.right, r.top + 14));
        list->place(rect(r.left, r.top + 22, r.right, r.bottom));
    };
    fill();
    App::get().show(std::move(d));
    raw->focus(list);
}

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
    line(artists.is_array() && !artists.empty() ? people(artists, chosen("artists", "").empty() ? 6 : 1000, [this](bool) {
             m_chosen["artists"] = "1";
             m_soon.start();
         }) : plain(jstr(a, "artist")));
    if (jget(a, "identified").is_boolean() && !jbool(a, "identified")) {
        Rich un = plain("Unidentified");
        if (!oid.empty())
            un[0].run = [oid](bool) { identifyAlbum(oid); };
        line(std::move(un));
    }
    line(plain(joined({jstr(a, "date"), jstr(a, "typeName"), jbool(a, "hidden") ? "Hidden" : "",
                       jbool(a, "isDuplicate") ? "Duplicate" : "", banned ? "Banned" : favorite ? "Favorite" : "", pick ? "Album pick" : "", later ? "Listen Later" : ""})));
    line(genres(jget(a, "genres")));
    line(tags(jget(a, "tags")));
    const int mineStars = jint(a, "profileRating"), theirs = jint(a, "rating");
    line(plain(mineStars > 0 ? "Your rating: " + stars(mineStars) : theirs > 0 ? "Rating: " + stars(theirs) : ""));

    if (!oid.empty() || !h.image.empty())
        h.press = [oid, image = h.image, title = h.name, n = jint(a, "imageCount")] { n > 0 && !oid.empty() ? albumPictures(oid) : showPicture(image, title); };
    h.actions = playActions("albums", [key](const std::string &how) { call("playAlbum", Json{{"key", key}, {"how", how}}); });
    const auto act = [](const char *what) { return [what] { call("albumAction", Json{{"action", what}}); }; };
    if (!jbool(a, "inLibrary") && source != "local" && !jbool(a, "isShow") && !banned && !key.empty())
        h.actions.push_back({.title = "Add to Library", .run = act("addLibrary")});
    h.actions.push_back({.title = "Album", .run = {}, .menu = [=, image = h.image, title = h.name] {
                             Entries e;
                             e.push_back({.text = "Favorite", .run = act(favorite ? "unfavorite" : "favorite"), .checked = favorite});
                             if (source != "local")
                                 e.push_back({.text = "Banned", .run = act(banned ? "unban" : "ban"), .checked = banned});
                             e.push_back({.text = "Listen Later", .run = act(later ? "removeListenLater" : "listenLater"), .checked = later});
                             e.push_back({.text = "Copy Title", .run = [title] { copyText(title); }});
                             Entry some{.text = "Show Only", .run = {}};
                             const auto part = [&](const std::string &name, const char *what, const std::string &value) {
                                 some.sub.push_back({.text = name, .run = [this, what, value] {
                                                         m_chosen["disc"] = "";
                                                         m_chosen["part"] = "";
                                                         choose(what, value);
                                                     }, .checked = chosen(what, "") == value});
                             };
                             some.sub.push_back({.text = "All Tracks", .run = [this] {
                                                     m_chosen["disc"] = "";
                                                     choose("part", "");
                                                 }, .checked = chosen("disc", "").empty() && whosePart().empty()});
                             const Json &songs = jget(prop(), "tracks");
                             std::set<int> discs;
                             for (const Json &r : asArray(songs))
                                 discs.insert(std::max(1, jint(r, "disc")));
                             if (const Json s = asArray(songs); std::any_of(s.begin(), s.end(), [](const Json &r) { return jbool(r, "isLive"); }))
                                 part("Live", "part", "live");
                             if (const Json s = asArray(songs); std::any_of(s.begin(), s.end(), [](const Json &r) { return jbool(r, "pick") || jbool(r, "isPick"); }))
                                 part("Picks", "part", "pick");
                             if (discs.size() > 1) {
                                 some.sub.push_back({.text = "-"});
                                 for (const int d : discs)
                                     part("Disc " + std::to_string(d), "disc", std::to_string(d));
                             }
                             if (const Json who = asArray(jget(prop(), "credited")); !who.empty()) {
                                 some.sub.push_back({.text = "-"});
                                 for (size_t i = 0; i < std::min<size_t>(who.size(), 40); ++i)
                                     part(jstr(who[i], "name"), "part", jstr(who[i], "oid"));
                                 some.sub.push_back({.text = "-"});
                                 some.sub.push_back({.text = "Several…", .run = [this] { albumFocus(); }});
                             }
                             if (!oid.empty()) {
                                 e.push_back({.text = "Album Pick", .run = [oid, pick] { call("albumPick", Json{{"oid", oid}, {"on", !pick}}); }, .checked = pick});
                                 Entry rate{.text = "Rating", .run = {}};
                                 if (theirs > 0) {
                                     rate.sub.push_back({.text = "Editorial: " + stars(theirs), .enabled = false});
                                     rate.sub.push_back({.text = "-"});
                                 }
                                 rate.sub.push_back({.text = "None", .run = [oid] { call("albumRating", Json{{"oid", oid}, {"clear", true}}); }, .checked = mineStars <= 0});
                                 for (int s = 1; s <= 10; ++s)
                                     rate.sub.push_back({.text = stars(s), .run = [oid, s] { call("albumRating", Json{{"oid", oid}, {"stars", s}}); }, .checked = mineStars == s});
                                 e.push_back(std::move(rate));
                                 e.push_back({.text = "-"});
                                 if (const Json mine = asArray(jget(prop(), "tags")); !mine.empty()) {
                                     Entry off{.text = "Remove Tag", .run = {}};
                                     for (const Json &t : mine)
                                         off.sub.push_back({.text = jstr(t, "name"), .run = [oid, tag = firstOf(t, {"oid", "key"})] {
                                                                call("loadTagsFor", Json{{"kind", "album"}, {"oid", oid}});
                                                                call("tagItem", Json{{"tag", tag}, {"on", false}});
                                                            }});
                                     e.push_back(std::move(off));
                                 }
                                 e.push_back({.text = "Images…", .run = [oid, image, title, n = jint(prop(), "imageCount")] { n > 0 ? albumPictures(oid) : showPicture(image, title); }, .enabled = !image.empty() || jint(prop(), "imageCount") > 0});
                                 // By number: the keys are text, and "11" comes before "3" there.
                                 std::map<int, const Json *> discs;
                                 if (const Json &heads = jget(prop(), "discHeaders"); heads.is_object())
                                     for (const auto &[n, meta] : heads.items())
                                         discs[std::atoi(n.c_str())] = &meta;
                                 Entry covers{.text = "Disc Covers", .run = {}}, others{.text = "Other Versions", .run = {}};
                                 for (const auto &[n, meta] : discs) {
                                     const std::string disc = "Disc " + std::to_string(n), title = jstr(*meta, "title");
                                     if (const std::string image = jstr(*meta, "image"); !image.empty())
                                         covers.sub.push_back({.text = title.empty() ? disc : title, .run = [image, disc] { showPicture(image, disc); }});
                                     if (const std::string of = jstr(*meta, "memberAlbumKey"); !of.empty())
                                         others.sub.push_back({.text = disc + "…", .run = [n, of] { discVersions(n, of); }});
                                 }
                                 if (!covers.sub.empty())
                                     e.push_back(std::move(covers));
                                 if (Entries docs = albumDocuments(); !docs.empty())
                                     e.push_back({.text = "Documents", .run = {}, .sub = std::move(docs)});
                                 if (asArray(jget(prop(), "versions")).size() > 1)
                                     e.push_back({.text = "Versions…", .run = albumVersions});
                                 if (!others.sub.empty())
                                     e.push_back(std::move(others));
                             }
                             e.push_back({.text = "-"});
                             e.push_back(std::move(some));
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
        add(out, {.kind = Block::Kind::Text, .id = "review" + std::to_string(i), .title = reviewTitle("Review", reviews, i), .closed = i > 0, .text = editorial(reviews[i]), .show = 6});
    if (reviews.is_array() && !reviews.empty())
        addMentions(out, reviews[0], "Mentioned in this review");

    // The tracks, with a heading for each disc, composition and section.
    const bool discs = jbool(a, "multiDisc"), mixed = jbool(a, "mixedFormats");
    Block t{.kind = Block::Kind::Tracks, .id = "tracks", .title = "Tracks", .rowKind = "albumTrack"};
    t.rows = Json::array();
    std::string disc, work;
    const Json &list = jget(a, "tracks");
    const int only = std::atoi(chosen("disc", "0").c_str());
    // One person's tracks, or the live ones or picks.
    const auto parts = partsOf(whosePart());
    std::map<std::string, std::set<std::string>> theirTracks;
    std::map<std::string, std::string> partNames = {{"live", "live music"}, {"pick", "a pick"}};
    for (const Json &c : asArray(jget(a, "credited")))
        if (parts.contains(jstr(c, "oid"))) {
            partNames[jstr(c, "oid")] = jstr(c, "name");
            for (const Json &x : asArray(jget(c, "tracks")))
                theirTracks[jstr(c, "oid")].insert(x.is_string() ? x.get<std::string>() : x.dump());
        }
    std::string partName;
    for (const auto &[id, with] : parts)
        if (const auto n = partNames.find(id); n != partNames.end())
            partName += (partName.empty() ? "" : ", ") + std::string(with ? "with " : "without ") + n->second;
    const auto inPart = [&](const Json &r) {
        return std::all_of(parts.begin(), parts.end(), [&](const auto &p) {
            return !partNames.contains(p.first) || p.second == (p.first == "live" ? jbool(r, "isLive") : p.first == "pick" ? jbool(r, "pick") || jbool(r, "isPick") : theirTracks[p.first].contains(jstr(r, "oid")));
        });
    };
    int partly = 0;
    for (size_t i = 0; list.is_array() && i < list.size(); ++i) {
        Json r = list[i];
        const int d = std::max(1, jint(r, "disc"));
        if ((only && d != only) || (onlyFavorites() && !jbool(r, "favorite")) || !inPart(r) || !matches(r, filterText()))
            continue;
        ++partly;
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
        const std::string more = trackLine(r, jstr(a, "artist"));
        t.rows.push_back(std::move(r));
        if (!more.empty())
            t.rows.push_back(Json{{"_head", more}, {"_sub", true}});
    }
    if (!partName.empty())
        out.push_back({.kind = Block::Kind::Text, .id = "part", .text = {{count(partly, "track", "tracks") + " " + partName + ". "}, {"View complete album", [this](bool) { choose("part", ""); }}}});
    if (t.rows.empty() && list.is_array() && !list.empty())
        add(out, {.kind = Block::Kind::Text, .id = "notracks", .title = "Tracks", .text = plain(filterText().empty() ? partName.empty() ? "No favorite tracks on this album." : "No tracks match." : "No tracks match “" + filterText() + "”.")});
    if (Backend::get().prop("showTrackNumbers") == Json(true))
        t.columns.push_back({"", 28, field("number"), {}, teFlushRight});
    t.columns.push_back({"", 200, [](const Json &r) {
                             return joined({firstOf(r, {"partName", "title"}), jbool(r, "pick") || jbool(r, "isPick") ? "Pick" : "", jbool(r, "listenLater") ? "Listen Later" : "", jbool(r, "isLive") ? "Live" : "", jbool(r, "explicit") ? "Explicit" : "", jbool(r, "banned") ? "Banned" : "",
                                            jbool(r, "corrupt") ? "Corrupt" : jget(r, "available") == Json(false) ? "Unavailable" : ""});
                         }});
    if (std::any_of(t.rows.begin(), t.rows.end(), [](const Json &r) { return !jstr(r, "artist").empty(); }))
        t.columns.push_back({"", 150, field("artist")});
    if (mixed)
        t.columns.push_back({"", 84, field("format")});
    if (std::any_of(t.rows.begin(), t.rows.end(), [](const Json &r) { return jbool(r, "hasLyrics") || jbool(r, "hasLrc"); }))
        t.columns.push_back({"", 54, [](const Json &r) { return std::string(jbool(r, "hasLyrics") || jbool(r, "hasLrc") ? "Lyrics" : ""); }});
    t.columns.push_back({"", 32, [](const Json &r) { return std::string(jbool(r, "favorite") ? "♥" : ""); }, {}, teCenter});
    t.columns.push_back({"", 58, [](const Json &r) { const int n = jint(r, "plays"); return n > 0 ? count(n, "play", "plays") : std::string(); }, {}, teFlushRight});
    t.columns.push_back({"", 56, [](const Json &r) { return timeOf(r); }, {}, teFlushRight});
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
        r.push_back({" ("});
        r.push_back({count(n, "track", "tracks"), [this, who = jstr(c, "oid")](bool) {
                         choose("part", who);
                         toTop();
                     }});
        r.push_back({")"});
        credits.emplace_back(jstr(c, "role"), std::move(r));
    }
    Block cr = facts("credits", "Credits", std::move(credits));
    cr.closed = true;
    add(out, std::move(cr));

    add(out, facts("facts", "Information", albumFacts(a, source)));

    if (const Json &v = jget(a, "versions"); v.is_array() && v.size() > 1) {
        Block b{.kind = Block::Kind::Tracks, .id = "versions", .title = "Versions", .closed = true, .rows = v, .rowKind = "album"};
        b.columns = {{"", 200, field("title")}, {"", 100, field("version")}, {"", 130, [](const Json &r) { return firstOf(r, {"formatText", "format"}); }}, {"", 76, field("tracksText"), {}, teFlushRight}};
        b.bold = [](const Json &r) { return jbool(r, "current"); };
        b.open = [](const Json &r, bool apart) { openItem(r, "album", apart); };
        add(out, std::move(b));
    }
    const std::string who = jstr(a, "artist");
    if (const std::string line2 = jstr(a, "moreFromArtistTimelineTitle"); !line2.empty())
        add(out, covers("timeline", line2, jget(a, "moreFromArtistTimeline"), "album"));
    Json others = Json::array();
    for (const Json &x : asArray(jget(a, "moreFromArtist")))
        if (jstr(x, "key") != key)
            others.push_back(x);
    add(out, covers("more", "More from " + (who.empty() ? "this artist" : who) + " in your library", others, "album"));
    add(out, covers("recommended", "Recommended for you", jget(a, "recommended"), "album"));
    add(out, covers("similar", "Similar albums", jget(a, "similar"), "album"));
    add(out, covers("collaborators", "More from collaborators", jget(jget(a, "moreFromCollaborators"), "albums"), "album"));
    add(out, covers("performers", "Similar performers", jget(a, "similarPerformers"), "artist", Icon::Artist));
    int nth = 0;
    for (const Json &g : asArray(jget(a, "moreFromGenre")))
        add(out, covers("genre" + std::to_string(nth++), joined({jstr(g, "header"), jstr(g, "title"), jstr(g, "subheader")}, " "), jget(g, "albums"), "album"));
    const Json &shows = jget(a, "nugsLiveShows");
    add(out, covers("shows", "Latest: " + jstr(shows, "title"), jget(shows, "latest"), "album"));
    add(out, covers("popularshows", "Popular: " + jstr(shows, "title"), jget(shows, "popular"), "album"));
    add(out, covers("fans", "Fans also listened to", jget(jget(a, "nugsFansAlsoListenedTo"), "albums"), "album"));
    return out;
}

// ---- artist

// The View menu of a part of a page: the order, what is left out, a filter and Focus.
Action viewMenu(const char *page, std::vector<std::pair<std::string, std::string>> sorts, std::vector<std::pair<const char *, const char *>> only)
{
    return {.title = "View", .run = {}, .menu = [page, sorts, only] {
                const Json v = viewOf(page);
                const std::string sort = jstr(v, "sort").empty() ? "popularity" : base::toLowerAscii(jstr(v, "sort"));
                Entries menu;
                for (const auto &[id, title] : sorts)
                    menu.push_back({.text = title, .run = [page, id] {
                                        Json now = viewOf(page);
                                        now["sort"] = id;
                                        now["ascending"] = id != "Popularity";
                                        setView(page, now);
                                    }, .checked = sort == base::toLowerAscii(id)});
                menu.push_back({.text = "Ascending", .run = [page, on = jbool(v, "ascending")] { changeView(page, "ascending", !on); }, .checked = jbool(v, "ascending")});
                menu.push_back(line());
                for (const auto &[id, title] : only)
                    menu.push_back({.text = title, .run = [page, id, on = jbool(v, id)] { changeView(page, id, !on); }, .checked = jbool(v, id)});
                menu.push_back(line());
                const std::string text = jstr(v, "text");
                menu.push_back({.text = "Filter…", .run = [page, text] { askText("Filter", "Show only:", text, "Filter", [page](const std::string &t) { changeView(page, "text", base::trimmed(t)); }); }, .checked = !text.empty()});
                menu.push_back({.text = "Focus…", .run = [page] { focusDialog(page); }, .checked = !asArray(jget(v, "focus")).empty()});
                return menu;
            }};
}

// What the view leaves out, in words; empty when it shows everything.
std::string viewText(const char *page)
{
    const Json v = viewOf(page);
    const std::string text = jstr(v, "text"), focus = focusText(v);
    return joined({jbool(v, "library") ? "my library" : "", jbool(v, "favorites") ? "favorites" : "", text.empty() ? "" : "“" + text + "”", focus});
}

void Pages::discography(Blocks &out)
{
    const Json &a = prop();
    const std::string shown = viewText(kDiscography);
    if (asArray(jget(a, "discography")).empty() && shown.empty())
        return;
    const int all = jint(a, "discographyCount");
    out.push_back({.kind = Block::Kind::Buttons, .id = "discoview", .title = "Discography" + (all ? " (" + std::to_string(all) + ")" : std::string()),
                   .actions = {viewMenu(kDiscography, {{"Popularity", "Popularity"}, {"Date", "Date"}, {"Title", "Title"}}, {{"library", "Only My Library"}, {"favorites", "Only Favorites"}})}});
    if (!shown.empty())
        out.push_back({.kind = Block::Kind::Text, .id = "discoshown", .text = {{"Shown: " + shown + ". "}, {"Show everything", [](bool) { setView(kDiscography, Json{{"sort", "Popularity"}, {"text", ""}, {"library", false}, {"favorites", false}, {"focus", Json::array()}, {"modes", Json::object()}}); }}}});
}

// One line per performance; asked for when it is opened.
void Pages::recordings(Blocks &out)
{
    const Json &a = prop();
    bool has = false;
    for (const Json &v : asArray(jget(a, "discographyViews")))
        has = has || v == Json("recordings");
    if (!has)
        return;
    if (const std::string composer = jstr(m_args, "composer"); !composer.empty() && m_asked.insert("composer").second) {
        Json v = viewOf(kRecordings);
        v["focus"] = Json::array({Json{{"column", "composers"}, {"id", composer}, {"text", jstr(m_args, "composerName")}, {"exclude", false}}});
        setView(kRecordings, v);
    }
    if (!jget(a, "recordingsView").is_object()) {
        out.push_back({.kind = Block::Kind::Buttons, .id = "askrecordings", .title = "Recordings", .actions = {{"Show Recordings", [] { setView(kRecordings, viewOf(kRecordings)); }}}});
        return;
    }
    const int all = jint(a, "recordingsTotal");
    out.push_back({.kind = Block::Kind::Buttons, .id = "recordingsview", .title = "Recordings" + (all ? " (" + std::to_string(all) + ")" : std::string()),
                   .actions = {viewMenu(kRecordings, {{"Popularity", "Popularity"}, {"ReleaseDate", "Release date"}, {"Date", "Recording date"}, {"Title", "Title"}},
                                        {{"library", "Only My Library"}, {"favorites", "Only Favorites"}, {"complete", "Only Complete Performances"}})}});
    if (jbool(a, "recordingsMore"))
        out.back().actions.push_back({"Show More", [] { call("artistRecordingsMore"); }, !jbool(a, "recordingsLoading")});
    Block b = tracks("recordings", "", jget(a, "recordings"));
    b.columns = {{"", 180, [](const Json &r) { return jstr(r, "title"); }},
                 {"", 170, [](const Json &r) {
                      std::string who;
                      for (const char *part : {"performedByPeople", "conductedBy", "featuring"})
                          for (const Json &p : asArray(jget(r, part)))
                              who += (who.empty() ? "" : ", ") + jstr(p, "name");
                      return who.empty() ? jstr(r, "performedBy") : who;
                  }},
                 {"", 130, [](const Json &r) { return jstr(r, "album"); }},
                 {"", 80, [](const Json &r) { return jstr(r, "dateText"); }},
                 {"", 56, [](const Json &r) { return timeOf(r); }, {}, teFlushRight}};
    b.open = [](const Json &r, bool) { call("playSelection", Json{{"kind", "track"}, {"oids", asArray(jget(r, "oids")).empty() ? Json::array({jstr(r, "oid")}) : jget(r, "oids")}, {"how", "now"}}); };
    if (b.rows.empty())
        out.push_back({.kind = Block::Kind::Text, .id = "norecordings", .text = plain(jbool(a, "recordingsLoading") ? "Loading…" : jstr(a, "recordingsStatusText").empty() ? "No recordings match." : jstr(a, "recordingsStatusText"))});
    add(out, std::move(b));
}

// What a composer wrote.
void Pages::compositions(Blocks &out)
{
    const Json &a = prop(), &now = jget(a, "worksView");
    const int all = jint(a, "worksTotal");
    const bool filtered = jbool(now, "library") || jbool(now, "favorites") || !asArray(jget(now, "focus")).empty();
    if (!jbool(a, "hasWorks") && !all && !filtered)
        return;
    if (const std::string form = jstr(m_args, "form"); !form.empty() && m_asked.insert("form").second)
        changeView(kArtistWorks, "focus", Json::array({Json{{"column", "form"}, {"id", form}, {"text", form}, {"exclude", false}}}));
    const auto view = [now](const Json &change) {
        Json v = now.is_object() ? now : Json::object();
        for (const auto &[k, x] : change.items())
            x.is_null() ? void(v.erase(k)) : void(v[k] = x);
        call("artistWorksView", v);
    };
    std::vector<std::pair<std::string, std::string>> sorts = {{"Popularity", "Popularity"}, {"CompositionDate", "Composition date"}, {"Title", "Title"}};
    for (const Json &c : asArray(jget(a, "catalogSystems")))
        if (c.is_string())
            sorts.emplace_back("CatalogNumber:" + c.get<std::string>(), c.get<std::string>() + " number");
    std::string sort = jstr(now, "ordering").empty() ? "Popularity" : jstr(now, "ordering");
    if (sort == "CatalogNumber")
        sort += ":" + jstr(now, "catalog");
    Entries menu;
    for (const auto &[id, title] : sorts)
        menu.push_back({.text = title, .run = [view, id] {
                            const size_t colon = id.find(':');
                            view(Json{{"ordering", id.substr(0, colon)}, {"catalog", colon == std::string::npos ? Json() : Json(id.substr(colon + 1))}, {"ascending", Json()}});
                        }, .checked = sort == id});
    menu.push_back(line());
    // As Roon sorts when nobody chose: what is popular first, dates, titles and numbers from the beginning.
    const bool up = jget(now, "ascending").is_boolean() ? jbool(now, "ascending") : !sort.starts_with("Popularity");
    menu.push_back({.text = "Ascending", .run = [view, up] { view(Json{{"ascending", !up}}); }, .checked = up});
    menu.push_back(line());
    menu.push_back({.text = "Only My Library", .run = [view, on = jbool(now, "library")] { view(Json{{"library", !on}}); }, .checked = jbool(now, "library")});
    menu.push_back({.text = "Only Favorites", .run = [view, on = jbool(now, "favorites")] { view(Json{{"favorites", !on}}); }, .checked = jbool(now, "favorites")});
    if (!asArray(jget(a, "worksFocus")).empty())
        menu.push_back({.text = "Focus…", .run = [] { focusDialog(kArtistWorks); }, .checked = !asArray(jget(now, "focus")).empty()});
    out.push_back({.kind = Block::Kind::Buttons, .id = "worksview", .title = "Compositions" + (all ? " (" + std::to_string(all) + ")" : std::string()), .actions = {{.title = "View", .run = {}, .menu = [menu] { return menu; }}}});
    if (jbool(a, "worksMore"))
        out.back().actions.push_back({"Show More", [] { call("artistWorksMore"); }, !jbool(a, "worksLoading")});
    Block b = tracks("works", "", jget(a, "works"));
    b.rowKind = "work";
    b.columns = {{"", 260, [](const Json &r) { return firstOf(r, {"title", "name"}); }},
                 {"", 120, [](const Json &r) { return jstr(r, "form"); }},
                 {"", 160, [](const Json &r) { return firstOf(r, {"composedText", "date", "subtitle"}); }}};
    b.open = [](const Json &r, bool apart) { openItem(r, "work", apart); };
    if (b.rows.empty())
        out.push_back({.kind = Block::Kind::Text, .id = "noworks", .text = plain(jbool(a, "worksLoading") ? "Loading…" : "No compositions match.")});
    add(out, std::move(b));
}

Pages::Blocks Pages::artist()
{
    const Json &a = prop();
    Blocks out;
    const std::string name = jstr(a, "name"), oid = jstr(a, "oid"), key = jstr(a, "key");
    if (name.empty())
        return out;
    const bool favorite = jbool(a, "favorite"), banned = jbool(a, "banned"), later = jbool(a, "listenLater"), group = jbool(a, "isGroup");
    Block h{.kind = Block::Kind::Head, .id = "head", .image = firstOf(a, {"image", "avatar"}), .name = name, .icon = Icon::Artist};
    if (!h.image.empty())
        h.press = [image = h.image, name] { showPicture(image, name); };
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
                             if (jbool(prop(), "essentialsHidden") || jbool(Backend::get().prop("artistExtras"), "essentialsHidden"))
                                 e.push_back({.text = "Show Essentials for This Artist", .run = [] { call("essentialsHide", Json{{"hidden", false}}); }});
                             e.push_back({.text = "View All Albums", .run = [oid, name] { openAlbumsFocused("performers", oid, name, false); }});
                             e.push_back({.text = "View All Tracks", .run = [oid, name] {
                                              call("browserView", Json{{"page", "tracks"}, {"view", Json{{"focus", Json::array({Json{{"column", "performers"}, {"id", oid}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}}}});
                                              App::get().open("tracks", Json::object(), false);
                                          }});
                             return e;
                         }});
    out.push_back(std::move(h));

    const Json &sources = jget(a, "bioSources");
    if (sources.is_array() && !sources.empty()) {
        for (size_t i = 0; i < sources.size(); ++i)
            add(out, {.kind = Block::Kind::Text, .id = "bio" + std::to_string(i), .title = i ? "Biography (" + jstr(sources[i], "source") + ")" : "Biography", .closed = i > 0, .text = editorial(sources[i]), .show = 6});
        addMentions(out, sources[0], "Mentioned in this biography");
    } else if (jget(a, "bio").is_object() && !jstr(jget(a, "bio"), "text").empty()) {
        add(out, {.kind = Block::Kind::Text, .id = "bio0", .title = "Biography", .text = editorial(jget(a, "bio")), .show = 6});
    }
    // "1 March 2001 (aged 25)": the age goes with the later of the two dates.
    const std::string aged = jstr(a, "agedText"), died = jstr(a, "died");
    const auto dated = [&](const std::string &date, bool last) { return last ? withAge(date, aged) : date; };
    std::vector<std::pair<std::string, Rich>> f = {
        {group ? "Formed" : "Born", plain(joined({dated(jstr(a, "born"), died.empty()), jstr(a, "from")}))},
        {group ? "Disbanded" : "Died", plain(joined({dated(died, true), jstr(a, "diedPlace")}))},
        {"Also known as", plain(jstr(a, "aka"))},
        {"Member of", people(jget(a, "memberOf"))}};
    for (const Json &r : asArray(jget(a, "relatives")))
        if (jstr(r, "heading") != "Member of")
            f.emplace_back(jstr(r, "heading").starts_with("Members of ") ? "Members" : jstr(r, "heading"), people(jget(r, "people")));   // whose: this page's
    Rich web;
    for (const Json &l : asArray(jget(a, "links"))) {
        const std::string url = jstr(l, "url"), text = firstOf(l, {"name", "label"});
        if (url.empty())
            continue;
        if (!web.empty())
            web.push_back({", "});
        web.push_back({text.empty() ? "Link" : text, [url](bool) { openInBrowser(url); }});
    }
    f.emplace_back("Around the web", std::move(web));
    add(out, facts("facts", "Information", std::move(f)));

    const Json &popular = jget(a, "popularTracks"), &own = jget(a, "libraryTracks");
    if ((popular.is_array() && !popular.empty()) || (own.is_array() && !own.empty())) {
        const bool none = !popular.is_array() || popular.empty(), both = !none && own.is_array() && !own.empty();
        const std::string which = chosen("tracks", none ? "library" : "popular");
        const Json &rows = which == "library" ? own : popular;
        const bool all = chosen("alltracks", "").size() || !filterText().empty();
        Block b = tracks("tracks", "Tracks", all ? rows : head(rows, 6));
        if (both)
            b.actions = {choice("tracks", "popular", {{"popular", "Popular tracks"}, {"library", "Tracks in my library"}})};
        if (rows.size() > 6)
            b.link = {all ? "Show less" : "View all", [this, all](bool) {
                          m_chosen["alltracks"] = all ? "" : "1";
                          m_soon.start();
                      }};
        add(out, std::move(b));
    }
    const Json &around = Backend::get().prop("artistExtras");
    const bool ours = !key.empty() && jstr(around, "key") == key, hidden = jbool(a, "essentialsHidden") || jbool(around, "essentialsHidden");
    if (const Json &e = jget(around, "essentials"); ours && jbool(e, "supported") && !hidden && App::get().prefs.value("showEssentials", true) != Json(false)) {
        Block b{.kind = Block::Kind::Covers, .id = "essentials", .title = "Discover the Essentials", .link = {"Hide", [](bool) { call("essentialsHide", Json{{"hidden", true}}); }}, .show = 1, .rows = Json::array()};
        for (const Json &i : asArray(jget(e, "items"))) {
            b.rows.push_back(i);
            b.rows.back()["_i"] = b.rows.size() - 1;
        }
        b.cell = [](const Json &r) { return CellText{jstr(r, "image"), jstr(r, "track"), jstr(r, "album")}; };
        b.open = [name](const Json &r, bool) { essentialsDialog(name, jint(r, "_i")); };
        add(out, std::move(b));
    }
    // The library's copies: the main albums, then Singles & EPs, Appearances (with somebody else, too) and Compilations.
    Json mine = Json::array();
    std::map<std::string, Json> others;
    for (const Json &g : asArray(jget(a, "libraryGroups"))) {
        const std::string type = jstr(g, "type");
        Json &to = type == "MainAlbums" ? mine : others.try_emplace(type == "WithCollaboratorAlbums" ? "Appearances" : jstr(g, "title"), Json::array()).first->second;
        for (const Json &r : asArray(jget(g, "albums")))
            to.push_back(r);
    }
    const size_t before = out.size();
    const auto libraryView = [] {
        const Json &order = Backend::get().prop("artistLibrarySort");
        const std::string sort = jstr(order, "sort").empty() ? "Popularity" : jstr(order, "sort");
        const bool up = jbool(order, "ascending");
        const auto by = [](const std::string &s, bool ascending) { return [=] { call("artistLibrarySort", Json{{"sort", s}, {"ascending", ascending}}); }; };
        const auto entry = [=](const char *id, const char *text) { return Entry{.text = text, .run = by(id, std::string_view(id) != "Popularity"), .checked = sort == id}; };
        return Action{.title = "View", .run = {}, .menu = [=] {
            return Entries{entry("Popularity", "Popularity"), entry("ReleaseDate", "Release date"), entry("Title", "Title"), {.text = "-"}, {.text = "Ascending", .run = by(sort, !up), .checked = up}};
        }};
    };
    add(out, covers("library", "Albums in my library", mine, "album", Icon::Album, 2));
    int n = 0;
    for (const char *t : {"Singles & EPs", "Appearances", "Compilations"})
        if (const auto o = others.extract(t))
            add(out, covers("library" + std::to_string(n++), std::string(t) + " from my library", o.mapped(), "album"));
    for (const auto &[t, rows] : others)
        add(out, covers("library" + std::to_string(n++), t + " from my library", rows, "album"));
    if (out.size() > before)
        out[before].actions = {libraryView()};
    add(out, covers("libraryworks", "Compositions in your library", jget(a, "libraryWorks"), "work", Icon::Work));
    n = 0;
    discography(out);
    for (const Json &g : asArray(jget(a, "discography"))) {
        const std::string id = "disco" + std::to_string(n++);
        Block b = covers(id, jstr(g, "title"), jget(g, "albums"), "album");
        const int have = int(asArray(jget(g, "albums")).size());
        b.total = size_t(jint(g, "total"));
        add(out, std::move(b));
        if (!jbool(g, "more") || !whole || !whole(id))
            continue;
        const auto more = [type = jstr(g, "type"), with = jstr(g, "collaborator")](int count) { call("artistDiscographyMore", Json{{"type", type}, {"collaborator", with}, {"count", count}}); };
        if (have < 200)
            more(200);
        else
            out.push_back({.kind = Block::Kind::Buttons, .id = id + "more", .actions = {{"More (" + std::to_string(have) + " of " + std::to_string(jint(g, "total")) + ")", [more, have] { more(have + 200); }, !jbool(a, "discographyLoading")}}});
    }
    if (jbool(a, "discographyLoading"))
        add(out, {.kind = Block::Kind::Text, .id = "discoloading", .text = plain("Loading the discography…")});
    recordings(out);
    compositions(out);
    // Concerts of nugs: the latest and the popular ones, then all of them if the account can stream.
    if (const Json &r = jget(a, "nugsRecent"); r.is_object()) {
        const Json &latest = jget(r, "latest"), &popular = jget(r, "popular");
        const auto some = [](const Json &l) { return l.is_array() && !l.empty(); };
        const std::string which = chosen("shows", some(latest) ? "latest" : "popular");
        Block b = covers("nugsrecent", jstr(r, "title"), which == "latest" ? latest : popular, "album");
        if (some(latest) && some(popular))
            b.actions = {choice("shows", "latest", {{"latest", "Latest"}, {"popular", "Popular"}})};
        add(out, std::move(b));
    }
    if (const Json &s = jget(a, "shows"); s.is_object()) {
        if (asArray(jget(s, "rows")).empty())
            add(out, {.kind = Block::Kind::Text, .id = "noshows", .title = "All shows", .text = plain(jbool(s, "loading") ? "Loading shows…" : "No nugs releases found.")});
        Block b = covers("shows", "All shows", jget(s, "rows"), "album", Icon::Album, 2);
        b.cell = [](const Json &r) { return CellText{jstr(r, "image"), jstr(r, "title"), firstOf(r, {"showDate", "year"})}; };
        const bool any = !b.rows.empty(), open = whole && whole("shows");
        add(out, std::move(b));
        if (any && jbool(s, "more") && open)
            out.push_back({.kind = Block::Kind::Buttons, .id = "showsmore", .actions = {{"More", [] { call("artistShowsMore"); }, !jbool(s, "loading")}}});
    }
    add(out, covers("latest", "Latest releases", jget(a, "latest"), "album"));
    add(out, covers("new", "New releases for fans of " + name, dismissable(jget(a, "newReleases"), "PerformerNewReleases"), "album"));
    add(out, covers("appears", "Appears on", jget(a, "appearsOn"), "album"));
    add(out, covers("recommended", "Recommended for you", jget(a, "recommended"), "album"));
    n = 0;
    for (const Json &g : asArray(jget(a, "worksByForm"))) {
        const std::string form = jstr(g, "form");
        add(out, covers("form" + std::to_string(n++), "Notable compositions" + (form.empty() ? "" : ": " + form), jget(g, "works"), "work", Icon::Work));
    }
    if (const Json &c = jget(around, "concerts"); ours && c.is_object()) {
        Block b{.kind = Block::Kind::Tracks, .id = "concerts", .title = "Upcoming Concerts", .rows = asArray(jget(c, "all"))};
        b.columns = {{"", 90, [](const Json &r) { return dateText(jstr(r, "date")); }}, {"", 180, field("name")}, {"", 140, field("venue")}, {"", 120, field("location")},
                     {"", 60, [](const Json &r) { return std::string(jbool(r, "canceled") ? "canceled" : ""); }}};
        b.open = [](const Json &r, bool) { openInBrowser(jstr(r, "url")); };
        if (b.rows.empty())
            b.rows = asArray(jget(c, "featured"));
        if (b.rows.empty() && jget(c, "loading") == Json(false) && !jbool(c, "failed"))
            add(out, {.kind = Block::Kind::Text, .id = "noconcerts", .title = "Upcoming Concerts", .text = plain("No upcoming concerts.")});
        add(out, std::move(b));
    }
    // `with`: those who play the composer's works open at their recordings of them.
    const auto persons = [&](const char *id, const std::string &title, const Json &rows, bool with = false) {
        Block b = covers(id, title, rows, "artist", Icon::Artist);
        if (const std::string composer = jstr(a, "oid"); with && !composer.empty())
            b.open = [composer, name](const Json &r, bool apart) {
                App::get().open("artist", Json{{jstr(r, "key").empty() ? "oid" : "key", firstOf(r, {"key", "oid"})}, {"composer", composer}, {"composerName", name}}, apart);
            };
        add(out, std::move(b));
    };
    persons("composers", "Similar composers", jget(a, "similarComposers"));
    persons("conductors", "Top conductors", jget(a, "topConductors"), true);
    persons("performers", "Top performers", jget(a, "topPerformers"), true);
    persons("ensembles", "Top ensembles", jget(a, "topEnsembles"), true);
    persons("members", "Members", jget(a, "members"));
    persons("similar", "Similar artists", jget(a, "similar"));
    if (const Json &p = jget(a, "heyday"); p.is_object()) {
        const std::string title = jstr(p, "title");
        const int from = jint(p, "startYear"), to = jint(p, "endYear");
        Block prime = covers("heyday", (title.empty() ? "In their prime" : title) + " " + name + (from ? " (" + std::to_string(from) + "-" + (to ? std::to_string(to) : "") + ")" : ""), jget(p, "albums"), "album");
        prime.cell = [](const Json &r) {
            CellText t = cellOf(r);
            t.note = joined({firstOf(r, {"year", "date"}), albumNote(r)});
            return t;
        };
        add(out, std::move(prime));
    }
    persons("also", jstr(jget(a, "alsoFrom"), "title"), jget(jget(a, "alsoFrom"), "people"));
    persons("featured", "Featured collaboration", jget(jget(a, "featuredCollaboration"), "people"));
    if (const Json together = asArray(jget(jget(a, "featuredCollaboration"), "tracks")); !together.empty()) {
        Block b = tracks("featuredtracks", "Featured collaboration", filterText().empty() ? head(together, 6) : together);
        if (together.size() > 6)
            b.link = {"View all " + std::to_string(together.size()), [together](bool) { rowsDialog("Featured collaboration", together, "track"); }};
        add(out, std::move(b));
    }
    if (const Json &c = jget(a, "coveredPerformer"); !jstr(c, "title").empty())
        add(out, tracks("covered", jstr(c, "title"), jget(c, "tracks")));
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
    h.actions.push_back({.title = "Composition", .run = {}, .menu = [this, oid, favorite] {
                             Entries e = {{.text = "Favorite", .run = [oid, favorite] { call("itemAction", Json{{"kind", "work"}, {"oid", oid}, {"action", favorite ? "unfavorite" : "favorite"}, {"args", Json::object()}}); }, .checked = favorite}};
                             e.push_back({.text = "Copy Title", .run = [title = jstr(prop(), "title")] { copyText(title); }});
                             Entry off{.text = "Remove Tag", .run = {}};
                             for (const Json &t : asArray(jget(prop(), "tags")))
                                 off.sub.push_back({.text = jstr(t, "name"), .run = [oid, tag = firstOf(t, {"oid", "key"})] {
                                                        call("loadTagsFor", Json{{"kind", "work"}, {"oid", oid}});
                                                        call("tagItem", Json{{"tag", tag}, {"on", false}});
                                                    }});
                             if (!off.sub.empty())
                                 e.push_back(std::move(off));
                             return e;
                         }});
    out.push_back(std::move(h));
    const Json &about = jget(w, "texts");
    if (about.is_array() && !about.empty())
        for (size_t i = 0; i < about.size(); ++i)
            add(out, {.kind = Block::Kind::Text, .id = "about" + std::to_string(i), .title = reviewTitle("Description", about, i), .closed = i > 0, .text = editorial(about[i]), .show = 6});
    else if (!jstr(w, "blurb").empty())
        add(out, {.kind = Block::Kind::Text, .id = "about", .title = "Description", .text = editorial(Json{{"text", jstr(w, "blurb")}, {"source", "Roon"}}), .show = 6});
    if (about.is_array() && !about.empty())
        addMentions(out, about[0], "Mentioned in this description");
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
    // As Roon sorts when nobody chose: titles from A, everything else from the newest or best known.
    const bool up = jget(view, "ascending").is_boolean() ? jbool(view, "ascending") : order == "Title" || order == "AlbumTitle";
    std::string sorted = "Popularity";
    for (const auto &[id, text] : orders)
        if (id == order)
            sorted = text;
    out.push_back({.kind = Block::Kind::Buttons, .id = "view", .actions = {
                       {.title = how == "albums" ? "Albums" : "Recordings", .run = {}, .menu = [how, change] {
                            return Entries{{.text = "Albums", .run = change("view", "albums"), .checked = how == "albums"}, {.text = "Recordings", .run = change("view", "recordings"), .checked = how != "albums"}};
                        }},
                       {.title = "By " + sorted, .run = {}, .menu = [orders, order, change, up] {
                            Entries e;
                            for (const auto &[id, text] : orders)
                                e.push_back({.text = text, .run = change("ordering", id), .checked = id == order});
                            e.push_back(line());
                            e.push_back({.text = "Ascending", .run = change("ascending", !up), .checked = up});
                            return e;
                        }},
                       {.title = "Show", .run = {}, .menu = [view, change, how] {
                            Entries e = {{.text = "Only My Library", .run = change("library", !jbool(view, "library")), .checked = jbool(view, "library")},
                                         {.text = "Only Favorites", .run = change("favorites", !jbool(view, "favorites")), .checked = jbool(view, "favorites")}};
                            const bool complete = !jget(view, "complete").is_boolean() || jbool(view, "complete");
                            if (how != "albums")
                                e.push_back({.text = "Only Complete Recordings", .run = change("complete", !complete), .checked = complete});
                            e.push_back(line());
                            const std::string text = jstr(view, "text");
                            e.push_back({.text = "Filter…", .run = [text] { askText("Filter", "Show only:", text, "Filter", [](const std::string &t) { changeView(kWork, "text", base::trimmed(t)); }); }, .checked = !text.empty()});
                            e.push_back({.text = "Focus…", .run = [] { focusDialog(kWork); }, .checked = !asArray(jget(view, "focus")).empty()});
                            return e;
                        }}}});
    if (how == "albums")
    {
        Block all = covers("albums", "All recordings", jget(w, "albums"), "album", Icon::Album, 0);
        all.cell = [](const Json &r) {
            CellText t = cellOf(r);
            t.note = joined({firstOf(r, {"date", "year"}), albumNote(r)});
            return t;
        };
        add(out, std::move(all));
    }
    Block b{.kind = Block::Kind::Tracks, .id = "recordings", .title = "All recordings", .rows = how == "albums" ? Json::array() : asArray(jget(w, "rows")), .rowKind = "performance"};
    b.columns = {{"", 180, [](const Json &r) {
                      std::string who;
                      for (const char *part : {"performedByPeople", "ensembles", "conductedBy", "featuring"})
                          for (const Json &p : asArray(jget(r, part)))
                              if (const std::string n = firstOf(p, {"name", "title"}); !n.empty() && who.find(n) == std::string::npos)
                                  who += (who.empty() ? "" : ", ") + n;
                      return who.empty() ? firstOf(r, {"performers", "title"}) : who;
                  }},
                 {"", 150, field("album")},
                 {"", 110, [](const Json &r) { return firstOf(r, {"performed", "released"}); }},
                 {"", 50, [](const Json &r) { return std::string(jget(r, "complete").is_boolean() && !jbool(r, "complete") ? "partial" : ""); }},
                 {"", 56, [](const Json &r) { return timeOf(r); }, {}, teFlushRight}};
    b.open = [](const Json &r, bool) { call("playRecording", Json{{"index", jget(r, "index")}, {"how", "now"}}); };
    add(out, std::move(b));
    if (jbool(w, "more"))
        out.push_back({.kind = Block::Kind::Buttons, .id = "more", .actions = {{.title = "More Recordings", .run = [] { call("workMore"); }}}});
    else if (jbool(w, "loading"))
        add(out, {.kind = Block::Kind::Text, .id = "loading", .text = plain("Loading…")});
    const Json &others = jget(w, "moreForm");
    const std::string form = jstr(others, "form");
    if (const Json composers = asArray(jget(w, "composers")); !composers.empty()) {
        const Json who = composers.front();
        add(out, covers("others", form.empty() ? "More by " + jstr(who, "name") : "Popular by " + jstr(who, "name") + ": " + form, jget(others, "works"), "work", Icon::Work));
        if (!form.empty() && !asArray(jget(others, "works")).empty())
            out.push_back({.kind = Block::Kind::Buttons, .id = "allofform", .actions = {{.title = "View All", .run = [who, form] { App::get().open("artist", Json{{"key", jstr(who, "key")}, {"form", form}}); }}}});
    }
    return out;
}

// ---- genre, tag

Pages::Blocks Pages::genre()
{
    const Json &g = prop();
    Blocks out;
    const std::string name = jstr(m_args, "name");
    if (jbool(g, "missing"))
        out.push_back({.kind = Block::Kind::Text, .id = "missing", .text = plain("The genre “" + name + "” was not found in your library.")});
    if (jbool(g, "loading") || jstr(g, "name").empty() || jbool(g, "missing"))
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
    add(out, covers("new", "New releases for fans of " + name, dismissable(jget(g, "newReleases"), "GenreNewReleases"), "album"));
    add(out, covers("recommended", "Recommended albums", jget(g, "recommended"), "album"));
    add(out, covers("stations", "Live Radio", jget(g, "stations"), "station", Icon::Radio));
    return out;
}

Pages::Blocks Pages::tag()
{
    const Json &t = prop();
    Blocks out;
    const std::string id = jstr(m_args, "id");
    if (firstOf(t, {"title", "name"}).empty()) {
        if (const std::string state = jstr(t, "state"); state == "notfound" || state == "error" || !jstr(t, "error").empty())
            out.push_back({.kind = Block::Kind::Text, .id = "failed", .text = plain(state == "notfound" ? "This tag was not found in your library." : jstr(t, "error").empty() ? "This tag couldn't be loaded." : jstr(t, "error"))});
        return out;
    }
    Block h{.kind = Block::Kind::Head, .id = "head", .name = firstOf(t, {"title", "name"}), .icon = Icon::Tag};
    if (const Json &some = jget(t, "sampleImages"); some.is_array() && !some.empty() && some[0].is_string())
        h.image = some[0].get<std::string>();
    if (const std::string c = jstr(t, "countsText"); !c.empty())
        h.lines.push_back(plain(c));
    h.actions = playActions("tags", [id](const std::string &how) { call("playTag", Json{{"id", id}, {"how", how}}); });
    Entries all;
    const Json &counts = jget(t, "counts");
    for (const auto &[page, kind, text] : {std::tuple{"artists", "artist", "View All Artists"}, {"albums", "album", "View All Albums"}, {"tracks", "track", "View All Tracks"}, {"composers", "composer", "View All Composers"}, {"works", "work", "View All Compositions"}})
        if (jint(counts, kind) > 0)
            all.push_back({.text = text, .run = [page, tag = firstOf(t, {"oid", "id"}), name = h.name] {
                               const Json view{{"focus", Json::array({Json{{"column", "tags"}, {"id", tag}, {"text", name}, {"exclude", false}}})}, {"favorites", false}, {"filter", ""}};
                               if (std::string_view(page) == "albums")
                                   Backend::get().state.setAlbumsView(view);
                               else
                                   call("browserView", Json{{"page", page}, {"view", view}});
                               App::get().open(std::string_view(page) == "works" ? "compositions" : page);
                           }});
    if (!all.empty())
        h.actions.push_back({.title = "View All", .run = {}, .menu = [all] { return all; }});
    out.push_back(std::move(h));
    std::map<std::string, Json> by;
    for (const Json &r : rowsOf("list:tagItems", 1000)) {
        Json &to = by.try_emplace(jstr(r, "kind"), Json::array()).first->second;
        to.push_back(r);
    }
    size_t found = 0;
    if (!filterText().empty()) {
        for (auto &[kind, rows] : by) {
            Json some = Json::array();
            for (const Json &r : rows)
                if (matches(r, filterText()))
                    some.push_back(r);
            found += some.size();
            rows = std::move(some);
        }
        if (!found)
            out.push_back({.kind = Block::Kind::Text, .id = "nomatch", .text = plain("Nothing in this tag matches “" + filterText() + "”.")});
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
    if (jbool(t, "smart"))
        out.push_back({.kind = Block::Kind::Text, .id = "smart", .text = plain("Roon fills this smart tag from its rules. Play it to hear what it holds right now.")});
    else if (by.empty() && jstr(t, "state") == "ready")
        out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain("This tag is empty. Add albums, tracks or artists to it from their pages.")});
    return out;
}

// ---- search

// While something is typed in the search field: what it could become.
Pages::Blocks Pages::recents()
{
    Blocks out;
    if (const Json &s = Backend::get().prop("searchSuggest"); !jstr(s, "terms").empty()) {
        Block b = tracks("suggestions", "Suggestions", jget(s, "rows"));
        b.rowKind.clear();
        b.columns = {{"", 240, [](const Json &r) { return firstOf(r, {"title", "name"}); }},
                     {"", 160, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
                     {"", 90, [](const Json &r) {
                          static const std::map<std::string, std::string> names = {{"artist", "Artist"}, {"album", "Album"}, {"track", "Track"}, {"work", "Composition"}, {"tag", "Tag"}, {"playlist", "Playlist"}, {"genre", "Genre"}};
                          const auto n = names.find(jstr(r, "suggestKind"));
                          return n == names.end() ? std::string("Search") : n->second;
                      }}};
        b.open = [](const Json &r, bool apart) {
            if (jstr(r, "suggestKind") == "text")
                return App::get().open("search", Json{{"terms", jstr(r, "title")}}, apart);
            call("addRecentSearch", r);
            jstr(r, "suggestKind") == "track" && !jstr(r, "albumKey").empty() ? App::get().open("album", Json{{"key", jstr(r, "albumKey")}}, apart) : openItem(r, jstr(r, "suggestKind"), apart);
        };
        if (b.rows.empty())
            out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain(jbool(s, "loading") ? "Searching…" : "No suggestions. Press Return to search.")});
        add(out, std::move(b));
        if (!jstr(s, "notice").empty())
            out.push_back({.kind = Block::Kind::Text, .id = "notice", .text = plain(jstr(s, "notice"))});
        return out;
    }
    const Json rows = asArray(Backend::get().prop("recentSearches"));
    if (rows.empty())
        return out;
    Block b = tracks("recents", "Recents", rows);
    b.rowKind.clear();
    b.columns = {{"", 240, [](const Json &r) { return firstOf(r, {"title", "name"}); }},
                 {"", 160, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
                 {"", 90, [](const Json &r) { return jstr(r, "label").empty() ? "Search" : jstr(r, "label"); }}};
    b.open = [](const Json &r, bool apart) { jstr(r, "kind") == "query" ? App::get().open("search", Json{{"terms", jstr(r, "title")}}, apart) : openItem(r, "", apart); };
    b.link = {"Clear all", [](bool) { call("clearRecentSearches"); }};
    out.push_back(std::move(b));
    out.push_back({.kind = Block::Kind::Buttons, .id = "forget", .actions = {{.title = "Remove", .run = {}, .menu = [rows] {
                       Entries e;
                       for (const Json &r : rows)
                           e.push_back({.text = firstOf(r, {"title", "name"}), .run = [id = jstr(r, "id")] { call("removeRecentSearch", Json{{"id", id}}); }});
                       return e;
                   }}}});
    return out;
}

Pages::Blocks Pages::search()
{
    const Json &s = prop();
    Blocks out;
    if (jstr(m_args, "terms").empty())
        return recents();
    const bool library = chosen("where", "all") == "library";
    const auto kept = [&](const Json &rows) {
        Json r = Json::array();
        for (const Json &x : asArray(rows))
            if ((!library || !jget(x, "lib").is_boolean() || jbool(x, "lib")) && matches(x, filterText()))
                r.push_back(library && jget(x, "libRow").is_object() ? jget(x, "libRow") : x);   // its copy in the library
        return r;
    };
    if (const Json &top = jget(s, library ? "libTop" : "top"); top.is_object() && !firstOf(top, {"title", "name"}).empty() && matches(top, filterText())) {
        Block b = covers("top", "Top result", Json::array({top}), jstr(top, "kind"));
        out.push_back(std::move(b));
    }
    struct Section {
        const char *field, *title, *kind;
        Icon icon;
    };
    const std::vector<Section> middle = {{"artists", "Artists", "artist", Icon::Artist}, {"albums", "Albums", "album", Icon::Album},          {"tracks", "Tracks", "track", Icon::Track},
                                         {"playlists", "Playlists", "playlist", Icon::Playlist}, {"tags", "Tags", "tag", Icon::Tag}};
    const std::vector<Section> classical = {{"composers", "Composers", "composer", Icon::Composer}, {"works", "Compositions", "work", Icon::Work}}, radio = {{"stations", "Live Radio", "station", Icon::Radio}};
    std::vector<Section> all = jbool(s, "isClassical") ? classical : std::vector<Section>();
    if (jbool(m_args, "radio"))   // looked for from a page of stations
        all.insert(all.begin(), radio.begin(), radio.end());
    all.insert(all.end(), middle.begin(), middle.end());
    if (!jbool(s, "isClassical"))
        all.insert(all.end(), classical.begin(), classical.end());
    all.push_back({"genres", "Genres", "genre", Icon::Genre});
    all.push_back({"labels", "Labels", "label", Icon::Album});
    all.push_back({"nugsVenues", "Shows by Venue", "nugsVenue", Icon::Genre});
    all.push_back({"nugsSongs", "Shows by Song", "nugsSong", Icon::Genre});
    if (!jbool(m_args, "radio"))
        all.insert(all.end(), radio.begin(), radio.end());
    for (const Section &x : all) {
        const Json rows = kept(jget(s, x.field));
        if (std::string_view(x.kind) != "track") {
            Block b = covers(x.field, x.title, rows, x.kind, x.icon);
            if (std::string_view(x.kind) == "playlist")
                b.cell = [](const Json &r) {
                    CellText t = cellOf(r);
                    t.note = serviceOf(r);
                    return t;
                };
            add(out, std::move(b));
            continue;
        }
        const bool more = !chosen("alltracks", "").empty();
        Block b = tracks("tracks", "Tracks", more ? rows : head(rows, 6));
        if (std::any_of(b.rows.begin(), b.rows.end(), [](const Json &r) { return !serviceOf(r).empty(); }))
            b.columns.push_back({"", 46, serviceOf});
        if (rows.size() > 6)
            b.link = {more ? "Show less" : "Show all " + std::to_string(rows.size()), [this, more](bool) {
                          m_chosen["alltracks"] = more ? "" : "1";
                          m_soon.start();
                      }};
        add(out, std::move(b));
    }
    if (out.empty() && !filterText().empty())
        out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain("No results match “" + filterText() + "”.")});
    else if (out.empty() && library && jstr(s, "state") == "done")
        out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain("No search results match “" + jstr(m_args, "terms") + "” in your library.")});
    if (!out.empty() || library)
        out.insert(out.begin(), {.kind = Block::Kind::Buttons, .id = "where", .actions = {choice("where", "all", {{"all", "Everything"}, {"library", "Only My Library"}})}});
    if (const std::string how = jstr(s, "state"); how == "timeout" || how == "error") {
        out.insert(out.begin(), {.kind = Block::Kind::Buttons, .id = "again", .actions = {{"Try Again", [this] { load(); }}}});
        out.insert(out.begin(), {.kind = Block::Kind::Text, .id = "timeout", .text = plain(how == "error" ? "There was a problem with your search." : "Can't connect to Roon Search. Library results only.")});
    }
    // What is opened from here is among the recent searches, too.
    for (Block &b : out)
        if (b.open)
            b.open = [open = b.open, kind = b.rowKind](const Json &row, bool apart) {
                Json r = row;
                if (!kind.empty())
                    r["kind"] = kind;
                call("addRecentSearch", r);
                open(row, apart);
            };
    return out;
}

// ---- home

// Rows that have no page of their own: a list to open or play from.
void rowsDialog(const std::string &title, const Json &rows, const std::string &kind)
{
    const bool songs = kind == "track";
    const ListDialog l = listDialog(title, 460, 280, {{songs ? "Track" : "Album", 190, [](const Json &r) { return firstOf(r, {"title", "name"}); }},
                                                      {"Artist", 130, [](const Json &r) { return firstOf(r, {"artist", "subtitle"}); }},
                                                      {songs ? "Album" : "Released", 110, [songs](const Json &r) { return songs ? firstOf(r, {"album", "albumTitle"}) : firstOf(r, {"date", "year"}); }}}, true);
    l.table->rows.setList(asArray(rows));
    l.filter->changed = [l] { l.table->rows.filter(l.filter->text()); };
    l.note->set(count(int(rows.size()), songs ? "track" : "album", songs ? "tracks" : "albums"));
    const auto play = [l, kind](const char *how) {
        if (const Json r = chosenRow(l.table); !r.empty())
            act(kind, {jstr(r, "oid")}, how);
        return false;
    };
    const auto open = [l, kind, songs] {
        const Json r = chosenRow(l.table);
        if (r.empty())
            return false;
        songs ? App::get().open("album", Json{{"key", jstr(r, "albumKey")}}) : openItem(r, kind, false);
        return true;
    };
    l.table->open = [open, dialog = l.dialog](int, bool) {
        if (open())
            App::get().close(dialog);
    };
    l.dialog->button("Done", {});
    l.dialog->sideButton("Play Now", [play] { return play("now"); });
    l.dialog->needs(l.table);
    l.dialog->sideButton(songs ? "Open Album" : "Open", open);
    l.dialog->needs(l.table);
    l.dialog->layout();
}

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
        counts.back().run = [](bool apart) {   // the number is of classical ones
            call("setSetting", Json{{"key", "composersClassicalOnly"}, {"value", true}});
            App::get().open("composers", Json::object(), apart);
        };
        counted("tracks", "track", "tracks", "tracks");
    }
    const std::string hello = jstr(h, "greeting");
    add(out, {.kind = Block::Kind::Text, .id = "library", .title = hello.empty() ? "My Library" : hello, .text = std::move(counts)});
    if (jget(st, "albums").is_number() && !jint(st, "albums") && !jint(st, "tracks")) {
        struct Start {
            const char *title, *text, *button;
            std::function<void()> run;
        };
        const Start starts[] = {{"Your files", "Roon will monitor folders for new music. Your files are left in the folder and won’t be copied or modified in any way.", "Storage…", [] { preferences("Storage"); }},
                                {"Add some music", "To start building your library, add albums from TIDAL or Qobuz to it, or your local music.", "Services…", [] { preferences("Services"); }},
                                {"Play some music", "As you listen to music, your Roon Server learns what you love and makes recommendations just for you. They will appear here.", "Search", [] { App::get().open("search", Json::object(), false); }}};
        out.push_back({.kind = Block::Kind::Text, .id = "empty", .text = plain("You need to add music to start experiencing Loom Legacy!")});
        for (const Start &s : starts) {
            out.push_back({.kind = Block::Kind::Text, .id = s.title, .title = s.title, .text = plain(s.text)});
            out.push_back({.kind = Block::Kind::Buttons, .id = s.button, .actions = {{.title = s.button, .run = s.run}}});
        }
    }
    out.push_back({.kind = Block::Kind::Buttons, .id = "discover", .actions = {{.title = "Discover", .run = [] { App::get().open("discover", Json::object(), false); }}}});
    for (const auto &[id, method, title] : {std::tuple{"qobuz", "GetAllEditorPickPlaylists", "Qobuz Playlists"}, {"tidal", "GetRecommendedPlaylists", "TIDAL Playlists"}})
        for (const Json &s : asArray(b.prop("services")))
            if (jstr(s, "id") == id) {
                shelf(id, method, 30);
                add(out, covers(id, title, rowsOf("shelf:" + std::string(id) + "/" + method, 30), "playlist", Icon::Playlist));
            }
    if (const Json &on = jget(b.prop("continueListening"), "session"); on.is_object() && !on.empty()) {
        std::string image = jstr(on, "image");
        for (const Json &p : asArray(jget(on, "portraits")))
            if (!jstr(p, "image").empty()) {
                image = jstr(p, "image");
                break;
            }
        Block c{.kind = Block::Kind::Head, .id = "continue", .image = image, .name = "Continue Listening", .icon = jbool(on, "radio") ? Icon::Radio : Icon::Album, .side = 80};
        c.lines.push_back(plain(jstr(on, "text")));
        c.lines.push_back(plain(joined({jstr(on, "countText"), (jbool(on, "arc") ? "from Roon ARC on " : "from ") + jstr(on, "zoneName")})));
        c.actions = {{"Continue", [] { call("continueListeningPlay"); }}, {"Dismiss", [] { call("continueListeningDismiss"); }}};
        out.push_back(std::move(c));
    }
    const Json &recents = jget(h, "recents");
    const std::string tab = chosen("recents", "played");
    if (Block r = covers("recents", "Recent activity", jget(recents, tab.c_str()), ""); !asArray(jget(recents, "played")).empty() || !asArray(jget(recents, "added")).empty()) {
        if (r.rows.empty())
            r = {.kind = Block::Kind::Text, .id = "recents", .title = r.title, .text = plain(tab == "played" ? "Nothing has been played yet." : "Nothing has been added yet.")};
        r.actions = {choice("recents", "played", {{"played", "Played"}, {"added", "Added"}})};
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
        l.wholePage = true;
        l.link = {"View all", [](bool apart) { App::get().open("listenlater", Json::object(), apart); }};
        if (l.rows.empty() && m_rows["list:listenlater"] && !m_rows["list:listenlater"]->loading())
            l = {.kind = Block::Kind::Text, .id = "later", .title = "Listen Later", .text = plain(rowsOf("list:listenlater", 1).empty() ? "Your musical to do list. Add albums, artists and tracks to it from their menus." : "You're all caught up.")};
        add(out, std::move(l));
    }
    int n = 0;
    for (const Json &p : asArray(jget(h, "dailyPicksBoxes"))) {
        const Json &some = jget(p, "displayAlbums"), &performers = jget(p, "performers"), &album = jget(p, "seedAlbum");
        const bool persons = jstr(p, "itemType") == "performer" || (asArray(some).empty() && asArray(jget(p, "albums")).empty());
        const std::string seed = album.is_object() ? jstr(album, "title") : jstr(jget(p, "seedPerformer"), "name");
        // Roon's reason, or the line of a new release; and the day the box is for.
        const std::string reason = jstr(p, "reason"), line = jstr(p, "releaseLine"), day = dayText(jstr(p, "date"));
        const std::string why = !line.empty() ? line : seed.empty() ? "" : (reason == "recent" ? "because you recently played " : reason == "added" || reason == "library" ? "because you added " : "because you played ") + seed;
        Block box = covers("picks" + std::to_string(n++), "Daily Picks" + (day.empty() ? "" : " for " + day) + (why.empty() ? "" : ", " + why), persons ? performers : asArray(some).empty() ? jget(p, "albums") : some, persons ? "artist" : "album", persons ? Icon::Artist : Icon::Album);
        if (const Json all = asArray(jget(p, "albums")); !all.empty()) {
            box.wholePage = true;
            box.link = {"View all " + std::to_string(all.size()), [all](bool) { rowsDialog("Your Daily Picks", all, "album"); }};
        }
        add(out, std::move(box));
    }
    const std::string kind = chosen("releases", "newAlbums");
    if (!asArray(jget(h, "newAlbums")).empty() || !asArray(jget(h, "newSingles")).empty()) {
        Json rows = asArray(jget(h, kind.c_str()));
        if (chosen("releasesby", "relevance") == "newest")
            std::stable_sort(rows.begin(), rows.end(), [](const Json &a, const Json &b) { return jstr(a, "date") > jstr(b, "date"); });
        for (Json &row : rows)
            row["_dismiss"] = "NewReleasesForYou";
        Block r = covers("new", "New releases for you", rows, "album");
        if (rows.empty())
            r = {.kind = Block::Kind::Text, .id = "new", .title = r.title, .text = plain(kind == "newAlbums" ? "No newly released albums for you. Try switching to Singles." : "No newly released singles for you. Try switching to Albums.")};
        r.actions = {choice("releases", "newAlbums", {{"newAlbums", "Albums"}, {"newSingles", "Singles"}}), choice("releasesby", "relevance", {{"relevance", "Sort by Relevance"}, {"newest", "Sort by Newest"}})};
        out.push_back(std::move(r));
        Rich said;
        for (const Json &row : rows)
            if (const std::string review = jstr(row, "review"); !review.empty()) {
                said.push_back({(said.empty() ? "" : "\n\n")});
                said.push_back({joined({jstr(row, "title"), firstOf(row, {"artist", "subtitle"})}), [row](bool apart) { openItem(row, "album", apart); }});
                said.push_back({"\n" + review});
            }
        if (!said.empty())
            out.push_back({.kind = Block::Kind::Text, .id = "newreviews", .title = "Reviews of new releases", .closed = true, .text = std::move(said), .show = 8});
    }
    add(out, covers("mixes", "Your Daily Mixes", jget(h, "mixes"), "mix", Icon::Playlist));
    add(out, covers("roon", "Playlists by Roon", jget(h, "roonPlaylists"), "playlist", Icon::Playlist));
    if (const Json &l = jget(h, "listening"); l.is_object() && jint(l, "total")) {
        std::vector<std::pair<std::string, Rich>> f = {{"Last 4 weeks", plain(hours(jint(l, "total")))}};
        const Json weeks = asArray(jget(l, "weeks"));   // oldest first
        static const char *const names[] = {"This week", "Last week", "Two weeks ago", "Older"};
        for (size_t i = 0; i < weeks.size(); ++i)
            f.emplace_back(names[std::min<size_t>(weeks.size() - 1 - i, 3)], plain(hours(jint(weeks[i], "minutes"))));
        int day = 0;
        for (size_t w = 0; w < asArray(jget(l, "weeks")).size(); ++w) {
            const Json days = asArray(jget(jget(l, "weeks")[w], "days"));
            Rich &line = f[w + 1].second;
            if (!days.empty() && jint(jget(l, "weeks")[w], "minutes")) {
                line[0].run = [day, n = int(days.size())](bool) { listeningDialog(day, day + n - 1); };
                // Its days with music, from Monday on.
                static const char *const names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
                bool any = false;
                for (size_t i = 0; i < days.size() && i < 7; ++i)
                    if (const int m = days[i].is_number() ? days[i].get<int>() : jint(days[i], "minutes"); m > 0) {
                        line.push_back({any ? ", " : ":  "});
                        line.push_back({std::string(names[i]) + " " + hours(m), [at = day + int(i)](bool) { listeningDialog(at, at); }});
                        any = true;
                    }
            }
            day += int(days.size());
        }
        if (day)
            f[0].second[0].run = [day](bool) { listeningDialog(0, day - 1); };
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
            Rich line = plain(hours(jint(x, "minutes")));
            if (!jbool(x, "isOther"))
                line.push_back({"  Open", [name](bool apart) { App::get().open("genre", Json{{"name", name}}, apart); }});
            g.emplace_back(name, std::move(line));
        }
        Block kinds = facts("topgenres", "Genres", std::move(g));
        kinds.link = {"View all", [](bool) { mostPlayedDialog("genres", "Your Top Genres"); }};
        add(out, std::move(kinds));
        const auto withTime = [](const Json &r) {
            CellText t = cellOf(r);
            t.subtitle = hours(jint(r, "minutes"));
            return t;
        };
        Block who = covers("topartists", "Your top artists", jget(s7, "artists"), "artist", Icon::Artist), what = covers("topalbums", "Your top releases", jget(s7, "albums"), "album");
        who.cell = withTime;
        what.cell = [](const Json &r) {
            CellText t = cellOf(r);
            t.note = joined({hours(jint(r, "minutes")), jstr(r, "formatLine"), jbool(r, "inLibrary") ? "In library" : ""});
            return t;
        };
        who.wholePage = what.wholePage = true;
        who.link = {"View all", [](bool) { mostPlayedDialog("artists", "Your Top Artists"); }};
        what.link = {"View all", [](bool) { mostPlayedDialog("albums", "Your Top Releases"); }};
        add(out, std::move(who));
        add(out, std::move(what));
    }
    if (const Json &r = jget(h, "radio"); r.is_object()) {
        const bool some = !asArray(jget(r, "recent")).empty(), local = !asArray(jget(r, "local")).empty(), recent = some && chosen("stations", "recent") == "recent";
        const std::string heading = jstr(r, recent ? "recentHeading" : "localHeading");
        Block b = covers("radio", heading.empty() ? recent ? "Recently played stations" : "Popular local stations" : heading, jget(r, recent ? "recent" : "local"), "station", Icon::Radio);
        if (some && local)
            b.actions = {choice("stations", "recent", {{"recent", "Recent Stations"}, {"local", "Popular Local Stations"}})};
        add(out, std::move(b));
    }
    add(out, covers("artists", "Your recent artists", jget(h, "recentArtists"), "artist", Icon::Artist));
    add(out, covers("genres", "Genres for you", jget(h, "genresForYou"), "genre", Icon::Genre));
    add(out, covers("forartists", "Recommended artists", jget(h, "recommendedArtists"), "artist", Icon::Artist));
    n = 0;
    for (const Json &f : asArray(jget(h, "featured"))) {
        const std::string label = jstr(f, "label");
        Block x = covers("featured" + std::to_string(n++), joined({label.empty() ? "Featured" : label, jstr(f, "title")}, ": "), jget(f, "people"), "artist", Icon::Artist);
        if (const Json &oids = jget(f, "tracks"); oids.is_array() && !oids.empty())
            x.actions.push_back({.title = "Play Tracks", .run = [oids] { call("playSelection", Json{{"kind", "track"}, {"oids", oids}, {"how", "now"}}); }});
        if (const Json &rows = jget(f, "trackRows"); rows.is_array() && !rows.empty())
            x.actions.push_back({.title = "View All Tracks…", .run = [rows, title = joined({label, jstr(f, "title")}, ": ")] { rowsDialog(title.empty() ? "Tracks" : title, rows, "track"); }});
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
                           {"decades", "Decades", "album"}, {"styleDecades", "Genres of a Decade", "album"}, {"labelDecades", "Labels of a Decade", "album"}, {"hotTracks", "Hot Track", "track"}, {"trackCollaborations", "Featured Collaboration", "track"}, {"labels", "Labels", "album"}, {"styles", "Genre", "album"}}) {
        const Json &rows = jget(jget(d, "shelves"), s.key);
        Block b = std::string_view(s.kind) == "track" ? tracks(s.key, s.title, rows) : covers(s.key, s.title, rows, s.kind, std::string_view(s.kind) == "artist" ? Icon::Artist : std::string_view(s.kind) == "work" ? Icon::Work : Icon::Album);
        if (b.kind == Block::Kind::Covers)
            b.cell = [heading = std::string(s.title)](const Json &r) {
                CellText t = cellOf(r);
                if (const std::string c = jstr(r, "caption"); !c.empty() && c != heading)
                    t.subtitle = c;
                const std::string style = jstr(r, "genre"), label = jstr(r, "label"), years = jint(r, "decade") ? std::to_string(jint(r, "decade")) + "s" : "";
                if (heading == "Genre" || heading.ends_with(" of a Decade"))
                    t.subtitle = joined({style.empty() ? label : style, years}, ", ");
                return t;
            };
        // A genre's box opens the genre, a decade's what it has of it.
        if (std::string_view(s.key) == "styles" || std::string_view(s.key) == "styleDecades")
            b.open = [](const Json &r, bool apart) { jstr(r, "genre").empty() ? openItem(r, "album", apart) : App::get().open("genre", Json{{"name", jstr(r, "genre")}}, apart); };
        else if (std::string_view(s.key) == "decades")
            b.open = [rows](const Json &r, bool apart) {
                Json same = Json::array();
                for (const Json &x : rows)
                    if (jint(x, "decade") == jint(r, "decade"))
                        same.push_back(x);
                same.size() < 2 ? openItem(r, "album", apart) : rowsDialog(std::to_string(jint(r, "decade")) + "s", same, "album");
            };
        else if (std::string_view(s.kind) == "track")
            b.open = [](const Json &r, bool apart) { App::get().open("album", Json{{"key", jstr(r, "albumKey")}, {"track", firstOf(r, {"trackKey", "key"})}}, apart); };
        add(out, std::move(b));
    }
    if (out.empty()) {
        out.push_back({.kind = Block::Kind::Text, .id = "nothing", .text = plain("There isn’t enough music in your library.")});
        out.push_back({.kind = Block::Kind::Buttons, .id = "add", .actions = {{.title = "Add Music…", .run = [] { preferences("Storage"); }}}});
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
        add(out, {.kind = Block::Kind::Text, .id = "none", .text = plain("Loom Legacy has no page for this service.")});
        return out;
    }
    std::vector<std::pair<std::string, std::string>> names;
    for (const Tab &t : tabs)
        names.emplace_back(t.id, t.title);
    const std::string now = chosen("tab", tabs[0].id);
    out.push_back({.kind = Block::Kind::Buttons, .id = "tabs", .actions = {choice("tab", tabs[0].id, std::move(names)), {"Settings…", [] { preferences("Services"); }}}});
    // Qobuz: only these genres, on every tab with its own choices.
    const bool byGenre = id == "qobuz" && now != "my";
    const std::string styles = byGenre ? chosen("genres", "") : "";
    if (byGenre) {
        shelf(id, "GetGenres", 0);
        const std::vector<std::string> on = base::split(styles, ',');
        std::vector<std::pair<std::string, std::string>> all;
        std::string text;
        int n = 0;
        for (const Json &g : rowsOf("shelf:qobuz/GetGenres", 100)) {
            all.emplace_back(firstOf(g, {"key", "id"}), firstOf(g, {"title", "name"}));
            if (std::find(on.begin(), on.end(), all.back().first) != on.end() && ++n <= 3)
                text += (text.empty() ? "" : ", ") + all.back().second;
        }
        if (n > 3)
            text += " +" + std::to_string(n - 3);
        if (!all.empty())
            out.back().actions.push_back({.title = "Genres: " + (text.empty() ? "All" : text), .run = {}, .menu = [this, all, styles, on] {
                                              Entries e = {{.text = "All Genres", .run = [this] { choose("genres", ""); }, .checked = styles.empty()}, line()};
                                              for (const auto &[key, name] : all) {
                                                  const bool set = std::find(on.begin(), on.end(), key) != on.end();
                                                  e.push_back({.text = name, .run = [this, on, key, set] {
                                                                   std::string next;
                                                                   for (const std::string &x : on)
                                                                       if (!x.empty() && x != key)
                                                                           next += (next.empty() ? "" : ",") + x;
                                                                   if (!set)
                                                                       next += (next.empty() ? "" : ",") + key;
                                                                   choose("genres", next);
                                                               }, .checked = set});
                                              }
                                              return e;
                                          }});
    }
    for (const Json &l : asArray(Backend::get().prop("serviceLogins")))
        if (jstr(l, "id") == id) {
            const std::string how = jstr(l, "status"), name = jstr(l, "name");
            if (how == "InvalidSubscription")
                out.push_back({.kind = Block::Kind::Text, .id = "account", .text = plain("Upgrade your " + name + " account.")});
            else if (!jbool(l, "signedIn") && how != "AttemptingLogin")
                out.push_back({.kind = Block::Kind::Text, .id = "account", .text = plain("You aren't currently signed into " + name + ".")});
        }
    bool waits = false, some = false, broken = false;
    const Json &status = Backend::get().prop("modelStatus");
    for (const Tab &t : tabs)
        if (now == t.id)
            for (const Shelf &s : t.shelves) {
                const std::string key = id + "/" + s.method + (styles.empty() ? "" : "/" + styles), model = "shelf:" + key, kind = s.kind;
                const Json more = styles.empty() ? Json::object() : Json{{"path", styles}};
                shelf(id, s.method, 12, more);
                const Json rows = rowsOf(model, 12);
                if (jbool(jget(status, model.c_str()), "failed")) {
                    add(out, {.kind = Block::Kind::Text, .id = s.method, .title = s.title, .text = plain(jstr(jget(status, model.c_str()), "text").empty() ? "Error loading content" : jstr(jget(status, model.c_str()), "text"))});
                    broken = true;
                } else if (!rows.empty()) {
                    some = true;
                    Block b = kind == "track" ? tracks(s.method, s.title, rows) : covers(s.method, s.title, rows, kind, iconOf(kind));
                    if (kind != "track" && kind != "album" && kind != "artist" && kind != "playlist" && kind != "mix")
                        b.open = [id, kind](const Json &r, bool apart) { openOfService(id, r, kind, apart); };
                    if (rows.size() > 3) {
                        b.wholePage = true;
                        b.link = {"View all", [a = Json{{"service", id}, {"method", s.method}, {"key", key}, {"kind", kind}, {"title", s.title}, {"more", more}}](bool apart) { App::get().open("all", a, apart); }};
                    }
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
    if (broken)
        out.push_back({.kind = Block::Kind::Buttons, .id = "again", .actions = {{"Try Again", [this] { load(); }}}});
    return out;
}

// "Local stations radius", in the unit of this Mac.
std::vector<std::pair<std::string, std::string>> distances()
{
    const Intl0Hndl h = Intl0Hndl(GetIntlResource(0));
    const bool metric = !h || (*h)->metricSys;
    std::vector<std::pair<std::string, std::string>> out;
    for (const char *r : {"25", "50", "100", "250", "500"})
        out.emplace_back(r, std::string(r) + (metric ? " kilometer radius" : " mile radius"));
    return out;
}

// Station rows as sorted by "popularity" (how they come), "frequency" (as well: the Core has them by dial then) or "name".
Json stationRows(Json rows, const std::string &by, bool flipped, const std::string &words)
{
    Json out = Json::array();
    for (Json &r : rows)
        if (matches(r, words))
            out.push_back(std::move(r));
    if (by == "name")
        std::stable_sort(out.begin(), out.end(), [](const Json &a, const Json &b) { return base::toLowerAscii(firstOf(a, {"title", "name"})) < base::toLowerAscii(firstOf(b, {"title", "name"})); });
    if (flipped)
        std::reverse(out.begin(), out.end());
    return out;
}

// A list of the Core's, asked for again when what it depends on is another.
void Pages::list(const std::string &name, Json args)
{
    const std::string key = "list " + name + " ", now = key + args.dump();
    if (m_asked.contains(now))
        return;
    std::erase_if(m_asked, [&](const std::string &a) { return a.starts_with(key); });
    m_asked.insert(now);
    args["name"] = name;
    call("loadList", args);
}

// Around here, and in which languages.
Pages::Blocks Pages::radio()
{
    Blocks out;
    std::vector<std::string> tongues;   // the chosen ones
    for (const std::string all = chosen("languages", ""); std::string_view one : std::views::split(all, '\n') | std::views::transform([](auto part) { return std::string_view(part); }))
        if (!one.empty())
            tongues.emplace_back(one);
    const std::string radius = chosen("radius", "100"), local = chosen("localsort", "frequency"), popular = chosen("popularsort", "popularity"), words = filterText();
    Json speaking = Json::object();
    if (!tongues.empty())
        speaking["languages"] = tongues;
    Json around = speaking;
    around["radius"] = std::atoi(radius.c_str());
    around["ordering"] = local == "popularity" ? "popular" : "location";
    list("recentradio", Json::object());
    list("localradio", around);
    list("liveradio", speaking);
    list("radiocategories", speaking);
    if (const std::string asked = "languages " + radius + local; m_asked.insert(asked).second)
        call("liveRadioLanguages", Json{{"radius", around["radius"]}, {"ordering", around["ordering"]}});

    const Json &status = Backend::get().prop("modelStatus");
    for (const char *model : {"list:liveradio", "list:localradio", "list:radiocategories"})
        if (jbool(jget(status, model), "network")) {
            out.push_back({.kind = Block::Kind::Text, .id = "failed", .text = plain("Network error: Please check your internet connection.")});
            out.push_back({.kind = Block::Kind::Buttons, .id = "again", .actions = {{"Try Again", [this] { load(); }}}});
            return out;
        }
    std::string spoken;
    for (const std::string &t : tongues)
        spoken += (spoken.empty() ? "" : ", ") + t;
    Action languages{.title = spoken.empty() ? "All Languages" : spoken, .run = {}, .menu = [this, tongues] {
                         Entries e = {{.text = "All Languages", .run = [this] { choose("languages", ""); }, .checked = tongues.empty()}, line()};
                         for (const Json &l : asArray(jget(Backend::get().prop("liveRadio"), "languages"))) {
                             const std::string name = l.is_string() ? l.get<std::string>() : firstOf(l, {"language", "name", "title"});
                             if (name.empty())
                                 continue;
                             const bool on = std::find(tongues.begin(), tongues.end(), name) != tongues.end();
                             e.push_back({.text = name, .run = [this, tongues, name, on] {
                                              std::string all = on ? "" : name;
                                              for (const std::string &t : tongues)
                                                  if (t != name)
                                                      all += (all.empty() ? "" : "\n") + t;
                                              choose("languages", all);
                                          }, .checked = on});
                         }
                         return e;
                     }};
    out.push_back({.kind = Block::Kind::Buttons, .id = "bar", .actions = {{"Add Station…", [] { addStation(); }}, std::move(languages)}});
    const auto way = [this](const char *what) { return choice(what, "", {{"", "Ascending"}, {"1", "Descending"}}); };
    const size_t before = out.size();
    add(out, covers("recent", "Recently played", stationRows(rowsOf("list:recentradio", 30), "", false, words), "station", Icon::Radio));
    Block near = covers("local", "Local stations", stationRows(rowsOf("list:localradio", 200), local, !chosen("localflip", "").empty(), words), "station", Icon::Radio, 2);
    const bool some = !near.rows.empty();
    add(out, std::move(near));
    if (some || (words.empty() && known("list:localradio"))) {
        if (!some)
            out.push_back({.kind = Block::Kind::Text, .id = "local", .title = "Local stations", .text = plain("No stations here.")});
        out.back().actions = {choice("localsort", "frequency", {{"frequency", "By Frequency"}, {"name", "By Name"}, {"popularity", "Popular Everywhere"}}), way("localflip"), choice("radius", "100", distances())};
        out.back().actions[2].enabled = local != "popularity";
    }
    Json kinds = Json::array();
    for (const Json &c : rowsOf("list:radiocategories", 60))
        if (matches(c, words))
            kinds.push_back(c);
    Block b = covers("categories", "Categories", kinds, "", Icon::Radio);
    b.open = [](const Json &r, bool apart) { App::get().open("stations", Json{{"category", jstr(r, "key")}, {"title", firstOf(r, {"title", "name"})}}, apart); };
    add(out, std::move(b));
    Block known = covers("popular", "Popular stations", stationRows(rowsOf("list:liveradio", 100), popular, !chosen("popularflip", "").empty(), words), "station", Icon::Radio);
    if (!known.rows.empty()) {
        known.actions = {choice("popularsort", "popularity", {{"popularity", "By Popularity"}, {"name", "By Name"}}), way("popularflip")};
        out.push_back(std::move(known));
    }
    if (std::none_of(out.begin() + long(before), out.end(), [](const Block &x) { return x.kind == Block::Kind::Covers; }) && (!words.empty() || !tongues.empty()))
        out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain(words.empty() ? "No stations match the current focus." : "No stations match “" + words + "”.")});
    return out;
}

// What is behind a genre, a mood or a year of a service.
Pages::Blocks Pages::shelves()
{
    const std::string id = jstr(m_args, "service"), kind = jstr(m_args, "kind"), name = jstr(m_args, "name"), path = jstr(m_args, "path");
    Blocks out;
    const auto one = [&](const char *method, const char *title, const char *of, const Json &more, const std::string &end) {
        shelf(id, method, 24, more);
        const std::string shelfKey = id + "/" + method + (end.empty() ? "" : "/" + end);
        const Json rows = rowsOf("shelf:" + shelfKey, 24);
        Block b = std::string_view(of) == "track" ? tracks(method, title, rows) : covers(method, title, rows, of, iconOf(of), 2);
        if (rows.size() > 3) {
            b.wholePage = true;
            b.link = {"View all", [a = Json{{"service", id}, {"method", method}, {"key", shelfKey}, {"kind", of}, {"title", title}, {"more", more}}](bool apart) { App::get().open("all", a, apart); }};
        }
        add(out, std::move(b));
    };
    {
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
    const Json &c = prop();
    Blocks out;
    const std::string key = jstr(m_args, "category"), about = jstr(c, "description");
    if (jbool(c, "failed")) {
        add(out, {.kind = Block::Kind::Text, .id = "failed", .text = plain(jstr(c, "status").empty() ? "Error loading content" : jstr(c, "status"))});
        return out;
    }
    if (!about.empty())
        add(out, {.kind = Block::Kind::Text, .id = "about", .text = plain(about), .show = 6});
    const std::string words = filterText();
    const auto stationsOf = [&](const char *model, const char *id, const char *title, const char *otherwise, std::vector<std::pair<std::string, std::string>> ways, int lines) {
        const std::string sort = std::string(id) + "sort", flip = std::string(id) + "flip", by = chosen(sort, otherwise);
        list(model, Json{{"category", key}, {"ordering", by == "frequency" ? "location" : "popular"}});
        Block b = covers(id, title, stationRows(rowsOf(std::string("list:") + model, 200), by, !chosen(flip, "").empty(), words), "station", Icon::Radio, lines);
        if (b.rows.empty())
            return;
        b.actions = {choice(sort, otherwise, std::move(ways)), choice(flip, "", {{"", "Ascending"}, {"1", "Descending"}})};
        out.push_back(std::move(b));
    };
    stationsOf("radiocategorylocal", "local", "Local stations", "frequency", {{"frequency", "By Frequency"}, {"name", "By Name"}, {"popularity", "By Popularity"}}, 1);
    list("radiocategorychildren", Json{{"category", key}});
    Json children = Json::array();
    for (const Json &c : rowsOf("list:radiocategorychildren", 200))
        if (matches(c, words))
            children.push_back(c);
    Block b = covers("children", jbool(c, "locations") ? "Locations" : "Categories", children, "", Icon::Radio, 0);
    b.open = [](const Json &r, bool apart) { App::get().open("stations", Json{{"category", jstr(r, "key")}, {"title", firstOf(r, {"title", "name"})}}, apart); };
    add(out, std::move(b));
    stationsOf("radiocategorystations", "popular", "Stations", "popularity", {{"popularity", "By Popularity"}, {"name", "By Name"}}, 0);
    if (!words.empty() && std::none_of(out.begin(), out.end(), [](const Block &x) { return x.kind == Block::Kind::Covers; }))
        out.push_back({.kind = Block::Kind::Text, .id = "none", .text = plain("No stations match “" + words + "”.")});
    return out;
}

Pages::Blocks Pages::station()
{
    const Json &s = prop();
    Blocks out;
    if (jbool(s, "failed")) {
        out.push_back({.kind = Block::Kind::Text, .id = "failed", .title = jstr(jget(s, "error"), "title"), .text = plain(jstr(jget(s, "error"), "text"))});
        return out;
    }
    if (jbool(s, "loading") || jstr(s, "name").empty())
        return out;
    const std::string oid = jstr(s, "oid");
    Block h{.kind = Block::Kind::Head, .id = "head", .image = jstr(s, "image"), .name = jstr(s, "name"), .kindLine = joined({jbool(s, "explicit") ? "Explicit" : "", jbool(s, "adFree") ? "Ad-free" : ""}), .icon = Icon::Radio};
    h.lines.push_back(plain(joined({jstr(s, "frequencyBand"), jstr(s, "location")})));
    Rich in;
    for (const Json &c : asArray(jget(s, "categories"))) {
        if (!in.empty())
            in.push_back({", "});
        in.push_back({jstr(c, "title"), [key = jstr(c, "key"), title = jstr(c, "title")](bool apart) { App::get().open("stations", Json{{"category", key}, {"title", title}}, apart); }});
    }
    h.lines.push_back(std::move(in));
    const Json streams = asArray(jget(s, "streams"));
    std::string best;
    for (const Json &x : streams)
        if (jget(x, "available") != Json(false) && (best.empty() || jbool(x, "default")))
            best = jstr(x, "oid");
    h.actions.push_back({"Play", [best] { call("radioStreamPlay", Json{{"oid", best}}); }, !best.empty()});
    if (!jbool(s, "inLibrary"))
        h.actions.push_back({"Add to Library", [oid] { call("stationLibrary", Json{{"oid", oid}, {"add", true}}); }});
    else
        h.actions.push_back({"Remove from Library", [oid] { call("stationLibrary", Json{{"oid", oid}, {"add", false}}); }});
    if (jbool(s, "editable"))
        h.actions.push_back({"Edit…", [key = jstr(s, "key")] { editItems("station", {}, Json{{"stationKey", key}}); }});
    h.actions.push_back({"Copy Name", [name = h.name] { copyText(name); }});
    out.push_back(std::move(h));
    if (const std::string d = jstr(s, "description"); !d.empty())
        out.push_back({.kind = Block::Kind::Text, .id = "about", .title = "Description", .text = plain(d), .show = 6});
    std::string words;
    for (const Json &k : asArray(jget(s, "keywords")))
        if (k.is_string())
            words += (words.empty() ? "" : ", ") + k.get<std::string>();
    std::vector<std::pair<std::string, Rich>> f;
    if (const std::string url = jstr(s, "website"); !url.empty())
        f.push_back({"Website", {{url, [url](bool) { openInBrowser(url); }}}});
    f.push_back({"Keywords", plain(words)});
    add(out, facts("facts", "Details", std::move(f)));
    std::vector<std::pair<std::string, Rich>> list;
    for (const Json &x : streams) {
        const std::string id = jstr(x, "oid");
        Rich line = {{jstr(x, "url")}};
        if (jget(x, "available") == Json(false)) {
            line.push_back({"\n" + (jstr(x, "unavailableText").empty() ? "This stream is unavailable in your country." : jstr(x, "unavailableText"))});
        } else {
            line.push_back({"\n"});
            line.push_back({"Play", [id](bool) { call("radioStreamPlay", Json{{"oid", id}}); }});
            line.push_back({",  "});
            line.push_back(jbool(x, "default") ? Span{"default stream"} : Span{"make default", [id](bool) { call("radioStreamDefault", Json{{"oid", id}}); }});
        }
        list.push_back({jstr(x, "format"), std::move(line)});
    }
    add(out, facts("streams", "Streams", std::move(list)));
    return out;
}

} // namespace loom::macos9
