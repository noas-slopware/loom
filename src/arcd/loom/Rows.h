// ARC's objects (docs/arc-protocol.md 5.4) as loomd's rows and people. `key` and `oid` are both the ARC id.
#pragma once

#include "base/Json.h"

#include <string>

namespace arc::loomapi {

using loom::base::Json;

// An image URI as a key the frontends can put in /image/<key>.jpg (ImageServer.h); a public https picture stays its URL.
std::string imageKey(const Json &uri);
// The Core's image URI behind a key ("api:image/..."), "" when it isn't one.
std::string imageUriOf(const std::string &key);

// {key, oid, name}; a name without an artist page has neither id: text, not a link.
Json person(const Json &artist);
// {composedBy, performedBy, lyricsBy, arrangedBy, mainPerformers} of a TrackLite, with loomd's rules.
Json creditsOf(const Json &track);
// "FLAC 44.1kHz 16bit"
std::string formatText(const std::string &format, int sampleRate, int bits, int channels = 0);

} // namespace arc::loomapi
