#include "PageCalls.h"

#include "Wire.h"

#include "base/Strings.h"
#include "base/Unicode.h"

namespace loom::intern2::calls {

namespace {

const std::string kLibrary = "Library";
const std::string kApi = "Sooloos.Broker.Api.";

Bytes stringCollection(const std::vector<std::string> &xs)
{
    std::vector<Bytes> els;
    for (const std::string &x : xs)
        els.push_back(Args().str(x).data());
    return Args().collection(els).data();
}

// IList<T> as a struct member: integer(bodyLen) + flexInt(count) + the items.
Bytes listMember(const std::vector<uint64_t> &xs, bool longs)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(xs.size()));
    for (uint64_t x : xs) {
        if (longs)
            inner.flexLong(x);
        else
            inner.flexLong(x);   // a ByRef object: its oid, written the same way
    }
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

} // namespace

Bytes alphaNavPrefix(const std::string &utf8)
{
    // C#'s string.ToLower(), then one List<char> { c } per UTF-16 unit (AlphaNavPrefix(string)).
    const std::string lower = loom::base::toLowerUnicode(utf8);
    std::vector<Bytes> units;
    size_t i = 0;
    while (i < lower.size()) {
        const char32_t cp = loom::base::utf8Next(lower, i);
        auto unit = [&units](uint32_t u) { units.push_back(Args().collection({BinaryWriter().integer(int64_t(u)).data()}).data()); };
        if (cp >= 0x10000) {
            const uint32_t v = uint32_t(cp) - 0x10000;
            unit(0xD800 + (v >> 10));
            unit(0xDC00 + (v & 0x3FF));
        } else {
            unit(uint32_t(cp));
        }
    }
    return Args().collection(units).data();
}

Call alphaNavNextChars(const std::string &queryType, const std::string &prefix)
{
    return {queryType, "AlphaNavNextChars", {"IList<IList<char>>", "ResultCallback<IList<HistogramItem<char>>>"}, alphaNavPrefix(prefix)};
}

Call alphaNavIndexOf(const std::string &queryType, const std::string &prefix)
{
    return {queryType, "AlphaNavIndexOf", {"IList<IList<char>>", "ResultCallback<int>"}, alphaNavPrefix(prefix)};
}

Call alphaIndexOf(const std::string &queryType, const std::string &value, int mode)
{
    return {queryType, "AlphaIndexOf", {"string", "AlphaIndexOfMode", "ResultCallback<int>"}, Args().str(value).enumValue(mode).data()};
}

Call numericIndexOf(const std::string &queryType, int value)
{
    return {queryType, "NumericIndexOf", {"int", "ResultCallback<int>"}, Args().integer(value).data()};
}

Call dismissRecommendations(const std::string &list, const Oids &albums)
{
    return {kLibrary, "DismissRecommendations", {"string", "IList<System.Object>", "ResultCallback"},
            Args().str(list).refCollection(albums).data()};
}

Call getRecentsV2(uint64_t profileObject, const std::string &type, const std::vector<std::string> &languages)
{
    return {kLibrary, "GetRecentsv2", {"Profile", "string", "IList<string>", "ResultCallback<DataList<RecentItem>>"},
            Args().ref(profileObject).str(type).raw(stringCollection(languages)).data()};
}

Call getNewReleasesForYouLocalized(const Bytes &profile, const std::string &textSources)
{
    return {kLibrary, "GetNewReleasesForYouLocalized", {"Sooid", "string", "ResultCallback<DataList<AlbumWithExtras>>"},
            Args().sooid(profile).str(textSources).data()};
}

Call getOneBoxGenresForYou(const Bytes &profile)
{
    return {kLibrary, "GetOneBoxGenresForYou", {"Sooid", "ResultCallback<DataList<OneBox_GenreForYou>>"}, Args().sooid(profile).data()};
}

Call getOneBoxRecommendedPerformers(const Bytes &profile, const std::vector<std::string> &languages)
{
    return {kLibrary, "GetOneBoxRecommendedPerformers", {"Sooid", "ResultCallback<DataList<PerformerWithExtras>>", "IList<string>"},
            Args().sooid(profile).raw(stringCollection(languages)).data()};
}

Call profileListeningDetails(int firstDay, int lastDay)
{
    return {"ProfileListening", "GetDetails", {"int", "int", "ResultCallback<ProfileListeningDetails>"},
            Args().integer(firstDay).integer(lastDay + 1).data()};   // the Core stops before its second index: one day is (n, n + 1)
}

Call getMix(const Bytes &mixId, const std::vector<std::string> &languages)
{
    return {kLibrary, "GetMix", {"Sooid", "ResultCallback<Mix>", "IList<string>"}, Args().sooid(mixId).raw(stringCollection(languages)).data()};
}

Call performersByKeyName(const std::string &name)
{
    return {kLibrary, "GetPerformersByKeyNameMatchRequest", {"string", "ResultCallback<IList<PerformerLite>>"}, Args().str(name).data()};
}

Call streamingAlbum(const std::string &service, uint64_t albumId)
{
    return {service, "GetAlbum", {"long", "ResultCallback<Album>"}, Args().int64(albumId).data()};
}

Call favoriteOrBanFolder(const Bytes &profile, uint64_t folder, FavBan state)
{
    return {kLibrary, "FavoriteOrBan", {"Sooid", "Folder", "FavoriteBanState", "ResultCallback"},
            Args().sooid(profile).ref(folder).enumValue(int(state)).data()};
}

Call favoriteOrBanOne(const Bytes &profile, const std::string &baseType, uint64_t item, FavBan state)
{
    return {kLibrary, "FavoriteOrBan", {"Sooid", baseType, "FavoriteBanState", "ResultCallback"},
            Args().sooid(profile).ref(item).enumValue(int(state)).data()};
}

Call getPlaylistFolder(const Bytes &folderId)
{
    return {"Playlists", "GetPlaylistFolder", {"Sooid", "ResultCallback<PlaylistFolder>"}, Args().sooid(folderId).data()};
}

Call moveFolder(const Bytes &folderId, const Bytes &destinationId)
{
    return {"Playlists", "MoveFolder", {"Sooid", "Sooid", "ResultCallback<PlaylistFolder>"}, Args().sooid(folderId).sooid(destinationId).data()};
}

Call updatePlaylist(Remoting &rem, uint64_t playlist, const Fields &parameters)
{
    return {"Playlists", "UpdatePlaylist", {"Playlist", "PlaylistParameters", "ResultCallback"},
            Args().ref(playlist).data() + buildStruct(rem, kApi + "PlaylistParameters", parameters)};
}

Call addImage(const Bytes &data)
{
    return {"Images", "AddImage", {"byte[]", "ResultCallback<Image>"}, Args().bytes(data).data()};
}

Call commitImprovements(const Oids &items)
{
    return {"PlaylistImprover", "CommitImprovements", {"IList<ImprovedItem>", "ResultCallback"}, Args().refCollection(items).data()};
}

Call checkDuplicate(Remoting &rem, uint64_t playlist, const std::string &kind, const Oids &items)
{
    // kind: media (TrackId / media ids, IList<long>), performers, composers, performances, playlists (IList<ByRef>).
    const std::string member = kind == "media" ? "MediaIds" : kind == "performers" ? "Performers" : kind == "composers" ? "Composers"
                             : kind == "performances" ? "Performances" : "Playlists";
    // No playlist (Roon's "New playlist": G_check_playlist_duplicates with a null target_playlist): Playlist stays null,
    // so the Core checks the selection against itself.
    Fields f{{member, Value(listMember(items, kind == "media"))}};
    if (playlist)
        f.insert(f.begin(), {"Playlist", Value(playlist)});
    const Bytes params = buildStruct(rem, kApi + "PlaylistDuplicateCheckParameters", f);
    return {"Playlists", "CheckDuplicate", {"PlaylistDuplicateCheckParameters", "ResultCallback<PlaylistDuplicateCheckResult>"}, params};
}

Call playlistInsertUnified(Remoting &rem, uint64_t playlist, uint64_t profileObject, bool excludeDuplicates, const std::string &kind,
                           const Oids &items)
{
    const std::string member = kind == "media" ? "MediaIds" : kind == "performers" ? "Performers" : kind == "composers" ? "Composers"
                             : kind == "performances" ? "Performances" : "Playlists";
    Fields f{{"ExcludeDuplicates", Value(excludeDuplicates)}, {member, Value(listMember(items, kind == "media"))}};
    if (profileObject)
        f.push_back({"Profile", Value(profileObject)});
    const Bytes params = buildStruct(rem, kApi + "PlaylistInsertionParameters", f);
    return {"Playlists", "InsertMediaUnified", {"Playlist", "PlaylistInsertionParameters", "ResultCallback<PlaylistInsertionResult>"},
            Args().ref(playlist).data() + params};
}

} // namespace loom::intern2::calls
