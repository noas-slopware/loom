// Roon's Focus panel on My Albums: the columns it shows (read from the AlbumQueryInfo that
// Library::GetAlbumQueryInfo returns for the current criteria) and the AlbumQueryCriteria
// members each applied value becomes. Mapping from the official client's AlbumFocus.cs
// (ToQueryCriteria) and AlbumFocusStats.cs; labels from its UI strings.
//
// Filters, modes and the columns are IPC data (JSON); criteria are struct members (Fields).
#pragma once

#include "Args.h"

#include "base/Json.h"

#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace loom::intern2 {

class ObjectGraph;
class Remoting;
struct RoonObject;

using NameFn = std::function<std::string(const RoonObject &)>;

// filters: [{column, id, text, exclude}] in the order they were applied.
// modes: {column: "any"} for the columns with Match all / Match any (genres, performers,
// composers, production, labels); anything else is "all", except labels, which Roon starts on "any".
// The five *Mode members go out in that column order (the Qt port's QHash order varied per run).
Fields focusCriteria(const loom::base::Json &filters, const loom::base::Json &modes);

// Columns in Roon's order: [{id, title, multi, more, values [{id, text, count, selected, exclude}],
// all [...] (fixed lists: every value, for View more)}]. Values keep at most 6 rows like Roon.
// name(): a performer's display name in the user's languages.
loom::base::Json focusColumns(const ObjectGraph &g, const RoonObject &info, const loom::base::Json &filters,
                              const NameFn &name, bool *complete);

// My Tracks: the same panel on TrackQueryInfo / TrackQueryCriteria. Columns and members are the ones the two types share
// (genres, release date, performers, composers, production, most played, played / added in the last, rating, other: MQA / Live,
// labels, storage, inspector: Exportable / Banned / Identified / Corrupt / Hidden / Has lyrics, format, sample rate, bit depth,
// channel layout); the album-only ones (type, cover sizes, track and disc counts, compilation, bootleg) are left out, since
// TrackQueryCriteria has no such members. Source: TrackFocus.ToQueryCriteria, TrackFocusStats.
Fields trackFocusCriteria(const loom::base::Json &filters, const loom::base::Json &modes);
loom::base::Json trackFocusColumns(const ObjectGraph &g, const RoonObject &info, const loom::base::Json &filters,
                                   const NameFn &name, bool *complete);

// The columns whose View more asks the Core (AlbumQueryInfo::<method>(string textfilter)
// -> IList<HistogramItem<valueType>>): genres, performers, composers, production, labels.
struct FocusMore { std::string method; std::string valueType; };
FocusMore focusMoreMethod(const std::string &column);
// Rows of such a list: [{id, text, count}] by count, then name (AlbumFocusStats.GetPerformers).
loom::base::Json focusMoreRows(const ObjectGraph &g, const std::string &column, const ValueList &items, const NameFn &name,
                               bool *complete);

// Create Smart Playlist: Playlists::CreatePlaylistFromParameters(PlaylistParameters, ResultCallback<Playlist>)
// (official client Playlists.CreateSmartPlaylist: Profile, Name, AlbumCriteria; no folder, no tracks).
std::vector<std::string> smartPlaylistParamTypes();
Bytes smartPlaylistArgs(Remoting &rem, uint64_t profileOid, const std::string &name, const Fields &albumCriteria);
Bytes trackSmartPlaylistArgs(Remoting &rem, uint64_t profileOid, const std::string &name, const Fields &trackCriteria);

// The object oids a filter list points at (performers, storage locations): keep them alive.
std::vector<uint64_t> focusFilterOids(const loom::base::Json &filters);

// Members of a criteria struct the Core returns (IList<string> / IList<int> / IList<object> as propType 24 bytes, a
// Sooloos.NullDate as {year, month, day}, year 0 for none); empty when the bytes don't read as such.
std::vector<std::string> criteriaStrings(const Value &member);
std::vector<int> criteriaInts(const Value &member);
std::vector<uint64_t> criteriaRefs(const Value &member);
std::tuple<int, int, int> criteriaDate(const Value &member);

// The inverse of focusCriteria / trackFocusCriteria, for the criteria a browser bookmark carries (Roon's
// AlbumFocus.save_for_bookmark: Library::SerializeAlbumQuery / SerializeTrackQuery, Base64 in `focusdata`; restore_from_bookmark
// gives it back through DeserializeAlbumQuery / DeserializeTrackQuery): the struct the Core returns as Loom's view,
// {focus: [filters], modes, filter, favorites}. Chip texts are the frontends' (the panel's value texts, chipText). The
// performers, tags and storage locations it points at are named from the graph; *complete turns false while one is missing.
loom::base::Json focusFromCriteria(bool track, const Value &criteria, const ObjectGraph &g, const NameFn &name, bool *complete);

} // namespace loom::intern2
