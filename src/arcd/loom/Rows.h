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
// The year of a date of the Core's ("20260909", "1984"), 0 when there is none.
int yearOf(const Json &date);

// "5 December 2022", "December 2022" or "2022", as Roon's pages write a date.
std::string dateWords(const Json &date);
// "[[94:9:1014|Mina Alder]] feat. ..." as Roon's texts and artist lines carry links: the parts of a line [{key?, oid?, name}],
// the text without them, and as Markdown links (what loomd's texts have).
Json linkParts(const std::string &text);
std::string withoutLinks(const std::string &text);

// The text of a member, or `def` when there is none: the Core sends null (or "") for what it doesn't have.
std::string textOr(const Json &obj, std::string_view key, std::string_view def);
std::string markdownLinks(const std::string &text);
// The artists, albums and compositions a text links to: [{kind, key, name}].
Json mentions(const std::string &text, bool works);
// Reviews and biographies (page.<x>.<name>v2.<source>:<language>, else page.<x>.<name>) as loomd's texts.
Json editorialTexts(const Json &fragments, const std::string &type, const Json &editorialList);
// "artist", "album", "composition" or "track" by the type in front of an ARC id, "" for another.
std::string typeOfId(const std::string &id);

// loomd's rows (albumRow, artistRow, trackRow, workRow) from the Core's lite objects. The profile's hearts and the like come
// from Markers::mark. `prefs` is loomd's prop: what the album cells show.
Json albumRow(const Json &album, const Json &prefs);
Json artistRow(const Json &artist);
Json trackRow(const Json &track);
Json workRow(const Json &work);
// A Daily Mix ({mixId, artistMixDescription | genreMixDescription}) as a card.
Json mixRow(const Json &mix);

} // namespace arc::loomapi
