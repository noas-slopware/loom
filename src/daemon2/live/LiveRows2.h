// The free helpers of src/daemon/LiveSource.cpp (its anonymous namespaces) and src/daemon/LiveRows.h,
// shared by every translation unit of the port. Same names, same behaviour, std types:
//   QString -> std::string (UTF-8), QStringList -> std::vector<std::string>, QVariantMap/QVariantList
//   rows -> Json (object / array), graph QVariant -> intern2::Value, QByteArray -> Bytes,
//   quint64 -> uint64_t, QDateTime -> loom::base::DateTime.
// Each helper is defined in the port of the file range its Qt original sits in (see the comments).
#pragma once

#include "roon2/intern/Args.h"
#include "roon2/intern/ObjectGraph.h"
#include "roon2/intern/Remoting.h"

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Locale.h"

#include <cstdint>
#include <string>
#include <vector>

namespace loom::daemon2::live {

using loom::base::Bytes;
using loom::base::Json;
using loom::intern2::ObjectGraph;
using loom::intern2::RoonObject;
using loom::intern2::Value;
using loom::intern2::ValueList;
using loom::intern2::ValueMap;

// ---- LiveSource.cpp lines 30-662 (LiveSource2Core.cpp) ------------------------------------------------
extern const std::vector<std::string> kAlbumRoles;
extern const std::vector<std::string> kArtistRoles;
extern const std::vector<std::string> kListRoles;
// Retry spacing after the link drops; the timer only runs while disconnected.
inline constexpr int kRetryMs[] = {1000, 2000, 5000, 15000, 60000};
// The user's name languages, in order (Settings > Languages for artist and album names).
extern std::vector<std::string> g_nameLanguages;
// Settings > General > Customize album display.
extern bool g_albumShowFormat;
extern bool g_albumShowLoudness;
// The profile album rows read their ProfileData (rating) for; set by LiveSource2::restartLibrary().
extern Bytes g_profileId;

std::string performerName(const RoonObject &p);
std::string albumArtistRaw(const RoonObject &a);
// [{key, name, oid?} | {name}]
Json albumArtistParts(const ObjectGraph *g, const RoonObject &a);
std::string albumArtistText(const RoonObject &a);
std::string albumTitle(const RoonObject &a);
std::string imageKeyOf(const ObjectGraph &g, const RoonObject &o, const std::string &field = "Image");
std::string plainCredits(const std::string &s);
std::string markdownCredits(const std::string &s);
bool hasName(const RoonObject &o);
Json albumRow(const ObjectGraph &g, const RoonObject &a);
// An album row of a group on an artist's page: with `openFrom` (the artist's key) where the artist is a guest, which openAlbum
// takes as `performer`.
Json openedFrom(const std::string &artist, const std::string &group, Json row);
Json decodeNamedList(const ObjectGraph &g, const Bytes &payload);
Json artistRow(const ObjectGraph &g, const RoonObject &p);
int yearOfBlob(const Value &v);
std::string clock(int seconds);
std::vector<std::string> namesIn(const ObjectGraph &g, const RoonObject &o, const std::string &field);
Json trackRow(const ObjectGraph &g, const RoonObject &t);
std::string workImage(const ObjectGraph &g, const RoonObject &w);
struct Ymd {
    int y = 0, m = 0, d = 0;
};
Ymd ymdOf(const Value &v);
std::string compositionYears(const RoonObject &w);
std::string monthYear(const Ymd &d);
Json workCard(const ObjectGraph &g, const RoonObject &w);
Json peopleIn(const ObjectGraph &g, uint64_t list, bool *complete);
Json recordingRow(const ObjectGraph &g, const RoonObject &browser, const RoonObject &group, const std::string &workTitle, bool *complete);
Json workRow(const ObjectGraph &g, const RoonObject &w);
Json creditsOf(const ObjectGraph &g, const RoonObject &t, bool *complete);
// Who a queued track is by, as Roon's $format_track_secondary_line has it: its performers summary, or the track's and then
// the album's PerformedBy while none of those people are there.
struct TrackArtists {
    std::string text;
    Json links = Json::array();   // [{key, name}] in order
};
TrackArtists trackArtists(const ObjectGraph &g, const RoonObject &t, bool *complete = nullptr);
Json historyRow(const ObjectGraph &g, const RoonObject &play);
std::string deleteSummary(int local, int tidal, int qobuz, int kkbox);

// ---- LiveSource.cpp lines 1115-1125 (LiveSource2Core.cpp), 1433-1446 (LiveSource2Connect.cpp) ----
bool isAutoApprovedExtension(const std::string &extensionId);
// Transport PlayParameters: Priority 0 now, 3 next, 4 queue; Shuffle.
Bytes playParameters(loom::intern2::Remoting &rem, const std::string &how);

// ---- LiveSource.cpp lines 3008-3201 (LiveSource2Lists.cpp) ------------------------------------------
Json tagItemRow(const ObjectGraph &g, const RoonObject &item, bool *complete);
Json stationRow(const ObjectGraph &g, const RoonObject &c);
// An Image ref (ChannelData.Image): its broker image key, or a station's plain http(s) picture (LiveCatalog2.cpp).
std::string imageOfRef(const ObjectGraph &g, const Value &ref);
// IList<string> as a struct member (propType 23): int(bodyLen) + flexInt(n) + strings.
Bytes stringListMember(const std::vector<std::string> &xs);
std::string relativeDay(const loom::base::DateTime &at);

// ---- LiveSource.cpp lines 3451-3505 (LiveSource2Home.cpp) ---------------------------------------------
// .NET DateTime ticks (with kind bits) -> local time.
loom::base::DateTime fromTicks(int64_t raw);
std::string firstImage(const ObjectGraph &g, const RoonObject &o, const std::string &field = "Images");
Json personRow(const ObjectGraph &g, const RoonObject &p);
Json albumCard(const ObjectGraph &g, const RoonObject &a);

// ---- LiveSource.cpp lines 6228-6244 (LiveSource2Search.cpp) -------------------------------------------
bool inLibrary(const RoonObject &o);
std::string sourceName(const RoonObject &o);

// ---- LiveSource.cpp lines 7071-7204 (LiveSource2Folders.cpp) ------------------------------------------
extern const std::vector<std::string> kFolderRoles;
std::string fileSizeText(int64_t bytes);
std::string trackCountText(int n);
std::string locationHex(const RoonObject &o);
std::string relativePath(const RoonObject &o);
std::vector<std::string> pathParts(const std::string &path);
std::string folderDate(const RoonObject &o, const std::string &field);
Json folderItemBase(const RoonObject &o, const std::string &kind);
Json folderRow(const ObjectGraph &g, const RoonObject &f);
Json folderItemRow(const ObjectGraph &g, const RoonObject &o, const Bytes &profileId);

// ---- LiveSource.cpp lines 7494-7512 (LiveSource2Folders.cpp) --------------------------------------------
// Sooloos.Broker.Api.MediaSource bits: Local 1, Tidal 128, Qobuz 256, KKBox 2048.
std::string serviceOf(int source);
const RoonObject *queueTrack(const ObjectGraph &g, uint64_t item);
// Roon's "View parts..." on a queue row (menu_queue_row): the item's TransportTracks (ti.tracks) and the first track's
// Performance when its Work IsWorkInteresting (the row's `perf`). viewParts = perf && more than one track. `complete` is
// false while a set Performance / Work ref hasn't landed yet (the caller refills).
struct QueueParts {
    int count = 0;
    const RoonObject *performance = nullptr;
    bool viewParts = false;
    bool complete = true;
};
QueueParts queueParts(const ObjectGraph &g, const RoonObject &item);
// A recording's Performance (item menus, kind "performance"): the object itself when it is one, else the Track's
// Performance (a work page recording row's `oid` is its first Track, Roon's `trackperformances`).
const RoonObject *performanceOf(const ObjectGraph &g, uint64_t oid);

// ---- LiveRows.h (exported to the other Live*.cpp) ------------------------------------------------------
inline Json liveAlbumRow(const ObjectGraph &g, const RoonObject &a) { return albumRow(g, a); }
inline Json liveArtistRow(const ObjectGraph &g, const RoonObject &p) { return artistRow(g, p); }
inline Json liveTrackRow(const ObjectGraph &g, const RoonObject &t) { return trackRow(g, t); }
inline Json liveWorkRow(const ObjectGraph &g, const RoonObject &w) { return workRow(g, w); }
inline Json liveStationRow(const ObjectGraph &g, const RoonObject &c) { return stationRow(g, c); }
inline std::string liveImageKey(const ObjectGraph &g, const RoonObject &o, const std::string &field = "Image") { return imageKeyOf(g, o, field); }
inline bool liveHasName(const RoonObject &o) { return hasName(o); }
// LiveViews.cpp (LiveViews2.cpp): the extra My Tracks columns for a TrackLite row.
Json liveTrackColumns(const ObjectGraph &g, const RoonObject &t, const Bytes &profileId, bool showHidden);

// ---- added by the port (shared helpers a ported file needed) ----

// ---- LiveDetail2.cpp ----
// "Mentioned in this review / biography / description": the [[id|name]] links of a Roon text, performers and albums apart by the
// id's type byte (Roon.Broker.Api.Utils.IsPerformerId / IsAlbumId), each once: [{kind: artist | album, key, name}].
Json textMentions(const std::string &text);
// Every link of the text the client can open (RootBase translate_album_link / translate_performer_link /
// translate_work_link): the mentions plus works (Utils.IsWorkId), kind "work" with the WorkId as key.
Json textLinks(const std::string &text);
Json textLinksOf(const std::string &text, bool works);
// The full Performer's relatives ("Married to" ... "Members of <name>") and related artists (Influences, Followers, ...) as
// head["relatives"] / head["related"]: [{field, heading, people: [{key, oid, name, image}]}]; also head status "Loaded".
void artistRelatives(const ObjectGraph &g, const RoonObject &performer, Json &head);

// ---- LiveHomeMore2.cpp ----
// Discover's box captions in Roon's words (explore.broo): each row of the discover shelves gets `caption` (and `daysAgo` for
// the recently imported ones).
void discoverCaptions(const ObjectGraph &g, Json &shelves);

// ---- AlertTexts2.cpp: the words of Roon's toasts (Broker::AlertIssued TextKey + TextParameters) ----
// The AirPlay device the alert is about (transport.airplay_audio_devices matched by the `ip_address` parameter);
// `known` false when there is none.
struct AirPlayAlertDevice {
    bool known = false;
    std::string name;
    bool requiresVerification = false;
};
std::string alertToastText(const std::string &textKey, const Json &parameters, const AirPlayAlertDevice &device = {});

// One entry of Library::GetListenLater's DataList<ListenLaterItem>. ListenLaterItem is [ByVal]: the Core sends the items
// inline (RemotingUtils GetObject), not as references, so they are read from the list's own items, never resolveItems
// (which keeps references only and dropped every item: issue #9). `target` is the Album, Track or Performer it points at
// (the typed SetListenLaterState overloads take that), `base` its API type.
struct ListenLaterEntry {
    int state = 0;            // ListenLaterState: 0 None, 1 Pending, 2 Played
    int64_t ticks = 0;        // Timestamp (.NET ticks, kind bits masked)
    uint64_t target = 0;
    const char *field = "";   // "Album" | "Track" | "Performer"
    const char *base = "";    // "AlbumBase" | "TrackBase" | "PerformerBase"
};
std::vector<ListenLaterEntry> listenLaterEntries(const ObjectGraph &g, const RoonObject *list);

} // namespace loom::daemon2::live
