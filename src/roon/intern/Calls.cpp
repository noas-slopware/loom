#include "Calls.h"

namespace loom::intern::calls {
namespace {
const QString kQueue = QStringLiteral("Queue");
const QString kLibrary = QStringLiteral("Library");
const QString kPlaylists = QStringLiteral("Playlists");

QByteArray longCollection(const QList<quint64> &ids)
{
    QList<QByteArray> els;
    for (quint64 id : ids)
        els.append(BinaryWriter().flexLong(id).data());
    return Args().collection(els).data();
}
Call insertAtEnd(const QString &method, const QString &enumerable, quint64 playlist, const QByteArray &items)
{
    return {kPlaylists, method,
            {QStringLiteral("Playlist"), enumerable, QStringLiteral("InsertionPoint"), QStringLiteral("PlaylistItem"),
             QStringLiteral("ResultCallback<PlaylistInsertionResult>")},
            Args().ref(playlist).raw(items).enumValue(int(Insertion::End)).ref(0).data()};
}
} // namespace

Call queueMove(const QList<quint64> &items, Insertion where, quint64 anchor)
{
    return {kQueue, QStringLiteral("MoveItems"),
            {QStringLiteral("IEnumerable<TransportItem>"), QStringLiteral("InsertionPoint"), QStringLiteral("TransportItem"), QStringLiteral("ResultCallback")},
            Args().refCollection(items).enumValue(int(where)).ref(anchor).data()};
}

Call queuePlay(quint64 item)
{
    return {kQueue, QStringLiteral("Play"), {QStringLiteral("TransportItem")}, Args().ref(item).data(), false};
}

Call favoriteOrBan(const QByteArray &profile, const QString &baseType, const QList<QByteArray> &links, FavBan state)
{
    return {kLibrary, QStringLiteral("FavoriteOrBan"),
            {QStringLiteral("Sooid"), QStringLiteral("IEnumerable<%1>").arg(baseType), QStringLiteral("FavoriteBanState"), QStringLiteral("ResultCallback")},
            Args().sooid(profile).collection(links).enumValue(int(state)).data()};
}

Call addToLibrary(quint64 profileObject, const QString &baseType, quint64 item)
{
    return {kLibrary, QStringLiteral("AddToLibrary"), {QStringLiteral("Profile"), baseType}, Args().ref(profileObject).ref(item).data(), false};
}

Call setListenLater(const QByteArray &profile, const QString &baseType, quint64 item, int state)
{
    return {kLibrary, QStringLiteral("SetListenLaterState"),
            {QStringLiteral("Sooid"), baseType, QStringLiteral("ListenLaterState"), QStringLiteral("ResultCallback")},
            Args().sooid(profile).ref(item).enumValue(state).data()};
}

Call setListenLaterItems(const QByteArray &profile, const QList<quint64> &items, int state)
{
    return {kLibrary, QStringLiteral("SetListenLaterState"),
            {QStringLiteral("Sooid"), QStringLiteral("IEnumerable<ListenLaterItem>"), QStringLiteral("ListenLaterState"), QStringLiteral("ResultCallback")},
            Args().sooid(profile).refCollection(items).enumValue(state).data()};
}

Call playlistMoveItems(quint64 playlist, const QList<quint64> &items, Insertion where, quint64 anchor)
{
    return {kPlaylists, QStringLiteral("MoveItems"),
            {QStringLiteral("Playlist"), QStringLiteral("IEnumerable<PlaylistItem>"), QStringLiteral("InsertionPoint"), QStringLiteral("PlaylistItem"), QStringLiteral("ResultCallback")},
            Args().ref(playlist).refCollection(items).enumValue(int(where)).ref(anchor).data()};
}

Call radioAddChannelByUrl(const QString &url)
{
    return {QStringLiteral("Radio"), QStringLiteral("AddChannelByUrl"),
            {QStringLiteral("string"), QStringLiteral("ResultCallback<ChannelData>")},
            Args().str(url).data()};
}

Call radioCreateStation(Remoting &rem, const QString &name, const QString &url, const QString &description, const QString &website)
{
    BinaryWriter urlsInner;
    urlsInner.flexInt(1).string(url.trimmed());
    BinaryWriter urlsMember;
    urlsMember.integer(urlsInner.size()).raw(urlsInner.data());
    QList<std::pair<QString, QVariant>> fields{{QStringLiteral("Name"), name.trimmed()},
                                               {QStringLiteral("MediaUrls"), urlsMember.data()}};
    if (!description.trimmed().isEmpty())
        fields.append({QStringLiteral("Description"), description.trimmed()});
    if (!website.trimmed().isEmpty())
        fields.append({QStringLiteral("Website"), website.trimmed()});
    return {QStringLiteral("Radio"), QStringLiteral("CreateOrEdit"),
            {QStringLiteral("ChannelData"), QStringLiteral("ResultCallback")},
            buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.ChannelData"), fields)};
}

Call playlistAddMedia(quint64 playlist, const QList<quint64> &trackIds)
{
    return insertAtEnd(QStringLiteral("InsertMedia"), QStringLiteral("IEnumerable<long>"), playlist, longCollection(trackIds));
}

Call playlistAddAlbums(quint64 playlist, const QList<quint64> &albums)
{
    return insertAtEnd(QStringLiteral("InsertAlbums"), QStringLiteral("IEnumerable<AlbumBase>"), playlist, Args().refCollection(albums).data());
}

Call playlistAddPerformers(quint64 playlist, const QList<quint64> &performers)
{
    return insertAtEnd(QStringLiteral("InsertPerformers"), QStringLiteral("IEnumerable<PerformerBase>"), playlist, Args().refCollection(performers).data());
}

Call playlistAddPlaylists(quint64 profileObject, quint64 playlist, const QList<quint64> &playlists)
{
    return {kPlaylists, QStringLiteral("InsertPlaylists"),
            {QStringLiteral("Profile"), QStringLiteral("Playlist"), QStringLiteral("IEnumerable<Playlist>"), QStringLiteral("InsertionPoint"),
             QStringLiteral("PlaylistItem"), QStringLiteral("ResultCallback<PlaylistInsertionResult>")},
            Args().ref(profileObject).ref(playlist).refCollection(playlists).enumValue(int(Insertion::End)).ref(0).data()};
}

Call playlistCreate(quint64 profileObject, const QString &name, const QList<quint64> &trackIds)
{
    return {kPlaylists, QStringLiteral("CreatePlaylistFromMediaIds"),
            {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("string"), QStringLiteral("bool"), QStringLiteral("IEnumerable<long>"),
             QStringLiteral("ResultCallback<Playlist>")},
            Args().ref(profileObject).str(name).str(QString()).boolean(false).raw(longCollection(trackIds)).data()};
}

Call playlistRemoveItems(quint64 playlist, const QList<quint64> &items)
{
    return {kPlaylists, QStringLiteral("RemoveItems"), {QStringLiteral("Playlist"), QStringLiteral("IEnumerable<PlaylistItem>")},
            Args().ref(playlist).refCollection(items).data(), false};
}

Call playlistRename(quint64 playlist, const QString &name)
{
    return {kPlaylists, QStringLiteral("Rename"), {QStringLiteral("Playlist"), QStringLiteral("string"), QStringLiteral("bool"), QStringLiteral("ResultCallback")},
            Args().ref(playlist).str(name).boolean(false).data()};
}

Call playlistDelete(quint64 playlist)
{
    return {kPlaylists, QStringLiteral("Delete"), {QStringLiteral("Playlist"), QStringLiteral("ResultCallback")}, Args().ref(playlist).data()};
}

Call playlistCopy(quint64 profileObject, const QString &name, quint64 playlist)
{
    return {kPlaylists, QStringLiteral("CreatePlaylistFromPlaylist"),
            {QStringLiteral("Profile"), QStringLiteral("string"), QStringLiteral("string"), QStringLiteral("bool"), QStringLiteral("Playlist"),
             QStringLiteral("ResultCallback<Playlist>")},
            Args().ref(profileObject).str(name).nullStr().boolean(false).ref(playlist).data()};
}

Call extendedTrackInfo(const QList<quint64> &tracks)
{
    return {kLibrary, QStringLiteral("GetExtendedTrackInfo"),
            {QStringLiteral("IEnumerable<TrackBase>"), QStringLiteral("ExtendedTrackInfoIntent"), QStringLiteral("ResultCallback<IList<ExtendedTrackInfo>>")},
            Args().refCollection(tracks).enumValue(0).data()};
}

Call zoneDisplayActivate(quint64 zoneOid)
{
    return {QStringLiteral("ZoneDisplay"), QStringLiteral("Activate"),
            {QStringLiteral("Zone"), QStringLiteral("ResultCallback")},
            Args().ref(zoneOid).data()};
}

Call zoneDisplayDeactivate()
{
    return {QStringLiteral("ZoneDisplay"), QStringLiteral("Deactivate"),
            {QStringLiteral("ResultCallback")},
            {}};
}

Call dspSetEnabled(bool on)
{
    return {QStringLiteral("DspConfig"), QStringLiteral("SetEnabled"),
            {QStringLiteral("bool"), QStringLiteral("ResultCallback")},
            Args().boolean(on).data()};
}

Call dspLoadPreset(quint64 presetOid)
{
    return {QStringLiteral("DspConfig"), QStringLiteral("LoadPreset"),
            {QStringLiteral("DspPreset"), QStringLiteral("ResultCallback")},
            Args().ref(presetOid).data()};
}

Call dspItemSetEnabled(bool on)
{
    return {QStringLiteral("DspConfigItem"), QStringLiteral("SetEnabled"),
            {QStringLiteral("bool"), QStringLiteral("ResultCallback")},
            Args().boolean(on).data()};
}

Call playlistNewFolder(const QString &name, const QByteArray &parentId)
{
    return {kPlaylists, QStringLiteral("NewFolder"),
            {QStringLiteral("string"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<PlaylistFolder>")},
            Args().str(name).sooid(parentId).data()};
}

Call playlistRenameFolder(const QByteArray &folderId, const QString &name)
{
    return {kPlaylists, QStringLiteral("RenameFolder"),
            {QStringLiteral("Sooid"), QStringLiteral("string"), QStringLiteral("ResultCallback<PlaylistFolder>")},
            Args().sooid(folderId).str(name).data()};
}

Call playlistDeleteFolder(const QByteArray &folderId)
{
    return {kPlaylists, QStringLiteral("DeleteFolder"),
            {QStringLiteral("Sooid"), QStringLiteral("ResultCallback<PlaylistFolder>")},
            Args().sooid(folderId).data()};
}

Call playlistMove(quint64 playlistOid, const QByteArray &destFolderId)
{
    return {kPlaylists, QStringLiteral("MovePlaylist"),
            {QStringLiteral("Playlist"), QStringLiteral("Sooid"), QStringLiteral("ResultCallback<Playlist>")},
            Args().ref(playlistOid).sooid(destFolderId).data()};
}

Call playlistSetProfile(quint64 playlistOid, quint64 profileOid)
{
    return {kPlaylists, QStringLiteral("SetProfile"),
            {QStringLiteral("Playlist"), QStringLiteral("Profile"), QStringLiteral("ResultCallback")},
            Args().ref(playlistOid).ref(profileOid).data()};
}

Call playlistGenerateImprover(quint64 playlistOid)
{
    return {kPlaylists, QStringLiteral("GeneratePlaylistImprover"),
            {QStringLiteral("Playlist"), QStringLiteral("ResultCallback")},
            Args().ref(playlistOid).data()};
}

Call playlistReleaseImprover(quint64 playlistOid)
{
    return {kPlaylists, QStringLiteral("ReleasePlaylistImprover"),
            {QStringLiteral("Playlist"), QStringLiteral("ResultCallback")},
            Args().ref(playlistOid).data()};
}

Call getFolderForTrack(quint64 trackOid)
{
    return {kLibrary, QStringLiteral("GetFolder"),
            {QStringLiteral("TrackBase"), QStringLiteral("ResultCallback<Folder>")},
            Args().ref(trackOid).data()};
}

Call getFolderForAlbum(quint64 albumOid)
{
    return {kLibrary, QStringLiteral("GetFolder"),
            {QStringLiteral("AlbumBase"), QStringLiteral("ResultCallback<Folder>")},
            Args().ref(albumOid).data()};
}

Call previewDelete(const QList<quint64> &trackIds)
{
    return {kLibrary, QStringLiteral("PreviewDelete"),
            {QStringLiteral("IEnumerable<long>"), QStringLiteral("ResultCallback<IList<DeletePreview>>")},
            longCollection(trackIds)};
}

Call commitDelete(Remoting &rem, const QList<DeletePreviewItem> &previews)
{
    BinaryWriter inner;
    inner.flexInt(int(previews.size()));
    for (const DeletePreviewItem &p : previews) {
        QList<std::pair<QString, QVariant>> fields{{QStringLiteral("Action"), p.action}};
        if (p.trackOid)
            fields.append({QStringLiteral("Track"), QVariant::fromValue(p.trackOid)});
        if (p.albumOid)
            fields.append({QStringLiteral("Album"), QVariant::fromValue(p.albumOid)});
        inner.raw(buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.DeletePreview"), fields));
    }
    return {kLibrary, QStringLiteral("Delete"),
            {QStringLiteral("IList<DeletePreview>"), QStringLiteral("ResultCallback<IList<DeleteResult>>")},
            inner.data()};
}

Call createProfile(Remoting &rem, const QString &name, const QString &birthDate)
{
    QList<std::pair<QString, QVariant>> fields{{QStringLiteral("Name"), name}};
    if (!birthDate.trimmed().isEmpty())
        fields.append({QStringLiteral("BirthDate"), birthDate.trimmed()});
    return {QStringLiteral("Account"), QStringLiteral("CreateProfile"),
            {QStringLiteral("ProfileCreate"), QStringLiteral("ResultCallback<Profile>")},
            buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.ProfileCreate"), fields)};
}

Call editProfile(Remoting &rem, const QString &name, const QString &birthDate)
{
    QList<std::pair<QString, QVariant>> fields;
    if (!name.trimmed().isEmpty())
        fields.append({QStringLiteral("Name"), name.trimmed()});
    if (!birthDate.trimmed().isEmpty())
        fields.append({QStringLiteral("BirthDate"), birthDate.trimmed()});
    return {QStringLiteral("Profile"), QStringLiteral("Edit"),
            {QStringLiteral("ProfileEdit"), QStringLiteral("ResultCallback")},
            buildStruct(rem, QStringLiteral("Sooloos.Broker.Api.ProfileEdit"), fields)};
}

Call deleteProfile()
{
    return {QStringLiteral("Profile"), QStringLiteral("Delete"),
            {QStringLiteral("ResultCallback")},
            {}};
}

Call extensionAuthorize()
{
    return {QStringLiteral("RoonApiExtension"), QStringLiteral("Authorize"),
            {QStringLiteral("ResultCallback")},
            {}};
}

Call extensionDeauthorize()
{
    return {QStringLiteral("RoonApiExtension"), QStringLiteral("Deauthorize"),
            {QStringLiteral("ResultCallback")},
            {}};
}

Call extensionPair()
{
    return {QStringLiteral("RoonApiExtension"), QStringLiteral("Pair"),
            {QStringLiteral("ResultCallback")},
            {}};
}

Call authorizationDeauthorize()
{
    return {QStringLiteral("RoonApiAuthorization"), QStringLiteral("Deauthorize"),
            {QStringLiteral("ResultCallback")},
            {}};
}

} // namespace loom::intern::calls

namespace loom::intern {

std::optional<QueueMovePlan> planQueueDrop(int queueCount, int currentIndex, int from, int dropBefore)
{
    if (from < 0 || from >= queueCount || dropBefore < 0 || dropBefore > queueCount || from == currentIndex)
        return std::nullopt;
    // The first index at or after the drop point that isn't the moved row is the anchor.
    for (int i = dropBefore; i < queueCount; ++i) {
        if (i == from)
            continue;
        if (from == i - 1)
            return std::nullopt;   // already right before it
        return QueueMovePlan{Insertion::Before, i};
    }
    if (from == queueCount - 1)
        return std::nullopt;   // already last
    return QueueMovePlan{Insertion::End, -1};
}

} // namespace loom::intern
