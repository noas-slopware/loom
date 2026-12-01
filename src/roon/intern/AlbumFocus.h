// Roon's Focus panel on My Albums: the columns it shows (read from the AlbumQueryInfo that
// Library::GetAlbumQueryInfo returns for the current criteria) and the AlbumQueryCriteria
// members each applied value becomes. Mapping from the official client's AlbumFocus.cs
// (ToQueryCriteria) and AlbumFocusStats.cs; labels from its UI strings.
#pragma once

#include <QList>
#include <QString>
#include <QVariant>
#include <functional>
#include <utility>

namespace loom::intern {

class ObjectGraph;
class Remoting;
struct RoonObject;

// filters: [{column, id, text, exclude}] in the order they were applied.
// modes: {column: "any"} for the columns with Match all / Match any (genres, performers,
// composers, production, labels); anything else is "all", except labels, which Roon starts on "any".
QList<std::pair<QString, QVariant>> focusCriteria(const QVariantList &filters, const QVariantMap &modes);

// Columns in Roon's order: [{id, title, multi, more, values [{id, text, count, selected, exclude}],
// all [...] (fixed lists: every value, for View more)}]. Values keep at most 6 rows like Roon.
// name(): a performer's display name in the user's languages.
QVariantList focusColumns(const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                          const std::function<QString(const RoonObject &)> &name, bool *complete);

// My Tracks: the same panel on TrackQueryInfo / TrackQueryCriteria. Columns and members are the ones the two types share
// (genres, release date, performers, composers, production, most played, played / added in the last, rating, other: MQA / Live,
// labels, storage, inspector: Exportable / Banned / Identified / Corrupt / Hidden / Has lyrics, format, sample rate, bit depth,
// channel layout); the album-only ones (type, cover sizes, track and disc counts, compilation, bootleg) are left out, since
// TrackQueryCriteria has no such members. Source: TrackFocus.ToQueryCriteria, TrackFocusStats.
QList<std::pair<QString, QVariant>> trackFocusCriteria(const QVariantList &filters, const QVariantMap &modes);
QVariantList trackFocusColumns(const ObjectGraph &g, const RoonObject &info, const QVariantList &filters,
                               const std::function<QString(const RoonObject &)> &name, bool *complete);

// The columns whose View more asks the Core (AlbumQueryInfo::<method>(string textfilter)
// -> IList<HistogramItem<valueType>>): genres, performers, composers, production, labels.
struct FocusMore { QString method; QString valueType; };
FocusMore focusMoreMethod(const QString &column);
// Rows of such a list: [{id, text, count}] by count, then name (AlbumFocusStats.GetPerformers).
QVariantList focusMoreRows(const ObjectGraph &g, const QString &column, const QVariantList &items,
                           const std::function<QString(const RoonObject &)> &name, bool *complete);

// Create Smart Playlist: Playlists::CreatePlaylistFromParameters(PlaylistParameters, ResultCallback<Playlist>)
// (official client Playlists.CreateSmartPlaylist: Profile, Name, AlbumCriteria; no folder, no tracks).
QStringList smartPlaylistParamTypes();
QByteArray smartPlaylistArgs(Remoting &rem, quint64 profileOid, const QString &name,
                             const QList<std::pair<QString, QVariant>> &albumCriteria);
QByteArray trackSmartPlaylistArgs(Remoting &rem, quint64 profileOid, const QString &name,
                                  const QList<std::pair<QString, QVariant>> &trackCriteria);

// The object oids a filter list points at (performers, storage locations): keep them alive.
QList<quint64> focusFilterOids(const QVariantList &filters);

} // namespace loom::intern
