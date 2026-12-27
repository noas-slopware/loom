// Bookmarks, kept on the Core: every Roon client of that Core has the same ones.
#pragma once

#include "Ui.h"
#include "Menu.h"

#include <set>
#include <string>

namespace loom::macos9 {

void addBookmark();   // of the page in front
Entries bookmarksMenu();
void bookmarksChanged(const std::set<std::string> &names);

} // namespace loom::macos9
