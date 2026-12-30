// LiveSource without Qt (src/daemon/LiveSource.h and every Live*.cpp): fills the daemon's props and
// models from a real Core over the internal protocol (9332): discovery, the session, library pages,
// search, album pages and the rest, zones, now playing, volume and transport included (LiveTransport2.cpp).
//
// Member for member the Qt class. The port's types:
//   QString -> std::string, QStringList -> std::vector<std::string>, QVariantMap / QVariantList that
//   end up in props or rows -> Json, graph values -> intern2::Value / ValueMap / ValueList,
//   QByteArray -> Bytes, quint64 -> uint64_t, QList<quint64> -> std::vector<uint64_t>,
//   QSet -> std::set, QHash -> std::map, QTimer -> loom::base::Timer,
//   QMetaObject::Connection -> loom::base::ScopedConnection, QPointer<Session> -> SessionPtr,
//   RoonController *m_roon -> Controller &m_roon (same method names).
#pragma once

#include "PagedQuery2.h"
#include "PlayActions2.h"
#include "Soundtrack2.h"

#include "daemon2/Controller.h"
#include "daemon2/DaemonState.h"

#include "roon2/Sood.h"
#include "roon2/intern/Args.h"
#include "roon2/intern/Calls.h"
#include "roon2/intern/FolderCalls.h"
#include "roon2/intern/LibraryPrefs.h"
#include "roon2/intern/ObjectGraph.h"
#include "roon2/intern/Remoting.h"
#include "roon2/intern/Session.h"

#include "base/Bytes.h"
#include "base/Json.h"
#include "base/Loop.h"
#include "base/Signal.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace loom::daemon2 {

// QPointer<intern2::Session>: null once the session starts being destroyed. Comparing two SessionPtrs
// compares the sessions (a new session at a reused address never equals an old pointer's).
class SessionPtr {
public:
    SessionPtr() = default;
    SessionPtr(intern2::Session *s) : m_s(s), m_alive(s ? s->lifeGuard() : loom::base::Guard()) {}
    intern2::Session *get() const { return m_alive ? m_s : nullptr; }
    intern2::Session *operator->() const { return get(); }
    explicit operator bool() const { return get() != nullptr; }
    bool operator==(const SessionPtr &o) const { return get() == o.get(); }
    bool operator==(const intern2::Session *s) const { return get() == s; }

private:
    intern2::Session *m_s = nullptr;
    loom::base::Guard m_alive;
};

class LiveSource2 : public DaemonSource {
public:
    LiveSource2(DaemonState &state, Controller &roon);
    ~LiveSource2() override;
    LiveSource2(const LiveSource2 &) = delete;
    LiveSource2 &operator=(const LiveSource2 &) = delete;

    // DaemonSource
    DaemonCommands &commands() override { return m_roon; }
    void start() override;
    // Quit: give pages and queries back to the Core, then close both links quietly.
    void shutdown() override;
    // An artist's discography has so many albums of each group, and artistDiscographyMore asks for more: some have more
    // than ten thousand. 0: all of them at once.
    void setDiscographyWindow(int albums) { m_discographyWindow = albums; }

    // IList<T> of refs as a struct member (propType 23): int(bodyLen) + flexInt(n) + flexLong(oid)...
    static loom::base::Bytes refListMember(const std::vector<uint64_t> &oids);

private:
    using Bytes = loom::base::Bytes;
    using ObjectGraph = intern2::ObjectGraph;
    using RoonObject = intern2::RoonObject;
    using Value = intern2::Value;
    using ValueMap = intern2::ValueMap;
    using ValueList = intern2::ValueList;
    using Fields = intern2::Fields;
    using CallResult = intern2::CallResult;
    using Session = intern2::Session;
    using Timer = loom::base::Timer;
    using ScopedConnection = loom::base::ScopedConnection;

    // ---- LiveSource.cpp ----------------------------------------------------------------------------
    void discover();
    void connectTo(const roon2::CoreInfo &core);
    void onReady();
    void loadPages();
    void dropSession();
    void onClosed(const std::string &reason);
    void scheduleRetry();
    void handleCommand(const std::string &command, const Json &args);
    void search(const std::string &terms);
    void evaluateSearch();
    void evaluateSearchSoon();   // in the next turn, once
    struct ResultRows;
    // Recent searches (Library::GetRecents "searches", AddRecentSearch, RemoveRecent).
    void loadRecentSearches();
    void buildRecents();
    void resetRecents();
    void addRecentSearch(const Json &item);
    void removeRecentSearches(const std::vector<std::string> &ids);
    void openAlbum(const std::string &key, const std::string &performer = {});   // performer: whose page it is opened from
    void showAlbum(uint64_t albumOid, const Json &base, const std::string &performer = {});
    void updateServices();
    void loadShelf(const Json &args);
    void followZone();
    const RoonObject *internalZone() const;
    // The Core's current zones (Transport::Zones). The graph also keeps Zone objects the Core has
    // replaced (it recreates a zone after device setup) until the next sweep: never search those.
    std::vector<const RoonObject *> liveZones() const;
    void play(const std::string &method, const std::vector<std::string> &extraTypes, const Bytes &extraArgs, const std::string &how,
              const std::string &what);
    std::vector<uint64_t> albumTrackOids() const;
    void publishCores();
    void publishArtistLibrarySort();
    // win_choosebroker's per-Core state (SH-71): Roon's DistributedBroker connects to every Core it discovers
    // (RemoteBrokerV2.Heartbeat -> InitConnection.Connect) and the card shows that connection's status. loomd opens a
    // short Session to each Core other than its own when discovery finds it (again at most once a minute while
    // discovery keeps answering), takes the first handshake reply and closes it.
    struct CoreProbe {
        std::unique_ptr<Session> session;
        std::string status = "connecting";   // connecting | initializing | ready | connectionFailed | updateRequired
        int64_t lastSeenMs = 0;              // the last SOOD reply (RemoteBrokerV2._last_seen)
        int64_t probedAtMs = 0;
        std::vector<loom::base::ScopedConnection> conns;
    };
    std::map<std::string, CoreProbe> m_coreProbes;
    void probeCore(const roon2::CoreInfo &c);
    void publishProfiles();
    void restartLibrary();

    DaemonState &m_state;
    loom::base::Loop &m_loop;
    Controller &m_roon;
    roon2::Sood m_sood;
    roon2::CoreInfo m_core;
    bool m_haveCore = false;
    // After disconnectCore (Settings "Disconnect"): no automatic connect until chooseCore / connectManualCore.
    bool m_choosingCore = false;
    // QPointer<Session> m_session: owned here; a replaced session is destroyed at the next turn of
    // the loop (deleteLater), and m_sessionConns (its signals into us) go with the replacement.
    std::unique_ptr<Session> m_session;
    std::vector<ScopedConnection> m_sessionConns;
    bool m_shuttingDown = false;
    std::unique_ptr<PagedQuery2> m_albums;
    std::unique_ptr<PagedQuery2> m_artists;
    std::unique_ptr<PagedQuery2> m_composers;
    std::unique_ptr<PagedQuery2> m_tracks;
    std::unique_ptr<PagedQuery2> m_works;
    std::unique_ptr<PagedQuery2> m_history;
    uint64_t m_artistOid = 0;
    uint64_t m_artistFull = 0;               // its Performer, which the page follows
    int m_artistSeq = 0;                     // bumped by every openArtist()
    bool m_npIncomplete = false;
    // Live queue of the current zone: Queue::GetItems -> TransportItem oids (retained).
    uint64_t m_queueOid = 0;
    std::vector<uint64_t> m_queueItems;
    Timer m_queueRefresh;
    // Re-fills the queue rows while track objects are still arriving (no new GetItems), a few times at most.
    Timer m_queueFill;
    int m_queueFillTries = 0;
    // The queue model's rows, one by one: whose they are, the state of everything they are made from, and where in the
    // queue they are (rows whose track isn't here yet are left out).
    struct QueueRow {
        uint64_t item = 0, state = 0;
        int index = 0;
        bool complete = false;   // nothing in it is still on its way
    };
    std::vector<QueueRow> m_queueRows;
    // One look through the queue: thousands of rows are too much for one turn of the loop on a slow machine, so it stops
    // when the turn has had enough and goes on in the next. What the queue shows stays as it was until all of it is done.
    struct QueuePass {
        std::vector<QueueRow> rows;
        std::unordered_map<std::string, std::string> profiles;
        std::unordered_map<uint64_t, size_t> places;   // an item's row of the last time, made when it is needed
        uint64_t common = 0;   // what every row depends on besides its own objects
        size_t at = 0, old = 0;   // the next item, and the row of the last time that is probably its own
        int current = 0;
        bool complete = true;
    };
    std::optional<QueuePass> m_queuePass;
    int m_queueCurrent = 0;
    std::unordered_map<std::string, std::string> m_queueProfiles;   // ProfileId -> name
    Json queueRow(size_t row) const;
    Timer m_followZoneTimer;
    Timer m_playlistWait;   // running: the playlist that was open is still to come (reopenPlaylist)
    Timer m_audioDevicesTimer;
    void loadQueue();
    // Library::<method>(<argType> target, Sooid profile, <ret>): retain the result, then call read()
    // on every FLUSH until it reports complete (max 20), handing each result to apply().
    using OneBoxRead = std::function<Json(const ObjectGraph &, const Value &, bool *)>;
    void oneBox(const std::string &method, const std::string &argType, uint64_t target, const std::string &ret, OneBoxRead read,
                std::function<void(const Json &)> apply);
    // Same with any argument list (the genre OneBoxes take (string genre, Sooid profile)).
    void oneBoxCall(const std::string &method, const std::vector<std::string> &types, const Bytes &args, OneBoxRead read,
                    std::function<void(const Json &)> apply);
    void openGenre(const std::string &name);
    Fields composersCriteria() const;
    bool showHidden() const;
    void updateComposerCounts();
    ScopedConnection m_libraryConn;
    void loadGenreEdit(const std::string &name);
    void saveGenreEdit(const Json &args);
    uint64_t m_genreEditOid = 0;   // the GenreEditInfo's GenreLite (retained)
    std::string m_genreName;
    uint64_t m_genreOid = 0;
    std::unique_ptr<PagedQuery2> m_genreArtists;
    std::string m_reviewFor;   // album key whose review was requested
    // Library::GetLocalizedEntityText(Sooid? external, long id, kind, sources): every text Roon has,
    // ranked by the user's editorial-source order ({text, source, name, url, author}).
    void entityText(const Bytes &external, uint64_t id, const std::string &kind, const std::vector<std::string> &sources,
                    std::function<void(const Json &)> done);
    void fillQueue();        // looks through the whole queue again
    void goOnWithQueue();    // the rest of m_queuePass, or as much as one turn takes
    void publishPlaylists();
    uint64_t profileObjectOid() const;
    void loadTags(std::function<void()> then = {});
    std::vector<uint64_t> m_tagOids;   // retained TagLite objects
    void loadList(const std::string &name, const Json &args);
    // Refill a list from objects that may still be streaming in; rows -> m_roon.listModel(name).
    void fillList(const std::string &name, uint64_t retainRoot, std::function<Json(const ObjectGraph &, bool *)> rows);
    // The same for a list that may be long: one row for each item of `root`, each made once and in turns (fillRows). A row
    // with *complete = false is looked at again until its objects are here; no object: no row. `shown` gets what the list shows.
    void fillItems(const std::string &name, uint64_t root,
                   std::function<Json(const ObjectGraph &, const RoonObject &item, size_t at, bool *complete)> row,
                   std::function<void(const Json &rows)> shown = {});
    int newList(const std::string &name, uint64_t retainRoot);   // -> its generation
    std::map<std::string, uint64_t> m_listRoots;
    std::map<std::string, int> m_listGen;   // fillList generation per list
    ScopedConnection m_genreAlbumsConn;
    int m_tagsSeq = 0;
    void openTag(const std::string &idHex);
    uint64_t m_tagOid = 0;
    int m_tagSeq = 0;
    std::map<std::string, Json> m_pendingLists;   // loadList() before the session was ready
    std::string m_pendingTag;
    Fields albumsCriteria() const;
    // ---- LiveFocus.cpp ----
    Value ordering(const std::string &page) const;
    bool handleFocusCommand(const std::string &command, const Json &args);
    void queryFocus();
    void dropFocus();
    void releaseFocus();
    void loadFocusMore(const std::string &column, const std::string &filter);
    Json sortedRows(const std::string &page, Json rows) const;
    static std::string displayName(const RoonObject &performer);
    bool m_focusWatched = false;
    std::string m_focusPage = "albums";
    std::string m_focusKind = "Album";
    uint64_t m_focusInfo = 0;
    std::string m_focusInfoKind = "Album";
    int m_focusSeq = 0;
    std::vector<uint64_t> m_focusHeld;
    std::vector<uint64_t> m_focusMoreHeld;
    int m_focusMoreSeq = 0;
    std::string m_focusTagProfile;           // focusMore {tagProfile}: the Tags picker's profile ("" = any)
    std::optional<bool> m_focusSharedTags;   // focusMore {sharedTags}: include shared tags (unset = yes)
    // Settings > General browsing/sort prefs, sent with every library query.
    intern2::BrowsePrefs m_browse;
    void applyPrefs();
    Fields withPrefs(const std::string &kind, Fields criteria) const;
    void publishCorePrefs();
    void loadListenLaterPrefs();
    void publishDisplays();
    void publishAudioDevices();
    void publishExtensions();
    std::set<std::string> m_autoPairAttempted;    // "extensionId#oid": one try per extension object
    std::set<std::string> m_autoAuthAttempted;
    std::set<std::string> m_userDisabledExtensions;   // extension ids the user disabled (extensions/userDisabled)
    // ---- LiveMuse.cpp ----
    void loadZoneDsp();
    void publishZoneDsp();
    uint64_t m_dspConfigOid = 0;
    uint64_t m_dspEndpointOid = 0;
    bool m_dspLoading = false;
    int m_dspLoadSeq = 0;
    uint64_t m_headphoneOid = 0;       // the HeadphoneEqItem whose database was loaded last
    std::set<uint64_t> m_dspSubtree;   // everything reachable from the retained DspConfig
    Timer m_museTimer;                 // coalesces graph updates into one publish
    // Signal-path objects change all through playback; they only need the signalPath prop, not a
    // whole MUSE rebuild (which walks the DSP subtree).
    Timer m_signalPathTimer;
    void publishSignalPath();
    // ---- LiveUpdates.cpp ----
    void publishUpdates();
    bool handleUpdatesCommand(const std::string &command, const Json &args);
    std::string m_updatesChangeLog;
    void refreshAlbumFlags();
    void refreshArtistFlags();
    // ---- LiveStorage.cpp ----
    void publishStorage();
    bool handleStorageCommand(const std::string &command, const Json &args);
    Timer m_storageTimer;
    std::vector<uint64_t> m_storageHeld;
    bool m_storageDropbox = false;   // the open folder chooser lists the Core's Dropbox too (storageDrives {dropbox})
    void resolveAlbum(uint64_t oid, std::function<void(uint64_t)> fn);
    // ---- LiveRadio.cpp ----
    void publishRadio();
    bool handleRadioCommand(const std::string &command, const Json &args);
    // ---- LiveMuse.cpp ----
    void museFollowZone();
    std::string m_dspZoneKey;
    void museObjectChanged(uint64_t oid, const std::string &type);
    bool handleMuseCommand(const std::string &command, const Json &args);
    Json museDump(uint64_t oid, int depth) const;
    uint64_t m_playlistOid = 0;
    std::string m_playlistId;    // the open playlist's own id, when its session is gone (dropSession)
    void reopenPlaylist();
    Json m_pendingDeletes = Json::array();
    // Home: retained answers by section, rebuilt into the home prop as objects land.
    std::map<std::string, uint64_t> m_homeRoots;
    std::map<std::string, Value> m_homeInline;   // sections answered with inline structs
    void loadHome();
    void loadHomeStats();
    void homeAnswer(const std::string &section, const CallResult &r);
    void resetHome();            // another profile: nothing of the old one's Home stays, late answers included
    int m_homeGen = 0;           // answers asked for before resetHome() are dropped
    // The pages frontends have asked for ("openAlbum", "loadList:tags", ...) with their arguments, the last of each kind.
    void rememberPage(const std::string &command, const Json &args);
    void reloadPages();          // ask for all of them again (another profile, another connection)
    std::map<std::string, std::pair<std::string, Json>> m_openPages;
    int m_statsSeq = 0;
    bool buildHome();
    // A part of Home: `build` runs again only when an object it looked at the last time has changed, or `key` has (what else
    // it is made from). Its writes go into the keys buildHome() publishes. False: something it shows isn't here yet.
    // A build that has taken long enough leaves the other parts for its next turn (m_homeUnfinished), so a slow machine stays
    // usable; `now`: not this part, what it adds to must not show without it.
    struct HomePart {
        std::vector<ObjectGraph::Read> reads;
        uint64_t key = 0;
        int builds = 0;
        bool complete = false;
    };
    std::map<std::string, HomePart> m_homeParts;
    void homePart(const std::string &name, uint64_t key, bool *complete, const std::function<void(bool &complete)> &build, bool now = false);
    uint64_t m_homeUntil = 0;    // when the turn ends
    bool m_homeUnfinished = false;
    uint64_t homeKey() const;   // what every part depends on besides the Core's objects
    ScopedConnection m_homeConn;
    int m_homeTries = 0;
    Timer m_homeBuild;           // answers and their objects come in bursts: one build for each
    void homeChanged();
    void homeDue();
    std::unique_ptr<PagedQuery2> m_genreAlbums;
    void openArtist(const std::string &key);
    // Run fill() now and on every FLUSH that changed something it looked at, until it reports complete (at most maxTries flushes).
    void untilComplete(std::function<bool()> fill, int maxTries = 20);
    // The rows of a list whose objects are still coming. Each row is made once, as soon as it can be, in turns short enough
    // to keep a slow machine usable, however long the list is.
    struct RowFill {
        std::function<bool()> wanted;                                    // false: nobody shows this any more
        std::function<bool(std::vector<uint64_t> &ids)> list;            // which rows there are, in order (no id twice); false: not known yet
        std::function<std::optional<Json>(size_t at, uint64_t id)> row;  // nothing: not here yet; null: there will be no row
        // One for each id, null where there is no row (yet). `complete`: no more will come.
        std::function<void(std::vector<Json> rows, bool complete)> show;
        bool inOrder = false;                                            // only the rows before the first one that isn't here
    };
    void fillRows(RowFill fill);
    // Some keys of the artist page, if `key` is still the one shown.
    void mergeArtist(const std::string &key, Json add);
    void openWork(const std::string &key);
    void mergeWork(int seq, Json add);
    void loadWorkBrowser();
    void moreWork();
    uint64_t m_workOid = 0;
    uint64_t m_workFull = 0;
    uint64_t m_workBrowser = 0;
    int m_workSeq = 0;
    int m_workBrowserSeq = 0;
    int m_workLoaded = 0;
    bool m_workCounted = false;
    void loadArtistWorks();
    void moreArtistWorks();
    void loadComposerSections(const std::string &key, uint64_t lite);
    uint64_t m_artistWorksBrowser = 0;
    uint64_t m_artistLibraryWorks = 0;
    int m_artistWorksSeq = 0;
    int m_artistWorksLoaded = 0;
    void fetchArtistHead(const std::string &key, std::function<bool()> wanted, std::function<void(uint64_t)> onLite,
                         std::function<void(const Json &)> sink, std::function<void(uint64_t)> retained);
    bool albumReview(const RoonObject &album, std::function<void(const Json &)> done);
    void untilDone(std::function<bool()> ask, int tries);
    void setNowPlayingDetails(bool on);
    void loadNowPlayingDetails(uint64_t track, const std::string &artistKey);
    bool m_npDetails = false;
    uint64_t m_npDetailsTrack = 0;
    Json m_npExtra = Json::object();
    std::vector<uint64_t> m_npTrackRetained;
    std::vector<uint64_t> m_npArtistRetained;
    void performerAlbums(uint64_t lite, const std::string &key, const std::string &field, bool requireInLibrary, bool disableEquivalence);
    void trackAction(uint64_t oid, const std::string &action);
    // ⋯ menus
    void itemMenu(const std::string &kind, uint64_t oid, const Json &hint);
    void itemAction(const std::string &kind, uint64_t oid, const std::string &action, const Json &args);
    void moveQueueItem(uint64_t item, uint64_t onItem);
    void sendCall(uint64_t target, const intern2::Call &c, const std::string &ok, const std::string &failed, std::function<void()> after = {},
                  std::function<void()> otherwise = {});   // after a failure
    Bytes linkFor(const RoonObject &o, const std::string &kind) const;
    uint64_t menuTarget(const std::string &kind, uint64_t oid) const;
    std::vector<uint64_t> trackIdsOf(const std::string &kind, uint64_t oid, const Json &args) const;
    void showFileInfo(uint64_t track);
    void addRoonMenu(Json &m, const std::string &kind, uint64_t oid, const RoonObject *x, const Json &hint, const Json &goArtists);
    uint64_t m_tagTarget = 0;
    std::string m_tagTargetKind;   // loadTagsFor's kind: which EditExplicitTagParameters list tagTarget fills
    // Item menus: what openArtist / the tag and genre commands take besides their own key (LiveSource2Commands.cpp).
    std::string performerKeyOf(uint64_t oid) const;
    uint64_t tagObjectFor(const loom::base::Json &args) const;
    uint64_t genreObjectFor(const loom::base::Json &args) const;
    std::string genreNameFor(const loom::base::Json &args) const;

    // ---- LiveViews.cpp ----
    Fields browserCriteria(const std::string &page) const;
    void startBrowser(const std::string &page);
    PagedQuery2 *browserQuery(const std::string &page) const;
    bool handleViewCommand(const std::string &command, const Json &args);
    void playBrowserView(const std::string &page, const std::string &how);
    std::map<std::string, std::vector<uint64_t>> m_viewHeld;

    // ---- LiveMore.cpp ----
    bool handleMoreCommand(const std::string &command, const Json &args);
    // ---- LiveYearOnRecord2.cpp (docs "Year On Record") ----
    bool handleYearOnRecordCommand(const std::string &command, const Json &args);
    void loadYearOnRecord();
    void closeYearOnRecord();
    void readYearOnRecordDone();
    void yearOnRecordTracks(std::function<void(std::vector<uint64_t> oids, std::vector<uint64_t> ids, const std::string &error)> cb);
    void yearOnRecordAlbum(std::function<void(const RoonObject *album, const std::string &error)> cb);
    void setYearOnRecordField(const char *field, Json value);
    void yearOnRecordSoundtrack(const Json &args);
    void publishYearOnRecordSound();
    std::vector<uint64_t> zonesPlayingHere() const;   // through this device's system output, as Roon's client looks at it
    Timer m_yorRetry;            // armed only while the page is open and the Core said when to ask again
    bool m_yorOpen = false;
    uint64_t m_yorSeq = 0;       // answers for an earlier open or another profile are dropped
    Json m_yorRecap;             // the document itself, for the ids the actions send
    std::unique_ptr<Soundtrack> m_yorSound;
    std::optional<SoundtrackVolume> m_yorVolume;   // read when it is first needed
    Timer m_yorVolumeSave;
    ScopedConnection m_yorFlushConn;   // only while the music is there: a zone starting on this device
    bool m_yorZoneHere = false;

    // ---- LiveFeatures2.cpp (docs "Newer Core features") ----
    bool handleFeatureCommand(const std::string &command, const Json &args);
    void publishFeatures();
    void watchContinueListening();
    void askContinueListening();
    void showContinueListening(int seq, const Json &session);
    void publishContinueListening();
    void dropContinueListening();
    void storeDocumentPreview(uint64_t oid);
    bool refreshDocumentPreview(uint64_t oid);
    bool refreshAlbumPlays();
    void exportMaintenance(const std::string &dir);   // LiveShare2.cpp
    bool m_continueOffered = false, m_continueOn = false;
    int m_continueSeq = 0;
    std::string m_continueZone;             // the zone that asked
    Json m_continueShown;                   // the tile's session, null when there is nothing to continue
    std::vector<uint64_t> m_continueHeld;
    Timer m_continueTimer;                  // events and zone changes come in bursts
    std::set<uint64_t> m_previewsAsked;     // documents (AuxFileId) this session drew a preview for

    void publishAlerts();
    void watchAlertEvents();
    void loadDiscover(int birthYear = 0, int maxCount = 0);
    void loadHomeStatsMore(const std::string &kind, const std::string &period);
    void exportQueue(const std::string &scope);
    // Item menus (docs "Item menus"): Export of one item, the album's images, Report Junk Content, stations in the library.
    void startExport(const std::string &scope, const std::string &title, const intern2::Call &c, int count = -1);
    void exportItem(const std::string &kind, uint64_t oid);
    void loadAlbumImages(uint64_t oid);
    void loadQueueParts(uint64_t itemOid);   // "View parts..." on a queue row (docs "Item menus", Queue row)
    int m_albumImagesSeq = 0;
    uint64_t m_albumImagesHeld = 0;
    std::vector<uint64_t> queueTrackObjects(const std::string &scope) const;
    std::vector<uint64_t> m_tagTargets;
    std::vector<Json> m_alertToasts;   // Broker::AlertIssued, newest last
    uint64_t m_discoverOid = 0;
    int m_discoverSeq = 0;
    uint64_t m_statsMoreOid = 0;
    int m_statsMoreSeq = 0;
    std::string m_statsMoreKind;
    int m_exportSeq = 0;
    std::vector<uint64_t> m_exportHeld;
    ScopedConnection m_alertConn;   // the Broker::AlertIssued event watch (Qt: connected per session)

    // ---- LiveEdit.cpp ----
    bool handleEditCommand(const std::string &command, const Json &args);
    // `after` runs when all are through; `ok` is said then, if none failed.
    void sendLibraryCalls(const std::vector<intern2::Call> &calls, const std::string &failed, std::function<void()> after = {},
                          const std::string &ok = {});
    void loadEditInfo(const std::string &kind, uint64_t oid);
    void saveEditInfo(const Json &args);
    void clearEditInfo();
    std::vector<uint64_t> m_editHeld;
    Json m_editLayers = Json::object();
    ValueMap m_editInfoRaw;   // the received *EditInfo, to tell what changed
    std::string m_editKind;
    uint64_t m_editOid = 0;
    int m_editSeq = 0;
    // ---- LiveEditors2.h (LiveEditors2 / LiveMappings2 / LiveIdentify2 / LiveAlbumizer2.cpp): the rest of Roon's editors ----
    friend struct EditorsImpl;
    std::shared_ptr<struct EditorsState> m_editors;
    // ---- LiveNpEssentials2.h: Now Playing's bio performers, the Essentials deck ----
    friend struct NpEssentialsImpl;
    std::shared_ptr<struct NpEssentialsState> m_npEssentials;

    // ---- LiveSelection2.cpp: Roon's selection bar (docs "Selection bar") ----
    bool handleSelectionCommand(const std::string &command, const Json &args);
    std::vector<uint64_t> selectionObjects(const std::string &kind, const Json &args) const;
    void selectionMenu(const std::string &kind, const std::vector<uint64_t> &oids, const Json &hint);
    void selectionAction(const std::string &kind, const std::vector<uint64_t> &oids, const std::string &action, const Json &args);
    void selectionBar(const std::string &surface, const std::string &kind, const std::vector<uint64_t> &oids, const Json &hint);
    void playSelection(const std::string &kind, const std::vector<uint64_t> &oids, const std::string &how);
    void previewDeleteMany(const std::string &kind, const std::vector<uint64_t> &oids);
    void showPreviewDelete(const std::string &kind, const std::string &oid, const std::string &title, const std::vector<uint64_t> &mediaIds);
    void exportItems(const std::string &kind, const std::vector<uint64_t> &oids);
    void loadMerge(const std::string &kind, const std::vector<uint64_t> &oids);
    void commitMerge(uint64_t primary);
    void loadMultiEdit(const std::string &kind, const std::vector<uint64_t> &oids);
    void saveMultiEdit(const Json &args);
    // MultiWorkEdit (create_multi_work_edit): several compositions at once (LiveSelection2.cpp).
    void loadMultiWorkEdit(const std::vector<uint64_t> &oids);
    void saveMultiWorkEdit(const Json &args);
    void showFileInfoMany(const std::vector<uint64_t> &tracks);
    std::vector<uint64_t> m_selectionHeld;   // what a browser's Select all resolved to (GetSelected), held until the next one
    int m_deleteSeq = 0;              // a later preview (or clearDeletePreview) wins over an earlier one still running
    int m_mergeSeq = 0;
    std::string m_mergeKind;           // artist composer work
    std::vector<uint64_t> m_mergeItems;   // the PerformerLite / WorkLite objects the dialog lists
    std::vector<uint64_t> m_mergeHeld;
    // The multi editor (Roon's MultiTrackEdit / MultiAlbumEdit + ManyTrackEdit / ManyAlbumEdit): the items and what each
    // field was when loaded (mixed or the common value), to save only what changed.
    std::vector<uint64_t> m_multiEditOids;
    std::vector<uint64_t> m_multiEditIds;   // TrackId / AlbumId per item
    Json m_multiEditLoaded = Json::object();
    std::string m_multiEditMode;            // "multi" (2..999 items) or "many" (1000 or more: preferences and Options only)
    // ---- LiveCoreSettings.cpp ----
    bool handleCoreSettingsCommand(const std::string &command, const Json &args);
    void publishServerSettings();
    void publishBackups();
    void publishLibraryMaintenance();
    void publishServiceLogins();
    // ---- LiveAccount2.cpp (signing in to Roon and the services, and the first run) ----
    bool handleAccountCommand(const std::string &command, const Json &args);
    const RoonObject *accounts() const;
    std::string coreId() const;
    std::string onboardingKey() const;
    void publishOnboarding();
    void resetAccountState();
    void decorateSignIns(Json &rows) const;
    void setSignIn(const std::string &state, const std::string &error);
    void followSignIn();
    void endSignIn(const std::string &state, const std::string &error);
    std::string m_accountState, m_accountUrl, m_accountError;   // "" | starting | waiting | checking | failed
    std::string m_licenseError, m_wizardStep;
    bool m_licenseBusy = false, m_licenseLater = false, m_freshSignIn = false, m_profilesFollowed = false, m_sawPending = false;
    Timer m_accountTimer;
    Json m_signIn = Json::object();   // {id, name, how, state, error, url}
    int m_signInSeq = 0, m_signInFrom = -1;
    bool m_signInAccepted = false;
    uint64_t m_signInFinisher = 0;    // the OauthTransactionFinisher, retained while waiting
    ScopedConnection m_signInConn;
    void publishZoneSetup();
    void loadMaintenance();
    void loadSkippedFiles();
    void loadImportSettings();
    void loadBackupItems(uint64_t location);
    void beginZoneSetup(uint64_t endpoint, const std::string &kind);
    void endZoneSetup(bool commit);
    Timer m_coreSettingsTimer;
    Json m_maintenance = Json::object();
    Json m_backupItems = Json::array();
    // dialog_backups_restore_items' state: "" (nothing asked), loading, error, ready; m_backupItemsText its line.
    std::string m_backupItemsState, m_backupItemsText;
    uint64_t m_backupItemsFor = 0;
    uint64_t m_setupOid = 0;
    uint64_t m_setupEndpoint = 0;
    int m_setupSeq = 0;
    std::string m_setupKind;
    std::string m_setupZone;   // the chosen zone when the setup was opened
    std::string m_setupError;
    std::vector<uint64_t> m_productHeld;
    std::vector<uint64_t> m_stationHeld;
    Json m_products = Json::array();
    // ---- LiveDeviceSetup2.cpp (Device Setup fields, the picker's vendors, Settings > Audio device actions) ----
    bool handleDeviceSetupCommand(const std::string &command, const Json &args);
    Json deviceSetupFieldsJson(const RoonObject *setup) const;
    Json audioDeviceExtras(const RoonObject *device, const std::string &deviceType) const;
    Json audioServerExtras(const RoonObject *server) const;
    std::set<uint64_t> m_raatRefreshing;
    std::set<uint64_t> m_airplayPinStarted;
    std::vector<uint64_t> m_vendorHeld;
    Json m_vendors = Json::array();
    // ---- LiveSettingsMore2.cpp (Settings rows that need the Core: streaming preference, import location, service
    // quality / sync, scrobble radio, ARC port, profile edit, backup schedules / restore / delete, extension settings) ----
    bool handleSettingsMoreCommand(const std::string &command, const Json &args);
    void decorateServerSettings(Json &out) const;
    void decorateServiceLogins(Json &rows) const;
    void decorateBackups(Json &out) const;
    void decorateStorage(Json &out) const;
    void publishExtensionSettings();
    void closeExtensionSettings();
    bool m_arcTesting = false;
    std::string m_arcTestStatus;
    uint64_t m_deleteBackupStatus = 0;
    bool m_deleteBackupDone = false;
    std::string m_deleteBackupResult;
    uint64_t m_extSettingsFor = 0;      // the RoonApiExtension whose settings dialog is open
    uint64_t m_extSettingsObject = 0;   // its RoonApiSettings (retained until closed)
    Json m_extSettings = Json::object();
    // ---- LiveDiscover.cpp ----
    bool handleDiscoverCommand(const std::string &command, const Json &args);
    bool loadDiscoverList(const std::string &name, const Json &args);
    void publishWaveform();
    void loadArtistExtras(const std::string &key);
    void suggest(const std::string &terms);
    std::string m_cancelKey;
    int m_suggestSeq = 0;
    std::vector<uint64_t> m_suggestHeld;
    uint64_t m_waveList = 0;
    int m_waveCount = -1;
    std::string m_extrasKey;
    Json m_extras = Json::object();
    ValueMap m_stationReceived;   // the ChannelData the open station editor was given
    Json m_liveRadio = Json::object();
    void resetGapState();
    Timer m_retry;
    int m_attempt = 0;

    uint64_t m_searchRoot = 0;
    int m_searchSeq = 0;
    std::string m_searchTerms;
    std::set<uint64_t> m_searchWatch;       // everything the page was made from so far
    struct SearchPart {
        std::vector<ObjectGraph::Read> reads;
        Json value;
    };
    std::map<std::string, SearchPart> m_searchParts;   // the sections, each made again only when something it looked at changed
    bool m_searchQueued = false;
    bool m_searchDirty = false;
    ScopedConnection m_searchConn;
    ScopedConnection m_searchObjConn;
    std::string m_pendingSearch;
    uint64_t m_recentsRoot = 0;
    bool m_recentsWanted = false;
    bool m_recentsLoading = false;
    std::set<uint64_t> m_recentsWatch;
    bool m_recentsDirty = false;
    std::map<std::string, ValueMap> m_recentItems;   // RecentId -> the RecentItem as sent
    ScopedConnection m_recentsConn;
    ScopedConnection m_recentsObjConn;
    uint64_t m_albumOid = 0;
    ScopedConnection m_albumConn;
    // Album::GetWorkCounts answer for m_workCountsFor (album key): WorkId -> {recordings, libraryRecordings}.
    std::map<uint64_t, Json> m_workCounts;
    std::string m_workCountsFor;
    void loadWorkCounts(const std::string &albumKey);
    void addWorkCounts(Json &row) const;   // to a track row of the open album, by its workId
    ScopedConnection m_serviceConn;
    ScopedConnection m_folderConn;   // onReady's second objectChanged watch (the open folder)
    ScopedConnection m_npFlushConn;  // onReady's FLUSH watch (now playing still incomplete)
    std::map<std::string, std::vector<uint64_t>> m_shelfRetained;
    std::map<std::string, int> m_shelfTotal;
    std::map<std::string, int> m_shelfGen;
    std::set<std::string> m_shelfLoading;
    std::map<std::string, Json> m_pendingShelves;
    uint64_t m_lyricsTrack = 0;

    // Folders (intern2/FolderCalls.h).
    void setupFolders();
    bool folderCommand(const std::string &command, const Json &args);
    void loadFolderToplevel();
    void openFolder(const std::string &location, const std::string &path, const std::string &filter);
    void publishFolder();
    std::string folderRootName(const std::string &location) const;
    Json folderHeader(const std::string &location, const std::string &path, std::string rootName = {}) const;
    intern2::folders::FolderQuery folderQuery() const;
    std::string folderPathText(const RoonObject &folder) const;
    std::unique_ptr<PagedQuery2> m_folderItems;
    uint64_t m_folderOid = 0;
    std::string m_folderFilter;
    int m_folderSeq = 0;

    // ---- LiveShell2.cpp: Core services of the shell (docs/roon-parity.md backend batch 11) ----
    void watchShell();
    void resetShellState();   // resetGapState: the oids of batches 7, 11, 13 went with the session
    bool handleShellCommand(const std::string &command, const Json &args);
    Json coreBookmarkItems() const;
    void publishBookmarks();
    void saveBookmarkOrder(const std::vector<std::string> &ids);
    void publishCoreMessages();
    void publishLibraryStatus();
    void publishImportLocations();
    void appendShellAlerts(Json &items) const;   // publishAlerts: the "No internet access" row
    void playlistSyncResult(const intern2::Call &c, const CallResult &r);   // sendCall: streaming playlist sync toasts
    void tidalFavoritesLimit();
    void openShareLink(const std::string &url);
    ScopedConnection m_shellConn;
    Timer m_shellTimer;
    std::vector<uint64_t> m_messageOids;
    int m_tidalLimitBump = -1;
    std::string m_pendingShareLink;
    // ---- LiveCatalog2.cpp: streaming catalogs, Live Radio pages, search additions (backend batch 7) ----
    bool handleCatalogCommand(const std::string &command, const Json &args);
    bool loadCatalogShelf(const Json &args);   // loadShelf: the nugs pages that aren't (int offset, int count) shelves
    void setModelStatus(const std::string &model, const std::string &status, const std::string &text);
    void clearModelStatus(const std::string &model);
    void openRadioCategory(const std::string &key);
    void openRadioStation(const std::string &key);
    void publishRadioStation();
    void addStationByUrl(const std::string &url);
    void saveStation(const Json &args);
    Json m_modelStatus = Json::object();
    uint64_t m_radioStationOid = 0;
    uint64_t m_radioCategoryOid = 0;
    int m_radioPageSeq = 0;
    ScopedConnection m_radioStationConn;
    std::map<uint64_t, std::pair<int, int>> m_nugsShows;   // nugs artist PerformerLite -> NugsArtist {NumShows, NumAlbums}
    // ---- LiveShare2.cpp: export and share (backend batch 13) ----
    bool handleShareCommand(const std::string &command, const Json &args);
    void openShareCard(const std::string &kind, uint64_t oid);
    void generateShareCard(const Json &args);
    void closeShareCard(bool shared);
    void exportSpreadsheet(const std::string &format, const std::string &kind, const std::vector<uint64_t> &oids, const std::string &dir);
    std::vector<std::string> languagePreferences() const;
    uint64_t m_shareCardOid = 0;
    int m_shareSeq = 0;
    Json m_shareCard = Json::object();
    int m_spreadsheetSeq = 0;
    // ---- LivePlay2.cpp: Roon's play menu for one item (PlayActions2.h) ----
    Json itemPlayButtons(const std::string &kind, const RoonObject *x, const Json &hint) const;
    // The play toast (playfeedback / show_play_undo, details.broo:25-69): prop playFeedback from a play call's PlayFeedback.
    void showPlayFeedback(const std::string &how, const CallResult &r, const std::string &description);

    // ---- LiveTransport2.cpp: zones and outputs from Roon's Transport (docs "Zones and outputs") ----
    struct TransportState;
    std::shared_ptr<TransportState> m_transport;   // shared_ptr: defined in LiveTransport2.cpp only (its deleter goes with it)
    void watchTransport();
    Json zoneRow(const RoonObject &zone, bool *complete) const;
    void publishZones();
    void publishPlayback();
    void dropZones();
    void decorateZones(Json &zones);
    bool handleTransportCommand(const std::string &command, const Json &args);
    const RoonObject *zoneObjectFor(const std::string &zoneId) const;   // the Zone of a zone id in prop `zones` ("" = current)
    const RoonObject *endpointFor(const Json &args) const;              // args.output (public id) or args.endpoint (oid)
    void setZoneOp(const std::string &op, const std::string &state, const std::string &error = {});
    void followEndpointZone(uint64_t endpoint, int tries = 0);
    void refreshRadioRecommendation();
    // ---- LiveDetail2.cpp: detail pages (docs "Detail pages", parity batch 6) ----
    bool handleDetailCommand(const std::string &command, const Json &args);
    void albumDetailExtras(const RoonObject &album, const std::vector<const RoonObject *> &tracks, Json &out) const;
    void trackDetailExtras(const RoonObject &track, Json &row) const;
    // kind album | artist | work: the prop with Roon's load status (InProgress, Loaded, NotFound, NetworkError, NotLoggedIn,
    // Deleted, or the Core's status) and its text.
    Json withLoadStatus(const std::string &kind, Json prop, const std::string &status, uint64_t oid) const;
    // The artist page's other one-boxes (heyday, also from, featured collaboration / covered performer) and the composition
    // page's conductors, ensembles, parts and tags.
    void loadArtistMore(const std::string &key, uint64_t lite);
    void loadWorkMore(int seq, uint64_t lite);
    // The album page's sections under the track list the first version doesn't fill: "More from" its collaborators
    // (GetOneBoxAlbumMoreFromCollaborators) and similar performers (GetOneBoxAlbumSimilarPerformers).
    void loadAlbumMore(uint64_t album, std::function<void(const Json &)> apply);
    // Now Playing's file facts and album metadata for m_npDetailsTrack (prop nowPlayingFile).
    void loadNowPlayingFile();
    // Library::GetExtendedTrackInfo's facts as Roon's File info dialog lists them (dialog_extended_track_info).
    Json extendedFileInfo(const RoonObject &info, const RoonObject *track) const;
    // State of these files, made on first use where the type is complete (shared_ptr: no complete type needed here).
    struct DetailState;
    std::shared_ptr<DetailState> m_detail;
    DetailState &detail();
    // ---- LiveHomeMore2.cpp: Home, Discover, Listen Later, History (parity batch 5) ----
    bool handleHomeMoreCommand(const std::string &command, const Json &args);
    void loadHomeMore();
    void resetHomeMore();        // resetHome()'s part here: the answers kept in HomeMoreState
    void buildHomeMore(Json &home, bool *complete);
    struct HomeMoreState;
    std::shared_ptr<HomeMoreState> m_homeMore;
    HomeMoreState &homeMore();
    // ---- LiveBrowse2.cpp: library browsers (parity batch 4) ----
    bool handleBrowseCommand(const std::string &command, const Json &args);
    void publishBrowserSections(const std::string &page);
    struct BrowseState;
    std::shared_ptr<BrowseState> m_browse2;
    BrowseState &browse2();

    // ---- LiveDiscography2.cpp: the artist and composition pages' browsers with Roon's sort, filter and Focus, nugs shows,
    // the album page's genre / nugs boxes, version facts, disc versions, folder counts (parity round 2, agent F) ----
    bool handleDiscographyCommand(const std::string &command, const Json &args);
    void loadDiscography();
    void showDiscography();
    int m_discographyWindow = 0;
    void loadRecordings();
    void moreRecordings();
    Json artistRecordingRow(const ObjectGraph &g, const RoonObject &browser, const RoonObject &group, const std::string &sort, bool *complete) const;
    void loadArtistShows(bool more);
    void loadAlbumSections(uint64_t album, std::function<void(const Json &)> apply);
    void loadDiscVersions(int disc, const std::string &memberKey);
    // Which of the box set's discs are albums that can be opened, asked once for each `asked` (what was asked last).
    void askDiscAlbums(const RoonObject &album, std::string &asked);
    std::string discAlbumKey(uint64_t metadataAlbum) const;   // "" when it can't be opened, or isn't known yet
    void watchFolderCounts();
    void dropDiscography();   // the session closed: forget its oids (LiveDiscography2.cpp)
    static void versionFacts(const ObjectGraph &g, const ValueMap &v, const RoonObject &album, Json &row);
    static Json alsoFromPeople(const ObjectGraph &g, uint64_t list, bool groups, bool *complete);
    Fields detailFocusFields(const std::string &panel, const Json &view);
    bool detailClassical(const std::string &panel) const;
    void detailFocusInto(const std::string &panel, uint64_t browser, std::function<bool()> still,
                         std::function<void(Json, Json)> apply);
    struct DiscographyState;
    std::shared_ptr<DiscographyState> m_discography;
    DiscographyState &discography();
    // ---- parity round 2, agent H: version mismatch, Roon OS / Roon Bridge discovery (LiveLink2.cpp),
    //      import by copy (LiveImport2.cpp), export to a folder (LiveExport2.cpp) ----
    bool handleLinkCommand(const std::string &command, const Json &args);
    void watchConnectVersion(Session *s);   // connectTo: the Core's answer to our ConnectRequest
    void startNetworkDevices();             // start: Roon Bridges on the network
    bool handleImportCommand(const std::string &command, const Json &args);
    bool handleExportCommand(const std::string &command, const Json &args);
    bool handleBookmarkPageCommand(const std::string &command, const Json &args);   // LiveBookmarkPages2.cpp (SH-45)
    struct LinkState;
    std::shared_ptr<LinkState> m_link;
    LinkState &link();
    struct ImportState;
    std::shared_ptr<ImportState> m_import;
    ImportState &importState();
    struct ExportState;
    // Roon's client export queue (Export.cs): groups run one at a time.
    void exportStart(int groupId);
    void exportSpin();
    void exportFinished(const std::string &status);
    void exportPublish();
    std::shared_ptr<ExportState> m_export;
    ExportState &exportState();

    // ---- added by the port (members a ported file needed that the Qt header did not have) ----

    bool m_homeWatching = false;             // LiveSource2Home.cpp: Qt's `m_homeConn` truth value (ScopedConnection has none)
    std::vector<ScopedConnection> m_conns;   // the controller's and Sood's signals into us
    loom::base::Lifetime m_life;             // last: callbacks see us gone before members go
};

} // namespace loom::daemon2
