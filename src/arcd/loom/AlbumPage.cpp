#include "AlbumPage.h"

#include "Rows.h"

#include "base/Strings.h"

#include <algorithm>
#include <format>
#include <map>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

Json rowsOf(const Json &list, const Json &objects, const Markers &markers, const Json &prefs)
{
    Json out = Json::array();
    for (const Json &item : list) {
        std::string id = jstr(item);
        for (const char *k : {"albumId", "trackId", "compositionId", "artistId"})
            if (id.empty())
                id = jstr(item, k);
        const Json &o = jget(objects, id);
        if (!o.is_object() || o.empty())
            continue;
        const std::string type = o.contains("trackId") ? "track" : o.contains("compositionId") ? "composition" : o.contains("albumId") ? "album" : "artist";
        Json row = type == "track" ? trackRow(o) : type == "composition" ? workRow(o) : type == "album" ? albumRow(o, prefs) : artistRow(o);
        if (type == "artist")
            row["title"] = row["name"];
        row["kind"] = type == "composition" ? "work" : type;
        if (type == "album") {   // what loomd's cards say more than its grid cells
            row["type"] = albumTypeNumber(jstr(o, "albumType"));
            const std::string service = jstr(row, "service");
            row["source"] = service.empty() ? std::string("library") : service;
            row["date"] = dateWords(jget(o, jstr(o, "releaseDate").empty() ? "originalReleaseDate" : "releaseDate"));
        } else if (type == "artist") {
            row["banner"] = imageKey(jget(o, "photoUri"));
        } else if (type == "composition") {
            row["composerKey"] = jstr(jat(jget(row, "composers"), 0), "key");
        }
        markers.mark(row, type, id);
        if (const std::string review = simplified(withoutLinks(jstr(jget(item, "review"), "text"))); !review.empty())
            row["review"] = review;
        std::vector<std::string> like = jstringList(jget(item, "touchstones"));
        like.resize(std::min<size_t>(like.size(), 3));
        if (!like.empty())
            row["subtitle"] = "If you like " + (like.size() == 1 ? like[0] : like.size() == 2 ? like[0] + " and " + like[1] : like[0] + ", " + like[1] + ", and " + like[2]);
        out.push_back(std::move(row));
    }
    return out;
}

void addStatus(Json &prop, const std::string &kind, const Json &page)
{
    static const std::map<std::string, std::map<std::string, std::string>> texts = {
        {"album", {{"InProgress", "Loading album..."}, {"NotFound", "This album was not found."},
                   {"NetworkError", "There was a Network error in accessing this album. Please check your internet and try again."}}},
        {"artist", {{"InProgress", "Loading artist..."}, {"NotFound", "This performer was not found"},
                    {"NetworkError", "There was a Network error in accessing this performer. Please check your internet and try again"}}},
        {"work", {{"InProgress", "Loading composition..."}, {"NotFound", "This composition was not found"},
                  {"NetworkError", "There was a Network error in accessing this work. Please check your internet and try again"}}}};
    const std::string status = jbool(page, "loading") ? "InProgress" : jbool(page, "notFound") ? "NotFound" : jbool(page, "complete") ? "Loaded" : "NetworkError";
    prop["status"] = status;
    prop["statusText"] = status == "Loaded" ? std::string() : texts.at(kind).at(status);
}

AlbumPage::AlbumPage(LoomApi &api, Markers &markers) : m_api(api), m_markers(markers)
{
    api.on("openAlbum", [this](const Json &a, Reply reply) { open(jstr(a, "key"), std::move(reply)); });
    // A service's edition of a library album: the id is that of the service's album (`completeAlbum`, `versions`).
    api.on("openStreamingAlbum", [this](const Json &a, Reply reply) { open(jstr(a, "id"), std::move(reply)); });
    api.follow({"page:album"}, [this] { render(); });
    markers.changed.connect(m_life, [this] { render(); });
}

void AlbumPage::open(const std::string &id, Reply reply)
{
    if (id.empty())
        return reply(false, "no album");
    m_id = id;
    m_api.native("openPage", {{"page", "album"}, {"albumId", id}}, [reply](bool ok, const Json &r) { reply(ok, ok ? Json::object() : r); });
}

void AlbumPage::render()
{
    const Json &page = m_api.arc("page:album");
    if (m_id.empty() || jstr(jget(page, "request"), "albumId") != m_id || jbool(page, "cancelled"))
        return;
    Json album = build(page, m_id);
    addStatus(album, "album", page);
    m_api.controller().setAlbum(album);
}

Json AlbumPage::trackRows(const Json &page, const std::string &id) const
{
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects");
    std::set<std::string> unavailable;
    for (const Json &u : jget(page, "unavailable"))
        unavailable.insert(jstr(u));
    std::set<int> discs;
    for (const Json &t : jget(jget(frags, "page.album.tracks"), "tracks"))
        discs.insert(std::max(1, jint(jget(objects, jstr(t, "trackId")), "mediaNumber")));
    const bool multiDisc = discs.size() > 1;
    Json rows = Json::array();
    for (const Json &t : jget(jget(frags, "page.album.tracks"), "tracks")) {
        const std::string track = jstr(t, "trackId");
        const Json &o = jget(objects, track);
        if (!o.is_object())
            continue;
        Json row = trackRow(o);
        // The page's own credits are the full ones; the object has only the main people.
        Json credited = o;
        if (!jget(t, "credits").empty())
            credited["credits"] = t["credits"];
        for (const auto &[k, v] : creditsOf(credited).items())
            row[k] = v;
        Json librettists = Json::array(), conductors = Json::array(), ensembles = Json::array();
        for (const Json &c : jget(credited, "credits")) {
            const Json who = person(jget(c, "artist"));
            const auto add = [&who](Json &to) {
                if (std::find(to.begin(), to.end(), who) == to.end())
                    to.push_back(who);
            };
            if (toLowerAscii(jstr(c, "role")).find("librett") != std::string::npos)
                add(librettists);
            if (jstr(c, "type") == "Conductor")
                add(conductors);
            if (jstr(c, "type") == "Ensemble")
                add(ensembles);
        }
        row["librettistsBy"] = librettists;
        row["conductedBy"] = conductors;
        row["ensembles"] = ensembles;
        row["albumKey"] = id;
        const int number = jint(o, "trackNumber");
        row["number"] = number > 0 ? Json(number) : Json();
        row["disc"] = multiDisc ? Json(std::max(1, jint(o, "mediaNumber"))) : Json();
        row["hidden"] = jbool(t, "isTrackHidden");
        row["location"] = jstr(o, "performanceLocation");
        row["performanceDate"] = dateWords(jget(o, "performanceStartDate"));
        row["performanceEndDate"] = dateWords(jget(o, "performanceEndDate"));
        row["sectionName"] = jstr(t, "sectionName");
        row["partName"] = textOr(t, "partName", jstr(o, "partName"));
        row["source"] = toLowerAscii(textOr(o, "contentSource", jstr(o, "source")));
        row["workId"] = jstr(jget(o, "composition"), "compositionId");
        row["playable"] = jbool(row, "available") && !unavailable.contains(track);
        row["available"] = row["playable"];
        row["format"] = "";
        row["playlists"] = Json::array();
        row["tags"] = Json::array();
        m_markers.mark(row, "track", track);
        rows.push_back(std::move(row));
    }
    return rows;
}

Json AlbumPage::build(const Json &page, const std::string &id) const
{
    const Json &frags = jget(page, "fragments"), &objects = jget(page, "objects"), &prefs = m_api.state().props.get("prefs");
    const Json &o = jget(objects, id), &info = jget(frags, "page.album.info");
    if (!o.is_object())   // nothing yet: what the last page knew of another album must not stay
        return {{"key", id}, {"oid", id}};
    const auto rows = [&](const Json &list) { return rowsOf(list, objects, m_markers, prefs); };
    const auto albums = [&](const char *type) { return rows(jget(jget(frags, type), "albums")); };

    Json a = albumRow(o, prefs);
    m_markers.mark(a, "album", id);
    a["profileRating"] = m_markers.rating(id);
    a["rating"] = jget(info, "rating").is_number() ? info["rating"].get<int>() : -1;   // Roon's own
    a.erase("ratingMine");
    const std::string line = textOr(info, "albumArtistWithLinks", jstr(o, "albumArtist"));
    a["artist"] = withoutLinks(line);
    a["artists"] = linkParts(line);
    a["source"] = toLowerAscii(textOr(o, "contentSource", jstr(o, "source")));
    a["identified"] = jboolOr(info, "isIdentified", true);
    a["available"] = jboolOr(o, "isAvailableForPlayback", true);
    a["isCompilation"] = jbool(o, "isCompilation");
    a["loudnessRange"] = jget(o, "loudnessRange");
    const double range = jdouble(o, "loudnessRange");
    a["dynamicRange"] = range > 0 ? std::format("∫ {}", int(range + 0.5)) : std::string();
    a["mixedFormats"] = jbool(jget(o, "albumFormat"), "isMixed");
    a["formatLong"] = a["formatName"];

    const std::string type = jstr(o, "albumType");
    std::vector<std::string> types;
    if (type == "Show" || type == "Single" || type == "Soundtrack" || type == "EP" || type == "Other")
        types.push_back(type);
    for (const auto &[on, text] : {std::pair {"isLive", "Live"}, {"isBootleg", "Bootleg"}, {"isCompilation", "Compilation"}})
        if (jbool(o, on))
            types.push_back(text);
    a["typeLine"] = join(types, ", ");
    a["typeName"] = type.empty() ? "Album" : type;

    for (const auto &[to, from] : {std::pair {"releaseDate", "releaseDate"}, {"originalReleaseDate", "originalReleaseDate"}})
        a[to] = dateWords(jget(o, from));
    a["recordingStartDate"] = dateWords(jget(info, "recordingStartDate"));
    a["recordingEndDate"] = dateWords(jget(info, "recordingEndDate"));
    const Json &original = jget(o, "originalReleaseDate"), &release = jget(o, "releaseDate");
    const bool byRelease = jstr(prefs, "albumDates") == "release";
    const Json &date = byRelease ? (yearOf(release) ? release : original) : (yearOf(original) ? original : release);
    a["date"] = dateWords(date);
    a["year"] = yearOf(date) ? std::to_string(yearOf(date)) : std::string();
    a["added"] = dateWords(jget(info, "addedDate"));
    a["catalogNumber"] = jstr(info, "releaseCatalogNumber");
    a["productCode"] = jstr(info, "releaseProductCode");
    a["country"] = "";
    a["labels"] = jget(info, "labels").is_array() ? info["labels"] : Json::array();
    a["genres"] = jget(info, "genres").is_array() ? info["genres"] : Json::array();
    a["tags"] = Json::array();
    for (const Json &t : jget(info, "tags"))
        a["tags"].push_back({{"key", jget(t, "tagId")}, {"oid", jget(t, "tagId")}, {"name", jget(t, "name")}});
    a["hidden"] = false;
    a["isDuplicate"] = false;
    a["missingTracks"] = false;
    a["completeAlbum"] = Json::array();
    a["imageCount"] = 0;
    a["documents"] = Json::array();

    const Json tracks = trackRows(page, id);
    int length = 0;
    std::map<int, std::pair<int, int>> discs;   // number -> tracks, seconds
    for (const Json &t : tracks) {
        length += jint(t, "length");
        auto &[n, s] = discs[jget(t, "disc").is_number() ? jint(t, "disc") : 1];
        ++n;
        s += jint(t, "length");
    }
    Json headers = Json::object();
    for (const auto &[n, sums] : discs)
        headers[std::to_string(n)] = {{"number", n}, {"title", ""}, {"tracks", sums.first}, {"lengthSeconds", sums.second}, {"image", ""}, {"date", ""},
                                      {"year", nullptr}, {"memberAlbumKey", ""}, {"memberAlbumTitle", ""}, {"memberAlbumArtist", ""}};
    for (const Json &d : jget(jget(frags, "page.album.discs"), "discs")) {
        const auto at = headers.find(std::to_string(jint(d, "mediaNumber")));
        if (at == headers.end())
            continue;
        Json &h = *at;
        h["title"] = trimmed(jstr(d, "title"));
        h["image"] = imageKey(jget(d, "imageUri"));
        h["date"] = dateWords(jget(d, "releaseDate"));
        h["year"] = jget(d, "year");
        h["memberAlbumKey"] = jstr(d, "openAlbumId");
    }
    a["tracks"] = tracks;
    a["lengthSeconds"] = length;
    a["discs"] = discs.size();
    a["multiDisc"] = discs.size() > 1;
    a["discHeaders"] = headers;

    // "Credited on <album>", main performers first; the people are among the page's objects.
    std::vector<Json> credited;
    for (const Json &c : jget(jget(frags, "page.album.credits"), "creditedOn")) {
        const Json &who = jget(objects, jstr(c, "artistId"));
        if (jstr(who, "name").empty())
            continue;
        Json e = artistRow(who);
        const std::vector<std::string> kinds = jstringList(jget(c, "types")), roles = jstringList(jget(c, "roles"));
        const auto is = [&kinds](const char *k) { return std::find(kinds.begin(), kinds.end(), k) != kinds.end(); };
        e["rank"] = is("MainPerformer") ? 0 : is("Ensemble") ? 1 : is("Composer") ? 2 : 5;
        e["roles"] = roles;
        e["role"] = join(roles, ", ");
        e["tracks"] = jget(c, "trackIds");
        e["trackCount"] = e["tracks"].size();
        credited.push_back(std::move(e));
    }
    std::stable_sort(credited.begin(), credited.end(), [](const Json &x, const Json &y) { return jint(x, "rank") < jint(y, "rank"); });
    a["credited"] = credited;

    a["versions"] = Json::array();
    for (const auto &[group, inLibrary] : {std::pair {"libraryGroupVersions", true}, {"libraryOtherVersions", true}, {"streamingVersions", false}})
        for (const Json &v : jget(jget(frags, "page.album.versions"), group)) {
            const std::string key = jstr(v, "albumId");
            const Json &edition = jget(objects, key);
            if (!edition.is_object())
                continue;
            Json row = albumRow(edition, prefs);
            m_markers.mark(row, "album", key);
            row["version"] = textOr(v, "version", jstr(edition, "version"));
            const int count = jint(v, "trackCount");
            row["tracks"] = count;
            row["tracksText"] = count == 1 ? std::string("1 track") : std::format("{} tracks", count);
            row["library"] = inLibrary;
            row["grouped"] = std::string(group) == "libraryGroupVersions";
            row["current"] = key == id;
            row["primary"] = jbool(v, "isPrimary");
            row["isDuplicate"] = false;
            const std::vector<std::string> formats = jstringList(jget(v, "formats"));
            row["formats"] = formats;
            row["formatText"] = formats.size() > 1 ? "Mixed track formats" : formats.empty() ? "" : formats.front();
            const std::vector<std::string> from = jstringList(jget(v, "contentSources"));
            const auto on = [&from](const char *s) { return std::any_of(from.begin(), from.end(), [s](const std::string &x) { return toLowerAscii(x) == s; }); };
            row["onTidal"] = on("tidal");
            row["onQobuz"] = on("qobuz");
            row["onKkbox"] = on("kkbox");
            row["isLocal"] = on("local");
            const double lr = jdouble(edition, "loudnessRange");
            row["dynamicRange"] = lr > 0 ? std::to_string(int(lr + 0.5)) : std::string();
            Json storage = Json::array();
            for (const Json &l : jget(v, "contentLocations")) {
                std::string path = jstr(l, "location");
                for (const std::string &part : jstringList(jget(l, "path")))
                    if (const std::string p = trimmed(part); p != "/" && !p.empty())
                        path += (path.empty() ? "" : "/") + p;
                storage.push_back(path);
            }
            row["storageLocations"] = storage;
            row["canAddToLibrary"] = !inLibrary && !on("local");
            a["versions"].push_back(std::move(row));
        }

    a["reviews"] = editorialTexts(frags, "page.album.review", m_api.controller().editorialList());
    a["moreFromArtist"] = albums("page.album.selected_discography_in_library");
    const Json &timeline = jget(frags, "page.album.selected_discography");
    a["moreFromArtistTimeline"] = rows(jget(timeline, "albums"));
    a["moreFromArtistTimelineTitle"] = jbool(timeline, "isFallback") ? "Popular releases" : "Selected discography";
    a["recommended"] = albums("page.album.recommended_for_you");
    a["similar"] = albums("page.album.similar_albums");
    a["similarPerformers"] = rows(jget(jget(frags, "page.album.similar_artists"), "artists"));
    const Json &together = jget(frags, "page.album.more_from_collaborators");
    a["moreFromCollaborators"] = {{"people", rows(jget(together, "artists"))}, {"albums", rows(jget(together, "albums"))}};
    a["moreFromGenre"] = Json::array();
    for (const Json &s : jget(jget(frags, "page.album.explore_albums"), "sections")) {
        const std::string genre = jstr(s, "genre");
        const Json of = rows(jget(s, "albums"));
        const int from = jint(s, "startYear"), to = jint(s, "endYear");
        if (genre.empty() || of.empty())
            continue;
        a["moreFromGenre"].push_back({{"genre", genre}, {"header", "Explore"}, {"title", genre}, {"startYear", jget(s, "startYear")}, {"endYear", jget(s, "endYear")},
                                      {"subheader", from > 0 ? std::format("{}-{}", from, to) : std::string()}, {"albums", of}});
    }
    return a;
}

} // namespace arc::loomapi
