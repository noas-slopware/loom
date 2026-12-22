// The Core's inline HLS playlists (docs/arc-protocol.md 6.3, 11.1): VOD, per-segment Ogg streams,
// `__PLAYBACK_URI__` placeholders that stand for the media URI from the cloud's playbackuri call.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace arc {

struct HlsSegment {
    double duration = 0;   // EXTINF seconds
    double start = 0;      // sum of the EXTINFs before it
    std::string uri;
};

struct HlsPlaylist {
    double targetDuration = 0;
    std::string mediaFormat;   // #EXT-X-ROON-MEDIA-FORMAT, e.g. "ogg/opus", "ogg/flac"
    bool endList = false;
    std::vector<HlsSegment> segments;

    double totalDuration() const { return segments.empty() ? 0 : segments.back().start + segments.back().duration; }
    // Index of the segment that holds `seconds` (clamped).
    size_t segmentAt(double seconds) const;
    bool valid() const { return !segments.empty(); }
};

// Parse; with `mediaUri` every `__PLAYBACK_URI__` is replaced first.
HlsPlaylist parseHls(std::string_view text, std::string_view mediaUri = {});
std::string substitutePlaybackUri(std::string_view text, std::string_view mediaUri);

} // namespace arc
