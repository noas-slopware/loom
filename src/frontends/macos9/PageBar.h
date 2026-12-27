// What the pages with tables and icons offer beside their rows: playing the whole of a playlist, a mix or a folder, new
// tags and playlists, playlist folders, a smart playlist's Focus.
#pragma once

#include "Page.h"

#include <string>
#include <vector>

namespace loom::macos9 {

class Browser;

struct PageBar {
    std::vector<Action> actions = {};
    std::string note = {};   // for the status line
};

PageBar pageBar(const Browser &b);
void improvePlaylist(const std::string &oid);
void removeFromPlaylist(const std::vector<std::string> &items);

} // namespace loom::macos9
