// The app context every page and widget gets: the Store, the art loader, navigation and the
// shell's shared services (toasts, dialogs, the Now Playing sheet).
#pragma once

#include "ArtLoader.h"
#include "store.h"

#include <adwaita.h>
#include <gtk/gtk.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace loom::gtk {

// Where a page goes: its id plus string arguments ("key", "oid", "name", "location", "path",
// "terms", "section", "spec" (JSON), ...).
struct NavArgs {
    std::string page;
    std::map<std::string, std::string> a;
    std::string get(const std::string &k) const
    {
        auto it = a.find(k);
        return it == a.end() ? std::string() : it->second;
    }
    std::string toJson() const;
    static NavArgs fromJson(const std::string &text);
};

struct _GtkScrolledWindow;
GtkScrolledWindow *pageScroller(GtkWidget *w);   // the page's scrolled window holding its content (page memory, LB-124)

struct ShotOptions {
    std::string page, key, out;
    int delayMs = 2500;
    int scrollY = 0;
    int width = 0, height = 0;   // --size: the window's default size
    bool dark = false;
};

class Player;

class App {
public:
    explicit App(backend::Kind kind);   // which daemon: chosen before anything is read or connected

    Store store;
    ArtLoader art;
    AdwApplication *gapp = nullptr;
    AdwApplicationWindow *win = nullptr;
    AdwToastOverlay *toasts = nullptr;
    // Loom and Loom ARC keep their own window state.
    const char *configFolder() { return store.arcMode() ? "loom-gtk-arc" : "loom-gtk"; }
    const char *name() { return backend::displayName(store.ipc().kind()); }
    AdwOverlaySplitView *split = nullptr;
    AdwNavigationView *nav = nullptr;
    AdwBottomSheet *sheet = nullptr;
    AdwSidebar *sidebar = nullptr;
    Player *player = nullptr;
    ShotOptions shot;

    // --- navigation ---
    void navigate(const NavArgs &args);   // sidebar destinations replace the stack, the rest push
    void go(const std::string &page, std::map<std::string, std::string> a = {}) { navigate(NavArgs{page, std::move(a)}); }
    // `performer`: a row's openFrom, the guest whose artist page it is opened from (the album starts with a Focus on them).
    void openAlbum(const std::string &key, const std::string &performer = {})
    {
        if (!key.empty())
            go("album", performer.empty() ? std::map<std::string, std::string>{{"key", key}} : std::map<std::string, std::string>{{"key", key}, {"performer", performer}});
    }
    void openArtist(const std::string &key) { if (!key.empty()) go("artist", {{"key", key}}); }
    // An artist loomd named by its PerformerLite object (a menu entry or credit that came without the PerformerId): openArtist {oid}.
    void openArtistByOid(const std::string &oid) { if (!oid.empty()) go("artist", {{"oid", oid}}); }
    void openWork(const std::string &key) { if (!key.empty()) go("work", {{"key", key}}); }
    void openPlaylist(const std::string &oid) { if (!oid.empty()) go("playlist", {{"oid", oid}}); }
    void openGenre(const std::string &name) { if (!name.empty()) go("genre", {{"name", name}}); }
    void openTag(const std::string &id) { if (!id.empty()) go("tag", {{"id", id}}); }
    void openFolder(const std::string &location, const std::string &path) { if (!location.empty()) go("folder", {{"location", location}, {"path", path}}); }
    void back();
    void forward();
    NavArgs current() const;
    std::string currentTitle() const;
    bool isRootPage(const std::string &page) const;
    bool isServicePage(const std::string &page) const;
    void refreshCurrent();                 // streaming pages: ask the service again
    // Opens a link: loom://album/<key>, loom://artist/<key>, ..., http(s) in the browser.
    bool activateLink(const std::string &uri);
    void openUri(const std::string &uri);
    std::vector<std::string> launchArgs;   // argv[1..] as started, for "Restart now"
    void restart();                         // Roon's "Restart now": quit, and start this program again with the same arguments once this one is gone
    bool relaunch = false;                  // set by restart(); main() starts the new instance after g_application_run returns (the app is single-instance:
                                            // a child started earlier would only activate this dying one)
    void spawnSelf();

    // --- shell services ---
    void toast(const std::string &text);
    void present(AdwDialog *dialog);
    void openNowPlaying(const std::string &page = {});   // "" = keep the current tab
    void closeNowPlaying();
    void toggleNowPlaying();
    void search();

    // Local UI state (~/.config/loom-gtk/state.ini): bookmarks and window prefs.
    GKeyFile *state = nullptr;
    void saveState();
    struct Bookmark {
        std::string name;
        NavArgs args;
    };
    std::vector<Bookmark> bookmarks() const;
    void setBookmarks(const std::vector<Bookmark> &list);
    std::function<void()> bookmarksChanged;
    std::function<void()> onNavigated;     // the shell updates the sidebar selection

    std::vector<NavArgs> forwardStack;
    bool navigatingForward = false;
};

App &app();   // the single instance

} // namespace loom::gtk
