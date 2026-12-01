#include "PlaylistCalls.h"
#include "Args.h"

namespace loom::intern2 {

PlaylistCall createPlaylistCall(Remoting &remoting, uint64_t profileOid, const std::string &name, const Bytes &folderId)
{
    Fields fields{{"Profile", profileOid}, {"Name", name}};
    if (!folderId.empty())
        fields.push_back({"PlaylistFolderId", folderId});
    return {"CreatePlaylistFromParameters", {"PlaylistParameters", "ResultCallback<Playlist>"},
            buildStruct(remoting, "Sooloos.Broker.Api.PlaylistParameters", fields)};
}

PlaylistCall renamePlaylistCall(uint64_t playlistOid, const std::string &name)
{
    return {"Rename", {"Playlist", "string", "ResultCallback"}, Args().ref(playlistOid).str(name).data()};
}

PlaylistCall deletePlaylistCall(uint64_t playlistOid)
{
    return {"Delete", {"Playlist", "ResultCallback"}, Args().ref(playlistOid).data()};
}

} // namespace loom::intern2
