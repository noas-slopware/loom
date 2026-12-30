// What QML binds to. Holds UI state (zones, now playing, queue, library pages)
// as plain properties and models; a source fills it. --mock fills it from
// MockData, the live source (Phase 4) from the Core.
#pragma once

#include "ListModels.h"
#include "Lyrics.h"

#include "base/HostEnvironment.h"
#include "base/ShareTargets.h"

#include <QAbstractListModel>
#include <QObject>
#include <QSet>
#include <QSettings>
#include <QVariantList>
#include <QVariantMap>
#include <QUrl>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>

namespace loom {

// A playlist row's line as Roon writes it ("181 tracks, 12 hours").
QString playlistSubtitle(int tracks, qint64 seconds);

class RoonController : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString coreName READ coreName NOTIFY connectionChanged)
    // --mock: fake data, nothing reaches a Core (screenshot hooks that change things check it).
    Q_PROPERTY(bool mock READ isMock CONSTANT)
    // "connected", "connecting", "searching", "offline"; each link separately, they fail independently.
    Q_PROPERTY(QString publicLink READ publicLink NOTIFY connectionChanged)
    Q_PROPERTY(QString internalLink READ internalLink NOTIFY connectionChanged)

    Q_PROPERTY(QVariantList zones READ zones NOTIFY zonesChanged)
    Q_PROPERTY(QString currentZoneId READ currentZoneId WRITE setCurrentZoneId NOTIFY currentZoneChanged)
    Q_PROPERTY(QVariantMap currentZone READ currentZone NOTIFY currentZoneChanged)
    Q_PROPERTY(QVariantMap nowPlaying READ nowPlaying NOTIFY nowPlayingChanged)

    Q_PROPERTY(ListModelBase *queue READ queue NOTIFY modelsChanged)
    Q_PROPERTY(ListModelBase *albums READ albums NOTIFY modelsChanged)
    Q_PROPERTY(ListModelBase *artists READ artists NOTIFY modelsChanged)
    Q_PROPERTY(ListModelBase *recent READ recent NOTIFY modelsChanged)
    Q_PROPERTY(ListModelBase *dailyPicks READ dailyPicks NOTIFY modelsChanged)
    // My Playlists (sorted + filtered for the page) and the rail's list (its own sort: Roon
    // keeps two, playlist_browser.sort_menu and home.sort_menu). Rows: key, oid, title,
    // subtitle ("181 tracks, 12 hours"), smart, image, tracks, length, deletable, editable.
    Q_PROPERTY(ListModelBase *playlists READ playlists NOTIFY modelsChanged)
    Q_PROPERTY(ListModelBase *railPlaylists READ railPlaylists NOTIFY modelsChanged)
    Q_PROPERTY(int playlistCount READ playlistCount NOTIFY playlistsChanged)
    // { key: "name" | "tracks" | "length" | "modified", ascending }
    Q_PROPERTY(QVariantMap playlistsSort READ playlistsSort NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantMap railPlaylistsSort READ railPlaylistsSort NOTIFY playlistsChanged)
    Q_PROPERTY(QString playlistsFilter READ playlistsFilter WRITE setPlaylistsFilter NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantMap album READ album NOTIFY albumChanged)
    // The artist page: { key, name, image, country, from, albums (model) }.
    Q_PROPERTY(QVariantMap artist READ artist NOTIFY artistChanged)
    // The composition (work) page: { key, title, year, composers [{key,name}], meta, recordings,
    // texts, topPerformers, moreForm {form, works}, view {view, ordering, complete, library,
    // favorites, text}, rows (recordings) | albums, total, loading }.
    Q_PROPERTY(QVariantMap work READ work NOTIFY workChanged)
    // The track ⋯ menu's subject: { oid, title, image, artists [{key,name,image}], albumKey,
    // albumTitle, favorite, inLibrary, source }.
    Q_PROPERTY(QVariantMap trackMenu READ trackMenu NOTIFY trackMenuChanged)
    // Lyrics / credits sheet: { kind: "lyrics"|"credits", title, text, credits [{key,name,role}] }.
    Q_PROPERTY(QVariantMap trackSheet READ trackSheet NOTIFY trackSheetChanged)
    // What plays in the current zone, from the Core's own objects: { oid, albumKey, albumTitle,
    // performedBy [{key,name}], composedBy, lyricsBy } for links and Now Playing's credits.
    Q_PROPERTY(QVariantMap nowPlayingInfo READ nowPlayingInfo NOTIFY nowPlayingInfoChanged)
    Q_PROPERTY(QString artBase READ artBase NOTIFY artBaseChanged)
    // Signed-in streaming services: [{ id: "tidal", name: "TIDAL" }], shown under Browse.
    Q_PROPERTY(QVariantList services READ services NOTIFY servicesChanged)
    Q_PROPERTY(loom::Lyrics *lyrics READ lyrics CONSTANT)
    // Settings page.
    Q_PROPERTY(QVariantList cores READ cores NOTIFY coresChanged)             // [{ id, name, version, host }]
    Q_PROPERTY(QString coreId READ coreId NOTIFY coresChanged)
    Q_PROPERTY(QString coreVersion READ coreVersion NOTIFY coresChanged)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)    // [{ id, name }]
    Q_PROPERTY(QString profileId READ profileId NOTIFY profilesChanged)
    Q_PROPERTY(bool lyricsFromDms READ lyricsFromDms WRITE setLyricsFromDms NOTIFY prefsChanged)
    Q_PROPERTY(bool lyricsRoonFallback READ lyricsRoonFallback WRITE setLyricsRoonFallback NOTIFY prefsChanged)
    Q_PROPERTY(bool playlistsInRail READ playlistsInRail WRITE setPlaylistsInRail NOTIFY prefsChanged)
    Q_PROPERTY(bool railStartsExpanded READ railStartsExpanded WRITE setRailStartsExpanded NOTIFY prefsChanged)
    Q_PROPERTY(bool nowPlayingLyrics READ nowPlayingLyrics WRITE setNowPlayingLyrics NOTIFY prefsChanged)
    // Now Playing's pages in Roon's nowplaying_pages_v2 schema, in order: [{ type, bg, checked }]
    // (types Nowplaying, Lyrics, Clean, Composition, Review, Bio, Credits). Seeded from her Roon's
    // file; Customize writes it back (QSettings ui/nowPlayingPages).
    Q_PROPERTY(QVariantList nowPlayingPages READ nowPlayingPages WRITE setNowPlayingPages NOTIFY prefsChanged)
    // Roon's Customize "Show track format".
    Q_PROPERTY(bool nowPlayingFormat READ nowPlayingFormat WRITE setNowPlayingFormat NOTIFY prefsChanged)
    // The artist of what plays, for Now Playing's Artist photo and Bio pages: the artist page's
    // header fields { key, name, image, banner, avatar, bio, bioSources, born, ... }.
    Q_PROPERTY(QVariantMap nowPlayingArtist READ nowPlayingArtist NOTIFY nowPlayingArtistChanged)
    // Roon's "Show composer credits": "less" | "default" | "more" | "always".
    Q_PROPERTY(QString composerCredits READ composerCredits WRITE setComposerCredits NOTIFY prefsChanged)
    // Album page: "Show track numbers" (Roon's default: off).
    Q_PROPERTY(bool showTrackNumbers READ showTrackNumbers WRITE setShowTrackNumbers NOTIFY prefsChanged)
    // Album page: "Show playlist links" / "Show track tag links" (Roon default off; lab: a "Playlists: <name>" line).
    Q_PROPERTY(bool showPlaylistLinks READ showPlaylistLinks WRITE setShowPlaylistLinks NOTIFY prefsChanged)
    Q_PROPERTY(bool showTagLinks READ showTagLinks WRITE setShowTagLinks NOTIFY prefsChanged)
    // Languages for artist names, in order, as Roon's [{ tag, native, enabled }] list.
    Q_PROPERTY(QVariantList nameLanguages READ nameLanguages WRITE setNameLanguages NOTIFY prefsChanged)
    Q_PROPERTY(bool dmsLyricsAvailable READ dmsLyricsAvailable CONSTANT)
    Q_PROPERTY(QStringList dmsLyricsProviders READ dmsLyricsProviders CONSTANT)
    // Playback position of the current zone in seconds, ticking once a second
    // only while it plays.
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    // The current zone is playing (not paused/stopped): the now-playing bars animate only then.
    Q_PROPERTY(bool playing READ playing NOTIFY positionChanged)

public:
    struct LyricsQuery {
        QString title;
        QString artist;
        QString album;
        int durationSeconds = 0;
    };

    explicit RoonController(QObject *parent);
    static RoonController *instance();

    QString coreName() const { return m_coreName; }
    QString publicLink() const { return m_publicLink; }
    QString internalLink() const { return m_internalLink; }
    QVariantList zones() const { return m_zones; }
    QString currentZoneId() const { return m_currentZoneId; }
    void setCurrentZoneId(const QString &id);
    QVariantMap currentZone() const;
    QVariantMap nowPlaying() const;
    ListModelBase *queue() const { return m_queueModel; }
    ListModelBase *albums() const { return m_albumsModel; }
    ListModelBase *artists() const { return m_artistsModel; }
    ListModelBase *recent() const { return m_recentModel; }
    ListModelBase *dailyPicks() const { return m_dailyPicksModel; }
    ListModelBase *playlists() const { return m_playlistsModel; }
    ListModelBase *railPlaylists() const { return m_railPlaylistsModel; }
    int playlistCount() const { return int(m_playlistRows.size()); }
    QVariantMap playlistsSort() const { return playlistSort(QStringLiteral("page")); }
    QVariantMap railPlaylistsSort() const { return playlistSort(QStringLiteral("rail")); }
    QString playlistsFilter() const { return m_playlistsFilter; }
    void setPlaylistsFilter(const QString &text);
    // where: "page" | "rail". Picking the current key flips the direction (Roon's *_sort_flip).
    Q_INVOKABLE void sortPlaylists(const QString &where, const QString &key);
    Q_INVOKABLE QVariantMap playlistRow(const QString &oid) const;
    Q_PROPERTY(QVariantList playlistFolders READ playlistFolders NOTIFY playlistsChanged)
    Q_PROPERTY(QString playlistFolderId READ playlistFolderId WRITE setPlaylistFolderId NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantMap playlistImprover READ playlistImprover NOTIFY playlistInfoChanged)
    Q_PROPERTY(QVariantMap deletePreview READ deletePreview NOTIFY deletePreviewChanged)
    QVariantList playlistFolders() const { return m_playlistFolders; }
    void setPlaylistFolders(const QVariantList &f) { m_playlistFolders = f; emit playlistsChanged(); }
    QString playlistFolderId() const { return m_playlistFolderId; }
    void setPlaylistFolderId(const QString &id);
    QVariantMap playlistImprover() const { return m_playlistImprover; }
    void setPlaylistImprover(const QVariantMap &m) { m_playlistImprover = m; emit playlistInfoChanged(); }
    QVariantMap deletePreview() const { return m_deletePreview; }
    // Result of Library::Delete: {ok, failed:[{title, status, reason}]}; Roon's "Some tracks were not deleted".
    Q_PROPERTY(QVariantMap deleteResult READ deleteResult NOTIFY deleteResultChanged)
    QVariantMap deleteResult() const { return m_deleteResult; }
    void setDeleteResult(const QVariantMap &m) { m_deleteResult = m; emit deleteResultChanged(); }
    void setDeletePreview(const QVariantMap &m) { m_deletePreview = m; emit deletePreviewChanged(); }
    // Playlist edits (Roon: New Playlist, New Folder, Move, Owner, Improve, Track Smart Playlist).
    Q_INVOKABLE void createPlaylist(const QString &name);
    Q_INVOKABLE void renamePlaylist(const QString &oid, const QString &name);
    Q_INVOKABLE void deletePlaylist(const QString &oid);
    Q_INVOKABLE void createPlaylistFolder(const QString &name, const QString &parentId = QString());
    Q_INVOKABLE void renamePlaylistFolder(const QString &folderId, const QString &name);
    Q_INVOKABLE void deletePlaylistFolder(const QString &folderId);
    Q_INVOKABLE void movePlaylist(const QString &oid, const QString &destFolderId);
    Q_INVOKABLE void setPlaylistOwner(const QString &oid, const QString &profileOid);
    Q_INVOKABLE void createTrackSmartPlaylist(const QString &name, const QString &filterText, bool favoritesOnly);
    Q_INVOKABLE void loadPlaylistImprover(const QString &oid);
    Q_INVOKABLE void releasePlaylistImprover(const QString &oid);
    Q_INVOKABLE void renameTag(const QString &oid, const QString &name);
    Q_INVOKABLE void setTagOwner(const QString &oid, const QString &profileOid);
    Q_INVOKABLE void deleteTag(const QString &oid);
    Q_INVOKABLE void goToFolder(const QString &kind, const QString &oid);
    Q_INVOKABLE void requestRemoveFromLibrary(const QString &kind, const QString &oid);
    Q_INVOKABLE void confirmRemoveFromLibrary();
    Q_INVOKABLE void clearDeletePreview()
    {
        setDeletePreview({});
        if (m_remoteMode && !m_applyingRemote)
            emit commandRequested(QStringLiteral("clearDeletePreview"), {});
    }
    Q_INVOKABLE void createProfile(const QString &name, const QString &birthDate = QString());
    Q_INVOKABLE void renameProfile(const QString &oid, const QString &name);
    Q_INVOKABLE void deleteProfile(const QString &oid);
    void emitFolderResolved(const QString &location, const QString &path) { emit folderResolved(location, path); }
    // Sources publish every playlist here; the controller sorts and filters.
    void setPlaylistRows(const QVariantList &rows);
    QVariantMap album() const { return m_album; }
    QVariantMap artist() const { return m_artist; }
    QVariantMap work() const { return m_work; }
    QVariantMap trackMenu() const { return m_trackMenu; }
    bool playing() const { return m_posPlaying; }
    QVariantMap nowPlayingInfo() const { return m_nowPlayingInfo; }
    void setNowPlayingInfo(const QVariantMap &m)
    {
        if (m == m_nowPlayingInfo)
            return;
        m_nowPlayingInfo = m;
        emit nowPlayingInfoChanged();
    }
    Q_INVOKABLE void setTrackMenu(const QVariantMap &m) { m_trackMenu = m; emit trackMenuChanged(); }
    QVariantMap trackSheet() const { return m_trackSheet; }
    Q_INVOKABLE void setTrackSheet(const QVariantMap &m)
    {
        m_trackSheet = m;
        emit trackSheetChanged();
        if (m.isEmpty() && m_remoteMode && !m_applyingRemote)
            emit commandRequested(QStringLiteral("clearTrackSheet"), {});
    }
    // oid: the track object's id (rows carry it). action: "menu" (fills trackMenu), "now",
    // "next", "queue", "radio", "favorite", "unfavorite", "listenLater", "lyrics", "credits".
    // The open album: "favorite", "unfavorite", "listenLater".
    Q_INVOKABLE void albumAction(const QString &action) { emit commandRequested(QStringLiteral("albumAction"), {{QStringLiteral("action"), action}}); }
    // Tags: [{ oid, name, count, editable, checked (the open album has it) }].
    Q_PROPERTY(QVariantList tags READ tags NOTIFY tagsChanged)
    QVariantList tags() const { return m_tags; }
    void setTags(const QVariantList &t) { m_tags = t; emit tagsChanged(); }
    Q_INVOKABLE void loadTags() { emit commandRequested(QStringLiteral("loadTags"), {}); }
    Q_INVOKABLE void tagAlbum(const QString &tagOid, bool on)
    {
        emit commandRequested(QStringLiteral("tagAlbum"), {{QStringLiteral("tag"), tagOid}, {QStringLiteral("on"), on}});
    }
    Q_INVOKABLE void createTagForAlbum(const QString &name)
    {
        emit commandRequested(QStringLiteral("createTag"), {{QStringLiteral("name"), name}, {QStringLiteral("forAlbum"), true}});
    }
    // Tags page (Roon's TagBrowser -> Library::TagQuery): { sort: name|created|modified,
    // shared (Roon's "Shared Tags" switch), profile (hex id, "" = mine), filter }; setting it
    // reloads list("tags").
    Q_PROPERTY(QVariantMap tagsView READ tagsView NOTIFY tagsViewChanged)
    QVariantMap tagsView() const;
    Q_INVOKABLE void setTagsView(const QVariantMap &v);
    // The source answered the last tags query (tagsView.ready), so an empty list means no tags.
    void setTagsReady(bool on) { if (on != m_tagsReady) { m_tagsReady = on; emit tagsViewChanged(); } }
    // One tag's page: { id (TagId hex), name, smart, shared, count, counts {album, track, artist,
    // composer, work, playlist, genre, tag}, state: loading|ready|notfound }; list("tagItems")
    // holds what is tagged, each row with its kind.
    Q_PROPERTY(QVariantMap tagInfo READ tagInfo NOTIFY tagInfoChanged)
    QVariantMap tagInfo() const { return m_tagInfo; }
    void setTagInfo(const QVariantMap &m) { m_tagInfo = m; emit tagInfoChanged(); }
    Q_INVOKABLE void openTag(const QString &id);
    Q_INVOKABLE void playTag(const QString &how);   // Roon's play_tags: "now", "shuffle", "radio"
    // "Create tag" dialog: a new (private) tag, nothing tagged with it yet.
    Q_INVOKABLE void createTag(const QString &name);
    // Any ⋯ menu, as Roon's add menu: kind "track" | "album" | "artist" | "playlist" | "queue" (a queue
    // item) | "queueAll" (the queue's own ⋯); oid "" = the open album/artist/playlist page. Fills
    // trackMenu: { kind, oid, title, subtitle, image, round, favorite, banned, inLibrary, service,
    // artists, albumKey, albumTitle, editable, deletable, current, previous, upcoming, ... }.
    // hint: what the row already shows (title, subtitle, image, playlistItem), so the header is there at once.
    Q_INVOKABLE void itemMenu(const QString &kind, const QString &oid, const QVariantMap &hint = {});
    // A menu entry: "addLibrary", "playlist" {playlist}, "newPlaylist" {name}, "listenLater", "ban",
    // "unban", "fileInfo", "removeFromPlaylist" {item}, queue items "playNow" / "playFromHere" / "remove",
    // playlists "rename" / "copy" {name} / "delete", the queue's "playlist"/"newPlaylist" {scope}, and the
    // track actions trackAction() knows.
    Q_INVOKABLE void itemAction(const QString &kind, const QString &oid, const QString &action, const QVariantMap &args = {});
    // Queue drag-to-reorder: drop item `id` on the row of item `onId` (before it moving up, after it
    // moving down, as Roon's QueueMovePlanner); the playing item doesn't move.
    Q_INVOKABLE void moveQueueItem(const QString &id, const QString &onId);
    // Playlist drag-to-reorder: drop PlaylistItem `item` on `onItem` in the open editable playlist.
    Q_INVOKABLE void movePlaylistItem(const QString &item, const QString &onItem);
    // Listen Later: remove an item (ListenLaterState.None = 0).
    Q_INVOKABLE void removeListenLater(const QString &itemOid, const QString &kind = QString(), const QString &oid = QString(), const QString &title = QString());
    // My Live Radio: add a station by URL (optional name and description).
    Q_INVOKABLE void addRadioStation(const QString &name, const QString &url, const QString &description = QString());
    // The tag picker for a ⋯ menu's item or genre page (checked = that item has the tag);
    // tagTarget/tagAlbum/createTagForAlbum then act on that item until the album page's picker opens again.
    Q_INVOKABLE void loadTagsFor(const QString &kind, const QString &oid = QString())
    {
        emit commandRequested(QStringLiteral("loadTagsFor"), {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}});
    }
    Q_INVOKABLE void tagTarget(const QString &tagOid, bool on)
    {
        emit commandRequested(QStringLiteral("tagTarget"), {{QStringLiteral("tag"), tagOid}, {QStringLiteral("on"), on}});
    }
    Q_INVOKABLE void trackAction(const QString &oid, const QString &action)
    {
        emit commandRequested(QStringLiteral("trackAction"), {{QStringLiteral("oid"), oid}, {QStringLiteral("action"), action}});
    }
    void setArtist(const QVariantMap &a) { m_artist = a; emit artistChanged(); }
    // key: PerformerId. Opens the artist page's data (the page itself is QML's navigate()). With an empty key, oid (a
    // PerformerLite, e.g. an item menu's "Go to <name>" entry) is resolved by loomd2 to its PerformerId; artist.key follows.
    Q_INVOKABLE void openArtist(const QString &key, const QString &oid = QString())
    {
        QVariantMap args{{QStringLiteral("key"), key}};
        if (key.isEmpty() && !oid.isEmpty())
            args.insert(QStringLiteral("oid"), oid);
        emit commandRequested(QStringLiteral("openArtist"), args);
    }
    Q_INVOKABLE void playArtist(const QString &how) { emit commandRequested(QStringLiteral("playArtist"), {{QStringLiteral("how"), how}}); }
    // The artist page's COMPOSITIONS tab: { ordering, catalog, library, favorites, text } re-asks
    // Library::BrowsePerformerWorks; more loads the next window of the same browser.
    Q_INVOKABLE void setArtistWorksView(const QVariantMap &v) { emit commandRequested(QStringLiteral("artistWorksView"), v); }
    Q_INVOKABLE void moreArtistWorks() { emit commandRequested(QStringLiteral("artistWorksMore"), {}); }
    void setWork(const QVariantMap &w) { m_work = w; emit workChanged(); }
    // key: WorkId (library or streaming). Opens the work page's data.
    Q_INVOKABLE void openWork(const QString &key) { emit commandRequested(QStringLiteral("openWork"), {{QStringLiteral("key"), key}}); }
    // All recordings: { view: recordings|albums, ordering, complete, library, favorites, text }.
    Q_INVOKABLE void setWorkView(const QVariantMap &v) { emit commandRequested(QStringLiteral("workView"), v); }
    Q_INVOKABLE void moreWork() { emit commandRequested(QStringLiteral("workMore"), {}); }
    // how: now | next | queue (Roon's work split button has no Shuffle).
    // oid: the work a menu was opened on (a card/row); empty = the open composition page.
    Q_INVOKABLE void playWork(const QString &how, const QString &oid = {}) { emit commandRequested(QStringLiteral("playWork"), {{QStringLiteral("how"), how}, {QStringLiteral("oid"), oid}}); }
    // One recording (a WorkTracksGroup): its tracks, in order.
    Q_INVOKABLE void playRecording(int index, const QString &how)
    {
        emit commandRequested(QStringLiteral("playRecording"), {{QStringLiteral("index"), index}, {QStringLiteral("how"), how}});
    }
    QString artBase() const { return m_artBase; }
    QVariantList services() const { return m_services; }
    Lyrics *lyrics() { return &m_lyrics; }

    QVariantList cores() const { return m_cores; }
    QString coreId() const { return m_coreId; }
    QString coreVersion() const { return m_coreVersion; }
    void setCores(const QVariantList &cores, const QString &currentId, const QString &version)
    {
        m_cores = cores;
        m_coreId = currentId;
        m_coreVersion = version;
        emit coresChanged();
    }
    QVariantList profiles() const { return m_profiles; }
    QString profileId() const { return m_profileId; }
    void setProfiles(const QVariantList &profiles, const QString &current)
    {
        m_profiles = profiles;
        m_profileId = current;
        emit profilesChanged();
    }
    bool lyricsFromDms() const;
    void setLyricsFromDms(bool on);
    bool lyricsRoonFallback() const;
    void setLyricsRoonFallback(bool on);
    bool playlistsInRail() const;
    void setPlaylistsInRail(bool on);
    bool railStartsExpanded() const;
    bool nowPlayingLyrics() const;
    QString composerCredits() const;
    bool showPlaylistLinks() const { return boolSetting("showPlaylistLinks", QStringLiteral("ui/playlistLinks"), false); }
    void setShowPlaylistLinks(bool on) { storeSetting("showPlaylistLinks", QStringLiteral("ui/playlistLinks"), on); }
    bool showTagLinks() const { return boolSetting("showTagLinks", QStringLiteral("ui/tagLinks"), false); }
    void setShowTagLinks(bool on) { storeSetting("showTagLinks", QStringLiteral("ui/tagLinks"), on); }
    bool showTrackNumbers() const { return boolSetting("showTrackNumbers", QStringLiteral("ui/trackNumbers"), false); }
    void setShowTrackNumbers(bool on) { storeSetting("showTrackNumbers", QStringLiteral("ui/trackNumbers"), on); }
    void setComposerCredits(const QString &v);
    QVariantList nameLanguages() const;
    void setNameLanguages(const QVariantList &langs);
    QStringList enabledNameLanguages() const;
    // Roon's Editorial sources, in order, enabled only: "Wikipedia:ko", "Rovi-albums:en", ...
    QStringList editorialSources() const;
    // Roon's General prefs that live on this client, seeded once from her Roon's Settings files
    // (missing file = Roon's default). Keys: showHidden, albumDates (original|release), artistSort
    // (first|last), composerSort (last|first), compilationSort (title|various), albumFormat,
    // albumLoudness, albumCompilation, folderArt ("Folder browser shows cover art when available").
    Q_PROPERTY(QVariantMap prefs READ prefs NOTIFY prefsChanged)
    QVariantMap prefs() const;
    Q_INVOKABLE void setPref(const QString &key, const QVariant &value);
    // Editorial sources in Roon's order: [{name, source, enabled}] (Settings > General > Editorial sources).
    Q_PROPERTY(QVariantList editorialList READ editorialList WRITE setEditorialList NOTIFY prefsChanged)
    QVariantList editorialList() const;
    void setEditorialList(const QVariantList &list);
    // Core-side streaming prefs (Library.PreferEditedVersions / MqaPreference: Prefer|Default|Avoid|ReallyAvoid).
    Q_PROPERTY(QVariantMap corePrefs READ corePrefs NOTIFY corePrefsChanged)
    QVariantMap corePrefs() const { return m_corePrefs; }
    void setCorePrefs(const QVariantMap &m) { if (m != m_corePrefs) { m_corePrefs = m; emit corePrefsChanged(); } }
    Q_INVOKABLE void setCorePref(const QString &key, const QVariant &value)
    {
        emit commandRequested(QStringLiteral("corePref"), {{QStringLiteral("key"), key}, {QStringLiteral("value"), value}});
    }
    // Listen Later played thresholds (Core-side, per profile): { loaded, duration (s), percent (0..1) }.
    Q_PROPERTY(QVariantMap listenLaterPrefs READ listenLaterPrefs NOTIFY listenLaterPrefsChanged)
    QVariantMap listenLaterPrefs() const { return m_listenLaterPrefs; }
    void setListenLaterPrefs(const QVariantMap &m) { if (m != m_listenLaterPrefs) { m_listenLaterPrefs = m; emit listenLaterPrefsChanged(); } }
    Q_INVOKABLE void setListenLaterThreshold(const QString &key, const QVariant &value);
    // Roon Displays (Transport::ZoneDisplays): [{ oid, name, type, enabled, activeOnCurrent, activeZoneName }].
    Q_PROPERTY(QVariantList displays READ displays NOTIFY displaysChanged)
    QVariantList displays() const { return m_displays; }
    void setDisplays(const QVariantList &d) { if (d != m_displays) { m_displays = d; emit displaysChanged(); } }
    Q_PROPERTY(QString webDisplayUrl READ webDisplayUrl NOTIFY artBaseChanged)
    QString webDisplayUrl() const;
    Q_INVOKABLE void setDisplayActive(const QString &oid, bool active);
    // Roon's three modes per display and its rename dialog: mode "now" (Display now: ZoneDisplay::Activate for the selected zone),
    // "stop" (Stop display: Deactivate), "start" (Start on playback: AddAutomaticZone), "manual" (Don't start on playback:
    // RemoveAutomaticZone). displays[] rows carry `automatic` (the selected zone is one of the display's AutomaticZones).
    Q_INVOKABLE void setDisplayMode(const QString &oid, const QString &mode)
    {
        emit commandRequested(QStringLiteral("setDisplayMode"), {{QStringLiteral("oid"), oid}, {QStringLiteral("mode"), mode}});
    }
    Q_INVOKABLE void renameDisplay(const QString &oid, const QString &name)
    {
        emit commandRequested(QStringLiteral("renameDisplay"), {{QStringLiteral("oid"), oid}, {QStringLiteral("name"), name}});
    }
    Q_INVOKABLE void setDisplayEnabled(const QString &oid, bool enabled)
    {
        emit commandRequested(QStringLiteral("setDisplayEnabled"), {{QStringLiteral("oid"), oid}, {QStringLiteral("enabled"), enabled}});
    }
    Q_INVOKABLE void setDisplayLyrics(const QString &oid, bool enabled)
    {
        emit commandRequested(QStringLiteral("setDisplayLyrics"), {{QStringLiteral("oid"), oid}, {QStringLiteral("enabled"), enabled}});
    }
    // The queue ⋮ menu's Export for scope "previous" | "upcoming" | "all" (fills exportInfo; the daemon copies nothing), and
    // "Add to tag" for the same scopes is itemMenu("queueAll") + loadTagsFor("queueAll") with args.scope via itemAction.
    Q_INVOKABLE void exportQueue(const QString &scope) { emit commandRequested(QStringLiteral("queueExport"), {{QStringLiteral("scope"), scope}}); }
    Q_INVOKABLE void clearExportInfo() { emit commandRequested(QStringLiteral("queueExportClear"), {}); }
    Q_INVOKABLE void loadTagsForQueue(const QString &scope)
    {
        emit commandRequested(QStringLiteral("loadTagsFor"), {{QStringLiteral("kind"), QStringLiteral("queueAll")}, {QStringLiteral("scope"), scope}});
    }
    // Alerts (top bar warning triangle): the list follows the Core; snooze is Roon's "Remind me later" on the stale-background-work notice.
    Q_INVOKABLE void snoozeBackgroundAlert() { emit commandRequested(QStringLiteral("alertsSnooze"), {}); }
    // Discover page and the Home statistics modals ("Your top artists / releases / genres", each with its own period).
    Q_INVOKABLE void loadDiscover(int birthYear = 0, int maxCount = 0)
    {
        emit commandRequested(QStringLiteral("discoverLoad"), {{QStringLiteral("birthYear"), birthYear}, {QStringLiteral("maxCount"), maxCount}});
    }
    Q_INVOKABLE void clearDiscover() { emit commandRequested(QStringLiteral("discoverClear"), {}); }
    Q_INVOKABLE void loadHomeStatsMore(const QString &kind, const QString &period = QString())
    {
        emit commandRequested(QStringLiteral("homeStatsMore"), {{QStringLiteral("kind"), kind}, {QStringLiteral("period"), period}});
    }
    Q_INVOKABLE void clearHomeStatsMore() { emit commandRequested(QStringLiteral("homeStatsMoreClear"), {}); }
    // "Get sharable link" (Sharing::GetShareLink): kind album | track | artist; fills shareLink {kind, oid, loading, url, failed}.
    Q_INVOKABLE void loadShareLink(const QString &kind, const QString &oid)
    {
        emit commandRequested(QStringLiteral("shareLink"), {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}});
    }
    // Settings > Essentials: "Show Essentials for all artists" and how many artists have it hidden (essentialsHiddenCount in artistExtras).
    Q_INVOKABLE void showEssentialsForAllArtists() { emit commandRequested(QStringLiteral("essentialsShowAll"), {}); }
    Q_INVOKABLE void loadEssentialsHiddenCount() { emit commandRequested(QStringLiteral("essentialsHiddenCount"), {}); }
    // Home daily mix menu "Save daily mix": a playlist "Daily Mix: <genre>" with the mix's tracks.
    Q_INVOKABLE void saveDailyMix(const QString &oid, const QString &name = QString())
    {
        emit commandRequested(QStringLiteral("saveDailyMix"), {{QStringLiteral("oid"), oid}, {QStringLiteral("name"), name}});
    }
    // Current zone's Signal Path + MUSE (DSP): { supported, loading, enabled, activePreset, presets, items, signalPath }.
    Q_PROPERTY(QVariantMap zoneDsp READ zoneDsp NOTIFY zoneDspChanged)
    QVariantMap zoneDsp() const { return m_zoneDsp; }
    void setZoneDsp(const QVariantMap &m) { if (m != m_zoneDsp) { m_zoneDsp = m; emit zoneDspChanged(); } }
    Q_INVOKABLE void loadZoneDsp();
    // MUSE edits (docs/ipc-protocol.md "MUSE"): op is the loomd command (dspSet, dspAddItem, ...).
    Q_INVOKABLE void muse(const QString &op, const QVariantMap &args = {}) { if (!m_mock) emit commandRequested(op, args); }
    // The zone's signal path per endpoint, with Roon's titles and texts (docs "Signal path").
    // Roon Radio from the broker: {auto, canAutoNow, running, channel, loop, paused, status, recomputing,
    // supportsLibraryOnly, libraryOnly, supportsExplicitFilter, explicitFilter, supportsFeedback, debugId, seed}.
    Q_PROPERTY(QVariantMap radioInfo READ radioInfo NOTIFY radioInfoChanged)
    QVariantMap radioInfo() const { return m_radioInfo; }
    void setRadioInfo(const QVariantMap &m) { if (m != m_radioInfo) { m_radioInfo = m; emit radioInfoChanged(); } }
    // Queue header: {count, currentIndex, trackCountRemaining, lengthSecondsRemaining, lengthSeconds, clearLabel, liveRadio}.
    Q_PROPERTY(QVariantMap queueInfo READ queueInfo NOTIFY queueInfoChanged)
    QVariantMap queueInfo() const { return m_queueInfo; }
    void setQueueInfo(const QVariantMap &m) { if (m != m_queueInfo) { m_queueInfo = m; emit queueInfoChanged(); } }
    // Settings > Storage: {locations:[{oid,id,name,type,path,isOnline,isEnabled,offlineReason,isScanning,scannedFileCount,
    // musicFileCount,lastScanMs,realTime,canRemove,canEnableDisable,canRescan,canEditLocation,canEditOptions,config{...}}], defaultIgnorePatterns}.
    Q_PROPERTY(QVariantMap storage READ storage NOTIFY storageChanged)
    QVariantMap storage() const { return m_storage; }
    void setStorage(const QVariantMap &m) { if (m != m_storage) { m_storage = m; emit storageChanged(); } }
    // The Core's folder picker: {drives:[...]} then {drive, entry, path, isRoot, entries:[{oid,name,path,restricted,readOnly}], error?}.
    Q_PROPERTY(QVariantMap storageBrowse READ storageBrowse NOTIFY storageBrowseChanged)
    QVariantMap storageBrowse() const { return m_storageBrowse; }
    void setStorageBrowse(const QVariantMap &m) { m_storageBrowse = m; emit storageBrowseChanged(); }
    // Metadata editor read side (Library::GetAlbumEditInfo / GetTrackEditInfo): {kind, oid, loading, failed?, title:{value,meta,file,edit,custom,hasMeta,hasFile}, version, genres:{values,meta,file,adds,removes}, dates..., hidden, pick, rating}. docs: Metadata editors.
    Q_PROPERTY(QVariantMap editInfo READ editInfo NOTIFY editInfoChanged)
    QVariantMap editInfo() const { return m_editInfo; }
    void setEditInfo(const QVariantMap &m) { if (m != m_editInfo) { m_editInfo = m; emit editInfoChanged(); } }
    // Settings > General / Setup / Roon ARC, read from Settings, Transport, Mobile and Accounts: {server{...}, account{...}, setup{...}, arc{...}}. docs: Core settings.
    Q_PROPERTY(QVariantMap serverSettings READ serverSettings NOTIFY serverSettingsChanged)
    QVariantMap serverSettings() const { return m_serverSettings; }
    void setServerSettings(const QVariantMap &m) { if (m != m_serverSettings) { m_serverSettings = m; emit serverSettingsChanged(); } }
    // Settings > Backups: {schedules:[...], items:[...], restoreProgress, ...}. docs: Core settings.
    Q_PROPERTY(QVariantMap backups READ backups NOTIFY backupsChanged)
    QVariantMap backups() const { return m_backups; }
    void setBackups(const QVariantMap &m) { if (m != m_backups) { m_backups = m; emit backupsChanged(); } }
    // Settings > Library: {counts, skipped:[...], analysis{...}, import{...}}. docs: Core settings.
    Q_PROPERTY(QVariantMap libraryMaintenance READ libraryMaintenance NOTIFY libraryMaintenanceChanged)
    QVariantMap libraryMaintenance() const { return m_libraryMaintenance; }
    void setLibraryMaintenance(const QVariantMap &m) { if (m != m_libraryMaintenance) { m_libraryMaintenance = m; emit libraryMaintenanceChanged(); } }
    // Settings > Services login state per service (read-only): [{id, name, status, statusText, username, ...}]. docs: Core settings.
    Q_PROPERTY(QVariantList serviceLogins READ serviceLogins NOTIFY serviceLoginsChanged)
    QVariantList serviceLogins() const { return m_serviceLogins; }
    void setServiceLogins(const QVariantList &m) { if (m != m_serviceLogins) { m_serviceLogins = m; emit serviceLoginsChanged(); } }
    // Zone settings: {zone{iconKey,...}, endpoints:[{oid,name,device{...},autoStandby{...},volumeLimits{...}}], setup{...}, products:[...]}. docs: Zone settings.
    Q_PROPERTY(QVariantMap zoneSetup READ zoneSetup NOTIFY zoneSetupChanged)
    QVariantMap zoneSetup() const { return m_zoneSetup; }
    void setZoneSetup(const QVariantMap &m) { if (m != m_zoneSetup) { m_zoneSetup = m; emit zoneSetupChanged(); } }
    // Top-bar autocomplete: {terms, state, rows:[{kind, ...}]}. docs: Search autocomplete.
    Q_PROPERTY(QVariantMap searchSuggest READ searchSuggest NOTIFY searchSuggestChanged)
    QVariantMap searchSuggest() const { return m_searchSuggest; }
    void setSearchSuggest(const QVariantMap &m) { if (m != m_searchSuggest) { m_searchSuggest = m; emit searchSuggestChanged(); } }
    // Seek bar waveform of the selected zone's track: {available, points:[0..255 x2000]}. docs: Waveform.
    Q_PROPERTY(QVariantMap waveform READ waveform NOTIFY waveformChanged)
    QVariantMap waveform() const { return m_waveform; }
    void setWaveform(const QVariantMap &m) { if (m != m_waveform) { m_waveform = m; emit waveformChanged(); } }
    // Artist page Essentials and upcoming concerts: {key, essentials:{...}, concerts:{...}}. docs: Artist extras.
    Q_PROPERTY(QVariantMap artistExtras READ artistExtras NOTIFY artistExtrasChanged)
    QVariantMap artistExtras() const { return m_artistExtras; }
    void setArtistExtras(const QVariantMap &m) { if (m != m_artistExtras) { m_artistExtras = m; emit artistExtrasChanged(); } }
    // The top bar warning triangle: {items:[{id, kind, severity, title, text, detail, progress, complete, action}], toasts:[...], count}. docs: Alerts.
    Q_PROPERTY(QVariantMap alerts READ alerts NOTIFY alertsChanged)
    QVariantMap alerts() const { return m_alerts; }
    void setAlerts(const QVariantMap &m) { if (m != m_alerts) { m_alerts = m; emit alertsChanged(); } }
    // The Discover page (Library::GetDiscoverData): {loading, shelves:{...}}. docs: Discover.
    Q_PROPERTY(QVariantMap discover READ discover NOTIFY discoverChanged)
    QVariantMap discover() const { return m_discover; }
    void setDiscover(const QVariantMap &m) { if (m != m_discover) { m_discover = m; emit discoverChanged(); } }
    // Home "Your top artists / releases / genres" modals: {kind, period, periods, loading, rows, max}. docs: Home statistics lists.
    Q_PROPERTY(QVariantMap homeStatsMore READ homeStatsMore NOTIFY homeStatsMoreChanged)
    QVariantMap homeStatsMore() const { return m_homeStatsMore; }
    void setHomeStatsMore(const QVariantMap &m) { if (m != m_homeStatsMore) { m_homeStatsMore = m; emit homeStatsMoreChanged(); } }
    // The queue ⋮ "Export": {scope, loading, count, tracks:[...], manifestCsv}. docs: Queue tags and export.
    Q_PROPERTY(QVariantMap exportInfo READ exportInfo NOTIFY exportInfoChanged)
    QVariantMap exportInfo() const { return m_exportInfo; }
    void setExportInfo(const QVariantMap &m) { if (m != m_exportInfo) { m_exportInfo = m; emit exportInfoChanged(); } }
    // "Get sharable link": {kind, oid, loading, url, failed}. docs: Share link.
    Q_PROPERTY(QVariantMap shareLink READ shareLink NOTIFY shareLinkChanged)
    QVariantMap shareLink() const { return m_shareLink; }
    void setShareLink(const QVariantMap &m) { if (m != m_shareLink) { m_shareLink = m; emit shareLinkChanged(); } }
    // ---- parity round 2, agent H: loomd2 only (docs "Version mismatch, Roon OS and Roon Bridges", "Import",
    // "Export to a folder", "Bookmarks on the Core") ----
    // The Core refused our version (SH-75): reason, branches, protocol versions, the Core's updates, Roon's flags.
    Q_PROPERTY(QVariantMap coreVersionMismatch READ coreVersionMismatch NOTIFY coreVersionMismatchChanged)
    QVariantMap coreVersionMismatch() const { return m_coreVersionMismatch; }
    void setCoreVersionMismatch(const QVariantMap &m) { if (m != m_coreVersionMismatch) { m_coreVersionMismatch = m; emit coreVersionMismatchChanged(); } }
    // Find Roon OS (ST-81): {searching, items:[{ip, webPort, url, version, vendor, model, serial}]}.
    Q_PROPERTY(QVariantMap roonOs READ roonOs NOTIFY roonOsChanged)
    QVariantMap roonOs() const { return m_roonOs; }
    void setRoonOs(const QVariantMap &m) { if (m != m_roonOs) { m_roonOs = m; emit roonOsChanged(); } }
    // Roon Bridges on the network (ST-203 / ST-204): {searching, items:[{uniqueId, machineName, ipAddress, osVersion, updates}]}.
    Q_PROPERTY(QVariantMap roonBridges READ roonBridges NOTIFY roonBridgesChanged)
    QVariantMap roonBridges() const { return m_roonBridges; }
    void setRoonBridges(const QVariantMap &m) { if (m != m_roonBridges) { m_roonBridges = m; emit roonBridgesChanged(); } }
    // Import by copy (SH-84 / SH-85): progress, error, the duplicates dialog's rows.
    Q_PROPERTY(QVariantMap importStatus READ importStatus NOTIFY importStatusChanged)
    QVariantMap importStatus() const { return m_importStatus; }
    void setImportStatus(const QVariantMap &m) { if (m != m_importStatus) { m_importStatus = m; emit importStatusChanged(); } }
    // Export to a folder (ED-136): counts, status, current file, per-track results.
    Q_PROPERTY(QVariantMap exportRun READ exportRun NOTIFY exportRunChanged)
    QVariantMap exportRun() const { return m_exportRun; }
    void setExportRun(const QVariantMap &m) { if (m != m_exportRun) { m_exportRun = m; emit exportRunChanged(); } }
    // {outdated, daemonLevel, appLevel, text}: the connected loomd's API level is older than this app's (base/ApiLevel.h).
    Q_PROPERTY(QVariantMap daemonOutdated READ daemonOutdated NOTIFY daemonOutdatedChanged)
    QVariantMap daemonOutdated() const { return m_daemonOutdated; }
    void setDaemonOutdated(const QVariantMap &m) { if (m != m_daemonOutdated) { m_daemonOutdated = m; emit daemonOutdatedChanged(); } }
    // Started with --arc: the daemon is arcd (ROON ARC's side), not loomd. Set once, before the first page (base/Backend.h).
    Q_PROPERTY(bool arcMode READ arcMode NOTIFY arcModeChanged)
    bool arcMode() const { return m_arcMode; }
    void setArcMode(bool on);
    // What the daemon has, {name: bool} for every feature of docs/arc-ipc.md ("Hello and features"): a page hides what isn't.
    Q_PROPERTY(QVariantMap features READ features NOTIFY featuresChanged)
    QVariantMap features() const { return m_features; }
    void setFeatures(const QVariantMap &m) { if (m != m_features) { m_features = m; emit featuresChanged(); } }
    // Why there is no daemon to talk to: the other mode's daemon answered on the socket. Empty when all is well.
    Q_PROPERTY(QString wrongDaemon READ wrongDaemon NOTIFY wrongDaemonChanged)
    QString wrongDaemon() const { return m_wrongDaemon; }
    void setWrongDaemon(const QString &s) { if (s != m_wrongDaemon) { m_wrongDaemon = s; emit wrongDaemonChanged(); } }
    // arcd's own props (`arc:session` is arc.session): docs/arc-ipc.md, "arcd's own names". Empty with loomd.
    Q_PROPERTY(QVariantMap arc READ arc NOTIFY arcChanged)
    QVariantMap arc() const { return m_arc; }
    // arcd's download list (`arc:downloads`).
    Q_PROPERTY(loom::ListModelBase *arcDownloads READ arcDownloads CONSTANT)
    ListModelBase *arcDownloads();
    RowModel *arcDownloadsModel();
    // A call that wants its answer: replied() comes with the returned id, ok = false and the reason when it failed or the
    // daemon went away. Calls nobody waits for go through the invokables above.
    Q_INVOKABLE int request(const QString &method, const QVariantMap &args = {});
    // "Albums in my library" order {sort: Popularity | ReleaseDate | Title, ascending}; loomd2 only.
    Q_PROPERTY(QVariantMap artistLibrarySort READ artistLibrarySort NOTIFY artistLibrarySortChanged)
    QVariantMap artistLibrarySort() const { return m_artistLibrarySort; }
    void setArtistLibrarySort(const QVariantMap &m) { if (m != m_artistLibrarySort) { m_artistLibrarySort = m; emit artistLibrarySortChanged(); } }
    // PlaylistBrowser.ErrorLoading: "MissingLibrary" when the Core's playlists have no root folder, else ""; loomd2 only.
    Q_PROPERTY(QString playlistsError READ playlistsError NOTIFY playlistsErrorChanged)
    QString playlistsError() const { return m_playlistsError; }
    void setPlaylistsError(const QString &v) { if (v != m_playlistsError) { m_playlistsError = v; emit playlistsErrorChanged(); } }
    // Roon's export queue (dialog_exports): {active, completed, failed, isActive}; loomd2 only.
    Q_PROPERTY(QVariantMap exports READ exports NOTIFY exportsChanged)
    QVariantMap exports() const { return m_exports; }
    void setExports(const QVariantMap &m) { if (m != m_exports) { m_exports = m; emit exportsChanged(); } }
    // The outcome of the last call whose dialog shows Roon's error banner: {call, seq, ok, status, text}.
    Q_PROPERTY(QVariantMap callResult READ callResult NOTIFY callResultChanged)
    QVariantMap callResult() const { return m_callResult; }
    void setCallResult(const QVariantMap &m) { if (m != m_callResult) { m_callResult = m; emit callResultChanged(); } }
    // A bookmark resolved for opening (SH-45): {id, page, oid, key, terms, ...}.
    Q_PROPERTY(QVariantMap bookmarkOpen READ bookmarkOpen NOTIFY bookmarkOpenChanged)
    QVariantMap bookmarkOpen() const { return m_bookmarkOpen; }
    // An answer per bookmarkOpen call: always emitted, an equal one too (reopening the same bookmark).
    void setBookmarkOpen(const QVariantMap &m) { m_bookmarkOpen = m; emit bookmarkOpenChanged(); }
    // Album gallery (item menus): {oid, album, loading, supportsSetMain, images:[{id, auxFileId, url, title, subtitle, width, height}]}.
    // loomd2 only (docs "Item menus", albumImages {oid}); empty until first asked for.
    Q_PROPERTY(QVariantMap albumImages READ albumImages NOTIFY albumImagesChanged)
    QVariantMap albumImages() const { return m_albumImages; }
    void setAlbumImages(const QVariantMap &m) { if (m != m_albumImages) { m_albumImages = m; emit albumImagesChanged(); } }
    // A queue row's "View parts...": {id, loading, gone?, title, image, composers, performers, parts:[{id, trackOid, title,
    // mainPerformers, length, available, corrupt, playing}]}. loomd2 only (docs "Item menus", Queue row; queueParts {id}).
    Q_PROPERTY(QVariantMap queueParts READ queueParts NOTIFY queuePartsChanged)
    QVariantMap queueParts() const { return m_queueParts; }
    void setQueueParts(const QVariantMap &m) { if (m != m_queueParts) { m_queueParts = m; emit queuePartsChanged(); } }
    // Roon's selection bar for the current selection (selectionBar {surface, kind, oids | page+all}): {surface, kind, oids, count,
    // countText, selectAll, selectMenu, play:[{how, label, default}], more, edit?, merge?, remove?, delete?}. loomd2 only
    // (docs "Selection bar").
    Q_PROPERTY(QVariantMap selectionBar READ selectionBar NOTIFY selectionBarChanged)
    QVariantMap selectionBar() const { return m_selectionBar; }
    void setSelectionBar(const QVariantMap &m) { if (m != m_selectionBar) { m_selectionBar = m; emit selectionBarChanged(); } }
    // Settings > Play actions: {categories:[{id, name, items, valid, defaults, customized}], labels:{how: label}}; change it
    // with setSetting {key: "playActions"}. loomd2 only (docs "Play actions").
    Q_PROPERTY(QVariantMap playActions READ playActions NOTIFY playActionsChanged)
    QVariantMap playActions() const { return m_playActions; }
    void setPlayActions(const QVariantMap &m) { if (m != m_playActions) { m_playActions = m; emit playActionsChanged(); } }
    // Roon Radio's popups: {hideRadioPopup, hideDisablePopup, count}; setSetting {key: "radioPopups"}. loomd2 only.
    Q_PROPERTY(QVariantMap radioPopups READ radioPopups NOTIFY radioPopupsChanged)
    QVariantMap radioPopups() const { return m_radioPopups; }
    void setRadioPopups(const QVariantMap &m) { if (m != m_radioPopups) { m_radioPopups = m; emit radioPopupsChanged(); } }
    // Grouping / transfer in progress: {op: "link"|"transfer", state: "busy"|"done"|"failed", text, error, seq}. loomd2 only.
    Q_PROPERTY(QVariantMap zoneOp READ zoneOp NOTIFY zoneOpChanged)
    QVariantMap zoneOp() const { return m_zoneOp; }
    void setZoneOp(const QVariantMap &m) { if (m != m_zoneOp) { m_zoneOp = m; emit zoneOpChanged(); } }
    // The play toast: {seq, zone, text, undo}; "Undo" calls undo {zone} while zones[].canUndo. loomd2 only.
    Q_PROPERTY(QVariantMap playFeedback READ playFeedback NOTIFY playFeedbackChanged)
    QVariantMap playFeedback() const { return m_playFeedback; }
    void setPlayFeedback(const QVariantMap &m) { if (m != m_playFeedback) { m_playFeedback = m; emit playFeedbackChanged(); } }
    // Roon Radio's next pick (radioRecommendation {on}): {zone, swim, loading, status, item}. loomd2 only.
    Q_PROPERTY(QVariantMap radioRecommendation READ radioRecommendation NOTIFY radioRecommendationChanged)
    QVariantMap radioRecommendation() const { return m_radioRecommendation; }
    void setRadioRecommendation(const QVariantMap &m) { if (m != m_radioRecommendation) { m_radioRecommendation = m; emit radioRecommendationChanged(); } }
    // Now Playing's Bio performers ({trackOid, performers, index}) and the Essentials deck ({key, focus, cards, outcome}). loomd2 only.
    Q_PROPERTY(QVariantMap nowPlayingBio READ nowPlayingBio NOTIFY nowPlayingBioChanged)
    QVariantMap nowPlayingBio() const { return m_nowPlayingBio; }
    void setNowPlayingBio(const QVariantMap &m) { if (m != m_nowPlayingBio) { m_nowPlayingBio = m; emit nowPlayingBioChanged(); } }
    Q_PROPERTY(QVariantMap essentialsDeck READ essentialsDeck NOTIFY essentialsDeckChanged)
    QVariantMap essentialsDeck() const { return m_essentialsDeck; }
    void setEssentialsDeck(const QVariantMap &m) { if (m != m_essentialsDeck) { m_essentialsDeck = m; emit essentialsDeckChanged(); } }
    // Roon's Drops create page: {url, integration, contract, hash, key, state}. loomd2 only.
    Q_PROPERTY(QVariantMap dropsCreate READ dropsCreate NOTIFY dropsCreateChanged)
    QVariantMap dropsCreate() const { return m_dropsCreate; }
    void setDropsCreate(const QVariantMap &m) { if (m != m_dropsCreate) { m_dropsCreate = m; emit dropsCreateChanged(); } }
    // Roon's lyrics credit for the playing track: {trackOid, author, publisher}. loomd2 only.
    Q_PROPERTY(QVariantMap lyricsCredit READ lyricsCredit NOTIFY lyricsCreditChanged)
    QVariantMap lyricsCredit() const { return m_lyricsCredit; }
    void setLyricsCredit(const QVariantMap &m) { if (m != m_lyricsCredit) { m_lyricsCredit = m; emit lyricsCreditChanged(); } }
    // The Merge dialog (mergeLoad {kind, oids}): {kind, title, prompt, text, loading, saving?, items:[{oid, name|title, image,
    // albums?, compositions?, recordings?, period?, dates?, form?, instrumentation?}]}; {merged} after mergeCommit. loomd2 only.
    Q_PROPERTY(QVariantMap mergeInfo READ mergeInfo NOTIFY mergeInfoChanged)
    QVariantMap mergeInfo() const { return m_mergeInfo; }
    void setMergeInfo(const QVariantMap &m) { if (m != m_mergeInfo) { m_mergeInfo = m; emit mergeInfoChanged(); } }
    Q_PROPERTY(QVariantMap editPicker READ editPicker NOTIFY editPickerChanged)   // loomd2 only (docs/ipc-protocol.md "Editors")
    QVariantMap editPicker() const { return m_editPicker; }
    void setEditPicker(const QVariantMap &m) { if (m != m_editPicker) { m_editPicker = m; emit editPickerChanged(); } }
    Q_PROPERTY(QVariantMap libraryMappings READ libraryMappings NOTIFY libraryMappingsChanged)   // loomd2 only (docs/ipc-protocol.md "Editors")
    QVariantMap libraryMappings() const { return m_libraryMappings; }
    void setLibraryMappings(const QVariantMap &m) { if (m != m_libraryMappings) { m_libraryMappings = m; emit libraryMappingsChanged(); } }
    Q_PROPERTY(QVariantMap identify READ identify NOTIFY identifyChanged)   // loomd2 only (docs/ipc-protocol.md "Editors")
    QVariantMap identify() const { return m_identify; }
    void setIdentify(const QVariantMap &m) { if (m != m_identify) { m_identify = m; emit identifyChanged(); } }
    Q_PROPERTY(QVariantMap albumizer READ albumizer NOTIFY albumizerChanged)   // loomd2 only (docs/ipc-protocol.md "Editors")
    QVariantMap albumizer() const { return m_albumizer; }
    void setAlbumizer(const QVariantMap &m) { if (m != m_albumizer) { m_albumizer = m; emit albumizerChanged(); } }
    // ---- backend batches 7, 11, 13 (docs/ipc-protocol.md "Streaming catalogs and Live Radio pages", "Shell services",
    // "Export and share") ----
    // Load failures by model id ("shelf:<key>", "list:<name>"): {failed, status, network, text}. Batch 7. loomd2 only.
    Q_PROPERTY(QVariantMap modelStatus READ modelStatus NOTIFY modelStatusChanged)
    QVariantMap modelStatus() const { return m_modelStatus; }
    void setModelStatus(const QVariantMap &m) { if (m != m_modelStatus) { m_modelStatus = m; emit modelStatusChanged(); } }
    // Live Radio category page (radioCategoryOpen {key}): {key, oid, loading, failed, status, name, description, image, locations, stationsTitle}. loomd2 only.
    Q_PROPERTY(QVariantMap radioCategory READ radioCategory NOTIFY radioCategoryChanged)
    QVariantMap radioCategory() const { return m_radioCategory; }
    void setRadioCategory(const QVariantMap &m) { if (m != m_radioCategory) { m_radioCategory = m; emit radioCategoryChanged(); } }
    // Live Radio station page (radioStationOpen {key}): {key, oid, loading, failed, error, name, image, frequencyBand, location, categories, streams, ...}. loomd2 only.
    Q_PROPERTY(QVariantMap radioStation READ radioStation NOTIFY radioStationChanged)
    QVariantMap radioStation() const { return m_radioStation; }
    void setRadioStation(const QVariantMap &m) { if (m != m_radioStation) { m_radioStation = m; emit radioStationChanged(); } }
    // Roon's bookmarks on the Core (ClientData bookmark_<id>): {supported, loaded, items:[{id, name, type, data}]}. Batch 11. loomd2 only.
    Q_PROPERTY(QVariantMap bookmarks READ bookmarks NOTIFY bookmarksChanged)
    QVariantMap bookmarks() const { return m_bookmarks; }
    void setBookmarks(const QVariantMap &m) { if (m != m_bookmarks) { m_bookmarks = m; emit bookmarksChanged(); } }
    // Core messages (Messaging.Messages): {items:[{oid, status, isNew, notification?, hero?, templates}], hasMessages, unread, hero}. loomd2 only.
    Q_PROPERTY(QVariantMap coreMessages READ coreMessages NOTIFY coreMessagesChanged)
    QVariantMap coreMessages() const { return m_coreMessages; }
    void setCoreMessages(const QVariantMap &m) { if (m != m_coreMessages) { m_coreMessages = m; emit coreMessagesChanged(); } }
    // Library load / database states (Broker.LoadStatus, NetworkStatus): {state, title, lines, helpUrl, internetConnected, ...}. loomd2 only.
    Q_PROPERTY(QVariantMap libraryStatus READ libraryStatus NOTIFY libraryStatusChanged)
    QVariantMap libraryStatus() const { return m_libraryStatus; }
    void setLibraryStatus(const QVariantMap &m) { if (m != m_libraryStatus) { m_libraryStatus = m; emit libraryStatusChanged(); } }
    // Roon's yearly recap while its page is open ({} otherwise): {status, year, pages, playlist, play, listenLater}, or {status,
    // title, text, canRetry}. docs/ipc-protocol.md "Year On Record". Calls: muse("yearOnRecordOpen" / "...Close" / ...).
    Q_PROPERTY(QVariantMap yearOnRecord READ yearOnRecord NOTIFY yearOnRecordChanged)
    QVariantMap yearOnRecord() const { return m_yearOnRecord; }
    // Signing in and the first run (docs/ipc-protocol.md "Signing in and the first run"): {step: "" | "login" | "license" | "folders" |
    // "services" | "audio", login, license} and the service sign-in going on {id, name, how, state, url, error}.
    // The AppImage's own release tag ("" elsewhere), and what loomReleaseCheck {current} found: {current, newest, url}.
    Q_PROPERTY(QString appImageRelease READ appImageRelease CONSTANT)
    QString appImageRelease() const { return QString::fromStdString(loom::base::appImageRelease()); }
    Q_PROPERTY(QVariantMap loomRelease READ loomRelease NOTIFY loomReleaseChanged)
    QVariantMap loomRelease() const { return m_loomRelease; }
    void setLoomRelease(const QVariantMap &m) { if (m != m_loomRelease) { m_loomRelease = m; emit loomReleaseChanged(); } }
    Q_PROPERTY(QVariantMap onboarding READ onboarding NOTIFY onboardingChanged)
    QVariantMap onboarding() const { return m_onboarding; }
    void setOnboarding(const QVariantMap &m) { if (m != m_onboarding) { m_onboarding = m; emit onboardingChanged(); } }
    Q_PROPERTY(QVariantMap signIn READ signIn NOTIFY signInChanged)
    QVariantMap signIn() const { return m_signIn; }
    void setSignIn(const QVariantMap &m) { if (m != m_signIn) { m_signIn = m; emit signInChanged(); } }
    void setYearOnRecord(const QVariantMap &m) { if (m != m_yearOnRecord) { m_yearOnRecord = m; emit yearOnRecordChanged(); } }
    // Which of the newer Roon Server features this Core has, and Roon's Continue Listening session: docs/ipc-protocol.md
    // "Newer Core features (loomd2)". Calls: muse("continueListeningPlay" / "...Dismiss" / "...Set", {on}).
    Q_PROPERTY(QVariantMap coreFeatures READ coreFeatures NOTIFY coreFeaturesChanged)
    QVariantMap coreFeatures() const { return m_coreFeatures; }
    void setCoreFeatures(const QVariantMap &m) { if (m != m_coreFeatures) { m_coreFeatures = m; emit coreFeaturesChanged(); } }
    Q_PROPERTY(QVariantMap continueListening READ continueListening NOTIFY continueListeningChanged)
    QVariantMap continueListening() const { return m_continueListening; }
    void setContinueListening(const QVariantMap &m) { if (m != m_continueListening) { m_continueListening = m; emit continueListeningChanged(); } }
    // Its music, played by loomd: {state: "" | "playing" | "paused", volume 0..1, muted}. Call: muse("yearOnRecordSoundtrack", {...}).
    Q_PROPERTY(QVariantMap yearOnRecordSound READ yearOnRecordSound NOTIFY yearOnRecordSoundChanged)
    QVariantMap yearOnRecordSound() const { return m_yearOnRecordSound; }
    void setYearOnRecordSound(const QVariantMap &m) { if (m != m_yearOnRecordSound) { m_yearOnRecordSound = m; emit yearOnRecordSoundChanged(); } }
    // Import locations (Locations.ImportLocations): {items:[{oid, id, name, online, freeText, current}], current, notice?, empty?}. loomd2 only.
    Q_PROPERTY(QVariantMap importLocations READ importLocations NOTIFY importLocationsChanged)
    QVariantMap importLocations() const { return m_importLocations; }
    void setImportLocations(const QVariantMap &m) { if (m != m_importLocations) { m_importLocations = m; emit importLocationsChanged(); } }
    // A Roon share link being opened (openShareLink {url}): {url, loading, status, resolveStatus, type, albumKey, trackKey, artistKey, error?}. loomd2 only.
    Q_PROPERTY(QVariantMap shareLinkOpen READ shareLinkOpen NOTIFY shareLinkOpenChanged)
    QVariantMap shareLinkOpen() const { return m_shareLinkOpen; }
    void setShareLinkOpen(const QVariantMap &m) { if (m != m_shareLinkOpen) { m_shareLinkOpen = m; emit shareLinkOpenChanged(); } }
    // The image share card (shareCardOpen {kind, oid}): {kind, oid, title, isShow, ready, generating, generated, imageUrl, fileName, lyricsLines}. Batch 13. loomd2 only.
    Q_PROPERTY(QVariantMap shareCard READ shareCard NOTIFY shareCardChanged)
    QVariantMap shareCard() const { return m_shareCard; }
    void setShareCard(const QVariantMap &m) { if (m != m_shareCard) { m_shareCard = m; emit shareCardChanged(); } }
    // Excel / Soundiiz export (spreadsheetExport {format, kind, oids}): {format, kind, loading, status, failed, path}. loomd2 only.
    Q_PROPERTY(QVariantMap spreadsheetExport READ spreadsheetExport NOTIFY spreadsheetExportChanged)
    QVariantMap spreadsheetExport() const { return m_spreadsheetExport; }
    void setSpreadsheetExport(const QVariantMap &m) { if (m != m_spreadsheetExport) { m_spreadsheetExport = m; emit spreadsheetExportChanged(); } }
    // The Core's export / share switches: {excel (Library.SupportsDumpToExcel2), soundiiz, linkSharing (Sharing.SupportsLinkSharing)}. loomd2 only.
    Q_PROPERTY(QVariantMap shareSupport READ shareSupport NOTIFY shareSupportChanged)
    QVariantMap shareSupport() const { return m_shareSupport; }
    void setShareSupport(const QVariantMap &m) { if (m != m_shareSupport) { m_shareSupport = m; emit shareSupportChanged(); } }
    // ---- loomd2 only, parity batches 4 to 6 (docs "Library browsers", "Home", "Detail pages"): one block with its own
    // signals and members, so the other batches' blocks merge next to it.
    Q_PROPERTY(QVariantMap browserSections READ browserSections NOTIFY browserSectionsChanged)
    QVariantMap browserSections() const { return m_browserSections; }
    void setBrowserSections(const QVariantMap &m) { if (m != m_browserSections) { m_browserSections = m; emit browserSectionsChanged(); } }
    Q_PROPERTY(QVariantMap browserAlphaNav READ browserAlphaNav NOTIFY browserAlphaNavChanged)
    QVariantMap browserAlphaNav() const { return m_browserAlphaNav; }
    void setBrowserAlphaNav(const QVariantMap &m) { if (m != m_browserAlphaNav) { m_browserAlphaNav = m; emit browserAlphaNavChanged(); } }
    Q_PROPERTY(QVariantMap browserJump READ browserJump NOTIFY browserJumpChanged)
    QVariantMap browserJump() const { return m_browserJump; }
    void setBrowserJump(const QVariantMap &m) { if (m != m_browserJump) { m_browserJump = m; emit browserJumpChanged(); } }
    Q_PROPERTY(QVariantMap genreTree READ genreTree NOTIFY genreTreeChanged)
    QVariantMap genreTree() const { return m_genreTree; }
    void setGenreTree(const QVariantMap &m) { if (m != m_genreTree) { m_genreTree = m; emit genreTreeChanged(); } }
    Q_PROPERTY(QVariantMap smartPlaylistFocus READ smartPlaylistFocus NOTIFY smartPlaylistFocusChanged)
    QVariantMap smartPlaylistFocus() const { return m_smartPlaylistFocus; }
    void setSmartPlaylistFocus(const QVariantMap &m) { if (m != m_smartPlaylistFocus) { m_smartPlaylistFocus = m; emit smartPlaylistFocusChanged(); } }
    Q_PROPERTY(QVariantMap listeningDetails READ listeningDetails NOTIFY listeningDetailsChanged)
    QVariantMap listeningDetails() const { return m_listeningDetails; }
    void setListeningDetails(const QVariantMap &m) { if (m != m_listeningDetails) { m_listeningDetails = m; emit listeningDetailsChanged(); } }
    Q_PROPERTY(QVariantMap nowPlayingFile READ nowPlayingFile NOTIFY nowPlayingFileChanged)
    QVariantMap nowPlayingFile() const { return m_nowPlayingFile; }
    void setNowPlayingFile(const QVariantMap &m) { if (m != m_nowPlayingFile) { m_nowPlayingFile = m; emit nowPlayingFileChanged(); } }
    Q_PROPERTY(QVariantMap mix READ mix NOTIFY mixChanged)
    QVariantMap mix() const { return m_mix; }
    void setMix(const QVariantMap &m) { if (m != m_mix) { m_mix = m; emit mixChanged(); } }
    Q_PROPERTY(QVariantMap playlistExtras READ playlistExtras NOTIFY playlistExtrasChanged)
    QVariantMap playlistExtras() const { return m_playlistExtras; }
    void setPlaylistExtras(const QVariantMap &m) { if (m != m_playlistExtras) { m_playlistExtras = m; emit playlistExtrasChanged(); } }
    Q_PROPERTY(QVariantMap playlistImproverItems READ playlistImproverItems NOTIFY playlistImproverItemsChanged)
    QVariantMap playlistImproverItems() const { return m_playlistImproverItems; }
    void setPlaylistImproverItems(const QVariantMap &m) { if (m != m_playlistImproverItems) { m_playlistImproverItems = m; emit playlistImproverItemsChanged(); } }
    Q_PROPERTY(QVariantMap playlistDuplicates READ playlistDuplicates NOTIFY playlistDuplicatesChanged)
    QVariantMap playlistDuplicates() const { return m_playlistDuplicates; }
    void setPlaylistDuplicates(const QVariantMap &m) { if (m != m_playlistDuplicates) { m_playlistDuplicates = m; emit playlistDuplicatesChanged(); } }
    Q_PROPERTY(QVariantMap artistPicker READ artistPicker NOTIFY artistPickerChanged)
    QVariantMap artistPicker() const { return m_artistPicker; }
    void setArtistPicker(const QVariantMap &m) { if (m != m_artistPicker) { m_artistPicker = m; emit artistPickerChanged(); } }
Q_SIGNALS:
    void browserSectionsChanged();
    void browserAlphaNavChanged();
    void browserJumpChanged();
    void genreTreeChanged();
    void smartPlaylistFocusChanged();
    void listeningDetailsChanged();
    void nowPlayingFileChanged();
    void mixChanged();
    void playlistExtrasChanged();
    void playlistImproverItemsChanged();
    void playlistDuplicatesChanged();
    void artistPickerChanged();
private:
    QVariantMap m_browserSections, m_browserAlphaNav, m_browserJump, m_genreTree, m_smartPlaylistFocus, m_listeningDetails,
        m_nowPlayingFile, m_mix, m_playlistExtras, m_playlistImproverItems, m_playlistDuplicates, m_artistPicker;
public:
    // Live Radio extras: {local:{...}, languages:[...], stationEdit:{...}}. docs: Live Radio.
    Q_PROPERTY(QVariantMap liveRadio READ liveRadio NOTIFY liveRadioChanged)
    QVariantMap liveRadio() const { return m_liveRadio; }
    void setLiveRadio(const QVariantMap &m) { if (m != m_liveRadio) { m_liveRadio = m; emit liveRadioChanged(); } }
    // Roon Server updates: {supported, disabled, current, available, status, progress, wasJustUpdated, hasChangeLog, changeLog}.
    Q_PROPERTY(QVariantMap updates READ updates NOTIFY updatesChanged)
    QVariantMap updates() const { return m_updates; }
    void setUpdates(const QVariantMap &m) { if (m != m_updates) { m_updates = m; emit updatesChanged(); } }
    Q_PROPERTY(QVariantMap signalPath READ signalPath NOTIFY signalPathChanged)
    QVariantMap signalPath() const { return m_signalPath; }
    void setSignalPath(const QVariantMap &m) { if (m != m_signalPath) { m_signalPath = m; emit signalPathChanged(); } }
    // Result of the last convolution upload: {ok, errors:[{file,line,error,value}]}.
    // Headphone EQ browse results: {vendor, query, vendors:[{oid,name,count}], products:[{oid,name,vendor,type,presets:[{oid,author,type,details}]}]}.
    Q_PROPERTY(QVariantMap dspHeadphoneDb READ dspHeadphoneDb NOTIFY dspHeadphoneDbChanged)
    QVariantMap dspHeadphoneDb() const { return m_dspHeadphoneDb; }
    void setDspHeadphoneDb(const QVariantMap &m) { m_dspHeadphoneDb = m; emit dspHeadphoneDbChanged(); }
    Q_PROPERTY(QVariantMap dspUploadResult READ dspUploadResult NOTIFY dspUploadResultChanged)
    QVariantMap dspUploadResult() const { return m_dspUploadResult; }
    void setDspUploadResult(const QVariantMap &m) { m_dspUploadResult = m; emit dspUploadResultChanged(); }
    Q_INVOKABLE void setDspEnabled(bool on);
    Q_INVOKABLE void loadDspPreset(const QString &oid);
    Q_INVOKABLE void setDspItemEnabled(const QString &oid, bool on);
    // Embedded native RAAT endpoint (libraat-endpoint.so): toggleable local + Tailscale/RAATflector output.
    Q_PROPERTY(QVariantMap raatEndpoint READ raatEndpoint NOTIFY raatEndpointChanged)
    QVariantMap raatEndpoint() const { return m_raatEndpoint; }
    void setRaatEndpoint(const QVariantMap &m) { if (m != m_raatEndpoint) { m_raatEndpoint = m; emit raatEndpointChanged(); } }
    Q_INVOKABLE void setRaatEndpointConfig(const QVariantMap &patch);

    // MPRIS2 D-Bus media player service (auto-disabled when DMS Roon extension is detected).
    Q_PROPERTY(QVariantMap mprisStatus READ mprisStatus NOTIFY mprisStatusChanged)
    QVariantMap mprisStatus() const { return m_mprisStatus; }
    void setMprisStatus(const QVariantMap &m) { if (m != m_mprisStatus) { m_mprisStatus = m; emit mprisStatusChanged(); } }
    Q_INVOKABLE void setMprisEnabled(bool enabled);
    // Roon Audio Outputs (Settings -> Audio): [{ host, ip, os, version, devices: [{ oid, deviceType, name, kind, status, enabled, hasZone, zoneName, zoneId, zoneOid }] }].
    Q_PROPERTY(QVariantList audioDevices READ audioDevices NOTIFY audioDevicesChanged)
    QVariantList audioDevices() const { return m_audioDevices; }
    void setAudioDevices(const QVariantList &g) { if (g != m_audioDevices) { m_audioDevices = g; emit audioDevicesChanged(); } }
    Q_INVOKABLE void enableAudioDevice(const QString &oid, const QString &deviceType);
    Q_INVOKABLE void disableAudioDevice(const QString &oid, const QString &deviceType);
    Q_INVOKABLE void resetAudioDevice(const QString &oid, const QString &deviceType);
    Q_INVOKABLE void renameAudioZone(const QString &zoneOid, const QString &name);
    // Roon Extensions (RoonApi::Extensions & RoonApi::Authorizations) + auto-approval for DuxRoon & DMS Roon.
    Q_PROPERTY(QVariantList extensions READ extensions NOTIFY extensionsChanged)
    Q_PROPERTY(QVariantList extensionAuthorizations READ extensionAuthorizations NOTIFY extensionsChanged)
    Q_PROPERTY(QString selfExtensionId READ selfExtensionId NOTIFY selfExtensionIdChanged)
    Q_PROPERTY(bool autoApproveExtensions READ autoApproveExtensions WRITE setAutoApproveExtensions NOTIFY prefsChanged)
    QString selfExtensionId() const;
    Q_PROPERTY(QString manualCoreHost READ manualCoreHost WRITE setManualCoreHost NOTIFY prefsChanged)
    QString manualCoreHost() const;
    void setManualCoreHost(const QString &host);
    Q_INVOKABLE void connectManualCore(const QString &host);
    QVariantList extensions() const { return m_extensions; }
    QVariantList extensionAuthorizations() const { return m_extensionAuthorizations; }
    void setExtensions(const QVariantList &list) { if (list != m_extensions) { m_extensions = list; emit extensionsChanged(); } }
    void setExtensionAuthorizations(const QVariantList &list) { if (list != m_extensionAuthorizations) { m_extensionAuthorizations = list; emit extensionsChanged(); } }
    bool autoApproveExtensions() const;
    void setAutoApproveExtensions(bool on);
    Q_INVOKABLE void authorizeExtension(const QString &oid);
    Q_INVOKABLE void deauthorizeExtension(const QString &oid);
    Q_INVOKABLE void pairExtension(const QString &oid);
    Q_INVOKABLE void revokeAuthorization(const QString &oid);
    // "Wikipedia:ko" -> "한국어 위키백과", Roon's own display names from editorial_source_preferences_v3.
    QHash<QString, QString> editorialSourceNames() const;
    // Roon's "Show Listen Later on Home" (seeded from her Roon: hidden when hide_listen_later_on_home_* exists).
    Q_PROPERTY(bool listenLaterOnHome READ listenLaterOnHome WRITE setListenLaterOnHome NOTIFY prefsChanged)
    bool listenLaterOnHome() const;
    void setListenLaterOnHome(bool on) { storeSetting("listenLaterOnHome", QStringLiteral("ui/listenLaterOnHome"), on); }
    void setNowPlayingLyrics(bool on);
    QVariantList nowPlayingPages() const;
    void setNowPlayingPages(const QVariantList &pages);
    bool nowPlayingFormat() const { return boolSetting("nowPlayingFormat", QStringLiteral("ui/nowPlayingFormat"), true); }
    void setNowPlayingFormat(bool on) { storeSetting("nowPlayingFormat", QStringLiteral("ui/nowPlayingFormat"), on); }
    QVariantMap nowPlayingArtist() const { return m_nowPlayingArtist; }
    void setNowPlayingArtist(const QVariantMap &a)
    {
        if (a == m_nowPlayingArtist)
            return;
        m_nowPlayingArtist = a;
        emit nowPlayingArtistChanged();
    }
    // Now Playing is open: load its artist, review and composition (and stop asking once it closes).
    Q_INVOKABLE void wantNowPlayingDetails(bool on) { emit commandRequested(QStringLiteral("nowPlayingDetails"), {{QStringLiteral("on"), on}}); }
    void setRailStartsExpanded(bool on);
    bool dmsLyricsAvailable() const { return m_dmsLyricsAvailable; }
    QStringList dmsLyricsProviders() const { return m_dmsLyricsProviders; }
    void setDmsLyricsInfo(bool available, const QStringList &providers)
    {
        m_dmsLyricsAvailable = available;
        m_dmsLyricsProviders = providers;
    }
    void setSelfExtensionId(const QString &id)
    {
        if (m_selfExtensionId != id) {
            m_selfExtensionId = id;
            emit selfExtensionIdChanged();
        }
    }
    void setLyricsData(const QString &lrc, const QString &plain, const QString &source)
    {
        m_lastLyricsLrc = lrc;
        m_lastLyricsPlain = plain;
        m_lastLyricsSource = source;
        m_lyrics.set(lrc, plain, source);
        emit lyricsDataChanged(lrc, plain, source);
    }
    void clearLyricsData()
    {
        m_lastLyricsLrc.clear();
        m_lastLyricsPlain.clear();
        m_lastLyricsSource.clear();
        m_lyrics.clear();
        emit lyricsDataChanged(QString(), QString(), QString());
    }
    QString lastLyricsLrc() const { return m_lastLyricsLrc; }
    QString lastLyricsPlain() const { return m_lastLyricsPlain; }
    QString lastLyricsSource() const { return m_lastLyricsSource; }
    double posAnchor() const { return m_posAnchor; }

    Q_INVOKABLE void reconnect() { emit commandRequested(QStringLiteral("reconnect"), {}); }
    Q_INVOKABLE void rescanCores() { emit commandRequested(QStringLiteral("rescan"), {}); }
    Q_INVOKABLE void chooseCore(const QString &id) { emit commandRequested(QStringLiteral("chooseCore"), {{QStringLiteral("id"), id}}); }
    Q_INVOKABLE void forgetPairing() { emit commandRequested(QStringLiteral("forgetPairing"), {}); }
    Q_INVOKABLE void chooseProfile(const QString &id) { emit commandRequested(QStringLiteral("profile"), {{QStringLiteral("id"), id}}); }
    double position() const;
    // Sources report position changes here (seek, track change, play/pause).
    void setPlayback(double seconds, bool playing, bool exactTick = false);
    // Optional frontend lyrics provider (DMS lyrics engine). When unset, roonFallback() runs directly.
    void setLyricsProvider(std::function<void(const LyricsQuery &, std::function<void(const QJsonObject &)>)> provider)
    {
        m_lyricsProvider = std::move(provider);
    }
    void requestLyrics(const LyricsQuery &q, std::function<void()> roonFallback);
    void setServices(const QVariantList &s) { m_services = s; emit servicesChanged(); }
    // One row model per streaming shelf ("tidal/GetNewAlbums"); asking for it loads its first
    // page. args: { kind: "genre"|"mood", name, path } for TIDAL's genre/mood shelves
    // (Tidal::GetGenre*(TidalGenre, ...), GetMoodPlaylists(TidalMood, ...)), keyed by path.
    // The model's total is the service's TotalCount; shelfMore() appends the next page.
    Q_INVOKABLE loom::ListModelBase *shelf(const QString &service, const QString &method, const QVariantMap &args = {});
    Q_INVOKABLE void shelfMore(const QString &service, const QString &method, const QVariantMap &args = {});
    // The refresh button: every shelf asks the service again the next time a page shows it.
    Q_INVOKABLE void refreshShelves() { m_staleShelves = QSet<QString>(m_shelves.keyBegin(), m_shelves.keyEnd()); }
    static QString shelfKey(const QString &service, const QString &method, const QVariantMap &args);
    RowModel *shelfModel(const QString &key);
    // One-shot lists for the row browsers ("listenlater", "tags", "myliveradio", "liveradio",
    // "radiocategories", "genres"); loadList asks the Core again.
    Q_INVOKABLE loom::ListModelBase *list(const QString &name);
    RowModel *listModel(const QString &name);
    Q_INVOKABLE void loadList(const QString &name, const QVariantMap &args = {})
    {
        if (m_mock && name == QLatin1String("tags")) {
            mockTagList();
            return;
        }
        if (m_mock && name == QLatin1String("folders")) {
            mockFolderToplevel();
            return;
        }
        QVariantMap a = args;
        a.insert(QStringLiteral("name"), name);
        emit commandRequested(QStringLiteral("loadList"), a);
    }
    // Live Radio station rows / genre rows / listen-later rows: what a click does.
    Q_INVOKABLE void activateRow(const QVariantMap &row) { emit commandRequested(QStringLiteral("activateRow"), row); }
    // My Albums view: { filter: text, favorites: bool, focus: [{column, id, text, exclude}],
    // modes: {column: "all"|"any"} } -> reruns the albums query. The sort is sorts.albums.
    Q_PROPERTY(QVariantMap albumsView READ albumsView NOTIFY albumsViewChanged)
    QVariantMap albumsView() const { return m_albumsView; }
    Q_INVOKABLE void setAlbumsView(const QVariantMap &v)
    {
        m_albumsView = v;
        emit albumsViewChanged();
        emit commandRequested(QStringLiteral("albumsView"), v);
    }
    // Roon's SORT BY menus, one per page (albums, artists, composers, playlists, genres, tags,
    // tracks, works): sorts[page] = {key, asc, seed}. Remembered in ui/sort/<page>.
    Q_PROPERTY(QVariantMap sorts READ sorts NOTIFY sortsChanged)
    QVariantMap sorts() const { return m_sorts; }
    QVariantMap sortFor(const QString &page) const { return m_sorts.value(page).toMap(); }
    // Roon's options for a page, in its menu order: [{key, text, button, asc, dir}] (dir false = no direction, Random).
    Q_INVOKABLE QVariantList sortOptions(const QString &page) const;
    // Picking an option: a new one starts in its own direction, the selected one flips; Random reshuffles.
    Q_INVOKABLE void chooseSort(const QString &page, const QString &key);
    // My Albums Focus panel: the columns of Library::GetAlbumQueryInfo for the current view,
    // [{id, title, multi, values [{id, text, count, selected}]}]; focusMore = one column's full list.
    Q_PROPERTY(QVariantList focusColumns READ focusColumns NOTIFY focusChanged)
    QVariantList focusColumns() const { return m_focusColumns; }
    void setFocusColumns(const QVariantList &c) { m_focusColumns = c; emit focusChanged(); }
    Q_PROPERTY(QVariantMap focusMore READ focusMore NOTIFY focusMoreChanged)
    QVariantMap focusMore() const { return m_focusMore; }
    void setFocusMore(const QVariantMap &m) { m_focusMore = m; emit focusMoreChanged(); }
    // Keep the panel's numbers current only while it's open. watchFocus is My Albums; watchFocusFor(page, on) opens the
    // panel of another browser (page: albums | tracks | artists | composers | works) and focusPage says which page
    // focusColumns / focusMore belong to (one panel is watched at a time).
    Q_INVOKABLE void watchFocus(bool on) { emit commandRequested(QStringLiteral("watchFocus"), {{QStringLiteral("on"), on}}); }
    Q_INVOKABLE void watchFocusFor(const QString &page, bool on)
    {
        emit commandRequested(QStringLiteral("watchFocus"), {{QStringLiteral("on"), on}, {QStringLiteral("page"), page}});
    }
    Q_PROPERTY(QString focusPage READ focusPage NOTIFY focusChanged)
    QString focusPage() const { return m_focusPage; }
    void setFocusPage(const QString &p) { if (p != m_focusPage) { m_focusPage = p; emit focusChanged(); } }
    // View more: column id + text filter -> focusMore {column, rows [{id, text, count}]}.
    Q_INVOKABLE void loadFocusMore(const QString &column, const QString &filter)
    {
        emit commandRequested(QStringLiteral("focusMore"), {{QStringLiteral("column"), column}, {QStringLiteral("filter"), filter}});
    }
    // Create Smart Playlist from the current Focus (Playlists::CreatePlaylistFromParameters); page "tracks" makes a track
    // smart playlist from the Tracks view (filter, heart and Focus), the default is My Albums.
    Q_INVOKABLE void createSmartPlaylist(const QString &name, const QString &page = QStringLiteral("albums"))
    {
        emit commandRequested(QStringLiteral("createSmartPlaylist"), {{QStringLiteral("name"), name}, {QStringLiteral("page"), page}});
    }
    // Play every album the view shows (Transport::PlayAlbumQuery).
    Q_INVOKABLE void playAlbumsView(const QString &how) { emit commandRequested(QStringLiteral("playAlbumsView"), {{QStringLiteral("how"), how}}); }
    // The other library browsers, one view per page: browserViews[page] = { filter: text, favorites: bool (the heart),
    // focus: [{column, id, text, exclude, min, max}], modes: {column: "all"|"any"}, columns: {column: text} } for page
    // tracks | artists | composers | works | history | genres. setBrowserView reruns that page's query with it (genres and
    // history take only `filter`; `columns` are the per-column search boxes of the Tracks and Compositions tables).
    // The sort stays sorts[page]. Works are the Compositions page.
    Q_PROPERTY(QVariantMap browserViews READ browserViews NOTIFY browserViewsChanged)
    QVariantMap browserViews() const { return m_browserViews; }
    QVariantMap browserView(const QString &page) const { return m_browserViews.value(page).toMap(); }
    Q_INVOKABLE void setBrowserView(const QString &page, const QVariantMap &v)
    {
        m_browserViews.insert(page, v);
        emit browserViewsChanged();
        emit commandRequested(QStringLiteral("browserView"), {{QStringLiteral("page"), page}, {QStringLiteral("view"), v}});
    }
    // "Play everything in view" on Tracks, Artists, Composers, Compositions: how = now | shuffle | next | queue | radio.
    Q_INVOKABLE void playBrowserView(const QString &page, const QString &how)
    {
        emit commandRequested(QStringLiteral("playBrowserView"), {{QStringLiteral("page"), page}, {QStringLiteral("how"), how}});
    }
    // Playlists: open one (fills list("playlist") and playlistInfo), play it (from an item).
    Q_PROPERTY(QVariantMap playlistInfo READ playlistInfo NOTIFY playlistInfoChanged)
    QVariantMap playlistInfo() const { return m_playlistInfo; }
    void setPlaylistInfo(const QVariantMap &m) { m_playlistInfo = m; emit playlistInfoChanged(); }
    Q_INVOKABLE void openPlaylist(const QString &oid) { emit commandRequested(QStringLiteral("openPlaylist"), {{QStringLiteral("oid"), oid}}); }
    // playlistOid: which playlist (a row's ⋯ menu); empty = the open one.
    Q_INVOKABLE void playPlaylist(const QString &how, const QString &fromItem = {}, const QString &playlistOid = {})
    {
        emit commandRequested(QStringLiteral("playPlaylist"),
                              {{QStringLiteral("how"), how}, {QStringLiteral("from"), fromItem}, {QStringLiteral("playlist"), playlistOid}});
    }
    // Folders (My Library > Folders): list("folderRoots") / list("folderFavorites") after
    // loadList("folders") (foldersStatus: "loading", "ready" or what went wrong);
    // openFolder(location hex, relative path) fills library("folderItems") and folderInfo
    // {location, path, title, crumbs [{name, path}], subtitle, image, favorite, loading, error};
    // playFolder plays it recursively, favoriteFolder sets its heart.
    Q_PROPERTY(QVariantMap folderInfo READ folderInfo NOTIFY folderInfoChanged)
    QVariantMap folderInfo() const { return m_folderInfo; }
    void setFolderInfo(const QVariantMap &m) { m_folderInfo = m; emit folderInfoChanged(); }
    Q_PROPERTY(QString foldersStatus READ foldersStatus NOTIFY foldersStatusChanged)
    QString foldersStatus() const { return m_foldersStatus; }
    void setFoldersStatus(const QString &s) { m_foldersStatus = s; emit foldersStatusChanged(); }
    Q_INVOKABLE void openFolder(const QString &location, const QString &path, const QString &filter = {});
    Q_INVOKABLE void playFolder(const QString &how);
    Q_INVOKABLE void favoriteFolder(bool on);
    // Roon's folder table (folderbrowser.broo): visible columns (FolderItemOrdering names:
    // TrackNumber, Name, TrackLength, AlbumPerformedBy, TrackMainPerformer, TrackComposer,
    // AlbumTitle, Format, Date, DateAdded, DateModified, Size, PlayCount, LastPlayed), the sort
    // column (FolderItemOrdering value) and OrderingDirection (0 the column's own, 1 up, 2 down).
    // Kept in QSettings ui/folderColumns, ui/folderSort, ui/folderDirection.
    Q_PROPERTY(QVariantMap folderView READ folderView NOTIFY folderViewChanged)
    QVariantMap folderView() const;
    Q_INVOKABLE void setFolderView(const QVariantMap &v);
    // Home, as Roon builds it (sections verified against the Core and the real app):
    // { greeting, stats {artists, albums, tracks, composers}, recentPlayed, recentAdded,
    //   dailyPicks [{date, reason, seed {title, image, kind}, albums}], newAlbums, newSingles,
    //   mixes, roonPlaylists, listening {total, weeks [{minutes, days [minutes]}]},
    //   stats7 {genres, artists, albums}, stations, recentArtists, featured [...] }
    Q_PROPERTY(QVariantMap home READ home NOTIFY homeChanged)
    QVariantMap home() const { return m_home; }
    void setHome(const QVariantMap &h) { m_home = h; emit homeChanged(); }
    Q_INVOKABLE void loadHome() { emit commandRequested(QStringLiteral("loadHome"), {}); }
    // Home "What you've been listening to" period, as Library::GetProfileStats takes it:
    // week | month | year | alltime (Roon: Last week / Last month / Last year / All time).
    Q_INVOKABLE QString homeStatsPeriod() const;
    Q_INVOKABLE void setHomeStatsPeriod(const QString &period);
    // Home's play buttons: a Daily Mix, Roon/TIDAL playlist, a featured card's tracks.
    // how: "now" (default), "shuffle", "next", "queue" (PlayParameters).
    Q_INVOKABLE void playHome(const QString &kind, const QString &oid, const QString &how = QStringLiteral("now"))
    {
        emit commandRequested(QStringLiteral("playHome"), {{QStringLiteral("kind"), kind}, {QStringLiteral("oid"), oid}, {QStringLiteral("how"), how}});
    }
    // The genre page (Library::GetGenre + the genre OneBoxes): { name, description, image (16:7),
    // albumCount, artistCount, parent, subgenres [{name, image, albums}],
    // newReleases, recommended, recommendedArtists }. openGenre fills it; the page asks on show.
    Q_PROPERTY(QVariantMap genre READ genre NOTIFY genreChanged)
    QVariantMap genre() const { return m_genre; }
    void setGenre(const QVariantMap &g) { m_genre = g; emit genreChanged(); }
    Q_INVOKABLE void openGenre(const QString &name) { emit commandRequested(QStringLiteral("openGenre"), {{QStringLiteral("name"), name}}); }
    // The genre's MORE grids: library("genreAlbums") / library("genreArtists") for that genre.
    Q_INVOKABLE void loadGenreAlbums(const QString &name) { emit commandRequested(QStringLiteral("genreAlbums"), {{QStringLiteral("name"), name}}); }
    Q_INVOKABLE void loadGenreArtists(const QString &name) { emit commandRequested(QStringLiteral("genreArtists"), {{QStringLiteral("name"), name}}); }
    // how: "now" | "shuffle" | "radio" (Roon's play_genres: PlaySwim seeded with the genre).
    Q_INVOKABLE void playGenre(const QString &name, const QString &how)
    {
        emit commandRequested(QStringLiteral("playGenre"), {{QStringLiteral("name"), name}, {QStringLiteral("how"), how}});
    }
    // The genre page's Subgenres sort (Roon's genre_browser.sort: "Number of albums" | "Genre name",
    // with a direction; genrebrowser_order / genrebrowser_direction), remembered:
    // { order: "albums" | "name", ascending }. Default: number of albums, most first.
    Q_PROPERTY(QVariantMap subgenreOrder READ subgenreOrder NOTIFY prefsChanged)
    QVariantMap subgenreOrder() const;
    Q_INVOKABLE void setSubgenreOrder(const QString &order, bool ascending);
    // Roon's Genres editor (genre ⋯ > Edit...): { name, loading, failed, parentMeta, parentCustom,
    // parentEdit (name), descriptionMeta, descriptionCustom, descriptionEdit, choices [{name, oid}] }.
    // saveGenreEdit takes { parentCustom, parentOid ("" = none), descriptionCustom, description }.
    Q_PROPERTY(QVariantMap genreEdit READ genreEdit NOTIFY genreEditChanged)
    QVariantMap genreEdit() const { return m_genreEdit; }
    void setGenreEdit(const QVariantMap &e) { m_genreEdit = e; emit genreEditChanged(); }
    Q_INVOKABLE void loadGenreEdit(const QString &name) { emit commandRequested(QStringLiteral("loadGenreEdit"), {{QStringLiteral("name"), name}}); }
    Q_INVOKABLE void saveGenreEdit(const QVariantMap &edit) { emit commandRequested(QStringLiteral("saveGenreEdit"), edit); }
    // My Library > Composers: classical composers only (Roon's default, ui.composer_browser.only_classical)
    // or all of them; remembered. composerCounts: { classical, all } from the Library service.
    Q_PROPERTY(bool composersClassicalOnly READ composersClassicalOnly WRITE setComposersClassicalOnly NOTIFY prefsChanged)
    bool composersClassicalOnly() const { return boolSetting("composersClassicalOnly", QStringLiteral("ui/composersClassicalOnly"), true); }
    void setComposersClassicalOnly(bool on);
    Q_PROPERTY(QVariantMap composerCounts READ composerCounts NOTIFY composerCountsChanged)
    QVariantMap composerCounts() const { return m_composerCounts; }
    void setComposerCounts(const QVariantMap &c) { if (c != m_composerCounts) { m_composerCounts = c; emit composerCountsChanged(); } }
    void setArtBase(const QString &base);
    // Cover URL on the Core's HTTP port; size 0 = original.
    // aspect: Roon's scale spec prefix ("1by1", "16by7"). The Core 404s a bare size for performer
    // photos (nrcaaaaa.300.jpg) but serves nrcaaaaa.1by1_300.jpg, which is what Roon itself requests.
    // The post page of "mastodon" / "bluesky" with `text` filled in (base/ShareTargets.h).
    Q_INVOKABLE QUrl shareComposeUrl(const QString &service, const QString &text) const
    {
        return QUrl(QString::fromStdString(share::composeUrl(service.toStdString(), text.toStdString())), QUrl::StrictMode);
    }
    Q_INVOKABLE QUrl artUrl(const QString &key, int size = 0, const QString &aspect = QStringLiteral("1by1")) const;

    // Transport on the current zone.
    Q_INVOKABLE void playPause();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(int seconds);
    Q_INVOKABLE void seekMs(qint64 ms);
    Q_INVOKABLE void setVolume(const QString &outputId, int value);
    Q_INVOKABLE void toggleMute(const QString &outputId);
    Q_INVOKABLE void setLoop(const QString &mode);   // "disabled", "loop", "loop_one"
    Q_INVOKABLE void setShuffle(bool on);
    Q_INVOKABLE void setRadio(bool on);
    // The current zone's queue and playback move to another zone (Roon's Transfer).
    Q_INVOKABLE void transferZone(const QString &toZoneId) { emit commandRequested(QStringLiteral("transfer"), {{QStringLiteral("to"), toZoneId}}); }
    // Group outputs into one zone / split the current zone back up.
    Q_INVOKABLE void groupOutputs(const QStringList &outputIds) { emit commandRequested(QStringLiteral("group"), {{QStringLiteral("outputs"), outputIds}}); }
    Q_INVOKABLE void ungroupCurrent() { emit commandRequested(QStringLiteral("ungroup"), {}); }
    // Zone settings (Roon's dialog): { name, crossfade (s), leveling 0 off/1 track/2 album/3 auto,
    // sleep {on, minutes, expires} }; set with zoneSetting(key, value).
    Q_PROPERTY(QVariantMap zoneSettings READ zoneSettings NOTIFY zoneSettingsChanged)
    QVariantMap zoneSettings() const { return m_zoneSettings; }
    Q_INVOKABLE void setZoneSettings(const QVariantMap &m)
    {
        if (m == m_zoneSettings)
            return;
        m_zoneSettings = m;
        emit zoneSettingsChanged();
    }
    Q_INVOKABLE void zoneSetting(const QString &key, const QVariant &value);

    Q_INVOKABLE void openAlbum(const QString &key, const QString &performer = QString());   // performer: a row's openFrom
    // Search (Library::UnifiedSearch), laid out like Roon's results page:
    // { terms, state: "searching"|"done"|"timeout"|"error", top, libTop, artists, albums, tracks,
    //   composers, works, playlists, tags, genres, stations }. Items: { kind, key, oid, title,
    //   subtitle, image, lib (in the library), sources ["library","tidal"...], libRow (the library
    //   copy when the preferred one is streaming) }. Library-only filters on lib, like Roon (client-side).
    Q_INVOKABLE void search(const QString &terms);
    Q_PROPERTY(QVariantMap searchView READ searchView NOTIFY searchViewChanged)
    QVariantMap searchView() const { return m_searchView; }
    void setSearchView(const QVariantMap &v)
    {
        if (v == m_searchView)
            return;
        m_searchView = v;
        emit searchViewChanged();
    }
    // Roon's RECENT searches, kept by the Core per profile (Library::GetRecents "searches"):
    // [{ id (RecentId, a string: it is a 64-bit value), kind: "query"|"album"|"artist"|"track"|"work"
    //   |"playlist"|"tag"|"station", title, subtitle, label, image, key, oid }].
    Q_PROPERTY(QVariantList recentSearches READ recentSearches NOTIFY recentSearchesChanged)
    QVariantList recentSearches() const { return m_recentSearches; }
    void setRecentSearches(const QVariantList &v)
    {
        if (v == m_recentSearches)
            return;
        m_recentSearches = v;
        emit recentSearchesChanged();
    }
    Q_INVOKABLE void loadRecentSearches();
    // Library::AddRecentSearch: a submitted query ({kind: "query", title}) or an opened result ({kind, oid}).
    Q_INVOKABLE void addRecentSearch(const QVariantMap &item);
    // Library::RemoveRecent for one entry / every entry shown.
    Q_INVOKABLE void removeRecentSearch(const QString &id);
    Q_INVOKABLE void clearRecentSearches();
    Q_INVOKABLE void playAlbum(const QString &key, const QString &how);   // "now", "next", "queue", "radio"
    Q_INVOKABLE void playQueueFrom(const QString &queueItemId);
    // Roon's "Clear upcoming" (after the current item) / "Clear all"; remove one item.
    Q_INVOKABLE void clearQueue(bool everything) { emit commandRequested(QStringLiteral("clearQueue"), {{QStringLiteral("all"), everything}}); }
    Q_INVOKABLE void removeQueueItem(const QString &id);
    // Album page track rows: play this track and the rest of the album after it ("from") or
    // only this one ("now", "next", "queue").
    Q_INVOKABLE void playAlbumTrack(int index, const QString &how)
    {
        emit commandRequested(QStringLiteral("playAlbumTrack"), {{QStringLiteral("index"), index}, {QStringLiteral("how"), how}});
    }
    Q_INVOKABLE void playAlbumDisc(int disc, const QString &how = QStringLiteral("now"))
    {
        emit commandRequested(QStringLiteral("playAlbumDisc"), {{QStringLiteral("disc"), disc}, {QStringLiteral("how"), how}});
    }
    // Something went wrong the user should hear about (snackbar).
    void notify(const QString &text) { emit message(text); }

    // Mock source.
    void loadMock();
    void mockZoneField(const QString &field, const QVariant &value);

    // Sources write through these.
    void setConnection(const QString &coreName, const QString &publicLink, const QString &internalLink);
    void setPublicLink(const QString &state) { m_publicLink = state; emit connectionChanged(); }
    void setInternalLink(const QString &state) { m_internalLink = state; emit connectionChanged(); }
    void setCoreName(const QString &name) { m_coreName = name; emit connectionChanged(); }
    void setZones(const QVariantList &zones);
    void setAlbum(const QVariantMap &album);
    // The live source swaps in paged models.
    void setAlbumsModel(ListModelBase *m) { m_albumsModel = m; emit modelsChanged(); }
    void setArtistsModel(ListModelBase *m) { m_artistsModel = m; emit modelsChanged(); }
    void setQueueModel(ListModelBase *m) { m_queueModel = m; emit modelsChanged(); }
    void setRecentModel(ListModelBase *m) { m_recentModel = m; emit modelsChanged(); }
    void setDailyPicksModel(ListModelBase *m) { m_dailyPicksModel = m; emit modelsChanged(); }
    void setPlaylistsModel(ListModelBase *m) { m_playlistsModel = m; emit modelsChanged(); }
    void setRailPlaylistsModel(ListModelBase *m) { m_railPlaylistsModel = m; emit modelsChanged(); }
    // Library browsers by name ("composers", "tracks", "works", ...); an empty model until a source sets one.
    Q_INVOKABLE loom::ListModelBase *library(const QString &name) const { return m_libraryModels.value(name, const_cast<RowModel *>(&m_emptyRows)); }
    void setLibraryModel(const QString &name, ListModelBase *m) { m_libraryModels.insert(name, m); emit modelsChanged(); }
    QHash<QString, ListModelBase *> allModels() const;
    ListModelBase *modelById(const QString &id) const;
    RowModel *rowAlbums() { return &m_albums; }
    RowModel *rowQueue() { return &m_queue; }
    RowModel *rowPlaylists() { return &m_playlists; }
    RowModel *rowRecent() { return &m_recent; }
    RowModel *rowDailyPicks() { return &m_dailyPicks; }
    RowModel *rowRailPlaylists() { return &m_railPlaylists; }
    bool isMock() const { return m_mock; }
    void setRemoteMode(bool on) { m_remoteMode = on; }
    bool isRemoteMode() const { return m_remoteMode; }
    // Apply serialized property map from loomd without re-emitting setProp requests.
    void applyRemoteProperty(const QString &name, const QVariant &value);
    QVariantMap exportProperties() const;
    // The UI settings kept in QSettings, by property name. loomd exports them as props and takes
    // them back through the `setSetting` call (applySetting: whitelist + typed conversion; the
    // setters below persist and notify as always). A remote-mode client keeps loomd's values in
    // m_remoteSettings and forwards its setters as `setSetting`, so every frontend sees one state.
    static const QStringList &settingKeys();
    QVariantMap exportSettings() const;
    bool applySetting(const QString &key, const QVariant &value);
    // RemoteSource: the socket to loomd is up (settings go through it) or down (QSettings, as before).
    void setRemoteLive(bool on) { m_remoteLive = on; }
    // Roon's sort menus of every page, { page: [{key, text, button, asc, dir}] } (static).
    static QVariantMap sortOptionsAll();
    // Explicit playlist sort, where: "page" | "rail" (sortPlaylists flips the direction on the same key).
    void setPlaylistSortOrder(const QString &where, const QString &key, bool ascending);
    // Empties the sheet; in remote mode setTrackSheet({}) also tells loomd, so reopening the same sheet re-fires.
    Q_INVOKABLE void clearTrackSheet() { setTrackSheet({}); }

signals:
    void modelCreated(const QString &id, ListModelBase *model);
    void connectionChanged();
    void zonesChanged();
    void currentZoneChanged();
    void nowPlayingChanged();
    void albumChanged();
    void artistChanged();
    void workChanged();
    void genreChanged();
    void genreEditChanged();
    void composerCountsChanged();
    void trackMenuChanged();
    void tagsChanged();
    void tagsViewChanged();
    void tagInfoChanged();
    void albumsViewChanged();
    void browserViewsChanged();
    void sortsChanged();
    void focusChanged();
    void focusMoreChanged();
    void playlistInfoChanged();
    void playlistsChanged();
    void deletePreviewChanged();
    void deleteResultChanged();
    void folderResolved(const QString &location, const QString &path);
    // A playlist went away (deleted): pages showing it leave.
    void playlistDeleted(const QString &oid);
    void folderInfoChanged();
    void foldersStatusChanged();
    void folderViewChanged();
    void homeChanged();
    void searchViewChanged();
    void recentSearchesChanged();
    void zoneSettingsChanged();
    void corePrefsChanged();
    void listenLaterPrefsChanged();
    void displaysChanged();
    void zoneDspChanged();
    void signalPathChanged();
    void updatesChanged();
    void storageChanged();
    void storageBrowseChanged();
    void editInfoChanged();
    void serverSettingsChanged();
    void backupsChanged();
    void libraryMaintenanceChanged();
    void serviceLoginsChanged();
    void zoneSetupChanged();
    void searchSuggestChanged();
    void waveformChanged();
    void artistExtrasChanged();
    void alertsChanged();
    void discoverChanged();
    void homeStatsMoreChanged();
    void exportInfoChanged();
    void shareLinkChanged();
    void albumImagesChanged();
    void coreVersionMismatchChanged();
    void roonOsChanged();
    void roonBridgesChanged();
    void importStatusChanged();
    void exportRunChanged();
    void exportsChanged();
    void playlistsErrorChanged();
    void artistLibrarySortChanged();
    void daemonOutdatedChanged();
    void arcModeChanged();
    void featuresChanged();
    void wrongDaemonChanged();
    void arcChanged();
    void requestMade(int id, const QString &method, const QVariantMap &args);
    void replied(int id, bool ok, const QVariant &value);
    void callResultChanged();
    void bookmarkOpenChanged();
    void queuePartsChanged();
    void selectionBarChanged();
    void playActionsChanged();
    void radioPopupsChanged();
    void zoneOpChanged();
    void playFeedbackChanged();
    void radioRecommendationChanged();
    void nowPlayingBioChanged();
    void essentialsDeckChanged();
    void dropsCreateChanged();
    void lyricsCreditChanged();
    void mergeInfoChanged();
    void editPickerChanged();
    void libraryMappingsChanged();
    void identifyChanged();
    void albumizerChanged();
    void modelStatusChanged();
    void radioCategoryChanged();
    void radioStationChanged();
    void bookmarksChanged();
    void coreMessagesChanged();
    void libraryStatusChanged();
    void loomReleaseChanged();
    void onboardingChanged();
    void signInChanged();
    void yearOnRecordChanged();
    void coreFeaturesChanged();
    void continueListeningChanged();
    void yearOnRecordSoundChanged();
    void importLocationsChanged();
    void shareLinkOpenChanged();
    void shareCardChanged();
    void spreadsheetExportChanged();
    void shareSupportChanged();
    void liveRadioChanged();
    void radioInfoChanged();
    void queueInfoChanged();
    void dspUploadResultChanged();
    void dspHeadphoneDbChanged();
    void raatEndpointChanged();
    void mprisStatusChanged();
    void audioDevicesChanged();
    void extensionsChanged();
    void nowPlayingInfoChanged();
    void nowPlayingArtistChanged();
    void trackSheetChanged();
    void selfExtensionIdChanged();
    void modelsChanged();
    void artBaseChanged();
    void servicesChanged();
    void positionChanged();
    void playbackUpdated(double seconds, bool playing, bool exactTick);
    void lyricsDataChanged(const QString &lrc, const QString &plain, const QString &source);
    void coresChanged();
    void profilesChanged();
    void prefsChanged();
    void message(const QString &text);
    void commandRequested(const QString &command, const QVariantMap &args);
    void remotePropertyRequested(const QString &name, const QVariant &value);

private:
    QString m_coreName;
    QString m_publicLink = QStringLiteral("searching");
    QString m_internalLink = QStringLiteral("searching");
    QVariantList m_zones;
    QString m_currentZoneId;
    QString m_chosenZoneId;   // the user's pick; m_currentZoneId may stand in while it is gone
    RowModel m_queue;
    ListModelBase *m_queueModel = &m_queue;
    RowModel m_albums;
    ListModelBase *m_albumsModel = &m_albums;
    RowModel m_artists;
    ListModelBase *m_artistsModel = &m_artists;
    QHash<QString, ListModelBase *> m_libraryModels;
    RowModel m_emptyRows{QStringList{QStringLiteral("key")}, this};   // parented: QML must not take (and GC) it
    RowModel m_recent;
    ListModelBase *m_recentModel = &m_recent;
    RowModel m_dailyPicks;
    ListModelBase *m_dailyPicksModel = &m_dailyPicks;
    QVariantMap playlistSort(const QString &where) const;
    void republishPlaylists();
    QVariantList m_playlistRows;
    QVariantList m_playlistFolders;
    QString m_playlistFolderId;
    QVariantMap m_playlistImprover;
    QVariantMap m_deletePreview;
    QVariantMap m_deleteResult;
    QString m_playlistsFilter;
    int m_mockPlaylistOid = 1000;
    RowModel m_playlists;
    ListModelBase *m_playlistsModel = &m_playlists;
    RowModel m_railPlaylists;
    ListModelBase *m_railPlaylistsModel = &m_railPlaylists;
    QVariantMap m_album;
    QVariantMap m_artist;
    QVariantMap m_work;
    QVariantMap m_genre;
    QVariantMap m_genreEdit;
    QVariantMap m_composerCounts;
    QVariantMap m_trackMenu;
    QVariantList m_tags;
    QVariantMap m_tagInfo;
    // Mock tags: [{ id, name, smart, shared, created, modified, items [rows] }].
    QVariantList m_mockTags;
    void mockTagList();
    QString m_tagsProfile, m_tagsFilter;   // per session, like Roon's browser focus
    bool m_tagsReady = false;
public:
    // A Tags page row: { key (TagId hex), kind "tag", title, subtitle (Smart tag · Shared), trailing (N items) }.
    static QVariantMap tagListRow(const QString &id, const QString &name, bool smart, bool shared, int count);
private:
    QVariantMap m_playlistInfo;
    QVariantMap m_folderInfo;
    QString m_foldersStatus;
    // Mock: a made-up storage tree; the shown folder's rows.
    void mockFolderToplevel();
    QVariantList mockFolderChildren(const QString &path) const;
    void mockShowFolder();
    QSet<QString> m_mockFavoriteFolders;
    RowModel *m_mockFolderItems = nullptr;
    QVariantMap m_home;
    QVariantMap m_searchView;
    QVariantList m_recentSearches;
    QVariantMap m_zoneSettings;
    QVariantMap m_corePrefs;
    QVariantMap m_listenLaterPrefs{{QStringLiteral("loaded"), false}, {QStringLiteral("duration"), 1800}, {QStringLiteral("percent"), 0.25}};
    QVariantList m_displays;
    QVariantMap m_zoneDsp;
    QVariantMap m_signalPath;
    QVariantMap m_updates;
    QVariantMap m_storage;
    QVariantMap m_storageBrowse;
    QVariantMap m_editInfo;
    QVariantMap m_serverSettings;
    QVariantMap m_backups;
    QVariantMap m_libraryMaintenance;
    QVariantList m_serviceLogins;
    QVariantMap m_zoneSetup;
    QVariantMap m_searchSuggest;
    QVariantMap m_waveform;
    QVariantMap m_artistExtras;
    QVariantMap m_alerts;
    QVariantMap m_discover;
    QVariantMap m_homeStatsMore;
    QVariantMap m_exportInfo;
    QVariantMap m_shareLink;
    QVariantMap m_albumImages;
    QVariantMap m_coreVersionMismatch;
    QVariantMap m_roonOs;
    QVariantMap m_roonBridges;
    QVariantMap m_importStatus;
    QVariantMap m_exportRun;
    QVariantMap m_exports;
    QString m_playlistsError;
    QVariantMap m_artistLibrarySort;
    QVariantMap m_daemonOutdated;
    bool m_arcMode = false;
    QVariantMap m_features;
    QString m_wrongDaemon;
    QVariantMap m_arc;
    RowModel *m_arcDownloads = nullptr;
    int m_lastRequest = 0;
    QVariantMap m_callResult;
    QVariantMap m_bookmarkOpen;
    QVariantMap m_queueParts;
    QVariantMap m_selectionBar;
    QVariantMap m_playActions;
    QVariantMap m_radioPopups;
    QVariantMap m_zoneOp;
    QVariantMap m_playFeedback;
    QVariantMap m_radioRecommendation;
    QVariantMap m_nowPlayingBio;
    QVariantMap m_essentialsDeck;
    QVariantMap m_dropsCreate;
    QVariantMap m_lyricsCredit;
    QVariantMap m_mergeInfo;
    QVariantMap m_editPicker;
    QVariantMap m_libraryMappings;
    QVariantMap m_identify;
    QVariantMap m_albumizer;
    QVariantMap m_modelStatus;
    QVariantMap m_radioCategory;
    QVariantMap m_radioStation;
    QVariantMap m_bookmarks;
    QVariantMap m_coreMessages;
    QVariantMap m_libraryStatus;
    QVariantMap m_loomRelease;
    QVariantMap m_onboarding;
    QVariantMap m_signIn;
    QVariantMap m_yearOnRecord;
    QVariantMap m_coreFeatures;
    QVariantMap m_continueListening;
    QVariantMap m_yearOnRecordSound;
    QVariantMap m_importLocations;
    QVariantMap m_shareLinkOpen;
    QVariantMap m_shareCard;
    QVariantMap m_spreadsheetExport;
    QVariantMap m_shareSupport;
    QVariantMap m_liveRadio;
    QVariantMap m_radioInfo;
    QVariantMap m_queueInfo;
    QVariantMap m_dspUploadResult;
    QVariantMap m_dspHeadphoneDb;
    QVariantMap m_raatEndpoint;
    QVariantMap m_mprisStatus;
    QVariantList m_audioDevices;
    QVariantList m_extensions;
    QVariantList m_extensionAuthorizations;
    QVariantMap m_albumsView;
    QVariantMap m_browserViews;
    QString m_focusPage = QStringLiteral("albums");
    QVariantMap m_sorts;
    void loadSorts();
    QVariantList m_focusColumns;
    QVariantMap m_focusMore;
    QVariantMap m_nowPlayingInfo;
    QVariantMap m_nowPlayingArtist;
    QVariantMap m_trackSheet;
    QString m_artBase;
    QVariantList m_services;
    Lyrics m_lyrics;
    QVariantList m_cores;
    QString m_coreId, m_coreVersion;
    QVariantList m_profiles;
    QString m_profileId;
    QString m_selfExtensionId = QStringLiteral("codes.noa.loom");
    bool m_dmsLyricsAvailable = false;
    QStringList m_dmsLyricsProviders;
    std::function<void(const LyricsQuery &, std::function<void(const QJsonObject &)>)> m_lyricsProvider;
    QString m_lastLyricsLrc, m_lastLyricsPlain, m_lastLyricsSource;
    int m_lyricsSeq = 0;
    double m_posAnchor = 0;
    bool m_posPlaying = false;
    QElapsedTimer m_posClock;
    QTimer m_posTick;
    QHash<QString, RowModel *> m_shelves;
    QSet<QString> m_staleShelves;
    QHash<QString, RowModel *> m_lists;
    bool m_mock = false;
    bool m_remoteMode = false;
    bool m_applyingRemote = false;
    bool m_remoteLive = false;
    QVariantMap m_remoteSettings;
    // loomd's value of a setting prop while it is the source of truth (invalid otherwise).
    QVariant remoteSetting(const char *name) const
    {
        if (!m_remoteMode || !m_remoteLive)
            return {};
        return m_remoteSettings.value(QLatin1String(name));
    }
    bool boolSetting(const char *name, const QString &qkey, bool def) const
    {
        const QVariant r = remoteSetting(name);
        return r.isValid() ? r.toBool() : QSettings().value(qkey, def).toBool();
    }
    // Remote mode: send `setSetting` instead of writing; true when it went out.
    // optimistic: what the local cache holds meanwhile when it differs from the sent value (a patch).
    bool forwardSetting(const QString &name, const QVariant &value, const QVariant &optimistic = {});
    void storeSetting(const char *name, const QString &qkey, bool on)
    {
        if (forwardSetting(QLatin1String(name), on))
            return;
        QSettings().setValue(qkey, on);
        emit prefsChanged();
    }
    void cacheRemoteSetting(const QString &name, const QVariant &value);
};

} // namespace loom
