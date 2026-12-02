// The window: sidebar + navigation view + the player bottom sheet, shortcuts, bookmarks,
// profile menu, core fallback banner.
#pragma once

#include "app.h"

#include <functional>
#include <string>
#include <vector>

namespace loom::gtk {

void buildShell(App &app);
// The header bar items every page shares: sidebar toggle at the start; refresh (streaming pages),
// search and the profile menu at the end.
void addHeaderActions(GtkWidget *header, const NavArgs &args, bool root);
// Roon's alerts: the triangle in the top bar (shown while there is anything to say), the list, the toasts.
GtkWidget *alertsButton(bool headerCopy = false);   // headerCopy: the page header's copy, hidden on phones while nothing needs attention
void openAlerts();
void installAlerts();
void installAddedToasts();   // Roon's "Added to ..." toasts from the commands Loom sends
void showShortcuts();
// Runs the global shortcut registered for this accelerator string (scripted --steps "key:<accel>").
bool runShortcut(const std::string &accel);
void showAbout();
void addBookmarkDialog();
void manageBookmarksDialog();

// --- shell_more.cpp: the rest of Roon's shell (notifications, hero, library screens, alert bar, support, keys) ---
GtkWidget *wrapShellContent(GtkWidget *nav);
// shell_connect.cpp: Roon's connection screen, the busy spinner window, the edge arrows, tooltips with key caps
GtkWidget *connectScreen();
void busySpinner(const std::string &text, const char *untilProp);
void installEdgeArrows(GtkWidget *overlay);
void keyTooltip(GtkWidget *w, const std::string &text, std::initializer_list<const char *> keys);
void openNeedHelpFindingCore();   // win_need_help_finding_core
// search_popup.cpp: Roon's top bar search popup, built into the header search menu button when it opens
void searchPopupFor(GtkWidget *menuButton);   // the pages plus the screens and bars over / under them
void installShellMore(GtkShortcutController *sc, const std::function<void(GtkShortcutController *, const char *, std::function<void()>)> &shortcut);
GtkWidget *notificationsButton();
GtkWidget *forwardButton();
GtkWidget *shareButton(const NavArgs &args);   // nullptr on pages without Roon's share button
void titleScrollsToTop(GtkWidget *title, GtkWidget *pageRoot);
GtkWidget *sidebarBottomBar(GtkWidget *bookmarksButton, GtkWidget *profile, GtkWidget *more);
void openSupportDialog();
void volumeShortcut(const std::string &how);   // "up" | "down" | "uphard" | "mute"
bool shellWasConnected();

// --- bookmarks.cpp: Roon's bookmarks on the Core, and the navigation stack kept across restarts ---
struct BookmarkEntry {
    std::string id, name;
    int index = 0;
};
std::vector<BookmarkEntry> bookmarkEntries();
void openBookmark(const std::string &id);
void addBookmarkNamed(const std::string &name);
void renameBookmarkDialog(const std::string &id, const std::string &current);
void manageBookmarks();
void moveBookmark(int from, int to);
void installBookmarks();

// jump.cpp: type-to-jump on the library browsers and the scroll bubble (over the pages' overlay)
void installJump(GtkWidget *overlay);
// importdrop.cpp: files dropped on the window are imported (Roon's win_dragdrop, duplicates dialog)
void installImportDrop();
void openImportDialog(const std::vector<std::string> &paths);
GtkWidget *importStepHook();

} // namespace loom::gtk
