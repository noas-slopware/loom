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

#include "base/ArcWords.h"
#include "base/Loop.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace loom::tui {

using base::Json;

struct Options {
    std::string socket;
    bool arc = false;                      // --arc: Loom ARC, a client of arcd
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

// One row of a panel (Panels.cpp): the TUI's generic page for settings, dialogs, pickers and editors.
struct PRow {
    enum Kind { Text, Head, Item, Toggle, Field } kind = Text;
    std::string text, right;
    bool on = false, dim = false, err = false, enabled = true;
    std::function<void()> act;   // Enter / click
    std::function<void()> alt;   // M / right click: the row's own menu
};
PRow pHead(std::string t);
PRow pText(std::string t, bool dim = false);
PRow pItem(std::string t, std::string right, std::function<void()> act, std::function<void()> alt = nullptr);
PRow pToggle(std::string t, bool on, std::function<void()> act);
PRow pField(std::string label, std::string value, std::function<void()> act);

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
    // --- panels, prompts, item menus (Panels.cpp, Menus.cpp) ---
    struct Panel {
        std::string title, hint, picture;   // picture: an image key shown beside the rows, when there is room
        std::function<void(std::vector<PRow> &)> build;   // rebuilt every frame from the live props
        ListState st;
        std::vector<PRow> rows;
        bool scrollOnly = false;
        std::function<void()> onClose;
        std::function<bool(const InputEvent &, Panel &)> onKey;
    };
    void pushPanel(const std::string &title, std::function<void(std::vector<PRow> &)> build, const std::string &hint = {},
                   std::function<void()> onClose = nullptr, std::function<bool(const InputEvent &, Panel &)> onKey = nullptr);
    void popPanel();
    void closePanels();
    void drawPanel(const Rect &r);
    int panelPictureCols(const Panel &p, int rows) const;   // the columns its picture takes, 0 without one
    bool handlePanel(const InputEvent &e);
    std::vector<std::string> wrap(const std::string &text, int width) const;
    void addWrapped(std::vector<PRow> &rows, const std::string &text, bool dim = false, int indent = 0) const;
    // `secret`: stars instead of the text (a password).
    void openPrompt(const std::string &title, const std::string &initial, std::function<void(const std::string &)> submit, bool secret = false);
    void drawPrompt();
    void openItemMenu(const std::string &kind, const std::string &oid, Json hint = Json::object());
    void openItemMenuFor(const std::string &kind, std::vector<std::string> oids, Json hint = Json::object());
    void showItemMenu();
    void openQueueScope(const std::string &title, std::function<void(const std::string &)> next);
    // The item menu of a list row (Roon's right click / the three dots): `context` is the hint Roon's page passes.
    void openRowMenu(const Json &row, std::string kind, const std::string &context, Json hint = Json::object());
    void runMenuEntry(const Json &tm, const Json &entry);
    void openTagPicker(const std::string &kind, const std::string &oid);
    void openPlaylistPicker(const std::string &kind, const std::string &oid);
    void playlistDuplicatesAnswered();
    void openDropsInfo();
    struct DupWait {
        std::string playlist, newName;
        bool isNew = false, pending = false;
        std::function<void()> addAll, addNew;
    } m_dup;
    void openTextSheet();
    void openDeleteFlow();
    void openExportPanel();
    void openShareLink(const std::string &kind, const std::string &oid);
    void openCompose(const char *service, const char *name, const std::string &text);   // a post on Mastodon or Bluesky
    void openEditor(const std::string &kind, const std::string &oid);
    void openWork(const std::string &key);
    void openMix(const std::string &oid);
    void openAlbumInfo();
    void openAlbumCredits();
    void openAlbumVersions();
    void openArtistInfo();
    void openDrillInfo();
    void openImprover();
    void openPlaylistFolders();
    void openFolders(const std::string &location, const std::string &path);
    void openGenreByName(const std::string &name);
    void openPlaylistByOid(const std::string &oid, const std::string &title);
    void openTagByKey(const std::string &key, const std::string &title);
    // Playback.cpp, Zones.cpp
    std::string comingUp();
    void cycleLoop();
    void toggleShuffle();
    void playFeedbackChanged();
    void volumeStep(const std::string &output, const std::string &dir);
    void openVolumePanel();
    void openSignalPath();
    void openSleepTimer();
    void openAlerts();
    void openMessages();
    void openZoneList();
    void openZoneMenu(const Json &z);
    void openZoneInfo(const Json &z);
    void openGroup(const std::string &zoneId);
    void openTransfer();
    void openZoneSettings();
    void openDeviceSetupFor(const std::string &endpoint);
    void openZoneSetup(const std::string &kind, const std::string &endpoint);
    void openZoneSetupOpen();
    void openProductPicker(const std::string &filter, const std::string &deviceOid = {}, bool enable = false, const std::string &deviceName = {});
    void openAudioDevices();
    void enableDevice(const Json &d);
    void openDeviceMenu(const Json &d);
    void openDisplays();
    // NowPlaying.cpp
    void openNowPlayingPages();
    void openNowPlayingCustomize();
    void openAlbumCreditsOfPlaying();
    // Home.cpp
    void homeExtras(std::vector<Json> &out);
    void homeAction(const std::string &action, const Json &row);
    void openDailyPicks();
    void openListeningDetails();
    void openStatsMore(const std::string &kind);
    void openDiscover();
    // Editors.cpp
    void openMultiEditor(const std::string &kind, const std::vector<std::string> &oids);
    void openEditorPanel(const std::string &kind, const std::vector<std::string> &oids, bool multi);
    void addEditorField(std::vector<PRow> &rows, const std::string &key, const Json &u, const std::shared_ptr<Json> &pending);
    void openRevertEdits(const std::string &kind, const std::vector<std::string> &oids, bool multi, const Json &ei);
    void openEditorOptions(const std::string &kind, const std::vector<std::string> &oids);
    void openPlaylistEditor(const std::string &oid);
    void openTagEditor(const std::string &oid);
    void openHistoryEditor(const std::vector<std::string> &plays);
    // Detail.cpp: browser toolbars and Focus of the detail pages, the artist's tabs
    struct DetailSort {
        std::string text, value;
        bool asc = false;
    };
    struct DetailBar {
        std::string sortKey = "ordering", completeLabel;
        std::vector<DetailSort> sorts;
        bool completeDefault = true, libraryFavorites = true;
        Json focusCols = Json::array();
        std::function<Json()> viewNow, colsNow;
        std::function<const Json &()> countsNow;
        std::function<void(const Json &)> send;
    };
    void detailBar(std::vector<PRow> &rows, const Json &view, const DetailBar &bar);
    void openDetailFocus(const DetailBar &bar);
    void openArtistTabs();
    void openArtistDiscography(bool recordings);
    void openAllAlbums(const Json &group);
    void openArtistWorks();
    void openArtistShows();
    void openArtistConcerts();
    void openLabelBrowser(const std::string &name);
    void openNugsYear(const std::string &year);
    void openAlbumDiscs();
    void openDiscVersions(int disc, const std::string &memberKey);
    void openTrackCreditsMenu();
    void openCreditListing(const Json &credit);
    // Albumizer.cpp, Identify.cpp, EditorsMore.cpp
    void openAlbumizer(const Json &start);
    void openAlbumizerFind();
    void openAlbumizerAddTracks(const std::set<std::string> &tracks);
    void openIdentify(const std::string &albumOid);
    void openDiscIdentify(const std::string &albumOid, int media, int count);
    void openDiscList(const std::string &oid);
    void openDiscEditor(const std::string &oid, const Json &disc, int count);
    void openParentGenrePicker(const std::string &self, std::function<void(const std::string &, const std::string &)> fn);
    void openGenreEditor(const std::string &oid, const std::string &name);
    void openArtistPicker(const std::string &title, std::function<void(const Json &)> chosen);
    void openRolePicker(std::function<void(const std::string &)> chosen);
    void openManyEditor(const std::string &kind, const std::vector<std::string> &oids);
    // Focus.cpp
    Json focusView(const std::string &page) const;
    void focusApply(const std::string &page, Json focus);
    void openFocus();
    void openFocusMore(const std::string &cid);
    // Shell.cpp
    std::string statusLine() const;
    void alertsChanged();
    void openShellMenu();
    void openExports();
    void openNewPlaylistMenu();
    void openProfileMenu();
    void openCores();
    void openBookmarks();
    void addBookmarkHere();
    void openManageBookmarks();
    void bookmarkOpened();
    // Search.cpp
    const std::vector<std::pair<std::string, std::pair<std::string, std::string>>> &searchSections() const;
    void openSearchAll(const std::string &field);
    void searchOpenRow(const Json &row);
    std::vector<Json> searchSuggestions() const;
    void searchTyped();
    void drawSearchSuggest(const Rect &r);
    // Streaming.cpp
    void loadShelf(const std::string &svc, const std::string &method, const std::string &kind, const std::string &name, const std::string &path, bool more, int count);
    void openShelfRow(const std::string &svc, const Json &row, const std::string &kind);
    void openShelfList(const std::string &svc, const std::string &method, const std::string &title, const std::string &kind, const std::string &argKind, const std::string &name, const std::string &path);
    void openService(const std::string &svc, const std::string &label);
    void openBrowseMenu();
    void openLiveRadio();
    void openStationMenu(const Json &row);
    void openRadioCategory(const std::string &key);
    void openRadioStation(const std::string &key);
    void openAddStation();
    void openStationEditor(const std::string &key);
    void openStationEditorPanel();
    // Muse.cpp
    void openMuse();
    void openMuseRowMenu(const Json &item);
    void openManagePresets();
    void addMuseControl(std::vector<PRow> &rows, const Json &c);
    void sendSpec(const std::string &oid, Json spec);
    void addSpecRows(std::vector<PRow> &rows, const std::string &oid, const Json &spec);
    void openBandEditor(const std::string &oid, const Json &spec, int idx);
    void openMuseEditor(const std::string &itemOid);
    void openHeadphoneRows(std::vector<PRow> &rows, const Json &it);
    void openPeqOperation(const std::string &peqSub, const Json &op);
    // Settings.cpp
    PRow prefToggle(const std::string &label, const std::string &key, const std::string &help = {});
    PRow settingToggle(const std::string &label, const std::string &key);
    void openChoice(const std::string &title, const std::vector<std::pair<std::string, Json>> &opts, const std::function<void(const Json &)> &chosen);
    void openSettings(const std::string &tab = {});
    void openSettingsGeneral();
    void openAlbumDisplay();
    void openNameLanguages();
    void openEditorialSources();
    void openSettingsStorage();
    void openStorageMenu(const Json &loc);
    void openStorageBrowse(std::function<void(const std::string &)> picked, bool dropbox = false);   // dropbox: the backup choosers
    void openHelp();
    void openStorageOptions(const Json &loc, const std::string &entry);
    void openAddShare();
    void openSettingsServices();
    void openSettingsSetup();
    void openSettingsArc();
    void openSettingsProfiles();
    void openSettingsPlayActions();
    void openSettingsLibrary();
    void openSettingsBackups();
    void openBackupList(const std::string &location);
    void openSettingsExtensions();
    void openSettingsAbout();
    // SettingsMore.cpp
    void openImportSettings();
    void openGenreMappings();
    void openGenreMappingHelp();
    void openGenreMappingEditor(const Json &row);
    void openSkippedFiles();
    void openSkippedPathLocation(const Json &f);
    void openAnalysisMode();
    void openBackupScheduleEditor(const Json &existing);
    void openAuthorizations();
    void openExtensionSettings(const std::string &oid);
    void openImportDuplicates();
    bool m_importDupsOpen = false;
    void addStrip(std::vector<PRow> &rows, const std::string &title, const Json &items, const std::string &kindDefault, const std::string &context);
    void addChips(std::vector<PRow> &rows, const std::string &label, const Json &items, const std::function<void(const Json &)> &open);
    void copyText(const std::string &text);
    // A generic list of rows with `title`/`subtitle`/`trailing` (history, genres, tags, composers ...).
    void drawRows(const Rect &r, ListState &st, int count, const std::function<const Json &(int)> &rowAt, const std::function<void(const Json &)> &activate);
    void drawAlbum(const Rect &r);
    void drawArtist(const Rect &r);
    void drawHelp();
    void drawCover(const Rect &r, const std::string &key, int size);
    // A selectable row: highlight + click target (click selects, a second click activates).
    void listRow(const Rect &row, bool selected, ListState &st, int index, std::function<void()> activate, std::function<void()> menu = nullptr);
    void scrollTarget(const Rect &r, ListState &st, int count);
    int coverCols(int rows) const;

    // --- actions ---
    bool handleGlobal(const InputEvent &e);
    bool handleView(const InputEvent &e);
    bool menuKey();
    // Queue page (Queue.cpp)
    struct QRow {
        int idx;       // model row
        int skipped;   // > 0: the "N skipped items" row that stands for this many rows
    };
    std::vector<QRow> queueDisplay() const;
    bool handleQueue(const InputEvent &e);
    void queueActivate(int di);
    void openQueueRowMenu();
    void openRadioFeedback(const std::string &id);
    void openRadioMenu();
    void openQueueParts(const std::string &id);
    void openBeTheDj();
    void queueSelectMenu();
    void drawQueueBar(const Rect &r);
    // Selection bar (Select.cpp)
    struct SelCtx {
        std::string model, kind, surface, page;
        ListState *st = nullptr;
        bool ok = false;
    };
    SelCtx selCtx();
    std::string selOid(const SelCtx &c, int idx) const;
    int selCount() const;
    bool isMarked(const std::string &oid) const;
    Json selTarget() const;
    void selChanged();
    void clearMarks();
    bool selKey(const InputEvent &e);
    void drawSelectionBar(const Rect &r);
    void openMerge(const std::string &kind, std::vector<std::string> oids);
    // The selection bar inside a panel page (folder browser, a composer's compositions, Listen Later): `v` marks rows.
    struct PSel {
        std::string surface, kind, context;
        bool selectAll = false;   // Ctrl+A / Ctrl+D on the page (Roon's view-all pages)
        std::set<std::string> marked;
        std::map<int, std::string> oids;   // row index of the panel -> oid, filled by the page's build
    };
    void panelSelRow(std::vector<PRow> &rows, const std::shared_ptr<PSel> &ps, PRow row, const std::string &oid);
    void panelSelBar(std::vector<PRow> &rows, const std::shared_ptr<PSel> &ps);
    bool panelSelKey(const InputEvent &e, Panel &p, const std::shared_ptr<PSel> &ps);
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
        bool enabled = true;   // false: drawn dim and skipped
        bool heading = false;  // a title line, not selectable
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

    // --- Loom ARC (Arc.cpp, ArcMuse.cpp) ---
    bool arcMode() const { return m_o.arc; }
    // What the daemon can do (docs/arc-ipc.md): loomd's own pages and rows are left out without it.
    bool feature(const char *name) const { return m_ipc.feature(name); }
    const Json &arc(const char *name) const;
    void arcCall(const char *method, const Json &args = Json::object(), const std::string &done = {});
    std::string arcSetupStep() const;
    void arcPropChanged(const std::string &name);
    void openArcSetup();
    // --- the first run and signing in (SignIn.cpp) ---
    void onboardingChanged();
    void openOnboarding();
    void addAccountLogin(std::vector<PRow> &rows, const Json &login);
    void addLicense(std::vector<PRow> &rows, const Json &lic);
    void addSetupStep(std::vector<PRow> &rows, const std::string &step);
    void addSignInAddress(std::vector<PRow> &rows, const std::string &url);
    void openServiceSignIn(const std::string &id);
    bool m_setup = false;   // the setup page is open: it closes when loomd says so
    // --- YearOnRecord.cpp ---
    bool yearOnRecordOffered() const;
    void openYearOnRecord();
    void yearOnRecordChanged();
    void drawYearOnRecord(std::vector<PRow> &rows);
    void openYearOnRecordShare(const Json &page);
    bool m_yor = false, m_yorMusic = false, m_yorSharing = false;
    int m_yorPage = 0;
    void addArcLogin(std::vector<PRow> &rows);
    void addArcCores(std::vector<PRow> &rows);
    const Json &arcOutput() const;
    void openOutputs();
    Json arcDownloadOf(const std::string &type, const std::string &id);
    std::string arcDownloadText(const Json &row) const;
    void arcDownload(const std::string &type, const std::string &id, bool force = false);
    void arcRemoveDownload(const std::string &type, const std::string &id);
    void addArcDownloadRow(std::vector<PRow> &rows, const std::string &type, const std::string &id, bool downloadable);
    void openDownloads();
    void openSmartDownloads();
    void arcWord(std::vector<PRow> &rows, const std::string &label, const arcwords::Words &list, const std::string &now, std::function<void(const std::string &)> set);
    void addArcDownloadQuality(std::vector<PRow> &rows);
    void openSettingsAccount();
    void openSettingsPlayback();
    void arcHomeRows(std::vector<Json> &out);
    const Json &arcMuse(const char *block) const;
    void setArcMuse(const std::string &block, const Json &values);
    std::string arcMuseSummary(const arcwords::Block &b) const;
    void arcNumber(std::vector<PRow> &rows, const std::string &label, double now, double lo, double hi, const std::string &unit, std::function<void(double)> set);
    void arcRate(std::vector<PRow> &rows, const std::string &label, std::vector<int> rates, int now, std::function<void(int)> set);
    void askNewArcPreset();
    void openArcMuse();
    void openArcPresetMenu(const Json &preset);
    void openArcDevice();
    void openArcMuseBlock(const arcwords::Block &b);
    void addArcEq(std::vector<PRow> &rows);
    void openArcBand(size_t i);
    void removeArcBand(size_t i);
    void addArcHeadphones(std::vector<PRow> &rows);
    void openArcOpra(const std::string &title, const Json &args);
    bool m_arcSetup = false, m_arcAskProfile = false;   // the sign-in page is open; a server was picked there, so ask who listens
    std::string m_arcAsked;                             // the server and profile Continue Listening was asked for
    int m_arcBandRow = 0;                               // the equalizer page's row of its first band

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
    base::Timer m_escTimer, m_tick, m_lyricTimer, m_msgTimer, m_suggestTimer;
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
    bool m_help = false;
    int m_helpTop = 0;
    bool m_searchEditing = false, m_filterEditing = false;
    std::string m_searchText, m_filterText;
    std::string m_albumKey, m_artistKey;
    std::string m_message;
    std::vector<std::unique_ptr<Panel>> m_panels;
    struct Prompt {
        bool active = false;
        std::string title, text;
        std::function<void(const std::string &)> submit;
        bool secret = false;
    } m_prompt;
    bool m_menuWait = false;         // an itemMenu call is out: show trackMenu when it arrives
    std::string m_menuOid;
    std::set<std::string> m_marked;  // marked oids of the list on screen (with m_markAll: the ones NOT selected)
    bool m_markAll = false;
    std::string m_markModel, m_markKind, m_markSurface, m_markPage;
    std::set<std::string> m_qMarked, m_queueOpen;   // marked queue rows, expanded skipped groups (first row ids)
    std::string m_radioAdded, m_queueScope = "all", m_searchFilter;
    bool m_libOnly = false;
    int m_suggestSel = -1;
    std::set<std::string> m_toastsSeen, m_homeShelves;
    std::string m_comingTrack, m_comingDismissed;
    bool m_folderWait = false;
    std::string m_exportKind, m_exportOid;
    int m_menuToken = 0;
    struct SmartEdit {
        std::string oid, name, page;
    } m_smartEdit;   // a smart playlist whose Focus is being edited in the browser
    std::set<std::string> m_deviceShowAll;   // the audio device groups whose uncommon devices are shown
    size_t m_identifyDepth = 0;   // panels deep when the identify wizard opened (0: closed)
    std::string m_menuReq;
    Json m_menuHint = Json::object();
    bool m_sheetOpen = false, m_deleteOpen = false, m_resultOpen = false;
    std::function<void(const std::string &)> m_folderPicked;   // the folder browser's callback (storage, backups)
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
