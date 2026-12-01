// Playlist edits on the Playlists service, encoded exactly as the official client
// sends them on a Core with SupportsPlaylistParameters (client Roon.Client.Models
// Playlists.cs: CreatePlaylist / RenamePlaylist; brooexposure_BROKERPlaylist.cs:
// method_delete). Pure builders, so tst_intern checks the bytes LiveSource sends.
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <string>
#include <vector>

namespace loom::intern2 {

using loom::base::Bytes;
class Remoting;

struct PlaylistCall {
    std::string method;                   // on the "Playlists" service object
    std::vector<std::string> paramTypes;  // short names, methodSignature() expands them
    Bytes args;
};

// Playlists::CreatePlaylistFromParameters(PlaylistParameters, ResultCallback<Playlist>)
// with PlaylistParameters{Profile, Name, PlaylistFolderId} (Description left null).
PlaylistCall createPlaylistCall(Remoting &remoting, uint64_t profileOid, const std::string &name, const Bytes &folderId);
// Playlists::Rename(Playlist, string, ResultCallback)
PlaylistCall renamePlaylistCall(uint64_t playlistOid, const std::string &name);
// Playlists::Delete(Playlist, ResultCallback)
PlaylistCall deletePlaylistCall(uint64_t playlistOid);

} // namespace loom::intern2
