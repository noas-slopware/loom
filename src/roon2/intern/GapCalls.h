// Calls for the "gap" features (library edits, hide, rescan, ratings, versions, history, Listen Later
// bulk, zone settings and device setup, Settings tabs, autocomplete, Essentials, concerts, radio
// feedback, live radio, Qobuz/KKBOX/nugs shelves), as pure builders like Calls.h: service, method,
// parameter types and argument bytes. Signatures are the TypeDirectory.cs strings of the client
// (docs: ~/.local/share/loom-re/reports/gap-calls.md); tst_intern checks each one byte for byte.
#pragma once

#include "Calls.h"

#include "base/Json.h"

#include <optional>

namespace loom::intern2::calls {

// ---- Library edit units (Roon.Client.Models.EditValUnit / EditRefUnit / EditListUnit.Save) ----------

// What one editable field of an AlbumEdit / TrackEdit carries.
//   Quick       EditValue only (hide: IsUserHidden.EditValue = true; "Make primary": DuplicateOf.EditValue = P).
//   ClearEdits  ClearEdits only (unhide: drops the user's edit).
//   Custom      the editor's "Edit" choice: ClearEdits + EditValue + ClearBaseValue (Optional types);
//               EditValue only (Required types). An invalid value leaves EditValue out (null).
//   Revert      the editor's "back to metadata/file": ClearEdits (+ ClearBaseValue false on Optional types).
struct EditUnit {
    enum Kind { None, Quick, ClearEdits, Custom, Revert };
    Kind kind = None;
    Value value;
    Value preferLocal;   // valid: PreferLocalValue = value (only when both layers exist)
};
inline EditUnit quickEdit(const Value &v) { return {EditUnit::Quick, v, {}}; }
inline EditUnit clearEdits() { return {EditUnit::ClearEdits, {}, {}}; }
inline EditUnit customEdit(const Value &v = {}) { return {EditUnit::Custom, v, {}}; }
inline EditUnit revertEdit() { return {EditUnit::Revert, {}, {}}; }

// EditOptionalVal<typeArg> ("bool" | "int" | "long"), EditOptionalRef<typeArg> ("string" | "Sooloos.NullDate" |
// "Sooloos.Broker.Api.AlbumLite"), EditRequiredRef<string>. A NullDate value is the nullDateValue() bytes,
// an AlbumLite value its object id.
Bytes editOptionalValUnit(Remoting &rem, const std::string &typeArg, const EditUnit &u);
Bytes editOptionalRefUnit(Remoting &rem, const std::string &typeArg, const EditUnit &u);
Bytes editRequiredRefUnit(Remoting &rem, const EditUnit &u);
// EditList<string> as EditListUnit.Save writes it: ClearEdits + AddValues + RemoveValues.
Bytes editStringListUnit(Remoting &rem, const std::vector<std::string> &add, const std::vector<std::string> &remove);
// Sooloos.NullDate as a struct member: integer(len) + integer(year << 16 | month << 8 | day); 0 = none.
Bytes nullDateValue(int year, int month, int day);

using EditMember = std::pair<std::string, Bytes>;   // member name, pre-built unit
Bytes albumEditStruct(Remoting &rem, uint64_t albumId, const std::vector<EditMember> &members);
Bytes trackEditStruct(Remoting &rem, uint64_t trackId, const std::vector<EditMember> &members);
// Library::Edit(LibraryEdit, ResultCallback): Albums + Tracks lists.
Call libraryEdit(Remoting &rem, const std::vector<Bytes> &albumEdits, const std::vector<Bytes> &trackEdits);

// ---- 1 Hide / unhide ---------------------------------------------------------------------------------
// AlbumLite.AlbumId / TrackLite.TrackId. Albums go ten to a call, tracks a hundred (the client's batches).
std::vector<Call> hideAlbums(Remoting &rem, const Oids &albumIds, bool hide);
std::vector<Call> hideTracks(Remoting &rem, const Oids &trackIds, bool hide);

// ---- 2 Rescan / re-identify / re-analyze (method: ReScan | ReIdentify | ReAnalyze; baseType AlbumBase | TrackBase)
Call libraryRefsCall(const std::string &method, const std::string &baseType, const Oids &oids);

// ---- 3 Album rating and pick --------------------------------------------------------------------------
// Library::SetProfileRating(Sooid, AlbumBase, int? (null clears), ResultCallback).
Call setProfileRating(const Bytes &profile, uint64_t album, std::optional<int> halfStars);
// AlbumEdit.IsPick: on/off as a custom edit, or back to what Roon's metadata says.
Call albumPick(Remoting &rem, uint64_t albumId, std::optional<bool> value);

// Library::SetProfilePlayCount(Sooid, TrackBase, int? (null: the recorded plays again), ResultCallback).
Call setProfilePlayCount(const Bytes &profile, uint64_t track, std::optional<int> plays);
// Library::CopyAlbumEdits(AlbumBase from, AlbumBase to, ResultCallback<IList<string>>): the members it copied.
Call copyAlbumEdits(uint64_t from, uint64_t to);
// Library::ExportMaintenanceAlbums(ResultCallback<DumpToExcelResult>).
Call exportMaintenanceAlbums();
// Library::SetAuxFilePreview(AuxFile, byte[], ResultCallback): the first page of a document as a JPEG.
Call setAuxFilePreview(uint64_t auxFile, const Bytes &jpeg);
// Library::GetTrackLites / GetPerformerLites (IEnumerable<long>), GetAlbumLite(long).
Call getTrackLitesById(const std::vector<uint64_t> &trackIds);
Call getPerformerLitesById(const std::vector<uint64_t> &performerIds);
Call getAlbumLiteById(uint64_t albumId);

// ---- Continue Listening (Transport, Settings). `zoneId`: a ZoneId in hex, "" for none; `startedAt`: DateTime.ToBinary() ----
Call getContinueListening(const Bytes &profile, const std::string &askingZoneId);
Call playContinueListening(uint64_t zone, const Bytes &profile, const std::string &sessionZoneId);
Call dismissContinueListening(const Bytes &profile, const std::string &zoneId, uint64_t startedAt);
Call settingsSetContinueListeningEnabled(bool on);
// Locations::SnoozeStorageIssue(string issueKey).
Call locationsSnoozeStorageIssue(const std::string &key);

// ---- 4 Album versions ---------------------------------------------------------------------------------
struct VersionAlbum {
    uint64_t albumId = 0;   // AlbumLite.AlbumId
    uint64_t oid = 0;       // the AlbumLite object (DuplicateOf.EditValue)
};
// All of `all` become versions of `primary`; primary itself is cleared. Group = primary is the first of the list.
Call versionsMakePrimary(Remoting &rem, const VersionAlbum &primary, const std::vector<VersionAlbum> &all);
Call versionsRemove(Remoting &rem, uint64_t albumId);
Call getAlternateAlbumVersions(const Oids &albums);

// ---- 5 History ----------------------------------------------------------------------------------------
// Library::DeleteHistory(IEnumerable<HistoryPlayBase>): no callback. Never the Sooid / parameterless overloads.
Call deleteHistory(const Oids &plays);
Call moveHistory(const Oids &plays, uint64_t profileOid);

// ---- 6 Listen Later bulk (typed overloads: refs of AlbumBase | TrackBase | PerformerBase) --------------
Call setListenLaterBulk(const Bytes &profile, const std::string &baseType, const Oids &oids, int state);

// ---- 7 Zone settings and device setup -------------------------------------------------------------------
Call zoneSetIconKey(const std::string &key);
// <DeviceType>::BeginSetup(BeginSetupParameters{AvoidDisruption}, ResultCallback<AudioDeviceSetup>), deviceType
// the short type name of the Endpoint's device object ("RaatAudioDevice", "AudioDevice", ...).
Call beginSetup(Remoting &rem, const std::string &deviceType, bool avoidDisruption);
Call setupSetAutoSleep(std::optional<int> seconds);
Call setupSetVolumeLimits(std::optional<double> hardMin, std::optional<double> hardMax, std::optional<double> soft);
Call setupSetProduct(uint64_t product);
Call setupCommit();
Call setupAbort();
Call deviceDbGetProducts(Remoting &rem, const std::string &textFilter);

// ---- 8 Pause all / mute all ----------------------------------------------------------------------------
Call zonePause();
Call endpointSetMute(bool mute);

// ---- 9 Settings tabs ---------------------------------------------------------------------------------
Call settingsSetMachineName(const std::string &name);
Call settingsSetEnableSqueezebox(bool on);
Call settingsSetEnableServer(bool on);
Call settingsSetUpdateMode(int mode);   // UpdateMode: AutoCompatible 0, AutoAlways 1, AskAlways 2
Call transportSetSongcastSubnet(const std::string &subnet);
Call transportAddHQPlayer(const std::string &host);
Call settingsSetAnalysisSpeed(int speed);          // AnalysisSpeed: Off 0, Normal 1, Fast 2, Scheduled 3
Call settingsSetOnDemandAnalysisSpeed(int speed);
Call settingsSetParallelAnalysis(int cores);
Call settingsSetBackgroundWorkSchedule(int startSecondsAfterMidnight, int endSecondsAfterMidnight);
Call settingsSetBackgroundWorkSchedulingDisabled(bool disabled);
Call backupsGetRestoreItems(uint64_t location);
Call backupsStartAutomaticNow(uint64_t destination);
Call backupsStartImmediateNow(uint64_t location);
Call libraryGetMaintenanceInfo();
Call libraryPerformMaintenance(Remoting &rem, bool deleted, bool unconfigured, bool disabled);
Call libraryGetSkippedFiles();
Call libraryGetSettingsInfo();
// LibrarySettingsEdit: only the members present in `changed` (an IPC object of bool or string
// values, by the schema's member names).
Call libraryEditSettings(Remoting &rem, const loom::base::Json &changed);

// ---- 11 Search autocomplete ---------------------------------------------------------------------------
Call unifiedAutocomplete(Remoting &rem, const Bytes &profile, const std::string &terms, int maxCount, bool includeHidden,
                         const std::string &cancelKey, int timeoutMs);

// ---- 15 Essentials and concerts -----------------------------------------------------------------------
Call getArtistDrops(uint64_t performerId, const Bytes &profile);
Call setDiscoveryStripHidden(const Bytes &profile, uint64_t performer, bool hidden);
Call songkickArtistEvents(uint64_t performerId);

// ---- 16 Radio feedback -------------------------------------------------------------------------------
Call swimFeedback(uint64_t transportItem, const std::string &key);
Call swimThumbsDown(uint64_t transportItem);

// ---- 17 Metadata editors (read) ---------------------------------------------------------------------
Call getAlbumEditInfo(uint64_t album);
Call getTrackEditInfo(uint64_t track);

// ---- 18 Live Radio -------------------------------------------------------------------------------------
// BrowseChannels(Sooid, RadioBrowseCriteria, int? count, cb<DataList<Channel>>): Ordering Popular 0 | Location 1.
Call radioBrowseChannels(Remoting &rem, const Bytes &profile, int ordering, std::optional<int> maxDistance,
                         const std::vector<std::string> &languages, std::optional<int> count);
Call radioBrowseLanguages(Remoting &rem, const Bytes &profile, int ordering, std::optional<int> maxDistance);
// ChannelQuery(Sooid, ChannelQueryCriteria{RequireIsPlayed, Ordering{LastPlayed, Descending}}, cb<Query<Channel>>).
Call radioRecentlyPlayed(Remoting &rem, const Bytes &profile);
Call radioGetChannelData(const Bytes &channelId);
// CreateOrEdit(ChannelData): the received ChannelData (the graph's decoded map) with only name /
// description / website / location / frequency / band / languages / urls replaced from `changes`
// (keys are the ChannelData member names); the caller sets or drops Image in `received`.
Call radioEditStation(Remoting &rem, const ValueMap &received, const loom::base::Json &changes);

// ---- 20 Qobuz / KKBOX / nugs / TIDAL shelves -----------------------------------------------------------
struct ShelfSpec {
    std::string service;       // "Qobuz" | "KKBox" | "Nugs" | "Tidal"
    std::string method;
    std::string element;       // "AlbumLite" | "Playlist" | "TrackLite" | "PerformerLite" | "NugsArtist"
    bool genreFilter = false;  // Qobuz: third parameter IList<string> filter_genre_ids
};
// nullopt for a method the table doesn't list.
std::optional<ShelfSpec> shelfSpec(const std::string &service, const std::string &method);
const std::vector<ShelfSpec> &allShelfSpecs();
// <Service>::<method>(int offset, int count[, IList<string> genres], ResultCallback<PartialList<element>>).
Call shelfCall(const ShelfSpec &spec, int offset, int count, const std::vector<std::string> &genres);
// Qobuz::GetGenres(string parent, ResultCallback<IList<QobuzGenre>>); empty parent = top level.
Call qobuzGenres(const std::string &parentId);

} // namespace loom::intern2::calls
