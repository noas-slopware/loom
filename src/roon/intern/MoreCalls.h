// Calls for the third batch of loomd work (docs/ipc-protocol.md "Browser views", "Displays", "Queue tags and export",
// "Alerts", "Discover"), as pure builders like Calls.h / GapCalls.h: service, method, parameter types and argument
// bytes. Signatures are the TypeDirectory.cs strings of the client; tst_intern checks each one byte for byte.
#pragma once

#include "Calls.h"

namespace loom::intern::calls {

// ---- Library browsers: Focus info, "Play everything in view" --------------------------------------------------------
// Library::Get<Kind>QueryInfo(Sooid, <Kind>QueryCriteria, ResultCallback<<Kind>QueryInfo>), kind: Album | Performer | Track | Work | History.
// `criteria` is the pre-built <Kind>QueryCriteria struct (buildStruct).
Call getQueryInfo(const QString &kind, const QByteArray &profile, const QByteArray &criteria);
// <Kind>QueryInfo::Dispose() (no callback), kind as above.
Call disposeQueryInfo(const QString &kind);
// Transport::Play<Kind>Query(Zone, Sooid, PlayParameters, <Kind>QueryCriteria, ResultCallback<PlayFeedback>), kind: Album | Track |
// Performer | Composer (takes a PerformerQueryCriteria) | Work. `how`: now | shuffle | next | queue.
Call playQuery(Remoting &rem, const QString &kind, quint64 zone, const QByteArray &profile, const QString &how, const QByteArray &criteria);
// Transport::PlaySwim(Zone, Sooid, SwimParameters, ResultCallback<PlayFeedback>) with a <Kind>Criteria seed ("Start radio" on a
// view; kind: Album | Track | Performer | Composer | Work). The Core turns SwimParameters.<Kind>Criteria into a SwimMediaSpec
// (Roon.Broker.Music/Module.cs); no client script call site was found, so this one is inferred.
Call playViewRadio(Remoting &rem, const QString &kind, quint64 zone, const QByteArray &profile, const QByteArray &brokerId,
                   const QByteArray &criteria, bool includeHidden);

// ---- Displays ------------------------------------------------------------------------------------------------------
Call zoneDisplaySetName(const QString &name);
Call zoneDisplayAddAutomaticZone(quint64 zone);
Call zoneDisplayRemoveAutomaticZone(quint64 zone);
Call zoneDisplaySetIsEnabled(bool on);
Call zoneDisplaySetEnableLyrics(bool on);

// ---- Export ----------------------------------------------------------------------------------------------------------
// Library::GetTrackExportInfoForTracks(IEnumerable<TrackBase>, ResultCallback<IList<TrackExportInfo>>) (a read).
Call getTrackExportInfoForTracks(const QList<quint64> &tracks);
// The file name part Roon's ExportTrack writes: Roon.Client.Models.ExportUtils.CleanPathComponent (letters, digits and
// "()[]{}_, -.&'" stay, the rest becomes "_"; at most 70 characters; trimmed of spaces and dots).
QString exportCleanPath(const QString &text);
// ExportTrack._ComputeOutputPath without the "make the folder name unique" step (that one needs the destination):
// "<album artist>/<album>[ (<version>)]/<[<disc>-]NN title><.mqa>.<extension of the source file>", NFC-normalised.
QString exportOutputPath(const QString &albumArtist, const QString &album, const QString &albumVersion, const QString &title, int trackNumber,
                         int mediaNumber, bool mqa, const QString &sourcePath);

// ---- Discover and Home statistics ------------------------------------------------------------------------------------
// Library::GetDiscoverData(GetDiscoverDataParameters{ProfileId, BirthYear, MaxCount}, ResultCallback<DiscoverResult>).
Call getDiscoverData(Remoting &rem, const QByteArray &profile, int birthYear, int maxCount);
// DiscoverResult::Dispose() (no callback).
Call discoverResultDispose();
// Library::GetProfileStats(Profile, string period, ResultCallback<ProfileStats>) and ProfileStats::Discard() (no callback).
Call getProfileStats(quint64 profileObject, const QString &period);
Call profileStatsDiscard();

// ---- Share link, Essentials settings ---------------------------------------------------------------------------------
// Sharing::GetShareLink(Sooid, AlbumBase | TrackBase | PerformerBase, ResultCallback<string>); baseType as in favoriteOrBan.
Call getShareLink(const QByteArray &profile, const QString &baseType, quint64 item);
// Library::ShowDiscoveryStripForAllPerformers(Sooid, ResultCallback) / GetHiddenDiscoveryStripCount(Sooid, ResultCallback<int>).
Call showDiscoveryStripForAll(const QByteArray &profile);
Call getHiddenDiscoveryStripCount(const QByteArray &profile);

// ---- Daily mixes -----------------------------------------------------------------------------------------------------
// Mix::GetItems(ResultCallback<DataList<MixItem>>) (a read; each MixItem has Tracks: DataList<TrackLite>).
Call mixGetItems();

} // namespace loom::intern::calls
