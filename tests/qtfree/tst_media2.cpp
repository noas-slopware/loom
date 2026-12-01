// Parity round 3, agent I (offline): export naming (ExportNaming2), the export cover (ExportCover2), DSF / DSDIFF /
// Wave64 facts and signatures against Roon's own libroonmedia (data/media/roon-tags.txt), the picture Roon's writer
// embeds, and the internet discovery answer (RoonDiscovery2).
#include "Harness.h"

#include "daemon2/live/ExportNaming2.h"
#include "daemon2/live/RoonMedia2.h"

#include "base/Strings.h"

#include <filesystem>
#include <fstream>
#include <unistd.h>

using namespace loom::daemon2::media;
using loom::base::Bytes;

namespace {

const std::string kMedia = std::string(LOOM_TEST_DATA) + "/media/";

Bytes readFile(const std::string &p)
{
    std::ifstream f(p, std::ios::binary);
    return Bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

std::string tmpCopy(const std::string &name)
{
    const std::string dir = std::filesystem::temp_directory_path() / ("loom-media2-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    const std::string to = dir + "/" + name;
    std::filesystem::copy_file(kMedia + name, to, std::filesystem::copy_options::overwrite_existing);
    return to;
}

} // namespace

// ExportTrack._ComputeOutputPath: only the file's own tags (as MusicTags reads them), the album's Version, MQA, the
// served path's extension. The preview (exportInfo) and the export (exportRun) both name files with this.
TEST_CASE(exportNameFromFileTags)
{
    const TagPairs tags{{"TITLE", "Song One"}, {"ALBUM", "The Album"}, {"ALBUMARTIST", "Album Person"}, {"ARTIST", "Some Artist"},
                        {"TRACKNUMBER", "3"}, {"DISCNUMBER", "1/2"}};
    const ExportName n = exportName(tags, "Deluxe", false, exportSourcePath("/export/track/5321.flac", ""));
    CHECK_EQ(n.dir, std::string("Album Person/The Album (Deluxe)"));
    CHECK_EQ(n.file, std::string("1-03 Song One.flac"));
    CHECK_EQ(exportJoin(n.dir, n.file), std::string("Album Person/The Album (Deluxe)/1-03 Song One.flac"));
    // No album artist: the artist; MQA; the HTTP path wins over the file path.
    const ExportName m = exportName({{"TITLE", "T"}, {"ARTIST", "A"}, {"TRACKNUMBER", "7/9"}}, "", true, exportSourcePath("/h/x.m4a", "/f/y.flac"));
    CHECK_EQ(exportJoin(m.dir, m.file), std::string("A/Unknown Album/07 T.mqa.m4a"));
    // Untagged: Roon's "Unknown" names, track 00 (not the library's names).
    const ExportName u = exportName({}, "", false, "/x/y.flac");
    CHECK_EQ(exportJoin(u.dir, u.file), std::string("Unknown Artist/Unknown Album/00 Unknown Title.flac"));
    CHECK(!u.title.has_value());
    // CleanPathComponent runs before the NFC step: an NFD combining accent is not a letter, so it becomes "_" like ":" and "?".
    const ExportName d = exportName({{"TITLE", "Café: Live?"}, {"ALBUMARTIST", "X/Y"}, {"ALBUM", "B"}, {"TRACKNUMBER", "1"}}, "", false, "/a.flac");
    CHECK_EQ(exportJoin(d.dir, d.file), std::string("X_Y/B/01 Cafe__ Live_.flac"));
}

HARNESS_MAIN()
