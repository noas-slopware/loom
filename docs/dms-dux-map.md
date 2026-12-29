# loom-dms on dux-qml-common and dux-music

Where each part of loom-dms goes in the rebuild on branch `dux-music`. Destinations, menus, flows and texts stay Roon's; the look
comes from dux-music `a1a845c`, the widgets from dux-qml-common (`third_party/dux-qml-common`). Every part below is converted;
the right column says what it follows.

## Widgets

| Loom | becomes |
|---|---|
| `Ui` spacing, type, icon sizes, motion, state opacities | `Style` (`Ui` keeps prefs, signals, text and share helpers) |
| StyledText | `LineText`: the library's StyledText plus Loom's fixed line height, since a CJK line is 4 px taller there |
| DIcon, StateLayer, DButton, DIconButton, DToggle, DTooltip | library DIcon, StateLayer and DToggle; `LoomButton` and `LoomIconButton` are the library's DButton and DIconButton plus a trailing icon, the profile picture, a 44 px touch area on phones (`TouchArea`) and a tooltip that a click hides; `tooltipText`; `LoomTooltip` is DTooltipHost for items that aren't buttons |
| DTextField, FilterField, NumberField, TextPrompt | `LoomTextField` is the library's outlined DTextField plus `edited()` for the user's own typing only, keyboard hints and centred digits; filters and searches are DSearchField; the last three are compositions of them |
| DSlider, DSeekbar | `LoomSlider` is the library's DSlider on any range (it counts whole steps; from..to is laid on them) and leaves the value to the caller; seekbar: done, the library's M3WaveProgress in dux-music's look, Roon's waveform when there is one, with keys |
| DMenu, OptionMenu, SortButton's, TrackMenu, ProfileMenu, PresetMenu | library DMenu: `LoomMenu` adds the phone sheet, the --press hook and Tab; `ActionMenu` fills it from a list, OptionMenu from sections, the others hold library DMenuItem rows |
| DDialog, ConfirmDialog, PopupSurface | `LoomDialog` holds the library DDialog; `DialogFrame` is the same frame for a dialog with a layout of its own; both and every panel sit on `LoomPopup` (library surface, scrim, motion; bottom sheet on a phone) |
| ConnectedButtonGroup, DSplitButton | library DButtonGroup by value; `LoomSplitButton` is the library's DSplitButton with its menu |
| DChip, FocusChip, SortButton | the library has only whole chip rows (DFilterChips), so `LoomChip` and `FocusChip` are single ones in that look on its StyledButton |
| ListRow, SettingRow, ToggleRow, ChoiceRow, ChoiceField, SettingsSection, SettingsNote | `ListRow` is the library's DListRow plus click, selection and the row menu; `SettingRow` and `ToggleRow` its SettingsRow; SettingsSectionLabel as it is; `ChoiceField` has DDropdown's look over Loom's menu, since DDropdown opens a shell window and writes its own value |
| SmoothWheel | gone: DFlickable, DListView and DGridView scroll by themselves |
| CircularWavyProgress, LoadingState, Snackbar | library DCircularWavyProgress, DLoadingIndicator; dux-music Snackbar |
| CoverArt, AlbumCell, Carousel, TrackCell, PageHeader, SelectionBar | dux-music MediaArt, MediaTile, Shelf, TrackRow, PageHeader, SelectionBar, on Loom's image keys and models |
| DCheck (the library has no checkbox), StarRating, EditorialCard, SignalChip, SignalDot, LinkLine, CreditLine, WorkCard, MixCard, GenreTile, PlaylistCard, TagChipLine, TidalMark, ShareSites, SymbolicIcon, ContextTap, SelectionState, CallResultWatcher, HeaderFocus, ClipboardHelper | stay Loom's, drawn with library widgets and tokens |

Rules when converting: a control shows the Core's value and only asks for a change, and the library's buttons and
toggles never flip themselves. A DSlider writes its own `value`, so that is set through a Binding. Icon buttons name their size, since the defaults differ.

## Shell

| Loom | pattern |
|---|---|
| Main, ShellA | window, page pane and side pane as in MainWindow: `Ui.windowSurface`, `Ui.paneSurface` |
| page components in Main and ShellA | done: one file per page in `qml/routes/`, loaded by name. Main's static object tree must stay well under 524,288 objects, or Qt 6.8 crashes at startup |
| TopBar, SearchPopup | done: `WindowHeader` with the search field in the middle and Roon's popup under it; every top bar button is there, whatever the rail shows; the compositor keeps drawing the frame |
| NavRail, RailItem | done: DExpandedRail's look and motion with every Roon destination, section, playlist, sort and new menu, Settings apart at the bottom; phone: the library's DNavigationBar with Home, Search, Albums, Playlists, More (the rail as a drawer) |
| PlayerBar, VolumePopup, ZonePicker, SignalPathPopup | done: `PlayerPill` (FloatingPlayer, default) or `PlayerCard` (Settings > Appearance > Player), plus zone, volume and signal path; `PlayerBar` keeps the state and the popups for both and for the full view |
| QueuePane | done: SidePanel, beside the page and beside Now Playing; the lyrics tab stays |
| ProfileMenu, NotificationsPopup, AlertBar, ConnectionBanner, DaemonOutdatedBanner, VolumeOsd, VolumeFeedback, TrayIcon, ScrollBubble, JumpPanel | Loom's, on library surfaces |
| CoreChooser, CoreStateScreen, AccountScreen, OnboardingWizard, MessageHero | Setup/SetupView, DisconnectedState |
| new | `MiniPlayer` with `MiniQueue` (Ctrl+Shift+M: Ctrl+M is Roon's mute), a window that takes the main one's place; `KaraokeView` over Now Playing with `KaraokeLines`, on the same `LyricsClock` as the lyrics view |

## Pages

| Loom | pattern |
|---|---|
| HomePage, HomeMorePage, DiscoverPage | HomePage shelves, ContinueCard |
| AlbumPage, AlbumFacts, WorkPage, MixPage, PlaylistPage, PlaylistHead, TagPage, SmartPlaylistDialog | DetailLayout, DetailHero, TrackList |
| ArtistPage | ArtistPage hero with the artist photo background |
| AlbumsPage, AlbumGridPage, ArtistsPage, ViewAllAlbumsPage, ViewAllPage, AlbumFocusPanel, BrowserBar, Focus* | BrowsePage, BrowseList |
| TracksPage, LibraryListPage, TablePage, HistoryPage, ListenLaterPage, NugsTracksPage, FoldersPage, FolderPage | TrackList, TrackListHeaderRow, FolderEntry |
| PlaylistsPage, TagsPage, GenresGridPage, GenrePage, ServiceGenrePage | ExplorePage, TileRow |
| SearchPage | SearchPage |
| ServicePage, ServiceMorePage, ServiceShelf, NugsPage | ServiceShelfPage, Shelf |
| LiveRadioPage, RadioCategoryPage, RadioSection, RadioStationPage, StationActions | ExplorePage, DetailLayout |
| NowPlayingPage, NpFormatLine, LyricsView, LyricsLine | done: FullViewSide over the whole window (`FullControls` has its buttons), the page under it stays alive; Roon's page switcher and Loom's lyrics engine stay |
| SettingsPage, `pages/settings/`, AudioSettings | SettingsView, SettingsSidebarItem, library settings rows |
| EssentialsDeck, EssentialsAudio, DropsInfoDialog, StatsMoreDialog, ListeningDetailsDialog, ImproverDialog, LibraryEmpty, PlaceholderPage | StatsCard, EmptyState, dialogs on library DDialog |

## Dialogs, ARC, Year On Record

Every dialog in `shell/`, `shell/editors/`, `shell/muse/` and `shell/zones/` keeps its flow on library DDialog, fields and rows.
`arc/` follows the matching page above (Muse: EqualizerCard; downloads: TransferMark, TrackList). `yor/` keeps its own story
design and takes tokens, buttons and dialogs from the library.
