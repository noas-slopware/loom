// Serialization and model-registry helpers on RoonController for loomd <-> RemoteSource IPC.
#include "RoonController.h"

#include "base/Backend.h"

namespace loom {

QHash<QString, ListModelBase *> RoonController::allModels() const
{
    QHash<QString, ListModelBase *> out;
    out.insert(QStringLiteral("queue"), m_queueModel);
    out.insert(QStringLiteral("albums"), m_albumsModel);
    out.insert(QStringLiteral("artists"), m_artistsModel);
    out.insert(QStringLiteral("recent"), m_recentModel);
    out.insert(QStringLiteral("dailyPicks"), m_dailyPicksModel);
    out.insert(QStringLiteral("playlists"), m_playlistsModel);
    out.insert(QStringLiteral("railPlaylists"), m_railPlaylistsModel);
    for (auto it = m_libraryModels.cbegin(); it != m_libraryModels.cend(); ++it)
        out.insert(QStringLiteral("library:") + it.key(), it.value());
    for (auto it = m_lists.cbegin(); it != m_lists.cend(); ++it)
        out.insert(QStringLiteral("list:") + it.key(), it.value());
    for (auto it = m_shelves.cbegin(); it != m_shelves.cend(); ++it)
        out.insert(QStringLiteral("shelf:") + it.key(), it.value());
    return out;
}

ListModelBase *RoonController::modelById(const QString &id) const
{
    if (id == QLatin1String("queue")) return m_queueModel;
    if (id == QLatin1String("albums")) return m_albumsModel;
    if (id == QLatin1String("artists")) return m_artistsModel;
    if (id == QLatin1String("recent")) return m_recentModel;
    if (id == QLatin1String("dailyPicks")) return m_dailyPicksModel;
    if (id == QLatin1String("playlists")) return m_playlistsModel;
    if (id == QLatin1String("railPlaylists")) return m_railPlaylistsModel;
    if (id.startsWith(QLatin1String("library:")))
        return m_libraryModels.value(id.mid(8), nullptr);
    if (id.startsWith(QLatin1String("list:")))
        return m_lists.value(id.mid(5), nullptr);
    if (id.startsWith(QLatin1String("shelf:")))
        return m_shelves.value(id.mid(6), nullptr);
    return nullptr;
}

const QStringList &RoonController::settingKeys()
{
    static const QStringList keys{
        QStringLiteral("prefs"), QStringLiteral("lyricsFromDms"), QStringLiteral("lyricsRoonFallback"),
        QStringLiteral("playlistsInRail"), QStringLiteral("railStartsExpanded"), QStringLiteral("nowPlayingLyrics"),
        QStringLiteral("nowPlayingPages"), QStringLiteral("nowPlayingFormat"), QStringLiteral("composerCredits"),
        QStringLiteral("showTrackNumbers"), QStringLiteral("showPlaylistLinks"), QStringLiteral("showTagLinks"),
        QStringLiteral("nameLanguages"), QStringLiteral("editorialList"), QStringLiteral("autoApproveExtensions"),
        QStringLiteral("manualCoreHost"), QStringLiteral("listenLaterOnHome"), QStringLiteral("composersClassicalOnly"),
        QStringLiteral("subgenreOrder"), QStringLiteral("folderView"), QStringLiteral("homeStatsPeriod"),
        QStringLiteral("playlistsSort"), QStringLiteral("railPlaylistsSort"),
    };
    return keys;
}

QVariantMap RoonController::exportSettings() const
{
    return {
        {QStringLiteral("prefs"), prefs()},
        {QStringLiteral("lyricsFromDms"), lyricsFromDms()},
        {QStringLiteral("lyricsRoonFallback"), lyricsRoonFallback()},
        {QStringLiteral("playlistsInRail"), playlistsInRail()},
        {QStringLiteral("railStartsExpanded"), railStartsExpanded()},
        {QStringLiteral("nowPlayingLyrics"), nowPlayingLyrics()},
        {QStringLiteral("nowPlayingPages"), nowPlayingPages()},
        {QStringLiteral("nowPlayingFormat"), nowPlayingFormat()},
        {QStringLiteral("composerCredits"), composerCredits()},
        {QStringLiteral("showTrackNumbers"), showTrackNumbers()},
        {QStringLiteral("showPlaylistLinks"), showPlaylistLinks()},
        {QStringLiteral("showTagLinks"), showTagLinks()},
        {QStringLiteral("nameLanguages"), nameLanguages()},
        {QStringLiteral("editorialList"), editorialList()},
        {QStringLiteral("autoApproveExtensions"), autoApproveExtensions()},
        {QStringLiteral("manualCoreHost"), manualCoreHost()},
        {QStringLiteral("listenLaterOnHome"), listenLaterOnHome()},
        {QStringLiteral("composersClassicalOnly"), composersClassicalOnly()},
        {QStringLiteral("subgenreOrder"), subgenreOrder()},
        {QStringLiteral("folderView"), folderView()},
        {QStringLiteral("homeStatsPeriod"), homeStatsPeriod()},
        {QStringLiteral("playlistsSort"), playlistsSort()},
        {QStringLiteral("railPlaylistsSort"), railPlaylistsSort()},
    };
}

namespace {
QVariantMap featureMap(const std::vector<std::pair<std::string, bool>> &list)
{
    QVariantMap m;
    for (const auto &[name, on] : list)
        m.insert(QString::fromStdString(name), on);
    return m;
}
} // namespace

void RoonController::setArcMode(bool on)
{
    setFeatures(featureMap(backend::expectedFeatures(on ? backend::Kind::Arcd : backend::Kind::Loomd)));
    if (on == m_arcMode)
        return;
    m_arcMode = on;
    emit arcModeChanged();
}

RowModel *RoonController::arcDownloadsModel()
{
    // The roles of arcd's model (docs/arcd-ipc.md, "downloads").
    if (!m_arcDownloads)
        m_arcDownloads = new RowModel({QStringLiteral("id"), QStringLiteral("objectType"), QStringLiteral("objectId"), QStringLiteral("mode"),
                                       QStringLiteral("status"), QStringLiteral("quality"), QStringLiteral("requestedAt"), QStringLiteral("completedAt"),
                                       QStringLiteral("sizeBytes"), QStringLiteral("tracksTotal"), QStringLiteral("tracksDone"), QStringLiteral("progress"),
                                       QStringLiteral("title"), QStringLiteral("subtitle"), QStringLiteral("image"), QStringLiteral("format"), QStringLiteral("error")}, this);
    return m_arcDownloads;
}

ListModelBase *RoonController::arcDownloads() { return arcDownloadsModel(); }

int RoonController::request(const QString &method, const QVariantMap &args)
{
    const int id = ++m_lastRequest;
    if (m_mock)
        QMetaObject::invokeMethod(this, [this, id] { emit replied(id, false, QStringLiteral("mock data")); }, Qt::QueuedConnection);
    else
        emit requestMade(id, method, args);
    return id;
}

// A setting changed on this client: loomd persists it and pushes it back to every frontend.
bool RoonController::forwardSetting(const QString &name, const QVariant &value, const QVariant &optimistic)
{
    if (!m_remoteMode || !m_remoteLive)
        return false;
    if (name.startsWith(QLatin1String("prefs."))) {
        QVariantMap p = m_remoteSettings.value(QStringLiteral("prefs")).toMap();
        p.insert(name.mid(6), value);
        cacheRemoteSetting(QStringLiteral("prefs"), p);
    } else {
        cacheRemoteSetting(name, optimistic.isValid() ? optimistic : value);
    }
    emit commandRequested(QStringLiteral("setSetting"), {{QStringLiteral("key"), name}, {QStringLiteral("value"), value}});
    return true;
}

void RoonController::cacheRemoteSetting(const QString &name, const QVariant &value)
{
    if (m_remoteSettings.contains(name) && m_remoteSettings.value(name) == value)
        return;
    m_remoteSettings.insert(name, value);
    if (name == QLatin1String("folderView"))
        emit folderViewChanged();
    else if (name == QLatin1String("playlistsSort") || name == QLatin1String("railPlaylistsSort"))
        republishPlaylists();
    else
        emit prefsChanged();
}

QVariantMap RoonController::exportProperties() const
{
    QVariantMap out = {
        {QStringLiteral("coreName"), m_coreName},
        {QStringLiteral("publicLink"), m_publicLink},
        {QStringLiteral("internalLink"), m_internalLink},
        {QStringLiteral("selfExtensionId"), m_selfExtensionId},
        {QStringLiteral("zones"), m_zones},
        {QStringLiteral("currentZoneId"), m_currentZoneId},
        {QStringLiteral("artBase"), m_artBase},
        {QStringLiteral("services"), m_services},
        {QStringLiteral("cores"), m_cores},
        {QStringLiteral("coreId"), m_coreId},
        {QStringLiteral("coreVersion"), m_coreVersion},
        {QStringLiteral("profiles"), m_profiles},
        {QStringLiteral("profileId"), m_profileId},
        {QStringLiteral("album"), m_album},
        {QStringLiteral("artist"), m_artist},
        {QStringLiteral("work"), m_work},
        {QStringLiteral("genre"), m_genre},
        {QStringLiteral("genreEdit"), m_genreEdit},
        {QStringLiteral("composerCounts"), m_composerCounts},
        {QStringLiteral("trackMenu"), m_trackMenu},
        {QStringLiteral("trackSheet"), m_trackSheet},
        {QStringLiteral("nowPlayingInfo"), m_nowPlayingInfo},
        {QStringLiteral("nowPlayingArtist"), m_nowPlayingArtist},
        {QStringLiteral("tags"), m_tags},
        {QStringLiteral("tagsView"), tagsView()},
        {QStringLiteral("tagInfo"), m_tagInfo},
        {QStringLiteral("albumsView"), m_albumsView},
        {QStringLiteral("browserViews"), m_browserViews},
        {QStringLiteral("focusPage"), m_focusPage},
        {QStringLiteral("sorts"), m_sorts},
        {QStringLiteral("focusColumns"), m_focusColumns},
        {QStringLiteral("focusMore"), m_focusMore},
        {QStringLiteral("playlistInfo"), m_playlistInfo},
        {QStringLiteral("playlistRows"), m_playlistRows},
        {QStringLiteral("playlistFolders"), m_playlistFolders},
        {QStringLiteral("playlistImprover"), m_playlistImprover},
        {QStringLiteral("deletePreview"), m_deletePreview},
        {QStringLiteral("folderInfo"), m_folderInfo},
        {QStringLiteral("foldersStatus"), m_foldersStatus},
        {QStringLiteral("home"), m_home},
        {QStringLiteral("searchView"), m_searchView},
        {QStringLiteral("recentSearches"), m_recentSearches},
        {QStringLiteral("zoneSettings"), m_zoneSettings},
        {QStringLiteral("corePrefs"), m_corePrefs},
        {QStringLiteral("listenLaterPrefs"), m_listenLaterPrefs},
        {QStringLiteral("displays"), m_displays},
        {QStringLiteral("zoneDsp"), m_zoneDsp},
        {QStringLiteral("signalPath"), m_signalPath},
        {QStringLiteral("updates"), m_updates},
        {QStringLiteral("storage"), m_storage},
        {QStringLiteral("storageBrowse"), m_storageBrowse},
        {QStringLiteral("editInfo"), m_editInfo},
        {QStringLiteral("serverSettings"), m_serverSettings},
        {QStringLiteral("backups"), m_backups},
        {QStringLiteral("libraryMaintenance"), m_libraryMaintenance},
        {QStringLiteral("serviceLogins"), m_serviceLogins},
        {QStringLiteral("zoneSetup"), m_zoneSetup},
        {QStringLiteral("searchSuggest"), m_searchSuggest},
        {QStringLiteral("waveform"), m_waveform},
        {QStringLiteral("artistExtras"), m_artistExtras},
        {QStringLiteral("alerts"), m_alerts},
        {QStringLiteral("discover"), m_discover},
        {QStringLiteral("homeStatsMore"), m_homeStatsMore},
        {QStringLiteral("loomRelease"), m_loomRelease},
        {QStringLiteral("onboarding"), m_onboarding},
        {QStringLiteral("signIn"), m_signIn},
        {QStringLiteral("yearOnRecord"), m_yearOnRecord},
        {QStringLiteral("yearOnRecordSound"), m_yearOnRecordSound},
        {QStringLiteral("exportInfo"), m_exportInfo},
        {QStringLiteral("shareLink"), m_shareLink},
        {QStringLiteral("liveRadio"), m_liveRadio},
        {QStringLiteral("radioInfo"), m_radioInfo},
        {QStringLiteral("queueInfo"), m_queueInfo},
        {QStringLiteral("dspUploadResult"), m_dspUploadResult},
        {QStringLiteral("deleteResult"), m_deleteResult},
        {QStringLiteral("dspHeadphoneDb"), m_dspHeadphoneDb},
        {QStringLiteral("raatEndpoint"), m_raatEndpoint},
        {QStringLiteral("mprisStatus"), m_mprisStatus},
        {QStringLiteral("audioDevices"), m_audioDevices},
        {QStringLiteral("extensions"), m_extensions},
        {QStringLiteral("extensionAuthorizations"), m_extensionAuthorizations},
        {QStringLiteral("webDisplayUrl"), webDisplayUrl()},
        {QStringLiteral("sortOptionsAll"), sortOptionsAll()},
    };
    const QVariantMap settings = exportSettings();
    for (auto it = settings.cbegin(); it != settings.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

void RoonController::applyRemoteProperty(const QString &name, const QVariant &value)
{
    m_applyingRemote = true;
    struct Guard { bool &flag; ~Guard() { flag = false; } } guard{m_applyingRemote};

    if (name.startsWith(QLatin1String("arc:"))) {
        const QString key = name.mid(4);
        if (m_arc.contains(key) && m_arc.value(key) == value)
            return;
        m_arc.insert(key, value);
        emit arcChanged();
    } else if (settingKeys().contains(name)) cacheRemoteSetting(name, value);
    else if (name == QLatin1String("coreName")) setCoreName(value.toString());
    else if (name == QLatin1String("publicLink")) setPublicLink(value.toString());
    else if (name == QLatin1String("internalLink")) setInternalLink(value.toString());
    else if (name == QLatin1String("selfExtensionId")) setSelfExtensionId(value.toString());
    else if (name == QLatin1String("zones")) setZones(value.toList());
    else if (name == QLatin1String("currentZoneId")) setCurrentZoneId(value.toString());
    else if (name == QLatin1String("artBase")) setArtBase(value.toString());
    else if (name == QLatin1String("services")) setServices(value.toList());
    else if (name == QLatin1String("cores")) {
        m_cores = value.toList();
        emit coresChanged();
    } else if (name == QLatin1String("coreId")) {
        m_coreId = value.toString();
        emit coresChanged();
    } else if (name == QLatin1String("coreVersion")) {
        m_coreVersion = value.toString();
        emit coresChanged();
    } else if (name == QLatin1String("profiles")) {
        m_profiles = value.toList();
        emit profilesChanged();
    } else if (name == QLatin1String("profileId")) {
        m_profileId = value.toString();
        emit profilesChanged();
    } else if (name == QLatin1String("album")) setAlbum(value.toMap());
    else if (name == QLatin1String("artist")) setArtist(value.toMap());
    else if (name == QLatin1String("work")) setWork(value.toMap());
    else if (name == QLatin1String("genre")) setGenre(value.toMap());
    else if (name == QLatin1String("genreEdit")) setGenreEdit(value.toMap());
    else if (name == QLatin1String("composerCounts")) setComposerCounts(value.toMap());
    else if (name == QLatin1String("trackMenu")) setTrackMenu(value.toMap());
    else if (name == QLatin1String("trackSheet")) setTrackSheet(value.toMap());
    else if (name == QLatin1String("nowPlayingInfo")) setNowPlayingInfo(value.toMap());
    else if (name == QLatin1String("nowPlayingArtist")) setNowPlayingArtist(value.toMap());
    else if (name == QLatin1String("tags")) setTags(value.toList());
    else if (name == QLatin1String("tagsView")) {
        const QVariantMap tv = value.toMap();
        setTagsReady(tv.value(QStringLiteral("ready")).toBool());
    } else if (name == QLatin1String("tagInfo")) setTagInfo(value.toMap());
    else if (name == QLatin1String("albumsView")) {
        m_albumsView = value.toMap();
        emit albumsViewChanged();
    } else if (name == QLatin1String("browserViews")) {
        m_browserViews = value.toMap();
        emit browserViewsChanged();
    } else if (name == QLatin1String("focusPage")) {
        setFocusPage(value.toString());
    } else if (name == QLatin1String("sorts")) {
        m_sorts = value.toMap();
        emit sortsChanged();
    } else if (name == QLatin1String("focusColumns")) setFocusColumns(value.toList());
    else if (name == QLatin1String("focusMore")) setFocusMore(value.toMap());
    else if (name == QLatin1String("playlistInfo")) setPlaylistInfo(value.toMap());
    else if (name == QLatin1String("playlistRows")) setPlaylistRows(value.toList());
    else if (name == QLatin1String("playlistFolders")) setPlaylistFolders(value.toList());
    else if (name == QLatin1String("playlistImprover")) setPlaylistImprover(value.toMap());
    else if (name == QLatin1String("deletePreview")) setDeletePreview(value.toMap());
    else if (name == QLatin1String("folderInfo")) setFolderInfo(value.toMap());
    else if (name == QLatin1String("foldersStatus")) setFoldersStatus(value.toString());
    else if (name == QLatin1String("home")) setHome(value.toMap());
    else if (name == QLatin1String("searchView")) setSearchView(value.toMap());
    else if (name == QLatin1String("recentSearches")) setRecentSearches(value.toList());
    else if (name == QLatin1String("zoneSettings")) setZoneSettings(value.toMap());
    else if (name == QLatin1String("corePrefs")) setCorePrefs(value.toMap());
    else if (name == QLatin1String("listenLaterPrefs")) setListenLaterPrefs(value.toMap());
    else if (name == QLatin1String("displays")) setDisplays(value.toList());
    else if (name == QLatin1String("zoneDsp")) setZoneDsp(value.toMap());
    else if (name == QLatin1String("signalPath")) setSignalPath(value.toMap());
    else if (name == QLatin1String("updates")) setUpdates(value.toMap());
    else if (name == QLatin1String("storage")) setStorage(value.toMap());
    else if (name == QLatin1String("storageBrowse")) setStorageBrowse(value.toMap());
    else if (name == QLatin1String("editInfo")) setEditInfo(value.toMap());
    else if (name == QLatin1String("serverSettings")) setServerSettings(value.toMap());
    else if (name == QLatin1String("backups")) setBackups(value.toMap());
    else if (name == QLatin1String("libraryMaintenance")) setLibraryMaintenance(value.toMap());
    else if (name == QLatin1String("serviceLogins")) setServiceLogins(value.toList());
    else if (name == QLatin1String("zoneSetup")) setZoneSetup(value.toMap());
    else if (name == QLatin1String("searchSuggest")) setSearchSuggest(value.toMap());
    else if (name == QLatin1String("waveform")) setWaveform(value.toMap());
    else if (name == QLatin1String("artistExtras")) setArtistExtras(value.toMap());
    else if (name == QLatin1String("alerts")) setAlerts(value.toMap());
    else if (name == QLatin1String("discover")) setDiscover(value.toMap());
    else if (name == QLatin1String("homeStatsMore")) setHomeStatsMore(value.toMap());
    else if (name == QLatin1String("loomRelease")) setLoomRelease(value.toMap());
    else if (name == QLatin1String("onboarding")) setOnboarding(value.toMap());
    else if (name == QLatin1String("signIn")) setSignIn(value.toMap());
    else if (name == QLatin1String("yearOnRecord")) setYearOnRecord(value.toMap());
    else if (name == QLatin1String("yearOnRecordSound")) setYearOnRecordSound(value.toMap());
    else if (name == QLatin1String("exportInfo")) setExportInfo(value.toMap());
    else if (name == QLatin1String("shareLink")) setShareLink(value.toMap());
    // loomd2-only props (not in exportProperties: the frozen Qt loomd never sends them).
    else if (name == QLatin1String("coreFeatures")) setCoreFeatures(value.toMap());
    else if (name == QLatin1String("continueListening")) setContinueListening(value.toMap());
    else if (name == QLatin1String("albumImages")) setAlbumImages(value.toMap());
    else if (name == QLatin1String("coreVersionMismatch")) setCoreVersionMismatch(value.toMap());
    else if (name == QLatin1String("roonOs")) setRoonOs(value.toMap());
    else if (name == QLatin1String("roonBridges")) setRoonBridges(value.toMap());
    else if (name == QLatin1String("importStatus")) setImportStatus(value.toMap());
    else if (name == QLatin1String("exportRun")) setExportRun(value.toMap());
    else if (name == QLatin1String("exports")) setExports(value.toMap());
    else if (name == QLatin1String("playlistsError")) setPlaylistsError(value.toString());
    else if (name == QLatin1String("artistLibrarySort")) setArtistLibrarySort(value.toMap());
    else if (name == QLatin1String("callResult")) setCallResult(value.toMap());
    else if (name == QLatin1String("bookmarkOpen")) setBookmarkOpen(value.toMap());
    else if (name == QLatin1String("queueParts")) setQueueParts(value.toMap());
    else if (name == QLatin1String("selectionBar")) setSelectionBar(value.toMap());
    else if (name == QLatin1String("playActions")) setPlayActions(value.toMap());
    else if (name == QLatin1String("radioPopups")) setRadioPopups(value.toMap());
    else if (name == QLatin1String("zoneOp")) setZoneOp(value.toMap());
    else if (name == QLatin1String("playFeedback")) setPlayFeedback(value.toMap());
    else if (name == QLatin1String("radioRecommendation")) setRadioRecommendation(value.toMap());
    else if (name == QLatin1String("nowPlayingBio")) setNowPlayingBio(value.toMap());
    else if (name == QLatin1String("essentialsDeck")) setEssentialsDeck(value.toMap());
    else if (name == QLatin1String("dropsCreate")) setDropsCreate(value.toMap());
    else if (name == QLatin1String("lyricsCredit")) setLyricsCredit(value.toMap());
    else if (name == QLatin1String("mergeInfo")) setMergeInfo(value.toMap());
    else if (name == QLatin1String("editPicker")) setEditPicker(value.toMap());
    else if (name == QLatin1String("libraryMappings")) setLibraryMappings(value.toMap());
    else if (name == QLatin1String("identify")) setIdentify(value.toMap());
    else if (name == QLatin1String("albumizer")) setAlbumizer(value.toMap());
    else if (name == QLatin1String("modelStatus")) setModelStatus(value.toMap());
    else if (name == QLatin1String("radioCategory")) setRadioCategory(value.toMap());
    else if (name == QLatin1String("radioStation")) setRadioStation(value.toMap());
    else if (name == QLatin1String("bookmarks")) setBookmarks(value.toMap());
    else if (name == QLatin1String("coreMessages")) setCoreMessages(value.toMap());
    else if (name == QLatin1String("libraryStatus")) setLibraryStatus(value.toMap());
    else if (name == QLatin1String("importLocations")) setImportLocations(value.toMap());
    else if (name == QLatin1String("shareLinkOpen")) setShareLinkOpen(value.toMap());
    else if (name == QLatin1String("shareCard")) setShareCard(value.toMap());
    else if (name == QLatin1String("spreadsheetExport")) setSpreadsheetExport(value.toMap());
    else if (name == QLatin1String("shareSupport")) setShareSupport(value.toMap());
    // parity batches 4 to 6 (loomd2 only)
    else if (name == QLatin1String("browserSections")) setBrowserSections(value.toMap());
    else if (name == QLatin1String("browserAlphaNav")) setBrowserAlphaNav(value.toMap());
    else if (name == QLatin1String("browserJump")) setBrowserJump(value.toMap());
    else if (name == QLatin1String("genreTree")) setGenreTree(value.toMap());
    else if (name == QLatin1String("smartPlaylistFocus")) setSmartPlaylistFocus(value.toMap());
    else if (name == QLatin1String("listeningDetails")) setListeningDetails(value.toMap());
    else if (name == QLatin1String("nowPlayingFile")) setNowPlayingFile(value.toMap());
    else if (name == QLatin1String("mix")) setMix(value.toMap());
    else if (name == QLatin1String("playlistExtras")) setPlaylistExtras(value.toMap());
    else if (name == QLatin1String("playlistImproverItems")) setPlaylistImproverItems(value.toMap());
    else if (name == QLatin1String("playlistDuplicates")) setPlaylistDuplicates(value.toMap());
    else if (name == QLatin1String("artistPicker")) setArtistPicker(value.toMap());
    else if (name == QLatin1String("liveRadio")) setLiveRadio(value.toMap());
    else if (name == QLatin1String("radioInfo")) setRadioInfo(value.toMap());
    else if (name == QLatin1String("queueInfo")) setQueueInfo(value.toMap());
    else if (name == QLatin1String("dspUploadResult")) setDspUploadResult(value.toMap());
    else if (name == QLatin1String("deleteResult")) setDeleteResult(value.toMap());
    else if (name == QLatin1String("dspHeadphoneDb")) setDspHeadphoneDb(value.toMap());
    else if (name == QLatin1String("raatEndpoint")) setRaatEndpoint(value.toMap());
    else if (name == QLatin1String("mprisStatus")) setMprisStatus(value.toMap());
    else if (name == QLatin1String("audioDevices")) setAudioDevices(value.toList());
    else if (name == QLatin1String("extensions")) setExtensions(value.toList());
    else if (name == QLatin1String("extensionAuthorizations")) setExtensionAuthorizations(value.toList());
}

} // namespace loom
