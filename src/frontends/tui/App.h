// loom-tui: a full-screen terminal client of loomd. Redraws only when something happened (an IPC
// event, a key, a resize, an image that finished loading, a timer for the next second of the
// position or the next lyric line), and then only the cells that changed.
#pragma once

#include "Images.h"
#include "Screen.h"
#include "Term.h"

#include "client2/Http.h"
#include "client2/Ipc.h"
#include "client2/Store.h"
#include "client2/Text.h"

#include "base/Loop.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace loom::tui {

using base::Json;

struct Options {
    std::string socket;
    bool noSpawn = false;
    std::optional<ImageProtocol> images;   // --images / LOOM_TUI_IMAGES
    std::string theme = "auto";            // auto | light | dark
    bool probeOnly = false;
};

struct Theme {
    bool light = false;
    uint32_t accent, dim, selBg, rule, red, cover;
    static Theme make(bool light);
};

enum class View { NowPlaying, Queue, Library, Search, Lyrics, Muse, Browse, Album, Artist };

struct ListState {
    int sel = 0;
    int top = 0;
    void clamp(int count, int visible);
    void move(int delta, int count);
};

class App {
public:
    explicit App(Options o);
    ~App();
    int run();

private:
    // --- infrastructure ---
    void scheduleRender();
    void render();
    void onInput(uint32_t revents);
    void handle(const InputEvent &e);
    void onResize();
    void armTick();
    void armLyricTimer();
    void showMessage(const std::string &text, int ms = 5000);

    // --- drawing ---
    void drawTabs();
    void drawPlayer();
    void drawNowPlaying(const Rect &r);
    void drawQueue(const Rect &r);
    void drawLibrary(const Rect &r);
    void drawAlbums(const Rect &r);
    void drawArtists(const Rect &r);
    void drawTracks(const Rect &r);
    void drawSearch(const Rect &r);
    void drawLyrics(const Rect &r);
    void drawMuse(const Rect &r);
    void drawBrowse(const Rect &r);
    void drawMenu();
    // A generic list of rows with `title`/`subtitle`/`trailing` (history, genres, tags, composers ...).
    void drawRows(const Rect &r, ListState &st, int count, const std::function<const Json &(int)> &rowAt, const std::function<void(const Json &)> &activate);
    void drawAlbum(const Rect &r);
    void drawArtist(const Rect &r);
    void drawZonePicker();
    Rect zonePickerBand() const;
    void drawHelp();
    void drawCover(const Rect &r, const std::string &key, int size);
    // A selectable row: highlight + click target (click selects, a second click activates).
    void listRow(const Rect &row, bool selected, ListState &st, int index, std::function<void()> activate);
    void scrollTarget(const Rect &r, ListState &st, int count);
    int coverCols(int rows) const;

    // --- actions ---
    bool handleGlobal(const InputEvent &e);
    bool handleView(const InputEvent &e);
    bool handleBrowse(const InputEvent &e);
    bool handleMenu(const InputEvent &e);
    bool handleText(const InputEvent &e, std::string &text, std::function<void()> submit, std::function<void()> cancel);
    void go(View v);
    void back();
    void openAlbum(const std::string &key);
    void openArtist(const std::string &key);
    void playItem(const Json &row, const std::string &kind, const std::string &how);
    void transport(const std::string &method);
    void changeVolume(double delta);
    void toggleMute();
    void seekBy(double delta);
    void seekTo(double sec);
    void applyFilter();
    // The filter loomd applies to the open library tab (albumsView / browserViews[page]).
    std::string currentFilter() const;
    void confirm(const std::string &text, std::function<void()> yes);
    // A small pick-one overlay (the TUI's version of Roon's popup menus): j/k, Enter, a mnemonic key, Esc.
    struct MenuItem {
        std::string label;
        int key = 0;
        std::function<void()> fn;
    };
    void openMenu(const std::string &title, std::vector<MenuItem> items);
    // Sort menu of a page (Roon's sort dropdown: sortOptionsAll[page], chooseSort).
    void openSortMenu(const std::string &page);
    // "Play everything in view" (playBrowserView) for tracks, artists, composers, works.
    void openPlayViewMenu(const std::string &page);
    static const char *libPage(int tab);
    // Browse view: Home, History, Listen Later, Genres, Tags, Playlists.
    int browseCount();
    const Json &browseRow(int i);
    void browseLoad();
    void browseOpenRow(const Json &row);
    void browsePlay(const std::string &how);
    std::string browsePage() const;

    // --- data helpers ---
    std::string art(const std::string &key, int size) const;
    std::vector<Json> searchRows() const;   // flattened: {section} headers and items with "kind"
    std::vector<Json> artistRows() const;
    const Json &zone() const { return m_store.currentZone(); }
    void reloadLyrics();

    Options m_o;
    base::Loop &m_loop;
    client2::IpcClient m_ipc;
    client2::Store m_store;
    client2::HttpClient m_http;
    Term m_term;
    Caps m_caps;
    Screen m_screen;
    std::unique_ptr<Images> m_images;
    InputParser m_input;
    std::unique_ptr<base::IoWatch> m_stdin;
    base::Timer m_escTimer, m_tick, m_lyricTimer, m_msgTimer;
    Theme m_theme;
    bool m_renderQueued = false;
    bool m_quit = false;
    std::string m_status;        // connection state text

    // view state
    View m_view = View::NowPlaying;
    std::vector<View> m_backStack;
    int m_libTab = 0;            // 0 albums, 1 artists, 2 tracks, 3 composers, 4 compositions
    int m_browseTab = 0;
    ListState m_browse;
    std::string m_drillModel, m_drillTitle, m_drillKind, m_drillKey;   // an open genre / tag / playlist
    std::vector<Json> m_browseFlat;                                    // rows of the prop-based pages
    bool m_browseFilterEditing = false;
    std::string m_browseFilter;
    std::string m_menuTitle;
    std::vector<MenuItem> m_menu;
    int m_menuSel = 0;
    ListState m_queue, m_albums, m_artists, m_tracks, m_composers, m_works, m_search, m_album, m_artist, m_muse, m_zones, m_lyrics;
    int m_gridCols = 1;
    bool m_help = false, m_zonePicker = false;
    bool m_searchEditing = false, m_filterEditing = false;
    std::string m_searchText, m_filterText;
    std::string m_albumKey, m_artistKey;
    std::string m_message;
    std::string m_confirmText;
    std::function<void()> m_confirmYes;
    std::vector<client2::LyricLine> m_lines;
    int m_lyricIdx = -1;
    std::string m_pendingArtistPlay;   // "how" to play once the artist page is loaded

    struct Hit {
        Rect r;
        std::function<void(const InputEvent &)> fn;
    };
    std::vector<Hit> m_hits;
    int m_lastClickIndex = -1;
    ListState *m_lastClickList = nullptr;
    base::Lifetime m_life;
};

} // namespace loom::tui
