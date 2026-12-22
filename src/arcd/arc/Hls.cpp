#include "Hls.h"

#include <cstdlib>

namespace arc {

std::string substitutePlaybackUri(std::string_view text, std::string_view mediaUri)
{
    static constexpr std::string_view token = "__PLAYBACK_URI__";
    std::string out;
    out.reserve(text.size() + 64);
    size_t pos = 0;
    while (true) {
        const size_t k = text.find(token, pos);
        if (k == std::string_view::npos) {
            out.append(text.substr(pos));
            break;
        }
        out.append(text.substr(pos, k - pos));
        out.append(mediaUri);
        pos = k + token.size();
    }
    return out;
}

HlsPlaylist parseHls(std::string_view input, std::string_view mediaUri)
{
    const std::string text = mediaUri.empty() ? std::string(input) : substitutePlaybackUri(input, mediaUri);
    HlsPlaylist pl;
    double pendingDuration = -1;
    double t = 0;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos)
            nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.empty())
            continue;
        if (line.starts_with("#EXTINF:")) {
            pendingDuration = std::strtod(line.c_str() + 8, nullptr);
        } else if (line.starts_with("#EXT-X-TARGETDURATION:")) {
            pl.targetDuration = std::strtod(line.c_str() + 22, nullptr);
        } else if (line.starts_with("#EXT-X-ROON-MEDIA-FORMAT:")) {
            pl.mediaFormat = line.substr(25);
        } else if (line == "#EXT-X-ENDLIST") {
            pl.endList = true;
        } else if (line[0] != '#') {
            HlsSegment s;
            s.duration = pendingDuration < 0 ? pl.targetDuration : pendingDuration;
            s.start = t;
            s.uri = line;
            t += s.duration;
            pl.segments.push_back(std::move(s));
            pendingDuration = -1;
        }
    }
    return pl;
}

size_t HlsPlaylist::segmentAt(double seconds) const
{
    if (segments.empty() || seconds <= 0)
        return 0;
    for (size_t i = 0; i < segments.size(); ++i)
        if (seconds < segments[i].start + segments[i].duration)
            return i;
    return segments.size() - 1;
}

} // namespace arc
