#include "DaemonState.h"

#include "Ipc.h"

#include "base/IniSettings.h"
#include "base/Paths.h"

#include <algorithm>

namespace loom::daemon2 {

using namespace loom::base;

DaemonState::DaemonState(std::string settingsFile, Loop &loop)
    : props(loop)
    , m_loop(loop)
    , m_settingsFile(settingsFile.empty() ? paths::configFile() : std::move(settingsFile))
    , m_posTick(loop)
{
    // RoonController's initial values for what this class owns; the source seeds the rest.
    const std::string zone = IniSettings(m_settingsFile).stringValue("ui/zone");
    props.seed(Json{{"coreName", ""}, {"publicLink", ""}, {"internalLink", ""}, {"zones", Json::array()},
                    {"currentZoneId", zone}, {"artBase", ""}});
    m_posTick.setInterval(1000);
    m_posTick.setCallback([this] { positionChanged.emit(); });
}

DaemonState::~DaemonState()
{
    m_life.reset();
}

// ---- zones ---------------------------------------------------------------------------------------

std::string DaemonState::currentZoneId() const
{
    return jstr(props.get("currentZoneId"));
}

void DaemonState::redecorateZones()
{
    Json list = m_publicZones;
    if (zoneDecorator)
        zoneDecorator(list);
    props.set("zones", list);
}

void DaemonState::setZones(const Json &zones)
{
    m_publicZones = asArray(zones);
    Json list = m_publicZones;
    if (zoneDecorator)
        zoneDecorator(list);
    auto listed = [&](const std::string &id) {
        for (const Json &z : list)
            if (jstr(z, "id") == id)
                return true;
        return false;
    };
    std::string current = currentZoneId();
    if (m_chosenZoneId.empty())
        m_chosenZoneId = current;
    if (!m_chosenZoneId.empty() && listed(m_chosenZoneId))
        current = m_chosenZoneId;
    else if (!listed(current) && !list.empty())
        current = jstr(list.front(), "id");
    props.set("zones", list);
    props.set("currentZoneId", current);
    const Guard alive = m_life.guard();
    zonesChanged.emit();
    if (alive)
        currentZoneChanged.emit();
    if (alive)
        nowPlayingChanged.emit();
}

void DaemonState::setCurrentZoneId(const std::string &id)
{
    if (!id.empty())
        m_chosenZoneId = id;
    if (id == currentZoneId())
        return;
    if (!id.empty()) {
        IniSettings s(m_settingsFile);
        s.setValue("ui/zone", id);
    }
    props.set("currentZoneId", id);
    const Guard alive = m_life.guard();
    currentZoneChanged.emit();
    if (alive)
        nowPlayingChanged.emit();
}

Json DaemonState::currentZone() const
{
    const std::string id = currentZoneId();
    for (const Json &z : asArray(props.get("zones")))
        if (jstr(z, "id") == id)
            return asObject(z);
    return Json::object();
}

Json DaemonState::nowPlaying() const
{
    return asObject(jget(currentZone(), "nowPlaying"));
}

// ---- connection ----------------------------------------------------------------------------------

void DaemonState::setPublicLink(const std::string &state) { props.set("publicLink", state); }
void DaemonState::setInternalLink(const std::string &state) { props.set("internalLink", state); }
void DaemonState::setCoreName(const std::string &name) { props.set("coreName", name); }
void DaemonState::setArtBase(const std::string &base) { props.set("artBase", base); }
std::string DaemonState::artBase() const { return jstr(props.get("artBase")); }

std::string DaemonState::artUrl(const std::string &key, int size, const std::string &aspect) const
{
    if (key.starts_with("https://") || key.starts_with("http://"))
        return key;   // streaming service artwork, radio station logos
    const std::string base = artBase();
    if (key.starts_with("api:") && !base.empty()) {
        const int s = size > 0 ? size : 1000;
        return base + "/api/image/" + key.substr(4) + "?scale=fit&width=" + std::to_string(s) + "&height=" + std::to_string(s);
    }
    if (key.empty() || base.empty())
        return {};
    return size > 0 ? base + "/image/" + key + "." + aspect + "_" + std::to_string(size) + ".jpg" : base + "/image/" + key + ".jpg";
}

// ---- playback clock ------------------------------------------------------------------------------

double DaemonState::position() const
{
    return m_posAnchor + (m_playing && m_posClockMs >= 0 ? double(Loop::nowMs() - m_posClockMs) / 1000.0 : 0.0);
}

void DaemonState::setPlayback(double seconds, bool playing, bool exactTick)
{
    m_posAnchor = seconds;
    m_playing = playing;
    m_posClockMs = Loop::nowMs();
    if (playing)
        m_posTick.start();
    else
        m_posTick.stop();
    const Guard alive = m_life.guard();
    positionChanged.emit();
    if (alive)
        playbackUpdated.emit(seconds, playing, exactTick);
}

void DaemonState::seekMs(int64_t ms)
{
    const int64_t clamped = std::max<int64_t>(0, ms);
    const double seconds = double(clamped) / 1000.0;
    m_posAnchor = seconds;
    m_posClockMs = Loop::nowMs();
    const Guard alive = m_life.guard();
    positionChanged.emit();
    if (alive)
        command("seek", Json{{"seconds", seconds}});
}

void DaemonState::setVolume(const std::string &outputId, int value)
{
    command("volume", Json{{"output", outputId}, {"value", value}});
}

void DaemonState::setLoop(const std::string &mode)
{
    command("loop", Json{{"mode", mode}});
}

void DaemonState::setShuffle(bool on)
{
    command("shuffle", Json{{"on", on}});
}

// ---- views ---------------------------------------------------------------------------------------

void DaemonState::setAlbumsView(const Json &view)
{
    props.set("albumsView", view);
    command("albumsView", view);
}

void DaemonState::setBrowserView(const std::string &page, const Json &view)
{
    Json views = asObject(props.get("browserViews"));
    views[page] = view;
    props.set("browserViews", views);
    command("browserView", Json{{"page", page}, {"view", view}});
}

// ---- lyrics --------------------------------------------------------------------------------------

void DaemonState::setLyricsData(const std::string &lrc, const std::string &plain, const std::string &source)
{
    m_lyricsLrc = lrc;
    m_lyricsPlain = plain;
    m_lyricsSource = source;
    lyricsDataChanged.emit(lrc, plain, source);
}

} // namespace loom::daemon2
