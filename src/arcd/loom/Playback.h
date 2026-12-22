// loomd's zone, now playing, queue, Roon Radio and lyrics from arcd's player (docs/arc-ipc.md: "The zone", playback, queue).
#pragma once

#include "LoomApi.h"

namespace arc::loomapi {

inline constexpr const char *kZoneId = "arc";

class Playback {
public:
    explicit Playback(LoomApi &api);
    // Favorites, bans and Listen Later of the profile: whether an object has the marker.
    std::function<bool(const std::string &marker, const std::string &type, const std::string &id)> marked;
    void publish();   // the markers changed
    // More of nowPlayingInfo for a track, from its pages (NowPlaying).
    void setDetails(const std::string &track, const Json &more);

private:
    void publishZone();
    void publishInfo();
    void publishSignalPath();
    void publishQueue();
    void publishRadio();
    void loadLyrics();
    bool has(const char *marker, const char *type, const std::string &id) const { return marked && marked(marker, type, id); }

    LoomApi &m_api;
    loom::daemon2::DaemonState &m_state;
    std::string m_zoneName, m_lyricsTrack, m_detailsTrack;
    Json m_details = Json::object();
    loom::base::Lifetime m_life;
};

} // namespace arc::loomapi
