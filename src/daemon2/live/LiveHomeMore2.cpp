// LiveSource2: the rest of Roon's Home (docs/roon-parity.md backend batch 5, docs/ipc-protocol.md "Home"): every RecentItem kind
// (GetRecentsv2 with the name languages where the Core has it), the whole DailyPicksBox and the day rollover, the localized New
// releases for you, Genres for you, Recommended artists, the listening details dialog (ProfileListening::GetDetails), the
// donut's "Other" slice and the top releases' format line, and recent radio on Home. Reads only.
#include "LiveSource2.h"
#include "LiveRows2.h"
#include "PageProps2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/PageCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Json.h"
#include "base/Locale.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <set>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jget;
using loom::base::jint;
using loom::base::jstr;

namespace {

std::string isoTime(int64_t ticks)
{
    return ticks ? loom::base::dateTimeToJsonString(loom::base::fromDotnetTicks(ticks)) : std::string();
}

// Days from a NullDate to today (local), -1 when the date is unknown.
int daysSince(const Value &nullDate)
{
    const Bytes b = nullDate.toByteArray();
    if (b.empty())
        return -1;
    loom::intern2::BinaryReader r(b);
    const uint32_t n = r.flexInt();
    const loom::base::Date d{int(n >> 16), int((n >> 8) & 255), int(n & 255)};
    if (!d.isValid())
        return -1;
    return int(loom::base::Date::currentDate().toJulianDay() - d.toJulianDay());
}

} // namespace

void live::discoverCaptions(const ObjectGraph &g, Json &shelves)
{
    auto releaseDate = [&g](const Json &row) -> Ymd {
        const RoonObject *a = g.object(loom::base::parseUInt64(jstr(row, "oid")).value_or(0));
        if (!a)
            return {};
        const Ymd d = ymdOf(a->field("ReleaseDate"));
        return d.y > 0 ? d : ymdOf(a->field("OriginalReleaseDate"));
    };
    auto each = [&shelves](const char *key, const std::function<void(Json &)> &fn) {
        if (shelves.contains(key) && shelves[key].is_array())
            for (Json &row : shelves[key])
                fn(row);
    };
    each("mainPerformers", [](Json &r) { r["caption"] = "Featured Artist"; });
    each("collaborators", [](Json &r) { r["caption"] = "Featured Performer"; });
    each("works", [](Json &r) { r["caption"] = "Featured Composition"; });
    each("fromMuchPlayedStyle", [](Json &r) { r["caption"] = "You’ve been listening to a lot of " + jstr(r, "style") + ", try this"; });
    each("blastFromPast", [](Json &r) { r["caption"] = "Blast from your past"; });
    each("releasedInThePast", [&](Json &r) {
        const Ymd d = releaseDate(r);
        r["caption"] = std::string(jstr(r, "period") == "month" ? "Released This Month in " : "Released This Week in ")
                     + (d.y > 0 ? std::to_string(d.y) : std::string());
    });
    each("recentlyImported", [](Json &r) {
        // "Added Today" / "Added Yesterday" / "Added N days ago" by the import day (local).
        const int64_t ms = loom::base::jint64(r, "importedMs");
        if (ms <= 0)
            return;
        const loom::base::Date day = loom::base::DateTime::fromMSecsSinceEpoch(ms).date;
        const int days = int(loom::base::Date::currentDate().toJulianDay() - day.toJulianDay());
        r["daysAgo"] = days;
        r["caption"] = days <= 0 ? std::string("Added Today") : days == 1 ? std::string("Added Yesterday") : std::format("Added {} days ago", days);
    });
    each("recentlyReleased", [&](Json &r) {
        const Ymd d = releaseDate(r);
        const loom::base::Date full{d.y, d.m, d.d};
        if (full.isValid())
            r["caption"] = "Released " + loom::base::localeDateShort(full);
    });
    each("decades", [](Json &r) { r["caption"] = std::format("{}s", jint(r, "decade")); });
    each("hotTracks", [](Json &r) { r["caption"] = "Hot Track"; });
    each("trackCollaborations", [](Json &r) { r["caption"] = "Featured Collaboration"; });
    each("styles", [](Json &r) {
        r["caption"] = "Genre";
        r["genreTitle"] = jstr(r, "genre");
    });
    each("styleDecades", [](Json &r) {
        r["caption"] = "Genre";
        r["genreTitle"] = std::format("{}s {}", jint(r, "decade"), jstr(r, "genre"));
    });
}

struct LiveSource2::HomeMoreState {
    std::map<std::string, uint64_t> roots;   // section -> retained answer
    std::vector<uint64_t> details;           // ProfileListeningDetails (or its DataLists), retained
    int detailsSeq = 0;
    std::unique_ptr<loom::base::Timer> rollover;   // the next local midnight: Daily Picks of the new day
};

LiveSource2::HomeMoreState &LiveSource2::homeMore()
{
    if (!m_homeMore)
        m_homeMore = std::make_shared<HomeMoreState>();
    return *m_homeMore;
}

// Home's other sections, next to loadHome's: each only when the Core says it has it (brooexposure_BROKERLibrary
// property_get_supports_*), as Roon's Home asks.
void LiveSource2::loadHomeMore()
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    HomeMoreState &h = homeMore();
    const ObjectGraph &g = m_session->graph();
    const RoonObject *lib = g.first("Library");
    const uint64_t library = m_session->serviceOid("Library");
    const auto life = m_life.guard();
    auto keep = [this, life, gen = m_homeGen](const std::string &section) {
        return [this, life, gen, section](const CallResult &r) {
            if (!life || gen != m_homeGen || !r.success)
                return;
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            if (!v.isRef())
                return;
            HomeMoreState &hm = homeMore();
            if (const auto old = hm.roots.find(section); old != hm.roots.end() && old->second)
                m_session->release(old->second);
            hm.roots[section] = v.refOid();
            m_session->retain(v.refOid());
            homeChanged();
        };
    };
    std::vector<std::string> languages = m_roon.enabledNameLanguages();
    languages.push_back(">en");
    if (lib && lib->field("SupportsOneBoxGenresForYou").toBool()) {
        const Call c = calls::getOneBoxGenresForYou(m_session->profileId());
        m_session->call(library, c.service, c.method, c.types, c.args, keep("genresForYou"), 20000);
    }
    if (lib && lib->field("SupportsOneBoxRecommendedPerformers").toBool()) {
        const Call c = calls::getOneBoxRecommendedPerformers(m_session->profileId(), languages);
        m_session->call(library, c.service, c.method, c.types, c.args, keep("recommendedArtists"), 20000);
    }
    // Daily Picks of a Home left open: ask again when the local day changes (Roon's dp_last_day / dp_date_tick, inferred
    // from the names). One timer to the next midnight, re-armed by every loadHome.
    if (!h.rollover)
        h.rollover = std::make_unique<loom::base::Timer>(m_loop);
    h.rollover->stop();
    h.rollover->setSingleShot(true);
    {
        const loom::base::DateTime now = loom::base::DateTime::currentDateTime();
        const int secondsToday = now.hour * 3600 + now.minute * 60 + now.second;
        const int left = std::max(1, 24 * 3600 - secondsToday) + 5;
        h.rollover->setCallback([this, life] {
            if (life)
                loadHome();
        });
        h.rollover->start(left * 1000);
    }
}

void LiveSource2::resetHomeMore()
{
    HomeMoreState &h = homeMore();
    if (m_session)
        for (const auto &[section, oid] : h.roots)
            if (oid)
                m_session->release(oid);
    h.roots.clear();
}

// Added into the home prop by buildHome (same object, more keys): recents of every kind, the whole Daily Picks boxes, genres for
// you, recommended artists, the donut with its Other slice, the top releases' format line and library mark, recent radio.
void LiveSource2::buildHomeMore(Json &home, bool *complete)
{
    const ObjectGraph &g = m_session->graph();
    const uint64_t common = homeKey();
    auto rootOf = [&](const std::string &section) -> uint64_t {
        const auto it = m_homeRoots.find(section);
        return it == m_homeRoots.end() ? 0 : it->second;
    };
    auto keyOf = [&](const std::string &section) { return (common * 31 + rootOf(section)) * 31 + g.revision(rootOf(section)); };
    // A key of Home: as it was just made, or as it is.
    auto homeValue = [&](const char *key) -> const Json & { return home.contains(key) ? home[key] : jget(m_roon.props().get("home"), key); };
    auto rootItems = [&](const std::string &section) -> const ValueList & {
        static const ValueList none;
        const auto it = m_homeRoots.find(section);
        const RoonObject *o = it == m_homeRoots.end() ? nullptr : g.object(it->second);
        return o ? o->items : none;
    };
    // HM-05: RecentItem {DataType, Type, Time, Count, Album | Track | Performer | Work | Channel | Tag | Playlist | Genre | Text}.
    homePart("recents", (keyOf("recentPlayed") * 31 + keyOf("recentAdded")) * 31 + uint64_t(m_homeParts["stations"].builds), complete,
             [&](bool &complete) {
        Json recents = Json::object();
        Json stations = Json::array();
        std::set<std::string> stationKeys;
        for (const std::string section : {"recentPlayed", "recentAdded"}) {
            if (!m_homeRoots.contains(section))
                continue;
            Json rows = Json::array();
            for (const Value &it : rootItems(section)) {
                Json row;
                const RoonObject *o = nullptr;
                if ((o = g.object(it["Album"].refOid()))) {
                    if (o->str("Title").empty()) { complete = false; continue; }
                    row = albumCard(g, *o);
                    row["kind"] = o->field("Type").toInt() == 7 ? "show" : "album";
                } else if ((o = g.object(it["Track"].refOid()))) {
                    if (o->str("Title").empty()) { complete = false; continue; }
                    row = trackRow(g, *o);
                    row.erase("_incomplete");
                    row["kind"] = "track";
                } else if ((o = g.object(it["Performer"].refOid()))) {
                    if (o->str("Name").empty()) { complete = false; continue; }
                    row = personRow(g, *o);
                } else if ((o = g.object(it["Work"].refOid()))) {
                    if (o->str("Title").empty()) { complete = false; continue; }
                    row = workCard(g, *o);
                    row["kind"] = "work";
                } else if ((o = g.object(it["Playlist"].refOid()))) {
                    if (o->str("Name").empty()) { complete = false; continue; }
                    row = Json::object({{"oid", std::to_string(o->oid)}, {"kind", "playlist"}, {"title", o->str("Name")},
                                        {"image", firstImage(g, *o)}});
                } else if ((o = g.object(it["Tag"].refOid()))) {
                    if (o->str("Name").empty()) { complete = false; continue; }
                    row = Json::object({{"oid", std::to_string(o->oid)}, {"key", loom::base::toHex(o->field("TagId").toByteArray())},
                                        {"kind", "tag"}, {"title", o->str("Name")}});
                } else if ((o = g.object(it["Channel"].refOid()))) {
                    if (o->str("Name").empty()) { complete = false; continue; }
                    row = stationRow(g, *o);
                    if (stationKeys.insert(jstr(row, "key")).second)
                        stations.push_back(row);
                } else if ((o = g.object(it["Genre"].refOid()))) {
                    if (o->str("Name").empty()) { complete = false; continue; }
                    row = Json::object({{"oid", std::to_string(o->oid)}, {"kind", "genre"}, {"title", o->str("Name")},
                                        {"key", o->str("Name")}, {"image", imageKeyOf(g, *o)}});
                } else {
                    continue;   // searches (Text) are the search page's recents
                }
                row["recentType"] = it["Type"].toString();   // play | radio | add_to_library
                row["dataType"] = it["DataType"].toString();
                row["recentId"] = std::to_string(it["RecentId"].toLongLong());
                row["time"] = isoTime(it["Time"].toLongLong());
                row["count"] = it["Count"].toInt();
                rows.push_back(std::move(row));
            }
            recents[section == "recentPlayed" ? "played" : "added"] = std::move(rows);
        }
        home["recents"] = std::move(recents);
        // HM-30: the Radio card's tabs. "Recent" (recently played stations) is the default when there are any, else "Local".
        Json radio = Json::object();
        radio["recent"] = stations;
        radio["local"] = homeValue("stations").is_array() ? homeValue("stations") : Json::array();
        radio["tab"] = stations.empty() ? "Local" : "Recent";
        radio["recentHeading"] = "Recently played stations";
        radio["localHeading"] = "Popular local stations";
        home["radio"] = std::move(radio);
    });
    // HM-09 / HM-10 / HM-12: the whole DailyPicksBox. Reason lines are the Core's Reason; a new release says how old it is.
    if (m_homeRoots.contains("dailyPicks")) {
        homePart("dailyPicksBoxes", keyOf("dailyPicks"), complete, [&](bool &complete) {
        Json boxes = Json::array();
        for (const Value &b : rootItems("dailyPicks")) {
            auto albums = [&](const char *field) {
                Json rows = Json::array();
                for (const RoonObject *a : g.resolveItems(g.object(b[field].refOid()))) {
                    if (a->str("Title").empty()) {
                        complete = false;
                        continue;
                    }
                    Json row = albumCard(g, *a);
                    const int days = daysSince(a->field("ReleaseDate"));
                    row["releaseDays"] = days;
                    rows.push_back(std::move(row));
                }
                return rows;
            };
            Json performers = Json::array();
            for (const RoonObject *p : g.resolveItems(g.object(b["Performers"].refOid()))) {
                if (p->str("Name").empty()) {
                    complete = false;
                    continue;
                }
                performers.push_back(personRow(g, *p));
            }
            Json tracks = Json::array();
            for (const RoonObject *t : g.resolveItems(g.object(b["Tracks"].refOid()))) {
                if (t->str("Title").empty()) {
                    complete = false;
                    continue;
                }
                Json row = trackRow(g, *t);
                row.erase("_incomplete");
                tracks.push_back(std::move(row));
            }
            Json box = Json::object();
            box["id"] = loom::base::toHex(b["ObjectId"].toByteArray());
            box["oneBoxType"] = b["OneBoxType"].toString();   // album_with_albums new_release performer_with_performers ...
            box["itemType"] = b["ItemType"].toString();
            box["reason"] = b["Reason"].toString();
            box["date"] = b["GeneratedForDate"].toString();
            box["albums"] = albums("Albums");
            box["displayAlbums"] = albums("DisplayAlbums");
            box["performers"] = std::move(performers);
            box["tracks"] = std::move(tracks);
            Json genres = Json::array(), artists = Json::array();
            if (const RoonObject *gl = g.object(b["Genres"].refOid()))
                for (const Value &x : gl->items)
                    genres.push_back(x.toString());
            if (const RoonObject *al = g.object(b["DisplayArtists"].refOid()))
                for (const Value &x : al->items)
                    artists.push_back(x.toString());
            box["genres"] = std::move(genres);
            box["displayArtists"] = std::move(artists);
            if (const RoonObject *sa = g.object(b["SeedAlbum"].refOid()))
                box["seedAlbum"] = albumCard(g, *sa);
            if (const RoonObject *sp = g.object(b["SeedPerformer"].refOid()))
                box["seedPerformer"] = personRow(g, *sp);
            // "New release today" / "New release 1 day ago" / "New release N days ago" (release_date of the first album).
            if (box["oneBoxType"] == "new_release" && !box["albums"].empty()) {
                const int days = jint(box["albums"][0], "releaseDays");
                box["releaseLine"] = days < 0 ? std::string() : days == 0 ? std::string("New release today")
                                   : days == 1 ? std::string("New release 1 day ago") : std::format("New release {} days ago", days);
            }
            box["viewAllTitle"] = std::format("Your Daily Picks ({})", box["albums"].size());
            boxes.push_back(std::move(box));
        }
        home["dailyPicksBoxes"] = std::move(boxes);
        });
    }
    // HM-25: the donut's legend with Roon's "Other" slice; HM-28: the top releases' format line and library mark.
    if (homeValue("stats7").is_object()) {
        homePart("stats7More", keyOf("stats7") * 31 + uint64_t(m_homeParts["stats7"].builds), complete, [&](bool &) {
        Json s = homeValue("stats7");
        const auto it = m_homeRoots.find("stats7");
        if (const RoonObject *st = it == m_homeRoots.end() ? nullptr : g.object(it->second)) {
            Json all = Json::array();
            if (const RoonObject *l = g.object(st->ref("Genres")))
                for (const Value &hi : l->items)
                    if (const RoonObject *o = g.object(hi["Value"].refOid()))
                        all.push_back(Json::object({{"title", o->str("Name")}, {"minutes", hi["Count"].toInt()}}));
            // profile_stats_limit_genres: the first five by time, the rest as one "Other" slice (the limit is inferred).
            constexpr size_t kShown = 5;
            Json donut = Json::array();
            int other = 0;
            for (size_t i = 0; i < all.size(); ++i) {
                if (i < kShown || all.size() == kShown + 1)
                    donut.push_back(all[i]);
                else
                    other += jint(all[i], "minutes");
            }
            if (other > 0)
                donut.push_back(Json::object({{"title", "Other"}, {"minutes", other}, {"isOther", true}}));
            s["genresDonut"] = std::move(donut);
            s["isProfileEmpty"] = st->field("IsProfileEmpty").toBool();
            Json albums = jget(s, "albums").is_array() ? s["albums"] : Json::array();
            if (const RoonObject *l = g.object(st->ref("TopAlbums"))) {
                size_t i = 0;
                for (const Value &hi : l->items) {
                    const RoonObject *a = g.object(hi["Value"].refOid());
                    if (!a || i >= albums.size())
                        break;
                    albums[i]["inLibrary"] = a->field("LibraryAlbumId").isValid() && a->field("LibraryAlbumId").toULongLong() != 0;
                    if (const RoonObject *fmt = g.object(a->ref("AlbumFormat")))
                        albums[i]["formatLine"] = fmt->str("FormatString");
                    ++i;
                }
                s["albums"] = std::move(albums);
            }
        }
        home["stats7"] = std::move(s);
        }, true);
    }
    // HM-34: Genres for you (OneBox_GenreForYou {Genre, Performers}); HM-35: Recommended artists (PerformerWithExtras).
    const HomeMoreState &hm = homeMore();
    if (const auto it = hm.roots.find("genresForYou"); it != hm.roots.end()) {
        homePart("genresForYou", common * 31 + it->second, complete, [&](bool &complete) {
        Json rows = Json::array();
        if (const RoonObject *l = g.object(it->second))
            for (const Value &x : l->items) {
                const RoonObject *genre = g.object(x["Genre"].refOid());
                if (!genre || genre->str("Name").empty()) {
                    complete = false;
                    continue;
                }
                Json people = Json::array();
                const RoonObject *performers = g.object(x["Performers"].refOid());
                for (const RoonObject *p : g.resolveItems(performers))
                    if (!p->str("Name").empty())
                        people.push_back(personRow(g, *p));
                if (performers && people.size() < performers->items.size())
                    complete = false;
                // The shelf's genre is a GenreLite, which has no picture: the tile shows the photo of the first artist
                // that has one (Core LibraryGenreUtils.ComputeImage, ARC GenresForYouTile).
                std::string image;
                for (const Json &p : people)
                    if (image = jstr(p, "banner"); !image.empty())
                        break;
                rows.push_back(Json::object({{"name", genre->str("Name")}, {"oid", std::to_string(genre->oid)},
                                             {"image", image}, {"performers", people}}));
            }
        home["genresForYou"] = std::move(rows);
        });
    }
    if (const auto it = hm.roots.find("recommendedArtists"); it != hm.roots.end()) {
        homePart("recommendedArtists", common * 31 + it->second, complete, [&](bool &complete) {
        Json rows = Json::array();
        if (const RoonObject *l = g.object(it->second))
            for (const Value &w : l->items) {
                const RoonObject *p = g.object(w["Performer"].refOid());
                if (!p || p->str("Name").empty()) {
                    complete = false;
                    continue;
                }
                Json row = personRow(g, *p);
                std::vector<std::string> like;
                if (const RoonObject *touch = g.object(w["Touchstones"].refOid()))
                    for (const Value &t : touch->items)
                        if (!t.toString().empty() && like.size() < 3)
                            like.push_back(t.toString());
                row["touchstones"] = like;
                if (!like.empty())
                    row["subtitle"] = "If you like " + (like.size() == 1 ? like[0]
                                                       : like.size() == 2 ? like[0] + " and " + like[1]
                                                                          : like[0] + ", " + like[1] + ", and " + like[2]);
                rows.push_back(std::move(row));
            }
        home["recommendedArtists"] = std::move(rows);
        });
    }
}

bool LiveSource2::handleHomeMoreCommand(const std::string &command, const Json &args)
{
    // listeningDetails {first, last, tab?}: dialog_profile_listening_details for a span of the calendar (day indexes into
    // ProfileListening.DailyPlayTimeMinutes) -> prop listeningDetails. listeningDetailsClear closes it.
    if (command != "listeningDetails" && command != "listeningDetailsClear")
        return false;
    HomeMoreState &h = homeMore();
    const int seq = ++h.detailsSeq;
    if (m_session)
        for (uint64_t o : h.details)
            m_session->release(o);
    h.details.clear();
    if (command == "listeningDetailsClear" || !m_session || m_session->state() != Session::State::Ready) {
        pset(m_roon, "listeningDetails", Json::object());
        return true;
    }
    const auto it = m_homeRoots.find("listening");
    const uint64_t listening = it == m_homeRoots.end() ? 0 : it->second;
    const int first = jint(args, "first"), last = jint(args, "last");
    const std::string tab = loom::base::jstrOr(args, "tab", "Genres");
    if (!listening) {
        pset(m_roon, "listeningDetails", Json::object({{"status", "NotLoaded"}}));
        return true;
    }
    pset(m_roon, "listeningDetails", Json::object({{"first", first}, {"last", last}, {"tab", tab}, {"loading", true}}));
    const Call c = calls::profileListeningDetails(first, last);
    const auto life = m_life.guard();
    m_session->call(listening, c.service, c.method, c.types, c.args, [this, life, seq, first, last, tab](const CallResult &r) {
        if (!life || seq != homeMore().detailsSeq)
            return;
        // ProfileListeningDetails is a value type (Roon_Broker_Api_ProfileListeningDetails_Adapter): the Core answers it
        // inline (GetObject marker 1), its DataList members are references to pushed collections.
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        if (!v.isMap() && !v.isRef()) {
            pset(m_roon, "listeningDetails", Json::object({{"first", first}, {"last", last}, {"tab", tab}, {"loading", false},
                                                           {"status", r.success ? "NotFound" : r.status}}));
            return;
        }
        std::vector<uint64_t> held;
        if (v.isRef())
            held.push_back(v.refOid());
        else
            for (const char *f : {"Genres", "TopPerformers", "TopAlbums"})
                if (const Value &l = v.get(f); l.isRef())
                    held.push_back(l.refOid());
        for (uint64_t o : held)
            m_session->retain(o);
        homeMore().details = std::move(held);
        untilComplete([this, life, seq, first, last, tab, v] {
            if (!life || seq != homeMore().detailsSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *obj = v.isRef() ? g.object(v.refOid()) : nullptr;
            if (v.isRef() && (!obj || !obj->loaded))
                return false;
            auto field = [&](const char *name) -> Value { return obj ? obj->field(name) : v.get(name); };
            auto refOf = [&](const char *name) -> uint64_t { const Value f = field(name); return f.isRef() ? f.refOid() : 0; };
            bool complete = true;
            auto hist = [&](const char *name, int kind) {
                Json rows = Json::array();
                const RoonObject *l = g.object(refOf(name));
                if (refOf(name) && (!l || !l->loaded)) {
                    complete = false;
                    return rows;
                }
                static const ValueList none;
                for (const Value &hi : l ? l->items : none) {
                    const RoonObject *o = g.object(hi["Value"].refOid());
                    if (!o || (o->str("Name").empty() && o->str("Title").empty())) {
                        complete = false;
                        continue;
                    }
                    Json row = kind == 0 ? Json::object({{"title", o->str("Name")}, {"key", o->str("Name")}, {"oid", std::to_string(o->oid)}})
                             : kind == 1 ? personRow(g, *o) : albumCard(g, *o);
                    row["minutes"] = hi["Count"].toInt();
                    rows.push_back(row);
                }
                return rows;
            };
            // Header (time_span_type): "Since " + date, the date alone, or "Week of " + date; the range in month / day.
            const std::string span = field("TimeSpanType").toString();
            const loom::base::DateTime a = loom::base::fromDotnetTicks(field("FirstDay").toLongLong());
            const loom::base::DateTime b = loom::base::fromDotnetTicks(field("LastDay").toLongLong() - 864000000000LL);   // the day after the last one
            const std::string firstDay = loom::base::localeDateFormat(a.date, "MMMM d, yyyy");
            const std::string header = span == "since" ? "Since " + firstDay : span == "weekof" ? "Week of " + firstDay : firstDay;
            Json out = Json::object();
            out["first"] = first;
            out["last"] = last;
            out["tab"] = tab;
            out["loading"] = !complete;
            out["status"] = "ok";
            out["timeSpanType"] = span;
            out["header"] = header;
            out["range"] = loom::base::localeDateFormat(a.date, "M/d") + " - " + loom::base::localeDateFormat(b.date, "M/d");
            out["firstDay"] = loom::base::dateTimeToJsonString(a);
            out["lastDay"] = loom::base::dateTimeToJsonString(b);
            out["genres"] = hist("Genres", 0);
            out["performers"] = hist("TopPerformers", 1);
            out["albums"] = hist("TopAlbums", 2);
            out["maxPerformer"] = field("MaxPerformerPlayTimeMinutes").toInt();
            out["maxAlbum"] = field("MaxAlbumPlayTimeMinutes").toInt();
            pset(m_roon, "listeningDetails", out);
            return complete;
        }, 20);
    }, 20000);
    return true;
}

} // namespace loom::daemon2
