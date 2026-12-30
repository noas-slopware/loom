find_package(Qt6 REQUIRED COMPONENTS Gui Widgets Qml Quick QuickControls2)

qt_add_executable(loom-dms main.cpp)

set_source_files_properties(qml/Ui.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# QTP0004's "prefer" qmldir in every QML subdirectory makes Qt 6.8 see the module twice ('"Loom" is ambiguous', nothing
# loads), as in the Kirigami frontend. Every QML file imports Loom itself, so the redirects aren't needed.
qt_policy(SET QTP0004 OLD)
qt_add_qml_module(loom-dms
    URI Loom
    VERSION 1.0
    NO_CACHEGEN
    SOURCES
        QmlTypes.h
        DmsTheme.h DmsTheme.cpp
        DmsLyrics.h DmsLyrics.cpp
        DmsTools.h DmsTools.cpp
    QML_FILES
        qml/Main.qml
        qml/Ui.qml
        qml/DuxBackends.qml
        qml/widgets/LineText.qml
        qml/widgets/LoomIconButton.qml
        qml/widgets/LoomTooltip.qml
        qml/widgets/LoomButton.qml
        qml/widgets/LoomSplitButton.qml
        qml/widgets/ActionMenu.qml
        qml/widgets/LoomMenu.qml
        qml/widgets/TooltipOnce.qml
        qml/widgets/TouchArea.qml
        qml/widgets/LoomSlider.qml
        qml/widgets/DSeekbar.qml
        qml/widgets/LoomChip.qml
        qml/widgets/SortButton.qml
        qml/widgets/FocusChip.qml
        qml/widgets/CoverArt.qml
        qml/widgets/AlbumCell.qml
        qml/widgets/PageHeader.qml
        qml/widgets/ConnectedButtonGroup.qml
        qml/widgets/SelectionState.qml
        qml/widgets/MixedSelection.qml
        qml/widgets/ListRow.qml
        qml/widgets/HeaderFocus.qml
        qml/widgets/Carousel.qml
        qml/widgets/LyricsView.qml
        qml/widgets/LyricsClock.qml
        qml/widgets/KaraokeLines.qml
        qml/widgets/Karaoke.js
        qml/widgets/LyricsLine.qml
        qml/widgets/LyricsModel.js
        qml/widgets/Snackbar.qml
        qml/widgets/CreditLine.qml
        qml/widgets/LinkText.qml
        qml/widgets/LinkLine.qml
        qml/widgets/NowPlayingBackdrop.qml
        qml/widgets/EditorialCard.qml
        qml/widgets/OptionMenu.qml
        qml/widgets/WorkCard.qml
        qml/widgets/FilterField.qml
        qml/widgets/FilterInput.qml
        qml/widgets/NowPlayingBars.qml
        qml/widgets/EmptyState.qml
        qml/widgets/LoadingState.qml
        qml/widgets/TidalMark.qml
        qml/widgets/ExplicitBadge.qml
        qml/widgets/MixCard.qml
        qml/widgets/PlaylistCard.qml
        qml/widgets/PlayClock.qml
        qml/widgets/TrackCell.qml
        qml/widgets/GenreTile.qml
        qml/widgets/SignalDot.qml
        qml/widgets/SignalChip.qml
        qml/widgets/StarRating.qml
        qml/widgets/SelectionBar.qml
        qml/widgets/ContextTap.qml
        qml/widgets/ClipboardHelper.qml
        qml/widgets/DialogFrame.qml
        qml/widgets/LoomDialog.qml
        qml/widgets/Lazy.qml
        qml/widgets/LoomPopup.qml
        qml/widgets/Scrim.qml
        qml/widgets/LoomTextField.qml
        qml/widgets/NumberField.qml
        qml/widgets/ChoiceField.qml
        qml/widgets/DCheck.qml
        qml/widgets/TextPrompt.qml
        qml/widgets/CallResultWatcher.qml
        qml/widgets/ConfirmDialog.qml
        qml/routes/AlbumRoute.qml
        qml/routes/AlbumsRoute.qml
        qml/routes/ArcDownloadsRoute.qml
        qml/routes/ArcMuseDetailRoute.qml
        qml/routes/ArcMusePresetsRoute.qml
        qml/routes/ArcMuseRoute.qml
        qml/routes/ArcSmartDownloadsRoute.qml
        qml/routes/ArtistRoute.qml
        qml/routes/ArtistsRoute.qml
        qml/routes/BookmarkLoadingRoute.qml
        qml/routes/ComposersRoute.qml
        qml/routes/DailyPicksRoute.qml
        qml/routes/DiscoverRoute.qml
        qml/routes/ExploreGenreRoute.qml
        qml/routes/FolderRoute.qml
        qml/routes/FoldersRoute.qml
        qml/routes/GenreAlbumsRoute.qml
        qml/routes/GenreArtistsRoute.qml
        qml/routes/GenreRoute.qml
        qml/routes/GenresRoute.qml
        qml/routes/HistoryRoute.qml
        qml/routes/HomeMoreRoute.qml
        qml/routes/HomeRoute.qml
        qml/routes/ListenLaterRoute.qml
        qml/routes/MixRoute.qml
        qml/routes/MyRadioRoute.qml
        qml/routes/NowPlayingRoute.qml
        qml/routes/NugsRoute.qml
        qml/routes/NugsSearchRoute.qml
        qml/routes/NugsTracksRoute.qml
        qml/routes/PlaceholderRoute.qml
        qml/routes/PlaylistRoute.qml
        qml/routes/PlaylistsRoute.qml
        qml/routes/RadioAllRoute.qml
        qml/routes/RadioCategoryRoute.qml
        qml/routes/RadioRoute.qml
        qml/routes/RadioStationRoute.qml
        qml/routes/SearchRoute.qml
        qml/routes/ServiceGenreRoute.qml
        qml/routes/ServiceMoreRoute.qml
        qml/routes/ServiceRoute.qml
        qml/routes/SettingsRoute.qml
        qml/routes/TagRoute.qml
        qml/routes/TagsRoute.qml
        qml/routes/TracksRoute.qml
        qml/routes/ViewAllRoute.qml
        qml/routes/WorkRoute.qml
        qml/routes/WorksRoute.qml
        qml/shell/NavRail.qml
        qml/shell/RailItem.qml
        qml/shell/WindowHeader.qml
        qml/shell/ProfileMenu.qml
        qml/shell/TrackMenu.qml
        qml/shell/TrackSheet.qml
        qml/shell/TagPicker.qml
        qml/shell/PlaylistPicker.qml
        qml/shell/NameDialog.qml
        qml/shell/GenreEditor.qml
        qml/shell/ZoneSettingsDialog.qml
        qml/shell/SettingsDialogs.qml
        qml/shell/DisplaysDialog.qml
        qml/shell/DisplayRows.qml
        qml/shell/AlertsDialog.qml
        qml/shell/CopyEditsDialog.qml
        qml/shell/PlayCountDialog.qml
        qml/pages/ContinueCell.qml
        qml/shell/ShareDialog.qml
        qml/shell/ExportDialog.qml
        qml/shell/QueuePartsDialog.qml
        qml/shell/MultiEditorDialog.qml
        qml/shell/MergeDialog.qml
        qml/shell/QueuePickerDialog.qml
        qml/shell/AlbumImagesDialog.qml
        qml/shell/DspDialog.qml
        qml/shell/DeviceSetupDialog.qml
        # Parity round 7, group B: zones, now playing, queue, detail pages.
        qml/shell/zones/ZoneIconMap.qml
        qml/shell/zones/TipIcon.qml
        qml/shell/zones/EndpointLines.qml
        qml/shell/zones/GroupZonesDialog.qml
        qml/shell/zones/ZoneInfoDialog.qml
        qml/shell/zones/TransferZoneDialog.qml
        qml/shell/zones/DeviceInfoDialog.qml
        qml/shell/zones/DevicePickerDialog.qml
        qml/pages/AudioSettings.qml
        qml/shell/VolumeOsd.qml
        qml/shell/ShotHooksB.qml
        qml/shell/RadioAlerts.qml
        qml/shell/BeTheDjDialog.qml
        qml/shell/DocumentPicker.qml
        qml/pages/NpFormatLine.qml
        qml/pages/AlbumFacts.qml
        qml/pages/MixPage.qml
        qml/pages/EssentialsAudio.qml
        qml/pages/EssentialsDeck.qml
        qml/pages/DropsInfoDialog.qml
        qml/pages/PlaylistHead.qml
        qml/pages/ImproverDialog.qml
        qml/pages/DetailFocus.qml
        qml/pages/ViewAllPage.qml
        qml/widgets/PinnedTitle.qml
        qml/shell/KeyboardShortcutsDialog.qml
        qml/shell/SignalPathPopup.qml
        qml/shell/StorageDialog.qml
        qml/ShotsC.qml
        qml/pages/settings/PlayActionsPane.qml
        qml/pages/settings/ShortcutsPane.qml
        qml/pages/settings/ExtensionSettingsDialog.qml
        qml/pages/settings/BackupsPane.qml
        qml/pages/settings/LibraryDialogs.qml
        qml/pages/settings/AboutExtras.qml
        qml/shell/ProfileDialog.qml
        qml/pages/settings/ImportSettingsDialog.qml
        qml/shell/ImportDialogs.qml
        qml/shell/AddOrBrowseDialog.qml
        qml/widgets/TagChipLine.qml
        qml/shell/editors/LayeredField.qml
        qml/shell/editors/ListField.qml
        qml/shell/editors/ArtistPicker.qml
        qml/shell/editors/CreditsDialog.qml
        qml/shell/editors/RevertDialog.qml
        qml/shell/editors/ImageAddDialog.qml
        qml/shell/editors/DiscsDialog.qml
        qml/shell/editors/MetadataWizard.qml
        qml/shell/editors/AlbumizerDialog.qml
        qml/shell/editors/ShareCardDialog.qml
        qml/shell/editors/RemoveObjectsPicker.qml
        qml/shell/editors/TextEditorDialog.qml
        qml/shell/DeleteDialog.qml
        qml/shell/EditorDialog.qml
        qml/shell/ShellA.qml
        qml/shell/TrayIcon.qml
        qml/shell/KaraokeView.qml
        qml/shell/MiniPlayer.qml
        qml/shell/MiniQueue.qml
        qml/shell/RoonOsDialog.qml
        qml/shell/BigImageDialog.qml
        qml/shell/FolderTree.qml
        qml/shell/OnboardingWizard.qml
        qml/shell/AccountScreen.qml
        qml/shell/ServiceSignInDialog.qml
        qml/shell/AddMusicDialog.qml
        qml/shell/NotificationsPopup.qml
        qml/shell/MessageHero.qml
        qml/shell/ConnectionBanner.qml
        qml/shell/DaemonOutdatedBanner.qml
        qml/shell/CoreStateScreen.qml
        qml/shell/CoreChooser.qml
        qml/shell/ImportDialog.qml
        qml/shell/ImportDuplicatesDialog.qml
        qml/shell/VolumeFeedback.qml
        qml/shell/JumpPanel.qml
        qml/shell/ScrollBubble.qml
        qml/shell/AlertBar.qml
        qml/shell/DocumentDialog.qml
        qml/shell/muse/MuseControls.qml
        qml/shell/muse/ParametricEqEditor.qml
        qml/shell/muse/PeqEditor.qml
        qml/shell/muse/ChannelPicker.qml
        qml/shell/muse/PresetManager.qml
        qml/shell/muse/PresetNameDialog.qml
        qml/shell/muse/PresetMenu.qml
        qml/shell/muse/MuseIntro.qml
        qml/shell/muse/SpeakerSetupEditor.qml
        qml/shell/muse/SrcRules.qml
        qml/shell/muse/ConvolutionEditor.qml
        qml/shell/muse/HeadphoneEqEditor.qml
        qml/shell/NpCustomizeDialog.qml
        qml/shell/BookmarksDialog.qml
        qml/shell/CreateTagDialog.qml
        qml/shell/PlaylistActions.qml
        qml/shell/PlayerBar.qml
        qml/shell/FullControls.qml
        qml/shell/PlayerCard.qml
        qml/shell/PlayerPill.qml
        qml/shell/PlayButton.qml
        qml/widgets/TextSlide.qml
        qml/widgets/TileSurface.qml
        qml/widgets/TrackHeart.qml
        qml/shell/QueuePane.qml
        qml/shell/RadioFeedbackMenu.qml
        qml/shell/VolumePopup.qml
        qml/shell/ZonePicker.qml
        qml/pages/HomePage.qml
        qml/pages/AlbumsPage.qml
        qml/pages/AlbumFocusPanel.qml
        qml/pages/BrowserBar.qml
        qml/pages/DiscoverPage.qml
        qml/pages/StatsMoreDialog.qml
        qml/pages/FocusMoreDialog.qml
        qml/pages/FocusMiniDialog.qml
        qml/pages/SmartPlaylistDialog.qml
        qml/pages/TablePage.qml
        qml/pages/ArtistsPage.qml
        qml/pages/AlbumPage.qml
        qml/pages/SearchPage.qml
        qml/shell/SearchPopup.qml
        qml/pages/PlaylistsPage.qml
        qml/pages/NowPlayingPage.qml
        qml/pages/PlaceholderPage.qml
        qml/pages/ServicePage.qml
        qml/pages/ServiceShelf.qml
        qml/pages/ServiceMorePage.qml
        qml/pages/ServiceGenrePage.qml
        qml/pages/SettingsPage.qml
        qml/pages/LibraryListPage.qml
        qml/pages/HistoryPage.qml
        qml/pages/TracksPage.qml
        qml/pages/ListenLaterPage.qml
        qml/pages/ArtistPage.qml
        qml/pages/WorkPage.qml
        qml/pages/AlbumGridPage.qml
        qml/pages/GenrePage.qml
        qml/pages/LiveRadioPage.qml
        qml/pages/FilteredRows.qml
        qml/pages/HomeMorePage.qml
        qml/pages/StationActions.qml
        qml/pages/PlaylistPage.qml
        qml/pages/FoldersPage.qml
        qml/pages/FolderPage.qml
        qml/pages/TagsPage.qml
        qml/pages/TagPage.qml
        qml/pages/ListeningDetailsDialog.qml
        qml/pages/ViewAllAlbumsPage.qml
        qml/pages/RowsArray.qml
        qml/pages/RadioSection.qml
        qml/pages/RadioCategoryPage.qml
        qml/pages/RadioStationPage.qml
        qml/pages/NugsPage.qml
        qml/pages/GenresGridPage.qml
        qml/pages/NugsTracksPage.qml
        qml/pages/LibraryEmpty.qml
)

# Settings rows, for every page that has some.
qt_target_qml_sources(loom-dms QML_FILES
    qml/widgets/SettingRow.qml
    qml/widgets/ToggleRow.qml
    qml/widgets/ChoiceRow.qml
    qml/widgets/SettingsNote.qml
)

# Year On Record, and sharing to Mastodon and Bluesky.
qt_target_qml_sources(loom-dms QML_FILES
    qml/widgets/SymbolicIcon.qml
    qml/widgets/ShareSites.qml
    qml/yor/Yor.js
    qml/yor/YorText.qml
    qml/yor/YorShape.qml
    qml/yor/YorPhoto.qml
    qml/yor/YorCover.qml
    qml/yor/YorTile.qml
    qml/yor/YorWall.qml
    qml/yor/YorMonths.qml
    qml/yor/YorSplit.qml
    qml/yor/YorPage.qml
    qml/yor/YorMusic.qml
    qml/yor/YorCard.qml
    qml/yor/YorShareList.qml
    qml/yor/YorShareDialog.qml
    qml/yor/YorStory.qml
)

# What only Loom ARC (loom-dms --arc) has: sign-in, outputs, downloads, its own MUSE, account and playback settings. The logic
# and the words are shared with the Kirigami frontend.
set_source_files_properties(../shared/EqMath.js PROPERTIES QT_RESOURCE_ALIAS qml/shell/muse/EqMath.js)
set_source_files_properties(../shared/arc/ArcFmt.js PROPERTIES QT_RESOURCE_ALIAS qml/arc/ArcFmt.js)
set_source_files_properties(../shared/arc/ArcClient.qml PROPERTIES QT_RESOURCE_ALIAS qml/arc/ArcClient.qml)
set_source_files_properties(qml/arc/ArcApi.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_target_qml_sources(loom-dms QML_FILES
    ../shared/EqMath.js
    ../shared/arc/ArcFmt.js
    ../shared/arc/ArcClient.qml
    qml/arc/ArcApi.qml
    qml/arc/ArcPage.qml
    qml/arc/ArcSliderRow.qml
    qml/arc/ArcEqGraph.qml
    qml/arc/ArcOverlays.qml
    qml/arc/ArcSignIn.qml
    qml/arc/ArcOutputPicker.qml
    qml/arc/ArcContinueCard.qml
    qml/arc/ArcDownloadButton.qml
    qml/arc/ArcAccountSection.qml
    qml/arc/ArcPlaybackSection.qml
    qml/arc/DownloadsPage.qml
    qml/arc/SmartDownloadsPage.qml
    qml/arc/ArcMusePage.qml
    qml/arc/ArcMuseDetailPage.qml
    qml/arc/ArcMusePresetsPage.qml
    qml/arc/ArcOpraPicker.qml
)

find_package(Qt6 REQUIRED COMPONENTS ShaderTools)
qt_add_shaders(loom-dms "shaders"
    PREFIX "/loom"
    FILES shaders/lyrics_fill.frag
          shaders/circular_wavy_progress.frag
)

add_subdirectory(quickshell)
target_link_libraries(loom-dms PRIVATE loom_dux)

# DmsTheme reads the fallback palette from here.
qt_add_resources(loom-dms "theme_data"
    PREFIX "/loom/theme"
    BASE data
    FILES data/fallback-colors.json
)

qt_add_resources(loom-dms "app_icons"
    PREFIX "/loom/icons"
    BASE ${PROJECT_SOURCE_DIR}/assets/icons
    FILES ${PROJECT_SOURCE_DIR}/assets/icons/codes.noa.Loom.svg
          ${PROJECT_SOURCE_DIR}/assets/icons/loom-mastodon-symbolic.svg
          ${PROJECT_SOURCE_DIR}/assets/icons/loom-bluesky-symbolic.svg
)

target_compile_definitions(loom-dms PRIVATE LOOM_SOURCE_DIR="${PROJECT_SOURCE_DIR}" LOOM_VERSION="${PROJECT_VERSION}")
target_link_libraries(loom-dms PRIVATE loom_core loom_client Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2)
target_compile_options(loom-dms PRIVATE -Wall -Wextra)

install(TARGETS loom-dms RUNTIME DESTINATION bin)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/third_party/dux-qml-common/DCommon/assets/fonts DESTINATION share/loom)
install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.Loom.desktop DESTINATION share/applications)
if(LOOM_BUILD_ARC)
    install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.Loom.Arc.desktop DESTINATION share/applications)
endif()
