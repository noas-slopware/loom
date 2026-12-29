// The metadata editors: albums, tracks, artists, compositions, genres, stations, playlists, tags, plays; identifying an
// album or a disc; which tracks are on which disc.
#pragma once

#include "FormRows.h"

namespace loom::macos9 {

bool canEdit(const std::string &kind);
void editItems(const std::string &kind, const std::vector<std::string> &oids, const Json &hint = Json::object());
void editPlays(const Json &which, int n);   // {plays} or {page: history, all: true}
void copyToFolder(const std::string &oid, const std::string &title);   // a playlist
void copyPlaylists(const std::vector<std::string> &oids);
void fileTags(const Json &file);   // of an extended file info
void movePlaylists(const std::vector<std::string> &oids);
// A new playlist's name and folder ("": the top level).
void askPlaylist(const std::string &title, const std::string &button, const std::string &name, const std::string &folder, std::function<void(const std::string &name, const std::string &folder)> done);
void addStation();
// A picture as a row: the Server's by its key, or what was chosen ("file:" and a path, or a web address). It comes when it has been fetched.
void addPicture(std::vector<FormRow> &rows, const std::string &key, const std::string &label, FormDialog &d);
void identifyAlbum(const std::string &oid);
void groupTracks(const Json &start);   // {albums: [...]} or {tracks: [...]}

} // namespace loom::macos9
