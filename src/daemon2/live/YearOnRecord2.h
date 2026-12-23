// Year On Record: the recap JSON the Core computes (Library::GetYearInSoundRecap) as the finished pages the frontends draw.
// Pure functions, no session. Contract: docs/ipc-protocol.md "Year On Record".
#pragma once

#include "base/Json.h"

#include <string>
#include <vector>

namespace loom::daemon2::yor {

// pages[]: a section that is null, absent or fails its test has no page; one bad section never costs the others.
loom::base::Json pages(const loom::base::Json &recap);

// Whether the year has enough music for a recap at all; below that Roon shows a message in place of the pages.
bool enoughListening(const loom::base::Json &recap);

// The recap's year, 0 without one.
int year(const loom::base::Json &recap);
// "Year On Record <year>": the playlist Roon's own client saves.
std::string playlistName(int year);
// The ids (Sooid text) Save as a playlist and Play send, in order, at most 25, no doubles.
std::vector<std::string> playlistTrackIds(const loom::base::Json &recap);
// The library album of the "Start <year> with" page (Sooid text), empty without one.
std::string nextAlbumId(const loom::base::Json &recap);

// A genre as it reads inside a sentence: "Pop/Rock" -> "pop/rock", "Celtic" -> "Celtic music", "J-Pop" -> "J-pop".
std::string genreInSentence(const std::string &genre);

} // namespace loom::daemon2::yor
