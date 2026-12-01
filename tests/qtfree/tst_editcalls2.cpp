// The editors' calls (roon2/intern/EditCalls.h, batch 8 / 14 of docs/roon-parity.md), offline: every signature as the
// client's TypeDirectory.cs (2.75 build 1728) spells it, and the unit saves byte for byte as Roon.Client.Models'
// EditRefUnit / EditValUnit / EditListUnit.Save fill them and the client adapters write them (members by property id).
#include "Harness.h"

#include "roon2/intern/Args.h"
#include "roon2/intern/Connection.h"
#include "roon2/intern/EditCalls.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/Wire.h"

#include "base/Strings.h"

#include <string>

using namespace loom::intern2;
using namespace loom::intern2::calls;
using loom::base::Bytes;
using loom::base::contains;
using loom::base::toHex;

namespace {

// The struct's fields: what follows flexLong(1) + flexInt(typeId) + flexInt(len).
std::string body(const Bytes &s)
{
    BinaryReader r(s);
    r.flexLong();
    r.flexInt();
    const uint32_t n = r.flexInt();
    return toHex(r.bytes(n));
}

} // namespace

TEST_CASE(editSignatures)
{
    Connection conn;
    Remoting rem(conn);
    const Bytes prof(16, '\x01');
    const std::string L = "Sooloos.Broker.Api.Library::", M = "Sooloos.Broker.Api.Metadata::";
    CHECK_EQ(getAlbumEditInfoV2(rem, 7, {"en"}).signature(),
             L + "GetAlbumEditInfoV2(Sooloos.Broker.Api.AlbumEditInfoParameters, Base.ResultCallback<Sooloos.Broker.Api.AlbumEditInfo>)");
    CHECK_EQ(getPerformerEditInfo(7).signature(),
             L + "GetPerformerEditInfo(Sooloos.Broker.Api.PerformerBase, Base.ResultCallback<Sooloos.Broker.Api.PerformerEditInfo>)");
    CHECK_EQ(getPerformerEditInfoV2(rem, 7, {"en"}).signature(),
             L + "GetPerformerEditInfoV2(Sooloos.Broker.Api.PerformerEditInfoParameters, Base.ResultCallback<Sooloos.Broker.Api.PerformerEditInfo>)");
    CHECK_EQ(getWorkEditInfo(7).signature(),
             L + "GetWorkEditInfo(Sooloos.Broker.Api.WorkBase, Base.ResultCallback<Sooloos.Broker.Api.WorkEditInfo>)");
    CHECK_EQ(getPerformerMappingEditInfo().signature(),
             L + "GetPerformerMappingEditInfo(Base.ResultCallback<Sooloos.Broker.Api.PerformerMappingEditInfo>)");
    CHECK_EQ(getWorkMappingEditInfo().signature(), L + "GetWorkMappingEditInfo(Base.ResultCallback<Sooloos.Broker.Api.WorkMappingEditInfo>)");
    CHECK_EQ(getGenreMappingEditInfo().signature(), L + "GetGenreMappingEditInfo(Base.ResultCallback<Sooloos.Broker.Api.GenreMappingEditInfo>)");
    CHECK_EQ(removePerformerMappings(rem, {9}).signature(), L + "EditPerformerMappings(Sooloos.Broker.Api.PerformerMappingEdit, Base.ResultCallback)");
    CHECK_EQ(removeWorkMappings(rem, {9}).signature(), L + "EditWorkMappings(Sooloos.Broker.Api.WorkMappingEdit, Base.ResultCallback)");
    CHECK_EQ(addGenreMapping(rem, "Rock", std::string("Pop/Rock")).signature(),
             L + "EditGenreMappings(Sooloos.Broker.Api.GenreMappingEdit, Base.ResultCallback)");
    CHECK_EQ(genreQuery(rem, prof, "en").signature(),
             L + "GenreQuery(System.Sooid, Sooloos.Broker.Api.GenreQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.GenreLite>>)");
    CHECK_EQ(creditRoleQuery(rem, prof, "").signature(),
             L + "CreditRoleQuery(System.Sooid, Sooloos.Broker.Api.CreditRoleQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.CreditRoleLite>>)");
    CHECK_EQ(performerQuery(rem, prof, "x", false, {"en"}).signature(),
             L + "PerformerQuery(System.Sooid, Sooloos.Broker.Api.PerformerQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.PerformerLite>>)");
    CHECK_EQ(textQuery(rem, "Place", prof, "x").signature(),
             L + "PlaceQuery(System.Sooid, Sooloos.Broker.Api.PlaceQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.PlaceLite>>)");
    CHECK_EQ(textQuery(rem, "Country", prof, "x").signature(),
             L + "CountryQuery(System.Sooid, Sooloos.Broker.Api.CountryQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.CountryLite>>)");
    CHECK_EQ(textQuery(rem, "Label", prof, "x").signature(),
             L + "LabelQuery(System.Sooid, Sooloos.Broker.Api.LabelQueryCriteria, Base.ResultCallback<Sooloos.Broker.Api.Query<Sooloos.Broker.Api.LabelLite>>)");
    CHECK_EQ(imagesAddImage("ab").signature(), "Sooloos.Broker.Api.Images::AddImage(System.Byte[], Base.ResultCallback<Sooloos.Broker.Api.Image>)");
    CHECK_EQ(metadataAutomaticSearch({}, {}).signature(),
             M + "AutomaticSearch(System.Collections.Generic.IEnumerable<System.Collections.Generic.IList<int>>, "
                 "System.Collections.Generic.IEnumerable<System.Collections.Generic.IDictionary<string, string>>, "
                 "Base.ResultCallback<Sooloos.Broker.Api.MetadataSearchResult>)");
    CHECK_EQ(metadataUserSearch("a", std::nullopt).signature(),
             M + "UserSearch(string, string, Base.ResultCallback<Sooloos.Broker.Api.MetadataSearchResult>)");
    CHECK_EQ(metadataGetMatchingEditions(5, {}).signature(),
             M + "GetMatchingEditions(long, System.Collections.Generic.IEnumerable<System.Collections.Generic.IDictionary<string, string>>, "
                 "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.MatchingEdition>>)");
    CHECK_EQ(getAlbumTrackLitesIncludingHidden(7).signature(),
             L + "GetAlbumTrackLitesIncludingHidden(Sooloos.Broker.Api.AlbumBase, "
                 "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.TrackLite>>)");
    CHECK_EQ(getExtendedTrackInfoIds({1}, 1).signature(),
             L + "GetExtendedTrackInfo(System.Collections.Generic.IEnumerable<long>, Sooloos.Broker.Api.ExtendedTrackInfoIntent, "
                 "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.ExtendedTrackInfo>>)");
    CHECK_EQ(fileSearch(rem, "x", 100).signature(),
             L + "FileSearch(Sooloos.Broker.Api.FileSearchParameters, int, "
                 "Base.ResultCallback<System.Collections.Generic.IList<Sooloos.Broker.Api.FileSearchResult>>)");
    CHECK_EQ(libraryEditParts(rem, {}).signature(), L + "Edit(Sooloos.Broker.Api.LibraryEdit, Base.ResultCallback)");
}

// EditRefUnit.Save / EditValUnit.Save / EditListUnit.Save, fields in property-id order as the adapters write them.
TEST_CASE(editUnitBytes)
{
    Connection conn;
    Remoting rem(conn);
    // Optional string, custom "Ab": ClearBaseValue(1) true, ClearEdits(2), EditValue(5).
    CHECK_EQ(body(optionalRefSave(rem, "string", {Choice::Edit, Value(std::string("Ab"))})), std::string("0101" "0201" "05024162" "00"));
    // Required string back to Roon's metadata: ClearEdits(1), PreferLocalValue(2) false.
    CHECK_EQ(body(requiredRefSave(rem, "string", {Choice::Meta, Value()})), std::string("0101" "0200" "00"));
    // Required string from the file: PreferLocalValue true + ClearEdits.
    CHECK_EQ(body(requiredRefSave(rem, "string", {Choice::File, Value()})), std::string("0101" "0201" "00"));
    // Artwork "Prefer best": ClearBaseValue false, ClearEdits, ClearPreferLocalValue(4).
    CHECK_EQ(body(optionalRefSave(rem, "Sooloos.Broker.Api.Image", {Choice::Base, Value()})), std::string("0100" "0201" "0401" "00"));
    // Artwork custom: the uploaded Image's object id as EditValue (Object: a ref).
    CHECK_EQ(body(optionalRefSave(rem, "Sooloos.Broker.Api.Image", {Choice::Edit, Value(uint64_t(901))})),
             std::string("0101" "0201" "058705" "00"));
    // Album type ExtendedPlay (5): NullableEnum = present + flexInt.
    CHECK_EQ(body(optionalValSave(rem, "Sooloos.Broker.Api.AlbumType", {Choice::Edit, Value(5)})), std::string("0101" "0201" "050105" "00"));
    // A bool back to the file's tag when both layers exist: PreferLocalValue(3) true; only one layer: none.
    CHECK_EQ(body(optionalValSave(rem, "bool", {Choice::File, Value(), true})), std::string("0100" "0201" "0301" "00"));
    CHECK_EQ(body(optionalValSave(rem, "bool", {Choice::File, Value(), false})), std::string("0100" "0201" "00"));
    // Track number 7 (EditRequiredVal<int>, NullableInt EditValue(4)).
    CHECK_EQ(body(requiredValSave(rem, "int", {Choice::Edit, Value(7)})), std::string("0401" "07" "00"));
    // Import date (EditRequiredVal<System.DateTime>, NullableDateTime: present + flexLong of the raw value).
    CHECK_EQ(body(requiredValSave(rem, "System.DateTime", {Choice::Edit, Value(uint64_t(5))})), std::string("040105" "00"));
    // Primary artist links: add performer 5, remove nothing (EditList<long>: LengthPrefixed lists, both written).
    CHECK_EQ(body(listSave(rem, "long", {longElement(5)}, {})), std::string("0201" "05020105" "060100" "00"));
    // Labels from the file: PreferLocalValue(3) between ClearEdits and the lists.
    CHECK_EQ(body(listSave(rem, "string", {stringElement("X")}, {}, true)), std::string("0201" "0301" "0503010158" "060100" "00"));
    // "Disable multi-part compositions on this album": the unit switched to Edit with no value (ClearBaseValue + ClearEdits).
    CHECK_EQ(body(optionalRefSave(rem, "Sooloos.Broker.Api.PerformanceGrouping", {Choice::Edit, Value()})), std::string("0101" "0201" "00"));
    // ManyAlbumEdit's tracks of an album: TrackEdit{TracksFromAlbumId (1, long?)} without a TrackId.
    CHECK_EQ(body(editStruct(rem, "TrackEdit", 0, {}, false, {{"TracksFromAlbumId", Value(uint64_t(7))}})), std::string("010107" "00"));
    // Revert: ClearEdits only.
    CHECK_EQ(body(clearEditsUnit(rem, "EditOptionalRef<string>")), std::string("0201" "00"));
    CHECK_EQ(body(clearEditsUnit(rem, "EditRequiredRef<string>")), std::string("0101" "00"));
    // CreditEdit{Performer(1) 5, Role(2) "Mix"}.
    CHECK_EQ(body(creditEdit(rem, 5, "Mix")), std::string("0105" "02034d6978" "00"));
}

TEST_CASE(editStructs)
{
    Connection conn;
    Remoting rem(conn);
    // AlbumEdit{AlbumId(1) 7, Title(3) ...}: the members sorted by property id whatever order they come in.
    const Bytes title = requiredRefSave(rem, "string", {Choice::Meta, Value()});
    const Bytes version = optionalRefSave(rem, "string", {Choice::Meta, Value()});
    const std::string a = body(editStruct(rem, "AlbumEdit", 7, {{"Version", version}, {"Title", title}}));
    CHECK(a.starts_with("0107" "03"));
    CHECK(a.find("03") < a.find("18"));   // Title (3) before Version (24)
    // The 2.75 AlbumEdit has Discs (31): a DiscEdit{MediaNumber 2, LinkEdit Identify, MemberAlbumId 9}.
    const Bytes disc = discEdit(rem, 2, {}, 0, uint64_t(9));
    CHECK_EQ(body(disc), std::string("0102" "050100" "060109" "00"));
    const std::string d = body(editStruct(rem, "AlbumEdit", 7, {{"Discs", listMember({disc})}}));
    CHECK(d.starts_with("0107" "1e"));   // Discs is property 30
    // Temporary ids: (n << 8) | 0x1F for performers, | 0x1E for albums, counting from 1 per type.
    const uint64_t p1 = newEditId("PerformerEdit"), p2 = newEditId("PerformerEdit"), a1 = newEditId("AlbumEdit");
    CHECK_EQ(p1 & 0xff, uint64_t(0x1F));
    CHECK_EQ(p2, p1 + 0x100);
    CHECK_EQ(a1 & 0xff, uint64_t(0x1E));
    // Track: the import date from the file creation time (a plain bool member after the units).
    const std::string t = body(editStruct(rem, "TrackEdit", 7, {}, false, {{"SetImportDateToFileCreationTime", true}}));
    CHECK_EQ(t, std::string("0207" "1401" "00"));
    // Hide (Genre null) and a mapping: GenreMapping{LocalGenre, Genre?}.
    CHECK(contains(toHex(addGenreMapping(rem, "Rock", std::nullopt).args), "0104526f636b00"));
    // Metadata::UserSearch(album, null artist).
    CHECK_EQ(metadataUserSearch("Ab", std::nullopt).args, Args().str("Ab").nullStr().data());
    // AutomaticSearch: IEnumerable<IList<int>> then IEnumerable<IDictionary<string,string>>, each element length-prefixed.
    CHECK_EQ(toHex(metadataAutomaticSearch({{150, 300}}, {{{"TITLE", "A"}}}).args),
             std::string("0701" "05" "02" "8116" "822c") + "0b01" "09" "01" "055449544c45" "0141");
}

HARNESS_MAIN()
