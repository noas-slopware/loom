// Calls for the "gap" features (library edits, hide, rescan, ratings, versions, history, Listen Later
// bulk, zone settings and device setup, Settings tabs, autocomplete, Essentials, concerts, radio
// feedback, live radio, Qobuz/KKBOX/nugs shelves), as pure builders like Calls.h: service, method,
// parameter types and argument bytes. Signatures are the TypeDirectory.cs strings of the client
// (docs: ~/.local/share/loom-re/reports/gap-calls.md); tst_intern checks each one byte for byte.
#pragma once

#include "Calls.h"

#include <QVariantMap>
#include <optional>

namespace loom::intern::calls {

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
    QVariant value;
    QVariant preferLocal;   // valid: PreferLocalValue = value (only when both layers exist)
};
inline EditUnit quickEdit(const QVariant &v) { return {EditUnit::Quick, v, {}}; }
inline EditUnit clearEdits() { return {EditUnit::ClearEdits, {}, {}}; }
inline EditUnit customEdit(const QVariant &v = {}) { return {EditUnit::Custom, v, {}}; }
inline EditUnit revertEdit() { return {EditUnit::Revert, {}, {}}; }

// EditOptionalVal<typeArg> ("bool" | "int" | "long"), EditOptionalRef<typeArg> ("string" | "Sooloos.NullDate" |
// "Sooloos.Broker.Api.AlbumLite"), EditRequiredRef<string>. A NullDate value is the nullDateValue() bytes,
// an AlbumLite value its object id.
QByteArray editOptionalValUnit(Remoting &rem, const QString &typeArg, const EditUnit &u);
QByteArray editOptionalRefUnit(Remoting &rem, const QString &typeArg, const EditUnit &u);
QByteArray editRequiredRefUnit(Remoting &rem, const EditUnit &u);
// EditList<string> as EditListUnit.Save writes it: ClearEdits + AddValues + RemoveValues.
QByteArray editStringListUnit(Remoting &rem, const QStringList &add, const QStringList &remove);
// Sooloos.NullDate as a struct member: integer(len) + integer(year << 16 | month << 8 | day); 0 = none.
QByteArray nullDateValue(int year, int month, int day);

using EditMember = std::pair<QString, QByteArray>;   // member name, pre-built unit
QByteArray albumEditStruct(Remoting &rem, quint64 albumId, const QList<EditMember> &members);
QByteArray trackEditStruct(Remoting &rem, quint64 trackId, const QList<EditMember> &members);
// Library::Edit(LibraryEdit, ResultCallback): Albums + Tracks lists.
Call libraryEdit(Remoting &rem, const QList<QByteArray> &albumEdits, const QList<QByteArray> &trackEdits);

// ---- 1 Hide / unhide ---------------------------------------------------------------------------------
// AlbumLite.AlbumId / TrackLite.TrackId. Albums go ten to a call, tracks a hundred (the client's batches).
QList<Call> hideAlbums(Remoting &rem, const QList<quint64> &albumIds, bool hide);
QList<Call> hideTracks(Remoting &rem, const QList<quint64> &trackIds, bool hide);

// ---- 2 Rescan / re-identify / re-analyze (method: ReScan | ReIdentify | ReAnalyze; baseType AlbumBase | TrackBase)
Call libraryRefsCall(const QString &method, const QString &baseType, const QList<quint64> &oids);

// ---- 3 Album rating and pick --------------------------------------------------------------------------
// Library::SetProfileRating(Sooid, AlbumBase, int? (null clears), ResultCallback).
Call setProfileRating(const QByteArray &profile, quint64 album, std::optional<int> halfStars);
// AlbumEdit.IsPick: on/off as a custom edit, or back to what Roon's metadata says.
Call albumPick(Remoting &rem, quint64 albumId, std::optional<bool> value);

// ---- 4 Album versions ---------------------------------------------------------------------------------
struct VersionAlbum {
    quint64 albumId = 0;   // AlbumLite.AlbumId
    quint64 oid = 0;       // the AlbumLite object (DuplicateOf.EditValue)
};
// All of `all` become versions of `primary`; primary itself is cleared. Group = primary is the first of the list.
Call versionsMakePrimary(Remoting &rem, const VersionAlbum &primary, const QList<VersionAlbum> &all);
Call versionsRemove(Remoting &rem, quint64 albumId);
Call getAlternateAlbumVersions(const QList<quint64> &albums);

// ---- 5 History ----------------------------------------------------------------------------------------
// Library::DeleteHistory(IEnumerable<HistoryPlayBase>): no callback. Never the Sooid / parameterless overloads.
Call deleteHistory(const QList<quint64> &plays);
Call moveHistory(const QList<quint64> &plays, quint64 profileOid);

// ---- 6 Listen Later bulk (typed overloads: refs of AlbumBase | TrackBase | PerformerBase) --------------
Call setListenLaterBulk(const QByteArray &profile, const QString &baseType, const QList<quint64> &oids, int state);

// ---- 7 Zone settings and device setup -------------------------------------------------------------------
Call zoneSetIconKey(const QString &key);
// <DeviceType>::BeginSetup(BeginSetupParameters{AvoidDisruption}, ResultCallback<AudioDeviceSetup>), deviceType
// the short type name of the Endpoint's device object ("RaatAudioDevice", "AudioDevice", ...).
Call beginSetup(Remoting &rem, const QString &deviceType, bool avoidDisruption);
Call setupSetAutoSleep(std::optional<int> seconds);
Call setupSetVolumeLimits(std::optional<double> hardMin, std::optional<double> hardMax, std::optional<double> soft);
Call setupSetProduct(quint64 product);
Call setupCommit();
Call setupAbort();
Call deviceDbGetProducts(Remoting &rem, const QString &textFilter);

// ---- 8 Pause all / mute all ----------------------------------------------------------------------------
Call zonePause();
Call endpointSetMute(bool mute);

// ---- 9 Settings tabs ---------------------------------------------------------------------------------
Call settingsSetMachineName(const QString &name);
Call settingsSetEnableSqueezebox(bool on);
Call settingsSetEnableServer(bool on);
Call settingsSetUpdateMode(int mode);   // UpdateMode: AutoCompatible 0, AutoAlways 1, AskAlways 2
Call transportSetSongcastSubnet(const QString &subnet);
Call transportAddHQPlayer(const QString &host);
Call settingsSetAnalysisSpeed(int speed);          // AnalysisSpeed: Off 0, Normal 1, Fast 2, Scheduled 3
Call settingsSetOnDemandAnalysisSpeed(int speed);
Call settingsSetParallelAnalysis(int cores);
Call settingsSetBackgroundWorkSchedule(int startSecondsAfterMidnight, int endSecondsAfterMidnight);
Call settingsSetBackgroundWorkSchedulingDisabled(bool disabled);
Call backupsGetRestoreItems(quint64 location);
Call backupsStartAutomaticNow(quint64 destination);
Call backupsStartImmediateNow(quint64 location);
Call libraryGetMaintenanceInfo();
Call libraryPerformMaintenance(Remoting &rem, bool deleted, bool unconfigured, bool disabled);
Call libraryGetSkippedFiles();
Call libraryGetSettingsInfo();
// LibrarySettingsEdit: only the members present in `changed` (bool or string, by the schema's member names).
Call libraryEditSettings(Remoting &rem, const QVariantMap &changed);

// ---- 11 Search autocomplete ---------------------------------------------------------------------------
Call unifiedAutocomplete(Remoting &rem, const QByteArray &profile, const QString &terms, int maxCount, bool includeHidden,
                         const QString &cancelKey, int timeoutMs);

// ---- 15 Essentials and concerts -----------------------------------------------------------------------
Call getArtistDrops(quint64 performerId, const QByteArray &profile);
Call setDiscoveryStripHidden(const QByteArray &profile, quint64 performer, bool hidden);
Call songkickArtistEvents(quint64 performerId);

// ---- 16 Radio feedback -------------------------------------------------------------------------------
Call swimFeedback(quint64 transportItem, const QString &key);
Call swimThumbsDown(quint64 transportItem);

// ---- 17 Metadata editors (read) ---------------------------------------------------------------------
Call getAlbumEditInfo(quint64 album);
Call getTrackEditInfo(quint64 track);

// ---- 18 Live Radio -------------------------------------------------------------------------------------
// BrowseChannels(Sooid, RadioBrowseCriteria, int? count, cb<DataList<Channel>>): Ordering Popular 0 | Location 1.
Call radioBrowseChannels(Remoting &rem, const QByteArray &profile, int ordering, std::optional<int> maxDistance,
                         const QStringList &languages, std::optional<int> count);
Call radioBrowseLanguages(Remoting &rem, const QByteArray &profile, int ordering, std::optional<int> maxDistance);
// ChannelQuery(Sooid, ChannelQueryCriteria{RequireIsPlayed, Ordering{LastPlayed, Descending}}, cb<Query<Channel>>).
Call radioRecentlyPlayed(Remoting &rem, const QByteArray &profile);
Call radioGetChannelData(const QByteArray &channelId);
// CreateOrEdit(ChannelData): the received ChannelData with only name / description / website / urls replaced.
Call radioEditStation(Remoting &rem, const QVariantMap &received, const QVariantMap &changes);

// ---- 20 Qobuz / KKBOX / nugs shelves -------------------------------------------------------------------
struct ShelfSpec {
    QString service;       // "Qobuz" | "KKBox" | "Nugs"
    QString method;
    QString element;       // "AlbumLite" | "Playlist" | "TrackLite" | "PerformerLite" | "NugsArtist"
    bool genreFilter = false;   // Qobuz: third parameter IList<string> filter_genre_ids
};
// nullopt for a method the table doesn't list.
std::optional<ShelfSpec> shelfSpec(const QString &service, const QString &method);
const QList<ShelfSpec> &allShelfSpecs();
// <Service>::<method>(int offset, int count[, IList<string> genres], ResultCallback<PartialList<element>>).
Call shelfCall(const ShelfSpec &spec, int offset, int count, const QStringList &genres);
// Qobuz::GetGenres(string parent, ResultCallback<IList<QobuzGenre>>); empty parent = top level.
Call qobuzGenres(const QString &parentId);

} // namespace loom::intern::calls
