#include "Home.h"

#include "AlbumPage.h"
#include "Radio.h"
#include "Rows.h"

#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <utility>

namespace arc::loomapi {

using namespace loom::base;

namespace {
// Days since a release date ("20260909"), -1 without a full date.
int daysSince(const Json &date)
{
    std::string digits;
    for (char c : jstr(date))
        if (c >= '0' && c <= '9' && digits.size() < 8)
            digits += c;
    if (digits.size() < 8)
        return -1;
    using namespace std::chrono;
    const year_month_day day {year(std::stoi(digits.substr(0, 4))), month(unsigned(std::stoi(digits.substr(4, 2)))), std::chrono::day(unsigned(std::stoi(digits.substr(6, 2))))};
    if (!day.ok())
        return -1;
    const DateTime now = DateTime::currentDateTime();
    const auto today = floor<days>(sys_time<milliseconds>(milliseconds(now.msecsSinceEpoch + int64_t(now.offsetSeconds) * 1000)));
    return int((today - sys_days(day)).count());
}

Json firstRows(const Json &rows, size_t most)
{
    Json out = Json::array();
    for (size_t i = 0; i < rows.size() && i < most; ++i)
        out.push_back(rows[i]);
    return out;
}

// Roon's translate_more_from_x, with every name.
std::string namesText(const std::vector<std::string> &names)
{
    if (names.size() < 3)
        return join(names, " and ");
    return join(std::vector<std::string>(names.begin(), names.end() - 1), ", ") + ", and " + names.back();
}
} // namespace

Home::Home(LoomApi &api, Library &library, Markers &markers, Browsers &browsers)
    : m_api(api), m_library(library), m_markers(markers), m_browsers(browsers), m_objects(library)
{
    api.on("loadHome", [this](const Json &, Reply reply) { load(std::move(reply)); });
    api.on("homeStatsPeriod", [this](const Json &, Reply reply) { load(std::move(reply)); });
    api.on("homeStatsMore", [this](const Json &a, Reply reply) {
        statsMore(jstr(a, "kind"), textOr(a, "period", m_api.controller().homeStatsPeriod()), std::move(reply));
    });
    api.on("homeStatsMoreClear", [this](const Json &, Reply reply) {
        ++m_statsSeq;
        m_api.controller().setHomeStatsMore(Json::object());
        reply(true, Json::object());
    });
    api.follow({"page:home", "profiles", "profileId"}, [this] { render(); });
    // As loomd: Home comes by itself once the Core answers. A frontend asks when its first page opens, which can be too early.
    api.follow({"connection", "offline", "coreId", "profileId"}, [this] {
        const bool up = jstr(m_api.arc("connection"), "state") == "connected" && !jbool(m_api.arc("offline"), "active");
        const std::string profile = jstr(m_api.state().props.get("profileId"));
        const std::string now = up && !profile.empty() ? jstr(m_api.state().props.get("coreId")) + "/" + profile : std::string();
        if (std::exchange(m_loadedFor, now) != now && !now.empty())
            load({});
    });
    api.followModel("recents", [this] { render(); });
    api.followModel("recentlyAdded", [this] { render(); });
    markers.changed.connect(m_life, [this] { render(); });
    browsers.totalsChanged.connect(m_life, [this] { render(); });
    m_midnight.setSingleShot(true);
    m_midnight.setClock(CLOCK_BOOTTIME);
    m_midnight.setCallback([this] { load({}); });
}

void Home::load(Reply reply)
{
    m_wanted = true;
    m_api.native("openPage", {{"page", "home"}, {"whatYouveBeenListeningToPeriod", m_api.controller().homeStatsPeriod()}}, [reply](bool ok, const Json &r) {
        if (reply)
            reply(ok, ok ? Json::object() : r);
    });
    const DateTime now = DateTime::currentDateTime();
    m_midnight.start((24 * 3600 - (now.hour * 3600 + now.minute * 60 + now.second) + 5) * 1000);
}

// The synced recents, newest first, with loomd's extra members. Their objects may still be on their way.
Json Home::recents(const std::string &model)
{
    const bool added = model == "recentlyAdded";
    std::vector<std::string> ids;
    for (const Json &r : m_api.arcRows(model))
        for (const char *k : {"album", "track", "artist", "composition"})
            if (const std::string id = jstr(jget(r, k), std::string(k) + "Id"); !id.empty())
                ids.push_back(id);
    m_objects.have(ids, [this] { render(); });
    Json rows = Json::array();
    for (const Json &r : m_api.arcRows(model)) {
        Json row;
        for (const char *k : {"track", "album", "artist", "composition"}) {
            const std::string id = jstr(jget(r, k), std::string(k) + "Id");
            // A play of an album names its track too: it is the album's.
            if (id.empty() || (std::string(k) == "track" && jget(r, "album").is_object()))
                continue;
            Json objects = {{id, m_objects.get(id)}};
            Json one = rowsOf(Json::array({id}), objects, m_markers, m_api.state().props.get("prefs"));
            if (!one.empty()) {
                row = one[0];
                row["kind"] = std::string(k) == "composition" ? "work" : k;
            }
            break;
        }
        if (const std::string id = jstr(jget(r, "playlist"), "playlistId"); row.is_null() && !id.empty()) {
            const Json *playlist = &jget(r, "playlist");
            for (const Json &p : m_api.arcRows("playlists"))
                if (jstr(p, "playlistId") == id)
                    playlist = &p;
            if (const std::string name = jstr(*playlist, "name"); !name.empty())
                row = {{"key", id}, {"oid", id}, {"kind", "playlist"}, {"title", name}, {"image", imageKey(jat(jget(*playlist, "imageUris"), 0))}};
        }
        if (row.is_null())
            continue;
        const int64_t at = parseIsoTime(jstr(r, "time"));
        const int64_t days = DateTime::fromMSecsSinceEpoch(at * 1000).daysTo(DateTime::currentDateTime());
        row["recentType"] = jget(r, "type");
        row["dataType"] = row["kind"];
        row["recentId"] = jget(r, "recentId");
        row["time"] = jget(r, "time");
        row["count"] = jint(r, "count");
        row["when"] = (added ? std::string("Added ") : std::string("Played ")) + (days <= 0 ? std::string("today") : days == 1 ? std::string("yesterday") : std::format("{} days ago", days));
        rows.push_back(std::move(row));
    }
    return rows;
}

Json Home::picks(const Json &fragment, const Json &objects) const
{
    const Json prefs = m_api.state().props.get("prefs");
    const std::string date = jstr(fragment, "generatedForDate");
    Json out = Json::array();
    for (const Json &b : jget(fragment, "boxes")) {
        const auto albums = [&](const char *field) {
            Json rows = rowsOf(jget(b, field), objects, m_markers, prefs);
            for (Json &row : rows)
                row["releaseDays"] = daysSince(jget(jget(objects, jstr(row, "key")), "releaseDate"));
            return rows;
        };
        const Json all = albums("albums"), shown = albums("displayAlbums");
        Json box = {{"id", date + ":" + std::to_string(out.size())}, {"oneBoxType", jget(b, "oneBoxType")}, {"itemType", jget(b, "itemType")}, {"reason", jget(b, "reason")}, {"date", date},
                    {"albums", all}, {"displayAlbums", shown}, {"performers", Json::array()}, {"tracks", Json::array()}, {"genres", jstringList(jget(b, "genres"))},
                    {"displayArtists", jstringList(jget(b, "displayArtists"))}, {"viewAllTitle", std::format("Your Daily Picks ({})", all.size())}};
        for (const auto &[field, name] : {std::pair("seedAlbum", "seedAlbum"), std::pair("seedArtist", "seedPerformer")})
            if (const Json seed = rowsOf(Json::array({jget(b, field)}), objects, m_markers, prefs); !seed.empty())
                box[name] = seed[0];
        box["seed"] = box.contains("seedAlbum") ? box["seedAlbum"] : box.contains("seedPerformer") ? box["seedPerformer"] : Json::object();
        if (jstr(b, "oneBoxType") == "new_release" && !all.empty())
            if (const int days = jint(all[0], "releaseDays"); days >= 0)
                box["releaseLine"] = days == 0 ? std::string("New release today") : days == 1 ? std::string("New release 1 day ago") : std::format("New release {} days ago", days);
        out.push_back(std::move(box));
    }
    return out;
}

// Rows of the listening stats, most played first, each with its `minutes`.
Json Home::statsRows(const Json &fragment, const Json &objects, const std::string &kind) const
{
    Json out = Json::array();
    if (kind == "genres") {
        for (const Json &g : jget(fragment, "genres")) {
            const std::string name = jstr(jget(g, "genre"), "name");
            out.push_back({{"key", name}, {"oid", name}, {"title", textOr(jget(g, "genre"), "localizedName", name)}, {"image", imageKey(jget(jget(g, "genre"), "imageUri"))}, {"minutes", jint(g, "minutesPlayed")}});
        }
        return out;
    }
    for (const Json &x : jget(fragment, kind == "artists" ? "topArtists" : "topAlbums")) {
        Json row = rowsOf(Json::array({x}), objects, m_markers, m_api.state().props.get("prefs"));
        if (row.empty())
            continue;
        row[0]["minutes"] = jint(x, "minutesPlayed");
        if (kind == "albums")
            row[0]["formatLine"] = jget(row[0], "formatString");
        out.push_back(std::move(row[0]));
    }
    return out;
}

Json Home::stats(const Json &f, const Json &objects) const
{
    const Json genres = statsRows(f, objects, "genres");
    // The donut: the first five genres, the rest as one slice.
    Json donut = Json::array();
    int other = 0;
    for (size_t i = 0; i < genres.size(); ++i)
        if (i < 5 || genres.size() == 6)
            donut.push_back({{"title", genres[i]["title"]}, {"minutes", genres[i]["minutes"]}});
        else
            other += jint(genres[i], "minutes");
    if (other > 0)
        donut.push_back({{"title", "Other"}, {"minutes", other}, {"isOther", true}});
    return {{"period", jget(f, "period")}, {"periods", jstringList(jget(f, "validPeriods"))}, {"isProfileEmpty", jbool(f, "isProfileEmpty")}, {"genres", firstRows(genres, 6)}, {"genresDonut", donut},
            {"artists", firstRows(statsRows(f, objects, "artists"), 4)}, {"albums", firstRows(statsRows(f, objects, "albums"), 4)},
            {"maxArtist", jint(f, "maxArtistMinutesPlayed")}, {"maxAlbum", jint(f, "maxAlbumMinutesPlayed")}};
}

// "Performing the music of" and "Collaborators", with their tracks.
Json Home::featured(const Json &frags, const Json &objects) const
{
    const Json prefs = m_api.state().props.get("prefs");
    const auto withTracks = [&](Json card, const Json &f) {
        const Json rows = rowsOf(jget(f, "tracks"), objects, m_markers, prefs);
        Json ids = Json::array();
        for (const Json &t : rows)
            ids.push_back(jget(t, "oid"));
        card["tracks"] = ids;
        card["trackRows"] = rows;
        return card;
    };
    Json out = Json::array();
    const Json &covered = jget(frags, "page.home.performing_the_music_of"), &together = jget(frags, "page.home.collaborators");
    if (Json who = rowsOf(Json::array({jget(covered, "artist")}), objects, m_markers, prefs); !who.empty()) {
        Json card = withTracks(who[0], covered), people = Json::array();
        card["kind"] = "covered";
        card["label"] = "Performing the music of";
        for (const Json &t : card["trackRows"]) {
            const Json credits = creditsOf(jget(objects, jstr(t, "key")));
            const Json &by = jget(credits, "performedBy");
            if (people.size() == 3 || by.empty())
                continue;
            Json p = by[0];
            p["subtitle"] = jget(t, "title");
            p["image"] = jget(t, "image");
            people.push_back(std::move(p));
        }
        card["people"] = people;
        out.push_back(std::move(card));
    }
    if (const Json who = rowsOf(jget(together, "artists"), objects, m_markers, prefs); !who.empty()) {
        std::vector<std::string> names;
        for (const Json &p : who)
            names.push_back(jstr(p, "title"));
        out.push_back(withTracks({{"kind", "collaboration"}, {"label", "Collaborators"}, {"title", namesText(names)}, {"people", who}}, together));
    }
    return out;
}

void Home::render()
{
    if (!m_wanted)
        return;
    const Json &page = m_api.arc("page:home"), &frags = jget(page, "fragments"), &objects = jget(page, "objects");
    const Json prefs = m_api.state().props.get("prefs");
    Json h = m_api.controller().home();
    if (!h.is_object())
        h = Json::object();
    const std::string profile = jstr(m_api.arc("profileId"));
    if (jstr(h, "profile") != profile)
        h = {{"profile", profile}};   // another profile's Home doesn't stay while this one loads

    for (const Json &p : m_api.arc("profiles"))
        if (jstr(p, "profileId") == profile)
            h["greeting"] = "Hi, " + jstr(p, "name").substr(0, jstr(p, "name").find(' '));
    if (const Json totals = m_browsers.totals(); !totals.empty())
        h["stats"] = totals;

    const Json played = recents("recents"), added = recents("recentlyAdded");
    h["recents"] = {{"played", played}, {"added", added}};
    for (const auto &[name, rows] : {std::pair("recentPlayed", &played), std::pair("recentAdded", &added)}) {
        Json few = Json::array();
        for (const Json &r : *rows)
            if (few.size() < 20 && (jstr(r, "kind") == "album" || jstr(r, "kind") == "track"))
                few.push_back(r);
        h[name] = few;
    }

    // A part that hasn't arrived leaves what was there; one the Core has nothing for (null) empties it.
    const auto part = [&](const char *name, const std::function<void(const Json &)> &fill) {
        if (const std::string type = std::string("page.home.") + name; frags.contains(type))
            fill(frags[type]);
    };
    part("daily_picks", [&](const Json &f) { h["dailyPicks"] = h["dailyPicksBoxes"] = picks(f, objects); });
    part("new_releases_for_you", [&](const Json &f) {
        Json albums = Json::array(), singles = Json::array();
        for (Json &row : rowsOf(jget(f, "albums"), objects, m_markers, prefs)) {
            const int type = jint(row, "type");
            Json &to = type == 1 || type == 5 ? singles : albums;
            if (to.size() < 30)
                to.push_back(std::move(row));
        }
        h["newAlbums"] = albums;
        h["newSingles"] = singles;
    });
    part("your_daily_mixes", [&](const Json &f) {
        Json rows = Json::array();
        for (const Json &m : jget(f, "mixes"))
            rows.push_back(mixRow(m));
        h["mixes"] = rows;
    });
    part("roon_editorial_playlists", [&](const Json &f) {
        Json rows = Json::array();
        for (const Json &p : jget(f, "playlists"))
            if (rows.size() < 20) {
                m_api.keepPlaylist(p);
                rows.push_back({{"key", jget(p, "playlistId")}, {"oid", jget(p, "playlistId")}, {"kind", "playlist"}, {"title", jstr(p, "name")}, {"subtitle", "by " + jstr(p, "curatedBy")},
                                {"image", imageKey(jat(jget(p, "imageUris"), 0))}});
            }
        h["roonPlaylists"] = rows;
    });
    part("recent_listening", [&](const Json &f) {
        const Json &daily = jget(f, "dailyMinutesPlayed"), &weekly = jget(f, "weeklyMinutesPlayed");
        Json weeks = Json::array();
        for (size_t w = 0; w < weekly.size(); ++w) {
            Json days = Json::array();
            for (size_t d = w * 7; d < std::min(daily.size(), w * 7 + 7); ++d)
                days.push_back(jint(daily[d]));
            weeks.push_back({{"minutes", jint(weekly[w])}, {"days", days}});
        }
        h["listening"] = {{"total", jint(f, "totalMinutesPlayed")}, {"maxWeek", jint(f, "maxWeeklyMinutesPlayed")}, {"maxDay", jint(f, "maxDailyMinutesPlayed")}, {"weeks", weeks}};
    });
    part("what_youve_been_listening_to", [&](const Json &f) { h["stats7"] = stats(f, objects); });
    part("your_recent_artists", [&](const Json &f) { h["recentArtists"] = firstRows(rowsOf(jget(f, "artists"), objects, m_markers, prefs), 20); });
    part("genres_for_you", [&](const Json &f) {
        Json rows = Json::array();
        for (const Json &g : jget(f, "genres")) {
            const Json people = rowsOf(jget(g, "artists"), objects, m_markers, prefs);
            std::string image;   // the photo of the first artist that has one
            for (const Json &p : people)
                if (image.empty())
                    image = textOr(p, "banner", jstr(p, "image"));
            rows.push_back({{"name", textOr(jget(g, "localizedGenre"), "localizedName", jstr(g, "genre"))}, {"oid", jget(g, "genre")}, {"image", image}, {"performers", people}});
        }
        h["genresForYou"] = rows;
    });
    const auto stations = [&](const char *name, const char *to) {
        part(name, [&](const Json &f) {
            Json rows = Json::array();
            for (const Json &s : jget(f, "stations"))
                rows.push_back(stationRow(s));
            h["radio"][to] = rows;
        });
    };
    stations("local_stations", "local");
    stations("recently_played_stations", "recent");
    if (h.contains("radio")) {
        Json &radio = h["radio"];
        for (const char *k : {"local", "recent"})
            if (!radio.contains(k))
                radio[k] = Json::array();
        h["stations"] = radio["local"];
        radio["tab"] = radio["recent"].empty() ? "Local" : "Recent";
        radio["recentHeading"] = "Recently played stations";
        radio["localHeading"] = "Popular local stations";
    }
    if (frags.contains("page.home.performing_the_music_of") || frags.contains("page.home.collaborators"))
        h["featured"] = featured(frags, objects);
    m_api.controller().setHome(h);
}

// The lists behind the stats card. Its own request, so the card's period stays.
void Home::statsMore(const std::string &kind, const std::string &period, Reply reply)
{
    if (kind != "artists" && kind != "albums" && kind != "genres")
        return reply(false, "kind must be artists, albums or genres");
    const uint64_t seq = ++m_statsSeq;
    const auto show = [this, seq, kind](const Json &f, const Json &objects) {
        m_api.controller().setHomeStatsMore({{"kind", kind}, {"period", jget(f, "period")}, {"periods", jstringList(jget(f, "validPeriods"))}, {"loading", false}, {"rows", statsRows(f, objects, kind)},
                                             {"max", jint(f, kind == "artists" ? "maxArtistMinutesPlayed" : "maxAlbumMinutesPlayed")}});
    };
    const Json &page = m_api.arc("page:home"), &here = jget(jget(page, "fragments"), "page.home.what_youve_been_listening_to");
    if (here.is_object() && jstr(here, "period") == period) {
        show(here, jget(page, "objects"));
        return reply(true, Json::object());
    }
    m_api.controller().setHomeStatsMore({{"kind", kind}, {"period", period}, {"loading", true}});
    m_library.readPage("home", {{"whatYouveBeenListeningToPeriod", period}}, [this, g = m_life.guard(), seq, kind, period, show, reply](bool ok, const Json &r) {
        if (!g)
            return;
        const Json &f = jget(jget(r, "fragments"), "page.home.what_youve_been_listening_to");
        if (seq == m_statsSeq) {
            if (f.is_object())
                show(f, jget(r, "objects"));
            else
                m_api.controller().setHomeStatsMore({{"kind", kind}, {"period", period}, {"failed", true}});
        }
        reply(ok, ok ? Json::object() : r);
    });
}

} // namespace arc::loomapi
