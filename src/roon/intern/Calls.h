// The ⋯-menu and queue calls that change something on the Core, as pure builders:
// service, method, parameter types and argument bytes. LiveSource sends exactly these and
// tst_intern checks each signature against Roon.Broker.Api's catalog and each argument
// block against deep-roon's working encoding (or the official client's call site).
#pragma once

#include "Args.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <optional>

namespace loom::intern {

struct Call {
    QString service;
    QString method;
    QStringList types;   // including the trailing ResultCallback when the method has one
    QByteArray args;
    bool reply = true;   // false: the method has no callback (send with callNoReply)
    QString signature() const { return methodSignature(service, method, types); }
};

// Sooloos.Broker.Api.InsertionPoint
enum class Insertion { Beginning = 0, End = 1, After = 2, Before = 3 };
// Sooloos.Broker.Api.FavoriteBanState
enum class FavBan { None = 0, Favorite = 1, Ban = 2 };

namespace calls {
// Queue::MoveItems(IEnumerable<TransportItem>, InsertionPoint, TransportItem relative, ResultCallback)
// (deep-roon queueMove; anchor 0 = null for End/Beginning).
Call queueMove(const QList<quint64> &items, Insertion where, quint64 anchor);
// Queue::Play(TransportItem): Roon's queue row "Play this now" (no callback).
Call queuePlay(quint64 item);
// Library::FavoriteOrBan(Sooid, IEnumerable<TrackBase|AlbumBase|PerformerBase>, FavoriteBanState, ResultCallback)
// with inline TrackLink/AlbumLink/PerformerLink structs (deep-roon favorite). baseType: "TrackBase" ...
Call favoriteOrBan(const QByteArray &profile, const QString &baseType, const QList<QByteArray> &links, FavBan state);
// Library::AddToLibrary(Profile, TrackBase|AlbumBase): no callback (official client RootBase.method_add_to_library).
Call addToLibrary(quint64 profileObject, const QString &baseType, quint64 item);
// Library::SetListenLaterState(Sooid, TrackBase|AlbumBase|PerformerBase, ListenLaterState, ResultCallback).
Call setListenLater(const QByteArray &profile, const QString &baseType, quint64 item, int state);
// Library::SetListenLaterState(Sooid, IEnumerable<ListenLaterItem>, ListenLaterState, ResultCallback).
Call setListenLaterItems(const QByteArray &profile, const QList<quint64> &items, int state);
// Playlists::MoveItems(Playlist, IEnumerable<PlaylistItem>, InsertionPoint, PlaylistItem, ResultCallback).
Call playlistMoveItems(quint64 playlist, const QList<quint64> &items, Insertion where, quint64 anchor);
// Radio::AddChannelByUrl(string, ResultCallback<ChannelData>) and Radio::CreateOrEdit(ChannelData, ResultCallback).
Call radioAddChannelByUrl(const QString &url);
Call radioCreateStation(Remoting &rem, const QString &name, const QString &url, const QString &description = QString(), const QString &website = QString());
// Playlists::InsertMedia(Playlist, IEnumerable<long> media ids, InsertionPoint End, PlaylistItem null,
// ResultCallback<PlaylistInsertionResult>) (deep-roon playlist add; official client method_add_media).
Call playlistAddMedia(quint64 playlist, const QList<quint64> &trackIds);
// Playlists::InsertAlbums / InsertPerformers(Playlist, IEnumerable<AlbumBase|PerformerBase>, End, null, cb).
Call playlistAddAlbums(quint64 playlist, const QList<quint64> &albums);
Call playlistAddPerformers(quint64 playlist, const QList<quint64> &performers);
// Playlists::InsertPlaylists(Profile, Playlist, IEnumerable<Playlist>, End, null, cb).
Call playlistAddPlaylists(quint64 profileObject, quint64 playlist, const QList<quint64> &playlists);
// Playlists::CreatePlaylistFromMediaIds(Profile, name, description "", overwrite false, IEnumerable<long>, cb<Playlist>)
// (deep-roon playlistCreate).
Call playlistCreate(quint64 profileObject, const QString &name, const QList<quint64> &trackIds);
// Playlists::RemoveItems(Playlist, IEnumerable<PlaylistItem>): no callback (deep-roon playlist remove).
Call playlistRemoveItems(quint64 playlist, const QList<quint64> &items);
// Playlists::Rename(Playlist, string, bool overwrite false, ResultCallback) (deep-roon playlist rename).
Call playlistRename(quint64 playlist, const QString &name);
// Playlists::Delete(Playlist, ResultCallback) (official client method_delete).
Call playlistDelete(quint64 playlist);
// Playlists::CreatePlaylistFromPlaylist(Profile, name, description null, overwrite false, Playlist, cb<Playlist>)
// (official client Playlists.cs: Copy).
Call playlistCopy(quint64 profileObject, const QString &name, quint64 playlist);
// Library::GetExtendedTrackInfo(IEnumerable<TrackBase>, ExtendedTrackInfoIntent Display, cb<IList<ExtendedTrackInfo>>):
// a read ("View file info…").
Call extendedTrackInfo(const QList<quint64> &tracks);
// ZoneDisplay::Activate(Zone, ResultCallback) / Deactivate(ResultCallback).
Call zoneDisplayActivate(quint64 zoneOid);
Call zoneDisplayDeactivate();
// DspConfig::SetEnabled(bool, ResultCallback) / LoadPreset(DspPreset, ResultCallback) / DspConfigItem::SetEnabled(bool, ResultCallback).
Call dspSetEnabled(bool on);
Call dspLoadPreset(quint64 presetOid);
Call dspItemSetEnabled(bool on);
// Playlist folders & playlist metadata edits (catalog Playlists service).
Call playlistNewFolder(const QString &name, const QByteArray &parentId);
Call playlistRenameFolder(const QByteArray &folderId, const QString &name);
Call playlistDeleteFolder(const QByteArray &folderId);
Call playlistMove(quint64 playlistOid, const QByteArray &destFolderId);
Call playlistSetProfile(quint64 playlistOid, quint64 profileOid);   // 0 = Shared (all profiles)
Call playlistGenerateImprover(quint64 playlistOid);
Call playlistReleaseImprover(quint64 playlistOid);
// Library::GetFolder(TrackBase|AlbumBase, ResultCallback<Folder>): read-only ("Go to folder").
Call getFolderForTrack(quint64 trackOid);
Call getFolderForAlbum(quint64 albumOid);
// Library::PreviewDelete(IEnumerable<long>, ResultCallback<IList<DeletePreview>>) and
// Library::Delete(IList<DeletePreview>, ResultCallback<IList<DeleteResult>>) ("Remove from library").
Call previewDelete(const QList<quint64> &trackIds);
struct DeletePreviewItem { int action = 0; quint64 trackOid = 0; quint64 albumOid = 0; };
Call commitDelete(Remoting &rem, const QList<DeletePreviewItem> &previews);
// Account::CreateProfile(ProfileCreate, ResultCallback<Profile>), Profile::Edit(ProfileEdit, ResultCallback), Profile::Delete(ResultCallback).
Call createProfile(Remoting &rem, const QString &name, const QString &birthDate = QString());
Call editProfile(Remoting &rem, const QString &name, const QString &birthDate = QString());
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

} // namespace loom::intern
