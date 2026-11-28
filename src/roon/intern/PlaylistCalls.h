// Playlist edits on the Playlists service, encoded exactly as the official client
// sends them on a Core with SupportsPlaylistParameters (client Roon.Client.Models
// Playlists.cs: CreatePlaylist / RenamePlaylist; brooexposure_BROKERPlaylist.cs:
// method_delete). Pure builders, so tst_intern checks the bytes LiveSource sends.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace loom::intern {

class Remoting;

struct PlaylistCall {
    QString method;          // on the "Playlists" service object
    QStringList paramTypes;  // short names, methodSignature() expands them
    QByteArray args;
};

// Playlists::CreatePlaylistFromParameters(PlaylistParameters, ResultCallback<Playlist>)
// with PlaylistParameters{Profile, Name, PlaylistFolderId} (Description left null).
PlaylistCall createPlaylistCall(Remoting &remoting, quint64 profileOid, const QString &name, const QByteArray &folderId);
// Playlists::Rename(Playlist, string, ResultCallback)
PlaylistCall renamePlaylistCall(quint64 playlistOid, const QString &name);
// Playlists::Delete(Playlist, ResultCallback)
PlaylistCall deletePlaylistCall(quint64 playlistOid);

} // namespace loom::intern
