#include "PublicLink2.h"

#include "Ipc.h"

#include "base/JsonWriter.h"
#include "base/Log.h"
#include "base/Paths.h"
#include "base/Strings.h"
#include "base/System.h"

#include <algorithm>
#include <unistd.h>

namespace loom::daemon2 {

using namespace loom::base;
using loom::moo2::Message;
using loom::moo2::MooClient;

namespace {

constexpr int kRetryMs[] = {1000, 2000, 5000, 15000, 60000};
const std::string kTransport = "com.roonlabs.transport:2";

std::string machineHostName()
{
    char buf[256] = {};
    if (gethostname(buf, sizeof buf - 1) != 0)
        return {};
    return buf;
}

// QString::toLower() + replace(QRegularExpression("[^a-z0-9-]"), "-"): one '-' per UTF-16 unit.
std::string idPart(std::string_view s)
{
    std::string out;
    size_t i = 0;
    while (i < s.size()) {
        const char32_t c = utf8Next(s, i);
        const char32_t l = c >= 'A' && c <= 'Z' ? c + 32 : c;
        if ((l >= 'a' && l <= 'z') || (l >= '0' && l <= '9') || l == '-')
            out += char(l);
        else
            out.append(c >= 0x10000 ? 2 : 1, '-');
    }
    return out;
}

// qRound(double).
int qRound(double d)
{
    return d >= 0.0 ? int(d + 0.5) : int(d - 0.5);
}

// QJsonObject::insert(key, other.value(key)): a missing source member removes the key.
void copyMember(Json &dst, const std::string &key, const Json &src, const std::string &srcKey)
{
    if (src.is_object() && src.contains(srcKey))
        dst[key] = src[srcKey];
    else if (dst.is_object())
        dst.erase(key);
}

} // namespace

PublicLink2::PublicLink2(DaemonState &state, std::string pairingFile)
    : m_state(state)
    , m_pairingFile(pairingFile.empty() ? paths::pairingFile() : std::move(pairingFile))
    , m_retry(state.loop())
{
    m_retry.setSingleShot(true);
    m_retry.setCallback([this] { start(); });
    m_conns.push_back(m_state.commandRequested.scoped([this](const std::string &cmd, const Json &args) { handleCommand(cmd, args); }));
    m_conns.push_back(m_state.currentZoneChanged.scoped([this] { publishPlayback(false); }));
}

PublicLink2::~PublicLink2()
{
    shutdown();
    m_life.reset();
}

void PublicLink2::connectTo(const loom::roon2::CoreInfo &core)
{
    const bool same = m_haveCore && core.uniqueId == m_core.uniqueId;
    m_core = core;
    m_haveCore = true;
    if (same && m_moo && m_moo->state() != MooClient::State::Closed)
        return;
    start();
}

void PublicLink2::shutdown()
{
    m_retry.stop();
    m_haveCore = false;
    if (m_moo) {
        m_moo->stateChanged.disconnectAll();
        m_moo->registered.disconnectAll();
        m_moo->closed.disconnectAll();
        m_moo.reset();
    }
}

void PublicLink2::forgetPairing()
{
    if (const auto data = readFile(m_pairingFile)) {
        Json root = parseJsonObject(*data);
        Json tokens = qjObject(jget(root, "tokens"));
        tokens.erase(m_core.uniqueId);
        root["tokens"] = tokens;
        writeFileAtomic(m_pairingFile, dumpJsonQtIndented(root));   // QSaveFile: the file keeps its mode
    }
    if (m_haveCore)
        start();
}

std::string PublicLink2::extensionId()
{
    std::string host = idPart(machineHostName());
    host = host.substr(0, 32);
    while (host.ends_with('-'))
        host.pop_back();
    std::string id = host.empty() ? "codes.noa.loom" : "codes.noa.loom." + host;
    // LOOM_INSTANCE: a second loomd on the same machine (tests) registers as its own extension,
    // so it doesn't knock the user's loomd off the Core.
    const std::string inst = idPart(envString("LOOM_INSTANCE"));
    if (!inst.empty())
        id += "." + inst;
    return id;
}

std::string PublicLink2::displayName()
{
    const std::string host = trimmed(machineHostName());
    const std::string inst = trimmed(envString("LOOM_INSTANCE"));
    std::string where = host;
    if (!inst.empty())
        where = where.empty() ? inst : where + ", " + inst;
    return where.empty() ? "Loom" : "Loom (" + where + ")";
}

void PublicLink2::start()
{
    if (m_moo) {
        m_moo->stateChanged.disconnectAll();
        m_moo->registered.disconnectAll();
        m_moo->closed.disconnectAll();
        m_state.loop().deleteLater(std::move(m_moo));
    }
    m_zones.clear();
    m_order.clear();
    m_moo = std::make_unique<MooClient>(
        MooClient::ExtensionInfo{extensionId(), displayName(), m_state.applicationVersion, "noas-slopware", "", "",
                                 "Native Linux Roon remote."},
        m_pairingFile, m_state.loop());
    MooClient *moo = m_moo.get();
    moo->stateChanged.connect(m_life, [this](MooClient::State s) {
        switch (s) {
        case MooClient::State::Connecting: m_state.setPublicLink("connecting"); break;
        // Roon lists Loom under Settings > Extensions until the user enables it.
        case MooClient::State::WaitingForApproval: m_state.setPublicLink("pairing"); break;
        case MooClient::State::Registered: m_state.setPublicLink("connected"); break;
        default: break;
        }
    });
    moo->registered.connect(m_life, [this](const std::string &, const std::string &) { onRegistered(); });
    moo->closed.connect(m_life, [this](const std::string &reason) {
        logWarning("loom: public link closed: {}", reason);
        m_state.setPublicLink("offline");
        m_zones.clear();
        m_order.clear();
        publishZones();
        m_retry.start(kRetryMs[std::min(m_attempt, int(std::size(kRetryMs)) - 1)]);
        ++m_attempt;
    });
    moo->open(m_core.host, m_core.httpPort);
}

void PublicLink2::onRegistered()
{
    m_attempt = 0;
    m_moo->setStatus("Connected", false);
    m_moo->request(kTransport + "/subscribe_zones", Json{{"subscription_key", 1}}, [this, g = m_life.guard()](const Message &m) {
        if (g)
            onZones(m);
    });
}

void PublicLink2::onZones(const Message &m)
{
    const Json &b = m.body;
    auto put = [this](const Json &v) {
        const Json z = qjObject(v);
        const std::string id = qjString(z, "zone_id", {});
        if (std::find(m_order.begin(), m_order.end(), id) == m_order.end())
            m_order.push_back(id);
        // Changed zones can arrive without now_playing while it's unchanged; keep the last one.
        Json merged = z;
        const auto old = m_zones.find(id);
        if (!z.contains("now_playing") && old != m_zones.end() && qjString(z, "state", {}) != "stopped")
            copyMember(merged, "now_playing", old->second, "now_playing");
        m_zones[id] = merged;
    };
    bool structural = false;
    if (m.name == "Subscribed") {
        m_zones.clear();
        m_order.clear();
        for (const Json &v : qjArray(jget(b, "zones")))
            put(v);
        structural = true;
    } else if (m.name == "Changed") {
        for (const Json &v : qjArray(jget(b, "zones_removed"))) {
            const std::string id = qjString(v, {});
            m_zones.erase(id);
            std::erase(m_order, id);
            structural = true;
        }
        const std::string curZone = m_state.currentZoneId();
        bool curSeekChanged = false;
        for (const char *key : {"zones_added", "zones_changed"})
            for (const Json &v : qjArray(jget(b, key))) {
                put(v);
                structural = true;
            }
        // Seek ticks (about once a second while playing): position only.
        for (const Json &v : qjArray(jget(b, "zones_seek_changed"))) {
            const Json s = qjObject(v);
            const std::string zid = qjString(s, "zone_id", {});
            if (zid == curZone)
                curSeekChanged = true;
            const auto it = m_zones.find(zid);
            if (it == m_zones.end())
                continue;
            Json np = qjObject(jget(it->second, "now_playing"));
            copyMember(np, "seek_position", s, "seek_position");
            it->second["now_playing"] = np;
            copyMember(it->second, "queue_time_remaining", s, "queue_time_remaining");
        }
        if (structural)
            publishZones();
        else if (curSeekChanged)
            publishPlayback(true);
        return;
    }
    if (structural)
        publishZones();
    else
        publishPlayback(false);
}

Json PublicLink2::toUi(const Json &z)
{
    Json outputs = Json::array();
    for (const Json &ov : qjArray(jget(z, "outputs"))) {
        const Json o = qjObject(ov);
        const Json vol = qjObject(jget(o, "volume"));
        outputs.push_back(Json{
            {"id", qjString(o, "output_id", {})},
            {"name", qjString(o, "display_name", {})},
            {"hasVolume", !vol.empty() && vol.contains("value")},
            {"volumeType", qjString(vol, "type", {})},
            {"volume", qjDouble(vol, "value", 0)},
            {"min", qjDouble(vol, "min", 0)},
            {"max", qjDouble(vol, "max", 100)},
            {"step", qjDouble(vol, "step", 1)},
            {"muted", qjBool(vol, "is_muted", false)},
        });
    }
    const Json settings = qjObject(jget(z, "settings"));
    const Json npj = qjObject(jget(z, "now_playing"));
    Json np = Json::object();
    if (!npj.empty()) {
        const Json three = qjObject(jget(npj, "three_line"));
        const std::string key = qjString(npj, "image_key", {});
        np = Json{
            {"title", qjString(three, "line1", {})},
            {"artist", qjString(three, "line2", {})},
            {"album", qjString(three, "line3", {})},
            // Public image keys are served at /api/image/<key>.
            {"image", key.empty() ? std::string() : "api:" + key},
            {"length", qjInt(npj, "length", 0)},
            {"position", qjDouble(npj, "seek_position", 0)},
        };
    }
    return Json{
        {"id", qjString(z, "zone_id", {})},
        {"name", qjString(z, "display_name", {})},
        {"state", qjString(z, "state", {})},
        {"device", "speaker"},
        {"loop", qjString(settings, "loop", {})},
        {"shuffle", qjBool(settings, "shuffle", false)},
        {"radio", qjBool(settings, "auto_radio", false)},
        {"canSeek", qjBool(z, "is_seek_allowed", false)},
        {"canNext", qjBool(z, "is_next_allowed", false)},
        {"canPrevious", qjBool(z, "is_previous_allowed", false)},
        {"outputs", outputs},
        {"nowPlaying", np},
    };
}

void PublicLink2::publishZones()
{
    Json zones = Json::array();
    for (const std::string &id : m_order)
        if (const auto it = m_zones.find(id); it != m_zones.end())
            zones.push_back(toUi(it->second));
    m_state.setZones(zones);
    publishPlayback();
}

void PublicLink2::publishPlayback(bool exactTick)
{
    const auto it = m_zones.find(m_state.currentZoneId());
    const Json z = it == m_zones.end() ? Json::object() : it->second;
    const Json np = qjObject(jget(z, "now_playing"));
    m_state.setPlayback(qjDouble(np, "seek_position", 0), qjString(z, "state", {}) == "playing", exactTick);
}

Json PublicLink2::outputOf(const std::string &outputId) const
{
    for (const auto &[id, z] : m_zones)
        for (const Json &ov : qjArray(jget(z, "outputs")))
            if (qjString(ov, "output_id", {}) == outputId)
                return qjObject(ov);
    return Json::object();
}

void PublicLink2::handleCommand(const std::string &command, const Json &args)
{
    if (!m_moo || m_moo->state() != MooClient::State::Registered)
        return;
    // Transport commands may name a zone (the zone picker's per-zone play/pause); else the selected one.
    const std::string given = jstr(args, "zone");
    const std::string zone = given.empty() ? m_state.currentZoneId() : given;
    if (zone.empty())
        return;
    // Grouping and transfer go through Roon's own Transport calls while the internal link is up (LiveTransport2.cpp);
    // the extension API's group_outputs / ungroup_outputs / transfer_zone are the fallback without it.
    if ((command == "transfer" || command == "group" || command == "ungroup") && jstr(m_state.props.get("internalLink")) == "connected")
        return;
    const Guard g = m_life.guard();
    if (command == "playpause" || command == "next" || command == "previous" || command == "stop") {
        m_moo->request(kTransport + "/control", Json{{"zone_or_output_id", zone}, {"control", command}});
    } else if (command == "transfer") {
        m_moo->request(kTransport + "/transfer_zone",
                       Json{{"from_zone_or_output_id", zone}, {"to_zone_or_output_id", jstr(args, "to")}},
                       [this, g](const Message &m) {
                           if (g && m.verb == "COMPLETE" && m.name != "Success")
                               m_state.notify(std::format("Roon refused the transfer ({}).", m.name));
                       });
    } else if (command == "group" || command == "ungroup") {
        Json outputs = Json::array();
        if (command == "group") {
            for (const std::string &id : jstringList(jget(args, "outputs")))
                outputs.push_back(id);
        } else if (const auto it = m_zones.find(zone); it != m_zones.end()) {
            for (const Json &o : qjArray(jget(it->second, "outputs")))
                outputs.push_back(jget(qjObject(o), "output_id"));
        }
        m_moo->request(kTransport + (command == "group" ? "/group_outputs" : "/ungroup_outputs"), Json{{"output_ids", outputs}},
                       [this, g, command](const Message &m) {
                           if (g && m.verb == "COMPLETE" && m.name != "Success")
                               m_state.notify(std::format("Roon refused to {} ({}).", command, m.name));
                       });
    } else if (command == "seek") {
        m_moo->request(kTransport + "/seek",
                       Json{{"zone_or_output_id", zone}, {"how", "absolute"}, {"seconds", qRound(jdouble(args, "seconds"))}});
    } else if (command == "volume") {
        m_moo->request(kTransport + "/change_volume",
                       Json{{"output_id", jstr(args, "output")}, {"how", "absolute"}, {"value", jdouble(args, "value")}});
    } else if (command == "mute") {
        const std::string out = jstr(args, "output");
        const bool muted = qjBool(qjObject(jget(outputOf(out), "volume")), "is_muted", false);
        m_moo->request(kTransport + "/mute", Json{{"output_id", out}, {"how", muted ? "unmute" : "mute"}});
    } else if (command == "loop" || command == "shuffle" || command == "radio") {
        Json body{{"zone_or_output_id", zone}};
        if (command == "loop")
            body["loop"] = jstr(args, "mode");
        else if (command == "shuffle")
            body["shuffle"] = jbool(args, "on");
        else
            body["auto_radio"] = jbool(args, "on");
        m_moo->request(kTransport + "/change_settings", body);
    }
}

} // namespace loom::daemon2
