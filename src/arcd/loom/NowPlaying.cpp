#include "NowPlaying.h"

#include "Rows.h"

#include "player/Player.h"

#include "base/Strings.h"

#include <algorithm>
#include <set>

namespace arc::loomapi {

using namespace loom::base;

namespace {
constexpr size_t kPeopleKept = 40;

// What the pages beside the player show of an album and an artist; their shelves and lists stay with the real pages.
const std::vector<const char *> kAlbumLists = {"tracks", "credited", "versions", "reviews", "discHeaders", "moreFromArtist", "moreFromArtistTimeline", "moreFromArtistTimelineTitle",
                                               "recommended", "similar", "similarPerformers", "moreFromCollaborators", "moreFromGenre"};
const std::vector<const char *> kArtistLists = {"libraryGroups", "popularTracks", "libraryTracks", "recommended", "latest", "appearsOn", "newReleases", "similar", "similarComposers",
                                                "topConductors", "topPerformers", "libraryWorks", "worksByForm", "heyday", "alsoFrom", "featuredCollaboration", "coveredPerformer"};
} // namespace

NowPlaying::NowPlaying(LoomApi &api, Library &library, const AlbumPage &albums, const ArtistPage &artists, Playback &playback)
    : m_api(api), m_library(library), m_albums(albums), m_artists(artists), m_playback(playback)
{
    api.on("nowPlayingDetails", [this](const Json &a, Reply reply) {
        m_on = jbool(a, "on");
        update();
        reply(true, Json::object());
    });
    api.on("nowPlayingFile", [this](const Json &, Reply reply) {   // asks again
        m_album.id.clear();
        update();
        reply(true, Json::object());
    });
    api.on("nowPlayingBioIndex", [this](const Json &a, Reply reply) {
        const Json &people = jget(m_api.state().props.get("nowPlayingBio"), "performers");
        if (!people.empty())
            m_bioKey = jstr(people[size_t(std::clamp(jint(a, "index"), 0, int(people.size()) - 1))], "key");
        publishBio();
        reply(true, Json::object());
    });
    library.outdated.connect(m_life, [this] {
        m_album.id.clear();
        m_work.id.clear();
        m_people.clear();
        m_reading.clear();
        ++m_round;
        update();
    });
    api.follow({"nowPlaying"}, [this] { update(); });
}

const Json &NowPlaying::trackObject() const { return jget(jget(m_album.page, "objects"), m_track); }

void NowPlaying::update()
{
    if (!m_on)
        return;
    const Json &now = m_api.arc("nowPlaying");
    if (const std::string track = jstr(now, "trackId"); track != m_track) {
        m_track = track;
        m_bioKey.clear();
        for (const char *prop : {"nowPlayingFile", "nowPlayingArtist", "nowPlayingBio"})
            m_api.state().props.set(prop, Json::object());
    }
    if (m_track.empty())
        return;   // nothing, or a radio station
    read(m_album, "album", "albumId", jstr(now, "albumId"));
    read(m_work, "composition", "compositionId", jstr(jget(now, "composition"), "compositionId"));
    publishFile();
    publishDetails();
    publishBio();
}

void NowPlaying::read(Part &part, const std::string &kind, const char *idKey, const std::string &id)
{
    if (id == part.id)
        return;
    part = {id, Json(), part.seq + 1};
    if (id.empty())
        return;
    m_library.readPage(kind, {{idKey, id}}, [this, &part, seq = part.seq, g = m_life.guard()](bool ok, const Json &page) {
        if (!g || seq != part.seq)
            return;
        if (ok)
            part.page = page;
        else
            part.id.clear();   // the next change of the player asks again
        publishFile();
        publishDetails();
        publishBio();
    });
}

void NowPlaying::publishFile()
{
    const Json &now = m_api.arc("nowPlaying"), &t = trackObject(), &objects = jget(m_album.page, "objects");
    if (m_track.empty() || jstr(now, "trackId") != m_track)
        return;
    const Json &source = jat(jget(now, "signalPath"), 0), &decoded = jget(now, "info");
    const std::string from = toLowerAscii(textOr(t, "contentSource", jstr(source, "content_source")));
    Json out = {{"trackKey", m_track}, {"albumKey", jstr(now, "albumId")}, {"source", from}, {"isLive", jbool(t, "isLive")}};

    // The file as the decoder reads it, else what the Core says of its source.
    const std::string format = textOr(source, "format", jstr(decoded, "codec"));
    const int rate = jint(source, "sample_rate") ? jint(source, "sample_rate") : jint(decoded, "rate"), bits = jint(source, "bits_per_sample") ? jint(source, "bits_per_sample") : jint(decoded, "bits");
    const int channels = jint(source, "channels") ? jint(source, "channels") : jint(decoded, "channels");
    const auto known = [](int v) { return v > 0 ? Json(v) : Json(); };
    const Json &gains = jget(now, "loudness");
    Json leveling = {{"label", jget(gains, "trackGainDb").is_number() ? "Volume leveling" : ""}};
    for (const char *k : {"trackGainDb", "albumGainDb", "trackPeakDb", "albumPeakDb"})
        leveling[k] = jget(gains, k);
    out["file"] = {{"source", from}, {"inLibrary", false}, {"viewOnServiceUrl", ""}, {"path", ""}, {"localPath", ""}, {"directory", ""},
                   {"format", toUpperAscii(format)}, {"formatText", formatText(format, rate, bits, channels > 2 ? channels : 0)}, {"sampleRate", known(rate)},
                   {"bitsPerSample", known(bits)}, {"channels", known(channels)}, {"bitrate", known(jint(source, "bitrate"))}, {"mqaSampleRate", known(jint(source, "mqa_sample_rate"))},
                   {"lossless", source.is_object() ? jstr(source, "quality") == "lossless" : player::losslessCodec(jstr(decoded, "codec"))}, {"corrupt", false}, {"loudnessRange", jget(t, "loudnessRange")}, {"created", nullptr},
                   {"modified", nullptr}, {"added", nullptr}, {"volumeLeveling", leveling}, {"fileTags", Json::array()}, {"comment", ""}};

    Json people = Json::array(), credits = Json::array();
    std::set<std::string> seen;
    for (const Json &c : jget(t.is_object() ? t : now, "credits")) {
        const Json &who = jget(c, "artist");
        Json row = person(who);
        const std::string type = jstr(c, "type"), id = jstr(row, "key");
        if (jstr(row, "name").empty())
            continue;
        row["role"] = textOr(jget(c, "localizedRole"), "name", jstr(c, "role"));
        row["type"] = type;
        row["section"] = type == "Production" ? "Production" : "Composers and performers";
        credits.push_back(row);
        if ((type != "MainPerformer" && type != "Performer" && type != "Ensemble") || id.empty() || !seen.insert(id).second)
            continue;
        const Json &full = jget(objects, id).is_object() ? jget(objects, id) : who;
        Json face = person(who);
        face["photo"] = imageKey(jget(full, "photoUri"));
        face["avatar"] = imageKey(jget(full, "avatarUri"));
        people.push_back(face);
    }
    out["credits"] = credits;
    out["performers"] = people;

    if (const Json &o = jget(objects, m_album.id); o.is_object()) {
        Json album = m_albums.build(m_album.page, m_album.id);
        const Json &show = jget(o, "showData"), &venue = jget(show, "venue");
        const std::string city = jstr(venue, "city"), state = jstr(venue, "state"), country = jstr(venue, "country");
        out["isShow"] = jbool(album, "isShow");
        out["albumInLibrary"] = out["file"]["inLibrary"] = jbool(album, "inLibrary");
        out["showDate"] = dateWords(jget(show, "performanceDate"));
        std::vector<std::string> where;
        for (const std::string &s : {jstr(venue, "name"), city, state, country})
            if (!s.empty())
                where.push_back(s);
        out["showLocation"] = join(where, ", ");
        // Roon's line under a show: the album's date, then the city and state (else country).
        std::vector<std::string> line;
        for (const Json &d : {jget(o, "originalReleaseDate"), jget(o, "releaseDate"), jget(show, "performanceDate")})
            if (const std::string words = dateWords(d); line.empty() && !words.empty())
                line.push_back(words);
        const std::string place = city.empty() ? (country.empty() ? state : country) : state.empty() && country.empty() ? city : city + " " + (state.empty() ? country : state);
        if (!place.empty())
            line.push_back(place);
        out["showLine"] = join(line, " · ");

        const int disc = std::max(1, jint(t, "mediaNumber"));
        out["discNumber"] = disc;
        out["discImage"] = jstr(jget(jget(album, "discHeaders"), std::to_string(disc)), "image");
        Json release = Json::array();
        const auto fact = [&release](const char *label, const std::string &value) {
            if (!value.empty())
                release.push_back({{"label", label}, {"value", value}});
        };
        fact("Label", join(jstringList(jget(album, "labels")), ", "));
        fact("Country", jstr(album, "country"));
        fact("Product code", jstr(album, "productCode"));
        fact("Catalog number", jstr(album, "catalogNumber"));
        out["releaseInformation"] = release;
        for (const char *k : kAlbumLists)
            album.erase(k);
        out["album"] = album;
    }
    m_api.state().props.set("nowPlayingFile", out);
}

void NowPlaying::publishDetails()
{
    Json more = Json::object();
    const Json &sources = m_api.controller().editorialList();
    if (m_album.page.is_object())
        if (const Json texts = editorialTexts(jget(m_album.page, "fragments"), "page.album.review", sources); !texts.empty())
            more["review"] = texts;
    if (m_work.page.is_object())
        if (const Json texts = editorialTexts(jget(m_work.page, "fragments"), "page.composition.description", sources); !texts.empty())
            more["composition"] = {{"title", jget(jget(jget(m_work.page, "objects"), m_work.id), "title")}, {"texts", texts}};
    m_playback.setDetails(m_track, more);
}

// Roon's track_performers_summary: the album's main performers, the track's, conductors on a Classical album, and ensembles
// when the composition is an interesting one. A name without an artist page (Various Artists) is not among them.
Json NowPlaying::bioCandidates() const
{
    const Json &t = trackObject().is_object() ? trackObject() : m_api.arc("nowPlaying");   // not among the page's: what plays knows its people
    Json out = Json::array();
    const auto add = [&out](const Json &artist) {
        const Json who = person(artist);
        if (!jstr(who, "key").empty() && jstr(who, "name") != "Various Artists" && std::find(out.begin(), out.end(), who) == out.end())
            out.push_back(who);
    };
    bool interesting = false;
    for (const Json &row : jget(jget(jget(m_album.page, "fragments"), "page.album.tracks"), "tracks"))
        if (jstr(row, "trackId") == m_track)
            interesting = jbool(row, "isCompositionInteresting");
    for (const Json &a : jget(jget(t, "album"), "mainArtists"))
        add(a);
    const auto credited = [&](const char *type) {
        for (const Json &c : jget(t, "credits"))
            if (jstr(c, "type") == type)
                add(jget(c, "artist"));
    };
    credited("MainPerformer");
    if (jbool(jget(t, "album"), "isClassical"))
        credited("Conductor");
    if (interesting)
        credited("Ensemble");
    return out;
}

// The candidates Roon has a biography of. Their pages are read one after the other, so the list grows as they answer.
void NowPlaying::publishBio()
{
    if (m_track.empty() || !m_album.page.is_object())
        return;
    const Json candidates = bioCandidates();
    Json people = Json::array();
    std::string next;
    int index = 0;
    for (const Json &c : candidates) {
        const std::string id = jstr(c, "key");
        const auto at = m_people.find(id);
        if (at == m_people.end()) {
            if (next.empty())
                next = id;
        } else if (!jget(at->second, "bioSources").empty()) {
            if (id == m_bioKey)
                index = int(people.size());
            people.push_back(c);
        }
    }
    if (!people.empty())
        m_bioKey = jstr(people[size_t(index)], "key");   // kept by person: a late answer for an earlier one moves nothing
    m_api.state().props.set("nowPlayingBio", {{"trackOid", m_track}, {"performers", people}, {"index", index}});
    // Until a biography is known, the first performer's page.
    const std::string shown = !people.empty() ? m_bioKey : candidates.empty() ? std::string() : jstr(candidates[0], "key");
    if (const auto at = m_people.find(shown); at != m_people.end())
        m_api.controller().setNowPlayingArtist(at->second);
    else
        m_api.controller().setNowPlayingArtist(shown.empty() ? Json::object() : candidates[0]);

    if (next.empty() || !m_reading.empty() || !m_on)
        return;
    m_reading = next;
    m_library.readPage("artist", {{"artistId", next}}, [this, next, round = m_round, g = m_life.guard()](bool ok, const Json &page) {
        if (!g || round != m_round)
            return;
        m_reading.clear();
        if (!ok)
            return;   // offline, or the Core is gone: the next track asks again
        if (m_people.size() >= kPeopleKept)
            m_people.clear();
        Json head = m_artists.overview(page, next);
        for (const char *k : kArtistLists)
            head.erase(k);
        m_people[next] = std::move(head);
        publishBio();
    });
}

} // namespace arc::loomapi
