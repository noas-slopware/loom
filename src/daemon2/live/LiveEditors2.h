// Roon's editors beyond what LiveEdit2.cpp started with (batch 8 / 14 of docs/roon-parity.md): every field of the single
// album / track editors, the artist (composer) and composition editors, per-field revert, credits and created artists,
// images, the disc list and disc editor; the pickers (artists, credit roles, genres, places, countries, labels); un-merge
// and genre mappings in Settings > Library; the metadata wizard, disc identify and the track grouping editor.
// EditorsImpl is a friend of LiveSource2: its static functions are the implementation, spread over LiveEditors2.cpp,
// LiveMappings2.cpp, LiveIdentify2.cpp and LiveAlbumizer2.cpp. See docs/ipc-protocol.md "Editors".
#pragma once

#include "LiveSource2.h"

#include "roon2/intern/EditCalls.h"

#include "base/Json.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

// What the editors keep between calls (LiveSource2::m_editors).
struct EditorsState {
    // editPicker
    int pickerSeq = 0;
    uint64_t pickerRoot = 0;
    std::string pickerKind;
    // libraryMappings
    int mappingsSeq = 0;
    std::map<std::string, std::vector<uint64_t>> mappingsHeld;   // per list (artists, works, genres)
    // identify (metadata wizard / disc identify)
    int identifySeq = 0;
    std::vector<uint64_t> identifyHeld;
    loom::base::Json identify = loom::base::Json::object();
    std::vector<intern2::calls::TagDict> identifyFiles;   // the album's / disc's files, clean tags
    std::vector<std::vector<int>> identifyTocs;
    std::vector<uint64_t> identifyTrackIds;              // the album's tracks (TrackId), file order
    uint64_t identifyAlbumId = 0;
    uint64_t identifyAlbumOid = 0;
    // albumizer
    int albumizerSeq = 0;
    std::vector<uint64_t> albumizerHeld;
    loom::base::Json albumizer = loom::base::Json::object();
    loom::base::Json albumizerOriginal = loom::base::Json::object();
    loom::base::Json findMissing = loom::base::Json::object();
    int findSeq = 0;
    std::vector<uint64_t> findHeld;
};

struct EditorsImpl {
    using Json = loom::base::Json;
    static EditorsState &state(LiveSource2 &s);
    static bool handle(LiveSource2 &s, const std::string &command, const Json &args);

    // LiveEditors2.cpp: single editors
    static void load(LiveSource2 &s, const std::string &kind, uint64_t oid);
    static void save(LiveSource2 &s, const Json &args);
    static void revert(LiveSource2 &s, const Json &args);
    static void picker(LiveSource2 &s, const Json &args);
    static void clearPicker(LiveSource2 &s);
    // The multi editor's credits and primary artist links (MultiCreditsEditUnit / MultiPerformersEditUnit: the union of the
    // items' values; the save is AddValues / RemoveValues). multiListMembers returns the created artists' PerformerEdits.
    static void multiLists(LiveSource2 &s, const std::vector<intern2::ValueMap> &infos, bool tracks, Json &fields);
    static std::vector<loom::base::Bytes> multiListMembers(LiveSource2 &s, const Json &fields, bool tracks,
                                                           std::vector<std::pair<std::string, loom::base::Bytes>> &members);

    // LiveMappings2.cpp: Settings > Library un-merge and genre mappings
    static void loadMappings(LiveSource2 &s, const Json &args);
    static void unmerge(LiveSource2 &s, const Json &args);
    static void genreMapping(LiveSource2 &s, const std::string &command, const Json &args);
    static void clearMappings(LiveSource2 &s);

    // LiveIdentify2.cpp: metadata wizard and disc identify
    static bool handleIdentify(LiveSource2 &s, const std::string &command, const Json &args);
    static void clearIdentify(LiveSource2 &s);

    // LiveAlbumizer2.cpp: track grouping editor
    static bool handleAlbumizer(LiveSource2 &s, const std::string &command, const Json &args);
    static void clearAlbumizer(LiveSource2 &s);
};

namespace editors {
// "broker:///image/<key>.<spec>" -> key; an http(s) URL as it is.
std::string imageKey(const std::string &url);
// An Image object (Url, OriginalWidth/Height/Format) as {key, width, height, format}; null when there is none.
loom::base::Json imageJson(const intern2::ObjectGraph &g, uint64_t imageOid);
// The NullDate blob as "YYYY[-MM[-DD]]"; "" for none.
std::string nullDateText(const intern2::Value &v);
// "1999-12-31" (month and day optional) -> NullDate bytes; *ok false for text that is no date. "" -> empty bytes.
loom::base::Bytes nullDateBlob(const std::string &text, bool *ok);
// A .NET DateTime (ToBinary) as local "YYYY-MM-DDTHH:MM:SS"; "" for none.
std::string dotnetLocalText(const intern2::Value &v);
// Local "YYYY-MM-DDTHH:MM[:SS]" -> DateTime.ToBinary in the kind of `like` (Utc, Local or Unspecified); 0 when invalid.
int64_t dotnetFromLocalText(const std::string &text, int64_t like);
// Images::AddImage limit (Roon.Broker.Api.ImageLimits.MaxAddImageBytes) and the JPEG / PNG check of dialog_edit_image.
constexpr int64_t kMaxAddImageBytes = 15728640;
bool looksLikeImage(const loom::base::Bytes &b);
} // namespace editors

} // namespace loom::daemon2
