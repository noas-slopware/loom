// Zones and outputs from Roon's own Transport (docs/ipc-protocol.md "Zones and outputs"): what the internal link adds to
// the public `zones` list (zone mode, live radio and audio input, the transport flags, Undo, the sleep timer at track end,
// per-output type / device / limits / standby / link candidates) and the calls Roon's client makes for them (Skip, Undo,
// output names, volume steps, standby, grouping and transfer through Transport, volume leveling).
#include "LiveSource2.h"
#include "LiveRows2.h"

#include "daemon2/Ipc.h"

#include "roon2/intern/GapCalls.h"
#include "roon2/intern/TransportCalls.h"

#include "base/Strings.h"

#include <array>
#include <cmath>
#include <format>
#include <unordered_map>

namespace loom::daemon2 {

using namespace loom::intern2;
using loom::base::Json;
using loom::base::jbool;
using loom::base::jdouble;
using loom::base::jget;
using loom::base::jhas;
using loom::base::jint;
using loom::base::jstr;

struct LiveSource2::TransportState {
    explicit TransportState(loom::base::Loop &loop) : decorate(loop) {}
    Timer decorate;                                  // coalesces Zone / Endpoint updates into one publishZones()
    Json zones;                                      // the last published list without its positions (null = none yet)
    bool incomplete = false;                         // a playing track's performers are still arriving
    // What the playback clock was last set from: Zone oid, ZoneState, NowPlaying oid, SeekPosition.
    std::array<int64_t, 4> clock{-1, -1, -1, -1};
    ScopedConnection watch;
    std::map<std::string, uint64_t> outputEndpoint;  // public output_id -> Endpoint oid (decorateZones)
    int opSeq = 0;
    int feedbackSeq = 0;
    // The radio recommendation (component_queue: $swimbrowser = zone.swim.get_item_browser, Swim::UpcomingItemsQuery).
    uint64_t swim = 0;        // the Swim the query belongs to
    uint64_t upcoming = 0;    // the retained Query<TransportItem>
    bool asking = false;
    bool wanted = false;      // radioRecommendation {on}: a queue page or radio bar is showing (Roon: initqueuebrowser)
};

namespace {
Json transportItemCard(const loom::intern2::ObjectGraph &g, const loom::intern2::RoonObject &item);
}

namespace {

const char *enumName(const Value &v, std::initializer_list<std::pair<int, const char *>> names)
{
    if (v.isString())
        return nullptr;
    const int i = v.toInt();
    for (const auto &[n, s] : names)
        if (n == i)
            return s;
    return nullptr;
}

std::string enumText(const Value &v, std::initializer_list<std::pair<int, const char *>> names)
{
    if (!v.isValid())
        return {};
    if (v.isString())
        return v.toString();
    const char *s = enumName(v, names);
    return s ? std::string(s) : std::to_string(v.toInt());
}

// A member of a struct value or of a referenced object.
Value memberOf(const ObjectGraph &g, const Value &v, const std::string &name)
{
    if (v.isRef()) {
        const RoonObject *o = g.object(v.refOid());
        return o ? o->field(name) : Value();
    }
    if (v.isMap()) {
        const ValueMap m = v.toMap();
        const auto it = m.find(name);
        return it == m.end() ? Value() : it->second;
    }
    return {};
}

// broker:///image/<key>.<...> -> key; plain web pictures as they are.
std::string imageOf(const ObjectGraph &g, const Value &image)
{
    const std::string url = memberOf(g, image, "Url").toString();
    static const std::string prefix = "broker:///image/";
    if (url.starts_with(prefix)) {
        const size_t dot = url.find('.', prefix.size());
        return dot == std::string::npos ? url.substr(prefix.size()) : url.substr(prefix.size(), dot - prefix.size());
    }
    return url.starts_with("http://") || url.starts_with("https://") ? url : std::string();
}

std::string hexOfField(const RoonObject &o, const char *field)
{
    const Value v = o.field(field);
    return v.isValid() ? loom::base::toHex(v.toByteArray()) : std::string();
}

const char *kEndpointTypes[] = {"Local", "Meridian", "AirPlay", "", "", "", "Sonavox", "Raat",
                                "Squeezebox", "HQPlayer", "Sonos", "Devialet", "Kef", "Linn", "Cast"};

std::string endpointType(const Value &v)
{
    if (v.isString())
        return v.toString();
    const int i = v.toInt();
    // Roon.Broker.Api.EndpointType: Local 0, Meridian 1, AirPlay 2, Sonavox 6, Raat 7, Squeezebox 8, HQPlayer 9, Sonos 10,
    // Devialet 11, Kef 12, Linn 13, Cast 14 (3-5 aren't in the enum: the number as text).
    if (!v.isValid())
        return {};
    return i >= 0 && i < int(std::size(kEndpointTypes)) && *kEndpointTypes[i] ? std::string(kEndpointTypes[i]) : std::to_string(i);
}

// win_endpoint_description (popups.broo:1271-1358): the type line of the "Zone info" popup.
std::string endpointTypeText(const std::string &type, const RoonObject *device)
{
    if (type == "Local") return "Connected Audio device";
    if (type == "Remote") return "Private audio output";
    if (type == "Meridian") return "Meridian Audio networked device";
    if (type == "AirPlay") return "AirPlay networked device";
    if (type == "Devialet") return "Devialet AIR device";
    if (type == "Sonos") return "Sonos networked device";
    if (type == "Kef") return "KEF networked device";
    if (type == "Songcast") return "Songcast networked device";
    if (type == "Squeezebox") return "Squeezebox networked device";
    if (type == "Roon") return "Private zone device";
    if (type == "Raat") {
        if (device && device->fields.contains("MachineName"))
            return device->str("MachineName");
        return "RAAT Audio device";
    }
    return "Networked Audio device";
}

// The device objects Roon's client calls ep.audio_device: the Transport list entries by their Endpoint (one pass per
// decorate), else the endpoint's Device.
std::unordered_map<uint64_t, const RoonObject *> audioDevicesByEndpoint(const ObjectGraph &g)
{
    static const char *types[] = {"MeridianAudioDevice", "DevialetAudioDevice", "AirPlayAudioDevice", "SongcastDirectAudioDevice",
                                  "CastAudioDevice", "SonosAudioDevice", "KefAudioDevice", "RaatAudioDevice",
                                  "SqueezeboxAudioDevice", "HQPlayerAudioDevice", "SonavoxAudioDevice", "RaatServerAudioDevice"};
    std::unordered_map<uint64_t, const RoonObject *> out;
    for (const char *t : types)
        for (const RoonObject *d : g.byType(t))
            if (const uint64_t ep = d->ref("Endpoint"))
                out.emplace(ep, d);
    return out;
}

// brooexposure_BROKEREndpoint's getters: the double forms when SupportsVolumeDouble, the int ones otherwise; the limits
// fall back to the volume range without SupportsVolumeLimits.
bool volDouble(const RoonObject &ep) { return ep.field("SupportsVolumeDouble").toBool(); }
double volMin(const RoonObject &ep) { return volDouble(ep) ? ep.field("MinVolumeDouble").toDouble() : ep.field("MinVolume").toDouble(); }
double volMax(const RoonObject &ep) { return volDouble(ep) ? ep.field("MaxVolumeDouble").toDouble() : ep.field("MaxVolume").toDouble(); }
double volNow(const RoonObject &ep) { return volDouble(ep) ? ep.field("VolumeDouble").toDouble() : ep.field("Volume").toDouble(); }
double volStep(const RoonObject &ep) { return volDouble(ep) ? ep.field("VolumeStepDouble").toDouble() : 1.0; }
bool limits(const RoonObject &ep) { return ep.field("SupportsVolumeLimits").toBool(); }
double hardMinOf(const RoonObject &ep) { return limits(ep) ? ep.field("VolumeHardLimitMin").toDouble() : volMin(ep); }
double hardMaxOf(const RoonObject &ep) { return limits(ep) ? ep.field("VolumeHardLimitMax").toDouble() : volMax(ep); }
double softLimitOf(const RoonObject &ep) { return limits(ep) ? ep.field("VolumeSoftLimit").toDouble() : volMax(ep); }

std::string deviceName(const RoonObject *d)
{
    if (!d)
        return {};
    for (const char *f : {"Name", "DisplayName", "VendorModel", "OutputName", "Model", "Hostname"})
        if (!d->str(f).empty())
            return d->str(f);
    return {};
}

// The small line under each endpoint (popup_zone_picker / dialog_group_zones, popups.broo:670-680).
std::string deviceLine(const std::string &type, const RoonObject *d)
{
    if (!d)
        return {};
    if (type == "Squeezebox")
        return d->str("Model");
    if (type == "Meridian")
        return d->str("Model") + "#" + d->str("Serial");
    if (type == "Roon")
        return deviceName(d) + " (" + d->str("IPAddress") + ")";
    return deviceName(d);
}

// The zone info popup's third line: interface name or IP address (win_endpoint_description:1305-1316); "model serial" for Roon.
std::string deviceInfo(const std::string &type, const RoonObject *d)
{
    if (!d)
        return {};
    if (type == "Local" || type == "Remote")
        return d->str("InterfaceName");
    if (type == "Roon")
        return d->str("Model") + " " + d->str("Serial");
    if (type == "HQPlayer" && !d->str("Hostname").empty())
        return d->str("Hostname");
    return d->str("IPAddress");
}

// The recommendation card / "coming up" bar: cover, title (the work's title for a multi-track item), artist line.
Json transportItemCard(const ObjectGraph &g, const RoonObject &item)
{
    const auto tracks = g.resolveItems(g.object(item.ref("Tracks")));
    const RoonObject *t = tracks.empty() ? nullptr : g.object(tracks.front()->ref("Track"));
    if (!t || t->str("Title").empty())
        return nullptr;
    const RoonObject *album = g.object(t->ref("Album"));
    std::string image = album ? live::imageKeyOf(g, *album) : std::string();
    if (image.empty())
        image = live::imageKeyOf(g, *t);
    std::string workTitle;
    if (tracks.size() > 1)
        if (const RoonObject *perf = g.object(t->ref("Performance")))
            if (const RoonObject *work = g.object(perf->ref("Work")))
                workTitle = work->str("Title");
    return Json{{"id", std::to_string(item.oid)},
                {"trackOid", std::to_string(t->oid)},
                {"title", t->str("Title")},
                {"workTitle", workTitle},
                {"artist", live::plainCredits(album ? album->str("PerformedBy") : t->str("PerformedBy"))},
                {"image", image},
                {"albumKey", album ? std::to_string(album->field("AlbumId").toULongLong()) : std::string()},
                {"length", t->field("LengthSeconds").toInt()}};
}

} // namespace

// prop radioRecommendation {zone, swim, loading, status, item: {id, trackOid, title, workTitle, artist, image, albumKey, length}
// | null}: the next Roon Radio pick of the selected zone while Roon Radio runs.
void LiveSource2::refreshRadioRecommendation()
{
    if (!m_transport || !m_transport->wanted || !m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *zone = internalZone();
    const RoonObject *swim = zone ? g.object(zone->ref("Swim")) : nullptr;
    const uint64_t swimOid = swim && swim->field("IsEnabled").toBool() ? swim->oid : 0;
    if (swimOid != m_transport->swim) {
        if (m_transport->upcoming)
            m_session->release(m_transport->upcoming);
        m_transport->upcoming = 0;
        m_transport->swim = swimOid;
        m_transport->asking = false;
    }
    if (!swimOid) {
        m_roon.props().set("radioRecommendation", Json{{"zone", m_roon.currentZoneId()}, {"loading", false}, {"item", nullptr}});
        return;
    }
    if (!m_transport->upcoming && !m_transport->asking) {
        m_transport->asking = true;
        const Call c = calls::swimUpcomingItemsQuery();
        const auto life = m_life.guard();
        m_session->call(swimOid, c.service, c.method, c.types, c.args, [this, life, swimOid](const CallResult &r) {
            if (!life || !m_transport || m_transport->swim != swimOid)
                return;
            m_transport->asking = false;
            const Value v = r.success ? m_session->graph().decodeReturnValue(r.payload) : Value();
            if (!v.isRef())
                return;
            m_transport->upcoming = v.refOid();
            m_session->retain(m_transport->upcoming);
            refreshRadioRecommendation();
        }, 15000);
    }
    const std::string status = swim->str("SwimStatus");
    Json item = nullptr;
    // "Be the DJ" (dialog_mortal_combat, queue.broo:1382-1406): the swim browser's first two items side by side
    // ($radio_track_1_index 0, $radio_track_2_index 1), the header only with two of them (count >= 2).
    Json items = Json::array();
    for (const RoonObject *it : g.resolveItems(g.object(m_transport->upcoming))) {
        if (item.is_null())
            item = transportItemCard(g, *it);
        items.push_back(transportItemCard(g, *it));
        if (items.size() == 2)
            break;
    }
    // "Reload suggestions" shows while Roon Radio is on and the zone isn't playing a live radio channel (zone.swim.is_enabled
    // && zone.mode != 'Channel', queue.broo:1404).
    const bool reloadable = zone->field("Mode").toInt() != 1;   // ZoneMode: Track 0, Channel 1
    // Hidden while the swim is loading or recomputing (queue.radio_recommendation_*: is_recomputing, swim_status 'loading').
    m_roon.props().set("radioRecommendation", Json{{"zone", m_roon.currentZoneId()}, {"swim", std::to_string(swimOid)},
                                                    {"loading", status == "loading" || swim->field("IsRecomputing").toBool()},
                                                    {"status", status}, {"item", item}, {"items", items},
                                                    {"reloadable", reloadable}});
}

const RoonObject *LiveSource2::zoneObjectFor(const std::string &zoneId) const
{
    if (zoneId.empty())
        return internalZone();
    for (const RoonObject *z : liveZones())
        if (hexOfField(*z, "ZoneId") == zoneId)
            return z;
    return nullptr;
}

// One entry of prop `zones` before decorateZones: the same rules the Core has for the zones it lists to other programs
// (TransportService.ZoneToJson / EndpointToJson), with names in the user's languages.
Json LiveSource2::zoneRow(const RoonObject &zone, bool *complete) const
{
    const ObjectGraph &g = m_session->graph();
    Json outputs = Json::array();
    std::string firstName;
    for (const RoonObject *ep : g.resolveItems(g.object(zone.ref("Endpoints")))) {
        if (ep->field("IsAvailable").isValid() && !ep->field("IsAvailable").toBool())
            continue;
        const std::string name = ep->str("Name");
        if (firstName.empty())
            firstName = name;
        // VolumeControlType: None 0, DigitalAttenuationDb 1, Fixed 4, Incremental 5 (steps only, no value),
        // TemporarilyUnavailable 6; the others are plain numbers.
        const int control = ep->field("VolumeControlType").toInt();
        const bool stepsOnly = control == 5;
        const bool valued = control != 0 && control != 4 && control != 6 && !stepsOnly;
        outputs.push_back(Json{
            {"id", hexOfField(*ep, "EndpointId")},
            {"name", name.empty() ? std::string("Unnamed") : name},
            {"hasVolume", valued},
            {"volumeType", stepsOnly ? "incremental" : !valued ? "" : control == 1 ? "db" : "number"},
            {"volume", valued ? volNow(*ep) : 0.0},
            {"min", valued ? volMin(*ep) : 0.0},
            {"max", valued ? volMax(*ep) : 100.0},
            {"step", valued ? volStep(*ep) : 1.0},
            {"muted", valued && ep->field("IsMuted").toBool()},
        });
    }
    std::string name = zone.str("Name");
    if (name.empty())
        name = firstName.empty() ? std::string("Unnamed") : firstName;
    if (outputs.size() > 1)
        name += " + " + std::to_string(outputs.size() - 1);

    // What plays, by ZoneMode: Track 0, Channel 1, AudioInputTrack 2, AudioInputChannel 3.
    Json np = Json::object();
    const int mode = zone.field("Mode").toInt();
    const double position = zone.field("SeekPosition").toDouble();
    if (const Value input = zone.field("AudioInput"); (mode == 2 || mode == 3) && input.isValid()) {
        np = Json{{"title", memberOf(g, input, "ThreeLine1").toString()},
                  {"artist", memberOf(g, input, "ThreeLine2").toString()},
                  {"album", memberOf(g, input, "ThreeLine3").toString()},
                  {"image", imageOf(g, memberOf(g, input, "Image"))},
                  {"length", memberOf(g, input, "LengthSeconds").toInt()},
                  {"position", position}};
    } else if (const Value channel = zone.field("Channel"); mode == 1 && channel.isValid()) {
        const Value station = memberOf(g, channel, "Channel");
        const Value now = memberOf(g, channel, "NowPlaying");
        const std::string track = memberOf(g, now, "TrackTitle").toString();
        const std::string image = imageOf(g, memberOf(g, now, "Image"));
        np = Json{{"title", memberOf(g, station, "Name").toString()},
                  {"artist", track.empty() ? memberOf(g, now, "Subtitle").toString() : track},
                  {"album", memberOf(g, now, "MainPerformerName").toString()},
                  {"image", image.empty() ? imageOf(g, memberOf(g, station, "Image")) : image},
                  {"length", memberOf(g, now, "LengthSeconds").toInt()},
                  {"position", position}};
    } else if (const RoonObject *item = mode == 0 ? g.object(zone.ref("NowPlaying")) : nullptr) {
        const RoonObject *track = nullptr;
        for (const RoonObject *t : g.resolveItems(g.object(item->ref("Tracks"))))
            if (t->field("IsCurrent").toBool() || !track)
                track = g.object(t->ref("Track"));
        if (track) {
            const RoonObject *album = g.object(track->ref("Album"));
            std::string artist;
            for (const Json &p : asArray(jget(live::creditsOf(g, *track, complete), "performedBy")))
                artist += (artist.empty() ? "" : ", ") + jstr(p, "name");
            if (artist.empty() && album)
                artist = live::albumArtistText(*album);
            np = Json{{"title", track->str("Title")},
                      {"artist", artist},
                      {"album", album ? live::albumTitle(*album) : std::string()},
                      {"image", album ? live::imageKeyOf(g, *album) : std::string()},
                      {"length", track->field("LengthSeconds").toInt()},
                      {"position", position}};
        }
    }
    const int loop = zone.field("Loop").toInt();
    return Json{
        {"id", hexOfField(zone, "ZoneId")},
        {"name", name},
        {"state", enumText(zone.field("State"), {{0, "playing"}, {1, "loading"}, {2, "paused"}, {3, "stopped"}})},
        {"device", "speaker"},
        {"loop", loop == 1 ? "loop" : loop == 2 ? "loop_one" : "disabled"},
        {"shuffle", zone.field("Shuffle").toBool()},
        {"radio", zone.field("AutoSwim").toBool()},
        {"canSeek", zone.field("IsSeekAllowed").toBool()},
        {"canNext", zone.field("IsNextAllowed").toBool()},
        {"canPrevious", zone.field("IsPreviousAllowed").toBool()},
        {"outputs", outputs},
        {"nowPlaying", np},
    };
}

// Transport.Zones -> prop `zones`. A playing zone updates every second for its position alone: that only moves the playback
// clock (publishPlayback), so the list goes out when something else in it changed.
void LiveSource2::publishZones()
{
    if (!m_session || m_session->state() != Session::State::Ready || !m_transport)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *transport = g.object(m_session->serviceOid("Transport"));
    const RoonObject *list = transport ? g.object(transport->ref("Zones")) : nullptr;
    if (!list || !list->loaded)
        return;   // not here yet: its arrival comes back through objectChanged
    bool complete = true;
    Json zones = Json::array();
    for (const RoonObject *z : g.resolveItems(list))
        if (z->field("ZoneId").isValid())
            zones.push_back(zoneRow(*z, &complete));
    m_transport->incomplete = !complete;
    Json still = zones;
    for (Json &z : still)
        z["nowPlaying"].erase("position");
    if (still == m_transport->zones) {
        m_state.redecorateZones();
        return;
    }
    m_transport->zones = std::move(still);
    m_state.setZones(zones);
    publishPlayback();
}

// The playback clock follows the current Zone. Only a new position, state, item or zone sets it: any other change of the
// Zone within the same second would pull the running clock back to the whole second.
void LiveSource2::publishPlayback()
{
    if (!m_transport)
        return;
    std::array<int64_t, 4> now{0, 3, 0, 0};   // no zone: stopped at 0
    if (const RoonObject *zone = internalZone())
        now = {int64_t(zone->oid), zone->field("State").toInt(), int64_t(zone->ref("NowPlaying")), zone->field("SeekPosition").toInt()};
    std::array<int64_t, 4> &last = m_transport->clock;
    if (now == last)
        return;
    const bool tick = now[0] == last[0] && now[1] == last[1] && now[2] == last[2];   // Roon's own whole-second tick
    last = now;
    m_state.setPlayback(double(now[3]), now[1] == 0, tick);
}

// The session is gone or being replaced, and its zones and queue with it.
void LiveSource2::dropZones()
{
    if (!m_transport)
        return;
    m_transport->watch.disconnect();
    m_transport->decorate.stop();
    m_transport->zones = nullptr;
    m_transport->incomplete = false;
    m_transport->clock = {-1, -1, -1, -1};
    m_transport->outputEndpoint.clear();
    m_queueItems.clear();   // that session's objects: never released on the next one
    m_queueRows.clear();    // nor looked up there: another object may have the number
    m_queueOid = 0;
    if (!m_state.props.get("zones").empty())
        m_state.setZones(Json::array());   // currentZoneChanged stops the clock
}

const RoonObject *LiveSource2::endpointFor(const Json &args) const
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return nullptr;
    const ObjectGraph &g = m_session->graph();
    if (jhas(args, "endpoint"))
        return g.object(loom::base::parseUInt64(jstr(args, "endpoint")).value_or(0));
    if (m_transport)
        if (const auto it = m_transport->outputEndpoint.find(jstr(args, "output")); it != m_transport->outputEndpoint.end())
            return g.object(it->second);
    return nullptr;
}

void LiveSource2::watchTransport()
{
    if (!m_transport) {
        m_transport = std::make_shared<TransportState>(m_loop);
        m_transport->decorate.setSingleShot(true);
        m_transport->decorate.setInterval(100);
        m_transport->decorate.setCallback([this] {
            publishZones();
            refreshRadioRecommendation();
        });
        m_state.zoneDecorator = [this, g = m_life.guard()](Json &zones) {
            if (g)
                decorateZones(zones);
        };
    }
    m_transport->watch = m_session->graph().objectChanged.scoped([this](uint64_t oid, const std::string &type, bool) {
        if (type.ends_with(".Zone"))
            publishPlayback();   // no waiting: the lyrics follow this clock
        if (type.ends_with(".Zone") || type.ends_with(".Endpoint") || type.ends_with("AudioDevice") || type.ends_with(".Channel")
            || type.ends_with("Media") || type.ends_with(".Swim") || type.ends_with(".TransportTrack")
            || (m_transport->incomplete && loom::base::contains(type, ".Performer")) || (m_transport->upcoming && (oid == m_transport->upcoming || type.ends_with(".TransportItem")))
            || loom::base::contains(type, "DataList<Sooloos.Broker.Api.Endpoint>")
            || loom::base::contains(type, "DataList<Sooloos.Broker.Api.Zone>")) {
            if (!m_transport->decorate.isActive())
                m_transport->decorate.start();
        }
    });
    publishZones();
}

void LiveSource2::decorateZones(Json &zones)
{
    if (!m_session || m_session->state() != Session::State::Ready || !m_transport)
        return;
    const ObjectGraph &g = m_session->graph();
    m_transport->outputEndpoint.clear();
    // Endpoint oid -> (public output id, public zone id), for the link candidates.
    std::map<uint64_t, std::pair<std::string, std::string>> publicOf;
    std::vector<std::pair<Json *, const RoonObject *>> outs;   // each decorated output and its endpoint
    static const std::initializer_list<std::pair<int, const char *>> modes = {
        {0, "Track"}, {1, "Channel"}, {2, "AudioInputTrack"}, {3, "AudioInputChannel"}};
    static const std::initializer_list<std::pair<int, const char *>> controls = {
        {0, "None"}, {1, "DigitalAttenuationDb"}, {2, "Meridian"}, {3, "Other"}, {4, "Fixed"}, {5, "Incremental"},
        {6, "TemporarilyUnavailable"}, {7, "HiddenNumber"}};
    for (Json &z : zones) {
        if (!z.is_object())
            continue;
        const RoonObject *zone = zoneObjectFor(jstr(z, "id"));
        if (!zone)
            continue;
        z["zoneOid"] = std::to_string(zone->oid);
        z["mode"] = enumText(zone->field("Mode"), modes);
        z["canPlay"] = zone->field("IsPlayAllowed").toBool();
        z["canPause"] = zone->field("IsPauseAllowed").toBool();
        z["canSkip"] = zone->field("IsSkipAllowed").toBool();
        z["canUndo"] = zone->field("CanUndo").toBool();
        z["sleepPendingAtTrackEnd"] = zone->field("SleepTimerPendingAtTrackEnd").toBool();
        z["iconKey"] = zone->str("IconKey");
        z["isPrivate"] = zone->field("PrivateToMachineId").isValid() && !zone->field("PrivateToMachineId").toByteArray().empty();
        // Live radio (ZoneMode Channel): the station and what it says is playing (footer / fullscreen_now_playing).
        const Value channel = zone->field("Channel");
        if (channel.isValid()) {
            const Value ch = memberOf(g, channel, "Channel");
            const Value np = memberOf(g, channel, "NowPlaying");
            const RoonObject *cho = ch.isRef() ? g.object(ch.refOid()) : nullptr;
            z["channel"] = Json{{"oid", cho ? std::to_string(cho->oid) : std::string()},
                                {"key", cho ? loom::base::toHex(cho->field("ChannelId").toByteArray()) : std::string()},
                                {"name", memberOf(g, ch, "Name").toString()},
                                {"location", memberOf(g, ch, "Location").toString()},
                                // radio_favorite: the heart is the station's library state (Channel.IsInLibrary;
                                // stationLibrary {oid, add} toggles it).
                                {"inLibrary", memberOf(g, ch, "IsInLibrary").toBool()},
                                {"image", imageOf(g, memberOf(g, ch, "Image"))},
                                {"title", memberOf(g, np, "Title").toString()},
                                {"subtitle", memberOf(g, np, "Subtitle").toString()},
                                {"trackTitle", memberOf(g, np, "TrackTitle").toString()},
                                {"albumTitle", memberOf(g, np, "AlbumTitle").toString()},
                                {"mainPerformer", memberOf(g, np, "MainPerformerName").toString()},
                                {"trackImage", imageOf(g, memberOf(g, np, "Image"))},
                                {"length", memberOf(g, np, "LengthSeconds").toInt()}};
        }
        // Audio input (Roon Connect, line input): ZoneMode AudioInputTrack / AudioInputChannel.
        const Value input = zone->field("AudioInput");
        if (input.isValid()) {
            Json a = Json::object();
            for (const char *f : {"DisplayName", "OneLine1", "TwoLine1", "TwoLine2", "ThreeLine1", "ThreeLine2", "ThreeLine3"}) {
                std::string k = f;
                k[0] = char(std::tolower(k[0]));
                a[k] = memberOf(g, input, f).toString();
            }
            a["icon"] = imageOf(g, memberOf(g, input, "Icon"));
            a["image"] = imageOf(g, memberOf(g, input, "Image"));
            a["length"] = memberOf(g, input, "LengthSeconds").toInt();
            z["audioInput"] = a;
        }
        z["supportsLevelingTarget"] = zone->field("SupportsVolumeLevelingTargetLevel").toBool();
        z["levelingTarget"] = zone->field("VolumeLevelingTargetLevel").toDouble();
        z["supportsLevelingDefault"] = zone->field("SupportsVolumeLevelingDefaultAdjustment").toBool();
        z["levelingDefault"] = zone->field("VolumeLevelingDefaultAdjustment").toDouble();

        const std::vector<const RoonObject *> eps = g.resolveItems(g.object(zone->ref("Endpoints")));
        if (!z.contains("outputs") || !z["outputs"].is_array())
            continue;
        for (Json &o : z["outputs"]) {
            const std::string outId = jstr(o, "id");
            const RoonObject *ep = nullptr;
            for (const RoonObject *e : eps)
                if (hexOfField(*e, "EndpointId") == outId)
                    ep = e;
            if (!ep)
                continue;
            m_transport->outputEndpoint[outId] = ep->oid;
            publicOf[ep->oid] = {outId, jstr(z, "id")};
            outs.push_back({&o, ep});
        }
    }
    const auto devices = audioDevicesByEndpoint(g);
    for (auto &[op, ep] : outs) {
        Json &o = *op;
        const std::string type = endpointType(ep->field("Type"));
        const auto found = devices.find(ep->oid);
        const RoonObject *dev = found != devices.end() ? found->second : g.object(ep->ref("Device"));
        o["endpointOid"] = std::to_string(ep->oid);
        o["endpointName"] = ep->str("Name");   // "" = Roon's "Unnamed"
        o["type"] = type;
        o["typeText"] = endpointTypeText(type, dev);
        o["device"] = deviceLine(type, dev);
        o["deviceInfo"] = deviceInfo(type, dev);
        o["isPrivate"] = ep->field("PrivateToMachineId").isValid() && !ep->field("PrivateToMachineId").toByteArray().empty();
        o["available"] = !ep->field("IsAvailable").isValid() || ep->field("IsAvailable").toBool();
        o["controlType"] = enumText(ep->field("VolumeControlType"), controls);
        o["supportsVolumeLimits"] = ep->field("SupportsVolumeLimits").toBool();
        o["hardMin"] = hardMinOf(*ep);
        o["hardMax"] = hardMaxOf(*ep);
        o["softLimit"] = softLimitOf(*ep);
        o["supportsStandby"] = ep->field("SupportsStandby").toBool();
        o["isStandby"] = ep->field("IsStandby").toBool();
        Json cands = Json::array();
        for (const RoonObject *c : g.resolveItems(g.object(ep->ref("LinkCandidates"))))
            if (const auto it = publicOf.find(c->oid); it != publicOf.end())
                cands.push_back(Json{{"output", it->second.first}, {"zone", it->second.second}});
        o["linkCandidates"] = cands;
    }
    // zone_picker.group shows when the zone's first endpoint has a link candidate.
    for (Json &z : zones)
        if (z.is_object() && z.contains("zoneOid") && z.contains("outputs") && z["outputs"].is_array() && !z["outputs"].empty())
            z["canGroup"] = !asArray(jget(z["outputs"][0], "linkCandidates")).empty();
}

void LiveSource2::setZoneOp(const std::string &op, const std::string &state, const std::string &error)
{
    // dialog_group_zones / dialog_transfer_zone: the spinner text while Roon works ($label__spinner_linking / _transferring).
    const std::string text = state != "busy" ? std::string() : op == "transfer" ? std::string("Transferring...") : std::string("Linking...");
    m_roon.props().set("zoneOp", Json{{"op", op}, {"state", state}, {"text", text}, {"error", error}, {"seq", ++m_transport->opSeq}});
}

// The dialogs close and the selected zone becomes the zone that now holds the endpoint ($zones.current_zone := ...). The
// Core recreates zones on link / unlink: the endpoint's Zone may arrive a FLUSH later.
void LiveSource2::followEndpointZone(uint64_t endpoint, int tries)
{
    if (!m_session || m_session->state() != Session::State::Ready)
        return;
    const ObjectGraph &g = m_session->graph();
    const RoonObject *ep = g.object(endpoint);
    const RoonObject *zone = ep ? g.object(ep->ref("Zone")) : nullptr;
    const std::string id = zone ? hexOfField(*zone, "ZoneId") : std::string();
    bool listed = false;
    for (const Json &z : asArray(m_roon.zones()))
        if (jstr(z, "id") == id)
            listed = true;
    if (listed) {
        m_state.setCurrentZoneId(id);
        return;
    }
    if (tries < 20)
        loom::base::Timer::singleShot(250, [this, endpoint, tries] { followEndpointZone(endpoint, tries + 1); }, m_life.guard(), m_loop);
}

bool LiveSource2::handleTransportCommand(const std::string &command, const Json &args)
{
    static const std::set<std::string> mine{"playpause", "next", "previous", "stop", "seek", "loop", "shuffle", "volume", "mute", "skip", "undo", "outputRename", "volumeStep", "standby", "convenienceSwitch",
                                            "group", "ungroup", "transfer", "zoneSetting", "radioRecommendation",
                                            "radioAddToQueue", "radioPickAnother", "queueMoveItems"};
    if (!mine.contains(command) || !m_session || m_session->state() != Session::State::Ready || !m_transport)
        return false;
    const ObjectGraph &g = m_session->graph();
    const auto life = m_life.guard();
    auto send = [this, life](uint64_t target, const Call &c, std::function<void(const CallResult &)> done = {}) {
        if (!c.reply) {
            m_session->callNoReply(target, c.service, c.method, c.types, c.args);
            return;
        }
        m_session->call(target, c.service, c.method, c.types, c.args, [life, done](const CallResult &r) {
            if (life && done)
                done(r);
        }, 15000);
    };
    if (command == "zoneSetting") {
        const RoonObject *zone = zoneObjectFor(jstr(args, "zone"));
        const std::string key = jstr(args, "key");
        const Json v = jget(args, "value");
        if (!zone)
            return key == "levelingTarget" || key == "levelingDefault";
        if (key == "levelingTarget") {   // "-14LUFS (Default)" ... "-25LUFS"
            send(zone->oid, calls::zoneSetLevelingTarget(jdouble(v)));
            return true;
        }
        if (key == "levelingDefault") {   // "No Adjustment", "-1dB" ... "-24dB"
            send(zone->oid, calls::zoneSetLevelingDefault(jdouble(v)));
            return true;
        }
        if (key == "crossfade" && zone->field("CrossFade").toInt() == 0 && jint(v) > 0) {
            // dialog_zone_settings: a crossfade above 0 seconds turns audio analysis on when it is Off.
            const RoonObject *broker = g.object(m_session->serviceOid("Broker"));
            const RoonObject *settings = broker ? g.object(broker->ref("Settings")) : nullptr;
            if (settings && settings->field("AnalysisSupported").toBool() && settings->field("AnalysisSpeed").toInt() == 0)
                send(settings->oid, calls::settingsSetAnalysisSpeed(1));
        }
        return false;   // the rest of zoneSetting (LiveSource2Commands.cpp)
    }
    if (command == "radioRecommendation") {
        // The queue page / radio bar opens or closes: Roon builds its swim browser only while they show (initqueuebrowser).
        m_transport->wanted = jbool(args, "on");
        if (!m_transport->wanted) {
            if (m_transport->upcoming)
                m_session->release(m_transport->upcoming);
            m_transport->upcoming = 0;
            m_transport->swim = 0;
        }
        refreshRadioRecommendation();
        return true;
    }
    if (command == "radioAddToQueue" || command == "radioPickAnother") {
        // queue.radio_recommendation_add / _pick_another, radio_alert.add_to_queue / pick_another: swim.add_to_queue(ti) /
        // swim.pick_another(ti) on the recommended TransportItem.
        const uint64_t item = loom::base::parseUInt64(jstr(args, "id")).value_or(0);
        // radioPickAnother {ids}: Be the DJ's "Reload suggestions" (radio_dj.reload_suggestions) sends both cards in one
        // swim.pick_another([swimbrowser[1].data, swimbrowser[0].data]), in that order.
        std::vector<uint64_t> many;
        if (command == "radioPickAnother")
            for (const std::string &id : loom::base::jstringList(jget(args, "ids")))
                if (const auto o = loom::base::parseUInt64(id); o && *o)
                    many.push_back(*o);
        const RoonObject *zone = internalZone();
        const RoonObject *swim = zone ? g.object(zone->ref("Swim")) : nullptr;
        if (!swim || (!item && many.empty()))
            return true;
        const Call c = command == "radioAddToQueue" ? calls::swimAddToQueue({item})
                       : !many.empty()              ? calls::swimPickAnother(many)
                                                    : calls::swimPickAnother({item});
        send(swim->oid, c, [this, command](const CallResult &r) {
            if (!r.success)
                m_roon.notify(std::format("Roon Radio refused that ({}).", r.status));
        });
        return true;
    }
    if (command == "queueMoveItems") {
        // queue_finish_drag: Queue::MoveItems(items, InsertionPoint Before | After, relative_to_item) with the whole selection.
        std::vector<uint64_t> items;
        for (const std::string &id : loom::base::jstringList(jget(args, "ids")))
            if (const auto o = loom::base::parseUInt64(id))
                items.push_back(*o);
        const uint64_t anchor = loom::base::parseUInt64(jstr(args, "relativeTo")).value_or(0);
        if (!m_queueOid || items.empty() || !anchor)
            return true;
        const Insertion where = jstr(args, "where") == "after" ? Insertion::After : Insertion::Before;
        send(m_queueOid, calls::queueMove(items, where, anchor), [this](const CallResult &r) {
            if (!r.success)
                m_roon.notify(std::format("Roon couldn't move the queue items ({}).", r.status));
            m_queueRefresh.start();
        });
        return true;
    }
    if (command == "playpause" || command == "next" || command == "previous" || command == "stop" || command == "loop"
        || command == "shuffle") {
        const RoonObject *zone = zoneObjectFor(jstr(args, "zone"));
        if (!zone)
            return true;
        if (command == "loop") {
            const std::string mode = jstr(args, "mode");
            if (mode == "loop" || mode == "loop_one" || mode == "disabled")
                send(zone->oid, calls::zoneSetLoop(mode == "loop" ? 1 : mode == "loop_one" ? 2 : 0));
            return true;
        }
        send(zone->oid, command == "playpause"  ? calls::zonePlayPause()
                        : command == "next"     ? calls::zoneNext()
                        : command == "previous" ? calls::zonePrevious()
                        : command == "stop"     ? calls::zoneSuspend()
                                                : calls::zoneSetShuffle(jbool(args, "on")));
        return true;
    }
    if (command == "seek") {
        // The clock already shows the asked position (DaemonState::seekMs); when Roon refuses, the Zone's own comes back.
        if (const RoonObject *zone = zoneObjectFor(jstr(args, "zone")))
            send(zone->oid, calls::zoneSeek(int(std::lround(jdouble(args, "seconds")))), [this](const CallResult &r) {
                if (r.success || !m_transport)
                    return;
                m_transport->clock = {-1, -1, -1, -1};
                publishPlayback();
            });
        return true;
    }
    if (command == "volume" || command == "mute") {
        const RoonObject *ep = endpointFor(args);
        if (!ep)
            return true;
        if (command == "mute")
            send(ep->oid, calls::endpointSetMute(!ep->field("IsMuted").toBool()));
        else
            send(ep->oid, calls::endpointSetVolumeDouble(jdouble(args, "value")));
        return true;
    }
    if (command == "skip" || command == "undo") {
        if (const RoonObject *zone = zoneObjectFor(jstr(args, "zone")))
            send(zone->oid, command == "skip" ? calls::zoneSkip() : calls::zoneUndo());
        return true;
    }
    if (command == "outputRename") {
        if (const RoonObject *ep = endpointFor(args))
            send(ep->oid, calls::endpointSetName(loom::base::trimmed(jstr(args, "name"))));
        return true;
    }
    if (command == "standby" || command == "convenienceSwitch") {
        const RoonObject *ep = endpointFor(args);
        if (!ep)
            return true;
        if (command == "standby")
            send(ep->oid, calls::endpointToggleStandby());
        else
            send(ep->oid, calls::endpointConvenienceSwitch(), [this](const CallResult &r) {
                if (!r.success)
                    m_roon.notify(std::format("Roon couldn't switch the device ({}).", r.status));
            });
        return true;
    }
    if (command == "volumeStep") {
        // brooexposure_BROKEREndpoint.method_increment_volume(ep, inc, limitmode) for the + and - buttons: Incremental
        // controls get IncrementVolumeDouble; the rest SetVolumeDouble of the stepped value, clamped at the soft limit
        // (limit "softlimit") or the hard maximum going up and at the hard minimum going down. A press unmutes.
        const RoonObject *ep = endpointFor(args);
        if (!ep)
            return true;
        const std::string dir = jstr(args, "dir");
        double step = jhas(args, "step") ? jdouble(args, "step") : volStep(*ep);
        if (step <= 0)
            step = 1;
        double inc = dir == "down" ? -step : step;
        if (ep->field("IsMuted").toBool())
            send(ep->oid, calls::endpointSetMute(false));
        if (ep->field("VolumeControlType").toInt() == 5) {
            send(ep->oid, calls::endpointIncrementVolumeDouble(inc));
            return true;
        }
        const double now = volNow(*ep);
        const double soft = softLimitOf(*ep);
        const double hardMax = hardMaxOf(*ep);
        const double hardMin = hardMinOf(*ep);
        if (jstr(args, "limit") == "softlimit") {
            if (now + inc >= soft && inc > 0)
                inc = std::max(0.0, soft - now);
        } else if (now + inc >= hardMax && inc > 0) {
            inc = std::max(0.0, hardMax - now);
        }
        if (now + inc < hardMin && inc < 0)
            inc = std::min(0.0, hardMin - now);
        if (inc == 0)
            return true;
        send(ep->oid, calls::endpointSetVolumeDouble(inc < 0 ? std::ceil(now + inc) : std::floor(now + inc)), [](const CallResult &) {});
        return true;
    }
    const uint64_t transport = m_session->serviceOid("Transport");
    if (command == "transfer") {
        const RoonObject *from = zoneObjectFor(jstr(args, "zone"));
        const RoonObject *to = zoneObjectFor(jstr(args, "to"));
        if (!from || !to || !transport) {
            m_roon.notify("Roon couldn't find that zone for the transfer.");
            return true;
        }
        const std::string target = jstr(args, "to");
        setZoneOp("transfer", "busy");
        send(transport, calls::transportTransfer(from->oid, to->oid), [this, target](const CallResult &r) {
            if (r.success) {
                m_state.setCurrentZoneId(target);
                setZoneOp("transfer", "done");
            } else {
                setZoneOp("transfer", "failed", r.status);
                m_roon.notify(std::format("Roon refused the transfer ({}).", r.status));
            }
        });
        return true;
    }
    if (command == "group" || command == "ungroup") {
        const RoonObject *zone = zoneObjectFor(jstr(args, "zone"));
        if (!zone || !transport) {
            m_roon.notify(std::format("Roon couldn't find that zone to {}.", command));
            return true;
        }
        std::vector<uint64_t> orig;
        for (const RoonObject *e : g.resolveItems(g.object(zone->ref("Endpoints"))))
            orig.push_back(e->oid);
        if (orig.empty())
            return true;
        const uint64_t keep = orig.front();   // the zone's first endpoint stays ($skip) and the zone follows it
        std::vector<uint64_t> unlink, link;
        if (command == "ungroup") {
            unlink = orig;   // zone_group.ungroup: unlink of the zone's endpoints
        } else {
            // zone_group.save: the ticked set (args.outputs, public ids) is what the zone should hold.
            std::set<uint64_t> wanted{keep};
            for (const std::string &id : loom::base::jstringList(jget(args, "outputs")))
                if (const RoonObject *e = endpointFor(Json{{"output", id}}))
                    wanted.insert(e->oid);
            for (uint64_t e : orig)
                if (!wanted.contains(e))
                    unlink.push_back(e);
            for (uint64_t e : wanted)
                if (std::find(orig.begin(), orig.end(), e) == orig.end())
                    link.push_back(e);
            // win_group_endpoint_unavailable: only endpoints of the same transport as the zone's first one, and only the
            // ones the Core lists in its LinkCandidates (private zones, other technologies are not), can join. loomd
            // refuses the whole save before touching the Core, whatever a frontend sends.
            const RoonObject *keepEp = g.object(keep);
            std::set<uint64_t> candidates;
            if (keepEp)
                for (const RoonObject *c : g.resolveItems(g.object(keepEp->ref("LinkCandidates"))))
                    candidates.insert(c->oid);
            std::vector<std::string> refused;
            for (uint64_t e : link) {
                const RoonObject *o = g.object(e);
                const bool sameTransport = o && keepEp && o->field("Type").toLongLong() == keepEp->field("Type").toLongLong();
                if (!o || !sameTransport || !candidates.contains(e))
                    refused.push_back(o && !o->str("Name").empty() ? o->str("Name") : std::string("Unnamed"));
            }
            if (!refused.empty()) {
                std::string names;
                for (const std::string &n : refused)
                    names += (names.empty() ? "" : ", ") + n;
                setZoneOp("link", "failed", "IncompatibleZones");
                m_roon.notify("The following can't be grouped with the currently selected zone: " + names
                              + ". It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)");
                return true;
            }
        }
        setZoneOp("link", "busy");
        const uint64_t zoneOid = zone->oid;
        auto doLink = [this, transport, zoneOid, link, keep, send](const CallResult &prev) mutable {
            if (!prev.success) {
                setZoneOp("link", "failed", prev.status);
                m_roon.notify(std::format("Roon refused to ungroup ({}).", prev.status));
                return;
            }
            auto finish = [this, keep](const CallResult &r) {
                setZoneOp("link", r.success ? "done" : "failed", r.success ? std::string() : r.status);
                if (!r.success)
                    m_roon.notify(std::format("Roon refused to group ({}).", r.status));
                if (r.success)
                    followEndpointZone(keep);
            };
            if (link.empty())
                finish(prev);
            else
                send(transport, calls::transportLinkEndpoints(zoneOid, link), finish);
        };
        if (unlink.empty()) {
            CallResult ok;
            ok.success = true;
            doLink(ok);
        } else {
            send(transport, calls::transportUnlinkEndpoints(unlink), doLink);
        }
        return true;
    }
    return false;
}

// playfeedback(pf, how, description) (details.broo:25-69) -> show_play_undo(text, can_undo): the toast's text; the Undo
// link shows while the zone's CanUndo (zones[].canUndo) and the toast allows it.
void LiveSource2::showPlayFeedback(const std::string &how, const CallResult &r, const std::string &description)
{
    if (!r.success || !m_transport)
        return;
    const Value pf = m_session->graph().decodeReturnValue(r.payload);
    static const std::initializer_list<std::pair<int, const char *>> actions = {
        {0, "None"}, {1, "PlayedTracks"}, {2, "PlayedChannel"}, {3, "PlayedPreviewUrls"}, {4, "PlayedLocalFiles"},
        {5, "SwimStarted"}, {6, "FailedInMeasurementMode"}};
    const std::string action = enumText(pf["Action"], actions);
    if (action.empty() || action == "None")
        return;   // no PlayFeedback: no toast
    const int count = pf["ItemCount"].toInt();
    const bool limited = pf["DidLimitItemCount"].toBool();
    const std::string base = how.ends_with("FromHere") ? how.substr(0, how.size() - 8) : how;
    std::string text;
    bool undo = true;
    if (action == "FailedInMeasurementMode") {
        text = "Wait until Measurement is Complete";
        undo = false;
    } else if (action == "PlayedTracks") {
        if (count == 0) {
            text = "Nothing to play";
            undo = false;
        } else if (base == "queue") {
            text = count == 1 ? std::string("1 track Added to queue") : std::format("{} tracks Added to queue", count);
        } else if (base == "next") {
            text = count == 1 ? std::string("1 track will play next") : std::format("{} tracks will play next", count);
        } else if (base == "shuffle") {
            text = limited ? std::string("Shuffling tracks") : count == 1 ? std::string("Shuffling 1 track") : std::format("Shuffling {} tracks", count);
        } else {
            text = limited ? std::string("Playing tracks") : count == 1 ? std::string("Playing 1 track") : std::format("Playing {} tracks", count);
        }
    } else if (action == "PlayedChannel") {
        text = "Started live radio";
    } else if (!description.empty() && base == "now" && action == "SwimStarted") {
        text = "Playing " + description;
    } else if (base == "radio") {
        text = "Started Roon Radio";
    } else {
        text = "Started shuffle";
    }
    m_roon.props().set("playFeedback", Json{{"seq", ++m_transport->feedbackSeq}, {"zone", m_roon.currentZoneId()}, {"text", text}, {"undo", undo}});
}

} // namespace loom::daemon2
