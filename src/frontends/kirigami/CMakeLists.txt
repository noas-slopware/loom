find_package(Qt6 REQUIRED COMPONENTS Gui Widgets Qml Quick QuickControls2)
# Synthetic touch for the --tap screenshot hook goes through QPA, which is private Qt API: opt in.
option(LOOM_KIRIGAMI_TEST_INPUT "loom-kirigami: --tap kind t/s sends touch through QPA (private Qt headers)" OFF)
if(LOOM_KIRIGAMI_TEST_INPUT)
    find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
endif()
find_package(KF6Config REQUIRED)
find_package(KF6ColorScheme REQUIRED)
find_package(KF6IconThemes REQUIRED)
find_package(KF6ConfigWidgets QUIET)
find_package(KF6I18n QUIET)

qt_add_executable(loom-kirigami main.cpp)

set_source_files_properties(qml/components/Router.qml qml/components/Ui.qml qml/components/PlayActions.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# QTP0004 (on with qt_standard_project_setup(REQUIRES 6.8)) writes a "prefer" qmldir into every QML subdirectory. Qt 6.8
# (Debian 13, the AppImage base) then sees the module twice in any file that also imports it, and Main.qml fails with
# '"LoomKirigami" is ambiguous'. Every QML file imports LoomKirigami explicitly, so the redirects aren't needed.
qt_policy(SET QTP0004 OLD)
qt_add_qml_module(loom-kirigami
    URI LoomKirigami
    VERSION 1.0
    NO_CACHEGEN
    SOURCES
        QmlTypes.h
        ColorSchemes.h
        ClientPrefs.h
        UrlGuard.h
        ShareImage.h
        CoverColor.h
    QML_FILES
        qml/Main.qml
        qml/PillTabs.qml
        qml/PillButton.qml
        qml/EditorialCard.qml
        qml/CoverCard.qml
        qml/HomePage.qml
        qml/AlbumsPage.qml
        qml/ShareLinkDialog.qml
        qml/HomeMorePage.qml
        qml/HomeStatsMoreDialog.qml
        qml/FeaturedTracksDialog.qml
        qml/DiscoverPage.qml
        qml/QueueExportDialog.qml
        qml/QueueScopeDialog.qml
        qml/QueuePartsDialog.qml
        qml/BrowserBar.qml
        qml/AlbumPage.qml
        qml/ArtistsPage.qml
        qml/ArtistPage.qml
        qml/WorkPage.qml
        qml/GenrePage.qml
        qml/TagPage.qml
        qml/HeroHeart.qml
        qml/GenreItemsPage.qml
        qml/GenreEditorDialog.qml
        qml/TabCarousel.qml
        qml/AlbumFlowGrid.qml
        qml/OptionsMenuButton.qml
        qml/GenreReleaseCard.qml
        qml/CompositionCard.qml
        qml/PeopleCarousel.qml
        qml/AlbumCarousel.qml
        qml/FocusChip.qml
        qml/FocusMoreDialog.qml
        qml/RowSnapshot.qml
        qml/TablePage.qml
        qml/TracksPage.qml
        qml/CompositionsPage.qml
        qml/HistoryPage.qml
        qml/ListenLaterPage.qml
        qml/LiveRadioPage.qml
        qml/MyLiveRadioPage.qml
        qml/TagsPage.qml
        qml/GenresPage.qml
        qml/FoldersPage.qml
        qml/FolderPage.qml
        qml/ServicePage.qml
        qml/PlaylistsPage.qml
        qml/PlaylistPage.qml
        qml/SearchPage.qml
        qml/NowPlayingPage.qml
        qml/SettingsPage.qml
        qml/PlayerBar.qml
        qml/SortBar.qml
        qml/FocusPanel.qml
        qml/ServiceMorePage.qml
        qml/ServiceGenrePage.qml
        qml/ContextMenuSheet.qml
        qml/MetadataEditorDialog.qml
        qml/AlbumImagesSection.qml
        # group B album
        qml/album/AlbumFmt.qml
        qml/album/AlbumMeta.qml
        qml/album/AlbumReview.qml
        qml/album/AlbumFocus.qml
        qml/album/AlbumCredits.qml
        qml/album/AlbumVersions.qml
        qml/album/AlbumSections.qml
        qml/album/AlbumGalleryDialog.qml
        qml/album/ImageViewer.qml
        qml/album/BigImageDialog.qml
        qml/album/DocumentPickerDialog.qml
        qml/album/DiscVersionsDialog.qml
        qml/album/RatingPopup.qml
        qml/album/CreditsMenu.qml
        qml/album/CreditedListingDialog.qml
        qml/StationEditDialog.qml
        qml/HistoryEditorDialog.qml
        qml/DeleteFlowDialog.qml
        qml/menus/MenuHeader.qml
        qml/menus/MenuQuickActions.qml
        qml/menus/ItemMenuDesktop.qml
        qml/menus/ItemMenuDrawer.qml
        qml/menus/MenuPlaylistPicker.qml
        qml/menus/MenuTagPicker.qml
        qml/menus/MenuTrackSheet.qml
        qml/settings/SettingsFieldsDialog.qml
        qml/settings/SettingsOrderedDialog.qml
        qml/settings/SettingsAlbumDisplayDialog.qml
        qml/settings/SettingsListenLaterDialog.qml
        qml/settings/SettingsAuthorizationsDialog.qml
        qml/settings/SettingsStorageDialog.qml
        qml/settings/ServerSection.qml
        qml/settings/ArcSection.qml
        qml/settings/UpdatesCard.qml
        qml/settings/DisplaysSection.qml
        qml/settings/BackupsSection.qml
        qml/settings/LibrarySection.qml
        qml/settings/ServicesSection.qml
        qml/settings/StorageFolderPicker.qml
        qml/settings/StorageShareDialog.qml
        qml/PlaylistDialogs.qml
        qml/PlaylistEditDialogs.qml
        qml/NeedHelpDialog.qml
        qml/ZoneControlDialogs.qml
        qml/AboutLoomPage.qml
        qml/components/Router.qml
        qml/components/PlayActions.qml
        qml/components/Ui.qml
        qml/components/LinkLine.qml
        qml/components/CreditLine.qml
        qml/components/LinkText.qml
        qml/components/NowPlayingBars.qml
        qml/components/CoverImage.qml
        qml/components/PersonAvatar.qml
        qml/components/AlbumCell.qml
        qml/components/HeaderFocus.qml
        qml/components/TrackRow.qml
        qml/components/Shelf.qml
        qml/components/PlaySplitButton.qml
        qml/components/SortButton.qml
        qml/components/EmptyState.qml
        qml/components/PageTabs.qml
        qml/components/ServiceShelf.qml
        qml/components/ServiceTitleLine.qml
        qml/components/ExplicitTag.qml
        qml/components/ServiceTrackCell.qml
        qml/components/ServiceMixCard.qml
        qml/components/ServicePlaylistCard.qml
        qml/components/ServiceMark.qml
        qml/components/ScrollToTop.qml
        qml/components/StarRating.qml
        qml/components/EssentialsStrip.qml
        qml/components/EssentialsPlayer.qml
        qml/components/ConcertsSection.qml
        # group B pages
        qml/MixPage.qml
        qml/LabelFocus.qml
        qml/SaveMixDialog.qml
        qml/WorkFocus.qml
        qml/WorkPeople.qml
        qml/PlaylistImproverOverlay.qml
        qml/PlaylistDuplicateDialog.qml
        qml/components/PinnedTitle.qml
        # group B artist
        qml/artist/ArtistRows.js
        qml/artist/ArtistTrackRow.qml
        qml/artist/ArtistViewAllMenu.qml
        qml/artist/ArtistViewAllPage.qml
        qml/artist/ArtistBio.qml
        qml/artist/ArtistFacts.qml
        qml/artist/ArtistRecordings.qml
        qml/artist/ArtistDiscography.qml
        qml/artist/ArtistShows.qml
        qml/artist/ArtistPickerPopup.qml
        qml/components/EssentialsDeck.qml
        qml/components/SeekSlider.qml
        qml/components/MeterBar.qml
        qml/components/SheetDialog.qml
        qml/components/PlaylistCover.qml
        qml/components/SheetMenu.qml
        qml/components/SelectionBar.qml
        qml/components/SelectionState.qml
        qml/MergeDialog.qml
        qml/MultiEditDialog.qml
        qml/components/SheetPopup.qml
        qml/shell/ZonePicker.qml
        qml/shell/VolumePopup.qml
        qml/shell/ZoneSettingsDialog.qml
        qml/shell/ZoneSetupSection.qml
        # group B lead: zones, devices, footer, volume
        qml/shell/ZoneIcons.js
        qml/shell/ZoneIconPicker.qml
        qml/shell/EndpointLines.qml
        qml/shell/ZoneGroupDialog.qml
        qml/shell/ZoneTransferDialog.qml
        qml/shell/ZoneInfoDialog.qml
        qml/shell/EndpointChooserDialog.qml
        qml/shell/DeviceSetupDialog.qml
        qml/shell/DevicePickerDialog.qml
        qml/shell/AutoStandbyDialog.qml
        qml/shell/VolumeLimitsDialog.qml
        qml/shell/AudioDeviceInfoDialog.qml
        qml/settings/AudioDevicesSection.qml
        qml/shell/DisplaysDialog.qml
        qml/shell/NpCustomizeDialog.qml
        qml/shell/AlertsDialog.qml
        qml/shell/BookmarksDialog.qml
        qml/shell/LyricsView.qml
        qml/shell/QueuePane.qml
        qml/shell/QueueRowActs.qml
        # group B np
        qml/shell/RadioAlerts.qml
        qml/shell/BeTheDjDialog.qml
        qml/shell/NpBioSelector.qml
        qml/shell/NpPerformersMenu.qml
        qml/shell/NpLoudnessDialog.qml
        qml/shell/NpDocumentPicker.qml
        qml/shell/NpGalleryStrip.qml
        qml/shell/NpAlbumMeta.qml
        qml/shell/NpArtistFacts.qml
        qml/shell/NpCredits.qml
        qml/shell/MiniPlayer.qml
        qml/shell/SignalPathPopup.qml
        qml/components/SignalDot.qml
        qml/components/ContextTrigger.qml
        qml/components/SignalDotButton.qml
        qml/components/SignalPathContent.qml
        qml/muse/MusePage.qml
        qml/muse/MuseEditorPage.qml
        qml/muse/MuseEditor.qml
        qml/muse/MuseControls.qml
        qml/muse/MuseDialogs.qml
        qml/muse/MusePresetMenu.qml
        qml/muse/AudezePresetsEditor.qml
        qml/muse/DspNumber.qml
        qml/muse/EqGraph.qml
        qml/muse/ParametricEqEditor.qml
        qml/muse/PeqEditor.qml
        qml/muse/SpeakerEditor.qml
        qml/muse/SrcRulesEditor.qml
        qml/muse/ConvolutionEditor.qml
        qml/muse/HeadphoneEqEditor.qml
)

# Shared with the DMS frontend: they keep the module paths the pages import them by.
set_source_files_properties(../shared/EqMath.js PROPERTIES QT_RESOURCE_ALIAS qml/muse/EqMath.js)
set_source_files_properties(../shared/arc/ArcFmt.js PROPERTIES QT_RESOURCE_ALIAS qml/arc/ArcFmt.js)
set_source_files_properties(../shared/arc/ArcClient.qml PROPERTIES QT_RESOURCE_ALIAS qml/arc/ArcClient.qml)
# What only Loom ARC (loom-kirigami --arc) has: sign-in, outputs, downloads, its own MUSE, account and playback settings.
set_source_files_properties(qml/arc/ArcApi.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_target_qml_sources(loom-kirigami QML_FILES
    ../shared/EqMath.js
    ../shared/arc/ArcFmt.js
    ../shared/arc/ArcClient.qml
    qml/arc/ArcApi.qml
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
    qml/arc/ArcNameDialog.qml
    qml/arc/ArcSlider.qml
)

# Parity round 7, group A (shell; Home, Discover, Listen Later, History; library browsers; services, radio, search).
# One block per slice so parallel edits never touch the same lines.
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/shell/ShellOverlays.qml
    qml/shell/SearchPopup.qml
    qml/shell/NotificationsPopup.qml
    qml/shell/MessageHero.qml
    qml/shell/AlertBar.qml
    qml/shell/ConnectionScreen.qml
    qml/shell/RoonOsDialog.qml
    qml/shell/ImportFlow.qml
    qml/shell/OnboardingWizard.qml
    qml/shell/AddMusicDialog.qml
)
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/DailyPicksPage.qml
    qml/ExploreGenrePage.qml
    qml/ListeningDetailsDialog.qml
    qml/MovePlaysDialog.qml
    qml/UpdateBanner.qml
    qml/RecentCell.qml
    qml/ViewAllPage.qml
)
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/MoveFolderDialog.qml
    qml/ImageViewerDialog.qml
    qml/FocusLayout.qml
    qml/FocusColumn.qml
    qml/FocusMiniDialog.qml
    qml/FocusYearDialog.qml
    qml/FocusImportDialog.qml
    qml/FocusNumberDialog.qml
    qml/components/LibraryEmptyState.qml
    qml/components/TrackMarks.qml
    qml/components/FolderTypeIcon.qml
    qml/components/JumpPanel.qml
    qml/components/SectionScrollBar.qml
)
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/StationPage.qml
    qml/RadioStationsPage.qml
    qml/NugsReleasesPage.qml
    qml/NugsArtistsByYearPage.qml
    qml/NugsTracksPage.qml
    qml/NugsSearchAllPage.qml
    qml/components/HighlightLabel.qml
    qml/components/StationSort.qml
    qml/components/StationCell.qml
    qml/components/CategoryCard.qml
)
# Parity round 7, group C: one block per slice, so slices worked on side by side merge cleanly.
# Slice C-E: the editors (album, track, artist, composition, multi, revert, credits, pickers, discs).
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/editors/EditField.qml
    qml/editors/EditUtil.js
    qml/editors/EditSession.qml
    qml/editors/DateBoxes.qml
    qml/editors/TypeaheadField.qml
    qml/editors/ArtistPicker.qml
    qml/editors/CreateArtistDialog.qml
    qml/editors/RolePicker.qml
    qml/editors/CreditsDialog.qml
    qml/editors/RemoveObjectsPicker.qml
    qml/editors/RevertDialog.qml
    qml/editors/ImageDialog.qml
    qml/editors/TextEditorDialog.qml
    qml/editors/ParentGenrePicker.qml
    qml/editors/DiscListDialog.qml
    qml/editors/DiscEditorDialog.qml
    qml/editors/IdentifyDiscDialog.qml
    qml/editors/PreferencesPanel.qml
    qml/editors/EditOptions.qml
    qml/editors/MultiField.qml
)
# Slice C-W: metadata wizard, track grouping editor (albumizer), file tags.
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/editors/IdentifyFrame.qml
    qml/editors/IdentifyFindPhase.qml
    qml/editors/IdentifyReorderPhase.qml
    qml/editors/IdentifyWizard.qml
    qml/editors/AlbumizerWindow.qml
    qml/editors/AlbumizerDiscPane.qml
    qml/editors/AlbumizerTrackPane.qml
    qml/editors/AlbumizerFindDialog.qml
    qml/editors/AlbumizerAddTracksDialog.qml
    qml/editors/AlbumizerMergeDialog.qml
    qml/editors/AlbumizerMoveDialog.qml
    qml/editors/FileTagsDialog.qml
)
# Slice C-S1: Settings tabs kept in SettingsPage.qml (General, Storage, Profiles, Play actions, Extensions).
set_source_files_properties(qml/settings/ClientOptions.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/settings/ClientOptions.qml
    qml/settings/SettingsRestartDialog.qml
    qml/settings/AppearanceSection.qml
    qml/settings/ExtensionsSection.qml
    qml/settings/SettingsExtensionDialog.qml
    qml/settings/SettingsExtensionItem.qml
    qml/settings/ProfilesSection.qml
    qml/settings/SettingsProfileDialog.qml
    qml/settings/PlayActionsSection.qml
    qml/settings/PlayActionsCustomizeDialog.qml
    qml/settings/StorageSection.qml
    qml/settings/SettingsITunesRemoveDialog.qml
    qml/settings/SettingsFoldersDialog.qml
    qml/settings/SettingsImportFlow.qml
)
# Slice C-S2: Settings tabs in their own files (Services, Setup, ARC, Library, Displays, Backups, About).
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/settings/ShortcutsTab.qml
    qml/settings/ClipHelper.qml
    qml/settings/ServiceAccountDialog.qml
    qml/settings/SettingsRoonOsDialog.qml
    qml/settings/ImportPreferRow.qml
    qml/settings/ImportSettingsPage.qml
    qml/settings/UnmergePage.qml
    qml/settings/GenreMappingDialog.qml
    qml/settings/GenreMappingsPage.qml
    qml/settings/SkippedFilesPage.qml
    qml/settings/BackgroundWorkDialog.qml
    qml/settings/AnalysisModeDialog.qml
    qml/settings/BackupStatus.qml
    qml/settings/EditBackupDialog.qml
    qml/settings/BackupProgressDialogs.qml
    qml/settings/RestoreItemsDialog.qml
    qml/settings/ScheduledBackupsDialog.qml
    qml/settings/UpdateCardBody.qml
    qml/settings/UpdateModeDialog.qml
    qml/settings/DeviceInfoDialog.qml
    qml/settings/RoonBridgeCards.qml
    qml/settings/AboutSection.qml
)
# Slice C-X: share link, share cards, export dialogs.
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/share/ShareCardDialog.qml
    qml/share/ShareCardForm.qml
    qml/share/ShareErrorDialog.qml
    qml/share/ExportCard.qml
    qml/share/ExportToFolderDialog.qml
    qml/share/ExportsDialog.qml
    qml/share/ShareRatingPopup.qml
    qml/share/ShareLyricsDialog.qml
    qml/share/ShareItemPicker.qml
    qml/share/ShareSites.qml
)
# Year On Record: the story, its pages and the share cards.
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/year/YearStory.qml
    qml/year/YearPage.qml
    qml/year/YearStyle.qml
    qml/year/YearText.qml
    qml/year/YearCover.qml
    qml/year/YearWall.qml
    qml/year/YearRow.qml
    qml/year/YearHero.qml
    qml/year/YearFace.qml
    qml/year/YearPending.qml
    qml/year/YearCalendar.qml
    qml/year/YearFinale.qml
    qml/year/YearMusic.qml
    qml/year/YearCard.qml
    qml/year/YearCardDialog.qml
)
# Slice C (lead): item menus, selection bar, delete, pickers, share and export.
qt_target_qml_sources(loom-kirigami QML_FILES
    qml/muse/MuseIntro.qml
)

# The QML import scan only exists to link static QML plugins. With a shared Qt there is
# nothing to link, and it warns about every KF6 QML module (Kirigami, Kirigami Addons,
# KI18n, qqc2-desktop-style) since they export no static plugin targets.
if(QT6_IS_SHARED_LIBS_BUILD)
    set_target_properties(loom-kirigami PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
endif()

qt_add_resources(loom-kirigami "kirigami_icons"
    PREFIX "/loom/icons"
    BASE ${PROJECT_SOURCE_DIR}/assets/icons
    FILES ${PROJECT_SOURCE_DIR}/assets/icons/codes.noa.Loom.svg
)

# Breeze's "audio-speakers" is full colour on scaled screens, and its symbolic one is a volume glyph at 16 px.
# KIconLoader also looks in :/icons/<theme>.
qt_add_resources(loom-kirigami "kirigami_theme_icons"
    PREFIX "/icons/hicolor/scalable/devices"
    BASE ${PROJECT_SOURCE_DIR}/assets/icons
    FILES ${PROJECT_SOURCE_DIR}/assets/icons/loom-speaker-symbolic.svg
)
# The two sites a card or a link can be shared on, and the gift of Year On Record (Breeze has none).
# KIconLoader only recolours what has its colour class, so the shared SVGs get it here instead of their fixed #222.
foreach(site mastodon bluesky)
    set(site_svg ${PROJECT_SOURCE_DIR}/assets/icons/loom-${site}-symbolic.svg)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${site_svg})
    file(READ ${site_svg} site_data)
    string(REPLACE "<path fill=\"#222\"" "<style id=\"current-color-scheme\" type=\"text/css\">.ColorScheme-Text { color: #232629 }</style><path class=\"ColorScheme-Text\" fill=\"currentColor\"" site_data "${site_data}")
    file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/icons/loom-${site}-symbolic.svg CONTENT "${site_data}" @ONLY)
endforeach()
qt_add_resources(loom-kirigami "kirigami_site_icons"
    PREFIX "/icons/hicolor/scalable/actions"
    BASE ${CMAKE_CURRENT_BINARY_DIR}/icons
    FILES ${CMAKE_CURRENT_BINARY_DIR}/icons/loom-mastodon-symbolic.svg ${CMAKE_CURRENT_BINARY_DIR}/icons/loom-bluesky-symbolic.svg
)
qt_add_resources(loom-kirigami "kirigami_own_icons"
    PREFIX "/icons/hicolor/scalable/actions"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}/icons
    FILES ${CMAKE_CURRENT_SOURCE_DIR}/icons/loom-gift-symbolic.svg
)

target_compile_definitions(loom-kirigami PRIVATE LOOM_VERSION="${PROJECT_VERSION}")
option(LOOM_KIRIGAMI_PERF "loom-kirigami: --perf page profiling hook" OFF)
if(LOOM_KIRIGAMI_PERF)
    target_compile_definitions(loom-kirigami PRIVATE LOOM_PERF=1)
endif()
if(LOOM_KIRIGAMI_TEST_INPUT)
    target_compile_definitions(loom-kirigami PRIVATE LOOM_TEST_INPUT=1)
    target_link_libraries(loom-kirigami PRIVATE Qt6::GuiPrivate)
endif()
target_link_libraries(loom-kirigami PRIVATE loom_core loom_client Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2 KF6::ConfigCore KF6::ColorScheme KF6::IconThemes)
# KI18n's QML context, set up the way KDE apps do (KLocalization::setupLocalizedContext): Kirigami Addons' controls call
# KI18n.i18n*(), and without it the KI18n singleton was made on first use, warning "QObject::installEventFilter(): Cannot
# filter events for objects in a different thread" on every page with such a control.
if(KF6I18n_FOUND AND TARGET KF6::I18nQml)
    target_compile_definitions(loom-kirigami PRIVATE LOOM_HAS_KI18NQML=1)
    target_link_libraries(loom-kirigami PRIVATE KF6::I18nQml)
endif()
if(KF6ConfigWidgets_FOUND)
    target_compile_definitions(loom-kirigami PRIVATE LOOM_HAS_KSTYLEMANAGER=1)
    target_link_libraries(loom-kirigami PRIVATE KF6::ConfigWidgets)
endif()
set_target_properties(loom-kirigami PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
target_compile_options(loom-kirigami PRIVATE -Wall -Wextra)

install(TARGETS loom-kirigami RUNTIME DESTINATION bin)
install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.LoomKirigami.desktop DESTINATION share/applications)
# "Loom ARC", the same program with --arc. It needs arcd.
if(LOOM_BUILD_ARC)
    install(FILES ${PROJECT_SOURCE_DIR}/codes.noa.LoomKirigami.Arc.desktop DESTINATION share/applications)
endif()
