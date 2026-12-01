// Roon's file-side pieces for import (SH-84) and export (ED-136), without Roon's native libroonmedia:
//  - FileSignature.Get (Roon.IO): SHA-1 over the file (or its first, middle and last 32 KiB) + its length.
//  - Tags as Roon's TagExtractionService.GetTags (libroonmedia soom_dump_tags) lists them, read with TagLib:
//    format facts (bitrate, samplerate, channels, length, lengthms, bitspersample), the audio region's
//    signature (audio_signature, signature_region_bytes, signature_algorithm_version), file_signature,
//    pcm_md5 (FLAC), the basic fields (title, artist, album, comment, genre, year, track), then the format's own
//    fields (Xiph comment names, ID3v2 frame ids, MP4 atoms under Roon's names) and the cover facts.
//    Verified against libroonmedia on FLAC, MP3, MP4 (AAC, ALAC), WAV, AIFF, Ogg Vorbis, DSF, DSDIFF and Wave64 files
//    (tests/qtfree/data/media/roon-tags.txt carries what Roon's own extractor returned for those files). DSF, DSDIFF and
//    Wave64 facts and audio regions are read from the files as Roon reads them (TagLib has no Wave64 reader; a Wave64
//    file's "ID3 " / "LIST" chunks go through TagLib's WAV reader); DSDIFF gives no tags, as in Roon.
//  - Roon.Storage.MediaFile.ToByteArray (version 3) and its reader.
//  - TagExtractionService.UpdateTags (soom_update_tags) with Roon's tag names, for export: only the given
//    fields change, everything else in the file stays.
//  - Imagoo.Utils.DetectFormat's facts (format, width, height, bpp) for import's image files.
#pragma once

#include "base/Bytes.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace loom::daemon2::media {

using loom::base::Bytes;
using TagPairs = std::vector<std::pair<std::string, std::string>>;   // ordered, keys may repeat

// Roon.Storage.MediaFileType
enum class MediaFileType : int {
    Audio_MP3 = 0, Audio_Dsf, Audio_Dff, Audio_MP4, Audio_Flac, Audio_Wav, Audio_Ogg, Audio_Aiff, Audio_Wma,
    Image_Jpeg, Image_Png, Image_Tiff, Image_Bmp, Image_Gif,
    Playlist_FileKeyList = 17, Document_Pdf = 24, Unknown_File = 26,
};

// StorageUtils: the extension table, IsAudioFile, IsImageFile, IsValidImage (JPEG / PNG magic), IsFrontCoverImage.
MediaFileType fileTypeForPath(const std::string &path);
bool isAudioPath(const std::string &path);
bool isImagePath(const std::string &path);
bool isValidImage(const std::string &path);
bool isFrontCoverImage(const std::string &path);
// ImportFileClassifier.MediaTypeForImport: playlists go up as Unknown_File.
MediaFileType mediaTypeForImport(MediaFileType t);
inline bool isAudioType(MediaFileType t) { return int(t) <= 8; }
inline bool isImageType(MediaFileType t) { return int(t) >= 9 && int(t) <= 13; }
std::string extensionForImageType(MediaFileType t);   // ".jpg", ".png", ".tif", ".bmp", ".gif"

// FileSignature.Get over a whole file (nullopt when it can't be read or changed while being read) and over a
// byte range of one (Roon's audio_signature is the same algorithm over the audio region).
std::optional<Bytes> fileSignature(const std::string &path);
std::optional<Bytes> rangeSignature(const std::string &path, int64_t offset, int64_t length);
// The same over bytes in memory (FileSignature.Get(byte[])).
Bytes bufferSignature(std::string_view data);

// LongPathFileInfo.GetStatTicks: .NET ticks (100 ns since 0001-01-01 UTC) of creation (birth time, or the
// modification time where the file system has none) and last write.
bool statTicks(const std::string &path, int64_t &creation, int64_t &lastWrite);

struct Cover {
    Bytes data;
    std::string mime;   // "image/jpeg", "image/png"
};
// GetTags: false when the file isn't a readable audio file (Roon's "failed to extract tags").
bool readTags(const std::string &path, TagPairs &out, Cover *cover = nullptr);

// Roon.Storage.MediaFile
struct MediaFile {
    Bytes key;                    // Sooid.ToArray(), empty = Sooid.Empty
    std::string userVisiblePath, clumpingPath, targetPath;
    int64_t creationTime = 0, modificationTime = 0;   // .NET ticks
    std::optional<Bytes> signature;
    int64_t size = 0;
    MediaFileType type = MediaFileType::Unknown_File;
    TagPairs tags;                // MultiDictionary<string,string>: grouped by key in first-insertion order
};
Bytes serializeMediaFile(const MediaFile &m);
std::optional<MediaFile> parseMediaFile(const Bytes &b);
// MultiDictionary.Replace(key, value): drop every value of key, then add value (at the key's old place).
void replaceTag(TagPairs &tags, const std::string &key, const std::string &value);
std::optional<std::string> firstTag(const TagPairs &tags, const std::string &key);

// Imagoo.Utils.DetectFormat over the first 64 KiB of a file (zero-padded, as Import._AddFileToTransaction reads
// it): "Jpeg", "Png", "Gif", "Bmp", "Tiff" or "Unknown", width, height, bits per pixel (-1 unknown).
struct ImageFacts {
    std::string format = "Unknown";
    int width = 0, height = 0, bpp = -1;
};
ImageFacts probeImage(const std::string &path);

// TagExtractionService.UpdateTags(path, tags, cover, atomic: false): Roon's tag names (TITLE, ARTIST,
// TRACKNUMBER "n/m", MEDIANUMBER "n/m", year, roonid, ...) written into the file's own tag format;
// a cover replaces the front cover. False when the file can't be written.
bool writeTags(const std::string &path, const TagPairs &tags, const Bytes *cover);

} // namespace loom::daemon2::media
