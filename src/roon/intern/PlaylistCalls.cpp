#include "PlaylistCalls.h"
#include "Args.h"

namespace loom::intern {

PlaylistCall createPlaylistCall(Remoting &remoting, quint64 profileOid, const QString &name, const QByteArray &folderId)
{
    QList<std::pair<QString, QVariant>> fields{
        {QStringLiteral("Profile"), QVariant::fromValue<quint64>(profileOid)},
        {QStringLiteral("Name"), name},
    };
    if (!folderId.isEmpty())
        fields.append({QStringLiteral("PlaylistFolderId"), folderId});
    return {QStringLiteral("CreatePlaylistFromParameters"),
            {QStringLiteral("PlaylistParameters"), QStringLiteral("ResultCallback<Playlist>")},
            buildStruct(remoting, QStringLiteral("Sooloos.Broker.Api.PlaylistParameters"), fields)};
}

PlaylistCall renamePlaylistCall(quint64 playlistOid, const QString &name)
{
    return {QStringLiteral("Rename"), {QStringLiteral("Playlist"), QStringLiteral("string"), QStringLiteral("ResultCallback")},
            Args().ref(playlistOid).str(name).data()};
}

PlaylistCall deletePlaylistCall(quint64 playlistOid)
{
    return {QStringLiteral("Delete"), {QStringLiteral("Playlist"), QStringLiteral("ResultCallback")}, Args().ref(playlistOid).data()};
}

} // namespace loom::intern
