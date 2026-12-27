// The metadata editors: albums, tracks, artists, compositions, genres, stations, playlists, tags, plays; identifying an
// album or a disc; which tracks are on which disc.
#pragma once

#include "FormRows.h"

namespace loom::macos9 {

bool canEdit(const std::string &kind);
void editItems(const std::string &kind, const std::vector<std::string> &oids, const Json &hint = Json::object());
void editPlays(const std::vector<std::string> &plays);
void addStation();
void identifyAlbum(const std::string &oid);
void groupTracks(const Json &start);   // {albums: [...]} or {tracks: [...]}

} // namespace loom::macos9
