#include "Search.h"

#include "AlbumPage.h"
#include "Rows.h"

#include "base/Strings.h"
#include "base/Unicode.h"

#include <format>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

namespace {
std::string idOf(const Json &ref)
{
    for (const char *k : {"albumId", "trackId", "artistId", "compositionId"})
        if (const std::string id = jstr(ref, k); !id.empty())
            return id;
    return {};
}

// What the results' rows say more than the other pages' ones.
void complete(Json &row, bool library)
{
    const std::string kind = jstr(row, "kind"), service = jstr(row, "service");
    if (jstr(row, "title").empty())
        row["title"] = jget(row, "name");
    if (kind == "album")
        row["subtitle"] = jget(row, "artist");
    row["lib"] = library;
    row["sources"] = Json::array({library || service.empty() ? std::string("library") : service});
}

const char *labelOf(const std::string &kind)
{
    return kind == "artist" ? "Artist" : kind == "composer" ? "Composer" : kind == "album" ? "Album" : kind == "track" ? "Track" : kind == "work" ? "Composition" : "Playlist";
}

Json tagRow(const Json &t) { return {{"kind", "tag"}, {"key", jget(t, "tagId")}, {"oid", jget(t, "tagId")}, {"title", jstr(t, "name")}, {"lib", true}}; }

Json genreRow(const Json &g)
{
    return {{"kind", "genre"}, {"key", jstr(g, "name")}, {"oid", jstr(g, "name")}, {"title", textOr(g, "localizedName", jstr(g, "name"))}, {"image", imageKey(jget(g, "imageUri"))}, {"lib", true}};
}
} // namespace

Search::Search(LoomApi &api, Library &library, Markers &markers) : m_api(api), m_markers(markers)
{
    library.outdated.connect(m_life, [this] {
        if (!m_terms.empty())
            search(std::string(m_terms), [](bool, const Json &) {});
    });
    api.on("search", [this](const Json &a, Reply reply) { search(trimmed(jstr(a, "terms")), std::move(reply)); });
    api.on("searchSuggest", [this](const Json &a, Reply reply) { suggest(trimmed(jstr(a, "terms")), std::move(reply)); });
    api.on("searchSuggestClear", [this](const Json &, Reply reply) { suggest({}, std::move(reply)); });
    markers.changed.connect(m_life, [this] {
        if (m_state == "done")
            render();
    });

    api.on("loadRecentSearches", [](const Json &, Reply reply) { reply(true, Json::object()); });   // always there
    api.on("addRecentSearch", [this](const Json &a, Reply reply) {
        const std::string kind = jstr(a, "kind");
        if (kind == "query") {
            const std::string text = trimmed(jstr(a, "title"));
            return text.empty() ? reply(false, "no text") : m_api.native("addSearchRecent", {{"text", text}}, std::move(reply));
        }
        const std::string type = kind == "work" ? "composition" : kind == "composer" ? "artist" : kind, id = textOr(a, "oid", jstr(a, "key"));
        if (static const std::set<std::string> types = {"album", "artist", "track", "composition", "playlist"}; !types.contains(type) || id.empty())
            return reply(true, Json::object());   // ARC keeps no recents of the others
        m_api.native("addSearchRecent", {{"objectType", type}, {"objectId", id}}, std::move(reply));
    });
    api.on("removeRecentSearch", [this](const Json &a, Reply reply) { m_api.native("deleteRecent", {{"recentId", jstr(a, "id")}}, std::move(reply)); });
    api.on("clearRecentSearches", [this](const Json &, Reply reply) {
        std::vector<std::string> ids;   // the list changes with each one
        for (const Json &r : m_api.arcRows("searchRecents"))
            ids.push_back(jstr(r, "recentId"));
        for (const std::string &id : ids)
            m_api.native("deleteRecent", {{"recentId", id}}, [](bool, const Json &) {});
        reply(true, Json::object());
    });
    api.followModel("searchRecents", [this] { recents(); });
}

// ---- results --------------------------------------------------------------------------------------------------------

void Search::search(const std::string &terms, Reply reply)
{
    const uint64_t seq = ++m_seq;
    m_terms = terms;
    m_state = terms.empty() ? "" : "searching";
    if (terms.empty()) {
        m_api.controller().setSearchView(Json::object());
        return reply(true, Json::object());
    }
    m_api.controller().setSearchView({{"terms", terms}, {"state", "searching"}});
    m_api.native("openPage", {{"page", "search"}, {"q", terms}}, [this, seq, reply, g = m_life.guard()](bool ok, const Json &r) {
        if (!g || seq != m_seq)
            return reply(true, Json::object());
        m_state = ok ? "done" : jbool(m_api.arc("offline"), "active") ? "downloads" : "error";
        if (ok)
            render();
        else if (m_state == "downloads")
            downloads();
        else
            m_api.controller().setSearchView({{"terms", m_terms}, {"state", "error"}});
        reply(ok || m_state == "downloads", ok || m_state == "downloads" ? Json::object() : r);
    });
}

Json Search::rows(const Json &list, const Json &library, const Json &objects) const
{
    std::set<std::string> mine;
    for (const Json &l : library)
        mine.insert(idOf(l));
    Json out = rowsOf(list, objects, m_markers, m_api.state().props.get("prefs"));
    for (Json &row : out)
        complete(row, mine.contains(jstr(row, "key")));
    return out;
}

void Search::render()
{
    const Json &page = m_api.arc("page:search");
    if (jstr(jget(page, "request"), "q") != m_terms || jbool(page, "loading"))
        return;
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects");
    const auto part = [&](const char *name) -> const Json & { return jget(frags, std::string("page.search.") + name); };
    const auto people = [&](const char *name, const char *kind) {
        Json out = rows(jget(part(name), "artists"), jget(part(name), "libraryArtists"), objects);
        for (Json &row : out)
            row["kind"] = kind;
        return out;
    };
    // The Core's one top result, and the one from the library.
    const auto top = [&](bool library) {
        const Json &t = part("top_result");
        for (const auto &[mine, any, kind] : {std::tuple {"libraryArtist", "artist", "artist"}, {"libraryComposer", "composer", "composer"}, {"libraryAlbum", "album", "album"},
                                              {"libraryTrack", "track", "track"}, {"libraryComposition", "composition", "work"}}) {
            const Json &ref = jget(t, library ? mine : any);
            if (!ref.is_object())
                continue;
            Json one = rows(Json::array({ref}), library || idOf(jget(t, mine)) == idOf(ref) ? Json::array({ref}) : Json::array(), objects);
            if (one.empty())
                continue;
            one[0]["kind"] = kind;
            one[0]["label"] = labelOf(kind);
            return one[0];
        }
        return Json::object();
    };
    const auto simple = [&](const char *name, const char *member, auto make) {
        Json out = Json::array();
        for (const Json &i : jget(part(name), member))
            if (Json row = make(i); !jstr(row, "title").empty())
                out.push_back(std::move(row));
        return out;
    };
    Json v = {{"terms", m_terms}, {"state", "done"}, {"isClassical", false}, {"labels", Json::array()}, {"top", top(false)}, {"libTop", top(true)}};
    v["artists"] = people("artists", "artist");
    v["composers"] = people("composers", "composer");
    v["albums"] = rows(jget(part("albums"), "albums"), jget(part("albums"), "libraryAlbums"), objects);
    v["tracks"] = rows(jget(part("tracks"), "tracks"), jget(part("tracks"), "libraryTracks"), objects);
    v["works"] = rows(jget(part("compositions"), "compositions"), jget(part("compositions"), "libraryCompositions"), objects);
    v["genres"] = simple("genres", "genres", genreRow);
    v["tags"] = simple("tags", "tags", tagRow);
    v["playlists"] = simple("playlists", "playlists", [this](const Json &p) {
        m_api.keepPlaylist(p);
        Json row = playlistRow(p);
        const bool mine = m_api.arcRows("playlists").end() != std::find_if(m_api.arcRows("playlists").begin(), m_api.arcRows("playlists").end(), [&](const Json &x) { return jstr(x, "playlistId") == jstr(p, "playlistId"); });
        row["service"] = jstr(p, "type") == "roon" || jstr(p, "type") == "smart" ? "" : jstr(p, "type");
        complete(row, mine);
        return row;
    });
    v["stations"] = simple("stations", "stations", [](const Json &s) {
        Json row = stationRow(s);
        row["lib"] = false;
        return row;
    });
    v["nugsSongs"] = simple("show_songs", "showSongs", [](const Json &s) { return Json {{"kind", "nugsSong"}, {"key", jget(s, "title")}, {"title", jget(s, "title")}}; });
    v["nugsVenues"] = simple("show_venues", "showVenues", [](const Json &s) {
        return Json {{"kind", "nugsVenue"}, {"key", std::to_string(jint(s, "id"))}, {"id", jint(s, "id")}, {"title", jget(s, "name")}};
    });
    m_api.controller().setSearchView(v);
}

void Search::downloads()
{
    const std::string words = caseFolded(m_terms);
    Json albums = Json::array(), playlists = Json::array();
    for (const Json &d : m_api.arcRows("downloads")) {
        if (jstr(d, "status") != "completed" || (!caseFolded(jstr(d, "title")).contains(words) && !caseFolded(jstr(d, "subtitle")).contains(words)))
            continue;
        const std::string type = jstr(d, "objectType"), id = jstr(d, "objectId");
        if (type != "album" && type != "playlist")
            continue;
        Json row = {{"kind", type}, {"key", id}, {"oid", id}, {"title", jget(d, "title")}, {"subtitle", jget(d, "subtitle")}, {"image", imageKey(jget(d, "imageUri"))}};
        if (type == "album") {
            row["artist"] = jget(d, "subtitle");
            m_markers.mark(row, type, id);
        }
        complete(row, true);
        (type == "album" ? albums : playlists).push_back(std::move(row));
    }
    m_api.controller().setSearchView({{"terms", m_terms}, {"state", "done"}, {"albums", albums}, {"playlists", playlists}});
}

// ---- while typing ---------------------------------------------------------------------------------------------------

void Search::suggest(const std::string &terms, Reply reply)
{
    const uint64_t seq = ++m_suggestSeq;
    m_suggest = terms;
    if (terms.empty()) {
        m_api.controller().setSearchSuggest(Json::object());
        return reply(true, Json::object());
    }
    m_api.controller().setSearchSuggest({{"terms", terms}, {"loading", true}, {"rows", jget(m_api.state().props.get("searchSuggest"), "rows")}});
    m_api.native("openPage", {{"page", "instantsearch"}, {"q", terms}}, [this, seq, reply, g = m_life.guard()](bool ok, const Json &) {
        if (g && seq == m_suggestSeq) {
            if (ok)
                renderSuggestions();
            else
                m_api.controller().setSearchSuggest({{"terms", m_suggest}, {"state", "Error"}, {"notice", "Can't connect to Roon Search."}, {"loading", false}, {"rows", Json::array()}});
        }
        reply(true, Json::object());
    });
}

void Search::renderSuggestions()
{
    const Json &page = m_api.arc("page:instantsearch"), &objects = jget(page, "objects");
    Json out = Json::array();
    for (const Json &i : jget(jget(jget(page, "fragments"), "page.instantsearch.results"), "items")) {
        Json row;
        for (const char *type : {"artist", "album", "track", "composition"})
            if (const Json &ref = jget(i, type); ref.is_object())
                if (Json one = rowsOf(Json::array({ref}), objects, m_markers, m_api.state().props.get("prefs")); !one.empty()) {
                    row = one[0];
                    const Json &o = jget(objects, jstr(row, "key"));
                    complete(row, jstr(o, "source") == "Local" || jbool(row, "inLibrary"));
                }
        if (const Json &t = jget(i, "tag"); t.is_object())
            row = tagRow(t);
        else if (const Json &g = jget(i, "genre"); g.is_object())
            row = genreRow(g);
        else if (const Json &p = jget(i, "playlist"); p.is_object()) {
            m_api.keepPlaylist(p);
            row = playlistRow(p);
            row["lib"] = jstr(p, "type") == "roon";
        }
        if (row.is_null() || jstr(row, "title").empty())
            continue;
        row["suggestKind"] = jget(row, "kind");
        row["local"] = jbool(row, "lib");
        out.push_back(std::move(row));
    }
    m_api.controller().setSearchSuggest({{"terms", m_suggest}, {"state", "Complete"}, {"notice", ""}, {"loading", false}, {"rows", out}});
}

// ---- recent searches ------------------------------------------------------------------------------------------------

void Search::recents()
{
    Json out = Json::array();
    for (const Json &r : m_api.arcRows("searchRecents")) {
        const std::string type = jstr(r, "objectType"), id = jstr(r, "objectId"), kind = type == "text" ? "query" : type == "composition" ? "work" : type;
        if (jstr(r, "title").empty())
            continue;   // its object is on the way
        Json row = {{"id", jget(r, "recentId")}, {"kind", kind}, {"title", jget(r, "title")}};
        if (kind != "query") {
            row["key"] = row["oid"] = id;
            row["subtitle"] = jget(r, "subtitle");
            row["image"] = imageKey(jget(r, "imageUri"));
            row["label"] = kind == "genre" ? "Genre" : labelOf(kind);
            if (kind == "album")
                row["artist"] = jget(r, "subtitle");
            if (kind == "artist")
                row["name"] = jget(r, "title");
        }
        out.push_back(std::move(row));
    }
    m_api.controller().setRecentSearches(out);
}

} // namespace arc::loomapi
