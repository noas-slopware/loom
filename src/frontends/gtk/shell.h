// The window: sidebar + navigation view + the player bottom sheet, shortcuts, bookmarks,
// profile menu, core fallback banner.
#pragma once

#include "app.h"

namespace loom::gtk {

void buildShell(App &app);
// The header bar items every page shares: sidebar toggle at the start; refresh (streaming pages),
// search and the profile menu at the end.
void addHeaderActions(GtkWidget *header, const NavArgs &args, bool root);
void showShortcuts();
void showAbout();
void addBookmarkDialog();
void manageBookmarksDialog();

} // namespace loom::gtk
