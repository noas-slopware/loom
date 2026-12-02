// Agent K (BACKEND-GAPS-FE, later items): Roon's texts and link parsing loomd builds rows from. Included by tst_daemon2.cpp.
#include "daemon2/live/LiveRows2.h"
#include "daemon2/live/RowExtras2.h"

TEST_CASE(gapTextsK)
{
    using namespace loom::daemon2::live;
    // dialog_export_to_folder (sync.broo:343-360), Roon's plural for artists included
    CHECK_EQ(exportItemsText("album", 1), std::string("1 album will be exported"));
    CHECK_EQ(exportItemsText("album", 3), std::string("3 albums will be exported"));
    CHECK_EQ(exportItemsText("artist", 2), std::string("2 playlists will be exported"));
    CHECK_EQ(exportItemsText("work", 1), std::string("1 composition will be exported"));
    CHECK_EQ(exportItemsText("queue", 12), std::string("12 tracks will be exported"));
    CHECK_EQ(exportItemsText("mix", 2), std::string("2 items will be exported"));
    // dialog_new_folder_or_rename (desktopplaylistbrowser.broo:515-526)
    CHECK_EQ(playlistFolderErrorText("FolderDepthLimitReached"), std::string("Folder hierarchy is too deep."));
    CHECK_EQ(playlistFolderErrorText("InvalidName"), std::string("Enter a valid name"));
    CHECK_EQ(playlistFolderErrorText("Weird"), std::string("There was an Unexpected error: Weird"));
    // Text links: `mentions` keeps Roon's performers + albums; `links` adds works (Utils.IsWorkId).
    const std::string text = "By [[447|Erik Satie]] on [[451|An Album]], see [[449|Gymnopédie No. 1]] and [[372|A Work]].";
    const loom::base::Json mentions = textMentions(text);
    CHECK_EQ(int(mentions.size()), 2);
    const loom::base::Json links = textLinks(text);
    CHECK_EQ(int(links.size()), 4);
    CHECK_EQ(loom::base::jstr(links[2], "kind"), std::string("work"));
    CHECK_EQ(loom::base::jstr(links[2], "key"), std::string("449"));
    CHECK_EQ(loom::base::jstr(links[3], "kind"), std::string("work"));
}
