// Calls of Roon's editors and merges (batch 8 / 14 of docs/roon-parity.md): the single album / track / artist /
// composition editors with every field, per-field revert, credits, created artists, images, discs; un-merge and genre
// mappings; the pickers' queries; the metadata wizard, disc identify and the track grouping editor (albumizer).
// Pure builders like GapCalls.h. Unit saves follow Roon.Client.Models.EditRefUnit / EditValUnit / EditListUnit.Save
// byte for byte (members in schema order, as the client adapters write them); signatures are TypeDirectory.cs's.
#pragma once

#include "Calls.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace loom::intern2::calls {

// ---- one field of an editor ---------------------------------------------------------------------------------

// Roon.Client.Models.EditUnitChoice as the editor offers it: the user's value, Roon's metadata, the file's tag, or
// "Prefer best" (Base: only image units, ImageEditUnit(canbase: true)).
enum class Choice { Edit, Meta, File, Base };
// "edit" | "meta" | "file" | "base"; anything else is Edit.
Choice choiceOf(const std::string &s);
const char *choiceName(Choice c);

struct UnitSave {
    Choice pref = Choice::Edit;
    Value value;               // Edit: the value (invalid = none); a ref is its oid, a struct / NullDate pre-serialized bytes
    bool bothLayers = true;    // EditValUnit only: PreferLocalValue is written only when the field has a file and a metadata layer
};

// typeArg is the closed type's argument as the catalog spells it: "string", "Sooloos.NullDate", "int", "long", "bool",
// "System.DateTime", "Sooloos.Broker.Api.AlbumType", "Sooloos.Broker.Api.Image", ...
// EditRefUnit.Save(EditRequiredRef<T>): File -> PreferLocalValue true, Meta -> false, Base -> ClearPreferLocalValue;
// not Edit -> ClearEdits; Edit -> EditValue.
Bytes requiredRefSave(Remoting &rem, const std::string &typeArg, const UnitSave &u);
// EditRefUnit.Save(EditOptionalRef<T>): the same preference members, ClearEdits always, EditValue on Edit,
// ClearBaseValue = (Edit).
Bytes optionalRefSave(Remoting &rem, const std::string &typeArg, const UnitSave &u);
// EditValUnit.Save(EditRequiredVal<T>) / (EditOptionalVal<T>): like the Ref ones, but PreferLocalValue only when the
// field has both layers and no Base choice.
Bytes requiredValSave(Remoting &rem, const std::string &typeArg, const UnitSave &u);
Bytes optionalValSave(Remoting &rem, const std::string &typeArg, const UnitSave &u);
// EditListUnit.Save: ClearEdits, AddValues, RemoveValues (pre-serialized elements), PreferLocalValue for a list that
// is not add/remove-only (labels: File true, Meta false).
Bytes listSave(Remoting &rem, const std::string &typeArg, const std::vector<Bytes> &adds, const std::vector<Bytes> &removes,
               std::optional<bool> preferLocal = std::nullopt);
// The revert dialogs (RevertAlbumEdit / RevertTrackEdit / RevertPerformerEdit / RevertWorkEdit): ClearEdits only.
// closedType without the namespace: "EditOptionalRef<string>", "EditList<long>", "EditRequiredVal<int>", ...
Bytes clearEditsUnit(Remoting &rem, const std::string &closedType);

// List elements.
Bytes stringElement(const std::string &s);
Bytes longElement(uint64_t v);
Bytes refElement(uint64_t oid);
Bytes creditEdit(Remoting &rem, uint64_t performerId, const std::string &role);   // CreditEdit{Performer, Role}

// ---- the edit structs ---------------------------------------------------------------------------------------

using Member = std::pair<std::string, Bytes>;   // member name, pre-built unit (or any pre-serialized member)
// <Type>Edit{<idMember>: id, members..., ClearMetadataEdits?} with the members in schema order.
// type: "AlbumEdit" (AlbumId) | "TrackEdit" (TrackId) | "PerformerEdit" (PerformerId) | "WorkEdit" (WorkId).
// extra: plain members (TrackEdit.SetImportDateToFileCreationTime, TracksFromAlbumId, ...).
Bytes editStruct(Remoting &rem, const std::string &type, uint64_t id, const std::vector<Member> &members,
                 bool clearMetadataEdits = false, const Fields &extra = {});
// The temporary ids the client gives a new object (Roon.Broker.Api.<Type>Edit constructors): (n << 8) | tag, tag 0x1E
// albums, 0x1F performers, 0x20 works, 0x21 performances. n counts per type and per process, from 1.
uint64_t newEditId(const std::string &type);
// DiscEdit{MediaNumber, Title, ReleaseDate, Image, LinkEdit (DiscLinkEdit Identify 0 / Deny 1 / Revert 2), MemberAlbumId}.
Bytes discEdit(Remoting &rem, int mediaNumber, const std::vector<Member> &members, std::optional<int> linkEdit,
               std::optional<uint64_t> memberAlbumId);
// An IList<...> struct member of pre-serialized elements (AlbumEdit.Discs, LibraryEdit lists).
Bytes listMember(const std::vector<Bytes> &elements);

struct LibraryEditParts {
    std::vector<Bytes> performers, albums, tracks, works;
};
// Library::Edit(LibraryEdit, ResultCallback): the lists that have something, in schema order.
Call libraryEditParts(Remoting &rem, const LibraryEditParts &p);

// ---- editor reads -------------------------------------------------------------------------------------------
Call getAlbumEditInfoV2(Remoting &rem, uint64_t album, const std::vector<std::string> &languages);
Call getPerformerEditInfo(uint64_t performer);
Call getPerformerEditInfoV2(Remoting &rem, uint64_t performer, const std::vector<std::string> &languages);
Call getWorkEditInfo(uint64_t work);

// ---- un-merge and genre mappings (Settings > Library) --------------------------------------------------------
Call getPerformerMappingEditInfo();
Call getWorkMappingEditInfo();
Call getGenreMappingEditInfo();
// brooexposure_BROKERLibrary.method_remove_performer_mappings / remove_work_mappings: RemoveMappings = the sources.
Call removePerformerMappings(Remoting &rem, const Oids &sources);
Call removeWorkMappings(Remoting &rem, const Oids &sources);
// RootBase.method_add_genre_mapping / remove_genre_mapping: one GenreMapping{LocalGenre, Genre} (Genre null = hidden).
Call addGenreMapping(Remoting &rem, const std::string &fileGenre, const std::optional<std::string> &genre);
Call removeGenreMapping(Remoting &rem, const std::string &fileGenre, const std::optional<std::string> &genre);

// ---- pickers ------------------------------------------------------------------------------------------------
// RootBase.method_get_genres_tree: GenreQuery(profile, GenreQueryCriteria{UiLanguage, Ordering Relevance,
// RequireDirectlyInUse false, MaximumLevel 255}): the editors' genre focus (populate_default_genre_focus, then the edit
// dialogs' override).
Call genreQuery(Remoting &rem, const Bytes &profile, const std::string &uiLanguage);
// CreditRoleBrowser: CreditRoleQuery(profile, {Ordering{Precedence}, TextFilter, IncludeUnreferenced true}).
Call creditRoleQuery(Remoting &rem, const Bytes &profile, const std::string &filter);
// PerformerQuery(profile, {TextFilter, IncludeHidden, LanguagePreferences}).
Call performerQuery(Remoting &rem, const Bytes &profile, const std::string &filter, bool includeHidden,
                    const std::vector<std::string> &languages);
// PlaceBrowser / CountryBrowser / LabelBrowser: <What>Query(profile, {TextFilter}); what: Place | Country | Label.
Call textQuery(Remoting &rem, const std::string &what, const Bytes &profile, const std::string &filter);

// ---- images -------------------------------------------------------------------------------------------------
// Images::AddImage(byte[], ResultCallback<Image>) on the Images service: the uploaded bytes come back as an Image.
Call imagesAddImage(const Bytes &data);

// ---- metadata wizard, disc identify, albumizer ----------------------------------------------------------------
using TagDict = std::vector<std::pair<std::string, std::string>>;   // one file's clean tags, in order
// Metadata::AutomaticSearch(IEnumerable<IList<int>> tocs, IEnumerable<IDictionary<string,string>> files, cb).
Call metadataAutomaticSearch(const std::vector<std::vector<int>> &tocs, const std::vector<TagDict> &files);
// Metadata::UserSearch(string album, string artist, cb): artist may be null.
Call metadataUserSearch(const std::string &album, const std::optional<std::string> &artist);
// Metadata::GetMatchingEditions(long albumid, IEnumerable<IDictionary<string,string>> files, cb<IList<MatchingEdition>>).
Call metadataGetMatchingEditions(uint64_t metadataAlbumId, const std::vector<TagDict> &files);
Call getAlbumTrackLitesIncludingHidden(uint64_t album);
Call getAlbumTrackLites(uint64_t album);
// GetExtendedTrackInfo(IEnumerable<long> trackIds, ExtendedTrackInfoIntent (Raw 1), cb<IList<ExtendedTrackInfo>>).
Call getExtendedTrackInfoIds(const std::vector<uint64_t> &trackIds, int intent);
// GetExtendedTrackInfo(IEnumerable<TrackBase>, ExtendedTrackInfoIntent, cb): AlbumizerSession's overload.
Call getExtendedTrackInfoRefs(const Oids &tracks, int intent);
// Library::FileSearch(FileSearchParameters{TextFilter, TextFilterMatchesTags, TextFilterMatchesUserVisiblePath}, int count,
// cb<IList<FileSearchResult>>) (AlbumizerSession.FileSearch; the dialog asks for 5000).
Call fileSearch(Remoting &rem, const std::string &text, int count);

} // namespace loom::intern2::calls
