#include "EditCalls.h"

#include "Wire.h"

#include <algorithm>
#include <map>

namespace loom::intern2::calls {

namespace {

const std::string kLibrary = "Library";
const std::string kApi = "Sooloos.Broker.Api.";
const std::string kRes = "ResultCallback";

// The members in the order of the type's schema (the client adapters write them by property id).
Fields schemaOrder(const std::string &typeName, Fields f)
{
    const std::vector<StructMember> *schema = structSchema(typeName);
    if (!schema)
        return f;
    auto index = [schema](const std::string &name) {
        for (size_t i = 0; i < schema->size(); ++i)
            if ((*schema)[i].shortName == name || (*schema)[i].fullName == name)
                return i;
        return schema->size();
    };
    std::stable_sort(f.begin(), f.end(), [&](const auto &a, const auto &b) { return index(a.first) < index(b.first); });
    return f;
}

// The preference members both Ref saves write (EditRefUnit.Save).
void refPreference(Fields &f, Choice c)
{
    if (c == Choice::File)
        f.push_back({"PreferLocalValue", true});
    else if (c == Choice::Meta)
        f.push_back({"PreferLocalValue", false});
    else if (c == Choice::Base)
        f.push_back({"ClearPreferLocalValue", true});
}

// EditValUnit.Save: PreferLocalValue only with both layers; Base never happens for value units (canbase false).
void valPreference(Fields &f, const UnitSave &u)
{
    if (!u.bothLayers)
        return;
    if (u.pref == Choice::File)
        f.push_back({"PreferLocalValue", true});
    else if (u.pref == Choice::Meta)
        f.push_back({"PreferLocalValue", false});
}

Bytes unit(Remoting &rem, const std::string &closed, Fields f)
{
    const std::string type = kApi + closed;
    return buildStruct(rem, type, schemaOrder(type, std::move(f)));
}

Bytes nestedCollection(const std::vector<Bytes> &els)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(els.size()));
    for (const Bytes &e : els)
        inner.raw(e);
    return BinaryWriter().flexInt(int64_t(inner.size())).raw(inner.data()).data();
}

Bytes tagDicts(const std::vector<TagDict> &files)
{
    std::vector<Bytes> els;
    for (const TagDict &d : files) {
        std::vector<Bytes> kv;
        BinaryWriter pairs;
        pairs.flexInt(int64_t(d.size()));
        for (const auto &[k, v] : d)
            pairs.string(k).string(v);
        els.push_back(BinaryWriter().flexInt(int64_t(pairs.size())).raw(pairs.data()).data());
    }
    return nestedCollection(els);
}

Bytes stringList(const std::vector<std::string> &xs)
{
    std::vector<Bytes> els;
    for (const std::string &s : xs)
        els.push_back(stringElement(s));
    return listMember(els);
}

Call mk(const std::string &service, const std::string &method, std::vector<std::string> types, const Bytes &args)
{
    return {service, method, std::move(types), args, true};
}

} // namespace

Choice choiceOf(const std::string &s)
{
    if (s == "meta")
        return Choice::Meta;
    if (s == "file")
        return Choice::File;
    if (s == "base")
        return Choice::Base;
    return Choice::Edit;
}

const char *choiceName(Choice c)
{
    switch (c) {
    case Choice::Meta: return "meta";
    case Choice::File: return "file";
    case Choice::Base: return "base";
    case Choice::Edit: break;
    }
    return "edit";
}

Bytes requiredRefSave(Remoting &rem, const std::string &typeArg, const UnitSave &u)
{
    Fields f;
    refPreference(f, u.pref);
    if (u.pref != Choice::Edit)
        f.push_back({"ClearEdits", true});
    else if (u.value.isValid())
        f.push_back({"EditValue", u.value});
    return unit(rem, "EditRequiredRef<" + typeArg + ">", std::move(f));
}

Bytes optionalRefSave(Remoting &rem, const std::string &typeArg, const UnitSave &u)
{
    Fields f;
    refPreference(f, u.pref);
    f.push_back({"ClearEdits", true});
    if (u.pref == Choice::Edit && u.value.isValid())
        f.push_back({"EditValue", u.value});
    f.push_back({"ClearBaseValue", u.pref == Choice::Edit});
    return unit(rem, "EditOptionalRef<" + typeArg + ">", std::move(f));
}

Bytes requiredValSave(Remoting &rem, const std::string &typeArg, const UnitSave &u)
{
    Fields f;
    valPreference(f, u);
    if (u.pref != Choice::Edit)
        f.push_back({"ClearEdits", true});
    else if (u.value.isValid())
        f.push_back({"EditValue", u.value});
    return unit(rem, "EditRequiredVal<" + typeArg + ">", std::move(f));
}

Bytes optionalValSave(Remoting &rem, const std::string &typeArg, const UnitSave &u)
{
    Fields f;
    valPreference(f, u);
    f.push_back({"ClearEdits", true});
    if (u.pref == Choice::Edit && u.value.isValid())
        f.push_back({"EditValue", u.value});
    f.push_back({"ClearBaseValue", u.pref == Choice::Edit});
    return unit(rem, "EditOptionalVal<" + typeArg + ">", std::move(f));
}

Bytes listSave(Remoting &rem, const std::string &typeArg, const std::vector<Bytes> &adds, const std::vector<Bytes> &removes,
               std::optional<bool> preferLocal)
{
    Fields f{{"ClearEdits", true}, {"AddValues", Value(listMember(adds))}, {"RemoveValues", Value(listMember(removes))}};
    if (preferLocal)
        f.push_back({"PreferLocalValue", *preferLocal});
    return unit(rem, "EditList<" + typeArg + ">", std::move(f));
}

Bytes clearEditsUnit(Remoting &rem, const std::string &closedType)
{
    return unit(rem, closedType, {{"ClearEdits", true}});
}

Bytes stringElement(const std::string &s) { return BinaryWriter().string(s).data(); }
Bytes longElement(uint64_t v) { return BinaryWriter().flexLong(v).data(); }
Bytes refElement(uint64_t oid) { return BinaryWriter().flexLong(oid).data(); }

Bytes creditEdit(Remoting &rem, uint64_t performerId, const std::string &role)
{
    Fields f;
    if (performerId)
        f.push_back({"Performer", Value(performerId)});
    f.push_back({"Role", role});
    return buildStruct(rem, kApi + "CreditEdit", f);
}

Bytes listMember(const std::vector<Bytes> &els)
{
    BinaryWriter inner;
    inner.flexInt(int64_t(els.size()));
    for (const Bytes &e : els)
        inner.raw(e);
    BinaryWriter out;
    out.integer(int64_t(inner.size())).raw(inner.data());
    return out.data();
}

Bytes editStruct(Remoting &rem, const std::string &type, uint64_t id, const std::vector<Member> &members, bool clearMetadataEdits,
                 const Fields &extra)
{
    static const std::map<std::string, std::string> idMember{
        {"AlbumEdit", "AlbumId"}, {"TrackEdit", "TrackId"}, {"PerformerEdit", "PerformerId"}, {"WorkEdit", "WorkId"}};
    const auto it = idMember.find(type);
    Fields f;
    if (it != idMember.end() && id)   // the adapters leave a 0 id out (TrackEdit{TracksFromAlbumId})
        f.push_back({it->second, Value(id)});
    for (const auto &[name, bytes] : members)
        f.push_back({name, Value(bytes)});
    if (clearMetadataEdits)
        f.push_back({"ClearMetadataEdits", true});
    for (const auto &e : extra)
        f.push_back(e);
    const std::string full = kApi + type;
    return buildStruct(rem, full, schemaOrder(full, std::move(f)));
}

uint64_t newEditId(const std::string &type)
{
    static std::map<std::string, uint64_t> counters;
    static const std::map<std::string, uint64_t> tags{{"AlbumEdit", 0x1E}, {"PerformerEdit", 0x1F}, {"WorkEdit", 0x20},
                                                      {"PerformanceEdit", 0x21}};
    const auto t = tags.find(type);
    uint64_t &n = counters[type];
    if (n == 0)
        n = 1;
    return (n++ << 8) | (t == tags.end() ? 0 : t->second);
}

Bytes discEdit(Remoting &rem, int mediaNumber, const std::vector<Member> &members, std::optional<int> linkEdit,
               std::optional<uint64_t> memberAlbumId)
{
    Fields f;
    if (mediaNumber)
        f.push_back({"MediaNumber", mediaNumber});
    for (const auto &[name, bytes] : members)
        f.push_back({name, Value(bytes)});
    // DiscLinkEdit? goes out as WriteOptionalInteger, long? as WriteOptionalLong: the NullableInt / NullableLong framing.
    if (linkEdit)
        f.push_back({"LinkEdit", *linkEdit});
    if (memberAlbumId)
        f.push_back({"MemberAlbumId", Value(*memberAlbumId)});
    const std::string full = kApi + "DiscEdit";
    return buildStruct(rem, full, schemaOrder(full, std::move(f)));
}

Call libraryEditParts(Remoting &rem, const LibraryEditParts &p)
{
    Fields f;
    if (!p.performers.empty())
        f.push_back({"Performers", Value(listMember(p.performers))});
    if (!p.albums.empty())
        f.push_back({"Albums", Value(listMember(p.albums))});
    if (!p.tracks.empty())
        f.push_back({"Tracks", Value(listMember(p.tracks))});
    if (!p.works.empty())
        f.push_back({"Works", Value(listMember(p.works))});
    const std::string full = kApi + "LibraryEdit";
    return mk(kLibrary, "Edit", {"LibraryEdit", kRes}, buildStruct(rem, full, schemaOrder(full, std::move(f))));
}

Call getAlbumEditInfoV2(Remoting &rem, uint64_t album, const std::vector<std::string> &languages)
{
    const Bytes p = buildStruct(rem, kApi + "AlbumEditInfoParameters",
                                {{"Albums", Value(listMember({refElement(album)}))}, {"LanguagePreferences", Value(stringList(languages))}});
    return mk(kLibrary, "GetAlbumEditInfoV2", {"AlbumEditInfoParameters", "ResultCallback<AlbumEditInfo>"}, p);
}

Call getPerformerEditInfo(uint64_t performer)
{
    return mk(kLibrary, "GetPerformerEditInfo", {"PerformerBase", "ResultCallback<PerformerEditInfo>"}, Args().ref(performer).data());
}

Call getPerformerEditInfoV2(Remoting &rem, uint64_t performer, const std::vector<std::string> &languages)
{
    const Bytes p = buildStruct(rem, kApi + "PerformerEditInfoParameters",
                                {{"Performers", Value(listMember({refElement(performer)}))},
                                 {"LanguagePreferences", Value(stringList(languages))}});
    return mk(kLibrary, "GetPerformerEditInfoV2", {"PerformerEditInfoParameters", "ResultCallback<PerformerEditInfo>"}, p);
}

Call getWorkEditInfo(uint64_t work)
{
    return mk(kLibrary, "GetWorkEditInfo", {"WorkBase", "ResultCallback<WorkEditInfo>"}, Args().ref(work).data());
}

Call getPerformerMappingEditInfo()
{
    return mk(kLibrary, "GetPerformerMappingEditInfo", {"ResultCallback<PerformerMappingEditInfo>"}, {});
}

Call getWorkMappingEditInfo()
{
    return mk(kLibrary, "GetWorkMappingEditInfo", {"ResultCallback<WorkMappingEditInfo>"}, {});
}

Call getGenreMappingEditInfo()
{
    return mk(kLibrary, "GetGenreMappingEditInfo", {"ResultCallback<GenreMappingEditInfo>"}, {});
}

Call removePerformerMappings(Remoting &rem, const Oids &sources)
{
    std::vector<Bytes> refs;
    for (uint64_t o : sources)
        refs.push_back(refElement(o));
    const Bytes e = buildStruct(rem, kApi + "PerformerMappingEdit", {{"RemoveMappings", Value(listMember(refs))}});
    return mk(kLibrary, "EditPerformerMappings", {"PerformerMappingEdit", kRes}, e);
}

Call removeWorkMappings(Remoting &rem, const Oids &sources)
{
    std::vector<Bytes> refs;
    for (uint64_t o : sources)
        refs.push_back(refElement(o));
    const Bytes e = buildStruct(rem, kApi + "WorkMappingEdit", {{"RemoveMappings", Value(listMember(refs))}});
    return mk(kLibrary, "EditWorkMappings", {"WorkMappingEdit", kRes}, e);
}

namespace {
Call genreMapping(Remoting &rem, const std::string &member, const std::string &fileGenre, const std::optional<std::string> &genre)
{
    Fields m{{"LocalGenre", fileGenre}};
    if (genre)
        m.push_back({"Genre", *genre});
    const Bytes map = buildStruct(rem, kApi + "GenreMapping", m);
    const Bytes e = buildStruct(rem, kApi + "GenreMappingEdit", {{member, Value(listMember({map}))}});
    return mk(kLibrary, "EditGenreMappings", {"GenreMappingEdit", kRes}, e);
}
} // namespace

Call addGenreMapping(Remoting &rem, const std::string &fileGenre, const std::optional<std::string> &genre)
{
    return genreMapping(rem, "AddMappings", fileGenre, genre);
}

Call removeGenreMapping(Remoting &rem, const std::string &fileGenre, const std::optional<std::string> &genre)
{
    return genreMapping(rem, "RemoveMappings", fileGenre, genre);
}

Call genreQuery(Remoting &rem, const Bytes &profile, const std::string &uiLanguage)
{
    const Bytes ordering = buildStruct(rem, kApi + "GenreQueryOrdering", {{"Ordering", 1}});   // GenreOrdering.Relevance
    const Bytes crit = buildStruct(rem, kApi + "GenreQueryCriteria", {{"UiLanguage", uiLanguage}, {"Ordering", Value(ordering)},
                                                                     {"RequireDirectlyInUse", false}, {"MaximumLevel", 255}});
    return mk(kLibrary, "GenreQuery", {"Sooid", "GenreQueryCriteria", "ResultCallback<Query<GenreLite>>"},
              Args().sooid(profile).data() + crit);
}

Call creditRoleQuery(Remoting &rem, const Bytes &profile, const std::string &filter)
{
    const Bytes ordering = buildStruct(rem, kApi + "CreditRoleQueryOrdering", {{"Ordering", 1}});   // CreditRoleOrdering.Precedence
    Fields c{{"Ordering", Value(ordering)}};
    if (!filter.empty())
        c.push_back({"TextFilter", filter});
    c.push_back({"IncludeUnreferenced", true});
    const Bytes crit = buildStruct(rem, kApi + "CreditRoleQueryCriteria", c);
    return mk(kLibrary, "CreditRoleQuery", {"Sooid", "CreditRoleQueryCriteria", "ResultCallback<Query<CreditRoleLite>>"},
              Args().sooid(profile).data() + crit);
}

Call performerQuery(Remoting &rem, const Bytes &profile, const std::string &filter, bool includeHidden,
                    const std::vector<std::string> &languages)
{
    Fields c{{"LanguagePreferences", Value(stringList(languages))}, {"IncludeHidden", includeHidden}};
    if (!filter.empty())
        c.push_back({"TextFilter", filter});
    const std::string full = kApi + "PerformerQueryCriteria";
    const Bytes crit = buildStruct(rem, full, schemaOrder(full, std::move(c)));
    return mk(kLibrary, "PerformerQuery", {"Sooid", "PerformerQueryCriteria", "ResultCallback<Query<PerformerLite>>"},
              Args().sooid(profile).data() + crit);
}

Call textQuery(Remoting &rem, const std::string &what, const Bytes &profile, const std::string &filter)
{
    Fields c;
    if (!filter.empty())
        c.push_back({"TextFilter", filter});
    const Bytes crit = buildStruct(rem, kApi + what + "QueryCriteria", c);
    return mk(kLibrary, what + "Query", {"Sooid", what + "QueryCriteria", "ResultCallback<Query<" + what + "Lite>>"},
              Args().sooid(profile).data() + crit);
}

Call imagesAddImage(const Bytes &data)
{
    return mk("Images", "AddImage", {"byte[]", "ResultCallback<Image>"}, Args().bytes(data).data());
}

Call metadataAutomaticSearch(const std::vector<std::vector<int>> &tocs, const std::vector<TagDict> &files)
{
    std::vector<Bytes> ts;
    for (const std::vector<int> &toc : tocs) {
        BinaryWriter w;
        w.flexInt(int64_t(toc.size()));
        for (int v : toc)
            w.integer(v);
        ts.push_back(BinaryWriter().flexInt(int64_t(w.size())).raw(w.data()).data());
    }
    return mk("Metadata", "AutomaticSearch",
              {"IEnumerable<IList<int>>", "IEnumerable<IDictionary<string,string>>", "ResultCallback<MetadataSearchResult>"},
              nestedCollection(ts) + tagDicts(files));
}

Call metadataUserSearch(const std::string &album, const std::optional<std::string> &artist)
{
    Args a;
    a.str(album);
    if (artist)
        a.str(*artist);
    else
        a.nullStr();
    return mk("Metadata", "UserSearch", {"string", "string", "ResultCallback<MetadataSearchResult>"}, a.data());
}

Call metadataGetMatchingEditions(uint64_t metadataAlbumId, const std::vector<TagDict> &files)
{
    return mk("Metadata", "GetMatchingEditions", {"long", "IEnumerable<IDictionary<string,string>>", "ResultCallback<IList<MatchingEdition>>"},
              Args().int64(metadataAlbumId).data() + tagDicts(files));
}

Call getAlbumTrackLitesIncludingHidden(uint64_t album)
{
    return mk(kLibrary, "GetAlbumTrackLitesIncludingHidden", {"AlbumBase", "ResultCallback<IList<TrackLite>>"}, Args().ref(album).data());
}

Call getAlbumTrackLites(uint64_t album)
{
    return mk(kLibrary, "GetAlbumTrackLites", {"AlbumBase", "ResultCallback<IList<TrackLite>>"}, Args().ref(album).data());
}

Call getExtendedTrackInfoIds(const std::vector<uint64_t> &trackIds, int intent)
{
    std::vector<Bytes> ids;
    for (uint64_t id : trackIds)
        ids.push_back(longElement(id));
    return mk(kLibrary, "GetExtendedTrackInfo", {"IEnumerable<long>", "ExtendedTrackInfoIntent", "ResultCallback<IList<ExtendedTrackInfo>>"},
              Args().collection(ids).enumValue(intent).data());
}

Call getExtendedTrackInfoRefs(const Oids &tracks, int intent)
{
    return mk(kLibrary, "GetExtendedTrackInfo", {"IEnumerable<TrackBase>", "ExtendedTrackInfoIntent", "ResultCallback<IList<ExtendedTrackInfo>>"},
              Args().refCollection(tracks).enumValue(intent).data());
}

Call fileSearch(Remoting &rem, const std::string &text, int count)
{
    const Bytes p = buildStruct(rem, kApi + "FileSearchParameters",
                                {{"TextFilter", text}, {"TextFilterMatchesTags", true}, {"TextFilterMatchesUserVisiblePath", true}});
    return mk(kLibrary, "FileSearch", {"FileSearchParameters", "int", "ResultCallback<IList<FileSearchResult>>"},
              p + Args().integer(count).data());
}

} // namespace loom::intern2::calls
