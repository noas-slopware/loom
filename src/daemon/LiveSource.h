// Fills RoonController from a real Core over the internal protocol (9332):
// discovery, the session, library pages, search, album pages.
// Zones, now playing, volume and transport come over the public API (9330) in
// MooSource; the two links connect and fail independently.
#pragma once

#include "ListModels.h"
#include "PagedQuery.h"
#include "intern/Calls.h"
#include "intern/FolderCalls.h"
#include "intern/LibraryPrefs.h"
#include "PublicLink.h"
#include "Sood.h"

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

namespace loom {

namespace intern { class Session; class ObjectGraph; class Remoting; struct CallResult; struct RoonObject; }
class RoonController;

class LiveSource : public QObject {
    Q_OBJECT
public:
    explicit LiveSource(RoonController *roon, QObject *parent = nullptr);
    void start();
    // Quit: give pages and queries back to the Core, then close both links quietly.
    void shutdown();
    ~LiveSource() override { shutdown(); }

private:
    void discover();
    void connectTo(const CoreInfo &core);
    void onReady();
    void onClosed(const QString &reason);
    void scheduleRetry();
    void handleCommand(const QString &command, const QVariantMap &args);
    void search(const QString &terms);
    void evaluateSearch();
    struct ResultRows;
    // Recent searches (Library::GetRecents "searches", AddRecentSearch, RemoveRecent).
    void loadRecentSearches();
    void buildRecents();
    void resetRecents();
    void addRecentSearch(const QVariantMap &item);
    void removeRecentSearches(const QStringList &ids);
    void openAlbum(const QString &key);
    void showAlbum(quint64 albumOid, const QVariantMap &base);
    void updateServices();
    void loadShelf(const QVariantMap &args);
    void followZone();
    const intern::RoonObject *internalZone() const;
    // The Core's current zones (Transport::Zones). The graph also keeps Zone objects the Core has
    // replaced (it recreates a zone after device setup) until the next sweep: never search those.
    QList<const intern::RoonObject *> liveZones() const;
    void play(const QString &method, const QStringList &extraTypes, const QByteArray &extraArgs, const QString &how, const QString &what);
    QList<quint64> albumTrackOids() const;
public:
    static QByteArray refListMember(const QList<quint64> &oids);
private:
    void publishCores();
    void publishProfiles();
    void restartLibrary();

    RoonController *m_roon;
    Sood m_sood;
    CoreInfo m_core;
    bool m_haveCore = false;
    QPointer<intern::Session> m_session;
    bool m_shuttingDown = false;
    PagedQuery *m_albums;
    PagedQuery *m_artists;
    PagedQuery *m_composers;
    PagedQuery *m_tracks;
    PagedQuery *m_works;
    PagedQuery *m_history;
    quint64 m_artistOid = 0;
    bool m_npIncomplete = false;
    // Live queue of the current zone: Queue::GetItems -> TransportItem oids (retained).
    quint64 m_queueOid = 0;
    QList<quint64> m_queueItems;
    QTimer m_queueRefresh;
    // Re-fills the queue rows while track objects are still arriving (no new GetItems), a few times at most.
    QTimer m_queueFill;
    int m_queueFillTries = 0;
    QTimer m_followZoneTimer;
    QTimer m_audioDevicesTimer;
    void loadQueue();
    // Library::<method>(<argType> target, Sooid profile, <ret>): retain the result, then call read()
    // on every FLUSH until it reports complete (max 20), handing each result to apply().
    using OneBoxRead = std::function<QVariantMap(const intern::ObjectGraph &, const QVariant &, bool *)>;
    void oneBox(const QString &method, const QString &argType, quint64 target, const QString &ret, OneBoxRead read,
                std::function<void(const QVariantMap &)> apply);
    // Same with any argument list (the genre OneBoxes take (string genre, Sooid profile)).
    void oneBoxCall(const QString &method, const QStringList &types, const QByteArray &args, OneBoxRead read,
                    std::function<void(const QVariantMap &)> apply);
    // Genre page: Library::GetGenre + genre OneBoxes into m_roon->genre(); answers for another
    // genre than m_genreName (the user moved on) are dropped.
    void openGenre(const QString &name);
    QList<std::pair<QString, QVariant>> composersCriteria() const;
    // Roon's General > Show hidden (RootBase.ShowHidden): IncludeHidden on genre calls and PlaySwim.
    bool showHidden() const;
    // Library.ClassicalComposerCount / ComposerCount -> m_roon->composerCounts(), again whenever the
    // Library object changes (the Core pushes new counts as the library changes).
    void updateComposerCounts();
    QMetaObject::Connection m_libraryConn;
    // Genres editor (Roon's dialog_genre_edit): GetGenreEditInfo -> m_roon->genreEdit(); save ->
    // Library::Edit(LibraryEdit{Genres: [GenreEdit]}).
    void loadGenreEdit(const QString &name);
    void saveGenreEdit(const QVariantMap &args);
    quint64 m_genreEditOid = 0;   // the GenreEditInfo's GenreLite (retained)
    QString m_genreName;
    quint64 m_genreOid = 0;
    PagedQuery *m_genreArtists = nullptr;
    QString m_reviewFor;   // album key whose review was requested
    // Library::GetLocalizedEntityText(Sooid? external, long id, kind, sources): every text Roon has,
    // ranked by the user's editorial-source order ({text, source, name, url, author}).
    void entityText(const QByteArray &external, quint64 id, const QString &kind, const QStringList &sources,
                    std::function<void(const QVariantList &)> done);
    void fillQueue();
    void publishPlaylists();
    quint64 profileObjectOid() const;
    void loadTags(std::function<void()> then = {});
    QList<quint64> m_tagOids;   // retained TagLite objects
    void loadList(const QString &name, const QVariantMap &args);
    // Refill a list from objects that may still be streaming in; rows -> m_roon->listModel(name).
    void fillList(const QString &name, quint64 retainRoot, std::function<QVariantList(const intern::ObjectGraph &, bool *)> rows);
    QHash<QString, quint64> m_listRoots;
    QHash<QString, int> m_listGen;   // fillList generation per list
    QMetaObject::Connection m_genreAlbumsConn;
    int m_tagsSeq = 0;          // Tags page queries in flight: only the newest fills the list
    void openTag(const QString &idHex);
    quint64 m_tagOid = 0;       // the open tag page's Tag (retained)
    int m_tagSeq = 0;
    QHash<QString, QVariantMap> m_pendingLists;   // loadList() before the session was ready
    QString m_pendingTag;
    QList<std::pair<QString, QVariant>> albumsCriteria() const;
    // Sorting and Focus (LiveFocus.cpp): <kind>QueryOrdering for a page's sort; the panel's
    // AlbumQueryInfo (retained, disposed when replaced), its View more lists, Create Smart Playlist.
    QVariant ordering(const QString &page) const;
    bool handleFocusCommand(const QString &command, const QVariantMap &args);
    void queryFocus();
    void dropFocus();
    void releaseFocus();
    void loadFocusMore(const QString &column, const QString &filter);
    QVariantList sortedRows(const QString &page, QVariantList rows) const;
    static QString displayName(const intern::RoonObject &performer);
    bool m_focusWatched = false;
    QString m_focusPage = QStringLiteral("albums");   // which browser's panel is open (albums | tracks | artists | composers | works)
    QString m_focusKind = QStringLiteral("Album");    // its <Kind>QueryInfo type
    quint64 m_focusInfo = 0;
    QString m_focusInfoKind = QStringLiteral("Album");   // the type of m_focusInfo, which can differ from m_focusKind while a newer one is asked for
    int m_focusSeq = 0;
    QList<quint64> m_focusHeld;       // objects the applied Focus values point at
    QList<quint64> m_focusMoreHeld;   // View more: the values of the open list
    int m_focusMoreSeq = 0;
    QMetaObject::Connection m_focusConn;
    // Settings > General browsing/sort prefs, sent with every library query.
    intern::BrowsePrefs m_browse;
    void applyPrefs();
    QList<std::pair<QString, QVariant>> withPrefs(const QString &kind, QList<std::pair<QString, QVariant>> criteria) const;
    void publishCorePrefs();
    void loadListenLaterPrefs();
    void publishDisplays();
    void publishAudioDevices();
    void publishExtensions();
    QSet<QString> m_autoPairAttempted;    // "extensionId#oid": one try per extension object
    QSet<QString> m_autoAuthAttempted;
    QSet<QString> m_userDisabledExtensions; // extension ids the user disabled (QSettings extensions/userDisabled)
    void loadZoneDsp();
    void publishZoneDsp();
    quint64 m_dspConfigOid = 0;
    quint64 m_dspEndpointOid = 0;
    bool m_dspLoading = false;
    int m_dspLoadSeq = 0;
    QSet<quint64> m_dspSubtree;    // everything reachable from the retained DspConfig
    QTimer m_museTimer;            // coalesces graph updates into one publish
    // Signal-path objects change all through playback; they only need the signalPath prop, not a
    // whole MUSE rebuild (which walks the DSP subtree).
    QTimer m_signalPathTimer;
    void publishSignalPath();
    void publishUpdates();
    bool handleUpdatesCommand(const QString &command, const QVariantMap &args);
    QString m_updatesChangeLog;
    void refreshAlbumFlags();
    void refreshArtistFlags();
    void publishStorage();
    bool handleStorageCommand(const QString &command, const QVariantMap &args);
    QTimer m_storageTimer;
    QList<quint64> m_storageHeld;   // Drives + FileSystemEntry objects the folder picker shows
    void resolveAlbum(quint64 oid, std::function<void(quint64)> fn);
    void publishRadio();
    bool handleRadioCommand(const QString &command, const QVariantMap &args);
    void museFollowZone();
    QString m_dspZoneKey;          // zone oid + endpoint oids the loaded DspConfig belongs to
    void museObjectChanged(quint64 oid, const QString &type);
    bool handleMuseCommand(const QString &command, const QVariantMap &args);
    QVariant museDump(quint64 oid, int depth) const;
    quint64 m_playlistOid = 0;
    QVariantList m_pendingDeletes;
    // Home: retained answers by section, rebuilt into m_roon->home() as objects land.
    QHash<QString, quint64> m_homeRoots;
    QHash<QString, QVariant> m_homeInline;   // sections answered with inline structs
    void loadHome();
    void loadHomeStats();   // What you've been listening to, for RoonController::homeStatsPeriod()
    void homeAnswer(const QString &section, const intern::CallResult &r);
    int m_statsSeq = 0;     // only the newest GetProfileStats answer lands
    bool buildHome();
    QMetaObject::Connection m_homeConn;
    int m_homeTries = 0;
    PagedQuery *m_genreAlbums = nullptr;   // now-playing credits still waiting for people to load   // PerformerLite of the artist page
    void openArtist(const QString &key);
    // Run fill() now and on every FLUSH until it reports complete (at most maxTries flushes).
    void untilComplete(std::function<bool()> fill, int maxTries = 20);
    // Composition (work) page: Library::GetWorkLite(long) -> header, GetWork(WorkBase) for the
    // description, the work OneBoxes, and All recordings (BrowseWorkTracks / BrowseWorkAlbums).
    void openWork(const QString &key);
    void mergeWork(int seq, const QVariantMap &add);
    void loadWorkBrowser();
    void moreWork();
    quint64 m_workOid = 0;       // WorkLite
    quint64 m_workFull = 0;      // Work (for ExternalWorkId)
    quint64 m_workBrowser = 0;   // WorkTracksBrowser | WorkAlbumsBrowser
    int m_workSeq = 0;
    int m_workBrowserSeq = 0;
    int m_workLoaded = 0;        // groups / albums asked for so far
    bool m_workCounted = false;  // header count comes from the page's first (default) browser
    // Artist page COMPOSITIONS tab: Library::BrowsePerformerWorks(Profile, PerformerLite, WorkBrowserSpec).
    void loadArtistWorks();
    void moreArtistWorks();
    void loadComposerSections(const QString &key, quint64 lite);
    quint64 m_artistWorksBrowser = 0;
    quint64 m_artistLibraryWorks = 0;
    int m_artistWorksSeq = 0;
    int m_artistWorksLoaded = 0;
    void fetchArtistHead(const QString &key, std::function<bool()> wanted, std::function<void(quint64)> onLite,
                         std::function<void(const QVariantMap &)> sink, std::function<void(quint64)> retained);
    bool albumReview(const intern::RoonObject &album, std::function<void(const QVariantList &)> done);
    void untilDone(std::function<bool()> ask, int tries);
    // Now Playing details (artist head, review, composition): only while its page wants them.
    void setNowPlayingDetails(bool on);
    void loadNowPlayingDetails(quint64 track, const QString &artistKey);
    bool m_npDetails = false;
    quint64 m_npDetailsTrack = 0;
    QVariantMap m_npExtra;               // review / composition of m_npDetailsTrack
    QList<quint64> m_npTrackRetained;    // its full Album / Work
    QList<quint64> m_npArtistRetained;   // the now-playing artist's PerformerLite / Performer
    void performerAlbums(quint64 lite, const QString &key, const QString &field, bool requireInLibrary, bool disableEquivalence);
    void trackAction(quint64 oid, const QString &action);
    // ⋯ menus (track / album / artist / playlist / queue item / the queue): what the menu shows and
    // what its entries do. Every mutation is a builder from intern/Calls.h.
    void itemMenu(const QString &kind, quint64 oid, const QVariantMap &hint);
    void itemAction(const QString &kind, quint64 oid, const QString &action, const QVariantMap &args);
    void moveQueueItem(quint64 item, quint64 onItem);
    void sendCall(quint64 target, const intern::Call &c, const QString &ok, const QString &failed, std::function<void()> after = {});
    QByteArray linkFor(const intern::RoonObject &o, const QString &kind) const;
    quint64 menuTarget(const QString &kind, quint64 oid) const;   // album/artist: the open page's object
    QList<quint64> trackIdsOf(const QString &kind, quint64 oid, const QVariantMap &args) const;
    void showFileInfo(quint64 track);
    quint64 m_tagTarget = 0;      // what the tag picker checks against (0 = the open album)

    // ---- LiveViews.cpp: the other library browsers (Tracks, Artists, Composers, Compositions, History, Genres): text filter,
    // heart, Focus values, "play everything in view", the per-page query criteria every restart site shares.
    QList<std::pair<QString, QVariant>> browserCriteria(const QString &page) const;
    void startBrowser(const QString &page);
    PagedQuery *browserQuery(const QString &page) const;
    bool handleViewCommand(const QString &command, const QVariantMap &args);
    void playBrowserView(const QString &page, const QString &how);
    QHash<QString, QList<quint64>> m_viewHeld;   // objects the applied Focus values of a page point at (retained)

    // ---- LiveMore.cpp: displays (modes, rename), queue tags and export, alerts, Discover and Home statistics, share links,
    // saved daily mixes (docs/ipc-protocol.md "Displays" ... "Round 3 additions").
    bool handleMoreCommand(const QString &command, const QVariantMap &args);
    void publishAlerts();
    void watchAlertEvents();
    void loadDiscover(int birthYear = 0, int maxCount = 0);
    void loadHomeStatsMore(const QString &kind, const QString &period);
    void exportQueue(const QString &scope);
    QList<quint64> queueTrackObjects(const QString &scope) const;
    QList<quint64> m_tagTargets;       // loadTagsFor / tagTarget over several tracks (the queue's "Add to tag")
    QList<QVariantMap> m_alertToasts;  // Broker::AlertIssued, newest last
    quint64 m_discoverOid = 0;
    int m_discoverSeq = 0;
    quint64 m_statsMoreOid = 0;
    int m_statsMoreSeq = 0;
    QString m_statsMoreKind;
    int m_exportSeq = 0;
    QList<quint64> m_exportHeld;

    // ---- LiveEdit.cpp: hide, rescan / re-identify / re-analyze, ratings and pick, versions, history, Listen Later
    // bulk, metadata editors (docs/ipc-protocol.md "Library edits").
    bool handleEditCommand(const QString &command, const QVariantMap &args);
    void sendLibraryCalls(const QList<intern::Call> &calls, const QString &failed, std::function<void()> after = {});
    void loadEditInfo(const QString &kind, quint64 oid);
    void saveEditInfo(const QVariantMap &args);
    void clearEditInfo();
    QList<quint64> m_editHeld;     // objects the open editor's info points at (retained)
    QVariantMap m_editLayers;      // field -> {file, meta} layers of the open editor, for Save's PreferLocalValue
    QVariantMap m_editInfoRaw;     // the received *EditInfo, to tell what changed
    QString m_editKind;
    quint64 m_editOid = 0;
    int m_editSeq = 0;
    // ---- LiveCoreSettings.cpp: Settings tabs (server, setup, ARC, backups, library), service logins, zone settings
    // and device setup, pause all / mute all.
    bool handleCoreSettingsCommand(const QString &command, const QVariantMap &args);
    void publishServerSettings();
    void publishBackups();
    void publishLibraryMaintenance();
    void publishServiceLogins();
    void publishZoneSetup();
    void loadMaintenance();
    void loadSkippedFiles();
    void loadImportSettings();
    void loadBackupItems(quint64 location);
    void beginZoneSetup(quint64 endpoint, const QString &kind);
    void endZoneSetup(bool commit);
    QTimer m_coreSettingsTimer;
    QVariantMap m_maintenance;     // counts, skipped, import: what the Library tab asked for so far
    QVariantList m_backupItems;
    quint64 m_backupItemsFor = 0;
    quint64 m_setupOid = 0;        // the open AudioDeviceSetup (retained), always committed or aborted
    quint64 m_setupEndpoint = 0;
    int m_setupSeq = 0;            // bumped by every begin / end: a late BeginSetup reply for an older one is aborted
    QString m_setupKind;
    QString m_setupError;
    QList<quint64> m_productHeld;
    QList<quint64> m_stationHeld;
    QVariantList m_products;
    // ---- LiveDiscover.cpp: search autocomplete, waveform, artist Essentials + concerts, radio feedback, Live Radio
    bool handleDiscoverCommand(const QString &command, const QVariantMap &args);
    bool loadDiscoverList(const QString &name, const QVariantMap &args);
    void publishWaveform();
    void loadArtistExtras(const QString &key);
    void suggest(const QString &terms);
    QString m_cancelKey;
    int m_suggestSeq = 0;
    QList<quint64> m_suggestHeld;
    quint64 m_waveList = 0;
    int m_waveCount = -1;
    QString m_extrasKey;
    QVariantMap m_extras;
    QVariantMap m_stationReceived;   // the ChannelData the open station editor was given
    QVariantMap m_liveRadio;
    void resetGapState();
    PublicLink m_public;
    QTimer m_retry;
    int m_attempt = 0;

    quint64 m_searchRoot = 0;
    int m_searchSeq = 0;
    QString m_searchTerms;
    QSet<quint64> m_searchWatch;   // every oid the shown results read
    bool m_searchDirty = false;
    QMetaObject::Connection m_searchConn;
    QMetaObject::Connection m_searchObjConn;
    QString m_pendingSearch;   // asked for before the link was ready
    quint64 m_recentsRoot = 0;
    bool m_recentsWanted = false;
    bool m_recentsLoading = false;
    QSet<quint64> m_recentsWatch;
    bool m_recentsDirty = false;
    QHash<QString, QVariantMap> m_recentItems;   // RecentId -> the RecentItem as sent
    QMetaObject::Connection m_recentsConn;
    QMetaObject::Connection m_recentsObjConn;
    quint64 m_albumOid = 0;
    QMetaObject::Connection m_albumConn;
    // Album::GetWorkCounts answer for m_workCountsFor (album key): WorkId -> {recordings, libraryRecordings}.
    QHash<quint64, QVariantMap> m_workCounts;
    QString m_workCountsFor;
    void loadWorkCounts(const QString &albumKey);
    QMetaObject::Connection m_serviceConn;
    QHash<QString, QList<quint64>> m_shelfRetained;   // every item fetched so far, per shelf key
    QHash<QString, int> m_shelfTotal;                  // the service's TotalCount
    QHash<QString, int> m_shelfGen;                    // bumped by a reload: older answers are dropped
    QSet<QString> m_shelfLoading;
    QHash<QString, QVariantMap> m_pendingShelves;      // asked for before the service was there
    quint64 m_lyricsTrack = 0;

    // Folders (intern/FolderCalls.h). A folder is named by its ContentLocation (location
    // id + relative path), resolved with GetFolder on every open, so history entries
    // survive the Core sweeping old Folder proxies and reconnects.
    void setupFolders();
    bool folderCommand(const QString &command, const QVariantMap &args);
    void loadFolderToplevel();
    void openFolder(const QString &location, const QString &path, const QString &filter);
    void publishFolder();
    QString folderRootName(const QString &location) const;
    QVariantMap folderHeader(const QString &location, const QString &path, QString rootName = {}) const;
    intern::folders::FolderQuery folderQuery() const;
    QString folderPathText(const intern::RoonObject &folder) const;
    PagedQuery *m_folderItems = nullptr;
    quint64 m_folderOid = 0;
    QString m_folderFilter;
    int m_folderSeq = 0;
};

} // namespace loom
