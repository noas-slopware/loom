#include "SelectionCalls.h"

#include "Wire.h"

#include <algorithm>
#include <set>

namespace loom::intern2::calls {

namespace {

const std::string kLibrary = "Library";
const std::string kApi = "Sooloos.Broker.Api.";

// IList<T> struct member of inline structs: integer(bodyLen) + flexInt(count) + the structs.
Bytes structListMember(const std::vector<Bytes> &els)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(els.size()));
    for (const Bytes &e : els)
        inner.raw(e);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

// method_merge_*: performers.Where(x => x != primary).Distinct(), in the selection's order.
Oids mergeSources(const Oids &items, uint64_t primary)
{
    Oids out;
    std::set<uint64_t> seen;
    for (uint64_t o : items)
        if (o && o != primary && seen.insert(o).second)
            out.push_back(o);
    return out;
}

Call mapping(Remoting &rem, const std::string &what, const Oids &items, uint64_t primary)
{
    // what: Performer | Work
    std::vector<Bytes> maps;
    for (uint64_t o : mergeSources(items, primary))
        maps.push_back(buildStruct(rem, kApi + what + "Mapping", {{"Source" + what, Value(o)}, {"Target" + what, Value(primary)}}));
    const Bytes edit = buildStruct(rem, kApi + what + "MappingEdit", {{"AddMappings", Value(structListMember(maps))}});
    return {kLibrary, "Edit" + what + "Mappings", {what + "MappingEdit", "ResultCallback"}, edit};
}

} // namespace

size_t selectionBatch(const std::string &kind)
{
    if (kind == "track")
        return 100;
    if (kind == "work")
        return 50;
    return 10;
}

Call setListenLaterList(const Bytes &profile, const std::string &baseType, const Oids &items, int state)
{
    return {kLibrary, "SetListenLaterState", {"Sooid", "IEnumerable<" + baseType + ">", "ListenLaterState", "ResultCallback"},
            Args().sooid(profile).refCollection(items).enumValue(state).data()};
}

Call addToLibraryList(uint64_t profileObject, const std::string &baseType, const Oids &items)
{
    return {kLibrary, "AddToLibrary", {"Profile", "IEnumerable<" + baseType + ">"},
            Args().ref(profileObject).refCollection(items).data(), false};
}

Call mergePerformers(Remoting &rem, const Oids &items, uint64_t primary)
{
    return mapping(rem, "Performer", items, primary);
}

Call mergeWorks(Remoting &rem, const Oids &items, uint64_t primary)
{
    return mapping(rem, "Work", items, primary);
}

Call getPerformerLites(const Oids &performers)
{
    return {kLibrary, "GetPerformerLites", {"IEnumerable<PerformerBase>", "ResultCallback<IList<PerformerLite>>"},
            Args().refCollection(performers).data()};
}

Call getWorkLites(const Oids &works)
{
    return {kLibrary, "GetWorkLites", {"IEnumerable<WorkBase>", "ResultCallback<IList<WorkLite>>"}, Args().refCollection(works).data()};
}

Call deleteTags(const Oids &tags)
{
    return {kLibrary, "DeleteTags", {"IList<TagBase>", "ResultCallback"}, Args().refCollection(tags).data()};
}

Call getTrackEditInfoList(const Oids &tracks)
{
    return {kLibrary, "GetTrackEditInfo", {"IEnumerable<TrackBase>", "ResultCallback<IList<TrackEditInfo>>"},
            Args().refCollection(tracks).data()};
}

Call getAlbumEditInfoList(const Oids &albums)
{
    return {kLibrary, "GetAlbumEditInfo", {"IEnumerable<AlbumBase>", "ResultCallback<IList<AlbumEditInfo>>"},
            Args().refCollection(albums).data()};
}

Call getMultiAlbumEditInfo(Remoting &rem, const Oids &albums, const std::vector<std::string> &languages)
{
    BinaryWriter refs;
    refs.flexInt(int64_t(albums.size()));
    for (uint64_t o : albums)
        refs.flexLong(o);
    BinaryWriter list;
    list.integer(int64_t(refs.size())).raw(refs.data());
    std::vector<Bytes> langs;
    for (const std::string &l : languages)
        langs.push_back(BinaryWriter().string(l).data());
    const Bytes p = buildStruct(rem, kApi + "AlbumEditInfoParameters",
                                {{"Albums", Value(list.data())}, {"LanguagePreferences", Value(structListMember(langs))}});
    return {kLibrary, "GetMultiAlbumEditInfo", {"AlbumEditInfoParameters", "ResultCallback<IList<AlbumEditInfo>>"}, p};
}

} // namespace loom::intern2::calls
