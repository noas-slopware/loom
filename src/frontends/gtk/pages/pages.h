// Pages: one factory per page, registered by id. A factory builds an AdwNavigationPage with its
// own toolbar view and header bar (makePage), asks the Store for its data when it is shown, and
// renders from props/models through Store::watch (listeners die with the page).
#pragma once

#include "../app.h"
#include "../widgets.h"

#include <adwaita.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace loom::gtk {

struct Page {
    AdwNavigationPage *page = nullptr;
    AdwToolbarView *toolbar = nullptr;
    GtkWidget *header = nullptr;      // AdwHeaderBar
    AdwWindowTitle *title = nullptr;
    GtkWidget *overlay = nullptr;     // GtkOverlay around the content (go-to-top lives here)
    GtkWidget *scroll = nullptr;      // GtkScrolledWindow (scroll pages)
    GtkWidget *body = nullptr;        // vertical box inside the scroller, page margins applied
    GtkWidget *bin = nullptr;         // AdwBreakpointBin around the content: narrow (<= 600sp) layouts
    NavArgs args;

    bool narrow() const;
    // fn(narrow) now and whenever the page crosses the narrow breakpoint; dropped with owner.
    void onLayout(gpointer owner, std::function<void(bool)> fn) const;

    void setTitle(const std::string &title, const std::string &subtitle = {}) const;
    // Replace the scroller with another content widget (a GtkGridView in its own scroller, ...).
    void setContent(GtkWidget *content, GtkScrolledWindow *scrolledForTop = nullptr) const;
    // Runs every time the page comes on screen (first push and back/forward): ask the Core here.
    void onShowing(std::function<void()> fn) const;
    GtkWidget *widget() const { return GTK_WIDGET(page); }
};

struct PageOptions {
    bool scroll = true;       // the body lives in a vertical scroller
    int clamp = 0;            // > 0: AdwClamp maximum size for text-heavy pages
};

Page makePage(const NavArgs &args, const std::string &title, const PageOptions &opts = {});
// The floating "back to top" button over a scroller (Roon pref prefs.showScrollToTop).
void attachScrollTop(GtkWidget *overlay, GtkScrolledWindow *sw);
// A GtkListBox in Adwaita's boxed style whose rows run their "loom-activate" function.
GtkWidget *boxedList();
void setRowActivate(GtkWidget *row, std::function<void()> fn);
// A GtkGridView of AlbumCells over a Store row model (lazy paging).
GtkWidget *cellGrid(const std::string &modelId, const CellOptions &opts, std::function<void(JsonObject *)> open = {});

// A lazy GtkListView of rows (cover, title, subtitle, trailing, ⋯) over a Store row model.
struct RowListOptions {
    bool covers = true;
    bool round = false;
    std::string sectionRole;                                   // headers between groups (History's "section")
    const char *placeholderIcon = "audio-x-generic-symbolic";
    std::function<void(JsonObject *)> activate;                // row click
    std::function<void(GtkWidget *, JsonObject *)> more;       // ⋯ (unset = no button)
};
GtkWidget *rowListView(const std::string &modelId, const RowListOptions &opts);
// A list page: header title with "N <noun>", optional extra top bar, the list, an empty state.
// load runs when the page is shown.
Page listPage(const NavArgs &args, const std::string &title, const std::string &modelId, const std::string &noun,
              const RowListOptions &opts, GtkWidget *empty, std::function<void()> load, GtkWidget *topBar = nullptr);
// A paged cell grid page (albums of a genre, artists, composers).
Page gridPage(const NavArgs &args, const std::string &title, const std::string &modelId, const std::string &noun,
              const CellOptions &cell, GtkWidget *empty, std::function<void()> load, GtkWidget *topBar = nullptr);
// The ⋯ for a track row in a list.
void trackMenuFor(GtkWidget *anchor, JsonObject *row, const std::string &context, const J &extra = J());
// Listen Later / search / tag rows: what a click does by kind (Roon's activate).
void activateRow(JsonObject *row);

// Screenshot hooks (main.cpp --page <page> --key open:<name>): open a popover or state on the current page; the
// popover returned is saved next to the shot.
std::map<std::string, std::function<GtkWidget *()>> &pageShotHooks();

using PageFactory = AdwNavigationPage *(*)(const NavArgs &);
struct PageDef {
    const char *id;
    PageFactory make;
    bool root;            // a sidebar destination: replaces the navigation stack
};
const PageDef *findPage(const std::string &id);

// --- factories ---
AdwNavigationPage *pageHome(const NavArgs &);
// The MORE of a Home shelf: every row of home.<field> (args: field, title, kind, round).
AdwNavigationPage *pageHomeMore(const NavArgs &);
// Your top artists / releases (args: kind = artists | albums): the full list for a period.
AdwNavigationPage *pageHomeStats(const NavArgs &);
// Discover (loadDiscover): the shelves Roon builds from the library, reached from Home.
AdwNavigationPage *pageDiscover(const NavArgs &);
AdwNavigationPage *pageAlbums(const NavArgs &);
AdwNavigationPage *pageAlbum(const NavArgs &);
AdwNavigationPage *pageArtists(const NavArgs &);
AdwNavigationPage *pageComposers(const NavArgs &);
AdwNavigationPage *pageArtist(const NavArgs &);
AdwNavigationPage *pageWork(const NavArgs &);
AdwNavigationPage *pageTracks(const NavArgs &);
AdwNavigationPage *pageCompositions(const NavArgs &);
AdwNavigationPage *pageHistory(const NavArgs &);
AdwNavigationPage *pageListenLater(const NavArgs &);
AdwNavigationPage *pageMyLiveRadio(const NavArgs &);
// Live Radio (radio_pages.cpp): the browser, a section's More page (args: section, title, category), a category (key, title), a station (key)
AdwNavigationPage *pageLiveRadioBrowser(const NavArgs &);
AdwNavigationPage *pageRadioAll(const NavArgs &);
AdwNavigationPage *pageRadioCategory(const NavArgs &);
AdwNavigationPage *pageRadioStation(const NavArgs &);
// nugs (nugs_pages.cpp): a performance year's artists (year), a song's shows (song), a venue's shows (venue, name), the search's Shows (terms, tab)
AdwNavigationPage *pageNugsYear(const NavArgs &);
AdwNavigationPage *pageNugsSong(const NavArgs &);
AdwNavigationPage *pageNugsVenue(const NavArgs &);
AdwNavigationPage *pageNugsSearchAll(const NavArgs &);
AdwNavigationPage *pageNugsTracks(const NavArgs &);
AdwNavigationPage *pageExploreGenre(const NavArgs &);   // discover.cpp (HM-57): args genre, decade, header   // args: tracks (JSON [{title, artist, oid?}])
AdwNavigationPage *pageTags(const NavArgs &);
AdwNavigationPage *pageTag(const NavArgs &);
AdwNavigationPage *pageGenres(const NavArgs &);
AdwNavigationPage *pageGenre(const NavArgs &);
AdwNavigationPage *pageGenreAlbums(const NavArgs &);
AdwNavigationPage *pageGenreArtists(const NavArgs &);
AdwNavigationPage *pageGenreWorks(const NavArgs &);   // a genre's form: name, form (index in genre.worksByForm), title
AdwNavigationPage *pagePlaylists(const NavArgs &);
AdwNavigationPage *pagePlaylist(const NavArgs &);
AdwNavigationPage *pageFolders(const NavArgs &);
AdwNavigationPage *pageFolder(const NavArgs &);
AdwNavigationPage *pageSearch(const NavArgs &);
AdwNavigationPage *pageService(const NavArgs &);
AdwNavigationPage *pageServiceMore(const NavArgs &);
AdwNavigationPage *pageServiceGenre(const NavArgs &);
// Roon's view-all pages over a list a detail page holds (args prop, field, kind, title) and the Daily Mix page (args oid).
AdwNavigationPage *pageViewAll(const NavArgs &);
AdwNavigationPage *pageMix(const NavArgs &);
// Loom ARC only (arc_downloads.cpp, arc_muse.cpp): Downloads (args: tab = manual | smart | queued), Smart Downloads, MUSE, one of
// its blocks (args: block, base/ArcWords.h kBlocks) and its presets.
AdwNavigationPage *pageArcDownloads(const NavArgs &);
AdwNavigationPage *pageArcSmartDownloads(const NavArgs &);
AdwNavigationPage *pageArcMuse(const NavArgs &);
AdwNavigationPage *pageArcMuseDetail(const NavArgs &);
AdwNavigationPage *pageArcMusePresets(const NavArgs &);

// folderselect.cpp: the folder browser's selection (surface folder) and the composer page's compositions (surface composer).
class Selection;
struct TableCell;
void setupFolderSelection(const Page &p, Selection &sel);
GtkWidget *folderRowCheck(Selection &sel, TableCell *tc);
void folderRowCheckSync(GtkWidget *check, JsonObject *row);   // the check shows on track rows only
void setupComposerWorksSelection(const Page &p, Selection &sel, GtkWidget *tabs, std::function<std::vector<std::string>()> loadedWorkOids);
GtkWidget *withSelectionCheck(Selection &sel, const std::string &id, GtkWidget *child);

} // namespace loom::gtk
