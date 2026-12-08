#include "MprisService2.h"

#include "Ipc.h"

#include "base/IniSettings.h"
#include "base/Log.h"
#include "base/Strings.h"

#include <systemd/sd-bus.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace loom::daemon2 {

using namespace loom::base;

namespace {

constexpr const char *kRootIface = "org.mpris.MediaPlayer2";
constexpr const char *kPlayerIface = "org.mpris.MediaPlayer2.Player";
constexpr const char *kPropsIface = "org.freedesktop.DBus.Properties";

// "/codes/noa/Loom/track/<id>": ASCII letters, digits and '_' stay, other ASCII becomes '_' (as in
// Qt). Qt also kept non-ASCII letters and digits, which no D-Bus object path may contain (an element
// is [A-Za-z0-9_]); here every UTF-16 unit above ASCII is written "_uXXXX", so the path is valid and
// two titles of the same length don't collide. Only reached when the track has no oid.
std::string sanitizeTrackId(const std::string &raw)
{
    if (raw.empty())
        return "/codes/noa/Loom/track/0";
    std::string out = "/codes/noa/Loom/track/";
    auto unit = [&out](uint32_t u) { out += std::format("_u{:04x}", u); };
    size_t i = 0;
    while (i < raw.size()) {
        const char32_t c = utf8Next(raw, i);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') {
            out += char(c);
        } else if (c < 0x80) {
            out += '_';
        } else if (c >= 0x10000) {
            unit(0xd800 + ((c - 0x10000) >> 10));
            unit(0xdc00 + ((c - 0x10000) & 0x3ff));
        } else {
            unit(c);
        }
    }
    return out;
}

// QVariantMap::value(key, def).toDouble(): the default only when the key is missing.
double valueOr(const Json &m, const char *key, double def)
{
    return jhas(m, key) ? jdouble(jget(m, key)) : def;
}

} // namespace

MprisService2::MprisService2(DaemonState &state, const std::string &busAddress)
    : m_state(state)
    , m_dryRun(std::getenv("LOOM_DRY_RUN") != nullptr)
{
    m_enabled = IniSettings(m_state.settingsFile()).boolValue("mpris/enabled", true);

    int r;
    if (busAddress.empty()) {
        r = sd_bus_open_user(&m_bus);
    } else {
        r = sd_bus_new(&m_bus);
        if (r >= 0)
            r = sd_bus_set_address(m_bus, busAddress.c_str());
        if (r >= 0)
            r = sd_bus_set_bus_client(m_bus, 1);
        if (r >= 0)
            r = sd_bus_start(m_bus);
    }
    if (r < 0) {
        logWarning("loomd: no session bus for MPRIS: {}", std::strerror(-r));
        m_bus = sd_bus_flush_close_unref(m_bus);
    } else {
        sd_bus_attach_event(m_bus, m_state.loop().event(), 0);
        sd_bus_match_signal(m_bus, &m_watchSlot, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                            "NameOwnerChanged", &MprisService2::onNameOwnerChanged, this);
        checkDmsService();
    }

    m_conns.push_back(m_state.nowPlayingChanged.scoped([this] { syncPlaybackState(); }));
    m_conns.push_back(m_state.currentZoneChanged.scoped([this] { syncPlaybackState(); }));
    m_conns.push_back(m_state.props.changed.scoped([this](const std::string &name) {
        if (name == "artBase" || name == "nowPlayingInfo")
            syncPlaybackState();
    }));
    m_conns.push_back(m_state.positionChanged.scoped([this] { emitSeeked(); }));
    m_conns.push_back(m_state.commandRequested.scoped([this](const std::string &cmd, const Json &args) {
        if (cmd == "setMprisEnabled")
            setEnabled(jboolOr(args, "enabled", true));
    }));

    updateRegistration();
    publishStatus();
}

MprisService2::~MprisService2()
{
    m_life.reset();
    m_conns.clear();
    if (m_registered) {
        m_rootSlot = sd_bus_slot_unref(m_rootSlot);
        m_playerSlot = sd_bus_slot_unref(m_playerSlot);
        sd_bus_release_name(m_bus, kServiceName);
        m_registered = false;
    }
    m_watchSlot = sd_bus_slot_unref(m_watchSlot);
    if (m_bus) {
        sd_bus_detach_event(m_bus);
        m_bus = sd_bus_flush_close_unref(m_bus);
    }
}

void MprisService2::checkDmsService()
{
    sd_bus_error err = SD_BUS_ERROR_NULL;
    sd_bus_message *reply = nullptr;
    if (sd_bus_call_method(m_bus, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", &err,
                           &reply, "s", kDmsRoonService) >= 0) {
        int has = 0;
        if (sd_bus_message_read(reply, "b", &has) >= 0)
            m_dmsDetected = has != 0;
    }
    sd_bus_message_unref(reply);
    sd_bus_error_free(&err);
}

// QDBusServiceWatcher: registered when the name gets an owner, unregistered when it loses it
// (an owner handing over to another is neither).
int MprisService2::onNameOwnerChanged(sd_bus_message *m, void *userdata, sd_bus_error *)
{
    auto *self = static_cast<MprisService2 *>(userdata);
    const char *name = nullptr, *oldOwner = nullptr, *newOwner = nullptr;
    if (sd_bus_message_read(m, "sss", &name, &oldOwner, &newOwner) < 0 || !name || std::strcmp(name, kDmsRoonService) != 0)
        return 0;
    const bool hadOwner = oldOwner && *oldOwner, hasOwner = newOwner && *newOwner;
    if (!hadOwner && hasOwner)
        self->m_dmsDetected = true;
    else if (hadOwner && !hasOwner)
        self->m_dmsDetected = false;
    else
        return 0;
    self->updateRegistration();
    self->publishStatus();
    return 0;
}

void MprisService2::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    {
        IniSettings s(m_state.settingsFile());
        s.setValue("mpris/enabled", m_enabled);
    }
    updateRegistration();
    publishStatus();
}

void MprisService2::updateRegistration()
{
    static const sd_bus_vtable rootVtable[] = {
        SD_BUS_VTABLE_START(0),
        SD_BUS_PROPERTY("CanQuit", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanRaise", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("HasTrackList", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("Identity", "s", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("DesktopEntry", "s", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("SupportedUriSchemes", "as", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("SupportedMimeTypes", "as", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_METHOD("Raise", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Quit", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_VTABLE_END,
    };
    static const sd_bus_vtable playerVtable[] = {
        SD_BUS_VTABLE_START(0),
        SD_BUS_PROPERTY("PlaybackStatus", "s", &MprisService2::onGetProperty, 0, 0),
        SD_BUS_WRITABLE_PROPERTY("LoopStatus", "s", &MprisService2::onGetProperty, &MprisService2::onSetProperty, 0, 0),
        SD_BUS_WRITABLE_PROPERTY("Rate", "d", &MprisService2::onGetProperty, &MprisService2::onSetProperty, 0, 0),
        SD_BUS_WRITABLE_PROPERTY("Shuffle", "b", &MprisService2::onGetProperty, &MprisService2::onSetProperty, 0, 0),
        SD_BUS_PROPERTY("Metadata", "a{sv}", &MprisService2::onGetProperty, 0, 0),
        SD_BUS_WRITABLE_PROPERTY("Volume", "d", &MprisService2::onGetProperty, &MprisService2::onSetProperty, 0, 0),
        SD_BUS_PROPERTY("Position", "x", &MprisService2::onGetProperty, 0, 0),
        SD_BUS_PROPERTY("MinimumRate", "d", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("MaximumRate", "d", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanGoNext", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanGoPrevious", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanPlay", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanPause", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanSeek", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_PROPERTY("CanControl", "b", &MprisService2::onGetProperty, 0, SD_BUS_VTABLE_PROPERTY_CONST),
        SD_BUS_METHOD("Next", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Previous", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Pause", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("PlayPause", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Stop", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Play", "", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("Seek", "x", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("SetPosition", "ox", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_METHOD("OpenUri", "s", "", &MprisService2::onMethod, SD_BUS_VTABLE_UNPRIVILEGED),
        SD_BUS_SIGNAL("Seeked", "x", 0),
        SD_BUS_VTABLE_END,
    };

    const bool want = m_enabled && !m_dmsDetected && !m_dryRun;
    if (!m_bus) {
        m_registered = false;
        return;
    }
    if (want && !m_registered) {
        const bool ok = sd_bus_add_object_vtable(m_bus, &m_rootSlot, kObjectPath, kRootIface, rootVtable, this) >= 0
                     && sd_bus_add_object_vtable(m_bus, &m_playerSlot, kObjectPath, kPlayerIface, playerVtable, this) >= 0
                     && sd_bus_request_name(m_bus, kServiceName, 0) >= 0;
        if (ok) {
            m_registered = true;
            m_lastStatus.clear();
            m_lastMetadata.clear();
            syncPlaybackState();
        } else {
            m_rootSlot = sd_bus_slot_unref(m_rootSlot);
            m_playerSlot = sd_bus_slot_unref(m_playerSlot);
            m_registered = false;
        }
    } else if (!want && m_registered) {
        m_rootSlot = sd_bus_slot_unref(m_rootSlot);
        m_playerSlot = sd_bus_slot_unref(m_playerSlot);
        sd_bus_release_name(m_bus, kServiceName);
        m_registered = false;
    }
}

Json MprisService2::status() const
{
    return Json{
        {"enabled", m_enabled},
        {"active", m_registered},
        {"dmsDetected", m_dmsDetected},
        {"autoDisabled", m_enabled && m_dmsDetected},
        {"serviceName", kServiceName},
    };
}

void MprisService2::publishStatus()
{
    m_state.setMprisStatus(status());
}

// ---- what the properties read --------------------------------------------------------------------

std::string MprisService2::playbackStatus() const
{
    const Json np = m_state.nowPlaying();
    const std::string st = toLowerAscii(jstr(np, "state"));
    if (st == "playing" || m_state.playing())
        return "Playing";
    if (st == "paused" || !jstr(np, "title").empty())
        return "Paused";
    return "Stopped";
}

std::string MprisService2::loopStatus() const
{
    const std::string loop = toLowerAscii(jstr(m_state.currentZone(), "loop"));
    if (loop == "loop_one")
        return "Track";
    if (loop == "loop")
        return "Playlist";
    return "None";
}

bool MprisService2::shuffle() const
{
    return jbool(m_state.currentZone(), "shuffle");
}

MprisService2::Metadata MprisService2::metadata() const
{
    const Json np = m_state.nowPlaying();
    const std::string title = jstr(np, "title");
    if (title.empty())
        return {};
    Metadata md;
    const std::string oid = jstr(m_state.props.get("nowPlayingInfo"), "oid");
    md["mpris:trackid"] = MetaValue::text('o', sanitizeTrackId(!oid.empty() ? oid : title));
    const double lenSec = jdouble(np, "length");
    if (lenSec > 0.0)
        md["mpris:length"] = MetaValue::number(int64_t(std::llround(lenSec * 1'000'000.0)));
    const std::string img = jstr(np, "image");
    if (!img.empty()) {
        const std::string url = m_state.artUrl(img, 600);
        if (!url.empty())
            md["mpris:artUrl"] = MetaValue::text('s', url);
    }
    md["xesam:title"] = MetaValue::text('s', title);
    // Roon's names in the user's name language (高木さん, not the extension API's romanized "Takagi-san"), one entry per
    // performer as xesam:artist intends; the API's joined string only until nowPlayingInfo has arrived.
    const Json &info = m_state.props.get("nowPlayingInfo");
    const Json mainPerfs = asArray(jget(info, "mainPerformers"));
    std::vector<std::string> artists;
    for (const Json &p : mainPerfs.empty() ? asArray(jget(info, "performedBy")) : mainPerfs) {
        const std::string name = jstr(p, "name");
        if (!name.empty())
            artists.push_back(name);
    }
    if (artists.empty()) {
        const std::string artist = jstr(np, "artist");
        if (!artist.empty())
            artists.push_back(artist);
    }
    if (!artists.empty())
        md["xesam:artist"] = MetaValue::strings(artists);
    std::string album = jstr(info, "albumTitle");
    if (album.empty())
        album = jstr(np, "album");
    if (!album.empty())
        md["xesam:album"] = MetaValue::text('s', album);
    return md;
}

// The zone's first output with a volume, scaled to 0..1. Outputs carry it flat: volume, min, max,
// hasVolume (see docs/ipc-protocol.md).
double MprisService2::volume() const
{
    for (const Json &o : asArray(jget(m_state.currentZone(), "outputs"))) {
        if (jbool(o, "hasVolume")) {
            const double mn = valueOr(o, "min", 0.0);
            const double mx = valueOr(o, "max", 100.0);
            const double cur = jdouble(o, "volume");
            if (mx > mn)
                return std::clamp((cur - mn) / (mx - mn), 0.0, 1.0);
        }
    }
    return 1.0;
}

int64_t MprisService2::positionUs() const
{
    return int64_t(std::llround(std::max(0.0, m_state.position()) * 1'000'000.0));
}

// ---- what the setters and methods do -------------------------------------------------------------

void MprisService2::setLoopStatus(const std::string &status)
{
    std::string mode = "disabled";
    if (status == "Track")
        mode = "loop_one";
    else if (status == "Playlist")
        mode = "loop";
    m_state.setLoop(mode);
}

void MprisService2::setShuffle(bool on)
{
    m_state.setShuffle(on);
}

void MprisService2::setVolume(double v)
{
    const double clamped = std::clamp(v, 0.0, 1.0);
    for (const Json &o : asArray(jget(m_state.currentZone(), "outputs"))) {
        const std::string oid = jstr(o, "id");
        if (!oid.empty() && jbool(o, "hasVolume")) {
            const double mn = valueOr(o, "min", 0.0);
            const double mx = valueOr(o, "max", 100.0);
            if (mx > mn) {
                m_state.setVolume(oid, int(std::llround(mn + clamped * (mx - mn))));
                return;
            }
        }
    }
}

void MprisService2::seekOffsetUs(int64_t offsetUs)
{
    const double targetSec = std::max(0.0, m_state.position() + double(offsetUs) / 1'000'000.0);
    m_state.seekMs(int64_t(std::llround(targetSec * 1000.0)));
}

void MprisService2::setPositionUs(int64_t positionUs)
{
    m_state.seekMs(std::max<int64_t>(0, positionUs / 1000));
}

// ---- D-Bus ---------------------------------------------------------------------------------------

int MprisService2::appendMetadata(sd_bus_message *m, const Metadata &md)
{
    int r = sd_bus_message_open_container(m, 'a', "{sv}");
    for (const auto &[key, v] : md) {
        if (r < 0)
            break;
        r = sd_bus_message_open_container(m, 'e', "sv");
        if (r >= 0)
            r = sd_bus_message_append(m, "s", key.c_str());
        switch (v.type) {
        case 'o':
            if (r >= 0)
                r = sd_bus_message_append(m, "v", "o", v.s.c_str());
            break;
        case 's':
            if (r >= 0)
                r = sd_bus_message_append(m, "v", "s", v.s.c_str());
            break;
        case 'x':
            if (r >= 0)
                r = sd_bus_message_append(m, "v", "x", v.x);
            break;
        case 'a':
            if (r >= 0)
                r = sd_bus_message_open_container(m, 'v', "as");
            if (r >= 0)
                r = sd_bus_message_open_container(m, 'a', "s");
            for (const std::string &s : v.list)
                if (r >= 0)
                    r = sd_bus_message_append(m, "s", s.c_str());
            if (r >= 0)
                r = sd_bus_message_close_container(m);
            if (r >= 0)
                r = sd_bus_message_close_container(m);
            break;
        }
        if (r >= 0)
            r = sd_bus_message_close_container(m);
    }
    if (r >= 0)
        r = sd_bus_message_close_container(m);
    return r;
}

int MprisService2::onGetProperty(sd_bus *, const char *, const char *, const char *prop, sd_bus_message *reply, void *userdata,
                                 sd_bus_error *)
{
    auto *self = static_cast<MprisService2 *>(userdata);
    const std::string_view p = prop;
    // org.mpris.MediaPlayer2
    if (p == "CanQuit" || p == "CanRaise" || p == "HasTrackList")
        return sd_bus_message_append(reply, "b", 0);
    if (p == "Identity")
        return sd_bus_message_append(reply, "s", "Loom");
    if (p == "DesktopEntry")
        return sd_bus_message_append(reply, "s", "codes.noa.Loom");
    if (p == "SupportedUriSchemes" || p == "SupportedMimeTypes")
        return sd_bus_message_append_strv(reply, nullptr);
    // org.mpris.MediaPlayer2.Player
    if (p == "PlaybackStatus")
        return sd_bus_message_append(reply, "s", self->playbackStatus().c_str());
    if (p == "LoopStatus")
        return sd_bus_message_append(reply, "s", self->loopStatus().c_str());
    if (p == "Rate" || p == "MinimumRate" || p == "MaximumRate")
        return sd_bus_message_append(reply, "d", 1.0);
    if (p == "Shuffle")
        return sd_bus_message_append(reply, "b", int(self->shuffle()));
    if (p == "Metadata")
        return appendMetadata(reply, self->metadata());
    if (p == "Volume")
        return sd_bus_message_append(reply, "d", self->volume());
    if (p == "Position")
        return sd_bus_message_append(reply, "x", self->positionUs());
    // CanGoNext, CanGoPrevious, CanPlay, CanPause, CanSeek, CanControl
    return sd_bus_message_append(reply, "b", 1);
}

int MprisService2::onSetProperty(sd_bus *, const char *, const char *, const char *prop, sd_bus_message *value, void *userdata,
                                 sd_bus_error *)
{
    auto *self = static_cast<MprisService2 *>(userdata);
    const std::string_view p = prop;
    int r = 0;
    if (p == "LoopStatus") {
        const char *s = nullptr;
        r = sd_bus_message_read(value, "s", &s);
        if (r >= 0)
            self->setLoopStatus(s ? s : "");
    } else if (p == "Shuffle") {
        int b = 0;
        r = sd_bus_message_read(value, "b", &b);
        if (r >= 0)
            self->setShuffle(b != 0);
    } else if (p == "Volume") {
        double d = 0;
        r = sd_bus_message_read(value, "d", &d);
        if (r >= 0)
            self->setVolume(d);
    } else if (p == "Rate") {
        double d = 0;
        r = sd_bus_message_read(value, "d", &d);   // fixed at 1.0
    }
    return r < 0 ? r : 1;
}

int MprisService2::onMethod(sd_bus_message *m, void *userdata, sd_bus_error *)
{
    auto *self = static_cast<MprisService2 *>(userdata);
    const std::string_view member = sd_bus_message_get_member(m);
    if (member == "Next") {
        self->m_state.next();
    } else if (member == "Previous") {
        self->m_state.previous();
    } else if (member == "Pause") {
        if (self->m_state.playing())
            self->m_state.playPause();
    } else if (member == "Play") {
        if (!self->m_state.playing())
            self->m_state.playPause();
    } else if (member == "PlayPause") {
        self->m_state.playPause();
    } else if (member == "Stop") {
        self->m_state.stop();
    } else if (member == "Seek") {
        int64_t off = 0;
        const int r = sd_bus_message_read(m, "x", &off);
        if (r < 0)
            return r;
        self->seekOffsetUs(off);
    } else if (member == "SetPosition") {
        const char *track = nullptr;
        int64_t pos = 0;
        const int r = sd_bus_message_read(m, "ox", &track, &pos);
        if (r < 0)
            return r;
        self->setPositionUs(pos);
    }
    // Raise, Quit, OpenUri: nothing (CanRaise / CanQuit are false, no URI schemes).
    return sd_bus_reply_method_return(m, "");
}

void MprisService2::emitSeeked()
{
    if (m_registered && m_bus)
        sd_bus_emit_signal(m_bus, kObjectPath, kPlayerIface, "Seeked", "x", positionUs());
}

void MprisService2::syncPlaybackState()
{
    if (!m_registered || !m_bus)
        return;
    // QVariantMap order: LoopStatus, Metadata, PlaybackStatus, Shuffle, Volume.
    bool loopChanged = false, mdChanged = false, statusChanged = false, shuffleChanged = false, volumeChanged = false;
    const std::string st = playbackStatus();
    if (st != m_lastStatus) {
        m_lastStatus = st;
        statusChanged = true;
    }
    const Metadata md = metadata();
    if (md != m_lastMetadata) {
        m_lastMetadata = md;
        mdChanged = true;
    }
    const std::string lp = loopStatus();
    if (lp != m_lastLoop) {
        m_lastLoop = lp;
        loopChanged = true;
    }
    const bool sh = shuffle();
    if (sh != m_lastShuffle) {
        m_lastShuffle = sh;
        shuffleChanged = true;
    }
    const double vol = volume();
    if (std::abs(vol - m_lastVolume) > 0.005) {
        m_lastVolume = vol;
        volumeChanged = true;
    }
    if (!loopChanged && !mdChanged && !statusChanged && !shuffleChanged && !volumeChanged)
        return;

    sd_bus_message *sig = nullptr;
    int r = sd_bus_message_new_signal(m_bus, &sig, kObjectPath, kPropsIface, "PropertiesChanged");
    if (r >= 0)
        r = sd_bus_message_append(sig, "s", kPlayerIface);
    if (r >= 0)
        r = sd_bus_message_open_container(sig, 'a', "{sv}");
    auto entry = [&](const char *name, auto &&appendValue) {
        if (r >= 0)
            r = sd_bus_message_open_container(sig, 'e', "sv");
        if (r >= 0)
            r = sd_bus_message_append(sig, "s", name);
        if (r >= 0)
            r = appendValue();
        if (r >= 0)
            r = sd_bus_message_close_container(sig);
    };
    if (loopChanged)
        entry("LoopStatus", [&] { return sd_bus_message_append(sig, "v", "s", lp.c_str()); });
    if (mdChanged)
        entry("Metadata", [&] {
            int q = sd_bus_message_open_container(sig, 'v', "a{sv}");
            if (q >= 0)
                q = appendMetadata(sig, md);
            if (q >= 0)
                q = sd_bus_message_close_container(sig);
            return q;
        });
    if (statusChanged)
        entry("PlaybackStatus", [&] { return sd_bus_message_append(sig, "v", "s", st.c_str()); });
    if (shuffleChanged)
        entry("Shuffle", [&] { return sd_bus_message_append(sig, "v", "b", int(sh)); });
    if (volumeChanged)
        entry("Volume", [&] { return sd_bus_message_append(sig, "v", "d", vol); });
    if (r >= 0)
        r = sd_bus_message_close_container(sig);
    if (r >= 0)
        r = sd_bus_message_append_strv(sig, nullptr);
    if (r >= 0)
        sd_bus_send(m_bus, sig, nullptr);
    else
        logWarning("loomd: MPRIS PropertiesChanged: {}", std::strerror(-r));
    sd_bus_message_unref(sig);
}

} // namespace loom::daemon2
