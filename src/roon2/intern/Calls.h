// The ⋯-menu and queue calls that change something on the Core, as pure builders:
// service, method, parameter types and argument bytes. LiveSource sends exactly these and
// tst_intern checks each signature against Roon.Broker.Api's catalog and each argument
// block against deep-roon's working encoding (or the official client's call site).
#pragma once

#include "Args.h"

#include <optional>
#include <string>
#include <vector>

namespace loom::intern2 {

struct Call {
    std::string service;
    std::string method;
    std::vector<std::string> types;   // including the trailing ResultCallback when the method has one
    Bytes args;
    bool reply = true;                // false: the method has no callback (send with callNoReply)
    std::string signature() const { return methodSignature(service, method, types); }
};

// Sooloos.Broker.Api.InsertionPoint
enum class Insertion { Beginning = 0, End = 1, After = 2, Before = 3 };
// Sooloos.Broker.Api.FavoriteBanState
enum class FavBan { None = 0, Favorite = 1, Ban = 2 };

namespace calls {
using Oids = std::vector<uint64_t>;
// Queue::MoveItems(IEnumerable<TransportItem>, InsertionPoint, TransportItem relative, ResultCallback)
// (deep-roon queueMove; anchor 0 = null for End/Beginning).
Call queueMove(const Oids &items, Insertion where, uint64_t anchor);
// Queue::Play(TransportItem): Roon's queue row "Play this now" (no callback).
Call queuePlay(uint64_t item);
// Library::FavoriteOrBan(Sooid, IEnumerable<TrackBase|AlbumBase|PerformerBase>, FavoriteBanState, ResultCallback)
// with inline TrackLink/AlbumLink/PerformerLink structs (deep-roon favorite). baseType: "TrackBase" ...
Call favoriteOrBan(const Bytes &profile, const std::string &baseType, const std::vector<Bytes> &links, FavBan state);
// Library::AddToLibrary(Profile, TrackBase|AlbumBase): no callback (official client RootBase.method_add_to_library).
Call addToLibrary(uint64_t profileObject, const std::string &baseType, uint64_t item);
// Library::SetListenLaterState(Sooid, TrackBase|AlbumBase|PerformerBase, ListenLaterState, ResultCallback).
Call setListenLater(const Bytes &profile, const std::string &baseType, uint64_t item, int state);
// Library::SetListenLaterState(Sooid, IEnumerable<ListenLaterItem>, ListenLaterState, ResultCallback).
Call setListenLaterItems(const Bytes &profile, const Oids &items, int state);
// Playlists::MoveItems(Playlist, IEnumerable<PlaylistItem>, InsertionPoint, PlaylistItem, ResultCallback).
Call playlistMoveItems(uint64_t playlist, const Oids &items, Insertion where, uint64_t anchor);
// Radio::AddChannelByUrl(string, ResultCallback<ChannelData>) and Radio::CreateOrEdit(ChannelData, ResultCallback).
Call radioAddChannelByUrl(const std::string &url);
Call radioCreateStation(Remoting &rem, const std::string &name, const std::string &url,
                        const std::string &description = {}, const std::string &website = {});
// Playlists::InsertMedia(Playlist, IEnumerable<long> media ids, InsertionPoint End, PlaylistItem null,
// ResultCallback<PlaylistInsertionResult>) (deep-roon playlist add; official client method_add_media).
Call playlistAddMedia(uint64_t playlist, const Oids &trackIds);
// Playlists::InsertAlbums / InsertPerformers(Playlist, IEnumerable<AlbumBase|PerformerBase>, End, null, cb).
Call playlistAddAlbums(uint64_t playlist, const Oids &albums);
Call playlistAddPerformers(uint64_t playlist, const Oids &performers);
// Playlists::InsertPlaylists(Profile, Playlist, IEnumerable<Playlist>, End, null, cb).
Call playlistAddPlaylists(uint64_t profileObject, uint64_t playlist, const Oids &playlists);
// Playlists::CreatePlaylistFromMediaIds(Profile, name, description "", overwrite false, IEnumerable<long>, cb<Playlist>)
// (deep-roon playlistCreate).
Call playlistCreate(uint64_t profileObject, const std::string &name, const Oids &trackIds);
// Playlists::RemoveItems(Playlist, IEnumerable<PlaylistItem>): no callback (deep-roon playlist remove).
Call playlistRemoveItems(uint64_t playlist, const Oids &items);
// Playlists::Rename(Playlist, string, bool overwrite false, ResultCallback) (deep-roon playlist rename).
Call playlistRename(uint64_t playlist, const std::string &name);
// Playlists::Delete(Playlist, ResultCallback) (official client method_delete).
Call playlistDelete(uint64_t playlist);
// Playlists::CreatePlaylistFromPlaylist(Profile, name, description null, overwrite false, Playlist, cb<Playlist>)
// (official client Playlists.cs: Copy).
Call playlistCopy(uint64_t profileObject, const std::string &name, uint64_t playlist);
// Library::GetExtendedTrackInfo(IEnumerable<TrackBase>, ExtendedTrackInfoIntent Display, cb<IList<ExtendedTrackInfo>>):
// a read ("View file info…").
Call extendedTrackInfo(const Oids &tracks);
// ZoneDisplay::Activate(Zone, ResultCallback) / Deactivate(ResultCallback).
Call zoneDisplayActivate(uint64_t zoneOid);
Call zoneDisplayDeactivate();
// DspConfig::SetEnabled(bool, ResultCallback) / LoadPreset(DspPreset, ResultCallback) / DspConfigItem::SetEnabled(bool, ResultCallback).
Call dspSetEnabled(bool on);
Call dspLoadPreset(uint64_t presetOid);
Call dspItemSetEnabled(bool on);
// Playlist folders & playlist metadata edits (catalog Playlists service).
Call playlistNewFolder(const std::string &name, const Bytes &parentId);
Call playlistRenameFolder(const Bytes &folderId, const std::string &name);
Call playlistDeleteFolder(const Bytes &folderId);
Call playlistMove(uint64_t playlistOid, const Bytes &destFolderId);
Call playlistSetProfile(uint64_t playlistOid, uint64_t profileOid);   // 0 = Shared (all profiles)
Call playlistGenerateImprover(uint64_t playlistOid);
Call playlistReleaseImprover(uint64_t playlistOid);
// Library::GetFolder(TrackBase|AlbumBase, ResultCallback<Folder>): read-only ("Go to folder").
Call getFolderForTrack(uint64_t trackOid);
Call getFolderForAlbum(uint64_t albumOid);
// Library::PreviewDelete(IEnumerable<long>, ResultCallback<IList<DeletePreview>>) and
// Library::Delete(IList<DeletePreview>, ResultCallback<IList<DeleteResult>>) ("Remove from library").
Call previewDelete(const Oids &trackIds);
struct DeletePreviewItem { int action = 0; uint64_t trackOid = 0; uint64_t albumOid = 0; };
Call commitDelete(Remoting &rem, const std::vector<DeletePreviewItem> &previews);
// Account::CreateProfile(ProfileCreate, ResultCallback<Profile>), Profile::Edit(ProfileEdit, ResultCallback), Profile::Delete(ResultCallback).
Call createProfile(Remoting &rem, const std::string &name, const std::string &birthDate = {});
Call editProfile(Remoting &rem, const std::string &name, const std::string &birthDate = {});
Call deleteProfile();
// RoonApiExtension::Authorize / Deauthorize / Pair(ResultCallback), RoonApiAuthorization::Deauthorize(ResultCallback).
Call extensionAuthorize();
Call extensionDeauthorize();
Call extensionPair();
Call authorizationDeauthorize();
} // namespace calls

// Roon's QueueMovePlanner.ToDrop for one dragged row: the playing item can't move; a drop that
// leaves the row where it is does nothing. Returns the MoveItems plan or nothing.
struct QueueMovePlan {
    Insertion where;
    int anchorIndex;   // -1 for End
};
std::optional<QueueMovePlan> planQueueDrop(int queueCount, int currentIndex, int from, int dropBefore);

} // namespace loom::intern2
