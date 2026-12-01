#include "ExportNaming2.h"
#include "MusicTags2.h"

#include "roon2/intern/MoreCalls.h"

#include "base/Unicode.h"

namespace loom::daemon2::media {

std::string exportSourcePath(const std::string &httpPath, const std::string &filePath)
{
    return httpPath.empty() ? filePath : httpPath;
}

ExportName exportName(const TagPairs &fileTags, const std::string &albumVersion, bool mqa, const std::string &sourcePath)
{
    MusicTags tags;
    try {
        tags = MusicTags::fromRawTags(TagList(fileTags.begin(), fileTags.end()));
    } catch (...) {
        tags = MusicTags();
    }
    const std::optional<std::string> artist = tags.albumArtist ? tags.albumArtist : tags.artist;
    ExportName n;
    n.albumArtist = artist;
    n.album = tags.album;
    n.title = tags.title;
    n.trackNumber = tags.trackNumber;
    n.mediaNumber = tags.mediaNumber;
    n.dir = loom::intern2::calls::exportOutputDir(artist, tags.album, albumVersion);
    n.file = loom::intern2::calls::exportOutputFile(tags.title, n.trackNumber.value_or(0), n.mediaNumber.value_or(0), mqa, sourcePath);
    return n;
}

std::string exportJoin(const std::string &dir, const std::string &file)
{
    return loom::base::normalizeNfc(dir + "/" + file);
}

} // namespace loom::daemon2::media
