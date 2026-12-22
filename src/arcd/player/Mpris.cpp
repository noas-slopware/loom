#include "Mpris.h"

#include "base/Log.h"

#include <systemd/sd-bus.h>

#include <cmath>
#include <cstring>

namespace arc::player {

using namespace loom::base;

namespace {

constexpr const char *kPath = "/org/mpris/MediaPlayer2";
constexpr const char *kName = "org.mpris.MediaPlayer2.Arc";

Player &playerOf(void *userdata) { return static_cast<Mpris *>(userdata)->player(); }

std::string statusOf(const Player &p)
{
    const std::string s = p.state();
    if (s == "playing" || s == "buffering")
        return "Playing";
    if (s == "paused")
        return "Paused";
    return "Stopped";
}

std::string loopOf(const Player &p)
{
    const std::string r = p.repeat();
    return r == "one" ? "Track" : (r == "all" ? "Playlist" : "None");
}

std::string trackPath(const Player &p)
{
    std::string id = jstr(p.nowPlaying(), "trackId");
    if (id.empty())
        return "/org/mpris/MediaPlayer2/TrackList/NoTrack";
    std::string out = "/codes/noa/Arc/track/";
    for (char c : id)
        out += std::isalnum(static_cast<unsigned char>(c)) ? c : '_';
    return out;
}

int appendMetadata(sd_bus_message *m, const Player &p)
{
    const Json &now = p.nowPlaying();
    int r = sd_bus_message_open_container(m, 'a', "{sv}");
    if (r < 0)
        return r;
    auto str = [&](const char *key, const std::string &v) {
        if (v.empty())
            return;
        sd_bus_message_append(m, "{sv}", key, "s", v.c_str());
    };
    sd_bus_message_append(m, "{sv}", "mpris:trackid", "o", trackPath(p).c_str());
    const double len = jdouble(now, "lengthSeconds");
    if (len > 0)
        sd_bus_message_append(m, "{sv}", "mpris:length", "x", int64_t(len * 1e6));
    str("xesam:title", jstr(now, "title"));
    str("xesam:album", jstr(now, "album"));
    if (const std::string a = jstr(now, "artist"); !a.empty()) {
        sd_bus_message_open_container(m, 'e', "sv");
        sd_bus_message_append(m, "s", "xesam:artist");
        sd_bus_message_open_container(m, 'v', "as");
        sd_bus_message_append(m, "as", 1, a.c_str());
        sd_bus_message_close_container(m);
        sd_bus_message_close_container(m);
    }
    if (const std::string art = p.artPath(); !art.empty())
        str("mpris:artUrl", "file://" + art);
    return sd_bus_message_close_container(m);
}

int getProp(sd_bus *, const char *, const char *, const char *property, sd_bus_message *reply, void *userdata, sd_bus_error *)
{
    Player &p = playerOf(userdata);
    const std::string prop = property;
    if (prop == "PlaybackStatus")
        return sd_bus_message_append(reply, "s", statusOf(p).c_str());
    if (prop == "LoopStatus")
        return sd_bus_message_append(reply, "s", loopOf(p).c_str());
    if (prop == "Shuffle")
        return sd_bus_message_append(reply, "b", int(p.shuffle()));
    if (prop == "Metadata")
        return appendMetadata(reply, p);
    if (prop == "Position")
        return sd_bus_message_append(reply, "x", int64_t(p.position() * 1e6));
    if (prop == "Volume")
        return sd_bus_message_append(reply, "d", p.outputs() ? p.outputs()->fraction() : 1.0);
    if (prop == "Rate" || prop == "MinimumRate" || prop == "MaximumRate")
        return sd_bus_message_append(reply, "d", 1.0);
    if (prop == "CanGoNext")
        return sd_bus_message_append(reply, "b", int(p.canNext()));
    if (prop == "CanGoPrevious")
        return sd_bus_message_append(reply, "b", int(p.canPrevious()));
    if (prop == "CanPlay" || prop == "CanPause")
        return sd_bus_message_append(reply, "b", int(!jstr(p.nowPlaying(), "trackId").empty()));
    if (prop == "CanSeek")
        return sd_bus_message_append(reply, "b", int(jdouble(p.nowPlaying(), "lengthSeconds") > 0));
    if (prop == "CanControl")
        return sd_bus_message_append(reply, "b", 1);
    // root interface
    if (prop == "CanQuit" || prop == "CanRaise" || prop == "HasTrackList" || prop == "CanSetFullscreen" || prop == "Fullscreen")
        return sd_bus_message_append(reply, "b", 0);
    if (prop == "Identity")
        return sd_bus_message_append(reply, "s", "Loom ARC");
    if (prop == "DesktopEntry")
        return sd_bus_message_append(reply, "s", "arcd");
    if (prop == "SupportedUriSchemes" || prop == "SupportedMimeTypes")
        return sd_bus_message_append(reply, "as", 0);
    return -EINVAL;
}

int setProp(sd_bus *, const char *, const char *, const char *property, sd_bus_message *value, void *userdata, sd_bus_error *)
{
    Player &p = playerOf(userdata);
    const std::string prop = property;
    if (prop == "LoopStatus") {
        const char *s = nullptr;
        int r = sd_bus_message_read(value, "s", &s);
        if (r < 0)
            return r;
        const std::string v = s;
        p.setRepeat(v == "Track" ? "one" : (v == "Playlist" ? "all" : "off"));
        return 1;
    }
    if (prop == "Shuffle") {
        int b = 0;
        int r = sd_bus_message_read(value, "b", &b);
        if (r < 0)
            return r;
        p.setShuffle(b != 0);
        return 1;
    }
    if (prop == "Volume" || prop == "Rate") {
        double d;
        if (sd_bus_message_read(value, "d", &d) < 0)
            return -EINVAL;
        if (prop == "Volume" && p.outputs())
            p.outputs()->setFraction(d);
        return 1;   // the rate is fixed at 1.0
    }
    return -EINVAL;
}

int method(sd_bus_message *m, void *userdata, sd_bus_error *)
{
    Player &p = playerOf(userdata);
    const std::string name = sd_bus_message_get_member(m);
    if (name == "Play")
        p.resume();
    else if (name == "Pause")
        p.pause();
    else if (name == "PlayPause")
        p.playPause();
    else if (name == "Stop")
        p.stop();
    else if (name == "Next")
        p.next();
    else if (name == "Previous")
        p.previous();
    else if (name == "Seek") {
        int64_t off = 0;
        sd_bus_message_read(m, "x", &off);
        p.seek(p.position() + double(off) / 1e6);
    } else if (name == "SetPosition") {
        const char *track = nullptr;
        int64_t pos = 0;
        sd_bus_message_read(m, "ox", &track, &pos);
        if (track && trackPath(p) == track)
            p.seek(double(pos) / 1e6);
    }
    return sd_bus_reply_method_return(m, nullptr);
}

int rootMethod(sd_bus_message *m, void *, sd_bus_error *) { return sd_bus_reply_method_return(m, nullptr); }

const sd_bus_vtable kRoot[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Raise", "", "", rootMethod, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Quit", "", "", rootMethod, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("CanQuit", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("CanRaise", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("HasTrackList", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("Identity", "s", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("DesktopEntry", "s", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("SupportedUriSchemes", "as", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("SupportedMimeTypes", "as", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_VTABLE_END};

const sd_bus_vtable kPlayer[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Play", "", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Pause", "", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("PlayPause", "", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Stop", "", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Next", "", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Previous", "", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("Seek", "x", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("SetPosition", "ox", "", method, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_PROPERTY("PlaybackStatus", "s", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_WRITABLE_PROPERTY("LoopStatus", "s", getProp, setProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_WRITABLE_PROPERTY("Shuffle", "b", getProp, setProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("Metadata", "a{sv}", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_WRITABLE_PROPERTY("Volume", "d", getProp, setProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_WRITABLE_PROPERTY("Rate", "d", getProp, setProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("Position", "x", getProp, 0, 0),
    SD_BUS_PROPERTY("MinimumRate", "d", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("MaximumRate", "d", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_PROPERTY("CanGoNext", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("CanGoPrevious", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("CanPlay", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("CanPause", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("CanSeek", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_EMITS_CHANGE),
    SD_BUS_PROPERTY("CanControl", "b", getProp, 0, SD_BUS_VTABLE_PROPERTY_CONST),
    SD_BUS_SIGNAL("Seeked", "x", 0),
    SD_BUS_VTABLE_END};

} // namespace

Mpris::Mpris(Player &player) : m_player(player) {}

Mpris::~Mpris()
{
    m_life.reset();
    sd_bus_slot_unref(m_rootSlot);
    sd_bus_slot_unref(m_playerSlot);
    if (m_bus) {
        sd_bus_release_name(m_bus, kName);
        sd_bus_detach_event(m_bus);
        sd_bus_flush_close_unref(m_bus);
    }
}

bool Mpris::start()
{
    if (sd_bus_open_user(&m_bus) < 0) {
        m_bus = nullptr;
        logInfo("arcd: no session bus, MPRIS off");
        return false;
    }
    if (sd_bus_attach_event(m_bus, Loop::instance().event(), 0) < 0
        || sd_bus_add_object_vtable(m_bus, &m_rootSlot, kPath, "org.mpris.MediaPlayer2", kRoot, this) < 0
        || sd_bus_add_object_vtable(m_bus, &m_playerSlot, kPath, "org.mpris.MediaPlayer2.Player", kPlayer, this) < 0
        || sd_bus_request_name(m_bus, kName, 0) < 0) {
        logWarning("arcd: MPRIS registration failed");
        sd_bus_flush_close_unref(m_bus);
        m_bus = nullptr;
        return false;
    }
    m_player.changed.connect(m_life, [this] { emitChanges(); });
    m_player.seeked.connect(m_life, [this](double sec) {
        sd_bus_emit_signal(m_bus, kPath, "org.mpris.MediaPlayer2.Player", "Seeked", "x", int64_t(sec * 1e6));
    });
    logInfo("arcd: MPRIS as {}", kName);
    return true;
}

void Mpris::emitChanges()
{
    if (!m_bus)
        return;
    const std::string status = statusOf(m_player), loop = loopOf(m_player);
    const std::string meta = dumpJson(m_player.nowPlaying()) + m_player.artPath();
    std::vector<std::string> names;
    if (status != m_lastStatus)
        names.push_back("PlaybackStatus");
    if (loop != m_lastLoop)
        names.push_back("LoopStatus");
    if (m_player.shuffle() != m_lastShuffle)
        names.push_back("Shuffle");
    if (meta != m_lastMeta) {
        for (const char *n : {"Metadata", "CanPlay", "CanPause", "CanSeek"})
            names.push_back(n);
    }
    if (const double volume = m_player.outputs() ? m_player.outputs()->fraction() : 1.0; volume != m_lastVolume) {
        names.push_back("Volume");
        m_lastVolume = volume;
    }
    names.push_back("CanGoNext");
    names.push_back("CanGoPrevious");
    m_lastStatus = status;
    m_lastLoop = loop;
    m_lastShuffle = m_player.shuffle();
    m_lastMeta = meta;
    std::vector<const char *> cnames;
    for (const auto &n : names)
        cnames.push_back(n.c_str());
    cnames.push_back(nullptr);
    sd_bus_emit_properties_changed_strv(m_bus, kPath, "org.mpris.MediaPlayer2.Player", const_cast<char **>(cnames.data()));
}

} // namespace arc::player
