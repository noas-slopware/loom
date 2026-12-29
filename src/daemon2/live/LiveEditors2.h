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
#include <functional>
#include <map>
#include <memory>
#include <optional>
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
    // popup_artist_picker's people browser (VirtualPeopleBrowser, Name ascending): model library:editPickerArtists
    std::unique_ptr<class PagedQuery2> pickerArtists;
    // artistPicker: the same browser's first page as prop artistPicker
    std::unique_ptr<struct ArtistMatches> artistMatches;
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
    // albumizer (LiveAlbumizer2.cpp's model)
    std::shared_ptr<struct AlbumizerModel> albumizerModel;
    int albumizerSeq = 0;
    std::vector<uint64_t> albumizerHeld;
    loom::base::Json albumizer = loom::base::Json::object();
    loom::base::Json albumizerOriginal = loom::base::Json::object();
    loom::base::Json findMissing = loom::base::Json::object();
    int findSeq = 0;
    std::vector<uint64_t> findHeld;
};

namespace editors {
struct FileTrack;
}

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
    static void browsePeople(LiveSource2 &s, class PagedQuery2 &q, const std::string &filter);
    static void artistPicker(LiveSource2 &s, const std::string &filter);
    // The multi editor's credits and primary artist links (MultiCreditsEditUnit / MultiPerformersEditUnit: the union of the
    // items' values; the save is AddValues / RemoveValues). multiListMembers returns the created artists' PerformerEdits.
    static void multiLists(LiveSource2 &s, const std::vector<intern2::ValueMap> &infos, bool tracks, Json &fields);
    // ManyAlbumEdit / ManyTrackEdit preferences the multi editor's own table lacks: albums "mainImage" (meta | file | base),
    // "performanceGrouping", and the tracks of the albums ("trackTitle", "trackMediaNumber", "trackTrackNumber",
    // "trackPerformanceLocation", "trackPerformanceStartDate", "trackPerformanceEndDate": meta | file; "trackImportDate":
    // modification | creation | roon) as TrackEdit{TracksFromAlbumId}; tracks "importDate" (modification | creation | roon).
    static std::vector<intern2::Call> manyPrefCalls(LiveSource2 &s, bool tracks, const Json &prefs, const std::vector<uint64_t> &ids);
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
    static void readFiles(LiveSource2 &s, uint64_t album, std::optional<int> disc, int seq,
                          std::function<void(LiveSource2 &, std::vector<editors::FileTrack>, const std::string &)> then);
    static void searchInto(LiveSource2 &s, const intern2::Call &c, int seq, const std::string &mode);

    // LiveAlbumizer2.cpp: track grouping editor
    static bool handleAlbumizer(LiveSource2 &s, const std::string &command, const Json &args);
    static void clearAlbumizer(LiveSource2 &s);
    static void addFiles(LiveSource2 &s, std::vector<editors::FileTrack> files, std::optional<int> mediaNumber);
    static void readTracks(LiveSource2 &s, const std::vector<uint64_t> &trackOids, int seq,
                           std::function<void(LiveSource2 &, std::vector<editors::FileTrack>, const std::string &)> then);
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

// One file of an album as the metadata wizard, disc identify and the albumizer read it: Library::GetExtendedTrackInfo
// (Raw) and RoonApp's MusicTags over its FileTagsMulti (the keys the Core reads back: Metadata Module.cs AutomaticSearch /
// GetMatchingEditions).
struct FileTrack {
    uint64_t trackOid = 0, trackId = 0;
    int libMedia = 0, libTrack = 0;       // the library's numbers (TrackLite.MediaNumber / TrackNumber)
    int contentSource = 0;
    std::string path, directory;          // UserVisiblePath, its folder
    std::string title, album, albumArtist, artist, trackTitle;
    std::optional<int> mediaNumber, trackNumber, mediaFromName, trackFromName, cdSectorLength;
    int64_t bestLengthMs = 0;
    std::vector<int> toc;
    std::string tidalAlbumId, qobuzAlbumId;
    intern2::calls::TagDict clean;        // MusicTags.ToCleanTags().ToDictionary(), the keys the Core reads
    // The file's tags as dialog_file_tags lists them (`file_tags`: name / value pairs, FileTagsMulti as the Core sent it).
    std::vector<std::pair<std::string, std::string>> fileTags;
};
// [{key, value}] of a FileTrack's fileTags.
loom::base::Json fileTagsJson(const FileTrack &f);
// From the ExtendedTrackInfo object (and its TrackLite).
FileTrack fileTrackOf(const intern2::ObjectGraph &g, const intern2::RoonObject &eti);
// Correction._GetTocs: every file's own TOC, then one built per disc whose tracks are contiguous.
std::vector<std::vector<int>> tocsOf(const std::vector<FileTrack> &files);
bool looksLikeImage(const loom::base::Bytes &b);
} // namespace editors

} // namespace loom::daemon2
