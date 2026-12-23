// RoonController without Qt, the daemon's half (src/core/RoonController.{h,cpp}, RoonControllerIpc.cpp,
// Sorting.cpp): what loomd's LiveSource, PublicLink and DaemonServer used. The frontend-only parts
// (mock data, QML-facing invokables that only emit commandRequested, remote mode) stay in src/core.
//
// Every QObject property the Qt daemon exported (RoonController::exportProperties) is a prop in
// DaemonState::props. A setter here is the Qt setter: it stores the value (props.set compares, so the
// Qt setters that emitted unconditionally and the ones that compared first both send only changes) and
// does whatever else the Qt setter did. A getter reads the prop back.
//
// Settings live in Loom.conf (DaemonState::settingsFile(), QSettings' file). The Qt daemon recomputed
// the settings-derived props (prefs, the setting keys, tagsView, webDisplayUrl, sortOptionsAll,
// manualCoreHost, ...) from QSettings on every props flush; here they are written to the store when
// this process changes them (refreshSettingsProps()).
#pragma once

#include "DaemonState.h"

#include "base/Json.h"

#include "base/Loop.h"

#include <functional>
#include <memory>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

// A playlist row's line as Roon writes it ("181 tracks, 12 hours") (src/core playlistSubtitle).
std::string playlistSubtitle(int tracks, int64_t seconds);

class Controller : public DaemonCommands {
public:
    explicit Controller(DaemonState &state);
    ~Controller() override;
    Controller(const Controller &) = delete;
    Controller &operator=(const Controller &) = delete;

    DaemonState &state() { return m_state; }
    PropStore &props() { return m_state.props; }

    // Every prop exportProperties() listed, at its initial value (RoonController's member defaults,
    // the settings, the sort table), seeded into the store before the server listens.
    void seedProps();
    // Recompute every settings-derived prop from Loom.conf and write the ones that changed.
    void refreshSettingsProps();

    // ---- DaemonCommands ------------------------------------------------------------------------
    void chooseSort(const std::string &page, const std::string &key) override;
    void setTagsView(const Json &view) override;
    void setFolderView(const Json &view) override;
    void refreshShelves() override;
    void setPref(const std::string &key, const Json &value) override;
    bool applySetting(const std::string &key, const Json &value) override;
    void setAutoApproveExtensions(bool on) override;
    void setManualCoreHost(const std::string &host) override;

    // ---- messages and commands ----------------------------------------------------------------
    void notify(const std::string &text) { m_state.notify(text); }
    void command(const std::string &name, const Json &args) { m_state.command(name, args); }
    // RoonController's invokables that only emitted commandRequested, kept by name for the port.
    void search(const std::string &terms) { command("search", Json{{"terms", terms}}); }
    void trackAction(const std::string &oid, const std::string &action) { command("trackAction", Json{{"oid", oid}, {"action", action}}); }
    void loadZoneDsp() { command("loadZoneDsp", Json::object()); }
    void setDspEnabled(bool on) { command("setDspEnabled", Json{{"on", on}}); }
    void loadDspPreset(const std::string &oid) { command("loadDspPreset", Json{{"oid", oid}}); }
    void loadList(const std::string &name, const Json &args);   // commandRequested("loadList", args + name)
    void emitPlaylistDeleted(const std::string &oid) { m_state.emitPlaylistDeleted(oid); }
    void emitFolderResolved(const std::string &location, const std::string &path) { m_state.emitFolderResolved(location, path); }

    // ---- connection ---------------------------------------------------------------------------
    std::string coreName() const { return loom::base::jstr(get("coreName")); }
    std::string publicLink() const { return loom::base::jstr(get("publicLink")); }
    std::string internalLink() const { return loom::base::jstr(get("internalLink")); }
    void setConnection(const std::string &coreName, const std::string &publicLink, const std::string &internalLink);
    void setPublicLink(const std::string &s) { m_state.setPublicLink(s); }
    void setInternalLink(const std::string &s) { m_state.setInternalLink(s); }
    void setCoreName(const std::string &s) { m_state.setCoreName(s); }
    std::string artBase() const { return m_state.artBase(); }
    void setArtBase(const std::string &base);   // also webDisplayUrl
    std::string artUrl(const std::string &key, int size = 0, const std::string &aspect = "1by1") const { return m_state.artUrl(key, size, aspect); }
    std::string webDisplayUrl() const;
    std::string selfExtensionId() const { return loom::base::jstr(get("selfExtensionId")); }
    void setSelfExtensionId(const std::string &id) { set("selfExtensionId", id); }
    Json cores() const { return get("cores"); }
    void setCores(const Json &cores, const std::string &currentId, const std::string &version);
    Json profiles() const { return get("profiles"); }
    void setProfiles(const Json &profiles, const std::string &current);
    Json services() const { return get("services"); }
    void setServices(const Json &s) { set("services", s); }

    // ---- zones and playback (DaemonState) -------------------------------------------------------
    Json zones() const { return get("zones"); }
    void setZones(const Json &zones) { m_state.setZones(zones); }
    std::string currentZoneId() const { return m_state.currentZoneId(); }
    void setCurrentZoneId(const std::string &id) { m_state.setCurrentZoneId(id); }
    Json currentZone() const { return m_state.currentZone(); }
    Json nowPlaying() const { return m_state.nowPlaying(); }
    double position() const { return m_state.position(); }
    bool playing() const { return m_state.playing(); }
    void setPlayback(double seconds, bool playing, bool exactTick = false) { m_state.setPlayback(seconds, playing, exactTick); }
    void playPause() { m_state.playPause(); }
    void next() { m_state.next(); }
    void previous() { m_state.previous(); }
    void stop() { m_state.stop(); }
    void seekMs(int64_t ms) { m_state.seekMs(ms); }
    void setVolume(const std::string &outputId, int value) { m_state.setVolume(outputId, value); }
    void setLoop(const std::string &mode) { m_state.setLoop(mode); }
    void setShuffle(bool on) { m_state.setShuffle(on); }

    // ---- lyrics -------------------------------------------------------------------------------
    struct LyricsQuery {
        std::string title, artist, album;
        int durationSeconds = 0;
    };
    // RoonController::requestLyrics as loomd ran it (no DMS provider in the daemon): the Roon
    // fallback when lyrics/roonFallback is on, else the lyrics are cleared.
    void requestLyrics(const LyricsQuery &q, std::function<void()> roonFallback);
    void setLyricsData(const std::string &lrc, const std::string &plain, const std::string &source) { m_state.setLyricsData(lrc, plain, source); }
    void clearLyricsData() { m_state.clearLyricsData(); }
    const std::string &lastLyricsLrc() const { return m_state.lastLyricsLrc(); }
    const std::string &lastLyricsPlain() const { return m_state.lastLyricsPlain(); }
    const std::string &lastLyricsSource() const { return m_state.lastLyricsSource(); }

    // ---- models (ModelStore) ---------------------------------------------------------------------
    RowModel *rowQueue() { return m_state.models.rows("queue"); }
    RowModel *rowAlbums() { return m_state.models.rows("albums"); }
    RowModel *rowRecent() { return m_state.models.rows("recent"); }
    RowModel *rowDailyPicks() { return m_state.models.rows("dailyPicks"); }
    RowModel *rowPlaylists() { return m_state.models.rows("playlists"); }
    RowModel *rowRailPlaylists() { return m_state.models.rows("railPlaylists"); }
    void setAlbumsModel(Model *m) { m_state.models.setModel("albums", m); }
    void setArtistsModel(Model *m) { m_state.models.setModel("artists", m); }
    void setLibraryModel(const std::string &name, Model *m) { m_state.models.setModel("library:" + name, m); }
    RowModel *listModel(const std::string &name) { return m_state.models.listModel(name); }
    Model *list(const std::string &name) { return listModel(name); }
    RowModel *shelfModel(const std::string &key) { return m_state.models.shelfModel(key); }
    static std::string shelfKey(const std::string &service, const std::string &method, const Json &args);
    // Keys refreshShelves() marked; a "shelf" load takes its key out (RoonController::m_staleShelves).
    bool takeStaleShelf(const std::string &key) { return m_staleShelves.erase(key) > 0; }

    // ---- playlists ---------------------------------------------------------------------------------
    // The rows LiveSource publishes; sorted (playlistsSort / railPlaylistsSort) into the
    // playlists and railPlaylists models (RoonController::republishPlaylists).
    void setPlaylistRows(const Json &rows);
    Json playlistRow(const std::string &oid) const;
    void setPlaylistFolders(const Json &f) { set("playlistFolders", f); }
    void republishPlaylists();

    // ---- props with plain setters (RoonController's inline setters) ---------------------------------
    // Each name is the prop; the getter returns the stored value ({} / [] when unset).
#define LOOM_PROP_MAP(Get, Set, Name) \
    Json Get() const { return get(Name); } \
    void Set(const Json &v) { set(Name, v); }
    LOOM_PROP_MAP(album, setAlbum, "album")
    LOOM_PROP_MAP(artist, setArtist, "artist")
    LOOM_PROP_MAP(work, setWork, "work")
    LOOM_PROP_MAP(genre, setGenre, "genre")
    LOOM_PROP_MAP(genreEdit, setGenreEdit, "genreEdit")
    LOOM_PROP_MAP(composerCounts, setComposerCounts, "composerCounts")
    LOOM_PROP_MAP(trackMenu, setTrackMenu, "trackMenu")
    LOOM_PROP_MAP(trackSheet, setTrackSheet, "trackSheet")
    LOOM_PROP_MAP(nowPlayingInfo, setNowPlayingInfo, "nowPlayingInfo")
    LOOM_PROP_MAP(nowPlayingArtist, setNowPlayingArtist, "nowPlayingArtist")
    LOOM_PROP_MAP(tags, setTags, "tags")
    LOOM_PROP_MAP(tagInfo, setTagInfo, "tagInfo")
    LOOM_PROP_MAP(focusColumns, setFocusColumns, "focusColumns")
    LOOM_PROP_MAP(focusMore, setFocusMore, "focusMore")
    LOOM_PROP_MAP(playlistInfo, setPlaylistInfo, "playlistInfo")
    LOOM_PROP_MAP(playlistImprover, setPlaylistImprover, "playlistImprover")
    LOOM_PROP_MAP(deletePreview, setDeletePreview, "deletePreview")
    LOOM_PROP_MAP(deleteResult, setDeleteResult, "deleteResult")
    LOOM_PROP_MAP(folderInfo, setFolderInfo, "folderInfo")
    LOOM_PROP_MAP(home, setHome, "home")
    LOOM_PROP_MAP(searchView, setSearchView, "searchView")
    LOOM_PROP_MAP(recentSearches, setRecentSearches, "recentSearches")
    LOOM_PROP_MAP(zoneSettings, setZoneSettings, "zoneSettings")
    LOOM_PROP_MAP(corePrefs, setCorePrefs, "corePrefs")
    LOOM_PROP_MAP(listenLaterPrefs, setListenLaterPrefs, "listenLaterPrefs")
    LOOM_PROP_MAP(displays, setDisplays, "displays")
    LOOM_PROP_MAP(zoneDsp, setZoneDsp, "zoneDsp")
    LOOM_PROP_MAP(signalPath, setSignalPath, "signalPath")
    LOOM_PROP_MAP(updates, setUpdates, "updates")
    LOOM_PROP_MAP(storage, setStorage, "storage")
    LOOM_PROP_MAP(storageBrowse, setStorageBrowse, "storageBrowse")
    LOOM_PROP_MAP(editInfo, setEditInfo, "editInfo")
    LOOM_PROP_MAP(serverSettings, setServerSettings, "serverSettings")
    LOOM_PROP_MAP(backups, setBackups, "backups")
    LOOM_PROP_MAP(libraryMaintenance, setLibraryMaintenance, "libraryMaintenance")
    LOOM_PROP_MAP(serviceLogins, setServiceLogins, "serviceLogins")
    LOOM_PROP_MAP(zoneSetup, setZoneSetup, "zoneSetup")
    LOOM_PROP_MAP(searchSuggest, setSearchSuggest, "searchSuggest")
    LOOM_PROP_MAP(waveform, setWaveform, "waveform")
    LOOM_PROP_MAP(artistExtras, setArtistExtras, "artistExtras")
    LOOM_PROP_MAP(alerts, setAlerts, "alerts")
    LOOM_PROP_MAP(discover, setDiscover, "discover")
    LOOM_PROP_MAP(homeStatsMore, setHomeStatsMore, "homeStatsMore")
    LOOM_PROP_MAP(exportInfo, setExportInfo, "exportInfo")
    LOOM_PROP_MAP(shareLink, setShareLink, "shareLink")
    LOOM_PROP_MAP(yearOnRecord, setYearOnRecord, "yearOnRecord")   // loomd2 only, not seeded (docs "Year On Record")
    LOOM_PROP_MAP(yearOnRecordSound, setYearOnRecordSound, "yearOnRecordSound")   // the same
    LOOM_PROP_MAP(albumImages, setAlbumImages, "albumImages")   // loomd2 only, not seeded (docs "Item menus")
    LOOM_PROP_MAP(queueParts, setQueueParts, "queueParts")      // loomd2 only, not seeded (docs "Item menus", Queue row)
    LOOM_PROP_MAP(selectionBar, setSelectionBar, "selectionBar")   // loomd2 only, not seeded (docs "Selection bar")
    LOOM_PROP_MAP(mergeInfo, setMergeInfo, "mergeInfo")            // loomd2 only, not seeded (docs "Selection bar", Merge)
    LOOM_PROP_MAP(editPicker, setEditPicker, "editPicker")         // loomd2 only, not seeded (docs "Editors")
    LOOM_PROP_MAP(libraryMappings, setLibraryMappings, "libraryMappings")   // loomd2 only (docs "Editors", un-merge)
    LOOM_PROP_MAP(identify, setIdentify, "identify")               // loomd2 only (docs "Editors", metadata wizard)
    LOOM_PROP_MAP(albumizer, setAlbumizer, "albumizer")            // loomd2 only (docs "Editors", track grouping)
    LOOM_PROP_MAP(liveRadio, setLiveRadio, "liveRadio")
    LOOM_PROP_MAP(radioInfo, setRadioInfo, "radioInfo")
    LOOM_PROP_MAP(queueInfo, setQueueInfo, "queueInfo")
    LOOM_PROP_MAP(dspUploadResult, setDspUploadResult, "dspUploadResult")
    LOOM_PROP_MAP(dspHeadphoneDb, setDspHeadphoneDb, "dspHeadphoneDb")
    LOOM_PROP_MAP(raatEndpoint, setRaatEndpoint, "raatEndpoint")
    LOOM_PROP_MAP(mprisStatus, setMprisStatus, "mprisStatus")
    LOOM_PROP_MAP(audioDevices, setAudioDevices, "audioDevices")
    LOOM_PROP_MAP(extensions, setExtensions, "extensions")
    LOOM_PROP_MAP(extensionAuthorizations, setExtensionAuthorizations, "extensionAuthorizations")
#undef LOOM_PROP_MAP
    std::string foldersStatus() const { return loom::base::jstr(get("foldersStatus")); }
    void setFoldersStatus(const std::string &s) { set("foldersStatus", s); }
    std::string focusPage() const { return loom::base::jstr(get("focusPage")); }
    void setFocusPage(const std::string &p) { set("focusPage", p); }
    void clearDeletePreview() { setDeletePreview(Json::object()); }

    // ---- views and sorts ------------------------------------------------------------------------
    Json albumsView() const { return get("albumsView"); }
    void setAlbumsView(const Json &v) { m_state.setAlbumsView(v); }
    Json browserViews() const { return get("browserViews"); }
    Json browserView(const std::string &page) const;   // {} when none
    void setBrowserView(const std::string &page, const Json &v) { m_state.setBrowserView(page, v); }
    Json sorts() const { return get("sorts"); }
    Json sortFor(const std::string &page) const;        // sorts[page], {} when none
    Json sortOptionsAll() const;
    // A source without all of Roon's orders: the sort keys it has per page (a page that is not named keeps all).
    void limitSorts(std::map<std::string, std::set<std::string>> keys);
    Json tagsView() const;                              // {sort, shared, profile, filter, ready}
    void setTagsReady(bool on);
    Json folderView() const;

    // ---- settings (Loom.conf) ---------------------------------------------------------------------
    Json prefs() const;
    bool lyricsFromDms() const;
    bool lyricsRoonFallback() const;
    bool playlistsInRail() const;
    bool railStartsExpanded() const;
    bool nowPlayingLyrics() const;
    Json nowPlayingPages() const;
    bool nowPlayingFormat() const;
    std::string composerCredits() const;
    bool showTrackNumbers() const;
    bool showPlaylistLinks() const;
    bool showTagLinks() const;
    Json nameLanguages() const;
    std::vector<std::string> enabledNameLanguages() const;
    Json editorialList() const;
    std::vector<std::string> editorialSources() const;
    std::map<std::string, std::string> editorialSourceNames() const;
    bool autoApproveExtensions() const;
    std::string manualCoreHost() const;   // LOOM_CORE_HOST / DUXROON_CORE_HOST, else core/manualHost
    bool listenLaterOnHome() const;
    bool composersClassicalOnly() const;
    Json subgenreOrder() const;
    std::string homeStatsPeriod() const;
    Json playlistSort(const std::string &where) const;   // "page" | "rail": {key, ascending}
    // Settings > Play actions (Roon's client setting play_actions; live/PlayActions2.h): Gplaybuttons, [{id, items: [roon ids]}].
    Json playActionLists() const;
    void setPlayActionLists(const Json &lists);
    // Roon Radio's popups (Roon's client settings hide_radio_popup, hide_disable_popup, radio_popup_count).
    Json radioPopups() const;
    void setRadioPopups(const Json &patch);

    void setNameLanguages(const Json &langs);
    void setEditorialList(const Json &list);
    void setComposerCredits(const std::string &v);
    void setNowPlayingPages(const Json &pages);
    void setHomeStatsPeriod(const std::string &period);
    void setSubgenreOrder(const std::string &order, bool ascending);
    void setComposersClassicalOnly(bool on);
    void setPlaylistSortOrder(const std::string &where, const std::string &key, bool ascending);
    // The boolean settings (storeSetting): ui/..., lyrics/... in Loom.conf.
    void setBoolSetting(const std::string &name, bool on);

    // The setting keys exportSettings() listed, in its order.
    static const std::vector<std::string> &settingKeys();
    Json exportSettings() const;

private:
    const Json &get(std::string_view name) const { return m_state.props.get(name); }
    void set(const std::string &name, Json v) { m_state.props.set(name, std::move(v)); }
    bool boolSetting(const std::string &key, bool def) const;
    void loadSorts();
    Json readSorts() const;
    bool sortOffered(const std::string &page, const std::string &key) const;
    std::map<std::string, std::set<std::string>> m_sortKeys;
    void prefsChanged() { refreshSettingsProps(); }
    // Qt frontends write some keys straight into Loom.conf (QSettings); the Qt loomd re-read it at
    // every flush. loomd2 watches the file with inotify and refreshes the derived props on a change.
    void watchSettingsFile();
    void onSettingsDirEvent();

    DaemonState &m_state;
    std::set<std::string> m_staleShelves;
    std::string m_tagsProfile, m_tagsFilter;
    bool m_tagsReady = false;
    std::vector<loom::base::ScopedConnection> m_conns;
    int m_inotifyFd = -1;
    std::string m_settingsBase;   // Loom.conf's file name inside its directory
    std::unique_ptr<loom::base::IoWatch> m_settingsWatch;
    // Play actions as this session set them: a category saved empty stays empty until loomd restarts (Roon's loader drops
    // empty lists, its running client keeps them). null = read Loom.conf / Roon's file.
    Json m_playActionsSession;
};

} // namespace loom::daemon2
