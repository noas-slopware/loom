// The window: sidebar + navigation view + the player bottom sheet, shortcuts, bookmarks,
// profile menu, core fallback banner.
#pragma once

#include "app.h"

namespace loom::gtk {

void buildShell(App &app);
// The header bar items every page shares: sidebar toggle at the start; refresh (streaming pages),
// search and the profile menu at the end.
void addHeaderActions(GtkWidget *header, const NavArgs &args, bool root);
// Roon's alerts: the triangle in the top bar (shown while there is anything to say), the list, the toasts.
GtkWidget *alertsButton();
void openAlerts();
void installAlerts();
void showShortcuts();
// Runs the global shortcut registered for this accelerator string (scripted --steps "key:<accel>").
bool runShortcut(const std::string &accel);
void showAbout();
void addBookmarkDialog();
void manageBookmarksDialog();

} // namespace loom::gtk
