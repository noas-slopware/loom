// Export to a folder (ED-136): the one place that names an exported file, Roon.Client.Models.ExportTrack._ComputeOutputPath,
// used by both the exportInfo preview (LiveMore2) and the export itself (LiveExport2). Everything comes from
// `new MusicTags(TrackExportInfo.FileTags)` (the file's own tags) plus the album's Version, the MQA flag and the extension
// of the path the Core serves the file at; nothing from the library's album or track rows.
//   dir  = CleanPathComponent(AlbumArtist ?? Artist ?? "Unknown Artist") + "/" + CleanPathComponent(Album ?? "Unknown Album")
//          [+ " (" + CleanPathComponent(Version) + ")"]
//   file = "NN title" or "<MediaNumber>-NN title" (MediaNumber > 0), [".mqa"], extension
// The export alone then makes `dir` unique in the destination (ExportUtils.MakePathUnique) or reuses the folder its journal
// gave the album; the preview has no destination, so it shows `dir` as is. Both join with "/" and normalise to NFC.
#pragma once

#include "RoonMedia2.h"

#include <optional>
#include <string>

namespace loom::daemon2::media {

struct ExportName {
    std::string dir;    // "<album artist>/<album>[ (<version>)]", before MakePathUnique
    std::string file;   // "<[disc-]NN title>[.mqa]<ext>"
    // The MusicTags values the name came from (nullopt: the tag is missing).
    std::optional<std::string> albumArtist, album, title;   // albumArtist: AlbumArtist ?? Artist
    std::optional<int> trackNumber, mediaNumber;
};

// BrokerPath's file part for LongPath.GetExtension: loomd always talks to a remote broker, so the HTTP path (the file path
// only when the Core gave no HTTP path).
std::string exportSourcePath(const std::string &httpPath, const std::string &filePath);

ExportName exportName(const TagPairs &fileTags, const std::string &albumVersion, bool mqa, const std::string &sourcePath);

// (dir + "/" + file).Normalize(FormC)
std::string exportJoin(const std::string &dir, const std::string &file);

} // namespace loom::daemon2::media
