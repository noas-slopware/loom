// LiveSource2: discovery features: search autocomplete (Library::UnifiedAutocomplete), the seek bar waveform
// (Zone.WaveformData), Essentials and upcoming concerts on artist pages, Roon Radio feedback, and Live Radio
// (local stations, recently played, edit station). Port of src/daemon/LiveDiscover.cpp. See docs/ipc-protocol.md
// "Search autocomplete", "Waveform", "Artist extras", "Roon Radio feedback" and "Live Radio". Qobuz / KKBOX / nugs
// shelves live in loadShelf.
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/GapCalls.h"
#include "roon2/intern/ProfileData.h"
#include "roon2/intern/Session.h"
#include "roon2/intern/Wire.h"

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <format>
#include <optional>
#include <set>
#include <utility>

namespace loom::daemon2 {

using namespace loom::intern2;
using namespace loom::daemon2::live;
using loom::base::Bytes;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jboolOr;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;
using loom::base::jstrOr;
using loom::base::jstringList;
using loom::base::juint64;

namespace {

std::vector<std::string> stringsIn(const ObjectGraph &g, const Value &blob)
{
    std::vector<std::string> out;
    for (const Value &s : g.decodeInlineList(blob.toByteArray(), PropType::String))
        if (!s.toString().empty())
            out.push_back(s.toString());
    return out;
}

// QVariantMap::value(key): an invalid Value when absent.
const Value &vget(const ValueMap &m, const std::string &key)
{
    static const Value none;
    const auto it = m.find(key);
    return it == m.end() ? none : it->second;
}

// NullDate blob -> "YYYY-MM-DD" (month and day optional).
std::string dateText(const Value &v)
{
    const Bytes b = v.toByteArray();
    if (b.empty())
        return {};
    BinaryReader r(b);
    const uint32_t n = r.flexInt();
    const int y = int(n >> 16), m = int((n >> 8) & 0xff), d = int(n & 0xff);
    if (!r.ok() || y <= 0)
        return {};
    std::string s = std::format("{:04d}", y);
    if (m)
        s += std::format("-{:02d}", m);
    if (m && d)
        s += std::format("-{:02d}", d);
    return s;
}

Json concerts(const ObjectGraph &g, const Value &blob)
{
    Json out = Json::array();
    for (const Value &e : g.decodeInlineList(blob.toByteArray())) {
        out.push_back(Json{{"id", e.get("Id").toInt()}, {"name", e.get("Name").toString()},
                           {"artists", stringsIn(g, e.get("Artists"))}, {"type", e.get("Type").toString()},
                           {"url", e.get("Url").toString()}, {"date", dateText(e.get("Date"))},
                           {"endDate", dateText(e.get("EndDate"))}, {"venue", e.get("Venue").toString()},
                           {"location", e.get("Location").toString()}, {"distance", e.get("Distance").toDouble()},
                           {"canceled", e.get("Canceled").toBool()}});
    }
    return out;
}

} // namespace

bool LiveSource2::handleDiscoverCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{
        "searchSuggest", "searchSuggestClear", "artistExtrasLoad", "essentialsHide",
        "radioFeedback", "radioThumbDown", "liveRadioLanguages", "liveRadioStationEdit",
        "liveRadioStationSave", "liveRadioStationClose",
    };
    if (!mine.contains(command))
        return false;
    if (command == "searchSuggestClear") {
        ++m_suggestSeq;
        for (uint64_t o : std::exchange(m_suggestHeld, {}))
            if (m_session)
                m_session->release(o);
        m_roon.setSearchSuggest(Json::object());
        return true;
    }
    if (command == "liveRadioStationClose") {
        for (uint64_t o : std::exchange(m_stationHeld, {}))
            if (m_session)
                m_session->release(o);
        m_stationReceived.clear();
        if (m_liveRadio.is_object())
            m_liveRadio.erase("stationEdit");
        m_roon.setLiveRadio(m_liveRadio);
        return true;
    }
    if (!m_session || m_session->state() != Session::State::Ready)
        return true;
    const ObjectGraph &g = m_session->graph();
    const auto alive = m_life.guard();

    if (command == "searchSuggest") {
        suggest(jstr(args, "terms"));
    } else if (command == "artistExtrasLoad") {
        loadArtistExtras(jstr(args, "key"));
    } else if (command == "essentialsHide") {
        // Roon's "Hide Essentials for this artist" / "Show Essentials for this artist": the artist page's own performer, or
        // (loomd2) the item menu's `performer`.
        const uint64_t performer = juint64(args, "performer") ? juint64(args, "performer") : m_artistOid;
        if (!performer)
            return true;
        const Call c = calls::setDiscoveryStripHidden(m_session->profileId(), performer, jboolOr(args, "hidden", true));
        m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (alive && !r.success)
                m_roon.notify(std::format("Roon couldn't change Essentials for this artist ({}).", r.status));
        }, 15000);
    } else if (command == "radioFeedback" || command == "radioThumbDown") {
        // The current radio item (a queue row): Swim::Feedback(item, key) / Swim::ThumbsDown(item), no callback.
        const RoonObject *zone = internalZone();
        const uint64_t swim = zone ? zone->ref("Swim") : 0;
        const uint64_t item = juint64(args, "id");
        if (!swim || !item || !g.object(item))
            return true;
        static const std::set<std::string> keys{"dislike", "not_right_now", "bad_for_seed", "bad_for_radio", "holiday"};
        const std::string key = jstr(args, "key");
        if (command == "radioFeedback" && !keys.contains(key))
            return true;
        const Call c = command == "radioFeedback" ? calls::swimFeedback(item, key) : calls::swimThumbsDown(item);
        m_session->callNoReply(swim, c.service, c.method, c.types, c.args);
        m_roon.notify("Got it! your feedback helps improve Roon");
    } else if (command == "liveRadioLanguages") {
        const bool popular = jstr(args, "ordering") == "popular";
        std::optional<int> radius;
        if (!popular)
            radius = jhas(args, "radius") ? jint(args, "radius") : 100;
        const Call c = calls::radioBrowseLanguages(m_session->remoting(), m_session->profileId(), popular ? 0 : 1, radius);
        m_session->call(m_session->serviceOid("Radio"), c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive || !r.success)
                return;
            const Value v = m_session->graph().decodeReturnValue(r.payload);
            const uint64_t list = v.refOid();
            if (!list)
                return;
            m_session->retain(list);
            untilComplete([this, list] {
                const RoonObject *l = m_session->graph().object(list);
                if (!l || !l->loaded)
                    return false;
                std::vector<std::string> langs;
                for (const Value &s : l->items)
                    if (!s.toString().empty())
                        langs.push_back(s.toString());
                m_liveRadio["languages"] = langs;
                m_roon.setLiveRadio(m_liveRadio);
                m_session->release(list);
                return true;
            }, 10);
        }, 15000);
    } else if (command == "liveRadioStationEdit") {
        const Bytes id = loom::base::fromHex(jstr(args, "key"));
        if (id.empty())
            return true;
        const Call c = calls::radioGetChannelData(id);
        m_session->call(m_session->serviceOid("Radio"), c.service, c.method, c.types, c.args, [this, alive](const CallResult &r) {
            if (!alive)
                return;
            ValueMap m = r.success ? m_session->graph().decodeReturnValue(r.payload).toMap() : ValueMap();
            if (m.empty()) {
                m_roon.notify(std::format("Roon didn't send the station ({}).", r.status));
                return;
            }
            m.erase("$type");
            for (uint64_t o : std::exchange(m_stationHeld, {}))
                m_session->release(o);
            const Value img = vget(m, "Image");
            if (img.isRef() && img.refOid()) {
                m_session->retain(img.refOid());
                m_stationHeld.push_back(img.refOid());
            }
            m_stationReceived = m;
            const ObjectGraph &g = m_session->graph();
            m_liveRadio["stationEdit"] = Json{
                {"key", loom::base::toHex(vget(m, "ChannelId").toByteArray())},
                {"name", vget(m, "Name").toString()}, {"description", vget(m, "Description").toString()},
                {"website", vget(m, "Website").toString()}, {"location", vget(m, "Location").toString()},
                {"frequency", vget(m, "Frequency").toString()}, {"band", vget(m, "Band").toString()},
                {"languages", stringsIn(g, vget(m, "Languages"))}, {"urls", stringsIn(g, vget(m, "MediaUrls"))}};
            m_roon.setLiveRadio(m_liveRadio);
        }, 15000);
    } else if (command == "liveRadioStationSave") {
        // The received ChannelData with name / description / website / urls replaced (the client's CreateOrEdit).
        if (m_stationReceived.empty() || loom::base::toHex(vget(m_stationReceived, "ChannelId").toByteArray()) != jstr(args, "key"))
            return true;
        Json changes = Json::object();
        for (const auto &[arg, member] : {std::pair{"name", "Name"}, std::pair{"description", "Description"}, std::pair{"website", "Website"}})
            if (jhas(args, arg))
                changes[member] = loom::base::trimmed(jstr(args, arg));
        if (jhas(args, "urls")) {
            const std::vector<std::string> urls = jstringList(jget(args, "urls"));
            for (const std::string &u : urls)
                if (!u.starts_with("http://") && !u.starts_with("https://")) {
                    m_roon.notify("Please enter a valid HTTP or HTTPS URL");
                    return true;
                }
            changes["MediaUrls"] = urls;
        }
        if (loom::base::jstrOr(changes, "Name", "x").empty())
            return true;
        const Call c = calls::radioEditStation(m_session->remoting(), m_stationReceived, changes);
        const std::string key = jstr(args, "key");
        m_session->call(m_session->serviceOid("Radio"), c.service, c.method, c.types, c.args, [this, alive, key](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success) {
                m_roon.notify(std::format("Roon couldn't save the station ({}).", r.status));
                return;
            }
            m_roon.notify("Saved.");
            loadList("myliveradio", Json::object());
        }, 20000);
    }
    return true;
}

// ---- search autocomplete -------------------------------------------------------------------------------------

// searchSuggest {terms, state: "Complete"|"Timeout"|"Error"|"Cancelled", notice, loading, rows: [{kind: text|artist|album|track|work|tag|
// playlist|genre, title, subtitle, image, key, oid, local, ...}]}. The Core drops a request that has the same CancelKey
// as a newer one, so every call of this run shares one.
void LiveSource2::suggest(const std::string &terms)
{
    const std::string t = loom::base::trimmed(terms);
    const int seq = ++m_suggestSeq;
    for (uint64_t o : std::exchange(m_suggestHeld, {}))
        m_session->release(o);
    if (t.empty()) {
        m_roon.setSearchSuggest(Json::object());
        return;
    }
    if (m_cancelKey.empty())
        m_cancelKey = loom::base::uuidV4();
    const Json previous = m_roon.searchSuggest();
    m_roon.setSearchSuggest(Json{{"terms", t}, {"loading", true}, {"rows", jget(previous, "rows")}});
    const Call c = calls::unifiedAutocomplete(m_session->remoting(), m_session->profileId(), t, 8, showHidden(), m_cancelKey, 8000);
    const auto alive = m_life.guard();
    m_session->call(m_session->serviceOid("Library"), c.service, c.method, c.types, c.args, [this, alive, seq, t](const CallResult &r) {
        if (!alive || seq != m_suggestSeq)
            return;
        const ObjectGraph &g = m_session->graph();
        const ValueMap res = r.success ? g.decodeReturnValue(r.payload).toMap() : ValueMap();
        if (res.empty()) {
            m_roon.setSearchSuggest(Json{{"terms", t}, {"state", "Error"},
                                         {"notice", "Can't connect to Roon Search."}, {"rows", Json::array()}});
            return;
        }
        const int st = vget(res, "SearchResultState").toInt();   // Complete 0, Timeout 1, Error 2, Cancelled 3
        const std::string state = st == 1 ? "Timeout" : st == 2 ? "Error" : st == 3 ? "Cancelled" : "Complete";
        const std::string notice = st == 1 ? "Can't connect to Roon Search. Library results only."
                                 : st == 2 ? "Can't connect to Roon Search." : std::string();
        const uint64_t list = vget(res, "AutocompleteResults").refOid();
        if (list) {
            m_session->retain(list);
            m_suggestHeld.push_back(list);
        }
        untilComplete([this, alive, seq, t, list, state, notice] {
            if (!alive || seq != m_suggestSeq)
                return true;
            const ObjectGraph &g = m_session->graph();
            const RoonObject *l = list ? g.object(list) : nullptr;
            bool complete = !list || (l && l->loaded);
            Json rows = Json::array();
            auto objectOf = [&](const Value &v) -> const RoonObject * { return v.isRef() ? g.object(v.refOid()) : nullptr; };
            static const ValueList noItems;
            for (const Value &a : l ? l->items : noItems) {
                const bool local = a.get("IsLocal").toBool();
                auto add = [&](Json row, const RoonObject *o, const char *kind) {
                    if (!o || !o->loaded || !liveHasName(*o)) {
                        complete = false;
                        return;
                    }
                    row["suggestKind"] = std::string(kind);
                    row["local"] = local;
                    row["score"] = a.get("Score").toDouble();
                    rows.push_back(std::move(row));
                };
                for (const std::string &q : stringsIn(g, a.get("Queries")))
                    rows.push_back(Json{{"suggestKind", "text"}, {"kind", "text"}, {"title", q}, {"local", local}});
                if (const RoonObject *o = objectOf(a.get("Performer")))
                    add(liveArtistRow(g, *o), o, "artist");
                else if (const RoonObject *o2 = objectOf(a.get("Album")))
                    add(liveAlbumRow(g, *o2), o2, "album");
                else if (const RoonObject *o3 = objectOf(a.get("Track")))
                    add(liveTrackRow(g, *o3), o3, "track");
                else if (const RoonObject *o4 = objectOf(a.get("Work")))
                    add(liveWorkRow(g, *o4), o4, "work");
                else if (const RoonObject *o5 = objectOf(a.get("Tag")))
                    add(Json{{"kind", "tag"}, {"key", loom::base::toHex(o5->field("TagId").toByteArray())},
                             {"oid", std::to_string(o5->oid)}, {"title", o5->str("Name")}}, o5, "tag");
                else if (const RoonObject *o6 = objectOf(a.get("Playlist")))
                    add(Json{{"kind", "playlist"}, {"oid", std::to_string(o6->oid)},
                             {"key", loom::base::toHex(o6->field("PlaylistId").toByteArray())},
                             {"title", o6->str("Name")}}, o6, "playlist");
                else if (const RoonObject *o7 = objectOf(a.get("Genre")))
                    add(Json{{"kind", "genre"}, {"key", o7->str("Name")},
                             {"oid", std::to_string(o7->oid)}, {"title", o7->str("Name")}}, o7, "genre");
            }
            m_roon.setSearchSuggest(Json{{"terms", t}, {"state", state}, {"notice", notice},
                                         {"loading", !complete}, {"rows", rows}});
            return complete;
        }, 10);
    }, 12000);
}

// ---- waveform --------------------------------------------------------------------------------------------------

// waveform {available, points: [0..255 x 2000]}: Zone.WaveformData (DataList<int>) of the selected zone's playing track.
// It arrives and is replaced by object updates; the zone's own once-a-second position updates don't republish it.
void LiveSource2::publishWaveform()
{
    const RoonObject *zone = internalZone();
    const ObjectGraph *g = m_session ? &m_session->graph() : nullptr;
    const uint64_t list = zone ? zone->ref("WaveformData") : 0;
    const RoonObject *l = g && list ? g->object(list) : nullptr;
    const int count = l && l->loaded ? int(l->items.size()) : 0;
    if (list == m_waveList && count == m_waveCount)
        return;
    m_waveList = list;
    m_waveCount = count;
    Json points = Json::array();
    if (count > 0)
        for (const Value &v : l->items)
            if (!v.isRef())
                points.push_back(std::clamp(v.toInt(), 0, 255));
    m_roon.setWaveform(Json{{"available", !points.empty()}, {"points", points}});
}

// ---- artist page extras ----------------------------------------------------------------------------------------

// artistExtras {key, essentials:{supported, loading, failed, expiresMs, items:[{image, track, album, year, clipUrl, clipLengthMs,
// sharer, collection, roonTrackId, dropId, dropTrackId}], forYou:{count, headline, tracks:[...]}}, concerts:{loading, featured, all}}.
void LiveSource2::loadArtistExtras(const std::string &key)
{
    const uint64_t id = loom::base::parseUInt64(key).value_or(0);
    if (!id || !m_session || m_session->state() != Session::State::Ready)
        return;
    m_extrasKey = key;
    m_extras = Json{{"key", key},
                    {"essentialsHidden", [&] {
                         const RoonObject *p = m_artistOid ? m_session->graph().object(m_artistOid) : nullptr;
                         return p && p->field("PerformerId").toULongLong() == id
                             && profileFlag(p->field("IsDiscoveryStripHidden"), m_session->profileId());
                     }()},
                    {"essentials", Json{{"loading", true}}},
                    {"concerts", Json{{"loading", true}}}};
    m_roon.setArtistExtras(m_extras);
    const ObjectGraph &g = m_session->graph();
    const auto alive = m_life.guard();
    auto merge = [this, alive, key](const std::string &part, const Json &value) {
        if (!alive || m_extrasKey != key)
            return;
        m_extras[part] = value;
        m_roon.setArtistExtras(m_extras);
    };
    const RoonObject *lib = g.object(m_session->serviceOid("Library"));
    if (lib && lib->field("SupportsArtistDrops").toBool()) {
        const Call c = calls::getArtistDrops(id, m_session->profileId());
        m_session->call(lib->oid, c.service, c.method, c.types, c.args, [this, alive, merge](const CallResult &r) {
            if (!alive)
                return;
            if (!r.success) {
                merge("essentials", Json{{"supported", true}, {"loading", false}, {"failed", true}, {"items", Json::array()}});
                return;
            }
            const ObjectGraph &g = m_session->graph();
            const Value d = Value(g.decodeReturnValue(r.payload).toMap());
            Json items = Json::array();
            for (const Value &e : g.decodeInlineList(d.get("Essentials").toByteArray())) {
                const Value &sh = e.get("Sharer");
                items.push_back(Json{{"image", e.get("ImageUrl").toString()}, {"track", e.get("TrackTitle").toString()},
                                     {"album", e.get("AlbumTitle").toString()}, {"year", e.get("ReleaseYear").toJson()},
                                     {"clipUrl", e.get("ClipM4aUrl").toString()}, {"clipLengthMs", e.get("ClipLengthMs").toJson()},
                                     {"sharer", Json{{"name", sh.get("Username").toString()}, {"avatar", sh.get("AvatarUrl").toString()}}},
                                     {"collection", e.get("Collection").toString()}, {"roonTrackId", e.get("RoonTrackId").toString()},
                                     {"dropId", e.get("DropId").toString()}, {"dropTrackId", e.get("DropTrackId").toString()}});
            }
            const Value &fy = d.get("ForYou");
            Json gap = Json::array();
            for (const Value &t : g.decodeInlineList(fy.get("Tracks").toByteArray())) {
                gap.push_back(Json{{"title", t.get("Title").toString()}, {"album", t.get("AlbumTitle").toString()},
                                   {"image", t.get("ImageUrl").toString()}, {"year", t.get("Year").toJson()},
                                   {"roonTrackId", t.get("RoonTrackId").toString()}});
            }
            const uint64_t ticks = d.get("UrlsExpire").toULongLong() & 0x3FFFFFFFFFFFFFFFull;
            const int64_t epoch = 621355968000000000LL;
            merge("essentials", Json{{"supported", true}, {"loading", false}, {"failed", d.get("EssentialsFailed").toBool()},
                                     {"expiresMs", int64_t(ticks) > epoch ? (int64_t(ticks) - epoch) / 10000 : 0}, {"items", items},
                                     {"forYou", Json{{"count", fy.get("Count").toInt()}, {"headline", fy.get("Headline").toString()},
                                                     {"clumpLabel", fy.get("ClumpLabel").toString()}, {"tracks", gap}}}});
        }, 30000);
    } else {
        merge("essentials", Json{{"supported", false}, {"loading", false}, {"items", Json::array()}});
    }
    const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
    if (const uint64_t songkick = broker ? broker->ref("Songkick") : 0) {
        const Call c = calls::songkickArtistEvents(id);
        m_session->call(songkick, c.service, c.method, c.types, c.args, [this, alive, merge](const CallResult &r) {
            if (!alive)
                return;
            const ObjectGraph &g = m_session->graph();
            const Value d = r.success ? Value(g.decodeReturnValue(r.payload).toMap()) : Value();
            merge("concerts", Json{{"loading", false}, {"failed", !r.success},
                                   {"featured", concerts(g, d.get("FeaturedEvents"))},
                                   {"all", concerts(g, d.get("AllEvents"))}});
        }, 30000);
    } else {
        merge("concerts", Json{{"loading", false}, {"featured", Json::array()}, {"all", Json::array()}});
    }
}

// ---- Live Radio lists ----------------------------------------------------------------------------------------------

// loadList names "localradio" ({radius: 25|50|100|250|500, languages: [..], ordering: "location"|"popular"}) and
// "recentradio": Radio::BrowseChannels / ChannelQuery into list:<name> as station rows (like myliveradio).
bool LiveSource2::loadDiscoverList(const std::string &name, const Json &args)
{
    if (name != "localradio" && name != "recentradio")
        return false;
    const uint64_t radio = m_session->serviceOid("Radio");
    const auto alive = m_life.guard();
    Call c;
    if (name == "recentradio") {
        c = calls::radioRecentlyPlayed(m_session->remoting(), m_session->profileId());
    } else {
        const bool popular = jstr(args, "ordering") == "popular";
        std::optional<int> radius;
        if (!popular)
            radius = jhas(args, "radius") ? jint(args, "radius") : 100;
        c = calls::radioBrowseChannels(m_session->remoting(), m_session->profileId(), popular ? 0 : 1, radius, jstringList(jget(args, "languages")), 200);
    }
    m_session->call(radio, c.service, c.method, c.types, c.args, [this, alive, name](const CallResult &r) {
        if (!alive)
            return;
        const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
        const uint64_t list = v.refOid();
        if (!list) {
            m_roon.listModel(name)->setRows(Json::array());
            return;
        }
        fillList(name, list, [list](const ObjectGraph &g, bool *complete) {
            Json out = Json::array();
            for (const RoonObject *ch : g.resolveItems(g.object(list))) {
                if (ch->str("Name").empty()) {
                    *complete = false;
                    continue;
                }
                out.push_back(liveStationRow(g, *ch));
            }
            return out;
        });
    }, 20000);
    return true;
}

} // namespace loom::daemon2
