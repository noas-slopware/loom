# Loom terminal frontends: Roon parity (loom-tui, loom)

Status of every docs/roon-parity.md row for the TUI and the CLI (branch `terminal`; rules in
~/.local/share/loom-re/TERMINAL-BRIEF.md). Cells: `done <file:line> <token> (evidence)`, `partial ... (missing: ...)`,
`missing`, `n/a (<why it doesn't fit a terminal / a one-shot command>)`, `excluded` (Roon account, as in roon-parity.md).


## Shell: window, navigation, top bar, sidebar, alerts, connection, onboarding, keyboard

| ID | Feature | TUI | CLI |
|---|---|---|---|
| SH-01 | Window layout: sidebar + top bar + page + footer; sidebar shown permanently on large screens unless the setting `always_show_sidebar` is `hide` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-02 | Full screen toggle: F11 / Ctrl+Enter, sidebar "Enter full screen" / "Exit full screen", choosebroker "Toggle fullscreen mode" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-03 | Resolution warning when the window is smaller than the minimum | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-04 | Burn-in banner and analytics debug overlay | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-05 | Share link opens the shared page at startup | n/a (a terminal has no URL handler: roon:// links open GUI frontends through loomd `open`) | missing |
| SH-06 | Back / forward history with Ctrl+Left / Ctrl+Right | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-07 | Page restore from a saved bookmark (`GMS_restore_bookmark`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-08 | Loading / failed saved page (`component_loading_bookmark`, topbar.broo:1385) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-09 | Navigation stack survives restarts (per Core) | n/a (a terminal app starts on Now Playing each time; loomd keeps no client page) | missing |
| SH-10 | Dialog / popup stack (`$nav`, nav.broo) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-11 | Generic confirmation window (`win_confirmation`, ui.broo:1634) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-12 | Busy spinner window (`win_spinner`, ui.broo:1526) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-13 | Type-to-jump on browser pages (`setup_jumpto_keys`, `handle_jumpto_key`, `alphanav_add`, `alphanav_backspace`, `show_jumpto_feedback_panel`, `hide_jumpto_feedback_panel`, `jumpto_feedback_panel`, browser.broo:254-363, main.broo:2392-2420) | done Views.cpp:1356 k == 'J' (J in the library tabs) | missing |
| SH-14 | Scroll keys on lists, grids and page grids (`setup_scroll_key_handlers_for_list`, `setup_scroll_key_handlers_for_grid`, `setup_scroll_key_handlers_for_pagegrid`, init.broo:305-333) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-15 | TAB / ANDROIDMENU: show or hide the sidebar | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-16 | Ctrl+B: add bookmark | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-17 | Ctrl+F / BROWSERSEARCH / ANDROIDSEARCH: open search | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-18 | Ctrl+E: queue page toggle | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-19 | Ctrl+S: now playing page toggle | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-20 | Ctrl+/: DSP page toggle and DSP settings of the first endpoint | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-21 | Ctrl+Y: History | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-22 | Ctrl+, : Settings | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-23 | Ctrl+I: edit the thing on the page | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-24 | Transport keys: SPACE / MEDIAPLAYPAUSE play-pause, MEDIAPLAY, MEDIAPAUSE, ^J / MEDIAPREVIOUSTRACK / MEDIAREVERSE previous, ^K / MEDIANEXTTRACK / MEDIAFORWARD next, ^T / MEDIASTOP stop | done App.cpp:845 case 's': (Space, n, p, > <, s stops (stop {zone})) | missing |
| SH-25 | Hardware media keys and system volume keys | n/a (loomd: media keys and MPRIS are loomd's, already done for every client) | missing |
| SH-26 | Ctrl+Up / Ctrl+Down volume, Ctrl+M mute (+ volume feedback panel) | done App.cpp:904 if (e.mods & ModCtrl) {   // (Ctrl+Up / Ctrl+Down and + - m; the level shows in the line above the player) | missing |
| SH-27 | Escape | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-28 | Back/forward keys (see SH-06) and mouse / gesture buttons | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-29 | Sidebar keys 1 to 9, 0, - and ? | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-30 | Keyboard shortcuts help | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-31 | Page filter key `/` and Focus key (listed in tooltips) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-103 | Tooltips with key hints (`tooltip_with_keys`, tooltip_objects.broo) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-32 | Top bar title: click scrolls the page to the top | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-33 | Search icon and search popup with autocomplete (`popup_search`, topbar.broo:705-1100) | done Search.cpp:169 void App::searchTyped (autocomplete under the field; Roon's popup is a dropdown here (layout only)) | missing |
| SH-34 | Back button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-35 | Forward button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-36 | Refresh button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-37 | Menu (hamburger) button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-38 | Share button on album and artist pages | done Menus.cpp:201 openShareLink(k.empty() (Share... in the album and artist menus (o)) | missing |
| SH-39 | Background work state icon (spinner, paused, alert, completed) | done Views.cpp:204 "◌" + std::to_string(alerts) (the count in the tab line; F6 or a click opens the list) | missing |
| SH-40 | Notifications bell (Core messages) | done Shell.cpp:59 Messages (F7 or F10 > Messages) | missing |
| SH-41 | Bookmarks button and menu (`popup_bookmarks`, topbar.broo:1103-1135) | done Shell.cpp:245 void App::openBookmarks (F5) | missing |
| SH-42 | Add bookmark dialog (`dialog_add_bookmark`, topbar.broo:1158) | done Shell.cpp:267 void App::addBookmarkHere (bookmarkAddPage {name, page, ...}) | missing |
| SH-43 | Manage bookmarks dialog (`dialog_manage_bookmarks`, topbar.broo:1275-1385) | done Shell.cpp:301 void App::openManageBookmark (select and Delete selected: bookmarkDelete {ids}) | missing |
| SH-44 | Rename bookmark dialog (`dialog_rename_bookmark`, topbar.broo:1217) | done Shell.cpp:312 openPrompt("Rename bookmark" (bookmarkRename {id, name}) | missing |
| SH-45 | Bookmark storage: shared with the Core | done Shell.cpp:80 bookmarkOpen (kept by loomd on the Core; bookmarkOpen {id} navigates) | missing |
| SH-46 | Profile button and profile popup (`popup_profiles`, popups.broo:736; top bar `topbar_profile`, topbar.broo:685) | done Shell.cpp:203 void App::openProfileMenu (F10 > Profile; profile {id}) | missing |
| SH-47 | "Manage profiles" link in the profile popup | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-48 | Account nag in the top bar (`topbar_nag_alert`, topbar.broo:300-325) | excluded | excluded |
| SH-49 | Sidebar header (logo) and "Back to app" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-50 | Browse section: Home, Genres, streaming services, Live Radio, Listen Later, Tags, History | done Streaming.cpp:267 void App::openBrowseMenu (F8: Home, Genres, the services, Live Radio, Listen Later, Tags, History) | missing |
| SH-51 | My Library section | done Streaming.cpp:288 rows.push_back(pHead("My Lib | missing |
| SH-52 | Playlists in the sidebar: header link, list, sort menu, "New playlist..." | done Shell.cpp:185 void App::openNewPlaylistMen (Browse > Playlists with its sort menu, New playlist… in the F10 menu) | missing |
| SH-53 | Sidebar bottom bar: background work, bookmarks, notifications, settings, profile, "..." menu | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-54 | Sidebar "More" menu (`sidebar_context_menu`, home.broo:4644-4670) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-55 | "New playlist" menu (`sidebar_new_playlist_menu`, home.broo:5294-5312) | done Shell.cpp:194 New folder (New playlist, New folder; Smart playlists come from the Focus) | missing |
| SH-56 | Support dialog (`dialog_settings_help`, settings.broo:4420-4460) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-57 | Sidebar dev rows | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-58 | Sidebar auto-hide and Escape | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-59 | Playback and device alerts (`win_alert`, alerts.broo:4-8, 270-366) | done App.cpp:884 KeyF6 (F6: the alerts list) | missing |
| SH-60 | Notification bar (`win_notification`, alerts.broo:244-262) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-61 | "Undo play" toast (`win_undo_play`, alerts.broo:76-84, 367-385) | done Playback.cpp:46 void App::playFeedbackChange (toast with Undo) | missing |
| SH-62 | Added-to toasts: library, listen later, tag, playlist(s), folder, no tracks, improver, parametric EQ | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-63 | Streaming playlist sync and service limit toasts | done Shell.cpp:46 void App::alertsChanged (toasts of the alerts prop appear once as a message) | missing |
| SH-64 | Alert bar (`component_alertbar`, alertbar.broo:315-550): in-scope kinds | done Shell.cpp:55 void App::openShellMenu (alerts with their progress, in F6) | missing |
| SH-65 | Alert bar: service login and subscription errors | excluded | excluded |
| SH-66 | Background work dialog (`dialog_bgwork`, topbar.broo:1450-1990; matter.broo:4412) | done Playback.cpp:243 void App::openAlerts (F6: progress rows and the next scheduled background work text) | missing |
| SH-67 | Stale background work dialog (`dialog_background_work_stale`, topbar.broo:1833-1880) | done Playback.cpp:243 void App::openAlerts ("Background work hasn't run in 7+ days!" is an alert row) | missing |
| SH-68 | Background work info popup (`popup_bgwork_info`, topbar.broo:1987) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-69 | Notifications popup (`popup_notifications`, topbar.broo:2001-2080) | done Shell.cpp:59 Messages | missing |
| SH-70 | Message hero (`component_message_hero`, messages.broo:70-110) | done Shell.cpp:59 Messages (hero text first) | missing |
| SH-71 | Choose a Roon Server (`win_choosebroker`, login.broo:1289-1550) | done Shell.cpp:220 Choose a Roon Server (chooseCore {id}, Find Cores, an address) | missing |
| SH-72 | Need help finding your Roon Server (`win_need_help_finding_core`, login.broo:1226-1281) | done Shell.cpp:225 Make sure your Roon Server i | missing |
| SH-73 | Starting the local server (`win_starting_localserver`, login.broo:1557) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-74 | Waiting for the local server (`win_localserver_disconnected`, login.broo:1601-1662) | done Shell.cpp:220 Choose a Roon Server (F10 > Roon Server; the state shows above the player) | missing |
| SH-75 | Waiting for a remote server (`win_disconnected_broker`, login.broo:1752-2062) | done Shell.cpp:220 Choose a Roon Server | missing |
| SH-76 | Connection lost overlay (`resuming_connection`, `win_resuming_connection_info`, ui.broo:1460-1510) | done App.cpp:340 loomd went away; reconnectin | missing |
| SH-77 | Library loading, database update and load failures (`win_apploading`, login.broo:1667-1750) | done Shell.cpp:22 std::string App::statusLine (library loading, upgrading, load failures in the line above the player) | missing |
| SH-78 | Corrupt database (`win_database_is_corrupt`, login.broo:3949) | done Shell.cpp:33 The database is corrupt. | missing |
| SH-79 | Database storage unavailable (`win_database_storage_unavailable`, login.broo:3983) | done Shell.cpp:35 The database storage is unav | missing |
| SH-80 | Folder setup wizard (`win_wizard_folders`, login.broo:2068-2340) | n/a (a first-run wizard window: the same steps are Settings > Storage (Add folder) and Settings > Audio) | missing |
| SH-81 | Audio device setup wizard (`win_wizard_audio_devices`, login.broo:3582-3948) | n/a (a first-run wizard window: the same steps are Settings > Audio and the zone's Device setup) | missing |
| SH-82 | New-onboarding test dialog (`dialog_newonboarding`, login.broo:1034-1096) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-83 | iOS lock screen warning (`dialog_ios_lockscreen_warning`, settings.broo:2430-2455) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-84 | Drop files or folders on the window (`ev_drag_drop_newfiles_cb`, `ev_drag_drop_newdir_cb`, `win_dragdrop`) | n/a (drag and drop) | missing |
| SH-85 | Duplicate files found (`win_import_dups`, import.broo:295-410) | missing | missing |
| SH-86 | Import location picker (`importlocation_picker`, import.broo:190-290) | done Settings.cpp:272 Import location (Settings > Storage) | missing |
| SH-87 | Systray / taskbar labels | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-88 | Other host labels | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-89 | App menu entries "About" and "Help" (init.broo:338-348) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-90 | Album documents picker (`popup_document_picker`, albumdetails.broo:1481-1510, opened at 4194) | n/a (opens a PDF or file in an external viewer: nothing may leave the terminal) | missing |
| SH-91 | Matter menu shells (`profile_menu`, `matter_dropdown_menu`, `sidebar_context_menu`, `sidebar_new_playlist_menu`, matter.broo:4137, 4370) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-92 | Connection and startup help links | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-93 | Sidebar and support links | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-94 | Alerts and messages | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-95 | Storage and library help | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-96 | Audio, DSP and zone help | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-97 | Settings: mobile, about, legal, changelog | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-98 | Metadata and art help | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-99 | Account, trial and billing links | excluded | excluded |
| SH-100 | Roon account login, sign-up, nucleus activation, terms, license, membership | excluded | excluded |
| SH-101 | Streaming and scrobbling service sign-in | excluded | excluded |
| SH-102 | Dev and test windows | n/a (loomd: n/a) | n/a (loomd: n/a) |

## Home, Discover, Listen Later, History

| ID | Feature | TUI | CLI |
|---|---|---|---|
| HM-01 | Greeting | done Browse.cpp:236 (greeting line is the first row of Browse > Home) | missing |
| HM-02 | Library count tiles | done Home.cpp:61 albums, " + std::to_string(j (Library row on Home; Enter opens My Albums) | missing |
| HM-03 | Discover tile | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-04 | Recent activity card and Played / Added tabs (`component_recents_tabs`, home.broo:164) | done Browse.cpp:237 (Played and Added are two sections, not tabs; mock: loadHome) | missing |
| HM-05 | Recent activity item kinds and actions | done Browse.cpp:262 Every kind of RecentItem (home.recents played and added: album, show, track, artist, work, playlist, tag, station, genre; Enter opens or plays) | missing |
| HM-06 | Recent activity MORE (view all) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-07 | Listen Later card on Home | done Home.cpp:63 action("Listen Later" (count; Enter opens Listen Later) | missing |
| HM-08 | Listen Later card: view all | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-09 | Daily Picks hero | done Home.cpp:67 Your Daily Picks ( (Home rows from home.dailyPicksBoxes; Enter opens them) | missing |
| HM-10 | Daily Picks box templates and reason lines | done Home.cpp:148 void App::openDailyPicks (Core's reason line, the seed, "New release today" lines) | missing |
| HM-11 | Daily Picks paging | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-12 | Daily Picks view all (`component_view_all_daily_picks`, dailypicksviewall.broo:9) | done Home.cpp:148 void App::openDailyPicks (the view-all page: every box with its albums) | missing |
| HM-13 | Daily Picks day rollover | done Home.cpp:148 void App::openDailyPicks (loomd reloads Home at local midnight; the rows follow the prop) | missing |
| HM-14 | Daily Picks debug lines | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-15 | New releases for you card (`component_new_releases_for_you_tabs`, home.broo:488) | done Browse.cpp:266 New releases for you ("New releases for you" and "New singles for you" are two sections instead of tabs) | missing |
| HM-16 | New releases sort dropdown (`component_new_releases_for_you_dropdown`, home.broo:510) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-17 | New releases empty text | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-18 | New releases MORE | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-19 | Your Daily Mixes | done Browse.cpp:239  | missing |
| HM-20 | Daily mix tile: play and menu | done Browse.cpp:595 k == 'i' && jstr(row, "kind" (Enter plays (playHome {kind mix}), i opens the mix page, M the menu) | missing |
| HM-21 | Playlists by Roon | done Browse.cpp:242 (Enter plays: playHome kind playlist) | missing |
| HM-22 | Recent listening card | done Home.cpp:82 Recent listening: | missing |
| HM-23 | Calendar day / week click: listening details | done Home.cpp:164 void App::openListeningDetai (a week of the calendar; mock: listeningDetails {first, last}) | missing |
| HM-24 | What you've been listening to: period dropdown | done Home.cpp:79 Period: (Enter cycles week, month, year, all time: setSetting homeStatsPeriod) | missing |
| HM-25 | Genres donut and legend | done Home.cpp:83 Json{{"_header", "Genres"}} (the donut as a list with minutes (the picture is n/a); "Other" slice from loomd) | missing |
| HM-26 | Genre legend entries are links | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-27 | Your top artists card | done Home.cpp:87 Your top artists | missing |
| HM-28 | Your top releases card | done Home.cpp:95 Your top releases | missing |
| HM-29 | MORE on the three stats cards | done Home.cpp:86 MORE: top genres (MORE rows; mock: homeStatsMore {kind genres, period week}) | missing |
| HM-30 | Radio card: Recent / Local | done Browse.cpp:270 Recently played stations (Recent and Local are both shown, in Roon's default order) | missing |
| HM-31 | Qobuz Playlists shelf | done Home.cpp:42 GetAllEditorPickPlaylists (shelf {service qobuz, count 30}, while signed in) | missing |
| HM-32 | TIDAL Playlists shelf | done Home.cpp:42 GetRecommendedPlaylists (shelf {service tidal, count 30}; mock: shelf) | missing |
| HM-33 | Your recent artists | done Browse.cpp:246  | missing |
| HM-34 | Genres for you | done Browse.cpp:247 (Enter opens the genre: openGenre, genreAlbums) | missing |
| HM-35 | Recommended artists | done Browse.cpp:248  | missing |
| HM-36 | Featured covered performer | done Home.cpp:106 Json{{"_header", s(f, "label (Performing the music of ...: Play tracks) | missing |
| HM-37 | Featured collaboration | done Home.cpp:106 Json{{"_header", s(f, "label (Collaborators ...: Play tracks (playSelection)) | missing |
| HM-38 | Dismiss from this list | done Home.cpp:34 void App::homeExtras (Dismiss from this list is an item-menu entry (dismissRecommendations); M on an album) | missing |
| HM-39 | Home empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-40 | "Needs an update" banner | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-41 | Select Home cells | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-42 | Home reload triggers and scroll restore | n/a (scroll restore is window state; Home reloads itself when loomd pushes the prop) | missing |
| HM-43 | Home MORE page | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-44 | Service sign-up promos on an empty Home | excluded | excluded |
| HM-45 | Listening details dialog (`dialog_profile_listening_details`) | done Home.cpp:180 Listening details | missing |
| HM-46 | Top genres dialog (`dialog_profile_stats_top_genres`) | done Home.cpp:204 "Your top genres" | missing |
| HM-47 | Top artists dialog (`dialog_profile_stats_top_performers`) | done Home.cpp:87 "Your top artists" | missing |
| HM-48 | Top releases dialog (`dialog_profile_stats_top_albums`) | done Home.cpp:95 "Your top releases" | missing |
| HM-49 | Discover page and data | done Home.cpp:240 void App::openDiscover (mock: discoverLoad) | missing |
| HM-50 | Box kinds and their captions | done Home.cpp:255 {"mainPerformers", "Featured (Roon's captions come from loomd) | missing |
| HM-51 | Discover box actions | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-52 | "Unavailable" boxes | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-53 | Discover empty state and Add Music | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-54 | Discover reload (^R) | done Home.cpp:287 e.key == 'R' (R in Discover: discoverLoad again) | missing |
| HM-55 | Version-incompatible banner | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-56 | Discover view-all grid (`component_view_all_discover`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-57 | Explore genre view-all (`component_view_all_explore_genre`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-58 | Listen Later page header and counts | done Browse.cpp:399 (count line; mock: loadList listenlater) | missing |
| HM-59 | Listen Later empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-60 | Listen Later row | done Browse.cpp:235 "✓ " (played mark and the menu) | missing |
| HM-61 | Page menu: Mark all as unplayed | done Browse.cpp:496 (key u; mock: listenLaterMarkAllUnplayed) | missing |
| HM-62 | Page menu: Clear all played | done Browse.cpp:500 (key x; mock: listenLaterClearPlayed) | missing |
| HM-63 | Page menu test entries | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-64 | Played section marker and jumps | partial Browse.cpp:262 (missing: jump between the sections) (played items sit under a Played marker, dimmed with a check) | missing |
| HM-65 | Filter box | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-66 | Listen Later preferences dialog (`dialog_listen_later_preferences`, settings.broo:6334) | done Settings.cpp:125 Customize when items are mar (Settings > General; listenLaterThreshold) | missing |
| HM-67 | Settings rows for Listen Later | done Settings.cpp:123 Show Listen Later on Home | missing |
| HM-68 | Select items and bulk actions | missing | missing |
| HM-69 | Add to Listen Later (from items) | done Menus.cpp:142 "removeListenLater" (the Add to Listen Later tile of every item menu) | missing |
| HM-70 | History page title and count | done Browse.cpp:392 (count line) | missing |
| HM-71 | History columns | partial Browse.cpp:173 (missing: format and length columns) (track, artist, album and when it was played) | missing |
| HM-72 | Relative play times | done Browse.cpp:204 (loomd's section and time, e.g. Today 5:29 AM) | missing |
| HM-73 | History row click | done Browse.cpp:295 (Enter plays the track; mock: trackAction now) | missing |
| HM-74 | History row ⋯ menu | done Views.cpp:1629 m_browseTab == 1 ? "track" (M on a History row (context history)) | missing |
| HM-75 | History filter | done Browse.cpp:478 (key /; mock: browserView {page: history, view: {filter: foo}}) | missing |
| HM-76 | History select, select all, select none | done Select.cpp:39 set("library:history" (v marks, ^A all, Esc none on History) | missing |
| HM-77 | History editor dialog (`dialog_edit_history`, edit.broo:5133) | done Editors.cpp:405 void App::openHistoryEditor (e with marked rows) | missing |
| HM-78 | Delete plays | done Editors.cpp:426 historyDelete (Delete plays, with Roon's confirm) | missing |
| HM-79 | Move plays (`dialog_move_plays`, matter.broo:4412) | done Editors.cpp:417 historyMove (Move plays to another profile) | missing |

## Library browsers and Focus

| ID | Feature | TUI | CLI |
|---|---|---|---|
| LB-01 | Focus toggle | done Focus.cpp:38 void App::openFocus (F on a library tab; watchFocus {page, on}) | missing |
| LB-02 | Favorites heart | done Views.cpp:1336 (key *; mock: browserView {page: composers, view: {favorites: true}}; Albums send setProp albumsView) | missing |
| LB-03 | Applied Focus chips | done Focus.cpp:45 Clear Focus (applied values are ticked, the count is on the first row) | missing |
| LB-04 | Create Smart Playlist | done Focus.cpp:51 createSmartPlaylist (Create Smart Playlist…) | missing |
| LB-05 | Sort dropdown and direction | done Browse.cpp:130 (key o: sortOptionsAll menu, choosing the current one flips; mock: chooseSort {page: genres, key: name}) | missing |
| LB-06 | Text filter | done App.cpp:638 (key /; setProp albumsView filter) | missing |
| LB-07 | Empty results while narrowed | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-08 | Select all and none | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-09 | Type to jump (alpha navigation) | done Views.cpp:1356 k == 'J' (J: browserJump {page, text}; "You can't quick jump using this sort method." from loomd) | missing |
| LB-10 | Play everything in view (Loom addition) | done Browse.cpp:154 (key V: Play now, Shuffle, Add next, Queue, Start radio; playBrowserView / playAlbumsView) | missing |
| LB-11 | Column header menu (`menu_focus_column_dropdown`) | n/a (a table column menu: the Focus panel (F) lists every column) | missing |
| LB-12 | Pin a column | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-13 | Panel paging and loading | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-14 | Genres column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Genres: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-15 | Release date column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Release date: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-16 | Year range dialog (`menu_focus_year`) | n/a (a histogram plot: the Focus panel has the decades as rows and a range prompt) | missing |
| LB-17 | People, labels and places columns | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (People, labels and places: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-18 | Most played column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Most played: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-19 | Played in the last column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Played in the last: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-20 | Rating column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Rating: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-21 | Added in the last column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Added in the last: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-22 | Import-date dialog (`menu_focus_added`) | n/a (a heat-map calendar: the Focus panel has "Added in the last" as rows and a range prompt) | missing |
| LB-23 | Album type column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Album type: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-24 | Other column | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Other: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-25 | Format, Sample rate, Bit depth, Channel layout columns | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Format, Sample rate, Bit depth, Channel layout: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-26 | List dialogs for people, places and genres | done Focus.cpp:135 void App::openFocusMore (View more…: the whole list of a column) | missing |
| LB-27 | Inspector columns (Albums) | done Focus.cpp:85 jstr(v, "kind") == "range" (range columns: minimum and maximum prompts) | missing |
| LB-28 | Number range popup (`menu_focus_inspector_number`) | done Focus.cpp:87 " minimum" | missing |
| LB-29 | Tags picker (`menu_focus_tags`, `menu_focus_performer_tags`, `menu_focus_composer_tags`) | done Focus.cpp:69 jstr(c, "more") == "remote" (Tags: View more…, focusMore {column}) | missing |
| LB-30 | Focus state is remembered | done Focus.cpp:21 Json App::focusView (the Focus is part of the view loomd keeps (albumsView / browserViews)) | missing |
| LB-31 | Details-page mini focus (`dialog_minifocus`, `dialog_minifocus_list`, `menu_focus_dropdown`, `menu_focus_quality_dropdown`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-32 | Title and counts | done Views.cpp:497 (tab label with the count) | missing |
| LB-33 | Album grid (the only view mode) | done Views.cpp:574 (cover grid) | missing |
| LB-34 | Sort options | done Browse.cpp:130 (Albums: page albums) | missing |
| LB-35 | Random sort and "Randomize again" | done Browse.cpp:171 chooseSort (o: picking Random again reshuffles (loomd flips the seed)) | missing |
| LB-36 | Random-sort launch tip (`popup_random_sort_albums_tip`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-37 | Settings that reorder the list | missing | missing |
| LB-38 | Offline storage and empty library | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-39 | Mini-focus and smart-playlist editor dialogs (`dialog_albumbrowser_minifocus`, `dialog_smartplaylist_editor_album`) | done Focus.cpp:38 void App::openFocus (the Focus panel is the mini-focus; Create Smart Playlist…) | missing |
| LB-40 | Title and counts | done Views.cpp:497 (tab label with the count) | missing |
| LB-41 | Artist grid | done Views.cpp:646 (list with photos where the terminal draws them) | missing |
| LB-42 | Sort options | done Browse.cpp:130 (Artists: page artists) | missing |
| LB-43 | Focus columns on Artists | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Artists columns: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-44 | Mini-focus dialog (`dialog_artistbrowser_minifocus`) | done Focus.cpp:38 void App::openFocus (the same panel for Artists) | missing |
| LB-45 | Artist ordering preference | missing | missing |
| LB-46 | Title, count and classical switch | done Views.cpp:1344 k == 'c' && (m_libTab == 3 / (c: classical only; setSetting composersClassicalOnly (Composers), browserView works classical) | missing |
| LB-47 | Sort options | done Browse.cpp:130 (Composers: page composers) | missing |
| LB-48 | Focus columns on Composers | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Composers columns: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-49 | Empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-50 | Mini-focus dialog (`dialog_composerbrowser_minifocus`) | done Focus.cpp:38 void App::openFocus (the same panel for Composers) | missing |
| LB-51 | Composer ordering preference | missing | missing |
| LB-52 | Title and counts | done Views.cpp:497 (tab label with the count) | missing |
| LB-53 | Table and default columns | n/a (a table column chooser: the terminal table has fixed columns that fit 80 columns) | missing |
| LB-54 | Column chooser (gear) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-55 | Sort by header click | done Browse.cpp:130 (the sort menu (key o) instead of header clicks; Tracks: page tracks) | missing |
| LB-56 | Per-column text filters | n/a (a table header filter: / filters the whole list) | missing |
| LB-57 | Resize columns | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-58 | Row contents and in-row actions | missing | missing |
| LB-59 | Tracks Focus columns | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Tracks columns: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-60 | Track smart-playlist editor (`dialog_trackfocus`, `dialog_smartplaylist_editor_track`) | done Focus.cpp:50 a["page"] = "tracks" (createSmartPlaylist {name, page tracks}) | missing |
| LB-61 | Phone track list (`component_phone_track_browser`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-62 | Offline storage and empty library | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-63 | Type to jump and Select all | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-64 | Title, count and classical switch | done Views.cpp:1344 k == 'c' && (m_libTab == 3 / | missing |
| LB-65 | Table, columns and gear | n/a (a table column chooser (the gear): fixed columns that fit 80 columns) | missing |
| LB-66 | Sort by header click | done Browse.cpp:130 (Compositions: page works) | missing |
| LB-67 | Per-column text filters | n/a (a table header filter: / filters the whole list) | missing |
| LB-68 | Compositions Focus columns | done Focus.cpp:66 rows.push_back(pHead(s(c, "t (Compositions columns: a column of loomd's focusColumns drawn as values with counts; mock: setProp albumsView {focus [...]}) | missing |
| LB-69 | Work mini-focus dialog (`dialog_workfocus`) | done Focus.cpp:38 void App::openFocus (the same panel for Compositions) | missing |
| LB-70 | Phone composition list (`component_phone_work_browser`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-71 | Title | done Browse.cpp:36 (title and count line; mock: loadList genres) | missing |
| LB-72 | Tile grid | done Browse.cpp:36 (a list of genre and albums count instead of tiles) | missing |
| LB-73 | Sort | done Browse.cpp:130 (Genres: mock chooseSort {page: genres, key: name}) | missing |
| LB-74 | Text filter | done Browse.cpp:478 (key /; browserView genres filter) | missing |
| LB-75 | Empty and loading states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-76 | Select all and none | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-77 | Qobuz genre menu (`menu_qobuz_genres`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-78 | Header | done Pages.cpp:552 rows.push_back(pHead(s(g, "n (genre info (i in the genre page)) | missing |
| LB-79 | Description | done Pages.cpp:555 addWrapped(rows, jstr(g, "de | missing |
| LB-80 | Library tiles (`genre_library`) | missing | missing |
| LB-81 | New releases, recommended (`genre_nrfy`, `genre_recommended`) | missing | missing |
| LB-82 | Top composers and notable compositions (`genre_composers`, `genre_compositions`) | done Pages.cpp:560 "Top composers", jget(g, "to (top composers and the notable compositions by form) | missing |
| LB-83 | Stations (`genre_stations`) | missing | missing |
| LB-84 | Subgenres header and sort | done Pages.cpp:566 Subgenres (sorted by (subgenreOrder is Settings > General) | missing |
| LB-85 | Genre not found | done Pages.cpp:557 Genre not found | missing |
| LB-86 | Play genre (Loom addition) | done Browse.cpp:355 (keys P N Q S, V menu; mock: playGenre {name: Pop, how: now} and shuffle) | missing |
| LB-87 | Title and owner dropdown | done Editors.cpp:378 void App::openTagEditor (Owner menu: setTagOwner) | missing |
| LB-88 | Sort | done Browse.cpp:130 (Tags: page tags) | missing |
| LB-89 | Filter and "/" | missing | missing |
| LB-90 | Tag grid and select | partial Browse.cpp:37 (missing: select, New tag, owner dropdown) (list; Enter opens a tag: mock openTag {id: k0}, rows of list:tagItems; playTag on P N Q S) | missing |
| LB-91 | Empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-92 | New tag (`popup_create_tag`) | done Browse.cpp:538 New tag (c on the Tags tab: createTag) | missing |
| LB-93 | Title, folder name and counts | done Pages.cpp:573 void App::openPlaylistFolder (F on the Playlists tab: folder names and counts) | missing |
| LB-94 | Folder tiles and navigation | done Pages.cpp:573 void App::openPlaylistFolder (Enter opens a folder) | missing |
| LB-95 | Sort options | missing | missing |
| LB-96 | Filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-97 | New menu (`folder_add_menu`) | done Pages.cpp:576 New folder… (createPlaylistFolder; New playlist is c, Smart Playlist is in the Focus) | missing |
| LB-98 | Folder menu (`folder_menu`) | done Pages.cpp:516 Rename… (M: Rename, Move, Delete) | missing |
| LB-99 | New or rename folder dialog (`dialog_new_folder_or_rename`, desktopplaylistbrowser.broo:457) | done Pages.cpp:615 renamePlaylistFolder | missing |
| LB-100 | Delete folder dialog (`dialog_delete_folder`, desktopplaylistbrowser.broo:540) | done Pages.cpp:628 deletePlaylistFolder | missing |
| LB-101 | Move folder dialog (`dialog_move_folders`, desktopplaylistbrowser.broo:775) | done Pages.cpp:619 playlistFolderMove | missing |
| LB-102 | Move or copy a playlist (`dialog_playlist_folder_browser`, desktopplaylistbrowser.broo:684) | done Menus.cpp:260 id == "move" // id == "copy" | missing |
| LB-103 | Playlist rows | done Browse.cpp:38 (title, subtitle, sort; Enter: mock openPlaylist {oid}) | missing |
| LB-104 | Empty and error states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-105 | Service-folder sign-in errors | excluded | excluded |
| LB-106 | Old playlist browser (`component_playlist_browser`, `playlistbrowser_old`) | n/a (the old playlist browser is a legacy layout, the new one is LB-93 on) | missing |
| LB-107 | Pick the kind (`popup_initialize_playlist_smart`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-108 | Name and create (`popup_create_playlist_smart`) | done Focus.cpp:51 createSmartPlaylist | missing |
| LB-109 | Edit an existing smart playlist's focus (`dialog_playlist_edit_playlist_tag`) | missing | missing |
| LB-110 | Details-page columns menu (`playlist_spreadsheet_menu`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-111 | Top level: title and sections | done Pages.cpp:638 void App::openFolders (d in the Library; mock: loadList folders) | missing |
| LB-112 | Folder page header and breadcrumbs | done Pages.cpp:665 rows.push_back(pItem("Up" (path in the header, Up) | missing |
| LB-113 | Counts line | done Pages.cpp:654 s(fi, "countText") ("N folders · N files") | missing |
| LB-114 | Filter | done Pages.cpp:658 Filter… (openFolder {location, path, filter}) | missing |
| LB-115 | Sort options (list header / phone dropdown) | missing | missing |
| LB-116 | Column chooser (`folderbrowser_spreadsheet_menu`) | n/a (a table column chooser: fixed columns that fit 80 columns) | missing |
| LB-117 | Row kinds | done Pages.cpp:696 kind == "skipped" (folders, tracks, images and documents, skipped files) | missing |
| LB-118 | Skipped-file reasons | done Pages.cpp:697 s(row, "reasonText") (Roon's red reason lines from loomd) | missing |
| LB-119 | Open file and image viewer (`dialog_image_viewer`) | n/a (zoomable image viewer window: pictures only where Images.cpp already draws them) | missing |
| LB-120 | Select, play and keys | done Pages.cpp:675 Play this folder (playFolder {how}, Enter plays a track, M the menu) | missing |
| LB-121 | Phone folder list (`component_phone_folder_browser`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-122 | Generic inspector dialog (`menu_focus_inspector`, focus.broo:958) | done Focus.cpp:85 jstr(v, "kind") == "range" (range columns (the inspector): minimum and maximum prompts) | missing |
| LB-123 | Scrolling list shell (`dynamiclist.broo`) | n/a (a pixel scroller shell: lists scroll with j/k, PgUp/PgDn and the wheel) | missing |
| LB-124 | Page memory and bookmarks | n/a (loomd: n/a) | n/a (loomd: n/a) |

## Detail pages: album, artist, composition, tag, playlist, mix, label

| ID | Feature | TUI | CLI |
|---|---|---|---|
| DT-01 | Load, loading, error and deleted states | done Views.cpp:908 statusText (album / artist show loomd's statusText; mock: openAlbum) | missing |
| DT-02 | Cover image, opens the image gallery | n/a (image gallery window is pixel UI; the cover is drawn by Images.cpp) | missing |
| DT-03 | Title, copy to clipboard | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-04 | Artist links and release date line | done Views.cpp:938 m_screen.text(tx, y++, meta, (artist link (A, click) and the date line) | missing |
| DT-05 | Header play buttons | done Views.cpp:1491 (keys P N Q S R on the album page) | missing |
| DT-06 | "Add to Library" button | done Pages.cpp:138 pItem("Add to Library" (album info panel (i); itemAction addLibrary) | missing |
| DT-07 | Heart (favorite / ban) | done Pages.cpp:128 pToggle("Favorite", jbool(a, (album info panel; ban is the menu entry) | missing |
| DT-08 | Listen later toggle | done Pages.cpp:131 pToggle("Listen Later", jboo (album info panel; removeListenLater / itemAction listenLater) | missing |
| DT-09 | "More" menu button | done Views.cpp:1516 k == 'o') {   // the album's (o on the album page: itemMenu {kind album, oid ""}) | missing |
| DT-10 | Metadata block: Length, Type, Format, Dynamic range, Version, Released, Recorded, Added | done Pages.cpp:94 rows.push_back(pField("Lengt (album info panel (i): Length, Type, Format, Dynamic range, Version, Released, Recorded, Added; mock: album info) | missing |
| DT-11 | Rating stars and Pick badge | done Pages.cpp:141 pItem("Rating", mine (half stars menu: albumRating {oid, stars}; Pick toggle: albumPick) | missing |
| DT-12 | Unidentified and Duplicate flags | done Pages.cpp:122 pText("Unidentified" (Unidentified and Duplicate lines in the info panel) | missing |
| DT-13 | Images and PDFs links | n/a (images and PDFs open in a viewer; the info panel shows their count) | missing |
| DT-14 | Review / show notes text | done Pages.cpp:164 rows.push_back(pHead("Review (album info panel, Roon's text) | missing |
| DT-15 | Review source selector | done Pages.cpp:166 const std::string src = (one block per source, labelled with the source and language) | missing |
| DT-16 | "Mentioned in this review" | done Pages.cpp:171 Mentioned in this review (rows open the album or artist) | missing |
| DT-17 | Genre and tag chips | done Pages.cpp:159 addChips(rows, "Genre", jget (genre and tag rows open the genre / tag page) | missing |
| DT-18 | Tabs | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-19 | Track filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-20 | Focus panel (^G) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-21 | Disc header and disc actions | missing | missing |
| DT-22 | Track row: number, title, state marks | done Views.cpp:983 marks += "⊘" (number, title, heart, pick, banned, hidden, listen later and unavailable marks) | missing |
| DT-23 | Track credit info lines and playlists/tags | done Views.cpp:949 "Composed by", "composedBy" (credit line of the selected track under the list) | missing |
| DT-24 | Track row right side | done Views.cpp:996 m_screen.field(lenX, list.y  (length; plays in the credit line) | missing |
| DT-25 | Track click, play from here, selection | partial Views.cpp:990 (missing: selection) (Enter plays from the track) | missing |
| DT-26 | Scroll ruler and disc flag | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-27 | Credits tab | done Pages.cpp:188 void App::openAlbumCredits (c on the album page: credits grouped by section, rows open the artist) | missing |
| DT-28 | Credit role click goes to the label browser | missing | missing |
| DT-29 | Versions tab | done Pages.cpp:210 void App::openAlbumVersions (info panel > Other versions: primary / currently viewing marks) | missing |
| DT-30 | Library version row menu | done Pages.cpp:230 Make primary (row menu: versionsMakePrimary, versionsRemove, addLibrary) | missing |
| DT-31 | "View complete album on" banners | done Pages.cpp:151 jget(a, "completeAlbum") (openStreamingAlbum {service, id}) | missing |
| DT-32 | Sections under the track list | done Pages.cpp:181 More from " (info panel: more from the artist, similar artists, Explore (genre)) | missing |
| DT-33 | Quality, source and length labels | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-34 | `album_performers_menu` (artist chooser popup) | done Views.cpp:1530 openMenu("Go to" (A with several artists opens a chooser) | missing |
| DT-35 | Album gallery (`dialog_album_gallery`) | n/a (pictures only where Images.cpp already draws them (covers, artist photos): no gallery) | missing |
| DT-36 | Full-screen image (`dialog_album_fullscreen`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-37 | Image info popup (`popup_image_info`) | n/a (image info popup belongs to the gallery window, DT-02) | missing |
| DT-38 | Document picker (`popup_document_picker`) | n/a (opens a PDF or file in an external viewer: nothing may leave the terminal) | missing |
| DT-39 | Disc cover dialog (`dialog_disc_cover`) | n/a (pictures only where Images.cpp already draws them: no disc cover dialog) | missing |
| DT-40 | Big image dialog (`bigger_image_dialog`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-41 | Disc versions dialog (`dialog_disc_versions`) | missing | missing |
| DT-42 | Track credits window (`win_track_credits`) | done Menus.cpp:376 void App::openTextSheet (credits sheet from trackAction credits) | missing |
| DT-43 | Track credits menu (`menu_track_credits`) | missing | missing |
| DT-44 | Credited-on listing dialog (`dialog_credits_track_listing`) | missing | missing |
| DT-45 | Rating menu (`menu_albumdetails_rating`) | done Pages.cpp:146 openMenu("Rating" (half-star menu) | missing |
| DT-46 | Track info dialog (`dialog_extended_track_info`) | done Menus.cpp:389 else if (kind == "info") (file info sheet (itemAction fileInfo)) | missing |
| DT-47 | Lyrics window (`win_lyrics`) | done Menus.cpp:385 if (kind == "lyrics") { (lyrics sheet (trackAction lyrics), with the LyricFind credit) | missing |
| DT-48 | Load, loading, error and deleted states | done Views.cpp:1049 Loading artist... (statusText of the artist) | missing |
| DT-49 | Photo header, name, native name | done Pages.cpp:285 nativeName (info panel head: name and native name) | missing |
| DT-50 | "Improve this photo" / "Add a photo" / photo credit | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-51 | Header buttons: play, heart, listen later, More | done Views.cpp:1550 k == 'o') {   // the artist' (P S R play, o menu, info panel toggles for heart and Listen Later) | missing |
| DT-52 | Tabs | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-53 | Biography | done Pages.cpp:299 rows.push_back(pHead("Biogra (bio text per source; not driven: the snapshot has no bio) | missing |
| DT-54 | Facts: born, died, also known as, around the web, relatives | done Pages.cpp:291 fact("Born" (born (aged), died, also known as, from, country, relatives, members, links) | missing |
| DT-55 | Genre and tag chips | done Pages.cpp:321 addChips(rows, "Tag", jget(a (genre and tag rows) | missing |
| DT-56 | Overview: albums in my library | done Views.cpp:1022 for (const char *field : {"l (library groups, then the discography groups, on the artist page) | missing |
| DT-57 | Top tracks strip | done Views.cpp:1015 Top tracks in my library by (popular tracks, then the library's top tracks) | missing |
| DT-58 | Top tracks "view all" page (`component_artist_toptracks`) | done Views.cpp:1015 Top tracks in my library by (the page lists every top track) | missing |
| DT-59 | `menu_artist_view_all` | missing | missing |
| DT-60 | Recommended / latest / appearances albums | done Pages.cpp:343 "Recommended", jget(ar, "rec (recommended, latest, new releases, appears on) | missing |
| DT-61 | Featured collaboration and "Performing the music of" strips | done Pages.cpp:336 Featured collaboration (featured collaboration and "Performing the music of") | missing |
| DT-62 | People strips | done Pages.cpp:326 addStrip(rows, "Members" (members, member of, relatives) | missing |
| DT-63 | "In their prime" (`component_view_all_in_their_prime`) | done Pages.cpp:330 In their prime (heyday strip) | missing |
| DT-64 | Composer: top performers, conductors, ensembles | done Pages.cpp:340 "Top conductors", jget(ar, " (top conductors and performers) | missing |
| DT-65 | Related artists (`component_view_all_related_artists`) | done Pages.cpp:324 jget(ar, "related") (related artists rows with Roon's headings) | missing |
| DT-66 | Concerts | missing | missing |
| DT-67 | Shows tab (nugs releases) | missing | missing |
| DT-68 | Discography tab: albums view | missing | missing |
| DT-69 | Discography tab: recordings view | missing | missing |
| DT-70 | Compositions tab | missing | missing |
| DT-71 | All albums page (`component_all_albums`) | missing | missing |
| DT-72 | All album versions page (`component_all_albumversions`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-73 | Generic view-all page (`component_view_all_generic`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-74 | Other view-all pages | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-75 | Essentials strip (Drops) | n/a (Essentials clips are audio cards: no audio stack in a terminal) | missing |
| DT-76 | Hide / show Essentials | done Pages.cpp:319 Show Essentials for this art (essentialsHide {hidden}) | missing |
| DT-77 | Essentials deck player (`essentials_hero`, `essentials_sheet`) | n/a (audio the client would play (Essentials deck clips): a terminal has no audio stack) | missing |
| DT-78 | Card menu (`menu_essentials_card`) | n/a (Essentials clips are audio cards: no audio stack in a terminal) | missing |
| DT-79 | Muted and retry overlays | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-80 | Drops info dialog (`dialog_drops_info`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-81 | Drops create dialog (`dialog_drops_create`) and strings | excluded | excluded |
| DT-82 | Drops license report (`dialog_drops_license_report`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-83 | Drops web view PoC (`dialog_drops_webview`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-84 | Drops modal PoC (`dialog_drops_modal`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-85 | Drops lifecycle PoC (`dialog_drops_lifecycle`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-86 | Artist picker popup (`popup_artist_picker`) | missing | missing |
| DT-87 | Performer bio selector (`menu_performer_bio_selector`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-88 | Load, loading and error states | missing | missing |
| DT-89 | Title, dates, composers, copy title | done Pages.cpp:371 rows.push_back(pHead(s(w, "t (title, composers, year) | missing |
| DT-90 | Recording count link and facts line | done Pages.cpp:388 recordings") == 1 ? " record (recording count and facts line) | missing |
| DT-91 | Header buttons: play, heart, More | done Pages.cpp:392 pItem("More..." (P N Q S play keys, Favorite, More; mock: openWork) | missing |
| DT-92 | Tags on the composition | done Pages.cpp:402 pItem("Tag: " + s(t, "name") (tag rows) | missing |
| DT-93 | Description, sources, parts | done Pages.cpp:396 About this composition (text sources, blurb, parts) | missing |
| DT-94 | Top performers, conductors, ensembles | done Pages.cpp:405 "Top ensembles" (top performers, conductors, ensembles) | missing |
| DT-95 | More of the same form | done Pages.cpp:408 "More " + s(more, "title") (moreForm strip) | missing |
| DT-96 | Recordings / albums list header | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-97 | Recordings toolbar: view, sort, filters | missing | missing |
| DT-98 | Recording row | done Pages.cpp:424 "playRecording" (Enter plays the recording, M its menu (itemMenu kind performance)) | missing |
| DT-99 | Albums list rows | missing | missing |
| DT-100 | Load and not-found state | missing | missing |
| DT-101 | Header: mosaic, name, counts | done Pages.cpp:504 countsText (tag info panel (i in the tag page)) | missing |
| DT-102 | Header buttons: play and More | done Browse.cpp:548 k == 'o' && drill (V plays, o opens the item menu of the tag / playlist / genre) | missing |
| DT-103 | Items by kind | missing | missing |
| DT-104 | Filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-105 | "View all" menu (`menu_view_all_tag`) | done Pages.cpp:509 in this tag ("View all ..." rows) | missing |
| DT-106 | Remove from tag, owner, empty states | done Views.cpp:1638 hint["tagOid"] (M on a tag row passes tagOid, so Remove from tag is there) | missing |
| DT-107 | Load, deleted and error states | missing | missing |
| DT-108 | Cover (mosaic or custom image) | n/a (a cover mosaic is a picture; the playlist header lists its counts) | missing |
| DT-109 | Header: name, counts, length, service icon | done Pages.cpp:529 rows.push_back(pHead(s(pi, " (playlist info panel: name, counts, length, type) | missing |
| DT-110 | Folder link | done Pages.cpp:534 pField("Folder" (the playlist's folder is on its info panel; F on the Playlists tab lists them) | missing |
| DT-111 | Header buttons: play, More | done Browse.cpp:548 k == 'o' && drill (V play, o menu) | missing |
| DT-112 | Smart playlist summary and "Edit Focus" | missing | missing |
| DT-113 | Playlist improver (button and dialog `menu_playlist_improver`) | done Pages.cpp:544 Improve this playlist (loadPlaylistImprover) | missing |
| DT-114 | Improver overlay and save | done Pages.cpp:709 void App::openImprover (commitImprovements {oid, items}; not driven) | missing |
| DT-115 | Track list columns and column menu (`playlist_spreadsheet_menu`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-116 | Track row | missing | missing |
| DT-117 | Play from here, row menu, remove from playlist | done Views.cpp:1640 hint["playlistItem"] (Enter = playPlaylist {from}, M menu with playlistItem for Remove from playlist) | missing |
| DT-118 | Reorder by drag | n/a (drag and drop) | missing |
| DT-119 | Playlist filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-120 | Edit playlist dialog (`dialog_playlist_edit_playlist_tag`) | done Editors.cpp:323 void App::openPlaylistEditor (Rename, Owner, image, Move, Save a local copy, Delete playlist) | missing |
| DT-121 | Duplicate warning (`dialog_playlist_duplicate_warning`) | missing | missing |
| DT-122 | Editorial playlist layout (`component_editorialplaylist_details`) | missing | missing |
| DT-123 | Phone layout (`component_phone_playlist_details`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-124 | Open a mix, loading and error | done Pages.cpp:445 void App::openMix (i on a Home mix row: openMix {oid}) | missing |
| DT-125 | Header: cover, name, description, counts | done Pages.cpp:461 rows.push_back(pHead(s(mx, " (title, counts, touchstones) | missing |
| DT-126 | Play buttons | done Pages.cpp:465 for (const char *h : {"now", (playHome {kind mix, oid, how}) | missing |
| DT-127 | Save as playlist (`popup_save_mix`) | done Pages.cpp:472 Save as playlist… (saveMix {oid, name}; saveError shown) | missing |
| DT-128 | Track list | done Pages.cpp:480 list:mixItems (track rows; Enter plays, M menu) | missing |
| DT-129 | Label page = album browser filtered by label | done Search.cpp:139 kind == "label" (a label opens My Albums with the label Focus) | missing |
| DT-130 | Pinned title bar that scrolls to the top | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-131 | Focus value pickers used on detail pages (`dialog_minifocus`, `dialog_minifocus_list`, `menu_focus_dropdown`, `menu_focus_quality_dropdown`) | missing | missing |

## Streaming services, Live Radio, Search

| ID | Feature | TUI | CLI |
|---|---|---|---|
| SV-01 | Tab bar | done Streaming.cpp:176 void App::openService (F8 > the service; Left / Right change the tab; shelves load with shelf {service, method, key}; mock: shelf) | missing |
| SV-02 | WHAT'S NEW shelves | done Streaming.cpp:35 {"new", "WHAT'S NEW" | missing |
| SV-03 | EXPLORE: genre buttons | done Streaming.cpp:37 {"Genres", "GetGenres", "gen (a genre row opens its New playlists / albums / tracks) | missing |
| SV-04 | EXPLORE: mood buttons | done Streaming.cpp:38 {"Moods", "GetMoods", "mood" | missing |
| SV-05 | EXPLORE shelves | done Streaming.cpp:39 {"Top albums", "GetTopAlbums | missing |
| SV-06 | PLAYLISTS tab | done Streaming.cpp:40 {"playlists", "PLAYLISTS" | missing |
| SV-07 | MY TIDAL COLLECTION (favourites) | done Streaming.cpp:42 MY TIDAL COLLECTION | missing |
| SV-08 | Collection load failure text | done Streaming.cpp:222 Failed to load aritists ((sic, as Roon)) | missing |
| SV-09 | Shelf header, "More", paging | done Streaming.cpp:172 rows.push_back(pItem("More" (shelf header, More opens the whole shelf, More there loads the next page (shelf {more true})) | missing |
| SV-10 | Shelf load error | done Streaming.cpp:157 Error loading content (modelStatus failure text) | missing |
| SV-11 | Hide empty shelves / loading line | done Streaming.cpp:218 if (m && m->known && n == 0  (empty shelves are left out; "Loading…" while they load) | missing |
| SV-12 | Page-reload alert bar on load failure | missing | missing |
| SV-13 | Page state: tab, scroll position, reload | n/a (page scroll and tab restore is window state; Left / Right keep the tab while the panel is open) | missing |
| SV-14 | Settings button (account) | excluded | excluded |
| SV-15 | "Upgrade your TIDAL account." / "You aren't currently signed into TIDAL." | excluded | excluded |
| SV-16 | View-all page for albums / artists / playlists / mixes | done Streaming.cpp:145 void App::openShelfList (albums, artists, playlists and mixes, with More) | missing |
| SV-17 | View-all page for tracks | done Streaming.cpp:145 void App::openShelfList (tracks: Enter plays) | missing |
| SV-18 | Keyboard select all / none on view pages | missing | missing |
| SV-19 | Genre page shelves | done Streaming.cpp:128 GetGenrePlaylists | missing |
| SV-20 | Mood page shelf | done Streaming.cpp:51 GetMoodPlaylists | missing |
| SV-21 | Genre / mood "More" pages | done Streaming.cpp:172 loadShelf(svc, method, argKi | missing |
| SV-22 | Tab bar | done Streaming.cpp:47 {"new", "New releases" | missing |
| SV-23 | New releases shelves | done Streaming.cpp:47 Qobuz Grand Selection | missing |
| SV-24 | Playlists tab shelves | done Streaming.cpp:49 Qobuz new releases | missing |
| SV-25 | Taste of Qobuz shelves | done Streaming.cpp:53 Qobuz ideal discography | missing |
| SV-26 | My Qobuz | done Streaming.cpp:54 My Qobuz playlists | missing |
| SV-27 | "Genres:" filter row | done Streaming.cpp:196 Genres: (the page's genre filter) | missing |
| SV-28 | Genre menu (`menu_qobuz_genres`, desktopqobuz.broo:2) | done Streaming.cpp:205 openMenu("Genres" (genres from the shelf qobuz/GetGenres) | missing |
| SV-29 | Empty tab text | missing | missing |
| SV-30 | Settings / upgrade (account) | excluded | excluded |
| SV-31 | Qobuz view-all pages | done Streaming.cpp:145 void App::openShelfList | missing |
| SV-32 | Tab bar | done Streaming.cpp:60 {"foryou", "FOR YOU" | missing |
| SV-33 | FOR YOU shelves | done Streaming.cpp:60 Because you listened to | missing |
| SV-34 | PLAYLISTS shelves | done Streaming.cpp:61 New hits playlists | missing |
| SV-35 | MY LIBRARY shelves | done Streaming.cpp:63 Favorite playlists | missing |
| SV-36 | KKBOX view-all pages (`component_kkbox_view_albums` kkbox.broo:286, `component_kkbox_view_playlists` kkbox.broo:346, `component_kkbox_view_tracks` kkbox.broo:203) | done Streaming.cpp:145 void App::openShelfList | missing |
| SV-37 | Settings / upgrade (account) | excluded | excluded |
| SV-38 | Tab bar | done Streaming.cpp:68 {"new", "What's New" | missing |
| SV-39 | What's New shelves | done Streaming.cpp:68 Recently Added Releases | missing |
| SV-40 | Browse tab | done Streaming.cpp:71 {"browse", "Browse" | missing |
| SV-41 | My nugs | done Streaming.cpp:72 {"my", "My nugs" | missing |
| SV-42 | nugs view-all pages (`component_nugs_view_albums` nugs.broo:355, `component_nugs_view_artists` nugs.broo:511) | done Streaming.cpp:145 void App::openShelfList | missing |
| SV-43 | Artists-by-year page (`component_nugs_view_artists_by_year`, nugs.broo:726) | missing | missing |
| SV-44 | nugs tracks page (`component_nugs_view_tracks`, nugs.broo:897) | missing | missing |
| SV-45 | Songs-releases page (`component_nugs_song_releases`, nugssongreleases.broo:2) | done Search.cpp:144 GetSongReleases (a song of the search results) | missing |
| SV-46 | Venue-releases page (`component_nugs_venue_releases`, nugsvenuereleases.broo:2) | done Search.cpp:146 GetReleasesByVenues (a venue of the search results) | missing |
| SV-47 | View-all nugs search results (`component_view_all_nugs_search_results`, init.broo:4882) | done Search.cpp:45 {"nugsVenues", {"Shows: Venu | missing |
| SV-48 | nugs sign-in text and settings (account) | excluded | excluded |
| SV-49 | Page and loads | done Streaming.cpp:303 void App::openLiveRadio (F9; loadList liveradio, recentradio, localradio, radiocategories, myliveradio; mock: loadList) | missing |
| SV-50 | "Recently played" section | done Streaming.cpp:351 Recently played | missing |
| SV-51 | "Local stations" section | done Streaming.cpp:352 Local stations radius (radius 25, 50, 100, 250, 500) | missing |
| SV-52 | "Categories" section | done Streaming.cpp:359 section("Categories" | missing |
| SV-53 | "Popular stations" section | done Streaming.cpp:360 section("Popular stations" | missing |
| SV-54 | "More" view-all page for stations | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SV-55 | Sort dropdowns (`component_radio_browse_popular_dropdown`, radiobrowser.broo:949; `component_radio_browse_local_dropdown`, radiobrowser.broo:978) | missing | missing |
| SV-56 | Language / region picker (`popup_radio_language_region_picker`, radiobrowser.broo:829) | missing | missing |
| SV-57 | Local stations radius | done Streaming.cpp:352 Local stations radius | missing |
| SV-58 | Filter box | missing | missing |
| SV-59 | Network error and focus-empty states | missing | missing |
| SV-60 | Station tile | done Streaming.cpp:371 void App::openStationMenu (Enter plays (activateRow), M station menu) | missing |
| SV-61 | Library list | done Streaming.cpp:361 section("My Live Radio" | missing |
| SV-62 | "Add station" link | done Streaming.cpp:362 Add station… | missing |
| SV-63 | Filter box | missing | missing |
| SV-64 | Empty library | missing | missing |
| SV-65 | Category page | done Streaming.cpp:382 void App::openRadioCategory (radioCategoryOpen, stations / local / child categories) | missing |
| SV-66 | Header | done Streaming.cpp:399 rows.push_back(pHead(s(c, "n | missing |
| SV-67 | Add to library / more menu | done Streaming.cpp:377 Add to library (stationLibrary {oid, add}) | missing |
| SV-68 | Categories, Website, Keywords, Description | done Streaming.cpp:455 Keywords (categories, Website, Keywords, Description) | missing |
| SV-69 | Streams list | done Streaming.cpp:467 radioStreamPlay (Streams: play, Default stream / Make default (radioStreamDefault)) | missing |
| SV-70 | Load error state | done Streaming.cpp:433 s(e, "title") (Roon's load error title and text) | missing |
| SV-71 | Add dialog: URL | done Streaming.cpp:479 liveRadioStationAdd | missing |
| SV-72 | Add dialog: knowledge-base link | n/a (a link to a knowledge-base page: nothing may open outside the terminal) | missing |
| SV-73 | Add dialog: errors | done Streaming.cpp:368 liveRadioAddErrorClear (Roon's add-error texts from loomd) | missing |
| SV-74 | Editor: fields | done Streaming.cpp:490 void App::openStationEditorP (name, description, website, location, frequency, band, URLs) | missing |
| SV-75 | Editor: image | done Streaming.cpp:526 Image… (path prompt; Remove image) | missing |
| SV-76 | Editor: per-field reset | missing | missing |
| SV-77 | Editor: validation errors | done Streaming.cpp:532 s(err, "text") (validation errors from loomd) | missing |
| SV-78 | Add to library (stations) | done Streaming.cpp:377 stationLibrary | missing |
| SV-79 | Search run and heading | done Views.cpp:97 drawSearch (search {terms}; Search: heading) | missing |
| SV-80 | Top result | done Search.cpp:66 out.push_back(Json{{"_header | missing |
| SV-81 | Result sections | done Search.cpp:52 std::vector<Json> App::searc (sections in Roon's order) | missing |
| SV-82 | Labels section | done Search.cpp:44 {"labels", {"Labels", "label (opens the album browser with the label Focus) | missing |
| SV-83 | Classical layout | done Search.cpp:33 const std::pair<std::string, (isClassical: Composers and Compositions first) | missing |
| SV-84 | Live Radio first | done Search.cpp:34 radio{"stations", {"Live Rad (Live Radio first) | missing |
| SV-85 | Section "More" view-all pages | done Search.cpp:93 void App::openSearchAll ("All <section> search results for ...") | missing |
| SV-86 | Filter on the results | done Views.cpp:1336 k == 'F' (F filters the results client side) | missing |
| SV-87 | Library-only toggle | done Views.cpp:1410 k == 'O' (O limits them to the library) | missing |
| SV-88 | Remote timeout and error banners | done Views.cpp:728 Can't connect to Roon Search | missing |
| SV-89 | Empty results | done Views.cpp:721 No results found | missing |
| SV-90 | nugs shows: Venues / Songs carousel (`component_nugs_carousel_tabs`, desktopsearch.broo:705) | done Search.cpp:46 {"nugsSongs", {"Shows: Songs | missing |
| SV-91 | Result selection and keys | done Views.cpp:751 openSearchAll(jstr(row, "_mo (Enter opens or plays, P N Q S R, M menu) | missing |
| SV-92 | Source badges on results | done Views.cpp:761 "streaming" (source on rows that are not in the library) | missing |
| SV-93 | Phone layout states (`component_phone_unified_search`, search.broo:48 / phonesearch.broo) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SV-94 | Recent searches | done Search.cpp:160 recentSearches (recents under the input while it is empty) | missing |
| SV-96 | Autocomplete as you type | done Search.cpp:169 void App::searchTyped (searchSuggest after a 180 ms debounce; mock: searchSuggest) | missing |
| SV-97 | "See all results" | done Search.cpp:205 Enter: See all results | missing |
| SV-98 | Searching and empty states | done Views.cpp:721 Searching… | missing |
| SV-99 | Remote timeout and error in the popup | done Search.cpp:206 jstr(ss, "notice") | missing |
| SV-95 | Keyboard and dismissal | done Search.cpp:181 void App::drawSearchSuggest (Up / Down pick, Enter, Esc) | missing |

## Now playing, footer, queue, Roon Radio, volume, signal path, sleep timer

| ID | Feature | TUI | CLI |
|---|---|---|---|
| NP-01 | Now-playing block: cover, title, artists | done Views.cpp:317 (cover, title, artist, album) | missing |
| NP-02 | Footer variants for internet-radio channel and audio input | done Views.cpp:312 const Json &ch = jget(z, "ch (a Live Radio channel or audio input shows its own line in the player bar) | missing |
| NP-03 | "No audio devices found" panel | missing | missing |
| NP-04 | Previous | done Views.cpp:229 (mouse and key p) | missing |
| NP-05 | Play / Pause | done Views.cpp:230 (mouse and Space; mock: playpause) | missing |
| NP-06 | Stop button | done App.cpp:845 case 's': (s sends stop {zone}) | missing |
| NP-07 | Next | done Views.cpp:231 (mouse and key n; mock: next) | missing |
| NP-08 | Skip and Back placeholders | done App.cpp:692 m_ipc.call("skip" (a stream that can only skip: n / > sends skip {zone}) | missing |
| NP-09 | Transport enable/disable from zone flags | done Views.cpp:229 (canPrevious / canNext grey the buttons) | missing |
| NP-10 | Signal-path dot in the footer | done Views.cpp:272 openSignalPath(); (the dot opens the signal path panel) | missing |
| NP-11 | Seek bar with waveform | done Views.cpp:349 static const char *blocks[] (the waveform prop drawn as blocks in the seek bar; click seeks) | missing |
| NP-12 | Seek gesture (begin/end transport seek) | n/a (drag gesture: keys [ and ] seek) | missing |
| NP-13 | Time display | done Views.cpp:293 (elapsed and total) | missing |
| NP-14 | Loop and shuffle status icons beside the time | done Views.cpp:248 (shuffle, loop and radio marks) | missing |
| NP-15 | Footer Queue button | done Views.cpp:44 case View::Queue: return "Qu (tab 2 is the queue) | missing |
| NP-16 | Footer zone button | done Views.cpp:184 (zone name, click opens the zone picker) | missing |
| NP-17 | Footer volume button | done Views.cpp:256 (volume text; wheel changes, click mutes; mock: volume, mute) | missing |
| NP-18 | Hotkeys named by the footer and volume tooltips | n/a (tooltips: the help overlay lists every key) | missing |
| NP-19 | Phone mini player: panel, play/pause/stop | n/a (phone layout) | missing |
| NP-20 | Phone mini player: progress strip, zone, volume | n/a (phone layout) | missing |
| NP-21 | Play menu entries and texts | done Menus.cpp:104 for (const auto &p : jget(me (the item menu lists loomd's play entries ("Play now", "Add next", "Queue", "Start radio" ...)) | missing |
| NP-22 | Default and valid actions per category | done Menus.cpp:104 for (const auto &p : jget(me (loomd already picked the default and valid actions per category) | missing |
| NP-23 | Settings "Play actions" overrides and the empty menu | done Select.cpp:175 No Play actions available -  (Settings > Play actions is ST-120) | missing |
| NP-24 | Play errors | done App.cpp:323 showMessage(jstr(msg, "text" (loomd's error messages show on the line above the player) | missing |
| NP-25 | Page list, filtering and page switching | done NowPlaying.cpp:27 void App::openNowPlayingPage (i on Now Playing; Left / Right switch the checked pages; mock: nowPlayingDetails {on}) | missing |
| NP-26 | Page icon bar and Customize button | done NowPlaying.cpp:43 Customize… (the page list is the tab line; Customize…) | missing |
| NP-27 | Now playing page: cover art | done Views.cpp:394 drawCover({2, r.y + 1, cols, (cover from Images.cpp) | missing |
| NP-28 | Title, performers, "More..." | done NowPlaying.cpp:60 rows.push_back(pItem("More.. (title, performers as links, More... opens the credits) | missing |
| NP-29 | Album line, show date and location | done NowPlaying.cpp:65 s(file, "showDate") (album link, show date and location) | missing |
| NP-30 | Favorite heart | done App.cpp:736 (key f; trackAction) | missing |
| NP-31 | "Add album to library" link | done NowPlaying.cpp:68 Add album to library (itemAction {kind album, oid, action addLibrary}) | missing |
| NP-32 | Radio: picked by Roon Radio, thumbs | done NowPlaying.cpp:83 Picked by Roon Radio (thumbs up / down in the queue row menu (w)) | missing |
| NP-33 | Work parts: "Part X of Y", chips, "N more..." | done NowPlaying.cpp:85 "Part " ("Part X of Y"; the chips are a layout) | missing |
| NP-34 | Format and quality line | done Views.cpp:423 if (!jstr(info, "format").em (quality label and the format line under the title) | missing |
| NP-35 | Dynamic range and the loudness menu | partial NowPlaying.cpp:77 Dynamic range (the dynamic range line; missing: the loudness menu) | missing |
| NP-36 | Internet radio channel on Now Playing | done NowPlaying.cpp:90 rows.push_back(pHead("Live R (station, now playing, location on a Live Radio zone (zone.channel)) | missing |
| NP-37 | Audio input on Now Playing (Roon Connect, line input) | done NowPlaying.cpp:98 rows.push_back(pHead("Audio  (source, lines, Stop (zone.audioInput)) | missing |
| NP-38 | Disc page | done NowPlaying.cpp:203 pField("Disc" (the disc number (the disc art is a picture)) | missing |
| NP-39 | "Artist photo" page (type `Clean`) | done NowPlaying.cpp:112 rows.push_back(pHead("Artist (the performers as links (the photo is a picture)) | missing |
| NP-40 | Gallery strip and PDFs | n/a (gallery strip and PDFs open images and external viewers) | missing |
| NP-41 | Lyrics page | done Views.cpp:822 (synced lyrics) | missing |
| NP-42 | Credits page | done NowPlaying.cpp:185 page == "Credits" (credits by section, release information) | missing |
| NP-43 | Composition page | missing | missing |
| NP-44 | Review page | done NowPlaying.cpp:130 page == "Review" (Roon's text per source) | missing |
| NP-45 | Review page: album metadata block | done NowPlaying.cpp:137 fact("Released" (Released, Added, Rating) | missing |
| NP-46 | "About this album/composition" and "Mentioned in this ..." | done NowPlaying.cpp:144 Mentioned in this review | missing |
| NP-47 | Bio page | done NowPlaying.cpp:154 page == "Bio" (biography; nowPlayingArtist) | missing |
| NP-48 | Bio performer selector menu | done NowPlaying.cpp:162 nowPlayingBioIndex (a performer menu when there are several) | missing |
| NP-49 | Background and blur options per page | n/a (blurred / photo backgrounds) | missing |
| NP-50 | Rotating album art ("Album art: Cycle through gallery") | n/a (cover rotation) | missing |
| NP-51 | Customize dialog (`dialog_customize_nowplaying`) | done NowPlaying.cpp:224 void App::openNowPlayingCust (show / hide and move the pages: setSetting nowPlayingPages (the whole list)) | missing |
| NP-52 | Track ⋮ menu on Now Playing | done Views.cpp:1648 Json{{"context", "nowPlaying (M on Now Playing opens the track menu) | missing |
| NP-53 | Close button | done NowPlaying.cpp:204 Esc: close (Esc closes the page) | missing |
| NP-54 | Phone Now Playing page | n/a (phone layout) | missing |
| NP-55 | Lyrics window | done NowPlaying.cpp:103 page == "Lyrics" (lyrics lines with the LyricFind credit) | missing |
| NP-56 | "View lyrics" button on queue rows | done Queue.cpp:454 k == 'l' && has && jbool(m-> (l on a row with lyrics: trackAction lyrics) | missing |
| NP-57 | Queue header: title and remaining time | done Views.cpp:415 (queue header with remaining time) | missing |
| NP-58 | Clear link | done Views.cpp:426 (Roon's clear link; key c; mock: clearQueueAuto) | missing |
| NP-59 | Loop toggle | done Playback.cpp:32 void App::cycleLoop (L cycles loop: loop {mode}) | missing |
| NP-60 | Shuffle toggle | done Playback.cpp:40 void App::toggleShuffle (X toggles shuffle: shuffle {on}) | missing |
| NP-61 | Queue ⋮ menu (`queue_add_menu`) | done Queue.cpp:80 openItemMenu("queueAll", "", (o; mock: itemMenu {kind queueAll}) | missing |
| NP-62 | Queue picker (`dialog_queue_picker`) | done Menus.cpp:300 void App::openQueueScope (Entire queue / Upcoming / Previous; mock: loadTagsFor {kind queueAll, scope upcoming}) | missing |
| NP-63 | Queue rows: layout and texts | done Queue.cpp:53 void App::drawQueue (rows: number, marks, title, heart, thumbs, Unavailable / Corrupt, parts, artist, length; detail line for the selected row) | missing |
| NP-64 | Queue groups: played, now playing, upcoming | missing | missing |
| NP-65 | Skipped items group | done Queue.cpp:24 std::vector<App::QRow> App:: (consecutive skipped rows fold into "N skipped items", Enter expands) | missing |
| NP-66 | Queue row menu (`menu_queue_row`) | done Queue.cpp:214 void App::openQueueRowMenu (w or right click: Play this now, Play from here, Remove, View parts...; mock: itemAction {kind queue, action playNow / remove}) | missing |
| NP-67 | Select, selection bar and selection menu | done Queue.cpp:439 k == 'v' && has && !q.skippe (v marks, V opens Roon's select menu (all, none, played, skipped, from here, added by me / others)) | missing |
| NP-68 | Move menu (`queue_move_menu`) | done Queue.cpp:456 k == 'N' // k == 'E' (N / E: queueMoveTo {ids, to next / end}; mock: queueMoveTo {to next}) | missing |
| NP-69 | Remove selected | done Queue.cpp:466 removeQueueItem (d removes the marked rows; mock: removeQueueItem x2) | missing |
| NP-70 | Drag to reorder | n/a (drag and drop; keys J and K move queue rows) | missing |
| NP-71 | Queue parts window (`win_queue_parts`) | done Queue.cpp:270 void App::openQueueParts (queueParts {id}; parts with Play this now / Play from here) | missing |
| NP-72 | Performers list (`queue_performers_menu`) | done Queue.cpp:442 k == 'y' && has && !q.skippe (y: the performers of the row, each opens the artist page) | missing |
| NP-73 | Undo play (`win_undo_play`) | done Playback.cpp:46 void App::playFeedbackChange (the toast shows Roon's text and "u: Undo" while canUndo; u sends undo {zone}) | missing |
| NP-74 | Radio panel, idle: the Yes/No switch | done Queue.cpp:90 Automatically pick music bas (Yes / No; mock: radio {on, zone}) | missing |
| NP-75 | Radio panel, running: seed and status | done Queue.cpp:85 radio = "Roon Radio · " (seed, End; mock: endRadio path) | missing |
| NP-76 | Limit Roon Radio to library | done Queue.cpp:401 k == 'b' && jbool(m_store.pr (b; setRadioLibraryOnly {on}) | missing |
| NP-77 | End radio | done Views.cpp:442 (key r while running) | missing |
| NP-78 | Radio ⋮ menu (`radio_add_menu`) | done Queue.cpp:257 void App::openRadioMenu (; opens explicit filter, library only, Copy Roon Radio Debug ID; mock: setRadioExplicitFilter {on true}) | missing |
| NP-79 | Radio recommendation card and thumbs | done Queue.cpp:107 Next pick: (a adds, A picks another; radioRecommendation {on} follows the page) | missing |
| NP-80 | Thumbs-down feedback popup | done Queue.cpp:242 void App::openRadioFeedback (radioThumbDown then radioFeedback {id, key}) | missing |
| NP-81 | "Added to queue" popup | done Queue.cpp:110 ADDED TO QUEUE: (after radioAddToQueue) | missing |
| NP-82 | "Coming up in N seconds" radio bar | done Playback.cpp:56 std::string App::comingUp ("Coming up in N seconds" above the player, x dismisses) | missing |
| NP-83 | Disable Roon Radio notifications prompt | done Playback.cpp:71 Disable Roon Radio notificat (after a few bars; y disables, n keeps; radioPopups {count, hideRadioPopup, hideDisablePopup}) | missing |
| NP-84 | "Be the DJ" (`dialog_mortal_combat`) | done Queue.cpp:312 void App::openBeTheDj (B; items, VS, Reload suggestions (radioPickAnother {ids})) | missing |
| NP-85 | Endpoint list and rename | done Playback.cpp:124 Rename endpoint (volume panel (F2 or click on vol): endpoint rows, outputRename) | missing |
| NP-86 | Level slider | done Playback.cpp:136 pField("Level" (Left / Right step with volumeStep {output, dir, limit}; Enter types an exact level: volume {output, value}; mock: volumeStep {dir up}) | missing |
| NP-87 | + and - buttons | done Playback.cpp:80 void App::volumeStep (- and + in the panel; soft limit rule) | missing |
| NP-88 | Incremental volume (no level) | done Playback.cpp:133 Volume down (incremental control: volumeStep) | missing |
| NP-89 | Mute per endpoint | done Playback.cpp:142 pToggle("Mute" (per endpoint) | missing |
| NP-90 | Mute all / UnMute all | done Playback.cpp:162 UnMute all (muteAll {on}) | missing |
| NP-91 | Fixed and unavailable controls | done Playback.cpp:144 Volume control is fixed (Fixed, unavailable and TemporarilyUnavailable texts) | missing |
| NP-92 | Standby and zone buttons row | done Playback.cpp:165 pItem("Sleep timer" (standby toggles and Sleep timer, Display zone, MUSE, Transfer zone, Device setup, Zone settings) | missing |
| NP-93 | Volume limits nag (`popup_zone_volume_limits_nag`) | done Playback.cpp:151 Set limits now (opens the volume limits setup) | missing |
| NP-94 | Volume limits tip (`popup_zone_volume_limits_tip`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| NP-95 | Volume OSD (`volume_feedback_panel`) | done App.cpp:710 Roon's volume feedback panel ("Volume N" in the line above the player) | missing |
| NP-96 | Signal path window: endpoints and quality | done Playback.cpp:192 void App::openSignalPath (F3 or click the dot; mock: panel) | missing |
| NP-97 | Stage chain and bubbles | done Playback.cpp:208 std::string("● ") (stage chain with the dot, title and subtitle) | missing |
| NP-98 | Stage titles and explanations (Roon core stages) | done Playback.cpp:208 s(st, "subtitle") (titles and subtitles are Roon's, from loomd) | missing |
| NP-99 | Device and vendor DSP stages | done Playback.cpp:208 s(st, "subtitle") (vendor stages come the same way) | missing |
| NP-100 | Stage explanation popup (`win_signal_path_description`) | done Playback.cpp:211 addWrapped(rows, learn, true (Enter on a stage toggles its learn-more text) | missing |
| NP-101 | Sleep timer dialog: duration and Set / Cancel | done Playback.cpp:219 void App::openSleepTimer (F4; mock: zoneSetting {key sleep, value 45}) | missing |
| NP-102 | Sleep timer status line and badge | done Playback.cpp:226 Playback will stop at the en (status line) | missing |
| NP-103 | Phone queue page | n/a (phone layout) | missing |

## Zones, grouping, transfer, zone settings, audio devices, displays

| ID | Feature | TUI | CLI |
|---|---|---|---|
| ZN-01 | Open the zone picker | done App.cpp:718 (key z or click on the zone name) | missing |
| ZN-02 | Zone rows: icon, zone name, one line per endpoint | done Zones.cpp:29 void App::openZoneList (z or click the zone name: zone rows with one line per endpoint) | missing |
| ZN-03 | Device detail line under each endpoint | done Zones.cpp:61 line += " · " + s(o, "device (device and address under each endpoint) | missing |
| ZN-04 | Private audio output badge | done Zones.cpp:72 Private audio output | missing |
| ZN-05 | Zone not available marker | done Zones.cpp:67 Zone is not available | missing |
| ZN-06 | Rename an endpoint inline | done Playback.cpp:124 openPrompt("Rename endpoint" (outputRename {output, name}) | missing |
| ZN-07 | Select a zone | done App.cpp:401 (Enter in the picker) | missing |
| ZN-08 | Per-zone play / pause button | done App.cpp:404 (Space in the picker) | missing |
| ZN-09 | Now playing text on a zone row | done Zones.cpp:51 what += " - " + s(np, "artis (now playing on each zone row) | missing |
| ZN-10 | Pause all | done Zones.cpp:77 pauseAllZones | missing |
| ZN-11 | Group button | done Zones.cpp:80 pItem("Group..." | missing |
| ZN-12 | No zones message | done Zones.cpp:36 No zones yet | missing |
| ZN-13 | Footer empty state | done Views.cpp:320 Nothing playing | missing |
| ZN-14 | Minimal zone list (`popup_zones`) | done Zones.cpp:29 void App::openZoneList (the zone list is the minimal popup too) | missing |
| ZN-15 | "Transfer zone" menu item | done Zones.cpp:103 Transfer zone (M on a zone row) | missing |
| ZN-16 | "Zone settings" menu item | done Zones.cpp:104 Zone settings | missing |
| ZN-17 | "Device setup" menu item | done Zones.cpp:105 Device setup | missing |
| ZN-18 | "MUSE" menu item | done Zones.cpp:106 items.push_back({"MUSE" | missing |
| ZN-19 | Choose the endpoint to set up | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ZN-20 | Dialog frame | done Zones.cpp:139 void App::openGroup | missing |
| ZN-21 | Ungroup link | done Zones.cpp:209 pItem("Ungroup" (ungroup {zone}) | missing |
| ZN-22 | "Currently in zone" list | done Zones.cpp:165 Currently in zone (first endpoint locked) | missing |
| ZN-23 | "Add to zone" list | done Zones.cpp:182 Add to zone (from linkCandidates) | missing |
| ZN-24 | Zones that cannot join, with "Why?" | done Zones.cpp:203 can't be grouped here | missing |
| ZN-25 | "Why?" popup (`win_group_endpoint_unavailable`, popups.broo:1400) | done Zones.cpp:205 It is only possible to group | missing |
| ZN-26 | Zone info popup (`win_endpoint_description`, popups.broo:1202) | done Zones.cpp:113 void App::openZoneInfo | missing |
| ZN-27 | Save the grouping | done Zones.cpp:217 m_ipc.call("group" (mock: group {zone, outputs [two ids]}) | missing |
| ZN-28 | Cancel grouping | done Zones.cpp:220 pItem("Cancel" | missing |
| ZN-29 | Transfer dialog layout | done Zones.cpp:226 void App::openTransfer | missing |
| ZN-30 | Transfer action and errors | done Zones.cpp:245 m_ipc.call("transfer" (zoneOp texts and errors shown) | missing |
| ZN-31 | Open Zone settings | done Zones.cpp:256 void App::openZoneSettings | missing |
| ZN-32 | Zone name | done Zones.cpp:270 "Grouped zone name" (zoneSetting {key name}) | missing |
| ZN-33 | Zone icon row | n/a (zone icons are pictures) | missing |
| ZN-34 | Zone icon picker (`popup_zone_icon_picker`, popups.broo:2688) | n/a (zone icons are pictures) | missing |
| ZN-35 | "Zone options" header | done Zones.cpp:273 Zone options | missing |
| ZN-36 | Crossfade time | done Zones.cpp:276 Crossfade time | missing |
| ZN-37 | Volume leveling | done Zones.cpp:283 Volume leveling | missing |
| ZN-38 | Target volume level | done Zones.cpp:289 Target volume level | missing |
| ZN-39 | Volume adjustment when loudness is unknown | done Zones.cpp:298 Volume adjustment when loudn | missing |
| ZN-40 | Audio devices of the zone | done Zones.cpp:305 Audio devices in group | missing |
| ZN-41 | DEVICE INFO link | done Zones.cpp:308 DEVICE INFO | missing |
| ZN-42 | Auto Standby button | done Zones.cpp:310 Auto Standby | missing |
| ZN-43 | Volume Limits button | done Zones.cpp:312 Volume Limits | missing |
| ZN-44 | Device Setup button | done Zones.cpp:313 Device Setup | missing |
| ZN-45 | Volume limits tip | done Playback.cpp:150 Volume limits ensure your mu | missing |
| ZN-46 | Auto standby popup | done Zones.cpp:352 Roon will automatically set  (zoneSetupBegin {kind autoStandby}) | missing |
| ZN-47 | Standby delay choices | done Zones.cpp:356 zoneSetupAutoStandby | missing |
| ZN-48 | Volume limits popup frame | done Zones.cpp:366 Set volume limits for safe a | missing |
| ZN-49 | Comfort limit | done Zones.cpp:377 Comfort limit | missing |
| ZN-50 | Safety limits | done Zones.cpp:380 Safety limits | missing |
| ZN-51 | Device limits (read-only) | done Zones.cpp:386 Device limits | missing |
| ZN-52 | Reset, Save, Cancel | done Zones.cpp:392 zoneSetupVolumeLimitsReset (Reset, Save, Cancel) | missing |
| ZN-53 | Dialog frame | done Zones.cpp:338 const std::string title = ki | missing |
| ZN-54 | Product header and "Identify this device" | done Zones.cpp:402 Identify this device | missing |
| ZN-55 | Bridged product | done Zones.cpp:399 Bridge device | missing |
| ZN-56 | Private zone | done Zones.cpp:411 zoneSetupSet (Private zone and every other field the loomd setup lists (switch, choice, number, sources)) | missing |
| ZN-57 | Exclusive mode | done Zones.cpp:410 type == "switch" (Exclusive mode) | missing |
| ZN-58 | DSD playback strategy | done Zones.cpp:414 type == "choice" (DSD playback strategy) | missing |
| ZN-59 | MQA capabilities | done Zones.cpp:414 type == "choice" (MQA capabilities) | missing |
| ZN-60 | Volume control | done Zones.cpp:414 type == "choice" (Volume control) | missing |
| ZN-61 | Resync Delay | done Zones.cpp:414 type == "choice" (Resync Delay) | missing |
| ZN-62 | External source controls | done Zones.cpp:437 type == "sources" (External source controls) | missing |
| ZN-63 | Show advanced | done Zones.cpp:471 Show advanced | missing |
| ZN-64 | AirPlay compatibility mode | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-65 | Squeezebox: Now playing display | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-66 | Squeezebox: Now playing display (Second Screen) | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-67 | Squeezebox: Standby display | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-68 | Squeezebox: Display brightness | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-69 | Squeezebox: Time zone | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-70 | Squeezebox: 24 hour clock | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-71 | Squeezebox: FLAC compression | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-72 | Max sample rate (PCM) | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-73 | Max bits per sample (PCM) | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-74 | Max sample rate (DSD) | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-75 | RAAT: Zone grouping delay | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-76 | RAAT: Clock master priority | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-77 | Enable MQA core decoder | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-78 | RAAT: Disable MQA USB HID protocol | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-79 | RAAT: Enable event mode | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-80 | RAAT: Enable integer mode | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-81 | RAAT: Force max volume | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-82 | RAAT: Use maximum buffer size | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-83 | RAAT: Use power-of-2 buffer sizes | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-84 | RAAT: misreporting workaround | done Zones.cpp:410 type == "switch" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-85 | RAAT: Buffer size | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-86 | Devialet: Buffer size | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-87 | Channel layout | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-88 | Send stereo/mono content as the layout | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-89 | Swap rear and surround channels | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-90 | Multichannel mixing | done Zones.cpp:414 type == "choice" (a field of the Device Setup list from loomd, drawn generically (switch, choice or number)) | missing |
| ZN-91 | Add external source control menu | done Zones.cpp:465 Add external source control | missing |
| ZN-92 | Find your device (`dialog_device_picker`) | missing | missing |
| ZN-93 | Endpoint setting help texts | done Zones.cpp:469 addWrapped(rows, jstr(f, "he (help text under each field) | missing |
| ZN-94 | "This PC" group | done Zones.cpp:522 This PC | missing |
| ZN-95 | "Connected to Roon Server" group | done Zones.cpp:522 Connected to Roon Server | missing |
| ZN-133 | Scan for devices | done Zones.cpp:527 Scan for devices (audioDeviceRefresh) | missing |
| ZN-96 | Device tile | done Zones.cpp:513 void App::openAudioDevices | missing |
| ZN-97 | Enable button | done Zones.cpp:571 m_ipc.call("enableAudioDevic (Enter on a disabled device) | missing |
| ZN-98 | Identify the product while enabling (naming flow) | missing | missing |
| ZN-99 | Status line | done Zones.cpp:537 s(d, "statusText") | missing |
| ZN-100 | Rename the zone of a device | done Zones.cpp:588 renameAudioZone (device menu > Rename the zone) | missing |
| ZN-101 | HDMI display badge | done Zones.cpp:544 s(d, "hdmiText") | missing |
| ZN-102 | Output name and system output text | done Zones.cpp:545 s(d, "outputText") | missing |
| ZN-103 | Connection caption | done Zones.cpp:547 s(d, "connectionText") | missing |
| ZN-104 | Uncertified Roon Ready device | done Zones.cpp:542 (Uncertified) | missing |
| ZN-105 | Uncertified Roon Ready dialog (`dialog_uncertified_roonready`, settings_audio.broo:1270) | missing | missing |
| ZN-106 | Device settings menu | done Zones.cpp:577 void App::openDeviceMenu | missing |
| ZN-107 | Menu: Retry | done Zones.cpp:591 retryAudioDevice | missing |
| ZN-108 | Menu: Remove (HQPlayer) | done Zones.cpp:593 removeAudioDevice | missing |
| ZN-109 | Menu: Force Exit | done Zones.cpp:595 forceExitAudioDevice | missing |
| ZN-110 | Menu: Disable | done Zones.cpp:597 disableAudioDevice | missing |
| ZN-111 | Device info popup (`menu_audiodevice_info`, settings.broo:5856) | done Zones.cpp:600 pushPanel("Device info" | missing |
| ZN-112 | Show or hide uncommon devices | missing | missing |
| ZN-113 | Device sections by kind | done Zones.cpp:533 sec == "roonReady" | missing |
| ZN-114 | Squeezebox section | done Zones.cpp:533 sec == "squeezebox" | missing |
| ZN-115 | HQPlayer section | done Zones.cpp:533 sec == "hqplayer" | missing |
| ZN-116 | Add HQPlayer dialog (`dialog_add_hqplayer`, settings_audio.broo:1341) | done Settings.cpp:462 Add HQPlayer… (coreAddHqPlayer {host}) | missing |
| ZN-117 | HQPlayer added (`dialog_added_hqplayer`, settings_audio.broo:1405) | done Settings.cpp:462 Add HQPlayer… (the device list shows it as added) | missing |
| ZN-118 | Enable an AirPlay device (`dialog_airplay_password`, settings_audio.broo:1477) | done Zones.cpp:570 airplayStartPin (prompt for the code or password: enableAudioDevice {oid, password}) | missing |
| ZN-119 | Older software warning | missing | missing |
| ZN-120 | Find Roon OS devices (`dialog_configure_roonos`, settings.broo:4131) | done Settings.cpp:454 Find Roon OS (roonOsScan; the devices listed under it) | missing |
| ZN-121 | Endpoint settings menu (`menu_endpoint_settings`, popups.broo:4138) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ZN-122 | Open the Displays dialog | done Zones.cpp:659 void App::openDisplays | missing |
| ZN-123 | Display now / Stop display | done Zones.cpp:671 Display on (Stop display) (setDisplayMode now / stop) | missing |
| ZN-124 | Start on playback | done Zones.cpp:674 Start on playback | missing |
| ZN-125 | No displays | done Zones.cpp:664 No available displays | missing |
| ZN-126 | Settings > Displays list | done Zones.cpp:659 void App::openDisplays (Settings > Displays opens the same list) | missing |
| ZN-127 | Display menu: Rename display | done Zones.cpp:675 Rename display | missing |
| ZN-128 | Display menu: Disable display / Enable display | done Zones.cpp:679 Disable display | missing |
| ZN-129 | Display menu: Enable lyrics | done Zones.cpp:681 Enable lyrics | missing |
| ZN-130 | Rename display dialog (`new_dialog_rename_display_zone`) | done Zones.cpp:676 openPrompt("Display name" | missing |
| ZN-131 | Web display block | done Zones.cpp:684 Web display: (address, copied with OSC 52) | missing |
| ZN-132 | Mute all / UnMute all | done Playback.cpp:162 rows.push_back(pItem(all ? " | missing |

## MUSE (DSP engine)

| ID | Feature | TUI | CLI |
|---|---|---|---|
| MU-01 | Open page, load the zone's DspConfig, no-zone state | done Muse.cpp:51 void App::openMuse (6 opens the page; "No zone selected." / "MUSE is not available for this zone."; mock: zoneDsp) | missing |
| MU-02 | Phone variant `component_phone_dsp` | n/a (phone layout) | missing |
| MU-03 | Header logo, intro card, "Learn more" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-04 | Endpoint picker for a grouped zone | done Muse.cpp:77 rows.push_back(pField("Endpo (dspSelectEndpoint {oid}; only with more than one endpoint) | missing |
| MU-05 | Rename an endpoint from the picker | done Muse.cpp:86 Rename endpoint… (dspRenameEndpoint {oid, name}) | missing |
| MU-06 | MUSE engine on/off | done Views.cpp:1438 (key e) | missing |
| MU-07 | Preset line and preset menu | done Muse.cpp:93 rows.push_back(pField("Prese ("No preset set" or the name, "(modified)"; the menu loads presets (confirm text from loomd's docs)) | missing |
| MU-08 | Save (write changes into the active preset) | done Muse.cpp:109 pItem("Save" (dspSaveActive when modified) | missing |
| MU-09 | Revert | done Muse.cpp:111 pItem("Revert" (dspRevert) | missing |
| MU-10 | Load a preset (list in the preset menu) | done Views.cpp:930 (Enter on a preset, with Roon's confirm text) | missing |
| MU-11 | Per-preset edit (rename) dialog `dialog_edit_dsp_preset` | done Muse.cpp:210 openPrompt("Preset name", na (Manage presets > Rename: dspRenamePreset {oid, name}) | missing |
| MU-12 | Delete a preset | done Muse.cpp:213 dspDeletePreset | missing |
| MU-13 | Save preset as `dialog_save_dsp_preset` | done Muse.cpp:101 Save preset as… (dspSavePreset {name}) | missing |
| MU-14 | Manage presets `dialog_manage_dsp_presets` | done Muse.cpp:199 void App::openManagePresets | missing |
| MU-15 | Apply changes | done Muse.cpp:115 pItem("Apply changes" (dspApply when isApplyPending) | missing |
| MU-16 | Settings menu `menu_dsp_settings` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-17 | Automatically apply settings | done Muse.cpp:118 Automatically apply settings (dspSetAutoApply {on}) | missing |
| MU-18 | Reset to default | done Muse.cpp:120 Reset to default (y/n confirm with Roon's text, dspReset) | missing |
| MU-19 | Bypass all filters / restore | done Views.cpp:1434 (key b bypasses, restores) | missing |
| MU-20 | Filter list rows | done Muse.cpp:136 rows.push_back(pItem(std::st (before / items / after groups; Space toggles (setDspItemEnabled), Enter opens the editor) | missing |
| MU-21 | Drag a filter row to reorder | n/a (drag and drop) | missing |
| MU-22 | Row menu `menu_dsp_item`: Move up / Move down | done Muse.cpp:188 Move up (row menu (M): dspMoveItem {oid, dir}) | missing |
| MU-23 | Enable/disable a whole filter | done Views.cpp:932 (Enter on a filter row) | missing |
| MU-24 | "Remove filter" | done Muse.cpp:192 Remove filter (dspRemoveItem {oid}) | missing |
| MU-25 | "Add filter" button and `dialog_dsp_add_item` | done Muse.cpp:140 pItem("Add filter" (menu of config.addTypes; dspAddItem {type}) | missing |
| MU-26 | Add-filter type keys and labels | done Muse.cpp:45 Unknown filter (labels from loomd; unknown keys read "Unknown filter") | missing |
| MU-27 | Editor pane when a kind has no panel | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-30 | Explanation text | done Muse.cpp:413 addWrapped(rows, jstr(it, "d (Roon's explanation text, links as "text: url") | missing |
| MU-31 | Headroom adjustment (dB) | done Muse.cpp:235 void App::addMuseControl (mock: dspSet {oid 52660271, prop ClippingIndicator}) | missing |
| MU-32 | Show clipping indicator | done Muse.cpp:235 void App::addMuseControl (switch control) | missing |
| MU-33 | Mode dropdown | done Muse.cpp:265 type == "choice" (choice control (menu)) | missing |
| MU-34 | DSD sample rate | done Muse.cpp:265 type == "choice" (choice control) | missing |
| MU-35 | Per-input-rate output table | done Muse.cpp:421 Output sample rate by input  (src rules: dspSet {oid rule, prop OutputSampleRate}) | missing |
| MU-36 | Conversion filter | done Muse.cpp:265 type == "choice" (choice control) | missing |
| MU-37 | Sigma-Delta modulator and SDM gain | done Muse.cpp:246 type == "switch" (Sigma-Delta modulator and its gain: generic controls) | missing |
| MU-38 | Parallelize modulator, native DSD processing | done Muse.cpp:246 type == "switch" (generic switch controls) | missing |
| MU-39 | DSD to PCM filter and gain | done Muse.cpp:265 type == "choice" (generic controls) | missing |
| MU-40 | Explanation and link | done Muse.cpp:414 descriptionLinks (link shown as "text: url") | missing |
| MU-41 | Preset | done Muse.cpp:265 type == "choice" (crossfeed preset) | missing |
| MU-42 | Cut frequency and feed level | done Muse.cpp:243 const bool sensitive (number controls, insensitive until the preset is custom; range hint in the prompt) | missing |
| MU-43 | Description | done Muse.cpp:413 addWrapped(rows, jstr(it, "d | missing |
| MU-44 | Per-speaker rows | done Muse.cpp:437 kind == "speakerSetup" (distance, gain, invert, "<n> ms delay"; dspSet DistanceCm / GainDb / InvertPhase; not driven: the mock has no speaker setup) | missing |
| MU-45 | Invert phase for all channels | done Muse.cpp:451 Invert phase (per speaker, and loomd's own control for all channels) | missing |
| MU-46 | Description and current filter | done Muse.cpp:454 Currently selected filter (filterLabel or "(none)") | missing |
| MU-47 | Browse and upload a filter | done Muse.cpp:458 Load convolution filter… (path prompt; dspConvolutionUpload {oid subOid, path}) | missing |
| MU-48 | Clear the filter | done Muse.cpp:461 pItem("Clear" (dspConvolutionClear) | missing |
| MU-49 | Parse errors dialog `dialog_convolution_parse_errors` | done Muse.cpp:462 dspUploadResult (error rows with file, line and Roon's sentence) | missing |
| MU-50 | Error key texts | done Muse.cpp:464 s(e, "text") (Roon's sentence for the error key, from loomd) | missing |
| MU-51 | Convolution on phone/tablet platforms | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-52 | Header, response graph, draggable band dots | done Muse.cpp:303 void App::addSpecRows (band list with type, frequency and gain; the response plot and the draggable dots are pixel-only (n/a)) | missing |
| MU-53 | Zoom the graph | n/a (pixel plot: the frequency-response graph has no terminal form) | missing |
| MU-54 | Pre-gain slider | done Muse.cpp:305 rows.push_back(pField("Pre-g (clamped -12..12 dB; mock: dspSetSpec) | missing |
| MU-55 | Band selector menu `menu_dsp_band_selector` and Add band | done Muse.cpp:324 pItem("Add band" (band list = the selector; dspSetSpec with the new band) | missing |
| MU-56 | Band options menu `menu_band_options` and remove confirm | done Muse.cpp:383 Remove band (y/n confirm; dspSetSpec without the band) | missing |
| MU-57 | Band type picker `popup_filter_type_picker` | done Muse.cpp:369 Filter type (seven types, Roon's names) | missing |
| MU-58 | Band parameters | done Muse.cpp:371 Frequency (20 to 22000) (frequency, gain, Q, slope per type) | missing |
| MU-59 | "Save/load EQ" menu `menu_parametric_equalizer` | done Muse.cpp:481 Save EQ as… (Load, Save, Reset, Manage EQ presets: dspEqLoadPreset / dspEqSavePreset / dspEqReset / dspEqRenamePreset / dspEqDeletePreset) | missing |
| MU-60 | Expand/collapse the editor and Esc | done Muse.cpp:331 void App::openBandEditor (Esc closes the editor) | missing |
| MU-61 | Operation list and empty state | done Muse.cpp:503 No operations yet. (operation list) | missing |
| MU-62 | Add operation `new_menu_peq_add_filter` | done Muse.cpp:519 pItem("Add operation" (dspPeqAddFilter {oid, type}) | missing |
| MU-63 | Operation menu `new_menu_peq_filter`: Enable / Disable / Remove | done Muse.cpp:514 dspPeqRemoveFilter (Enable / Disable (dspSet IsEnabled), Move up / down, Remove) | missing |
| MU-64 | Drag an operation to reorder | n/a (drag and drop) | missing |
| MU-65 | Parametric equalizer operation | done Muse.cpp:600 addSpecRows(rows, jstr(op, " (a parametric operation edits its bands like the filter) | missing |
| MU-66 | Generic IIR filter (sos) | done Muse.cpp:602 for (const char *k : {"A1",  (dspSet A1 A2 B0 B1 B2; not driven) | missing |
| MU-67 | Mix (remix) rules | done Muse.cpp:637 dspRemixRemoveRule (mixing rules, remove; not driven) | missing |
| MU-68 | Add mixing rule `dialog_dsp_peq_add_mixing_rule` | done Muse.cpp:641 pItem("Add mixing rule" (input, output, gain 0; dspRemixAddRule; not driven) | missing |
| MU-69 | Delay operation | done Muse.cpp:627 prop", "DelayMs" (delay per channel; not driven) | missing |
| MU-70 | Volume operation | done Muse.cpp:616 prop", "GainDb" (not driven) | missing |
| MU-71 | Invert phase and Mute channels operations, "Apply to channels:" | done Muse.cpp:670 Apply to channels: (channel toggles: dspSet IsEnabled) | missing |
| MU-72 | Show all channels | done Muse.cpp:667 ShowAllChannels (hidden channels only with Show all channels (mock: dspSet ShowAllChannels)) | missing |
| MU-73 | Load the database when the editor opens | done Muse.cpp:545 dspHeadphoneLoad (mock: dspHeadphoneLoad {oid}) | missing |
| MU-74 | Browse vendors, products, presets | done Muse.cpp:538 dspHeadphoneBrowse (vendors, then products and presets; mock: vendor list) | missing |
| MU-75 | Search | done Muse.cpp:538 Search headphones (dspHeadphoneBrowse {oid, query}) | missing |
| MU-76 | Select a preset, selected card, update | done Muse.cpp:563 dspHeadphoneSetPreset (select a preset; "There's an updated version of this preset" Update) | missing |
| MU-77 | Clear selected preset | done Muse.cpp:567 Clear selected preset | missing |
| MU-78 | Export to Parametric EQ `dialog_ohd_export_to_parametric` | done Muse.cpp:569 dspHeadphoneExport (Export to Parametric EQ) | missing |
| MU-79 | Custom repo `dialog_ohd_custom_url` and Clear Custom Repo | done Muse.cpp:572 dspHeadphoneSetCustomUrl (custom repo, empty clears) | missing |
| MU-80 | Load status and errors | done Muse.cpp:552 loadErrorText (Roon's load error texts, loading line) | missing |
| MU-81 | Attribution | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-82 | Audeze presets list | done Muse.cpp:277 items.push_back({series, 0,  (Audeze presets: options grouped under their series headers) | missing |
| MU-83 | Audeze "Customize": mix and filter type | done Muse.cpp:235 void App::addMuseControl (Customize: mix (Dry to Wet, percent) and filter type are generic controls) | missing |
| MU-84 | Audeze room emulation (`audeze_spatializer`) | done Muse.cpp:235 void App::addMuseControl (room emulation controls) | missing |
| MU-85 | Sonarworks (`sonarworks_sr`) | done Muse.cpp:235 void App::addMuseControl (title and switch only, like Roon) | missing |
| MU-86 | Radiance (room correction) | done Muse.cpp:532 Radiance needs a license (measurement and target curve controls) | missing |

## Settings

| ID | Feature | TUI | CLI |
|---|---|---|---|
| ST-01 | Tab menu and tab order | done Settings.cpp:48 void App::openSettings (Settings tab list, : opens it) | missing |
| ST-02 | Open Settings with Ctrl+, | done App.cpp:860 case ':': (":" opens Settings (Ctrl+, is no terminal key)) | missing |
| ST-03 | Quill API tab (`settings_quill_api_*`) | n/a (Roon Labs' developer tab, not offered by loomd) | missing |
| ST-04 | Bits, Dev and Drops tabs (`settings_bits`, `settings_dev`, `settings_drops`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-05 | Account tab (`settings_account_pane`) | excluded | excluded |
| ST-10 | Server card and Disconnect | done Settings.cpp:85 pItem("Disconnect" (disconnectCore) | missing |
| ST-11 | "Signed in as", My Roon account link, log out | excluded | excluded |
| ST-12 | Language dropdown and "Help translate Roon" | n/a (Roon UI language: the TUI ships Roon's English texts only) | missing |
| ST-13 | Always show the sidebar | n/a (no sidebar in a terminal) | missing |
| ST-14 | Show playlists in the sidebar | n/a (no sidebar in a terminal) | missing |
| ST-15 | Customize album display (entry) | done Settings.cpp:158 void App::openAlbumDisplay | missing |
| ST-16 | Allow for more covers and photos | n/a (cover and photo sizes: pixel only) | missing |
| ST-17 | Show hidden tracks and albums, with help popup | done Settings.cpp:87 Show hidden tracks and album | missing |
| ST-18 | Folder browser shows cover art when available | done Settings.cpp:89 Folder browser shows cover a | missing |
| ST-19 | Show composer credits | done Settings.cpp:91 Show composer credits | missing |
| ST-20 | Show Essentials for all artists | done Settings.cpp:95 Show Essentials for all arti (essentialsShowAll) | missing |
| ST-21 | Languages for artist and album names | done Settings.cpp:171 void App::openNameLanguages | missing |
| ST-22 | Editorial sources | done Settings.cpp:196 void App::openEditorialSourc | missing |
| ST-23 | `dialog_metadata_localization_preferences` | done Settings.cpp:171 void App::openNameLanguages | missing |
| ST-24 | `dialog_metadata_content_preferences` | done Settings.cpp:196 void App::openEditorialSourc | missing |
| ST-25 | Album page preferences: track numbers, playlist links, track tag links | done Settings.cpp:99 Show track numbers | missing |
| ST-26 | Show library counts for recordings | done Settings.cpp:102 Show library counts for reco | missing |
| ST-27 | Artist page preferences: Essentials | done Settings.cpp:95 Show Essentials for all arti | missing |
| ST-28 | Show Drops creation suggestions | done Settings.cpp:105 Show Drops creation suggesti | missing |
| ST-29 | Browser sort preferences | done Settings.cpp:108 Subgenres sort | missing |
| ST-30 | Listen Later preferences: Show Listen Later on Home | done Settings.cpp:123 Show Listen Later on Home | missing |
| ST-31 | Customize when items are marked as played (`dialog_listen_later_preferences`) | done Settings.cpp:125 Customize when items are mar (listenLaterThreshold {key, value}) | missing |
| ST-32 | Streaming content preferences: service preference | done Settings.cpp:141 Streaming service preference (corePreferredStreamingService) | missing |
| ST-33 | Prefer edited versions ("Clean") | done Settings.cpp:148 Prefer edited versions (corePref {key preferEdited}) | missing |
| ST-34 | MQA preference | done Settings.cpp:150 MQA preference (corePref {key mqa}) | missing |
| ST-40 | Dialog with live preview | n/a (pixel preview of album cells) | missing |
| ST-41 | Listen later, favorite and banned badges | done Settings.cpp:162 {"albumFavorite", "Favorite" (Customize album display: the badges are prefs.album* switches) | missing |
| ST-42 | Pick badge and rating | done Settings.cpp:162 {"albumPick", "Pick badge"} | missing |
| ST-43 | In library, TIDAL, explicit and compilation badges | done Settings.cpp:163 {"albumInLibrary", "In libra | missing |
| ST-44 | Qobuz, KKBOX, nugs and MQA badges | done Settings.cpp:163 {"albumQobuz", "Qobuz"} | missing |
| ST-45 | Live and bootleg badges | done Settings.cpp:164 {"albumLive", "Live"} | missing |
| ST-46 | Album format and dynamic range | done Settings.cpp:164 {"albumFormat", "Format"} | missing |
| ST-47 | Album version | done Settings.cpp:165 {"albumVersion", "Version"} | missing |
| ST-50 | Folders list | done Settings.cpp:239 void App::openSettingsStorag | missing |
| ST-51 | Row status lines | done Settings.cpp:255 Watching for new files in re | missing |
| ST-52 | iTunes Libraries (legacy) section | done Settings.cpp:264 iTunes Libraries (Roon 1.2 a | missing |
| ST-53 | Location menu (`menu_location`) | done Settings.cpp:284 void App::openStorageMenu (Force rescan, Disable / Enable, Edit, Remove) | missing |
| ST-54 | Remove folder confirmation | done Settings.cpp:296 Remove folder? Roon will sto (Roon's text; y/n confirm; storageRemove) | missing |
| ST-55 | Add folder | done Settings.cpp:245 pItem("Add folder" | missing |
| ST-56 | `dialog_edit_location` (Add / Edit storage location) | done Settings.cpp:337 void App::openStorageOptions | missing |
| ST-57 | Ignored paths | done Settings.cpp:351 Ignored paths | missing |
| ST-58 | Automatic rescan interval and Schedule | done Settings.cpp:347 Automatic rescan interval | missing |
| ST-59 | Folder chooser (`dialog_filebrowser`) | done Settings.cpp:305 void App::openStorageBrowse (storageDrives, storageEntries, up, New folder) | missing |
| ST-60 | New folder (`dialog_new_folder`) | done Settings.cpp:321 storageNewFolder | missing |
| ST-61 | `win_confirm_legacy_itunes_remove` | done Settings.cpp:268 Roon has a new and improved  (Roon's text, y/n; storageRemove) | missing |
| ST-62 | Add network share (`dialog_add_share`) | done Settings.cpp:386 void App::openAddShare (storageAddShare) | missing |
| ST-63 | `dialog_settings_folders` (Folders dialog from the importer) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-64 | Add music dialog (`dialog_add_music`) and drag-and-drop import | n/a (drag and drop import; Settings > Storage > Add folder is the same) | missing |
| ST-65 | Import location picker (`win_importlocation_picker`, `win_importlocation_adder`) | done Settings.cpp:272 Import location | missing |
| ST-66 | `popup_filesystementry` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-70 | Service status lists | done Settings.cpp:406 void App::openSettingsServic | missing |
| ST-71 | Sign in / sign out / edit account of a service | excluded | excluded |
| ST-72 | Streaming quality and "Sync library now" (inside the account dialog) | done Settings.cpp:427 serviceSetStreamQuality (Streaming quality and Sync library now) | missing |
| ST-73 | Scrobble tracks from Live Radio | done Settings.cpp:437 Scrobble tracks from Live Ra | missing |
| ST-80 | Accept connections from remotes | done Settings.cpp:453 Accept connections from remo | missing |
| ST-81 | Find Roon OS (`dialog_configure_roonos`) | done Settings.cpp:454 Find Roon OS (roonOsScan) | missing |
| ST-82 | Server name | done Settings.cpp:448 "Server name" (coreSetMachineName) | missing |
| ST-83 | Keep screen awake | n/a (desktop: keeps a window's screen awake) | missing |
| ST-84 | Theme | n/a (theme and colour schemes: loom-tui follows the terminal (--theme)) | missing |
| ST-85 | Text size | n/a (font and text size) | missing |
| ST-86 | macOS media key support (`dialog_enable_media_keys`) | n/a (macOS media keys: loomd's MPRIS) | missing |
| ST-87 | Hide mouse pointer | n/a (desktop pointer setting) | missing |
| ST-88 | Enable on-screen keyboard | n/a (on-screen keyboard: touch) | missing |
| ST-89 | Show hover tooltips | n/a (hover-only effects) | missing |
| ST-90 | Lock Screen controls (`dialog_ios_lockscreen_warning`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-91 | Roon Radio notifications | done Settings.cpp:457 Roon Radio notifications | missing |
| ST-92 | Clear image cache | n/a (image cache) | missing |
| ST-93 | Enable Squeezebox support | done Settings.cpp:460 Enable Squeezebox support | missing |
| ST-94 | HQPlayer | done Settings.cpp:462 Add HQPlayer (coreAddHqPlayer) | missing |
| ST-95 | Subnet for Linn streaming | done Settings.cpp:467 Subnet for Linn streaming | missing |
| ST-96 | Enable local RAATServer | done Settings.cpp:476 Enable local RAATServer | missing |
| ST-100 | Intro, "Learn more" and store buttons | n/a (store buttons that open a browser) | missing |
| ST-101 | Status block | done Settings.cpp:496 rows.push_back(pField("Statu | missing |
| ST-102 | Tailscale remote access | done Settings.cpp:501 Tailscale remote access | missing |
| ST-103 | Perform Connectivity Test | done Settings.cpp:502 Perform Connectivity Test | missing |
| ST-104 | Diagnostics for support | missing | missing |
| ST-105 | Listening port, Reset, advanced | done Settings.cpp:503 Listening port | missing |
| ST-106 | `dialog_roon_mobile_confirm_deauthorize` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-110 | Profile list and select | done Settings.cpp:516 void App::openSettingsProfil | missing |
| ST-111 | New profile (`win_create_profile`) | done Settings.cpp:541 createProfile | missing |
| ST-112 | Edit profile (`win_edit_profile`) | done Settings.cpp:527 editProfile | missing |
| ST-113 | Delete profile (`dialog_delete_profile`) | done Settings.cpp:533 deleteProfile | missing |
| ST-120 | Play actions pane | done Settings.cpp:549 void App::openSettingsPlayAc | missing |
| ST-121 | Customize popup: toggle, reorder, one-click | done Settings.cpp:103 Customize (toggle each valid action; the order is the order they were added) | missing |
| ST-122 | Reset to default | done Settings.cpp:580 Reset to default | missing |
| ST-123 | Where the saved list is used | missing | missing |
| ST-130 | Library pane rows | done Settings.cpp:590 void App::openSettingsLibrar | missing |
| ST-131 | Import settings page (`component_import_settings`) | missing | missing |
| ST-132 | Un-merge artists (`component_unmerge_artist_settings`) | done Settings.cpp:623 Un-merge artists | missing |
| ST-133 | Un-merge compositions (`component_unmerge_composition_settings`) | done Settings.cpp:630 Un-merge compositions | missing |
| ST-134 | Genre mappings page (`component_edit_genre_mappings`) and help (`win_genre_mapping_help`) | missing | missing |
| ST-135 | Edit genre mapping (`dialog_edit_genre_mapping`) | missing | missing |
| ST-136 | Skipped files page (`component_skipped_files`) | missing | missing |
| ST-137 | Skipped path location popup (`popup_skipped_path_location`) | missing | missing |
| ST-138 | Library maintenance (`dialog_library_maintenance`) | done Settings.cpp:601 libraryCleanUp | missing |
| ST-139 | Background audio analysis speed | done Settings.cpp:606 Background audio analysis sp | missing |
| ST-140 | Background Audio Analysis mode dialog (`dialog_audio_analysis_mode`) | missing | missing |
| ST-141 | On-demand audio analysis speed | done Settings.cpp:610 On-demand audio analysis spe | missing |
| ST-142 | Background Work row and schedule dialog (`dialog_background_work_schedule`) | done Settings.cpp:614 Background work schedule | missing |
| ST-150 | Audio tab | done Settings.cpp:62 else if (tab == "audio") ope | missing |
| ST-160 | Display cards | done Settings.cpp:63 else if (tab == "displays")  | missing |
| ST-161 | Display menu | done Zones.cpp:675 Rename display (per-display toggles and Rename display) | missing |
| ST-162 | Web display | done Zones.cpp:684 Web display: | missing |
| ST-170 | Backups pane and warning | done Settings.cpp:641 void App::openSettingsBackup | missing |
| ST-171 | Scheduled backups dialog (`dialog_automatic_backups`) | done Settings.cpp:673 backupScheduleAdd | missing |
| ST-172 | Schedule menu (`menu_backup_options`) | done Settings.cpp:664 Force backup now (menu of a schedule: Force backup now, Remove schedule) | missing |
| ST-173 | Backup status (`backup_status_immediate`, "Backup status") | done Settings.cpp:651 Backup status: | missing |
| ST-174 | Backup now (manual) (`dialog_manual_backups`) | done Settings.cpp:677 Backup now (manual) | missing |
| ST-175 | Add or edit a schedule (`dialog_edit_backup`) | missing | missing |
| ST-176 | Remove schedule (`dialog_remove_backup_destination`) | done Settings.cpp:666 Are you sure you want to rem | missing |
| ST-177 | Find backups: list, restore, delete (`dialog_backups_restore_items`, `win_backup_restore`) | done Settings.cpp:701 void App::openBackupList | missing |
| ST-178 | Delete backup progress (`dialog_delete_backup`) | done Settings.cpp:697 (stalled: r retry) (the delete progress line) | missing |
| ST-179 | Restore progress window (`win_backup_restore`) | done Settings.cpp:692 s(rs, "text") (the restore progress line) | missing |
| ST-180 | Backup in progress window (`win_backup_in_progress`) | done Settings.cpp:651 Backup status: | missing |
| ST-181 | Dropbox authentication code (`dialog_dropbox_auth_code`) | excluded | excluded |
| ST-182 | Backup migration reminder (`dialog_backup_migration_reminder`, login.broo:888) | missing | missing |
| ST-190 | Extension list and actions | done Settings.cpp:731 void App::openSettingsExtens (Enable / Pair / Disable) | missing |
| ST-191 | Discovered extensions header and empty state | done Settings.cpp:740 Discovered extensions | missing |
| ST-192 | Auto-approve Loom and DMS (Loom only) | done Settings.cpp:735 Auto-approve Loom and DMS | missing |
| ST-193 | Authorizations dialog (`dialog_extension_authorizations`) | missing | missing |
| ST-194 | Extension settings dialog (`dialog_extension_settings`) | missing | missing |
| ST-200 | Version and change-log line | done Settings.cpp:770 rows.push_back(pField("Roon  | missing |
| ST-201 | Update status, check, install, relaunch | done Settings.cpp:781 Check for updates | missing |
| ST-202 | Update mode popup (`popup_device_update`) | done Settings.cpp:480 Update mode (Setup > Updates) | missing |
| ST-203 | Device info popup (`popup_version_device_info`) | done Settings.cpp:773 Hardware Serial number (About) | missing |
| ST-204 | Roon Bridge cards | done Settings.cpp:792 Roon Bridges | missing |
| ST-205 | Link tiles to Roon's sites | n/a (link tiles open a browser: nothing may leave the terminal) | missing |
| ST-206 | Privacy policy and Terms and conditions | n/a (links open a browser: nothing may leave the terminal) | missing |
| ST-207 | Copyright info (`dialog_copyright_info`) | n/a (static text about Roon Labs, not from loomd) | missing |
| ST-208 | The Team (`dialog_team`) | n/a (static text about Roon Labs, not from loomd) | missing |
| ST-209 | Software serial and developer unlock | n/a (developer unlock is a staff feature) | missing |
| ST-210 | Keyboard shortcuts list | done Views.cpp:1172 drawHelp (key ?) | missing |
| ST-220 | Settings help (`dialog_settings_help`, settings.broo:4422) | n/a (a help window of Roon's settings texts, which each row shows itself) | missing |
| ST-221 | Playlist folder delete (`dialog_delete_folder`, desktopplaylistbrowser.broo:540; listed in this slice but it is the playlist browser's) | done Pages.cpp:628 deletePlaylistFolder | missing |
| ST-222 | Live Radio "Add station" chooser (`dialog_add_or_browse`, radiobrowser.broo:1503; listed in this slice, belongs to Live Radio) | done Streaming.cpp:362 Add station… | missing |

## Item menus, selection bar, editors, pickers, export, share, delete

| ID | Feature | TUI | CLI |
|---|---|---|---|
| ED-001 | Header and heart | done Menus.cpp:100 heart == "favorite" ? "Favor (M key / right click; mock: itemMenu {kind album, oid}, itemAction favorite) | missing |
| ED-002 | Menu for several items (selection) | done Select.cpp:164 openItemMenuFor(kindArg() (v marks, M opens; mock: itemMenu {kind artist, oids [26013, 28188]}) | missing |
| ED-003 | Quick tile: Add to library / Remove from library | done Menus.cpp:136 "addLibrary" (tile; mock: previewDelete {kind track, oid} from "Remove from library") | missing |
| ED-004 | Quick tile: Add to playlist | done Menus.cpp:139 openPlaylistPicker(ck, oid); (picker; mock: itemAction {action playlist, args {playlist 29730}}) | missing |
| ED-005 | Quick tile: Add to / Remove from Listen Later (or Add to tag) | done Menus.cpp:142 "removeListenLater" (tile; mock: itemAction {action listenLater, kind album, oid}) | missing |
| ED-006 | Entry `addTag` "Add to tag" (#1 and #33) | done Menus.cpp:146 openTagPicker(kind == "queue (mock: loadTagsFor {kind album, oid}, tagTarget {tag t1, on false}) | missing |
| ED-007 | Entry `shareLink` "Share..." (#2) | done Menus.cpp:201 openShareLink(k.empty() (mock: shareLink; the link is copied with OSC 52) | missing |
| ED-008 | Entry `removeFromTag` "Remove from tag" (#3) | done Menus.cpp:189 id == "removeFromTag" (mock: loadTagsFor, tagItem {on false}) | missing |
| ED-009 | Entry `removeFromPlaylist` "Remove from playlist" (#4) | done Menus.cpp:192 id == "removeFromPlaylist" (mock: itemAction {action removeFromPlaylist}) | missing |
| ED-010 | Entry `lyrics` "View lyrics..." (#5) | done Menus.cpp:202 id == "lyrics" // id == "cre (mock: trackAction {action lyrics} then the Lyrics panel) | missing |
| ED-011 | Entry `credits` "View credits..." (#6) | done Menus.cpp:202 id == "lyrics" // id == "cre (mock: trackAction {action credits}; credit rows open the artist) | missing |
| ED-012 | Entry `goAlbum` "Go to album" / "Go to show" (#7) | done Menus.cpp:214 id == "goAlbum" (album page opens) | missing |
| ED-013 | Entry `goArtist` "Go to <name>" (#8) | done Menus.cpp:216 id == "goArtist" (mock: openArtist {key 606}) | missing |
| ED-014 | Entry `goComposer` "Go to composer" (#9) | done Menus.cpp:216 id == "goArtist" // id == "g (same entry path as goArtist) | missing |
| ED-015 | Entry `goPerformer` "Go to performer" (#10) | done Menus.cpp:216 id == "goArtist" // id == "g (same entry path as goArtist) | missing |
| ED-016 | Entry `goWork` "Go to composition" (#11) | done Menus.cpp:228 openWork(jstr(open, "key")) (mock: openWork {key}) | missing |
| ED-017 | Entry `fileInfo` "View file info..." / TIDAL / Qobuz / KKBOX (#12) | done Menus.cpp:202 fileInfo (mock: itemAction {action fileInfo} then the File info panel (trackSheet)) | missing |
| ED-018 | Entry `share` "Share..." (#13) | n/a (a rendered share card picture; with link sharing on the entry is ED-007) | missing |
| ED-019 | Entry `contributeEssentials` "Contribute Essentials" (#14) | missing | missing |
| ED-020 | Entry `export` "Export..." (#15) | done Menus.cpp:212 m_ipc.call("itemExport" (mock: itemExport {kind album, oid}; Export panel) | missing |
| ED-021 | Entry `goFolder` "Go to folder..." (#16) | done Menus.cpp:283 id == "goFolder" (goToFolder, then the folder panel; mock: openFolder) | missing |
| ED-022 | Entry `viewTracks` "View tracks in library" (#17) | done Menus.cpp:235 id == "viewTracks" | missing |
| ED-023 | Entry `viewAlbums` "View albums in library" (#18) | done Menus.cpp:229 id == "viewAlbums" | missing |
| ED-024 | Entry `edit` "Edit..." (#19) | done Editors.cpp:42 void App::openEditor (mock: editLoad {kind album, oid}) | missing |
| ED-025 | Entry `improveImage` "Improve this artist image..." (#20) | done Menus.cpp:242 "Roon's Art Director page: " (shows the URL, nothing opens) | missing |
| ED-026 | Entry `hideEssentials` "Hide Essentials for this artist" (#21) | done Menus.cpp:286 } else if (call.is_object()) (the entry's own call, as loomd gives it; driven for ban: itemAction {action ban, kind track}) | missing |
| ED-027 | Entry `showEssentials` "Show Essentials for this artist" (#22) | done Menus.cpp:286 } else if (call.is_object()) (same generic call path as ED-026) | missing |
| ED-028 | Entry `deleteTag` "Delete tag" (#23) | done Menus.cpp:253 id == "deleteTag" (confirm, then deleteTag {oid} and loadList tags) | missing |
| ED-029 | Entry `reportJunk` "Report Junk Content" (#24) | done Menus.cpp:286 } else if (call.is_object()) (same generic call path as ED-026 (reportJunk)) | missing |
| ED-030 | Entry `move` "Move..." (#25) | done Menus.cpp:260 id == "move" // id == "copy" (folder menu; mock: movePlaylist {oid 29730, folderId f1}) | missing |
| ED-031 | Entry `copy` "Copy..." (#26) | done Menus.cpp:260 id == "move" // id == "copy" (folder menu; copy sends itemAction {action newPlaylist, folder}) | missing |
| ED-032 | Entry `saveLocal` "Save a local copy" (#27) | done Menus.cpp:286 } else if (call.is_object()) (same generic call path as ED-026 (clonePlaylistToLocal)) | missing |
| ED-033 | Entry `saveMix` "Save daily mix" (#28) | done Menus.cpp:286 } else if (call.is_object()) (same generic call path as ED-026 (saveDailyMix)) | missing |
| ED-034 | Entry `deletePlaylist` "Delete playlist" (#29) | done Menus.cpp:258 id == "deletePlaylist" (confirm; mock: deletePlaylist {oid 29730}) | missing |
| ED-035 | Entry `removeQueue` "Remove from queue" (#30) | done Menus.cpp:286 } else if (call.is_object()) (same generic call path as ED-026 (itemAction remove, kind queue)) | missing |
| ED-036 | Entry `dismiss` "Dismiss from this list" (#31) | done Menus.cpp:286 } else if (call.is_object()) (same generic call path as ED-026 (dismissRecommendations)) | missing |
| ED-037 | Entries `ban` / `unban` "Ban this track" / "Unban this ..." (#32) | done Menus.cpp:286 } else if (call.is_object()) (mock: itemAction {action ban, kind track, oid}) | missing |
| ED-038 | Queue header ⋮ entries (queue picker, tag, export) | done Menus.cpp:166 id == "queuePlaylist" (o: Add to a playlist, Add to tag, Export, each after the queue picker; mock: loadTagsFor {kind queueAll, scope upcoming}) | missing |
| ED-039 | Queue ⋮ radio switches and debug id (phone layout) | n/a (phone layout) | missing |
| ED-040 | Bar shell: count, clear, Escape | done Select.cpp:211 void App::drawSelectionBar (count, play keys, Esc clears; mock: selectionBar {surface artists, kind artist, oids}) | missing |
| ED-041 | Count drop-down "Select all" / "Select none" | done Select.cpp:133 k == 'a' && (e.mods & ModCtr (^A selects the whole query (page + all + except), Esc selects none) | missing |
| ED-042 | Play split button and its menu | done Select.cpp:168 static const std::map<int, s (P N Q S R from loomd's `play` list; mock: playSelection) | missing |
| ED-043 | Bar ⋯ button | done Select.cpp:158 if (k == 'M') { (M = the bar's three dots; mock: itemMenu {kind artist, oids}) | missing |
| ED-044 | Surface: My Albums | done Select.cpp:31 case 0: set("albums" (surface albums (v, ^A)) | missing |
| ED-045 | Surface: My Tracks | done Select.cpp:33 case 2: set("library:tracks" (surface tracks) | missing |
| ED-046 | Surface: album track list | missing | missing |
| ED-047 | Surfaces: Artists / Composers / Compositions / Playlists / Tags browsers | done Select.cpp:32 case 1: set("artists" (Artists, Composers and Compositions (library tabs), Playlists and Tags (Browse)) | missing |
| ED-048 | Merge button text and visibility | done Select.cpp:205 openMerge(m_markKind (g shows when loomd's bar has `merge`; mock: mergeLoad {kind artist, oids}) | missing |
| ED-049 | Merge on a composer page's compositions | missing | missing |
| ED-050 | Surface: playlist page Remove button | missing | missing |
| ED-051 | Surface: Playlists browser Delete button | done Select.cpp:186 D' && jget(bar, "delete") (D, as ED-052; not driven) | missing |
| ED-052 | Surface: Tags browser Delete button | done Select.cpp:186 D' && jget(bar, "delete") (D runs the bar's delete call after the confirm; not driven: the mock bar has no delete) | missing |
| ED-053 | Surface: History (Edit button, kind of items) | done Select.cpp:194 k == 'e' && jget(bar, "edit" (e on marked History rows) | missing |
| ED-054 | Library folder browser: selection bar | missing | missing |
| ED-055 | Queue and bookmarks bars | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-056 | Delete summary (`win_delete`) | done Menus.cpp:481 void App::openDeleteFlow (summary lines, "deleted" in red; mock: previewDelete) | missing |
| ED-057 | "View items" (`win_delete_view_items`) | done Menus.cpp:492 pItem("View items" (tick rows, Select all / Deselect all; sends setDeleteSelection {indexes}) | missing |
| ED-058 | Confirmation (`dialog_confirm_delete`) | done Menus.cpp:533 Are you sure you want to del (mock: confirmDelete after the tick) | missing |
| ED-059 | Result (`win_delete_results`) | done App.cpp:303 Some tracks were not deleted (mock: deleteResult rows) | missing |
| ED-060 | Delete entry points | done Menus.cpp:134 m_ipc.call("previewDelete" (the "Remove from library" tile and the bar) | missing |
| ED-061 | Confirm: delete playlists (`confirm_and_delete_playlists`) | done Menus.cpp:258 id == "deletePlaylist" (y/n confirm, deletePlaylist) | missing |
| ED-062 | Confirm: delete tags (`confirm_and_delete_tags`) | done Menus.cpp:253 id == "deleteTag" (y/n confirm, deleteTag) | missing |
| ED-063 | Album editor shell: tabs, Save, Cancel, leave guard | done Editors.cpp:71 void App::openEditorPanel (Save, Cancel and an Esc guard ("Discard your changes?"); the generic editor over editInfo.order; mock: editLoad {kind album, oid}, editSave {fields {title {pref edit, value}}}) | missing |
| ED-064 | Options: identify album | missing | missing |
| ED-065 | Options: "Missing or extra tracks" | missing | missing |
| ED-066 | Options: "Merge albums" | missing | missing |
| ED-067 | Options: "Group alternate versions" | done Editors.cpp:310 versionsGroup (Group alternate versions (two or more albums)) | missing |
| ED-068 | Options: "Hide albums" / "Unhide albums" | done Editors.cpp:302 Hide (Hide / Unhide albums) | missing |
| ED-069 | Options: Rescan albums | done Editors.cpp:306 libReScan | missing |
| ED-070 | Options: Re-identify albums | done Editors.cpp:307 libReIdentify | missing |
| ED-071 | Options: Re-analyze albums | done Editors.cpp:308 libReAnalyze | missing |
| ED-072 | Options: Delete albums | done Editors.cpp:314 previewDelete (Delete albums) | missing |
| ED-073 | Preferences tab (albums) | done Editors.cpp:137 Prefer Roon (M on a field: Prefer Roon / Prefer file / Prefer best / Clear my edit; the layer shows in brackets) | missing |
| ED-074 | Layered field component (every Edit field) | done Editors.cpp:158 auto layerMenu (the layered field: value, its layer, the menu of layers) | missing |
| ED-075 | Album field: Title | done Editors.cpp:174 kind == "string" // kind ==  (Title: the generic editor over editInfo.order; mock: editLoad {kind album, oid}, editSave {fields {title {pref edit, value}}}) | missing |
| ED-076 | Album field: Album artist | done Editors.cpp:174 kind == "string" // kind ==  (Album artist) | missing |
| ED-077 | Album field: Primary artist links | done Editors.cpp:201 kind == "strings" // kind == (Primary artist links: remove, add by name (no artist search picker)) | missing |
| ED-078 | Album field: Version | done Editors.cpp:174 kind == "string" // kind ==  (Version) | missing |
| ED-079 | Album field: Album type | done Editors.cpp:189 kind == "enum" (Album type: Main, Single, ExtendedPlay, Soundtrack, Other) | missing |
| ED-080 | Album field: Genres | done Editors.cpp:201 kind == "strings" // kind == (Genres: remove, add a value (no genre search)) | missing |
| ED-081 | Album field: Labels | done Editors.cpp:201 kind == "strings" // kind == (Labels) | missing |
| ED-082 | Album fields: Release country, Product code, Catalog number | done Editors.cpp:174 kind == "string" // kind ==  (Release country, Product code, Catalog number) | missing |
| ED-083 | Album fields: Release date, Original release date | done Editors.cpp:174 kind == "string" // kind ==  (Release date and Original release date, YYYY[-MM[-DD]]) | missing |
| ED-084 | Album fields: Recording start date, Recording end date | done Editors.cpp:174 kind == "string" // kind ==  (Recording start / end date) | missing |
| ED-085 | Album field: Credits | done Editors.cpp:230 Role (Composer, Vocals, Prod (Credits: remove, add a credit (name, role)) | missing |
| ED-086 | Album flags: Live, Pick, Contains explicit lyrics, Bootleg, Compilation | done Editors.cpp:184 kind == "bool" (Live, Pick, Contains explicit lyrics, Bootleg, Compilation) | missing |
| ED-087 | Album field: Multi-part composition grouping | done Editors.cpp:246 kind == "grouping" (Disable multi-part compositions on this album) | missing |
| ED-088 | Album field: Album artwork | done Editors.cpp:238 kind == "image" (Add an image…: mainImage {pref edit, upload {path}}; Prefer best) | missing |
| ED-089 | Album field: Disc metadata | missing | missing |
| ED-090 | Revert edits button and confirm | done Editors.cpp:135 Revert edits… | missing |
| ED-091 | Help popup "Edit tracks" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-092 | Revert albums dialog (`dialog_revert_album_edits`) | done Editors.cpp:253 void App::openRevertEdits (Roon's warning text; editRevert {kind, oid, fields}) | missing |
| ED-093 | Track editor shell and tabs | done Editors.cpp:75 "Track editor" | missing |
| ED-094 | Options: "Group tracks" (track grouping editor) | missing | missing |
| ED-095 | Options: Hide tracks / Unhide tracks | done Editors.cpp:302 Unhide (libHide {kind, oids, hide}, with Roon's help text) | missing |
| ED-096 | Options: Rescan / Re-identify / Re-analyze tracks | done Editors.cpp:306 libReScan (Rescan, Re-identify, Re-analyze tracks) | missing |
| ED-097 | Options: Delete tracks | done Editors.cpp:314 previewDelete (Delete tracks: the delete flow) | missing |
| ED-098 | Preferences tab (tracks) | done Editors.cpp:137 Prefer Roon | missing |
| ED-099 | Track fields: Title, Track number, Media number | done Editors.cpp:174 kind == "int" (Title, Track number, Media number) | missing |
| ED-100 | Track fields: Recording location, start date, end date | done Editors.cpp:174 kind == "string" // kind ==  (Recording location, start and end date) | missing |
| ED-101 | Track flags: Live, Pick, Contains explicit lyrics | done Editors.cpp:184 kind == "bool" (Live, Pick, Contains explicit lyrics) | missing |
| ED-102 | Track field: Import date | done Editors.cpp:174 kind == "datetime" (Import date (YYYY-MM-DDTHH:MM:SS)) | missing |
| ED-103 | Track field: Credits | done Editors.cpp:230 Role (Composer, Vocals, Prod | missing |
| ED-104 | Revert tracks dialog (`dialog_revert_track_edits`) | done Editors.cpp:253 void App::openRevertEdits | missing |
| ED-105 | Multi track editor | done Editors.cpp:111 for (const auto &[key, f] :  (multi editor over editInfo.fields; Mixed; not driven) | missing |
| ED-106 | Multi album editor | done Editors.cpp:111 for (const auto &[key, f] :  (not driven) | missing |
| ED-107 | "Many" mode (1000 or more) | missing | missing |
| ED-108 | Performer / artist editor (`dialog_edit_performers`, edit.broo:4907) | done Editors.cpp:44 kind == "artist" // kind ==  (Name, sort name, type, places, dates, country, genres, Is classical composer?: the generic editor over editInfo.order; mock: editLoad {kind album, oid}, editSave {fields {title {pref edit, value}}}) | missing |
| ED-109 | Performer photo | done Editors.cpp:238 kind == "image" (Photo: a file path) | missing |
| ED-110 | Revert artist edits (`dialog_revert_performer_edits`) | done Editors.cpp:253 void App::openRevertEdits | missing |
| ED-111 | Composition editor (`dialog_edit_works`, edit.broo:4500) | done Editors.cpp:75 "Composition editor" (Title, composers, period, form, type, start / end date) | missing |
| ED-112 | Revert composition edits (`dialog_revert_work_edits`) | done Editors.cpp:253 void App::openRevertEdits | missing |
| ED-113 | Genre editor (`dialog_genre_edit`, edit.broo:2565) | missing | missing |
| ED-114 | Parent genre picker (`dialog_edit_parent_genre`, edit.broo:2735) | missing | missing |
| ED-115 | Edit image dialog (`dialog_edit_image`, edit.broo:2496) | n/a (crop / zoom image editor is pixel-only) | missing |
| ED-116 | History editor (`dialog_edit_history`, matter.broo:4440 "History editor") | done Editors.cpp:405 void App::openHistoryEditor (e on marked History rows; historyMove {plays, profile}, historyDelete {plays}) | missing |
| ED-117 | Merge artists / composers (`dialog_merge_performers`, edit.broo:4821) | done Select.cpp:241 void App::openMerge (g; mock: mergeLoad {kind artist, oids}) | missing |
| ED-118 | Merge compositions (`dialog_merge_works`, edit.broo:4733) | done Select.cpp:241 void App::openMerge (compositions the same way (kind work)) | missing |
| ED-119 | File tags dialog (`dialog_file_tags`, ui.broo:1950) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-120 | Text editor dialog (`dialog_texteditor`, ui.broo:1566) | done Editors.cpp:119 openPrompt( (one-line text prompt, used for every text field) | missing |
| ED-121 | Edit credits popup (`popup_edit_credits`, edit.broo:5443) | done Editors.cpp:230 Role (Composer, Vocals, Prod (add a credit: name, then role) | missing |
| ED-122 | Role picker (`popup_role_picker`, edit.broo:5341) | done Editors.cpp:230 Role (Composer, Vocals, Prod (the role is typed) | missing |
| ED-123 | Create artist popup (`popup_create_artist`, edit.broo:5389) | done Editors.cpp:227 Json{{"name", x}} (Create artist: an artist typed by name) | missing |
| ED-124 | Remove objects picker (`popup_remove_objects_picker`, edit.broo:5571) | done Editors.cpp:209 "Remove" (Remove on every linked artist, credit and value) | missing |
| ED-125 | Disc list (`dialog_edit_discs`, edit.broo:3901) | missing | missing |
| ED-126 | Disc editor (`dialog_edit_disc`, edit.broo:4023) | missing | missing |
| ED-127 | Identify disc (`dialog_identify_disc`, edit.broo:4190) | missing | missing |
| ED-128 | Tag picker (`popup_tag_picker`, addmenu.broo:3223) | done Menus.cpp:307 void App::openTagPicker (Add to tag panel; mock: loadTagsFor, tagTarget) | missing |
| ED-129 | Create tag popup (`popup_create_tag`, addmenu.broo:3348) | done Menus.cpp:317 openPrompt("New tag" (mock: createTag {name, forAlbum}) | missing |
| ED-130 | Remove tag popup (`popup_remove_tag`, workdetails.broo:1294) | done Menus.cpp:189 id == "removeFromTag" (Remove from tag entry) | missing |
| ED-131 | Playlist picker v1 (`dialog_playlist_picker_v1`, addmenu.broo:3399) | partial Menus.cpp:341 void App::openPlaylistPicker (one picker over playlistRows; missing: duplicate warning, Recent / All tabs, folders) | missing |
| ED-132 | Playlist picker v2 (`dialog_playlist_picker_v2`, addmenu.broo:3573) | partial Menus.cpp:341 void App::openPlaylistPicker (one picker over playlistRows; missing: Recent / All tabs, folders, filter, duplicate warning) | missing |
| ED-133 | Create playlist popup (`popup_create_playlist`, addmenu.broo:3741) | done Menus.cpp:359 openPrompt("New playlist" (newPlaylist {name}) | missing |
| ED-134 | Duplicate tracks dialog (addmenu.broo:3816, `dialog_playlist_duplicate_warning`, slice D) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-135 | Filter type picker (`popup_filter_type_picker`, settings_dsp.broo:1777) | done Muse.cpp:369 Filter type (the band type menu (Peak/dip, shelves, passes) and Add filter's type menu) | missing |
| ED-136 | Export card "Folder" | done Menus.cpp:456 pItem("Export to a folder…" (prompt for the folder, then exportRun {dest}; not driven) | missing |
| ED-137 | Export card "Soundiiz" | done Menus.cpp:467 Generate a Soundiiz file (spreadsheetExport {format soundiiz, kind, oid}; same path as the driven Excel card) | missing |
| ED-138 | Export card "Excel" | done Menus.cpp:471 Generate an Excel file (mock: spreadsheetExport {format excel, kind album, oid 14129}) | missing |
| ED-139 | Export to folder (`dialog_export_to_folder`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-140 | Exports list (`dialog_exports`) | missing | missing |
| ED-141 | Share-to popup (`popup_share_link`) | n/a (share-to targets hand the link to other apps: desktop integration) | missing |
| ED-142 | Share link dialog (`dialog_share_link`, socialshare.broo:7) | done Menus.cpp:421 void App::openShareLink (link panel with a copy action) | missing |
| ED-143 | Share error (`dialog_share_error`, socialshare.broo:163) | done Menus.cpp:427 Roon couldn't make a link fo | missing |
| ED-144 | Share album card (`dialog_share_album`, socialshare.broo:483) | n/a (a rendered share card picture) | missing |
| ED-145 | Share track card (`dialog_share_track`) | n/a (a rendered share card picture) | missing |
| ED-146 | Share artist card (`dialog_share_artist`) | n/a (a rendered share card picture) | missing |
| ED-147 | Lyrics line picker (`dialog_share_track_lyrics`, socialshare.broo:1643) | n/a (a rendered share card picture) | missing |
| ED-148 | Share rating popup (`share_rating_popup`, :1537) | n/a (a rendered share card picture) | missing |
| ED-149 | Artist share pickers (`popup_sharing_artist_album_picker` :1748, `popup_sharing_artist_credits_picker` :1817, `popup_sharing_artist_related_picker` :1884) | n/a (a rendered share card picture) | missing |
| ED-150 | Metadata wizard (identify album) | missing | missing |
| ED-151 | Track grouping editor (`win_albumizer`) | missing | missing |
| ED-152 | Albumizer: add tracks (`dialog_albumizer_add_tracks`, :1120) | missing | missing |
| ED-153 | Albumizer: find missing tracks (`dialog_albumizer_find_missing_tracks`, :1207) | missing | missing |
| ED-154 | Albumizer: merge discs (`dialog_albumizer_merge_discs`, :1409) | missing | missing |
| ED-155 | Albumizer: move tracks (`dialog_albumizer_move_tracks`, :1459) | missing | missing |
| ED-156 | Albumizer: confirm fix duplicates (`dialog_albumizer_confirm_fix_duplicates`, matter.broo:4412 / correction.broo:1381) | missing | missing |
| ED-157 | Albumizer: renumber warning (`dialog_albumizer_renumber_warning`, correction.broo:20) | missing | missing |
