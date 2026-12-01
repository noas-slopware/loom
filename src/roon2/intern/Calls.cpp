#include "Calls.h"

#include "base/Strings.h"

namespace loom::intern2::calls {

using loom::base::trimmed;

namespace {
const std::string kQueue = "Queue";
const std::string kLibrary = "Library";
const std::string kPlaylists = "Playlists";

Bytes longCollection(const Oids &ids)
{
    std::vector<Bytes> els;
    for (uint64_t id : ids)
        els.push_back(BinaryWriter().flexLong(id).data());
    return Args().collection(els).data();
}
Call insertAtEnd(const std::string &method, const std::string &enumerable, uint64_t playlist, const Bytes &items)
{
    return {kPlaylists, method,
            {"Playlist", enumerable, "InsertionPoint", "PlaylistItem", "ResultCallback<PlaylistInsertionResult>"},
            Args().ref(playlist).raw(items).enumValue(int(Insertion::End)).ref(0).data()};
}
} // namespace

Call queueMove(const Oids &items, Insertion where, uint64_t anchor)
{
    return {kQueue, "MoveItems", {"IEnumerable<TransportItem>", "InsertionPoint", "TransportItem", "ResultCallback"},
            Args().refCollection(items).enumValue(int(where)).ref(anchor).data()};
}

Call queuePlay(uint64_t item)
{
    return {kQueue, "Play", {"TransportItem"}, Args().ref(item).data(), false};
}

Call favoriteOrBan(const Bytes &profile, const std::string &baseType, const std::vector<Bytes> &links, FavBan state)
{
    return {kLibrary, "FavoriteOrBan", {"Sooid", "IEnumerable<" + baseType + ">", "FavoriteBanState", "ResultCallback"},
            Args().sooid(profile).collection(links).enumValue(int(state)).data()};
}

Call addToLibrary(uint64_t profileObject, const std::string &baseType, uint64_t item)
{
    return {kLibrary, "AddToLibrary", {"Profile", baseType}, Args().ref(profileObject).ref(item).data(), false};
}

Call setListenLater(const Bytes &profile, const std::string &baseType, uint64_t item, int state)
{
    return {kLibrary, "SetListenLaterState", {"Sooid", baseType, "ListenLaterState", "ResultCallback"},
            Args().sooid(profile).ref(item).enumValue(state).data()};
}

Call setListenLaterItems(const Bytes &profile, const Oids &items, int state)
{
    return {kLibrary, "SetListenLaterState", {"Sooid", "IEnumerable<ListenLaterItem>", "ListenLaterState", "ResultCallback"},
            Args().sooid(profile).refCollection(items).enumValue(state).data()};
}

Call playlistMoveItems(uint64_t playlist, const Oids &items, Insertion where, uint64_t anchor)
{
    return {kPlaylists, "MoveItems",
            {"Playlist", "IEnumerable<PlaylistItem>", "InsertionPoint", "PlaylistItem", "ResultCallback"},
            Args().ref(playlist).refCollection(items).enumValue(int(where)).ref(anchor).data()};
}

Call radioAddChannelByUrl(const std::string &url)
{
    return {"Radio", "AddChannelByUrl", {"string", "ResultCallback<ChannelData>"}, Args().str(url).data()};
}

Call radioCreateStation(Remoting &rem, const std::string &name, const std::string &url, const std::string &description,
                        const std::string &website)
{
    BinaryWriter urlsInner;
    urlsInner.flexInt(1).string(trimmed(url));
    BinaryWriter urlsMember;
    urlsMember.integer(int64_t(urlsInner.size())).raw(urlsInner.data());
    Fields fields{{"Name", trimmed(name)}, {"MediaUrls", urlsMember.data()}};
    if (!trimmed(description).empty())
        fields.push_back({"Description", trimmed(description)});
    if (!trimmed(website).empty())
        fields.push_back({"Website", trimmed(website)});
    return {"Radio", "CreateOrEdit", {"ChannelData", "ResultCallback"},
            buildStruct(rem, "Sooloos.Broker.Api.ChannelData", fields)};
}

Call playlistAddMedia(uint64_t playlist, const Oids &trackIds)
{
    return insertAtEnd("InsertMedia", "IEnumerable<long>", playlist, longCollection(trackIds));
}

Call playlistAddAlbums(uint64_t playlist, const Oids &albums)
{
    return insertAtEnd("InsertAlbums", "IEnumerable<AlbumBase>", playlist, Args().refCollection(albums).data());
}

Call playlistAddPerformers(uint64_t playlist, const Oids &performers)
{
    return insertAtEnd("InsertPerformers", "IEnumerable<PerformerBase>", playlist, Args().refCollection(performers).data());
}

Call playlistAddPlaylists(uint64_t profileObject, uint64_t playlist, const Oids &playlists)
{
    return {kPlaylists, "InsertPlaylists",
            {"Profile", "Playlist", "IEnumerable<Playlist>", "InsertionPoint", "PlaylistItem",
             "ResultCallback<PlaylistInsertionResult>"},
            Args().ref(profileObject).ref(playlist).refCollection(playlists).enumValue(int(Insertion::End)).ref(0).data()};
}

Call playlistCreate(uint64_t profileObject, const std::string &name, const Oids &trackIds)
{
    return {kPlaylists, "CreatePlaylistFromMediaIds",
            {"Profile", "string", "string", "bool", "IEnumerable<long>", "ResultCallback<Playlist>"},
            Args().ref(profileObject).str(name).str(std::string()).boolean(false).raw(longCollection(trackIds)).data()};
}

Call playlistRemoveItems(uint64_t playlist, const Oids &items)
{
    return {kPlaylists, "RemoveItems", {"Playlist", "IEnumerable<PlaylistItem>"},
            Args().ref(playlist).refCollection(items).data(), false};
}

Call playlistRename(uint64_t playlist, const std::string &name)
{
    return {kPlaylists, "Rename", {"Playlist", "string", "bool", "ResultCallback"},
            Args().ref(playlist).str(name).boolean(false).data()};
}

Call playlistDelete(uint64_t playlist)
{
    return {kPlaylists, "Delete", {"Playlist", "ResultCallback"}, Args().ref(playlist).data()};
}

Call playlistCopy(uint64_t profileObject, const std::string &name, uint64_t playlist)
{
    return {kPlaylists, "CreatePlaylistFromPlaylist",
            {"Profile", "string", "string", "bool", "Playlist", "ResultCallback<Playlist>"},
            Args().ref(profileObject).str(name).nullStr().boolean(false).ref(playlist).data()};
}

Call extendedTrackInfo(const Oids &tracks)
{
    return {kLibrary, "GetExtendedTrackInfo",
            {"IEnumerable<TrackBase>", "ExtendedTrackInfoIntent", "ResultCallback<IList<ExtendedTrackInfo>>"},
            Args().refCollection(tracks).enumValue(0).data()};
}

Call zoneDisplayActivate(uint64_t zoneOid)
{
    return {"ZoneDisplay", "Activate", {"Zone", "ResultCallback"}, Args().ref(zoneOid).data()};
}

Call zoneDisplayDeactivate()
{
    return {"ZoneDisplay", "Deactivate", {"ResultCallback"}, {}};
}

Call dspSetEnabled(bool on)
{
    return {"DspConfig", "SetEnabled", {"bool", "ResultCallback"}, Args().boolean(on).data()};
}

Call dspLoadPreset(uint64_t presetOid)
{
    return {"DspConfig", "LoadPreset", {"DspPreset", "ResultCallback"}, Args().ref(presetOid).data()};
}

Call dspItemSetEnabled(bool on)
{
    return {"DspConfigItem", "SetEnabled", {"bool", "ResultCallback"}, Args().boolean(on).data()};
}

Call playlistNewFolder(const std::string &name, const Bytes &parentId)
{
    return {kPlaylists, "NewFolder", {"string", "Sooid", "ResultCallback<PlaylistFolder>"},
            Args().str(name).sooid(parentId).data()};
}

Call playlistRenameFolder(const Bytes &folderId, const std::string &name)
{
    return {kPlaylists, "RenameFolder", {"Sooid", "string", "ResultCallback<PlaylistFolder>"},
            Args().sooid(folderId).str(name).data()};
}

Call playlistDeleteFolder(const Bytes &folderId)
{
    return {kPlaylists, "DeleteFolder", {"Sooid", "ResultCallback<PlaylistFolder>"}, Args().sooid(folderId).data()};
}

Call playlistMove(uint64_t playlistOid, const Bytes &destFolderId)
{
    return {kPlaylists, "MovePlaylist", {"Playlist", "Sooid", "ResultCallback<Playlist>"},
            Args().ref(playlistOid).sooid(destFolderId).data()};
}

Call playlistSetProfile(uint64_t playlistOid, uint64_t profileOid)
{
    return {kPlaylists, "SetProfile", {"Playlist", "Profile", "ResultCallback"}, Args().ref(playlistOid).ref(profileOid).data()};
}

Call playlistGenerateImprover(uint64_t playlistOid)
{
    return {kPlaylists, "GeneratePlaylistImprover", {"Playlist", "ResultCallback"}, Args().ref(playlistOid).data()};
}

Call playlistReleaseImprover(uint64_t playlistOid)
{
    return {kPlaylists, "ReleasePlaylistImprover", {"Playlist", "ResultCallback"}, Args().ref(playlistOid).data()};
}

Call getFolderForTrack(uint64_t trackOid)
{
    return {kLibrary, "GetFolder", {"TrackBase", "ResultCallback<Folder>"}, Args().ref(trackOid).data()};
}

Call getFolderForAlbum(uint64_t albumOid)
{
    return {kLibrary, "GetFolder", {"AlbumBase", "ResultCallback<Folder>"}, Args().ref(albumOid).data()};
}

Call previewDelete(const Oids &trackIds)
{
    return {kLibrary, "PreviewDelete", {"IEnumerable<long>", "ResultCallback<IList<DeletePreview>>"}, longCollection(trackIds)};
}

Call commitDelete(Remoting &rem, const std::vector<DeletePreviewItem> &previews)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(previews.size()));
    for (const DeletePreviewItem &p : previews) {
        Fields fields{{"Action", p.action}};
        if (p.trackOid)
            fields.push_back({"Track", p.trackOid});
        if (p.albumOid)
            fields.push_back({"Album", p.albumOid});
        inner.raw(buildStruct(rem, "Sooloos.Broker.Api.DeletePreview", fields));
    }
    return {kLibrary, "Delete", {"IList<DeletePreview>", "ResultCallback<IList<DeleteResult>>"}, inner.data()};
}

Call createProfile(Remoting &rem, const std::string &name, const std::string &birthDate)
{
    Fields fields{{"Name", name}};
    if (!trimmed(birthDate).empty())
        fields.push_back({"BirthDate", trimmed(birthDate)});
    return {"Account", "CreateProfile", {"ProfileCreate", "ResultCallback<Profile>"},
            buildStruct(rem, "Sooloos.Broker.Api.ProfileCreate", fields)};
}

Call editProfile(Remoting &rem, const std::string &name, const std::string &birthDate)
{
    Fields fields;
    if (!trimmed(name).empty())
        fields.push_back({"Name", trimmed(name)});
    if (!trimmed(birthDate).empty())
        fields.push_back({"BirthDate", trimmed(birthDate)});
    return {"Profile", "Edit", {"ProfileEdit", "ResultCallback"}, buildStruct(rem, "Sooloos.Broker.Api.ProfileEdit", fields)};
}

Call deleteProfile() { return {"Profile", "Delete", {"ResultCallback"}, {}}; }
Call extensionAuthorize() { return {"RoonApiExtension", "Authorize", {"ResultCallback"}, {}}; }
Call extensionDeauthorize() { return {"RoonApiExtension", "Deauthorize", {"ResultCallback"}, {}}; }
Call extensionPair() { return {"RoonApiExtension", "Pair", {"ResultCallback"}, {}}; }
Call authorizationDeauthorize() { return {"RoonApiAuthorization", "Deauthorize", {"ResultCallback"}, {}}; }

} // namespace loom::intern2::calls

namespace loom::intern2 {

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

} // namespace loom::intern2
