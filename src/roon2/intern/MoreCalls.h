// Calls for the third batch of loomd work (docs/ipc-protocol.md "Browser views", "Displays", "Queue tags and export",
// "Alerts", "Discover"), as pure builders like Calls.h / GapCalls.h: service, method, parameter types and argument
// bytes. Signatures are the TypeDirectory.cs strings of the client; tst_intern checks each one byte for byte.
#pragma once

#include "Calls.h"

#include <optional>
#include <string>
#include <string_view>

namespace loom::intern2::calls {

// ---- Library browsers: Focus info, "Play everything in view" --------------------------------------------------------
// Library::Get<Kind>QueryInfo(Sooid, <Kind>QueryCriteria, ResultCallback<<Kind>QueryInfo>), kind: Album | Performer | Track | Work | History.
// `criteria` is the pre-built <Kind>QueryCriteria struct (buildStruct).
Call getQueryInfo(const std::string &kind, const Bytes &profile, const Bytes &criteria);
// <Kind>QueryInfo::Dispose() (no callback), kind as above.
Call disposeQueryInfo(const std::string &kind);
// Transport::Play<Kind>Query(Zone, Sooid, PlayParameters, <Kind>QueryCriteria, ResultCallback<PlayFeedback>), kind: Album | Track |
// Performer | Composer (takes a PerformerQueryCriteria) | Work. `how`: now | shuffle | next | queue.
Call playQuery(Remoting &rem, const std::string &kind, uint64_t zone, const Bytes &profile, const std::string &how, const Bytes &criteria);
// Transport::PlaySwim(Zone, Sooid, SwimParameters, ResultCallback<PlayFeedback>) with a <Kind>Criteria seed ("Start radio" on a
// view; kind: Album | Track | Performer | Composer | Work). The Core turns SwimParameters.<Kind>Criteria into a SwimMediaSpec
// (Roon.Broker.Music/Module.cs); no client script call site was found, so this one is inferred.
Call playViewRadio(Remoting &rem, const std::string &kind, uint64_t zone, const Bytes &profile, const Bytes &brokerId,
                   const Bytes &criteria, bool includeHidden);

// ---- Displays ------------------------------------------------------------------------------------------------------
Call zoneDisplaySetName(const std::string &name);
Call zoneDisplayAddAutomaticZone(uint64_t zone);
Call zoneDisplayRemoveAutomaticZone(uint64_t zone);
Call zoneDisplaySetIsEnabled(bool on);
Call zoneDisplaySetEnableLyrics(bool on);

// ---- Export ----------------------------------------------------------------------------------------------------------
// Library::GetTrackExportInfoForTracks(IEnumerable<TrackBase>, ResultCallback<IList<TrackExportInfo>>) (a read).
Call getTrackExportInfoForTracks(const Oids &tracks);
// Library::GetTrackExportInfoFor<what>(IEnumerable<base>, ResultCallback<IList<TrackExportInfo>>), what / base: Tracks / TrackBase,
// Albums / AlbumBase, Performers / PerformerBase, Composers / PerformerBase, Works / WorkBase, Performances / PerformanceBase
// (Roon.Client.Models.Export: the item menu's Export...).
Call getTrackExportInfoFor(const std::string &what, const Oids &items);

// ---- Item menus ------------------------------------------------------------------------------------------------------
// Library::ReportJunkContent(IList<AlbumBase>, ResultCallback) ("Report Junk Content").
Call reportJunkContent(const Oids &albums);
// Library::SetMainImage(AlbumBase, AuxFileBase, ResultCallback) ("Set as album cover").
Call setMainImage(uint64_t album, uint64_t auxFile);
// Radio::AddToLibrary / RemoveFromLibrary(IList<Channel>, ResultCallback) (a live radio station's Add to / Remove from library).
Call radioLibrary(bool add, const Oids &channels);
// The file name part Roon's ExportTrack writes: Roon.Client.Models.ExportUtils.CleanPathComponent (letters, digits and
// "()[]{}_, -.&'" stay, the rest becomes "_"; at most 70 characters; trimmed of spaces and dots).
// "Character" is what QChar was: one UTF-16 unit, so a code point outside the BMP (two surrogates, neither a letter nor a
// digit) becomes "__", and the 70 count is in UTF-16 units.
std::string exportCleanPath(std::string_view text);
// ExportTrack._ComputeOutputPath without the "make the folder name unique" step (that one needs the destination):
// "<album artist>/<album>[ (<version>)]/<[<disc>-]NN title><.mqa>.<extension of the source file>", NFC-normalised.
// The Qt version told a null QString from an empty one for the three names: nullopt is the null one ("Unknown Artist" /
// "Unknown Album" / "Unknown Title"), an empty string stays empty. A plain std::string converts to a non-null one.
// Its two halves: the album folder "<album artist>/<album>[ (<version>)]" before ExportUtils.MakePathUnique, and the
// file name "<[<disc>-]NN title><.mqa>.<extension>" (neither NFC-normalised: _ComputeOutputPath normalises the joined path).
std::string exportOutputDir(const std::optional<std::string> &albumArtist, const std::optional<std::string> &album,
                            const std::string &albumVersion);
std::string exportOutputFile(const std::optional<std::string> &title, int trackNumber, int mediaNumber, bool mqa,
                             const std::string &sourcePath);
std::string exportOutputPath(const std::optional<std::string> &albumArtist, const std::optional<std::string> &album,
                             const std::string &albumVersion, const std::optional<std::string> &title, int trackNumber,
                             int mediaNumber, bool mqa, const std::string &sourcePath);

// ---- Discover and Home statistics ------------------------------------------------------------------------------------
// Library::GetDiscoverData(GetDiscoverDataParameters{ProfileId, BirthYear, MaxCount}, ResultCallback<DiscoverResult>).
Call getDiscoverData(Remoting &rem, const Bytes &profile, int birthYear, int maxCount);
// DiscoverResult::Dispose() (no callback).
Call discoverResultDispose();
// Library::GetProfileStats(Profile, string period, ResultCallback<ProfileStats>) and ProfileStats::Discard() (no callback).
Call getProfileStats(uint64_t profileObject, const std::string &period);
Call profileStatsDiscard();

// ---- Share link, Essentials settings ---------------------------------------------------------------------------------
// Sharing::GetShareLink(Sooid, AlbumBase | TrackBase | PerformerBase, ResultCallback<string>); baseType as in favoriteOrBan.
Call getShareLink(const Bytes &profile, const std::string &baseType, uint64_t item);
// Library::ShowDiscoveryStripForAllPerformers(Sooid, ResultCallback) / GetHiddenDiscoveryStripCount(Sooid, ResultCallback<int>).
Call showDiscoveryStripForAll(const Bytes &profile);
Call getHiddenDiscoveryStripCount(const Bytes &profile);

// ---- Daily mixes -----------------------------------------------------------------------------------------------------
// Mix::GetItems(ResultCallback<DataList<MixItem>>) (a read; each MixItem has Tracks: DataList<TrackLite>).
Call mixGetItems();

} // namespace loom::intern2::calls
