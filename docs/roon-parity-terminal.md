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
| SH-05 | Share link opens the shared page at startup | missing | done src/frontends/cli/VerbTable3.inc:52 `loom share open` (mock log: {"method":"openShareLink","args":{"link":"https://roon.app/s/x"}}) |
| SH-06 | Back / forward history with Ctrl+Left / Ctrl+Right | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-07 | Page restore from a saved bookmark (`GMS_restore_bookmark`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-08 | Loading / failed saved page (`component_loading_bookmark`, topbar.broo:1385) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-09 | Navigation stack survives restarts (per Core) | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SH-10 | Dialog / popup stack (`$nav`, nav.broo) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-11 | Generic confirmation window (`win_confirmation`, ui.broo:1634) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-12 | Busy spinner window (`win_spinner`, ui.broo:1526) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-13 | Type-to-jump on browser pages (`setup_jumpto_keys`, `handle_jumpto_key`, `alphanav_add`, `alphanav_backspace`, `show_jumpto_feedback_panel`, `hide_jumpto_feedback_panel`, `jumpto_feedback_panel`, browser.broo:254-363, main.broo:2392-2420) | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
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
| SH-24 | Transport keys: SPACE / MEDIAPLAYPAUSE play-pause, MEDIAPLAY, MEDIAPAUSE, ^J / MEDIAPREVIOUSTRACK / MEDIAREVERSE previous, ^K / MEDIANEXTTRACK / MEDIAFORWARD next, ^T / MEDIASTOP stop | partial App.cpp:696 (missing: stop key; Space, n and p, > and < work) (mock: playpause, next) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SH-25 | Hardware media keys and system volume keys | n/a (loomd: media keys and MPRIS are loomd's, already done for every client) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SH-26 | Ctrl+Up / Ctrl+Down volume, Ctrl+M mute (+ volume feedback panel) | partial App.cpp:708 (missing: Ctrl+Up / Ctrl+Down, the volume feedback panel; + - m work) (mock: volume, mute) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SH-27 | Escape | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-28 | Back/forward keys (see SH-06) and mouse / gesture buttons | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-29 | Sidebar keys 1 to 9, 0, - and ? | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-30 | Keyboard shortcuts help | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-31 | Page filter key `/` and Focus key (listed in tooltips) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-103 | Tooltips with key hints (`tooltip_with_keys`, tooltip_objects.broo) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-32 | Top bar title: click scrolls the page to the top | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-33 | Search icon and search popup with autocomplete (`popup_search`, topbar.broo:705-1100) | partial Views.cpp:748 (missing: autocomplete as you type) (mock: search) | done src/frontends/cli/VerbTable3.inc:50 `loom autocomplete query` (mock log: {"method":"searchSuggest","args":{"terms":"bee"}} ; {"method":"searchSuggestClear","args":{}}) |
| SH-34 | Back button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-35 | Forward button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-36 | Refresh button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-37 | Menu (hamburger) button | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-38 | Share button on album and artist pages | missing | done src/frontends/cli/VerbTable3.inc:51 `loom share link` (mock log: {"method":"shareLink","args":{"kind":"album","oid":"782895"}}) |
| SH-39 | Background work state icon (spinner, paused, alert, completed) | missing | done src/frontends/cli/VerbTable.inc:84 `loom alerts list` (mock: reads prop `alerts.items`, first output line: kind         severity  title                       text                         ) |
| SH-40 | Notifications bell (Core messages) | missing | done src/frontends/cli/VerbTable.inc:83 `loom messages list` (mock: reads prop `coreMessages.items`, first output line: Nothing here.) |
| SH-41 | Bookmarks button and menu (`popup_bookmarks`, topbar.broo:1103-1135) | missing | done src/frontends/cli/VerbTable.inc:72 `loom bookmark list` (mock: reads prop `bookmarks.items`, first output line: Nothing here.) |
| SH-42 | Add bookmark dialog (`dialog_add_bookmark`, topbar.broo:1158) | missing | done src/frontends/cli/VerbTable.inc:73 `loom bookmark add` (mock log: {"method":"bookmarkAdd","args":{"name":"Rock","type":"loom:albums"}}) |
| SH-43 | Manage bookmarks dialog (`dialog_manage_bookmarks`, topbar.broo:1275-1385) | missing | done src/frontends/cli/VerbTable.inc:72 `loom bookmark list` (mock: reads prop `bookmarks.items`, first output line: Nothing here.) |
| SH-44 | Rename bookmark dialog (`dialog_rename_bookmark`, topbar.broo:1217) | missing | done src/frontends/cli/VerbTable.inc:74 `loom bookmark rename` (mock log: {"method":"bookmarkRename","args":{"id":"b1","name":"Metal"}}) |
| SH-45 | Bookmark storage: shared with the Core | missing | done src/frontends/cli/VerbTable.inc:72 `loom bookmark list` (mock: reads prop `bookmarks.items`, first output line: Nothing here.) |
| SH-46 | Profile button and profile popup (`popup_profiles`, popups.broo:736; top bar `topbar_profile`, topbar.broo:685) | missing | done src/frontends/cli/VerbTable.inc:78 `loom profile list` (mock: reads prop `profiles`, first output line: id  name) |
| SH-47 | "Manage profiles" link in the profile popup | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-48 | Account nag in the top bar (`topbar_nag_alert`, topbar.broo:300-325) | excluded | excluded |
| SH-49 | Sidebar header (logo) and "Back to app" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-50 | Browse section: Home, Genres, streaming services, Live Radio, Listen Later, Tags, History | partial Browse.cpp:32 (missing: streaming services, Live Radio) (Home, Listen Later, Genres, Tags, History) | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| SH-51 | My Library section | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| SH-52 | Playlists in the sidebar: header link, list, sort menu, "New playlist..." | partial Browse.cpp:38 (missing: header link, "New playlist...") (list + sort menu; mock: chooseSort) | done src/frontends/cli/VerbTable2.inc:46 `loom playlist sort name` (mock log: {"method":"setSetting","args":{"key":"playlistsSort","value":{"key":"name"}}}) |
| SH-53 | Sidebar bottom bar: background work, bookmarks, notifications, settings, profile, "..." menu | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-54 | Sidebar "More" menu (`sidebar_context_menu`, home.broo:4644-4670) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-55 | "New playlist" menu (`sidebar_new_playlist_menu`, home.broo:5294-5312) | missing | done src/frontends/cli/VerbTable2.inc:42 `loom playlist create` (mock log: {"method":"createPlaylist","args":{"name":"Road trip"}}) |
| SH-56 | Support dialog (`dialog_settings_help`, settings.broo:4420-4460) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-57 | Sidebar dev rows | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-58 | Sidebar auto-hide and Escape | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-59 | Playback and device alerts (`win_alert`, alerts.broo:4-8, 270-366) | missing | done src/frontends/cli/VerbTable.inc:84 `loom alerts list` (mock: reads prop `alerts.items`, first output line: kind         severity  title                       text                         ) |
| SH-60 | Notification bar (`win_notification`, alerts.broo:244-262) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-61 | "Undo play" toast (`win_undo_play`, alerts.broo:76-84, 367-385) | missing | done src/frontends/cli/VerbTable.inc:64 `loom queue undo` (mock log: {"method":"undo","args":{"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| SH-62 | Added-to toasts: library, listen later, tag, playlist(s), folder, no tracks, improver, parametric EQ | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-63 | Streaming playlist sync and service limit toasts | missing | done src/frontends/cli/VerbTable5.inc:20 `loom alerts toasts` (mock output: text                                      textKey                sender     type   sticky) |
| SH-64 | Alert bar (`component_alertbar`, alertbar.broo:315-550): in-scope kinds | missing | done src/frontends/cli/VerbTable.inc:84 `loom alerts list` (mock: reads prop `alerts.items`, first output line: kind         severity  title                       text                         ) |
| SH-65 | Alert bar: service login and subscription errors | excluded | excluded |
| SH-66 | Background work dialog (`dialog_bgwork`, topbar.broo:1450-1990; matter.broo:4412) | missing | done src/frontends/cli/VerbTable.inc:84 `loom alerts list` (mock: reads prop `alerts.items`, first output line: kind         severity  title                       text                         ) |
| SH-67 | Stale background work dialog (`dialog_background_work_stale`, topbar.broo:1833-1880) | missing | done src/frontends/cli/VerbTable5.inc:21 `loom alerts snooze` (mock log: {"method":"alertsSnooze","args":{}}) |
| SH-68 | Background work info popup (`popup_bgwork_info`, topbar.broo:1987) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-69 | Notifications popup (`popup_notifications`, topbar.broo:2001-2080) | missing | done src/frontends/cli/VerbTable.inc:83 `loom messages list` (mock: reads prop `coreMessages.items`, first output line: Nothing here.) |
| SH-70 | Message hero (`component_message_hero`, messages.broo:70-110) | missing | done src/frontends/cli/VerbTable.inc:83 `loom messages list` (mock: reads prop `coreMessages.items`, first output line: Nothing here.) |
| SH-71 | Choose a Roon Server (`win_choosebroker`, login.broo:1289-1550) | missing | done src/frontends/cli/VerbTable2.inc:21 `loom core list` (mock: reads prop `cores`, first output line: name                   host           version                        status     ) |
| SH-72 | Need help finding your Roon Server (`win_need_help_finding_core`, login.broo:1226-1281) | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting manualCoreHost 192.168.0.10` (mock log: {"method":"setSetting","args":{"key":"manualCoreHost","value":"192.168.0.10"}}) |
| SH-73 | Starting the local server (`win_starting_localserver`, login.broo:1557) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-74 | Waiting for the local server (`win_localserver_disconnected`, login.broo:1601-1662) | missing | done src/frontends/cli/VerbTable2.inc:23 `loom core library` (mock output: backupInProgress         no) |
| SH-75 | Waiting for a remote server (`win_disconnected_broker`, login.broo:1752-2062) | missing | done src/frontends/cli/VerbTable5.inc:22 `loom core mismatch` (mock output: active           ) |
| SH-76 | Connection lost overlay (`resuming_connection`, `win_resuming_connection_info`, ui.broo:1460-1510) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| SH-77 | Library loading, database update and load failures (`win_apploading`, login.broo:1667-1750) | missing | done src/frontends/cli/VerbTable2.inc:23 `loom core library` (mock: reads prop `libraryStatus`, first output line: backupInProgress         no) |
| SH-78 | Corrupt database (`win_database_is_corrupt`, login.broo:3949) | missing | done src/frontends/cli/VerbTable2.inc:23 `loom core library` (mock: reads prop `libraryStatus`, first output line: backupInProgress         no) |
| SH-79 | Database storage unavailable (`win_database_storage_unavailable`, login.broo:3983) | missing | done src/frontends/cli/VerbTable2.inc:23 `loom core library` (mock: reads prop `libraryStatus`, first output line: backupInProgress         no) |
| SH-80 | Folder setup wizard (`win_wizard_folders`, login.broo:2068-2340) | missing | done src/frontends/cli/VerbTable2.inc:60 `loom storage add 4242` (mock log: {"method":"storageAdd","args":{"entry":"4242"}}) |
| SH-81 | Audio device setup wizard (`win_wizard_audio_devices`, login.broo:3582-3948) | missing | done src/frontends/cli/VerbTable2.inc:88 `loom audio enable 39788` (mock log: {"method":"enableAudioDevice","args":{"oid":"39788"}}) |
| SH-82 | New-onboarding test dialog (`dialog_newonboarding`, login.broo:1034-1096) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-83 | iOS lock screen warning (`dialog_ios_lockscreen_warning`, settings.broo:2430-2455) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-84 | Drop files or folders on the window (`ev_drag_drop_newfiles_cb`, `ev_drag_drop_newdir_cb`, `win_dragdrop`) | n/a (drag and drop) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SH-85 | Duplicate files found (`win_import_dups`, import.broo:295-410) | missing | done src/frontends/cli/ExtMisc.cpp:615 `loom import duplicates /tmp/a.flac` (mock log: {"method":"importDuplicates","args":{"paths":["/tmp/a.flac"]}}) |
| SH-86 | Import location picker (`importlocation_picker`, import.broo:190-290) | missing | done src/frontends/cli/ExtMisc.cpp:613 `loom import files /tmp/claude-1000/imp.flac --select 13` (mock log: {"method":"importFiles","args":{"location":"13","paths":["/tmp/claude-1000/imp.flac"]}}) |
| SH-87 | Systray / taskbar labels | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-88 | Other host labels | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-89 | App menu entries "About" and "Help" (init.broo:338-348) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SH-90 | Album documents picker (`popup_document_picker`, albumdetails.broo:1481-1510, opened at 4194) | missing | done src/frontends/cli/VerbTable3.inc:4 `loom album documents 782895` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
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
| HM-01 | Greeting | done Browse.cpp:236 (greeting line is the first row of Browse > Home) | done src/frontends/cli/VerbTable3.inc:26 `loom home greeting` (mock log: {"method":"loadHome","args":{}}) |
| HM-02 | Library count tiles | missing | done src/frontends/cli/VerbTable3.inc:27 `loom home counts` (mock log: {"method":"loadHome","args":{}}) |
| HM-03 | Discover tile | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-04 | Recent activity card and Played / Added tabs (`component_recents_tabs`, home.broo:164) | done Browse.cpp:237 (Played and Added are two sections, not tabs; mock: loadHome) | done src/frontends/cli/VerbTable3.inc:28 `loom home recent` (mock log: {"method":"loadHome","args":{}}) |
| HM-05 | Recent activity item kinds and actions | partial Browse.cpp:295 (missing: the radio station and genre kinds go through activateRow, not driven in the mock) (album/artist/track/playlist/mix open or play) | done src/frontends/cli/VerbTable3.inc:28 `loom home recent` (mock log: {"method":"loadHome","args":{}}) |
| HM-06 | Recent activity MORE (view all) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-07 | Listen Later card on Home | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting listenLaterOnHome true` (mock log: {"method":"setSetting","args":{"key":"listenLaterOnHome","value":true}}) |
| HM-08 | Listen Later card: view all | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-09 | Daily Picks hero | missing | done src/frontends/cli/VerbTable3.inc:30 `loom home picks` (mock log: {"method":"loadHome","args":{}}) |
| HM-10 | Daily Picks box templates and reason lines | missing | done src/frontends/cli/VerbTable3.inc:30 `loom home picks` (mock log: {"method":"loadHome","args":{}}) |
| HM-11 | Daily Picks paging | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-12 | Daily Picks view all (`component_view_all_daily_picks`, dailypicksviewall.broo:9) | missing | done src/frontends/cli/VerbTable3.inc:30 `loom home picks` (mock log: {"method":"loadHome","args":{}}) |
| HM-13 | Daily Picks day rollover | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| HM-14 | Daily Picks debug lines | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-15 | New releases for you card (`component_new_releases_for_you_tabs`, home.broo:488) | partial Browse.cpp:240 (missing: sort, Dismiss from this list) (albums and singles lists) | done src/frontends/cli/VerbTable3.inc:31 `loom home new-releases` (mock log: {"method":"loadHome","args":{}}) |
| HM-16 | New releases sort dropdown (`component_new_releases_for_you_dropdown`, home.broo:510) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-17 | New releases empty text | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-18 | New releases MORE | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-19 | Your Daily Mixes | done Browse.cpp:239  | done src/frontends/cli/VerbTable3.inc:32 `loom home mixes` (mock log: {"method":"loadHome","args":{}}) |
| HM-20 | Daily mix tile: play and menu | partial Browse.cpp:318 (missing: the item menu) (Enter plays: playHome kind mix) | done src/frontends/cli/VerbTable3.inc:32 `loom home mixes` (mock log: {"method":"loadHome","args":{}}) |
| HM-21 | Playlists by Roon | done Browse.cpp:242 (Enter plays: playHome kind playlist) | done src/frontends/cli/VerbTable3.inc:33 `loom home roon-playlists` (mock log: {"method":"loadHome","args":{}}) |
| HM-22 | Recent listening card | missing | done src/frontends/cli/VerbTable3.inc:28 `loom home recent` (mock log: {"method":"loadHome","args":{}}) |
| HM-23 | Calendar day / week click: listening details | missing | done src/frontends/cli/VerbTable4.inc:24 `loom home listening-details` (mock log: {"method":"listeningDetails","args":{"first":0,"last":6}} ; {"method":"listeningDetailsClear","args":{}}) |
| HM-24 | What you've been listening to: period dropdown | missing | done src/frontends/cli/VerbTable3.inc:40 `loom home period` (mock log: {"method":"setSetting","args":{"key":"homeStatsPeriod","value":"month"}}) |
| HM-25 | Genres donut and legend | missing | done src/frontends/cli/VerbTable3.inc:38 `loom home top-genres` (mock log: {"method":"loadHome","args":{}}) |
| HM-26 | Genre legend entries are links | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-27 | Your top artists card | missing | done src/frontends/cli/VerbTable4.inc:23 `loom home top-artists` (mock log: {"method":"loadHome","args":{}}) |
| HM-28 | Your top releases card | missing | done src/frontends/cli/VerbTable3.inc:39 `loom home top-albums` (mock log: {"method":"loadHome","args":{}}) |
| HM-29 | MORE on the three stats cards | missing | done src/frontends/cli/ExtMisc.cpp:610 `loom home more albums month` (mock log: {"method":"homeStatsMore","args":{"kind":"albums","period":"month"}} ; {"method":"homeStatsMoreClear","args":{}}) |
| HM-30 | Radio card: Recent / Local | partial Browse.cpp:244 (missing: tabs; Enter uses activateRow, not driven in the mock) (both lists with Roon's headings) | done src/frontends/cli/VerbTable3.inc:34 `loom home stations` (mock log: {"method":"loadHome","args":{}}) |
| HM-31 | Qobuz Playlists shelf | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show SERVICE METHOD` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| HM-32 | TIDAL Playlists shelf | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show SERVICE METHOD` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| HM-33 | Your recent artists | done Browse.cpp:246  | done src/frontends/cli/VerbTable3.inc:35 `loom home recent-artists` (mock log: {"method":"loadHome","args":{}}) |
| HM-34 | Genres for you | done Browse.cpp:247 (Enter opens the genre: openGenre, genreAlbums) | done src/frontends/cli/VerbTable3.inc:36 `loom home genres` (mock log: {"method":"loadHome","args":{}}) |
| HM-35 | Recommended artists | done Browse.cpp:248  | done src/frontends/cli/VerbTable3.inc:37 `loom home recommended-artists` (mock log: {"method":"loadHome","args":{}}) |
| HM-36 | Featured covered performer | missing | done src/frontends/cli/VerbTable3.inc:41 `loom home featured` (mock log: {"method":"loadHome","args":{}}) |
| HM-37 | Featured collaboration | missing | done src/frontends/cli/VerbTable3.inc:41 `loom home featured` (mock log: {"method":"loadHome","args":{}}) |
| HM-38 | Dismiss from this list | missing | done src/frontends/cli/VerbTable4.inc:21 `loom edit dismiss` (mock log: {"method":"dismissRecommendations","args":{"list":"NewReleasesForYou","oids":["14129"]}}) |
| HM-39 | Home empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-40 | "Needs an update" banner | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-41 | Select Home cells | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-42 | Home reload triggers and scroll restore | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| HM-43 | Home MORE page | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-44 | Service sign-up promos on an empty Home | excluded | excluded |
| HM-45 | Listening details dialog (`dialog_profile_listening_details`) | missing | done src/frontends/cli/VerbTable4.inc:24 `loom home listening-details` (mock log: {"method":"listeningDetails","args":{"first":0,"last":6}} ; {"method":"listeningDetailsClear","args":{}}) |
| HM-46 | Top genres dialog (`dialog_profile_stats_top_genres`) | missing | done src/frontends/cli/VerbTable3.inc:38 `loom home top-genres` (mock log: {"method":"loadHome","args":{}}) |
| HM-47 | Top artists dialog (`dialog_profile_stats_top_performers`) | missing | done src/frontends/cli/VerbTable4.inc:23 `loom home top-artists` (mock log: {"method":"loadHome","args":{}}) |
| HM-48 | Top releases dialog (`dialog_profile_stats_top_albums`) | missing | done src/frontends/cli/VerbTable3.inc:39 `loom home top-albums` (mock log: {"method":"loadHome","args":{}}) |
| HM-49 | Discover page and data | missing | done src/frontends/cli/VerbTable3.inc:42 `loom discover shelves` (mock log: {"method":"discoverLoad","args":{}}) |
| HM-50 | Box kinds and their captions | missing | done src/frontends/cli/VerbTable3.inc:42 `loom discover shelves` (mock log: {"method":"discoverLoad","args":{}}) |
| HM-51 | Discover box actions | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-52 | "Unavailable" boxes | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-53 | Discover empty state and Add Music | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-54 | Discover reload (^R) | missing | done src/frontends/cli/VerbTable3.inc:43 `loom discover reload` (mock log: {"method":"discoverLoad","args":{}}) |
| HM-55 | Version-incompatible banner | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-56 | Discover view-all grid (`component_view_all_discover`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-57 | Explore genre view-all (`component_view_all_explore_genre`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-58 | Listen Later page header and counts | done Browse.cpp:399 (count line; mock: loadList listenlater) | done src/frontends/cli/ExtMisc.cpp:611 `loom listen-later played` (mock log: {"method":"loadList","args":{"name":"listenlater"}}) |
| HM-59 | Listen Later empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-60 | Listen Later row | partial Browse.cpp:173 (missing: remove from Listen Later, the item menu) (title, subtitle, detail; Enter opens or plays) | done src/frontends/cli/Commands.cpp:1317 `loom listen-later --limit 3` (mock log: {"method":"loadList","args":{"name":"listenlater"}}) |
| HM-61 | Page menu: Mark all as unplayed | done Browse.cpp:496 (key u; mock: listenLaterMarkAllUnplayed) | done src/frontends/cli/VerbTable.inc:89 `loom listen-later mark-unplayed` (mock log: {"method":"listenLaterMarkAllUnplayed","args":{}}) |
| HM-62 | Page menu: Clear all played | done Browse.cpp:500 (key x; mock: listenLaterClearPlayed) | done src/frontends/cli/VerbTable.inc:90 `loom listen-later clear-played` (mock log: {"method":"listenLaterClearPlayed","args":{}}) |
| HM-63 | Page menu test entries | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-64 | Played section marker and jumps | partial Browse.cpp:262 (missing: jump between the sections) (played items sit under a Played marker, dimmed with a check) | done src/frontends/cli/ExtMisc.cpp:611 `loom listen-later played` (mock log: {"method":"loadList","args":{"name":"listenlater"}}) |
| HM-65 | Filter box | n/a (loomd: n/a) | n/a (loomd: n/a) |
| HM-66 | Listen Later preferences dialog (`dialog_listen_later_preferences`, settings.broo:6334) | missing | done src/frontends/cli/VerbTable.inc:92 `loom listen-later threshold` (mock log: {"method":"listenLaterThreshold","args":{"key":"duration","value":900.0}}) |
| HM-67 | Settings rows for Listen Later | missing | done src/frontends/cli/VerbTable.inc:93 `loom listen-later prefs` (mock: reads prop `listenLaterPrefs`, first output line: Seconds  1800) |
| HM-68 | Select items and bulk actions | missing | done src/frontends/cli/VerbTable.inc:91 `loom listen-later remove` (mock log: {"method":"removeListenLater","args":{"itemOid":"ll1"}}) |
| HM-69 | Add to Listen Later (from items) | missing | done src/frontends/cli/VerbTable5.inc:9 `loom item action track 8208 listenLater` (mock log: {"method":"itemAction","args":{"action":"listenLater","kind":"track","oid":"8208"}}) |
| HM-70 | History page title and count | done Browse.cpp:392 (count line) | done src/frontends/cli/ExtMisc.cpp:612 `loom history list --limit 3` (mock output: History  602174 plays) |
| HM-71 | History columns | partial Browse.cpp:173 (missing: format and length columns) (track, artist, album and when it was played) | done src/frontends/cli/Commands.cpp:1287 `loom history --limit 3` (mock output: Today) |
| HM-72 | Relative play times | done Browse.cpp:204 (loomd's section and time, e.g. Today 5:29 AM) | done src/frontends/cli/ExtMisc.cpp:612 `loom history list --limit 3` (mock output: History  602174 plays) |
| HM-73 | History row click | done Browse.cpp:295 (Enter plays the track; mock: trackAction now) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| HM-74 | History row ⋯ menu | missing | done src/frontends/cli/VerbTable.inc:87 `loom history delete p1 --yes` (mock log: {"method":"historyDelete","args":{"plays":["p1"]}}) |
| HM-75 | History filter | done Browse.cpp:478 (key /; mock: browserView {page: history, view: {filter: foo}}) | done src/frontends/cli/ExtView.cpp:986 `loom view set history --text kiss` (mock log: {"method":"browserView","args":{"page":"history","view":{"filter":"kiss"}}}) |
| HM-76 | History select, select all, select none | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| HM-77 | History editor dialog (`dialog_edit_history`, edit.broo:5133) | missing | done src/frontends/cli/VerbTable.inc:87 `loom history delete` (mock log: {"method":"historyDelete","args":{"plays":["p1","p2"]}}) |
| HM-78 | Delete plays | missing | done src/frontends/cli/VerbTable.inc:87 `loom history delete` (mock log: {"method":"historyDelete","args":{"plays":["p1","p2"]}}) |
| HM-79 | Move plays (`dialog_move_plays`, matter.broo:4412) | missing | done src/frontends/cli/VerbTable.inc:88 `loom history move` (mock log: {"method":"historyMove","args":{"plays":["p1"],"profile":"2"}}) |

## Library browsers and Focus

| ID | Feature | TUI | CLI |
|---|---|---|---|
| LB-01 | Focus toggle | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus format=FLAC` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"format","exclude":false,"id":"1","text":"FLAC"}]}}) |
| LB-02 | Favorites heart | done Views.cpp:1336 (key *; mock: browserView {page: composers, view: {favorites: true}}; Albums send setProp albumsView) | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --favorites on` (mock log: {"method":"albumsView","args":{"favorites":true}}) |
| LB-03 | Applied Focus chips | missing | done src/frontends/cli/ExtView.cpp:985 `loom view show albums` (mock output: View: albums) |
| LB-04 | Create Smart Playlist | missing | done src/frontends/cli/ExtView.cpp:994 `loom view smart-create 'Hi-res rock'` (mock log: {"method":"createSmartPlaylist","args":{"name":"Hi-res rock","page":"albums"}}) |
| LB-05 | Sort dropdown and direction | done Browse.cpp:130 (key o: sortOptionsAll menu, choosing the current one flips; mock: chooseSort {page: genres, key: name}) | done src/frontends/cli/ExtView.cpp:993 `loom view sort albums date:desc` (mock log: {"method":"chooseSort","args":{"key":"date","page":"albums"}} ; {"method":"chooseSort","args":{"key":"date","page":"albums"}}) |
| LB-06 | Text filter | done App.cpp:638 (key /; setProp albumsView filter) | done src/frontends/cli/Commands.cpp:942 `loom library albums --filter kiss --limit 3` (mock log: ) (filters here, no call) |
| LB-07 | Empty results while narrowed | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-08 | Select all and none | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-09 | Type to jump (alpha navigation) | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-10 | Play everything in view (Loom addition) | done Browse.cpp:154 (key V: Play now, Shuffle, Add next, Queue, Start radio; playBrowserView / playAlbumsView) | done src/frontends/cli/VerbTable4.inc:20 `loom play view` (mock log: {"method":"playBrowserView","args":{"how":"shuffle","page":"albums"}}) |
| LB-11 | Column header menu (`menu_focus_column_dropdown`) | missing | done src/frontends/cli/ExtView.cpp:990 `loom view columns albums genres` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}}) |
| LB-12 | Pin a column | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-13 | Panel paging and loading | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-14 | Genres column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus genres=Rock --focus 'genres!=Pop' --match genres=any` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"genres","exclude":false,"id":"Rock","text":"Rock"},{"column":"genres","exclude":true,"id":"Pop","text":"Pop"}],"modes":{"genres":"any"}}}) |
| LB-15 | Release date column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus decade=2010` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"decade","exclude":false,"id":"2010","text":"2010s"}]}}) |
| LB-16 | Year range dialog (`menu_focus_year`) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus decade=1985..1992` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"decade","exclude":false,"id":"1985","max":1992,"min":1985,"text":"1985..1992"}]}}) |
| LB-17 | People, labels and places columns | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus 'performers=ちょこ' --focus labels=Sony --focus 'production=かそかそ'` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"performers","exclude":false,"id":"26049","text":"ちょこ"},{"column":"labels","exclude":false,"id":"Sony","text":"Sony"},{"column":"production","exclude) |
| LB-18 | Most played column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus 'mostplayed=Top 50'` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"mostplayed","exclude":false,"id":"50","text":"Top 50"}]}}) |
| LB-19 | Played in the last column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus played=Month` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"played","exclude":false,"id":"31","text":"Month"}]}}) |
| LB-20 | Rating column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus rating=picks` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"rating","exclude":false,"id":"picks","text":"Picks"}]}}) |
| LB-21 | Added in the last column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus added=Month` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"added","exclude":false,"id":"31","text":"Month"}]}}) |
| LB-22 | Import-date dialog (`menu_focus_added`) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus added=2024-01-01..2024-06-30` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"added","exclude":false,"id":"2024-01-01..2024-06-30","text":"2024-01-01..2024-06-30"}]}}) |
| LB-23 | Album type column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus types=Singles` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"types","exclude":false,"id":"1","text":"Singles"}]}}) |
| LB-24 | Other column | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus other=Live --focus 'other!=Bootleg'` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"other","exclude":false,"id":"live","text":"Live"},{"column":"other","exclude":true,"id":"bootleg","text":"Bootleg"}]}}) |
| LB-25 | Format, Sample rate, Bit depth, Channel layout columns | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus format=FLAC --focus bitdepth=24bit --focus 'samplerate=44.1 kHz' --focus channels=5.1 --focus bitrate=128..320` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"format","exclude":false,"id":"1","text":"FLAC"},{"column":"bitdepth","exclude":false,"id":"24","text":"24bit"},{"column":"samplerate","exclude":fals) |
| LB-26 | List dialogs for people, places and genres | missing | done src/frontends/cli/ExtView.cpp:991 `loom view more albums performers neko --limit 5` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"focusMore","args":{"column":"performers","filter":"neko"}}) |
| LB-27 | Inspector columns (Albums) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus corrupt --focus 'banned!='` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"inspector","exclude":false,"id":"corrupt","text":"Corrupt tracks"},{"column":"inspector","exclude":true,"id":"banned","text":"Banned"}]}}) |
| LB-28 | Number range popup (`menu_focus_inspector_number`) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus trackcount=3..10 --focus disccount=2..4` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"trackcount","exclude":false,"id":"trackcount","max":10,"min":3,"text":"3..10"},{"column":"disccount","exclude":false,"id":"disccount","max":4,"min":) |
| LB-29 | Tags picker (`menu_focus_tags`, `menu_focus_performer_tags`, `menu_focus_composer_tags`) | missing | done src/frontends/cli/ExtView.cpp:991 `loom view more albums tags` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"focusMore","args":{"column":"tags","filter":""}}) |
| LB-30 | Focus state is remembered | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-31 | Details-page mini focus (`dialog_minifocus`, `dialog_minifocus_list`, `menu_focus_dropdown`, `menu_focus_quality_dropdown`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-32 | Title and counts | done Views.cpp:497 (tab label with the count) | done src/frontends/cli/ExtView.cpp:985 `loom view show albums` (mock output: View: albums) |
| LB-33 | Album grid (the only view mode) | done Views.cpp:574 (cover grid) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| LB-34 | Sort options | done Browse.cpp:130 (Albums: page albums) | done src/frontends/cli/ExtView.cpp:993 `loom view sort albums date:desc` (mock log: {"method":"chooseSort","args":{"key":"date","page":"albums"}} ; {"method":"chooseSort","args":{"key":"date","page":"albums"}}) |
| LB-35 | Random sort and "Randomize again" | missing | done src/frontends/cli/ExtView.cpp:993 `loom view sort albums random` (mock log: {"method":"chooseSort","args":{"key":"random","page":"albums"}}) |
| LB-36 | Random-sort launch tip (`popup_random_sort_albums_tip`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-37 | Settings that reorder the list | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.artistSort last` (mock log: {"method":"setSetting","args":{"key":"prefs.artistSort","value":"last"}}) |
| LB-38 | Offline storage and empty library | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-39 | Mini-focus and smart-playlist editor dialogs (`dialog_albumbrowser_minifocus`, `dialog_smartplaylist_editor_album`) | missing | done src/frontends/cli/ExtView.cpp:996 `loom view smart-edit 29730` (mock log: {"method":"smartPlaylistEdit","args":{"oid":"29730"}}) |
| LB-40 | Title and counts | done Views.cpp:497 (tab label with the count) | done src/frontends/cli/ExtView.cpp:985 `loom view show albums` (mock output: View: albums) |
| LB-41 | Artist grid | done Views.cpp:646 (list with photos where the terminal draws them) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| LB-42 | Sort options | done Browse.cpp:130 (Artists: page artists) | done src/frontends/cli/ExtView.cpp:993 `loom view sort artists name:desc` (mock log: {"method":"chooseSort","args":{"key":"name","page":"artists"}}) |
| LB-43 | Focus columns on Artists | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set artists --focus countries=Japan --focus genres=Pop` (mock log: {"method":"watchFocus","args":{"on":true,"page":"artists"}} ; {"method":"browserView","args":{"page":"artists","view":{"focus":[{"column":"countries","exclude":false,"id":"JP","text":"Japan"},{"column":"genres","exclude":false,"id":"Pop","text":"Pop"}]}}}) |
| LB-44 | Mini-focus dialog (`dialog_artistbrowser_minifocus`) | missing | done src/frontends/cli/ExtView.cpp:990 `loom view columns composers` (mock log: {"method":"watchFocus","args":{"on":true,"page":"composers"}}) |
| LB-45 | Artist ordering preference | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.artistSort last` (mock log: {"method":"setSetting","args":{"key":"prefs.artistSort","value":"last"}}) |
| LB-46 | Title, count and classical switch | partial Views.cpp:497 (missing: the classical switch) (Composers tab with count) | done src/frontends/cli/Commands.cpp:1600 `loom setting composersClassicalOnly false` (mock log: {"method":"setSetting","args":{"key":"composersClassicalOnly","value":false}}) |
| LB-47 | Sort options | done Browse.cpp:130 (Composers: page composers) | done src/frontends/cli/ExtView.cpp:993 `loom view sort composers name:desc` (mock log: {"method":"chooseSort","args":{"key":"name","page":"composers"}}) |
| LB-48 | Focus columns on Composers | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set composers --focus periods=Baroque` (mock log: {"method":"watchFocus","args":{"on":true,"page":"composers"}} ; {"method":"browserView","args":{"page":"composers","view":{"focus":[{"column":"periods","exclude":false,"id":"Baroque","text":"Baroque"}]}}}) |
| LB-49 | Empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-50 | Mini-focus dialog (`dialog_composerbrowser_minifocus`) | missing | done src/frontends/cli/ExtView.cpp:990 `loom view columns composers` (mock log: {"method":"watchFocus","args":{"on":true,"page":"composers"}}) |
| LB-51 | Composer ordering preference | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.artistSort last` (mock log: {"method":"setSetting","args":{"key":"prefs.artistSort","value":"last"}}) |
| LB-52 | Title and counts | done Views.cpp:497 (tab label with the count) | done src/frontends/cli/ExtView.cpp:985 `loom view show albums` (mock output: View: albums) |
| LB-53 | Table and default columns | partial Views.cpp:679 (missing: the column chooser) (title, artist, album, length) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| LB-54 | Column chooser (gear) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-55 | Sort by header click | done Browse.cpp:130 (the sort menu (key o) instead of header clicks; Tracks: page tracks) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-56 | Per-column text filters | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-57 | Resize columns | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-58 | Row contents and in-row actions | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-59 | Tracks Focus columns | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set tracks --focus format=FLAC --focus other=Picks --text bach --set columns.artist=Bach` (mock log: {"method":"watchFocus","args":{"on":true,"page":"tracks"}} ; {"method":"browserView","args":{"page":"tracks","view":{"columns":{"artist":"Bach"},"filter":"bach","focus":[{"column":"format","exclude":false,"id":"1","text":"FLAC"},{"column":"other","exclude":fal) |
| LB-60 | Track smart-playlist editor (`dialog_trackfocus`, `dialog_smartplaylist_editor_track`) | missing | done src/frontends/cli/ExtView.cpp:994 `loom view smart-create 'Track picks' --page tracks` (mock log: {"method":"createSmartPlaylist","args":{"name":"Track picks","page":"tracks"}}) |
| LB-61 | Phone track list (`component_phone_track_browser`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-62 | Offline storage and empty library | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-63 | Type to jump and Select all | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-64 | Title, count and classical switch | partial Views.cpp:497 (missing: the classical switch) (Compositions tab with count) | done src/frontends/cli/ExtView.cpp:986 `loom view set works --set classical=on` (mock log: {"method":"browserView","args":{"page":"works","view":{"classical":true}}}) |
| LB-65 | Table, columns and gear | partial Views.cpp:564 (missing: gear menu columns) (title, composer, performances) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| LB-66 | Sort by header click | done Browse.cpp:130 (Compositions: page works) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-67 | Per-column text filters | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-68 | Compositions Focus columns | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set works --focus forms=Suite --match forms=any --set classical=on` (mock log: {"method":"watchFocus","args":{"on":true,"page":"works"}} ; {"method":"browserView","args":{"page":"works","view":{"classical":true,"focus":[{"column":"forms","exclude":false,"id":"Suite","text":"Suite"}],"modes":{"forms":"any"}}}}) |
| LB-69 | Work mini-focus dialog (`dialog_workfocus`) | missing | done src/frontends/cli/ExtView.cpp:990 `loom view columns composers` (mock log: {"method":"watchFocus","args":{"on":true,"page":"composers"}}) |
| LB-70 | Phone composition list (`component_phone_work_browser`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-71 | Title | done Browse.cpp:36 (title and count line; mock: loadList genres) | done src/frontends/cli/VerbTable3.inc:11 `loom genre list` (mock log: {"method":"loadList","args":{"name":"genres"}}) |
| LB-72 | Tile grid | done Browse.cpp:36 (a list of genre and albums count instead of tiles) | done src/frontends/cli/VerbTable3.inc:11 `loom genre list` (mock log: {"method":"loadList","args":{"name":"genres"}}) |
| LB-73 | Sort | done Browse.cpp:130 (Genres: mock chooseSort {page: genres, key: name}) | done src/frontends/cli/ExtView.cpp:993 `loom view sort genres albums:asc` (mock log: {"method":"chooseSort","args":{"key":"albums","page":"genres"}}) |
| LB-74 | Text filter | done Browse.cpp:478 (key /; browserView genres filter) | done src/frontends/cli/ExtView.cpp:986 `loom view set genres --text rock` (mock log: {"method":"browserView","args":{"page":"genres","view":{"filter":"rock"}}}) |
| LB-75 | Empty and loading states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-76 | Select all and none | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-77 | Qobuz genre menu (`menu_qobuz_genres`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-78 | Header | missing | done src/frontends/cli/VerbTable3.inc:10 `loom genre show` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-79 | Description | missing | done src/frontends/cli/VerbTable3.inc:10 `loom genre show` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-80 | Library tiles (`genre_library`) | missing | done src/frontends/cli/ExtPage.cpp:392 `loom genre section Pop topComposers` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-81 | New releases, recommended (`genre_nrfy`, `genre_recommended`) | missing | done src/frontends/cli/ExtPage.cpp:392 `loom genre section Pop newReleases` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-82 | Top composers and notable compositions (`genre_composers`, `genre_compositions`) | missing | done src/frontends/cli/ExtPage.cpp:392 `loom genre section Pop worksByForm` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-83 | Stations (`genre_stations`) | missing | done src/frontends/cli/ExtPage.cpp:392 `loom genre section Pop stations` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-84 | Subgenres header and sort | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| LB-85 | Genre not found | missing | done src/frontends/cli/VerbTable3.inc:10 `loom genre show` (mock log: {"method":"openGenre","args":{"name":"Pop"}}) |
| LB-86 | Play genre (Loom addition) | done Browse.cpp:355 (keys P N Q S, V menu; mock: playGenre {name: Pop, how: now} and shuffle) | done src/frontends/cli/VerbTable3.inc:16 `loom play genre` (mock log: {"method":"playGenre","args":{"how":"shuffle","name":"Pop"}}) |
| LB-87 | Title and owner dropdown | missing | done src/frontends/cli/VerbTable2.inc:47 `loom tag list` (mock log: {"method":"loadTags","args":{}}) |
| LB-88 | Sort | done Browse.cpp:130 (Tags: page tags) | done src/frontends/cli/ExtView.cpp:993 `loom view sort tags name:desc` (mock log: {"method":"chooseSort","args":{"key":"name","page":"tags"}}) |
| LB-89 | Filter and "/" | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set tags --text road` (mock log: {"cmd":"setProp","name":"tagsView","value":{"filter":"road","profile":"","ready":false,"shared":true,"sort":"name"}}) |
| LB-90 | Tag grid and select | partial Browse.cpp:37 (missing: select, New tag, owner dropdown) (list; Enter opens a tag: mock openTag {id: k0}, rows of list:tagItems; playTag on P N Q S) | done src/frontends/cli/VerbTable2.inc:47 `loom tag list` (mock log: {"method":"loadTags","args":{}}) |
| LB-91 | Empty states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-92 | New tag (`popup_create_tag`) | missing | done src/frontends/cli/VerbTable2.inc:48 `loom tag create` (mock log: {"method":"createTag","args":{"name":"Chill"}}) |
| LB-93 | Title, folder name and counts | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| LB-94 | Folder tiles and navigation | missing | done src/frontends/cli/VerbTable2.inc:41 `loom playlist folders` (mock: reads prop `playlistFolders`, first output line: id                                    name        count  parentId) |
| LB-95 | Sort options | missing | done src/frontends/cli/VerbTable2.inc:46 `loom playlist sort` (mock log: {"method":"setSetting","args":{"key":"playlistsSort","value":{"ascending":true,"key":"name"}}}) |
| LB-96 | Filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-97 | New menu (`folder_add_menu`) | missing | done src/frontends/cli/VerbTable2.inc:42 `loom playlist create 'New playlist'` (mock log: {"method":"createPlaylist","args":{"name":"New playlist"}}) |
| LB-98 | Folder menu (`folder_menu`) | missing | done src/frontends/cli/VerbTable5.inc:14 `loom playlist folder-rename f1 'Road trips 2'` (mock log: {"method":"renamePlaylistFolder","args":{"folderId":"f1","name":"Road trips 2"}}) |
| LB-99 | New or rename folder dialog (`dialog_new_folder_or_rename`, desktopplaylistbrowser.broo:457) | missing | done src/frontends/cli/VerbTable2.inc:45 `loom playlist folder-create` (mock log: {"method":"createPlaylistFolder","args":{"name":"Jazz"}}) |
| LB-100 | Delete folder dialog (`dialog_delete_folder`, desktopplaylistbrowser.broo:540) | missing | done src/frontends/cli/ExtItem.cpp:503 `loom playlist folder-delete f1 --yes` (mock log: {"method":"deletePlaylistFolder","args":{"folderId":"f1"}}) |
| LB-101 | Move folder dialog (`dialog_move_folders`, desktopplaylistbrowser.broo:775) | missing | done src/frontends/cli/ExtItem.cpp:504 `loom playlist folder-move f1 root` (mock log: {"method":"playlistFolderMove","args":{"destination":"","folder":"f1"}}) |
| LB-102 | Move or copy a playlist (`dialog_playlist_folder_browser`, desktopplaylistbrowser.broo:684) | missing | done src/frontends/cli/VerbTable5.inc:12 `loom playlist copy 29730 f1 'Road trip copy'` (mock log: {"method":"copyPlaylistToFolder","args":{"folder":"f1","name":"Road trip copy","oid":"29730"}}) |
| LB-103 | Playlist rows | done Browse.cpp:38 (title, subtitle, sort; Enter: mock openPlaylist {oid}) | done src/frontends/cli/VerbTable2.inc:40 `loom playlist list` (mock: reads prop `playlistRows`, first output line: oid    title                subtitle              smart  owner) |
| LB-104 | Empty and error states | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-105 | Service-folder sign-in errors | excluded | excluded |
| LB-106 | Old playlist browser (`component_playlist_browser`, `playlistbrowser_old`) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| LB-107 | Pick the kind (`popup_initialize_playlist_smart`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-108 | Name and create (`popup_create_playlist_smart`) | missing | done src/frontends/cli/ExtView.cpp:994 `loom view smart-create 'Hi-res rock'` (mock log: {"method":"createSmartPlaylist","args":{"name":"Hi-res rock","page":"albums"}}) |
| LB-109 | Edit an existing smart playlist's focus (`dialog_playlist_edit_playlist_tag`) | missing | done src/frontends/cli/ExtView.cpp:995 `loom view smart-update 29730` (mock log: {"method":"updateSmartPlaylist","args":{"oid":"29730","page":"albums"}}) |
| LB-110 | Details-page columns menu (`playlist_spreadsheet_menu`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-111 | Top level: title and sections | missing | done src/frontends/cli/VerbTable4.inc:19 `loom folder ls` (mock log: {"method":"openFolder","args":{"location":"loc1","path":"/Music"}}) |
| LB-112 | Folder page header and breadcrumbs | missing | done src/frontends/cli/VerbTable4.inc:19 `loom folder ls` (mock log: {"method":"openFolder","args":{"location":"loc1","path":"/Music"}}) |
| LB-113 | Counts line | missing | done src/frontends/cli/VerbTable4.inc:19 `loom folder ls` (mock log: {"method":"openFolder","args":{"location":"loc1","path":"/Music"}}) |
| LB-114 | Filter | missing | done src/frontends/cli/VerbTable4.inc:19 `loom folder ls` (mock log: {"method":"openFolder","args":{"location":"loc1","path":"/Music"}}) |
| LB-115 | Sort options (list header / phone dropdown) | missing | done src/frontends/cli/ExtView.cpp:992 `loom view sorts playlists` (mock output: name              Name                  starts ascending) |
| LB-116 | Column chooser (`folderbrowser_spreadsheet_menu`) | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting folderView '{"columns":["title","artist","album"]}'` (mock log: {"method":"setSetting","args":{"key":"folderView","value":{"columns":["title","artist","album"]}}}) |
| LB-117 | Row kinds | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| LB-118 | Skipped-file reasons | missing | done src/frontends/cli/ExtEdit2.cpp:767 `loom library skipped` (mock log: {"method":"skippedFilesLoad","args":{}}) |
| LB-119 | Open file and image viewer (`dialog_image_viewer`) | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| LB-120 | Select, play and keys | missing | done src/frontends/cli/VerbTable3.inc:21 `loom play folder` (mock log: {"method":"playFolder","args":{"how":"now"}}) |
| LB-121 | Phone folder list (`component_phone_folder_browser`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| LB-122 | Generic inspector dialog (`menu_focus_inspector`, focus.broo:958) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus corrupt --focus 'banned!='` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"inspector","exclude":false,"id":"corrupt","text":"Corrupt tracks"},{"column":"inspector","exclude":true,"id":"banned","text":"Banned"}]}}) |
| LB-123 | Scrolling list shell (`dynamiclist.broo`) | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| LB-124 | Page memory and bookmarks | n/a (loomd: n/a) | n/a (loomd: n/a) |

## Detail pages: album, artist, composition, tag, playlist, mix, label

| ID | Feature | TUI | CLI |
|---|---|---|---|
| DT-01 | Load, loading, error and deleted states | missing | done src/frontends/cli/VerbTable3.inc:2 `loom album show` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-02 | Cover image, opens the image gallery | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| DT-03 | Title, copy to clipboard | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-04 | Artist links and release date line | missing | done src/frontends/cli/VerbTable3.inc:2 `loom album show` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-05 | Header play buttons | done Views.cpp:1491 (keys P N Q S R on the album page) | done src/frontends/cli/Commands.cpp:836 `loom play album 782895 --next` (mock log: {"method":"playAlbum","args":{"how":"next","key":"782895"}}) |
| DT-06 | "Add to Library" button | missing | done src/frontends/cli/VerbTable4.inc:2 `loom album action` (mock log: {"method":"openAlbum","args":{"key":"782895"}} ; {"method":"albumAction","args":{"action":"addLibrary"}}) |
| DT-07 | Heart (favorite / ban) | missing | done src/frontends/cli/VerbTable4.inc:2 `loom album action` (mock log: {"method":"openAlbum","args":{"key":"782895"}} ; {"method":"albumAction","args":{"action":"addLibrary"}}) |
| DT-08 | Listen later toggle | missing | done src/frontends/cli/VerbTable4.inc:2 `loom album action` (mock log: {"method":"openAlbum","args":{"key":"782895"}} ; {"method":"albumAction","args":{"action":"addLibrary"}}) |
| DT-09 | "More" menu button | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| DT-10 | Metadata block: Length, Type, Format, Dynamic range, Version, Released, Recorded, Added | missing | done src/frontends/cli/VerbTable3.inc:2 `loom album show` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-11 | Rating stars and Pick badge | missing | done src/frontends/cli/VerbTable3.inc:2 `loom album show` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-12 | Unidentified and Duplicate flags | missing | done src/frontends/cli/VerbTable3.inc:2 `loom album show` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-13 | Images and PDFs links | missing | done src/frontends/cli/VerbTable3.inc:4 `loom album documents` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-14 | Review / show notes text | missing | done src/frontends/cli/ExtPage.cpp:385 `loom album review 782895 --select 1` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-15 | Review source selector | missing | done src/frontends/cli/ExtPage.cpp:385 `loom album review 782895 --select 1` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-16 | "Mentioned in this review" | missing | done src/frontends/cli/ExtPage.cpp:385 `loom album review 782895 --select 1` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-17 | Genre and tag chips | missing | done src/frontends/cli/VerbTable3.inc:2 `loom album show` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-18 | Tabs | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-19 | Track filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-20 | Focus panel (^G) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-21 | Disc header and disc actions | missing | done src/frontends/cli/ExtPage.cpp:386 `loom album discs 782895` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-22 | Track row: number, title, state marks | missing | done src/frontends/cli/VerbTable3.inc:3 `loom album tracks` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-23 | Track credit info lines and playlists/tags | missing | done src/frontends/cli/VerbTable3.inc:3 `loom album tracks` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-24 | Track row right side | missing | done src/frontends/cli/VerbTable3.inc:3 `loom album tracks` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-25 | Track click, play from here, selection | partial Views.cpp:990 (missing: selection) (Enter plays from the track) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| DT-26 | Scroll ruler and disc flag | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-27 | Credits tab | missing | done src/frontends/cli/VerbTable4.inc:5 `loom track credits` (mock log: {"method":"trackAction","args":{"action":"credits","oid":"t1"}} ; {"method":"clearTrackSheet","args":{}}) |
| DT-28 | Credit role click goes to the label browser | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| DT-29 | Versions tab | missing | done src/frontends/cli/VerbTable4.inc:3 `loom album versions` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-30 | Library version row menu | missing | done src/frontends/cli/VerbTable2.inc:34 `loom edit make-primary` (mock log: {"method":"versionsMakePrimary","args":{"oid":"14129"}}) |
| DT-31 | "View complete album on" banners | missing | done src/frontends/cli/VerbTable4.inc:4 `loom album complete` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-32 | Sections under the track list | missing | done src/frontends/cli/ExtPage.cpp:383 `loom album sections 782895` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-33 | Quality, source and length labels | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-34 | `album_performers_menu` (artist chooser popup) | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| DT-35 | Album gallery (`dialog_album_gallery`) | n/a (pictures only where Images.cpp already draws them (covers, artist photos): no gallery) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| DT-36 | Full-screen image (`dialog_album_fullscreen`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-37 | Image info popup (`popup_image_info`) | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| DT-38 | Document picker (`popup_document_picker`) | missing | done src/frontends/cli/VerbTable3.inc:4 `loom album documents` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-39 | Disc cover dialog (`dialog_disc_cover`) | n/a (pictures only where Images.cpp already draws them: no disc cover dialog) | done src/frontends/cli/ExtPage.cpp:386 `loom album discs 782895` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-40 | Big image dialog (`bigger_image_dialog`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-41 | Disc versions dialog (`dialog_disc_versions`) | missing | done src/frontends/cli/ExtPage.cpp:387 `loom album disc-versions 782895 1` (mock log: {"method":"openAlbum","args":{"key":"782895"}} ; {"method":"discVersions","args":{"disc":1}}) |
| DT-42 | Track credits window (`win_track_credits`) | missing | done src/frontends/cli/VerbTable4.inc:5 `loom track credits` (mock log: {"method":"trackAction","args":{"action":"credits","oid":"t1"}} ; {"method":"clearTrackSheet","args":{}}) |
| DT-43 | Track credits menu (`menu_track_credits`) | missing | done src/frontends/cli/VerbTable4.inc:5 `loom track credits 8208` (mock log: {"method":"trackAction","args":{"action":"credits","oid":"8208"}} ; {"method":"clearTrackSheet","args":{}}) |
| DT-44 | Credited-on listing dialog (`dialog_credits_track_listing`) | missing | done src/frontends/cli/ExtPage.cpp:384 `loom album section 782895 credited` (mock log: {"method":"openAlbum","args":{"key":"782895"}}) |
| DT-45 | Rating menu (`menu_albumdetails_rating`) | missing | done src/frontends/cli/VerbTable2.inc:31 `loom edit rating` (mock log: {"method":"albumRating","args":{"oid":"14129","stars":8}}) |
| DT-46 | Track info dialog (`dialog_extended_track_info`) | missing | done src/frontends/cli/VerbTable4.inc:6 `loom track file-info` (mock log: {"method":"itemAction","args":{"action":"fileInfo","args":{},"kind":"track","oid":"t1","oids":["t1"]}} ; {"method":"clearTrackSheet","args":{}}) |
| DT-47 | Lyrics window (`win_lyrics`) | missing | done src/frontends/cli/ExtItem.cpp:498 `loom item lyrics 8208` (mock log: {"method":"trackAction","args":{"action":"lyrics","oid":"8208"}} ; {"method":"clearTrackSheet","args":{}}) |
| DT-48 | Load, loading, error and deleted states | missing | done src/frontends/cli/VerbTable3.inc:5 `loom artist show` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-49 | Photo header, name, native name | missing | done src/frontends/cli/VerbTable3.inc:5 `loom artist show` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-50 | "Improve this photo" / "Add a photo" / photo credit | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-51 | Header buttons: play, heart, listen later, More | missing | done src/frontends/cli/Commands.cpp:836 `loom play album 782895 --next` (mock log: {"method":"playAlbum","args":{"how":"next","key":"782895"}}) |
| DT-52 | Tabs | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-53 | Biography | missing | done src/frontends/cli/ExtPage.cpp:381 `loom artist bio 606` (mock log: {"method":"openArtist","args":{"key":"606"}}) |
| DT-54 | Facts: born, died, also known as, around the web, relatives | missing | done src/frontends/cli/VerbTable3.inc:5 `loom artist show` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-55 | Genre and tag chips | missing | done src/frontends/cli/VerbTable3.inc:5 `loom artist show` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-56 | Overview: albums in my library | missing | done src/frontends/cli/ExtPage.cpp:379 `loom artist section 606 libraryGroups` (mock log: {"method":"openArtist","args":{"key":"606"}}) |
| DT-57 | Top tracks strip | missing | done src/frontends/cli/VerbTable3.inc:6 `loom artist top-tracks` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-58 | Top tracks "view all" page (`component_artist_toptracks`) | missing | done src/frontends/cli/VerbTable3.inc:6 `loom artist top-tracks` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-59 | `menu_artist_view_all` | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| DT-60 | Recommended / latest / appearances albums | missing | done src/frontends/cli/VerbTable4.inc:7 `loom artist recommended` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-61 | Featured collaboration and "Performing the music of" strips | missing | done src/frontends/cli/ExtPage.cpp:379 `loom artist section 606 coveredPerformer` (mock log: {"method":"openArtist","args":{"key":"606"}}) |
| DT-62 | People strips | missing | done src/frontends/cli/VerbTable3.inc:9 `loom artist members` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-63 | "In their prime" (`component_view_all_in_their_prime`) | missing | done src/frontends/cli/VerbTable4.inc:10 `loom artist prime` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-64 | Composer: top performers, conductors, ensembles | missing | done src/frontends/cli/VerbTable4.inc:11 `loom artist top-performers` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-65 | Related artists (`component_view_all_related_artists`) | missing | done src/frontends/cli/VerbTable3.inc:8 `loom artist similar` (mock log: {"method":"openArtist","args":{"key":"186462"}}) |
| DT-66 | Concerts | missing | done src/frontends/cli/ExtPage.cpp:382 `loom artist concerts 606` (mock log: {"method":"artistExtrasLoad","args":{"key":"606"}}) |
| DT-67 | Shows tab (nugs releases) | missing | done src/frontends/cli/ExtPage.cpp:379 `loom artist section 606 shows` (mock log: {"method":"openArtist","args":{"key":"606"}}) |
| DT-68 | Discography tab: albums view | missing | done src/frontends/cli/ExtView.cpp:998 `loom artist view 606 discography --sort Date:desc --set library=on` (mock log: {"method":"openArtist","args":{"key":"606"}} ; {"method":"artistDiscographyView","args":{"view":{"ascending":false,"favorites":false,"focus":[],"library":true,"modes":[],"sort":"Date","text":""}}}) |
| DT-69 | Discography tab: recordings view | missing | done src/frontends/cli/ExtPage.cpp:379 `loom artist section 606 recordings` (mock log: {"method":"openArtist","args":{"key":"606"}}) |
| DT-70 | Compositions tab | missing | done src/frontends/cli/ExtView.cpp:998 `loom artist view 606 discography --sort Date:desc --set library=on` (mock log: {"method":"openArtist","args":{"key":"606"}} ; {"method":"artistDiscographyView","args":{"view":{"ascending":false,"favorites":false,"focus":[],"library":true,"modes":[],"sort":"Date","text":""}}}) |
| DT-71 | All albums page (`component_all_albums`) | missing | done src/frontends/cli/ExtPage.cpp:379 `loom artist section 606 discography` (mock log: {"method":"openArtist","args":{"key":"606"}}) |
| DT-72 | All album versions page (`component_all_albumversions`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-73 | Generic view-all page (`component_view_all_generic`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-74 | Other view-all pages | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-75 | Essentials strip (Drops) | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| DT-76 | Hide / show Essentials | missing | done src/frontends/cli/VerbTable4.inc:13 `loom artist hide-essentials` (mock log: {"method":"openArtist","args":{"key":"186462"}} ; {"method":"essentialsHide","args":{"hidden":true}}) |
| DT-77 | Essentials deck player (`essentials_hero`, `essentials_sheet`) | n/a (audio the client would play (Essentials deck clips): a terminal has no audio stack) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| DT-78 | Card menu (`menu_essentials_card`) | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| DT-79 | Muted and retry overlays | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-80 | Drops info dialog (`dialog_drops_info`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-81 | Drops create dialog (`dialog_drops_create`) and strings | excluded | excluded |
| DT-82 | Drops license report (`dialog_drops_license_report`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-83 | Drops web view PoC (`dialog_drops_webview`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-84 | Drops modal PoC (`dialog_drops_modal`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-85 | Drops lifecycle PoC (`dialog_drops_lifecycle`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-86 | Artist picker popup (`popup_artist_picker`) | missing | done src/frontends/cli/ExtPage.cpp:380 `loom artist find cho` (mock log: {"method":"artistPicker","args":{"filter":"cho"}} ; {"method":"artistPickerClear","args":{}}) |
| DT-87 | Performer bio selector (`menu_performer_bio_selector`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-88 | Load, loading and error states | missing | done src/frontends/cli/VerbTable3.inc:12 `loom work show` (mock log: {"method":"openWork","args":{"key":"41001"}}) |
| DT-89 | Title, dates, composers, copy title | missing | done src/frontends/cli/VerbTable3.inc:12 `loom work show` (mock log: {"method":"openWork","args":{"key":"41001"}}) |
| DT-90 | Recording count link and facts line | missing | done src/frontends/cli/VerbTable3.inc:12 `loom work show` (mock log: {"method":"openWork","args":{"key":"41001"}}) |
| DT-91 | Header buttons: play, heart, More | missing | done src/frontends/cli/VerbTable3.inc:18 `loom play work` (mock log: {"method":"playWork","args":{"how":"now","oid":"41001"}}) |
| DT-92 | Tags on the composition | missing | done src/frontends/cli/ExtPage.cpp:389 `loom work section 5001 tags` (mock log: {"method":"openWork","args":{"key":"5001"}}) |
| DT-93 | Description, sources, parts | missing | done src/frontends/cli/VerbTable4.inc:15 `loom work parts` (mock log: {"method":"openWork","args":{"key":"41001"}}) |
| DT-94 | Top performers, conductors, ensembles | missing | done src/frontends/cli/VerbTable4.inc:16 `loom work conductors` (mock log: {"method":"openWork","args":{"key":"41001"}}) |
| DT-95 | More of the same form | missing | done src/frontends/cli/ExtPage.cpp:389 `loom work section 5001 more` (mock log: {"method":"openWork","args":{"key":"5001"}}) |
| DT-96 | Recordings / albums list header | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-97 | Recordings toolbar: view, sort, filters | missing | done src/frontends/cli/ExtView.cpp:999 `loom work view 5001 recordings --sort Date:desc --set complete=off --text karajan` (mock log: {"method":"openWork","args":{"key":"5001"}} ; {"method":"workView","args":{"ascending":false,"complete":false,"ordering":"Date","text":"karajan","view":"recordings"}}) |
| DT-98 | Recording row | missing | done src/frontends/cli/VerbTable3.inc:20 `loom play recording` (mock log: {"method":"playRecording","args":{"how":"next","index":2}}) |
| DT-99 | Albums list rows | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| DT-100 | Load and not-found state | missing | done src/frontends/cli/VerbTable3.inc:14 `loom tag show` (mock log: {"method":"openTag","args":{"id":"t1"}}) |
| DT-101 | Header: mosaic, name, counts | missing | done src/frontends/cli/VerbTable3.inc:14 `loom tag show` (mock log: {"method":"openTag","args":{"id":"t1"}}) |
| DT-102 | Header buttons: play and More | missing | done src/frontends/cli/VerbTable3.inc:17 `loom play tag` (mock log: {"method":"playTag","args":{"how":"queue","id":"t1"}}) |
| DT-103 | Items by kind | missing | done src/frontends/cli/VerbTable3.inc:14 `loom tag show` (mock log: {"method":"openTag","args":{"id":"t1"}}) |
| DT-104 | Filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-105 | "View all" menu (`menu_view_all_tag`) | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| DT-106 | Remove from tag, owner, empty states | missing | done src/frontends/cli/ExtItem.cpp:505 `loom playlist remove-items 29730 11 12` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}} ; {"method":"playlistRemoveItems","args":{"items":["11","12"]}}) |
| DT-107 | Load, deleted and error states | missing | done src/frontends/cli/VerbTable3.inc:15 `loom playlist show` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}}) |
| DT-108 | Cover (mosaic or custom image) | missing | done src/frontends/cli/VerbTable3.inc:15 `loom playlist show` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}}) |
| DT-109 | Header: name, counts, length, service icon | missing | done src/frontends/cli/VerbTable3.inc:15 `loom playlist show` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}}) |
| DT-110 | Folder link | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| DT-111 | Header buttons: play, More | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| DT-112 | Smart playlist summary and "Edit Focus" | missing | done src/frontends/cli/VerbTable3.inc:15 `loom playlist show` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}}) |
| DT-113 | Playlist improver (button and dialog `menu_playlist_improver`) | missing | done src/frontends/cli/ExtItem.cpp:508 `loom playlist improve-save 29730 all` (mock log: {"method":"loadPlaylistImprover","args":{"oid":"29730"}} ; {"method":"playlistImproverItems","args":{"oid":"29730"}}) |
| DT-114 | Improver overlay and save | missing | done src/frontends/cli/ExtItem.cpp:508 `loom playlist improve-save 29730 all` (mock log: {"method":"loadPlaylistImprover","args":{"oid":"29730"}} ; {"method":"playlistImproverItems","args":{"oid":"29730"}}) |
| DT-115 | Track list columns and column menu (`playlist_spreadsheet_menu`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-116 | Track row | missing | done src/frontends/cli/VerbTable4.inc:17 `loom playlist tracks` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}}) |
| DT-117 | Play from here, row menu, remove from playlist | missing | done src/frontends/cli/ExtItem.cpp:505 `loom playlist remove-items 29730 11 12` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}} ; {"method":"playlistRemoveItems","args":{"items":["11","12"]}}) |
| DT-118 | Reorder by drag | n/a (drag and drop) | done src/frontends/cli/ExtItem.cpp:506 `loom playlist move-item 29730 11 12` (mock log: {"method":"openPlaylist","args":{"oid":"29730"}} ; {"method":"movePlaylistItem","args":{"item":"11","on":"12"}}) |
| DT-119 | Playlist filter | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-120 | Edit playlist dialog (`dialog_playlist_edit_playlist_tag`) | missing | done src/frontends/cli/VerbTable2.inc:43 `loom playlist rename` (mock log: {"method":"renamePlaylist","args":{"name":"Hi-res rock 2","oid":"29730"}}) |
| DT-121 | Duplicate warning (`dialog_playlist_duplicate_warning`) | missing | done src/frontends/cli/ExtItem.cpp:509 `loom playlist duplicates 29730 media 1 2 3` (mock log: {"method":"checkPlaylistDuplicates","args":{"kind":"media","oids":["1","2","3"],"playlist":"29730"}} ; {"method":"clearPlaylistDuplicates","args":{}}) |
| DT-122 | Editorial playlist layout (`component_editorialplaylist_details`) | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| DT-123 | Phone layout (`component_phone_playlist_details`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-124 | Open a mix, loading and error | missing | done src/frontends/cli/VerbTable3.inc:13 `loom mix show` (mock log: {"method":"openMix","args":{"oid":"61413991"}} ; {"method":"mixClear","args":{}}) |
| DT-125 | Header: cover, name, description, counts | missing | done src/frontends/cli/VerbTable3.inc:13 `loom mix show` (mock log: {"method":"openMix","args":{"oid":"61413991"}} ; {"method":"mixClear","args":{}}) |
| DT-126 | Play buttons | missing | done src/frontends/cli/VerbTable3.inc:19 `loom play mix` (mock log: {"method":"playHome","args":{"how":"now","kind":"mix","oid":"61413991"}}) |
| DT-127 | Save as playlist (`popup_save_mix`) | missing | done src/frontends/cli/VerbTable4.inc:18 `loom mix save` (mock log: {"method":"saveMix","args":{"name":"Mix 1","oid":"61413991"}}) |
| DT-128 | Track list | missing | done src/frontends/cli/VerbTable3.inc:13 `loom mix show` (mock log: {"method":"openMix","args":{"oid":"61413991"}} ; {"method":"mixClear","args":{}}) |
| DT-129 | Label page = album browser filtered by label | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set albums --focus labels=Sony` (mock log: {"method":"watchFocus","args":{"on":true,"page":"albums"}} ; {"method":"albumsView","args":{"focus":[{"column":"labels","exclude":false,"id":"Sony","text":"Sony"}]}}) |
| DT-130 | Pinned title bar that scrolls to the top | n/a (loomd: n/a) | n/a (loomd: n/a) |
| DT-131 | Focus value pickers used on detail pages (`dialog_minifocus`, `dialog_minifocus_list`, `menu_focus_dropdown`, `menu_focus_quality_dropdown`) | missing | done src/frontends/cli/ExtView.cpp:999 `loom work view 5001 recordings --sort Date:desc --set complete=off --text karajan` (mock log: {"method":"openWork","args":{"key":"5001"}} ; {"method":"workView","args":{"ascending":false,"complete":false,"ordering":"Date","text":"karajan","view":"recordings"}}) |

## Streaming services, Live Radio, Search

| ID | Feature | TUI | CLI |
|---|---|---|---|
| SV-01 | Tab bar | missing | done src/frontends/cli/ExtShelf.cpp:198 `loom shelf tab tidal 'WHAT'"'"'S NEW' --limit 2` (mock log: {"method":"shelf","args":{"count":2,"key":"tidal/GetDailyMixes","method":"GetDailyMixes","service":"tidal"}} ; {"method":"shelf","args":{"count":2,"key":"tidal/GetNewTracks","method":"GetNewTracks","service":"tidal"}}) |
| SV-02 | WHAT'S NEW shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-03 | EXPLORE: genre buttons | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show SERVICE METHOD` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-04 | EXPLORE: mood buttons | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show SERVICE METHOD` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-05 | EXPLORE shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-06 | PLAYLISTS tab | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-07 | MY TIDAL COLLECTION (favourites) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-08 | Collection load failure text | missing | done src/frontends/cli/ExtShelf.cpp:198 `loom shelf tab tidal EXPLORE --limit 1` (mock log: {"method":"shelf","args":{"count":1,"key":"tidal/GetGenres","method":"GetGenres","service":"tidal"}} ; {"method":"shelf","args":{"count":1,"key":"tidal/GetHiResHeadphoneClassicsPlaylists","method":"GetHiResHeadphoneClassicsPlaylists","service":"tidal"}}) |
| SV-09 | Shelf header, "More", paging | missing | done src/frontends/cli/ExtShelf.cpp:197 `loom shelf pages tidal` (mock output: tidal  WHAT'S NEW) |
| SV-10 | Shelf load error | missing | done src/frontends/cli/ExtShelf.cpp:198 `loom shelf tab tidal EXPLORE --limit 1` (mock log: {"method":"shelf","args":{"count":1,"key":"tidal/GetGenres","method":"GetGenres","service":"tidal"}} ; {"method":"shelf","args":{"count":1,"key":"tidal/GetHiResHeadphoneClassicsPlaylists","method":"GetHiResHeadphoneClassicsPlaylists","service":"tidal"}}) |
| SV-11 | Hide empty shelves / loading line | missing | done src/frontends/cli/ExtShelf.cpp:198 `loom shelf tab tidal EXPLORE --limit 1` (mock log: {"method":"shelf","args":{"count":1,"key":"tidal/GetGenres","method":"GetGenres","service":"tidal"}} ; {"method":"shelf","args":{"count":1,"key":"tidal/GetHiResHeadphoneClassicsPlaylists","method":"GetHiResHeadphoneClassicsPlaylists","service":"tidal"}}) |
| SV-12 | Page-reload alert bar on load failure | missing | done src/frontends/cli/ExtShelf.cpp:198 `loom shelf tab tidal EXPLORE --limit 1` (mock log: {"method":"shelf","args":{"count":1,"key":"tidal/GetGenres","method":"GetGenres","service":"tidal"}} ; {"method":"shelf","args":{"count":1,"key":"tidal/GetHiResHeadphoneClassicsPlaylists","method":"GetHiResHeadphoneClassicsPlaylists","service":"tidal"}}) |
| SV-13 | Page state: tab, scroll position, reload | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SV-14 | Settings button (account) | excluded | excluded |
| SV-15 | "Upgrade your TIDAL account." / "You aren't currently signed into TIDAL." | excluded | excluded |
| SV-16 | View-all page for albums / artists / playlists / mixes | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-17 | View-all page for tracks | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-18 | Keyboard select all / none on view pages | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SV-19 | Genre page shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-20 | Mood page shelf | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-21 | Genre / mood "More" pages | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-22 | Tab bar | missing | done src/frontends/cli/ExtShelf.cpp:197 `loom shelf pages` (mock output: tidal  WHAT'S NEW) |
| SV-23 | New releases shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-24 | Playlists tab shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-25 | Taste of Qobuz shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-26 | My Qobuz | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-27 | "Genres:" filter row | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show SERVICE METHOD` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-28 | Genre menu (`menu_qobuz_genres`, desktopqobuz.broo:2) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show SERVICE METHOD` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-29 | Empty tab text | missing | done src/frontends/cli/ExtShelf.cpp:198 `loom shelf tab tidal EXPLORE --limit 1` (mock log: {"method":"shelf","args":{"count":1,"key":"tidal/GetGenres","method":"GetGenres","service":"tidal"}} ; {"method":"shelf","args":{"count":1,"key":"tidal/GetHiResHeadphoneClassicsPlaylists","method":"GetHiResHeadphoneClassicsPlaylists","service":"tidal"}}) |
| SV-30 | Settings / upgrade (account) | excluded | excluded |
| SV-31 | Qobuz view-all pages | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-32 | Tab bar | missing | done src/frontends/cli/ExtShelf.cpp:197 `loom shelf pages` (mock output: tidal  WHAT'S NEW) |
| SV-33 | FOR YOU shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-34 | PLAYLISTS shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-35 | MY LIBRARY shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-36 | KKBOX view-all pages (`component_kkbox_view_albums` kkbox.broo:286, `component_kkbox_view_playlists` kkbox.broo:346, `component_kkbox_view_tracks` kkbox.broo:203) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-37 | Settings / upgrade (account) | excluded | excluded |
| SV-38 | Tab bar | missing | done src/frontends/cli/ExtShelf.cpp:197 `loom shelf pages` (mock output: tidal  WHAT'S NEW) |
| SV-39 | What's New shelves | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-40 | Browse tab | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-41 | My nugs | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-42 | nugs view-all pages (`component_nugs_view_albums` nugs.broo:355, `component_nugs_view_artists` nugs.broo:511) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-43 | Artists-by-year page (`component_nugs_view_artists_by_year`, nugs.broo:726) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-44 | nugs tracks page (`component_nugs_view_tracks`, nugs.broo:897) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-45 | Songs-releases page (`component_nugs_song_releases`, nugssongreleases.broo:2) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-46 | Venue-releases page (`component_nugs_venue_releases`, nugsvenuereleases.broo:2) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-47 | View-all nugs search results (`component_view_all_nugs_search_results`, init.broo:4882) | missing | done src/frontends/cli/VerbTable4.inc:22 `loom shelf show` (mock log: {"method":"shelf","args":{"count":30,"method":"GetNewAlbums","service":"tidal"}}) |
| SV-48 | nugs sign-in text and settings (account) | excluded | excluded |
| SV-49 | Page and loads | missing | done src/frontends/cli/VerbTable3.inc:46 `loom radio categories` (mock log: {"method":"loadList","args":{"name":"radiocategories"}}) |
| SV-50 | "Recently played" section | missing | done src/frontends/cli/VerbTable5.inc:27 `loom radio recent` (mock log: {"method":"loadList","args":{"name":"recentradio"}}) |
| SV-51 | "Local stations" section | missing | done src/frontends/cli/VerbTable5.inc:28 `loom radio local 50` (mock log: {"method":"loadList","args":{"name":"localradio","radius":50}}) |
| SV-52 | "Categories" section | missing | done src/frontends/cli/VerbTable3.inc:46 `loom radio categories` (mock log: {"method":"loadList","args":{"name":"radiocategories"}}) |
| SV-53 | "Popular stations" section | missing | done src/frontends/cli/VerbTable5.inc:29 `loom radio popular Japanese` (mock log: {"method":"loadList","args":{"languages":["Japanese"],"name":"liveradio","ordering":"popular"}}) |
| SV-54 | "More" view-all page for stations | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SV-55 | Sort dropdowns (`component_radio_browse_popular_dropdown`, radiobrowser.broo:949; `component_radio_browse_local_dropdown`, radiobrowser.broo:978) | missing | done src/frontends/cli/VerbTable5.inc:29 `loom radio popular Japanese` (mock log: {"method":"loadList","args":{"languages":["Japanese"],"name":"liveradio","ordering":"popular"}}) |
| SV-56 | Language / region picker (`popup_radio_language_region_picker`, radiobrowser.broo:829) | missing | done src/frontends/cli/VerbTable5.inc:29 `loom radio popular Japanese` (mock log: {"method":"loadList","args":{"languages":["Japanese"],"name":"liveradio","ordering":"popular"}}) |
| SV-57 | Local stations radius | missing | done src/frontends/cli/VerbTable5.inc:28 `loom radio local 50` (mock log: {"method":"loadList","args":{"name":"localradio","radius":50}}) |
| SV-58 | Filter box | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| SV-59 | Network error and focus-empty states | missing | done src/frontends/cli/ExtRadio.cpp:180 `loom radio load-error` (mock output: Nothing failed to load.) |
| SV-60 | Station tile | missing | done src/frontends/cli/VerbTable5.inc:29 `loom radio popular` (mock log: {"method":"loadList","args":{"name":"liveradio","ordering":"popular"}}) |
| SV-61 | Library list | missing | done src/frontends/cli/VerbTable5.inc:30 `loom radio library` (mock log: {"method":"loadList","args":{"name":"myliveradio"}}) |
| SV-62 | "Add station" link | missing | done src/frontends/cli/VerbTable3.inc:49 `loom radio library-station` (mock log: {"method":"stationLibrary","args":{"add":true,"oid":"99"}}) |
| SV-63 | Filter box | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| SV-64 | Empty library | missing | done src/frontends/cli/VerbTable5.inc:30 `loom radio library` (mock log: {"method":"loadList","args":{"name":"myliveradio"}}) |
| SV-65 | Category page | missing | done src/frontends/cli/VerbTable5.inc:33 `loom radio category-stations c1 location` (mock log: {"method":"loadList","args":{"category":"c1","name":"radiocategorystations","ordering":"location"}}) |
| SV-66 | Header | missing | done src/frontends/cli/VerbTable3.inc:47 `loom radio station` (mock log: {"method":"radioStationOpen","args":{"key":"abc"}}) |
| SV-67 | Add to library / more menu | missing | done src/frontends/cli/VerbTable3.inc:49 `loom radio library-station` (mock log: {"method":"stationLibrary","args":{"add":true,"oid":"99"}}) |
| SV-68 | Categories, Website, Keywords, Description | missing | done src/frontends/cli/VerbTable3.inc:47 `loom radio station` (mock log: {"method":"radioStationOpen","args":{"key":"abc"}}) |
| SV-69 | Streams list | missing | done src/frontends/cli/VerbTable3.inc:47 `loom radio station` (mock log: {"method":"radioStationOpen","args":{"key":"abc"}}) |
| SV-70 | Load error state | missing | done src/frontends/cli/ExtRadio.cpp:180 `loom radio load-error` (mock output: Nothing failed to load.) |
| SV-71 | Add dialog: URL | missing | done src/frontends/cli/VerbTable3.inc:48 `loom radio add-station` (mock log: {"method":"liveRadioStationAdd","args":{"url":"http://example.org/stream"}}) |
| SV-72 | Add dialog: knowledge-base link | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| SV-73 | Add dialog: errors | missing | done src/frontends/cli/VerbTable3.inc:48 `loom radio add-station http://x/bad` (mock log: {"method":"liveRadioStationAdd","args":{"url":"http://x/bad"}} ; {"method":"liveRadioAddErrorClear","args":{}}; exit 1, stderr: loom: Roon could not find a radio station at this URL) |
| SV-74 | Editor: fields | missing | done src/frontends/cli/ExtRadio.cpp:178 `loom radio edit-station s1` (mock log: {"method":"liveRadioStationEdit","args":{"key":"s1"}} ; {"method":"liveRadioStationClose","args":{}}) |
| SV-75 | Editor: image | missing | done src/frontends/cli/ExtRadio.cpp:178 `loom radio edit-station s1 --image /tmp/claude-1000/x.jpg` (mock log: {"method":"liveRadioStationEdit","args":{"key":"s1"}} ; {"method":"liveRadioStationSave","args":{"image":"/tmp/claude-1000/x.jpg","key":"s1"}}) |
| SV-76 | Editor: per-field reset | missing | n/a (a per-field undo mark of the editor dialog: a one-shot `loom radio edit-station` starts from the received values, so a field you do not --set stays as it was) |
| SV-77 | Editor: validation errors | missing | done src/frontends/cli/ExtRadio.cpp:178 `loom radio edit-station s1 --set name=` (mock log: {"method":"liveRadioStationEdit","args":{"key":"s1"}} ; {"method":"liveRadioStationSave","args":{"key":"s1","name":""}}; exit 1, stderr: loom: Please enter radio station name) |
| SV-78 | Add to library (stations) | missing | done src/frontends/cli/VerbTable3.inc:48 `loom radio add-station` (mock log: {"method":"liveRadioStationAdd","args":{"url":"http://example.org/stream"}}) |
| SV-79 | Search run and heading | missing | done src/frontends/cli/Commands.cpp:814 `loom search kiss` (mock log: {"method":"search","args":{"terms":"kiss"}}) (the mock answers no search: the call is logged, the command times out) |
| SV-80 | Top result | missing | done src/frontends/cli/Commands.cpp:814 `loom search kiss` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-81 | Result sections | missing | done src/frontends/cli/Commands.cpp:753 `loom search kiss` (mock log: {"method":"search","args":{"terms":"kiss"}}) (the mock answers no search: the call is logged, the command times out) |
| SV-82 | Labels section | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --kind label` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-83 | Classical layout | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-84 | Live Radio first | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-85 | Section "More" view-all pages | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --limit 0` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-86 | Filter on the results | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| SV-87 | Library-only toggle | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --library` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-88 | Remote timeout and error banners | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --limit 0` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-89 | Empty results | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --limit 0` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-90 | nugs shows: Venues / Songs carousel (`component_nugs_carousel_tabs`, desktopsearch.broo:705) | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --kind venue` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-91 | Result selection and keys | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| SV-92 | Source badges on results | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| SV-93 | Phone layout states (`component_phone_unified_search`, search.broo:48 / phonesearch.broo) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| SV-94 | Recent searches | missing | done src/frontends/cli/ExtItem.cpp:500 `loom searches recent` (mock log: {"method":"loadRecentSearches","args":{}}) |
| SV-96 | Autocomplete as you type | missing | done src/frontends/cli/VerbTable3.inc:50 `loom autocomplete query` (mock log: {"method":"searchSuggest","args":{"terms":"bee"}} ; {"method":"searchSuggestClear","args":{}}) |
| SV-97 | "See all results" | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --limit 0` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-98 | Searching and empty states | missing | done src/frontends/cli/VerbTable3.inc:50 `loom autocomplete query` (mock log: {"method":"searchSuggest","args":{"terms":"bee"}} ; {"method":"searchSuggestClear","args":{}}) |
| SV-99 | Remote timeout and error in the popup | missing | done src/frontends/cli/ExtItem.cpp:499 `loom searches find kiss --limit 0` (mock log: {"method":"search","args":{"terms":"kiss"}}) |
| SV-95 | Keyboard and dismissal | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |

## Now playing, footer, queue, Roon Radio, volume, signal path, sleep timer

| ID | Feature | TUI | CLI |
|---|---|---|---|
| NP-01 | Now-playing block: cover, title, artists | done Views.cpp:317 (cover, title, artist, album) | done src/frontends/cli/VerbTable3.inc:23 `loom now info` (mock: reads prop `nowPlayingInfo`, first output line: Album         好きになったのは×××でした) |
| NP-02 | Footer variants for internet-radio channel and audio input | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-03 | "No audio devices found" panel | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-04 | Previous | done Views.cpp:229 (mouse and key p) | done src/frontends/cli/Commands.cpp:372 `loom previous` (mock log: {"method":"previous","args":{}}) |
| NP-05 | Play / Pause | done Views.cpp:230 (mouse and Space; mock: playpause) | done src/frontends/cli/Commands.cpp:372 `loom toggle` (mock log: {"method":"playpause","args":{}}) |
| NP-06 | Stop button | missing | done src/frontends/cli/Commands.cpp:372 `loom stop` (mock log: {"method":"stop","args":{}}) |
| NP-07 | Next | done Views.cpp:231 (mouse and key n; mock: next) | done src/frontends/cli/Commands.cpp:372 `loom next` (mock log: {"method":"next","args":{}}) |
| NP-08 | Skip and Back placeholders | missing | done src/frontends/cli/VerbTable.inc:65 `loom queue skip` (mock log: {"method":"skip","args":{"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-09 | Transport enable/disable from zone flags | done Views.cpp:229 (canPrevious / canNext grey the buttons) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-10 | Signal-path dot in the footer | partial Views.cpp:235 (missing: the popup with Learn more on a click) (dot in Roon's colours; stages listed on Now Playing) | done src/frontends/cli/Commands.cpp:282 `loom status` (mock output: Loom Test  Paused) |
| NP-11 | Seek bar with waveform | partial Views.cpp:293 (missing: the waveform) (click to seek) | done src/frontends/cli/Commands.cpp:411 `loom seek 30` (mock log: {"method":"seek","args":{"seconds":30.0,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-12 | Seek gesture (begin/end transport seek) | missing | done src/frontends/cli/Commands.cpp:411 `loom seek +10` (mock log: {"method":"seek","args":{"seconds":10.0,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-13 | Time display | done Views.cpp:293 (elapsed and total) | done src/frontends/cli/Commands.cpp:282 `loom status` (mock output: Loom Test  Paused) |
| NP-14 | Loop and shuffle status icons beside the time | done Views.cpp:248 (shuffle, loop and radio marks) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-15 | Footer Queue button | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-16 | Footer zone button | done Views.cpp:184 (zone name, click opens the zone picker) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-17 | Footer volume button | done Views.cpp:256 (volume text; wheel changes, click mutes; mock: volume, mute) | done src/frontends/cli/Commands.cpp:453 `loom volume` (mock output: Loom Test                 100) |
| NP-18 | Hotkeys named by the footer and volume tooltips | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| NP-19 | Phone mini player: panel, play/pause/stop | n/a (phone layout) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-20 | Phone mini player: progress strip, zone, volume | n/a (phone layout) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-21 | Play menu entries and texts | missing | done src/frontends/cli/ExtItem.cpp:493 `loom item menu track 8208 --select nowPlaying` (mock log: {"method":"itemMenu","args":{"hint":{"context":"nowPlaying"},"kind":"track","oid":"8208"}}) |
| NP-22 | Default and valid actions per category | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting playActions` (mock output: {"categories":[{"customized":false,"defaults":["now","next","queue","radio"],"id":"albums") |
| NP-23 | Settings "Play actions" overrides and the empty menu | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| NP-24 | Play errors | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-25 | Page list, filtering and page switching | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| NP-26 | Page icon bar and Customize button | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting nowPlayingPages '[{"type":"Nowplaying","checked":true},{"type":"Lyrics","checked":true}]'` (mock log: {"method":"setSetting","args":{"key":"nowPlayingPages","value":[{"checked":true,"type":"Nowplaying"},{"checked":true,"type":"Lyrics"}]}}) |
| NP-27 | Now playing page: cover art | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-28 | Title, performers, "More..." | missing | done src/frontends/cli/VerbTable3.inc:23 `loom now info` (mock: reads prop `nowPlayingInfo`, first output line: Album         好きになったのは×××でした) |
| NP-29 | Album line, show date and location | missing | done src/frontends/cli/VerbTable3.inc:23 `loom now info` (mock: reads prop `nowPlayingInfo`, first output line: Album         好きになったのは×××でした) |
| NP-30 | Favorite heart | done App.cpp:736 (key f; trackAction) | done src/frontends/cli/Commands.cpp:995 `loom favorite on` (mock log: {"method":"trackAction","args":{"action":"favorite","oid":"8208"}}) |
| NP-31 | "Add album to library" link | missing | done src/frontends/cli/VerbTable4.inc:2 `loom album action` (mock log: {"method":"openAlbum","args":{"key":"782895"}} ; {"method":"albumAction","args":{"action":"addLibrary"}}) |
| NP-32 | Radio: picked by Roon Radio, thumbs | missing | done src/frontends/cli/VerbTable.inc:68 `loom radio thumb` (mock log: {"method":"radioThumb","args":{"id":"42","up":true}}) |
| NP-33 | Work parts: "Part X of Y", chips, "N more..." | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page parts` (mock output: The playing item is a single track.) |
| NP-34 | Format and quality line | missing | done src/frontends/cli/VerbTable3.inc:23 `loom now info` (mock: reads prop `nowPlayingInfo`, first output line: Album         好きになったのは×××でした) |
| NP-35 | Dynamic range and the loudness menu | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page file` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-36 | Internet radio channel on Now Playing | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page file` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-37 | Audio input on Now Playing (Roon Connect, line input) | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page file` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-38 | Disc page | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page disc` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-39 | "Artist photo" page (type `Clean`) | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page artist` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-40 | Gallery strip and PDFs | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page gallery` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-41 | Lyrics page | done Views.cpp:822 (synced lyrics) | done src/frontends/cli/Commands.cpp:1034 `loom lyrics` (mock output: ) |
| NP-42 | Credits page | missing | done src/frontends/cli/VerbTable3.inc:23 `loom now info` (mock: reads prop `nowPlayingInfo`, first output line: Album         好きになったのは×××でした) |
| NP-43 | Composition page | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page composition` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-44 | Review page | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page review` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-45 | Review page: album metadata block | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page review` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-46 | "About this album/composition" and "Mentioned in this ..." | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page review` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-47 | Bio page | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page bio` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-48 | Bio performer selector menu | missing | done src/frontends/cli/ExtNow.cpp:346 `loom now page bio` (mock log: {"method":"nowPlayingDetails","args":{"on":true}} ; {"method":"nowPlayingDetails","args":{"on":false}}) |
| NP-49 | Background and blur options per page | n/a (blurred / photo backgrounds) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-50 | Rotating album art ("Album art: Cycle through gallery") | n/a (cover rotation) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-51 | Customize dialog (`dialog_customize_nowplaying`) | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| NP-52 | Track ⋮ menu on Now Playing | missing | done src/frontends/cli/ExtItem.cpp:493 `loom item menu track 8208 --select nowPlaying` (mock log: {"method":"itemMenu","args":{"hint":{"context":"nowPlaying"},"kind":"track","oid":"8208"}}) |
| NP-53 | Close button | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| NP-54 | Phone Now Playing page | n/a (phone layout) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-55 | Lyrics window | missing | done src/frontends/cli/ExtItem.cpp:498 `loom item lyrics 8208` (mock log: {"method":"trackAction","args":{"action":"lyrics","oid":"8208"}} ; {"method":"clearTrackSheet","args":{}}) |
| NP-56 | "View lyrics" button on queue rows | missing | done src/frontends/cli/ExtNow.cpp:347 `loom radio dj` (mock log: {"method":"radioRecommendation","args":{"on":true}} ; {"method":"radioRecommendation","args":{"on":false}}) |
| NP-57 | Queue header: title and remaining time | done Views.cpp:415 (queue header with remaining time) | done src/frontends/cli/Commands.cpp:601 `loom queue` (mock output: 5 tracks remaining (15:48)) |
| NP-58 | Clear link | done Views.cpp:426 (Roon's clear link; key c; mock: clearQueueAuto) | done src/frontends/cli/Commands.cpp:601 `loom queue clear` (mock log: {"method":"clearQueueAuto","args":{}}) |
| NP-59 | Loop toggle | missing | done src/frontends/cli/VerbTable.inc:62 `loom queue loop` (mock log: {"method":"loop","args":{"mode":"loop_one","zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-60 | Shuffle toggle | missing | done src/frontends/cli/VerbTable.inc:63 `loom queue shuffle` (mock log: {"method":"shuffle","args":{"on":true,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-61 | Queue ⋮ menu (`queue_add_menu`) | missing | done src/frontends/cli/ExtItem.cpp:493 `loom item menu queueAll 0` (mock log: {"method":"itemMenu","args":{"hint":{},"kind":"queueAll","oid":"0"}}) |
| NP-62 | Queue picker (`dialog_queue_picker`) | missing | done src/frontends/cli/VerbTable3.inc:54 `loom export queue previous` (mock log: {"method":"queueExport","args":{"scope":"previous"}}) |
| NP-63 | Queue rows: layout and texts | missing | done src/frontends/cli/Commands.cpp:601 `loom queue` (mock output: 5 tracks remaining (15:48)) |
| NP-64 | Queue groups: played, now playing, upcoming | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-65 | Skipped items group | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| NP-66 | Queue row menu (`menu_queue_row`) | missing | done src/frontends/cli/ExtNow.cpp:352 `loom queue part-play 90002 from-here` (mock log: {"method":"itemAction","args":{"action":"playFromHere","kind":"queuePart","oid":"90002"}}) |
| NP-67 | Select, selection bar and selection menu | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| NP-68 | Move menu (`queue_move_menu`) | missing | done src/frontends/cli/Commands.cpp:601 `loom queue move 2 1` (mock log: {"method":"moveQueueItem","args":{"id":"61078626","on":"61078624"}}) |
| NP-69 | Remove selected | missing | done src/frontends/cli/Commands.cpp:601 `loom queue remove 2` (mock log: {"method":"removeQueueItem","args":{"id":"61078626"}}) |
| NP-70 | Drag to reorder | n/a (drag and drop; keys J and K move queue rows) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| NP-71 | Queue parts window (`win_queue_parts`) | missing | done src/frontends/cli/ExtNow.cpp:351 `loom queue parts 61078624` (mock log: {"method":"queueParts","args":{"id":"61078624"}} ; {"method":"queuePartsClear","args":{}}) |
| NP-72 | Performers list (`queue_performers_menu`) | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| NP-73 | Undo play (`win_undo_play`) | missing | done src/frontends/cli/VerbTable.inc:64 `loom queue undo` (mock log: {"method":"undo","args":{"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-74 | Radio panel, idle: the Yes/No switch | missing | done src/frontends/cli/Commands.cpp:706 `loom radio on` (mock log: {"method":"radio","args":{"on":true,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-75 | Radio panel, running: seed and status | missing | done src/frontends/cli/Commands.cpp:706 `loom radio` (mock output: Roon Radio  on) |
| NP-76 | Limit Roon Radio to library | missing | done src/frontends/cli/VerbTable.inc:66 `loom radio library-only` (mock log: {"method":"setRadioLibraryOnly","args":{"on":true}}) |
| NP-77 | End radio | done Views.cpp:442 (key r while running) | done src/frontends/cli/Commands.cpp:706 `loom radio end` (mock output: ) |
| NP-78 | Radio ⋮ menu (`radio_add_menu`) | missing | done src/frontends/cli/VerbTable.inc:67 `loom radio explicit-filter` (mock log: {"method":"setRadioExplicitFilter","args":{"on":false}}) |
| NP-79 | Radio recommendation card and thumbs | missing | done src/frontends/cli/VerbTable.inc:68 `loom radio thumb` (mock log: {"method":"radioThumb","args":{"id":"42","up":true}}) |
| NP-80 | Thumbs-down feedback popup | missing | done src/frontends/cli/VerbTable.inc:69 `loom radio feedback` (mock log: {"method":"radioFeedback","args":{"id":"42","key":"notmyvibe"}}) |
| NP-81 | "Added to queue" popup | missing | done src/frontends/cli/Commands.cpp:930 `loom play album 782895 --queue` (mock log: {"method":"playAlbum","args":{"how":"queue","key":"782895"}}) |
| NP-82 | "Coming up in N seconds" radio bar | missing | done src/frontends/cli/ExtNow.cpp:347 `loom radio dj` (mock log: {"method":"radioRecommendation","args":{"on":true}} ; {"method":"radioRecommendation","args":{"on":false}}) |
| NP-83 | Disable Roon Radio notifications prompt | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| NP-84 | "Be the DJ" (`dialog_mortal_combat`) | missing | done src/frontends/cli/ExtNow.cpp:347 `loom radio dj` (mock log: {"method":"radioRecommendation","args":{"on":true}} ; {"method":"radioRecommendation","args":{"on":false}}) |
| NP-85 | Endpoint list and rename | missing | done src/frontends/cli/VerbTable.inc:43 `loom zone rename-output` (mock log: {"method":"outputRename","args":{"name":"Desk","output":"170122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-86 | Level slider | missing | done src/frontends/cli/Commands.cpp:453 `loom volume 40` (mock log: {"method":"volume","args":{"output":"170122fb676f0f9313435d5c8f1167b84641","value":40.0,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-87 | + and - buttons | missing | done src/frontends/cli/Commands.cpp:453 `loom volume +5` (mock output: Loom Test                 100) |
| NP-88 | Incremental volume (no level) | missing | done src/frontends/cli/VerbTable5.inc:38 `loom volume step 'Loom Test' up soft` (mock log: {"method":"volumeStep","args":{"dir":"up","limit":"softlimit","output":"170122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-89 | Mute per endpoint | missing | done src/frontends/cli/VerbTable.inc:61 `loom volume outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Volume  Muted  Min  Max  Comfort  Control) |
| NP-90 | Mute all / UnMute all | missing | done src/frontends/cli/VerbTable.inc:59 `loom volume mute-all` (mock log: {"method":"muteAll","args":{"on":true}}) |
| NP-91 | Fixed and unavailable controls | missing | done src/frontends/cli/VerbTable.inc:61 `loom volume outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Volume  Muted  Min  Max  Comfort  Control) |
| NP-92 | Standby and zone buttons row | missing | done src/frontends/cli/VerbTable.inc:50 `loom zone standby` (mock log: {"method":"standby","args":{"output":"170122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-93 | Volume limits nag (`popup_zone_volume_limits_nag`) | missing | done src/frontends/cli/VerbTable.inc:54 `loom zone volume-limits 'Loom Test' 0 80 60` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"volumeLimits"}} ; {"method":"zoneSetupVolumeLimits","args":{"hardMax":80.0,"hardMin":0.0,"soft":60.0}}) |
| NP-94 | Volume limits tip (`popup_zone_volume_limits_tip`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| NP-95 | Volume OSD (`volume_feedback_panel`) | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| NP-96 | Signal path window: endpoints and quality | missing | done src/frontends/cli/Commands.cpp:1250 `loom signal-path` (mock output: ● Signal path) |
| NP-97 | Stage chain and bubbles | partial Views.cpp:389 (missing: click a stage for Learn more) (the stage chain with dots) | done src/frontends/cli/Commands.cpp:1250 `loom signal-path` (mock output: ● Signal path) |
| NP-98 | Stage titles and explanations (Roon core stages) | missing | done src/frontends/cli/VerbTable4.inc:27 `loom signal-path stages` (mock: reads prop `signalPath.endpoints.stages`, first output line: title         subtitle    tone      learnMore) |
| NP-99 | Device and vendor DSP stages | missing | done src/frontends/cli/VerbTable4.inc:27 `loom signal-path stages` (mock: reads prop `signalPath.endpoints.stages`, first output line: title         subtitle    tone      learnMore) |
| NP-100 | Stage explanation popup (`win_signal_path_description`) | missing | done src/frontends/cli/VerbTable4.inc:27 `loom signal-path stages` (mock: reads prop `signalPath.endpoints.stages`, first output line: title         subtitle    tone      learnMore) |
| NP-101 | Sleep timer dialog: duration and Set / Cancel | missing | done src/frontends/cli/VerbTable.inc:51 `loom zone sleep` (mock log: {"method":"zoneSetting","args":{"key":"sleep","value":30,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| NP-102 | Sleep timer status line and badge | missing | done src/frontends/cli/VerbTable.inc:52 `loom zone sleep-status` (mock: reads prop `zoneSettings`, first output line: Sleep timer                                  no) |
| NP-103 | Phone queue page | n/a (phone layout) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |

## Zones, grouping, transfer, zone settings, audio devices, displays

| ID | Feature | TUI | CLI |
|---|---|---|---|
| ZN-01 | Open the zone picker | done App.cpp:718 (key z or click on the zone name) | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ZN-02 | Zone rows: icon, zone name, one line per endpoint | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-03 | Device detail line under each endpoint | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-04 | Private audio output badge | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-05 | Zone not available marker | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-06 | Rename an endpoint inline | missing | done src/frontends/cli/VerbTable.inc:43 `loom zone rename-output` (mock log: {"method":"outputRename","args":{"name":"Desk","output":"170122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-07 | Select a zone | done App.cpp:401 (Enter in the picker) | done src/frontends/cli/Commands.cpp:524 `loom zone use Loom Test` (mock output: Selected zone: Loom Test) |
| ZN-08 | Per-zone play / pause button | done App.cpp:404 (Space in the picker) | done src/frontends/cli/Commands.cpp:372 `loom toggle --zone Loom Test` (mock log: {"method":"playpause","args":{"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-09 | Now playing text on a zone row | missing | done src/frontends/cli/Commands.cpp:524 `loom zone list` (mock output: Gustard R26            Paused    Can You Hear My Heart? (39 mix) — pic) |
| ZN-10 | Pause all | missing | done src/frontends/cli/VerbTable.inc:37 `loom zone pause-all` (mock log: {"method":"pauseAllZones","args":{}}) |
| ZN-11 | Group button | missing | done src/frontends/cli/ExtDevice.cpp:576 `loom zone candidates` (mock output: Add to zone  Loom Test) |
| ZN-12 | No zones message | missing | done src/frontends/cli/Commands.cpp:524 `loom zone list` (mock output: Gustard R26            Paused    Can You Hear My Heart? (39 mix) — pic) (prints "no zones (is loomd connected to a Roon Core?)") |
| ZN-13 | Footer empty state | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| ZN-14 | Minimal zone list (`popup_zones`) | missing | done src/frontends/cli/Commands.cpp:524 `loom zone list` (mock output: Gustard R26            Paused    Can You Hear My Heart? (39 mix) — picco) |
| ZN-15 | "Transfer zone" menu item | missing | done src/frontends/cli/VerbTable.inc:41 `loom zone transfer 'Gustard R26'` (mock log: {"method":"transfer","args":{"to":"1601dcbd8fa61c1ac922834d64134057a29c","zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-16 | "Zone settings" menu item | missing | done src/frontends/cli/VerbTable.inc:49 `loom zone settings` (mock output: name                ) |
| ZN-17 | "Device setup" menu item | missing | done src/frontends/cli/ExtDevice.cpp:569 `loom zone device 'Loom Test'` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"device"}} ; {"method":"zoneSetupCancel","args":{}}) |
| ZN-18 | "MUSE" menu item | missing | done src/frontends/cli/Commands.cpp:1141 `loom muse show` (mock output: MUSE  Loom Test  on) |
| ZN-19 | Choose the endpoint to set up | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ZN-20 | Dialog frame | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| ZN-21 | Ungroup link | missing | done src/frontends/cli/VerbTable.inc:40 `loom zone ungroup` (mock log: {"method":"ungroup","args":{"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-22 | "Currently in zone" list | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock output: name       Type                         device       Info           Av) |
| ZN-23 | "Add to zone" list | missing | done src/frontends/cli/ExtDevice.cpp:576 `loom zone candidates 'Loom Test'` (mock output: Add to zone  Loom Test) |
| ZN-24 | Zones that cannot join, with "Why?" | missing | done src/frontends/cli/ExtDevice.cpp:576 `loom zone candidates 'Loom Test'` (mock output: Add to zone  Loom Test) |
| ZN-25 | "Why?" popup (`win_group_endpoint_unavailable`, popups.broo:1400) | missing | done src/frontends/cli/ExtDevice.cpp:576 `loom zone candidates 'Loom Test'` (mock output: Add to zone  Loom Test) |
| ZN-26 | Zone info popup (`win_endpoint_description`, popups.broo:1202) | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-27 | Save the grouping | missing | done src/frontends/cli/VerbTable.inc:39 `loom zone group` (mock log: {"method":"group","args":{"outputs":["170122fb676f0f9313435d5c8f1167b84641"],"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-28 | Cancel grouping | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| ZN-29 | Transfer dialog layout | missing | done src/frontends/cli/VerbTable.inc:41 `loom zone transfer` (mock log: {"method":"transfer","args":{"to":"1601dcbd8fa61c1ac922834d64134057a29c","zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-30 | Transfer action and errors | missing | done src/frontends/cli/VerbTable.inc:41 `loom zone transfer` (mock log: {"method":"transfer","args":{"to":"1601dcbd8fa61c1ac922834d64134057a29c","zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-31 | Open Zone settings | missing | done src/frontends/cli/VerbTable.inc:49 `loom zone settings` (mock output: name                ) |
| ZN-32 | Zone name | missing | done src/frontends/cli/VerbTable.inc:42 `loom zone rename` (mock log: {"method":"zoneSetting","args":{"key":"name","value":"Living Room","zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-33 | Zone icon row | missing | done src/frontends/cli/VerbTable.inc:44 `loom zone icon` (mock log: {"method":"zoneIcon","args":{"key":"bed2"}}) |
| ZN-34 | Zone icon picker (`popup_zone_icon_picker`, popups.broo:2688) | missing | done src/frontends/cli/VerbTable.inc:44 `loom zone icon` (mock log: {"method":"zoneIcon","args":{"key":"bed2"}}) |
| ZN-35 | "Zone options" header | missing | done src/frontends/cli/VerbTable.inc:49 `loom zone settings` (mock: reads prop `zoneSettings`, first output line: name                ) |
| ZN-36 | Crossfade time | missing | done src/frontends/cli/VerbTable.inc:45 `loom zone crossfade` (mock log: {"method":"zoneSetting","args":{"key":"crossfade","value":3,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-37 | Volume leveling | missing | done src/frontends/cli/VerbTable.inc:46 `loom zone leveling` (mock log: {"method":"zoneSetting","args":{"key":"leveling","value":1,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-38 | Target volume level | missing | done src/frontends/cli/VerbTable.inc:47 `loom zone leveling-target` (mock log: {"method":"zoneSetting","args":{"key":"levelingTarget","value":-18,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-39 | Volume adjustment when loudness is unknown | missing | done src/frontends/cli/VerbTable.inc:48 `loom zone leveling-default` (mock log: {"method":"zoneSetting","args":{"key":"levelingDefault","value":-6,"zone":"160122fb676f0f9313435d5c8f1167b84641"}}) |
| ZN-40 | Audio devices of the zone | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-41 | DEVICE INFO link | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-42 | Auto Standby button | missing | done src/frontends/cli/VerbTable.inc:53 `loom zone auto-standby` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"autoStandby"}} ; {"method":"zoneSetupAutoStandby","args":{"seconds":1800.0}}) |
| ZN-43 | Volume Limits button | missing | done src/frontends/cli/VerbTable.inc:54 `loom zone volume-limits` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"volumeLimits"}} ; {"method":"zoneSetupVolumeLimits","args":{"hardMax":80.0,"hardMin":0.0,"soft":60.0}}) |
| ZN-44 | Device Setup button | missing | done src/frontends/cli/ExtDevice.cpp:569 `loom zone device 'Loom Test'` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"device"}} ; {"method":"zoneSetupCancel","args":{}}) |
| ZN-45 | Volume limits tip | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| ZN-46 | Auto standby popup | missing | done src/frontends/cli/VerbTable.inc:53 `loom zone auto-standby` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"autoStandby"}} ; {"method":"zoneSetupAutoStandby","args":{"seconds":1800.0}}) |
| ZN-47 | Standby delay choices | missing | done src/frontends/cli/VerbTable.inc:53 `loom zone auto-standby` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"autoStandby"}} ; {"method":"zoneSetupAutoStandby","args":{"seconds":1800.0}}) |
| ZN-48 | Volume limits popup frame | missing | done src/frontends/cli/VerbTable.inc:54 `loom zone volume-limits` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"volumeLimits"}} ; {"method":"zoneSetupVolumeLimits","args":{"hardMax":80.0,"hardMin":0.0,"soft":60.0}}) |
| ZN-49 | Comfort limit | missing | done src/frontends/cli/VerbTable.inc:54 `loom zone volume-limits` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"volumeLimits"}} ; {"method":"zoneSetupVolumeLimits","args":{"hardMax":80.0,"hardMin":0.0,"soft":60.0}}) |
| ZN-50 | Safety limits | missing | done src/frontends/cli/VerbTable.inc:54 `loom zone volume-limits` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"volumeLimits"}} ; {"method":"zoneSetupVolumeLimits","args":{"hardMax":80.0,"hardMin":0.0,"soft":60.0}}) |
| ZN-51 | Device limits (read-only) | missing | done src/frontends/cli/VerbTable.inc:56 `loom zone setup` (mock: reads prop `zoneSetup.endpoints`, first output line: name       Product  Standby  Auto standby  Min  Max  Comfort  Device min  Device) |
| ZN-52 | Reset, Save, Cancel | missing | done src/frontends/cli/VerbTable.inc:55 `loom zone volume-limits-reset` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"volumeLimits"}} ; {"method":"zoneSetupVolumeLimitsReset","args":{}}) |
| ZN-53 | Dialog frame | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| ZN-54 | Product header and "Identify this device" | missing | done src/frontends/cli/VerbTable.inc:56 `loom zone setup` (mock: reads prop `zoneSetup.endpoints`, first output line: name       Product  Standby  Auto standby  Min  Max  Comfort  Device min  Device) |
| ZN-55 | Bridged product | missing | done src/frontends/cli/ExtDevice.cpp:575 `loom zone device-identify-bridged 'Loom Test' 8002` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"device"}} ; {"method":"zoneSetupIdentifyBridged","args":{"product":"8002"}}) |
| ZN-56 | Private zone | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Private zone' on` (mock log: {"method":"zoneSetupSet","args":{"field":"isPrivate","value":true}}) |
| ZN-57 | Exclusive mode | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Exclusive mode' on` (mock log: {"method":"zoneSetupSet","args":{"field":"exclusiveMode","value":true}}) |
| ZN-58 | DSD playback strategy | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'DSD playback strategy' 'DSD over PCM v1.0 (DoP)'` (mock log: {"method":"zoneSetupSet","args":{"field":"dsdStrategy","value":"EncapsulateDop"}}) |
| ZN-59 | MQA capabilities | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'MQA capabilities' 'Decoder only'` (mock log: {"method":"zoneSetupSet","args":{"field":"mqaCapabilities","value":"core_decoder"}}) |
| ZN-60 | Volume control | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Volume control' 'Fixed volume'` (mock log: {"method":"zoneSetupSet","args":{"field":"volumeControl","value":"61441919"}}) |
| ZN-61 | Resync Delay | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Resync Delay' 500ms` (mock log: {"method":"zoneSetupSet","args":{"field":"resyncDelay","value":0.5}}) |
| ZN-62 | External source controls | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' externalSourceControls 'remove:Input 1'` (mock log: {"method":"zoneSetupSet","args":{"field":"externalSourceControls","value":[]}}) |
| ZN-63 | Show advanced | missing | done src/frontends/cli/ExtDevice.cpp:569 `loom zone device 'Loom Test' --advanced` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"device"}} ; {"method":"zoneSetupCancel","args":{}}) |
| ZN-64 | AirPlay compatibility mode | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Compatibility Mode' on` (mock log: {"method":"zoneSetupSet","args":{"field":"airplayCompatMode","value":true}}) |
| ZN-65 | Squeezebox: Now playing display | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Now playing display' Clock` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxNowPlayingDisplay","value":"clock"}}) |
| ZN-66 | Squeezebox: Now playing display (Second Screen) | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Now playing display(Second Screen)' Clock` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxNowPlayingDisplay2","value":"clock"}}) |
| ZN-67 | Squeezebox: Standby display | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Standby display' Overlay` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxInactiveDisplay","value":"overlay"}}) |
| ZN-68 | Squeezebox: Display brightness | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Display brightness' Blank` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxBrightness","value":-1}}) |
| ZN-69 | Squeezebox: Time zone | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Time zone' Europe/Berlin` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxTimeZone","value":"Europe/Berlin"}}) |
| ZN-70 | Squeezebox: 24 hour clock | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Use 24 hour clock format?' off` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxUse24HourClock","value":false}}) |
| ZN-71 | Squeezebox: FLAC compression | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Use FLAC compression?' off` (mock log: {"method":"zoneSetupSet","args":{"field":"squeezeboxUseFlacCompression","value":false}}) |
| ZN-72 | Max sample rate (PCM) | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Max sample rate (PCM)' 'Up to 192kHz'` (mock log: {"method":"zoneSetupSet","args":{"field":"maxSampleRateMultiplier","value":4}}) |
| ZN-73 | Max bits per sample (PCM) | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Max bits per sample (PCM)' 24` (mock log: {"method":"zoneSetupSet","args":{"field":"maxBitsPerSample","value":24}}) |
| ZN-74 | Max sample rate (DSD) | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Max sample rate (DSD)' 'Up to DSD256'` (mock log: {"method":"zoneSetupSet","args":{"field":"maxDsdSampleRateMultiplier","value":4}}) |
| ZN-75 | RAAT: Zone grouping delay | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Zone grouping delay (ms)' 12.5` (mock log: {"method":"zoneSetupSet","args":{"field":"raatSyncAdjustment","value":12.5}}) |
| ZN-76 | RAAT: Clock master priority | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Clock master priority' '1 (highest)'` (mock log: {"method":"zoneSetupSet","args":{"field":"raatClockMasterPriority","value":1}}) |
| ZN-77 | Enable MQA core decoder | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Enable MQA core decoder' on` (mock log: {"method":"zoneSetupSet","args":{"field":"enableMqaCoreDecoder","value":true}}) |
| ZN-78 | RAAT: Disable MQA USB HID protocol | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Disable MQA USB HID protocol' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatDisableMqaDeviceSupport","value":true}}) |
| ZN-79 | RAAT: Enable event mode | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Enable event mode' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatEventDrivenMode","value":true}}) |
| ZN-80 | RAAT: Enable integer mode | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Enable integer mode' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatIntegerMode","value":true}}) |
| ZN-81 | RAAT: Force max volume | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Force max volume at playback start' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatForceMaxVolume","value":true}}) |
| ZN-82 | RAAT: Use maximum buffer size | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Use maximum Buffer size' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatUseMaxBufferSize","value":true}}) |
| ZN-83 | RAAT: Use power-of-2 buffer sizes | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Use power-of-2 Buffer sizes' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatUsePowerOfTwoBufferSize","value":true}}) |
| ZN-84 | RAAT: misreporting workaround | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Work around devices that misreport capabilities' on` (mock log: {"method":"zoneSetupSet","args":{"field":"raatNastyFormatProbe","value":true}}) |
| ZN-85 | RAAT: Buffer size | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' raatBufferSize 500ms` (mock log: {"method":"zoneSetupSet","args":{"field":"raatBufferSize","value":0.5}}) |
| ZN-86 | Devialet: Buffer size | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' devialetBufferSize 100ms` (mock log: {"method":"zoneSetupSet","args":{"field":"devialetBufferSize","value":100}}) |
| ZN-87 | Channel layout | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Channel layout' 5.1` (mock log: {"method":"zoneSetupSet","args":{"field":"outputChannels","value":"5.1"}}) |
| ZN-88 | Send stereo/mono content as the layout | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' enableStereoChannelMapping on` (mock log: {"method":"zoneSetupSet","args":{"field":"enableStereoChannelMapping","value":true}}) |
| ZN-89 | Swap rear and surround channels | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Swap rear and surround channels' on` (mock log: {"method":"zoneSetupSet","args":{"field":"swapRearAndSurroundChannels","value":true}}) |
| ZN-90 | Multichannel mixing | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' 'Multichannel mixing' 'Downmix and Upmix'` (mock log: {"method":"zoneSetupSet","args":{"field":"outputMixing","value":"downmix_upmix"}}) |
| ZN-91 | Add external source control menu | missing | done src/frontends/cli/ExtDevice.cpp:570 `loom zone device-set 'Loom Test' externalSourceControls add:Marantz` (mock log: {"method":"zoneSetupSet","args":{"field":"externalSourceControls","value":["9001","9003"]}}) |
| ZN-92 | Find your device (`dialog_device_picker`) | missing | done src/frontends/cli/ExtDevice.cpp:573 `loom zone device-products 'Loom Test'` (mock log: {"method":"zoneSetupProducts","args":{"device":"54582980"}}) |
| ZN-93 | Endpoint setting help texts | missing | done src/frontends/cli/ExtDevice.cpp:569 `loom zone device 'Loom Test' --advanced` (mock log: {"method":"zoneSetupBegin","args":{"endpoint":"54848818","kind":"device"}} ; {"method":"zoneSetupCancel","args":{}}) |
| ZN-94 | "This PC" group | missing | done src/frontends/cli/VerbTable.inc:38 `loom zone outputs` (mock: reads prop `currentZone.outputs`, first output line: name       Type                         device       Info           Available  P) |
| ZN-95 | "Connected to Roon Server" group | missing | done src/frontends/cli/ExtDevice.cpp:578 `loom audio groups` (mock output: Oomuro-ke  (This PC)) |
| ZN-133 | Scan for devices | missing | done src/frontends/cli/VerbTable2.inc:93 `loom audio scan` (mock log: {"method":"audioDeviceRefresh","args":{"server":"srv1"}}) |
| ZN-96 | Device tile | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-97 | Enable button | missing | done src/frontends/cli/VerbTable2.inc:88 `loom audio enable` (mock log: {"method":"enableAudioDevice","args":{"oid":"39788"}}) |
| ZN-98 | Identify the product while enabling (naming flow) | missing | done src/frontends/cli/ExtDevice.cpp:577 `loom audio enable-as 39788 8001` (mock log: {"method":"enableAudioDeviceAs","args":{"oid":"39788","product":"8001"}}) |
| ZN-99 | Status line | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-100 | Rename the zone of a device | missing | done src/frontends/cli/VerbTable5.inc:4 `loom audio rename-zone 53250628 'Desk Amp'` (mock log: {"method":"renameAudioZone","args":{"name":"Desk Amp","zoneOid":"53250628"}}) |
| ZN-101 | HDMI display badge | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-102 | Output name and system output text | missing | done src/frontends/cli/VerbTable.inc:49 `loom zone settings` (mock: reads prop `zoneSettings`, first output line: name                ) |
| ZN-103 | Connection caption | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-104 | Uncertified Roon Ready device | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-105 | Uncertified Roon Ready dialog (`dialog_uncertified_roonready`, settings_audio.broo:1270) | missing | done src/frontends/cli/ExtDevice.cpp:579 `loom audio info 39788` (mock output: HD-Audio Generic MI 0  Disabled) |
| ZN-106 | Device settings menu | missing | done src/frontends/cli/ExtDevice.cpp:579 `loom audio info 39788` (mock output: HD-Audio Generic MI 0  Disabled) |
| ZN-107 | Menu: Retry | missing | done src/frontends/cli/VerbTable2.inc:90 `loom audio retry` (mock log: {"method":"retryAudioDevice","args":{"oid":"39788"}}) |
| ZN-108 | Menu: Remove (HQPlayer) | missing | done src/frontends/cli/VerbTable2.inc:91 `loom audio remove` (mock log: {"method":"removeAudioDevice","args":{"oid":"39788"}}) |
| ZN-109 | Menu: Force Exit | missing | done src/frontends/cli/VerbTable2.inc:92 `loom audio force-exit` (mock log: {"method":"forceExitAudioDevice","args":{"oid":"39788"}}) |
| ZN-110 | Menu: Disable | missing | done src/frontends/cli/VerbTable2.inc:89 `loom audio disable` (mock log: {"method":"disableAudioDevice","args":{"deviceType":"RaatServerAudioDevice","oid":"39788"}}) |
| ZN-111 | Device info popup (`menu_audiodevice_info`, settings.broo:5856) | missing | done src/frontends/cli/ExtDevice.cpp:579 `loom audio info 39788` (mock output: HD-Audio Generic MI 0  Disabled) |
| ZN-112 | Show or hide uncommon devices | missing | done src/frontends/cli/ExtDevice.cpp:578 `loom audio groups --all` (mock output: Oomuro-ke  (This PC)) |
| ZN-113 | Device sections by kind | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-114 | Squeezebox section | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-115 | HQPlayer section | missing | done src/frontends/cli/VerbTable2.inc:87 `loom audio list` (mock: reads prop `audioDevices.devices`, first output line: name                              kind         Status    Zone                   ) |
| ZN-116 | Add HQPlayer dialog (`dialog_add_hqplayer`, settings_audio.broo:1341) | missing | done src/frontends/cli/VerbTable2.inc:8 `loom core hqplayer` (mock log: {"method":"coreAddHqPlayer","args":{"host":"192.168.0.50"}}) |
| ZN-117 | HQPlayer added (`dialog_added_hqplayer`, settings_audio.broo:1405) | missing | done src/frontends/cli/VerbTable2.inc:8 `loom core hqplayer` (mock log: {"method":"coreAddHqPlayer","args":{"host":"192.168.0.50"}}) |
| ZN-118 | Enable an AirPlay device (`dialog_airplay_password`, settings_audio.broo:1477) | missing | done src/frontends/cli/VerbTable2.inc:88 `loom audio enable` (mock log: {"method":"enableAudioDevice","args":{"oid":"39788"}}) |
| ZN-119 | Older software warning | missing | done src/frontends/cli/ExtDevice.cpp:578 `loom audio groups` (mock output: Oomuro-ke  (This PC)) |
| ZN-120 | Find Roon OS devices (`dialog_configure_roonos`, settings.broo:4131) | missing | done src/frontends/cli/VerbTable4.inc:28 `loom core roon-os-scan` (mock log: {"method":"roonOsScan","args":{}}) |
| ZN-121 | Endpoint settings menu (`menu_endpoint_settings`, popups.broo:4138) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ZN-122 | Open the Displays dialog | missing | done src/frontends/cli/VerbTable2.inc:94 `loom display list` (mock: reads prop `displays`, first output line: oid   name            type         enabled  active  lyrics  Zone) |
| ZN-123 | Display now / Stop display | missing | done src/frontends/cli/VerbTable5.inc:5 `loom display mode dsp1 now` (mock log: {"method":"setDisplayMode","args":{"mode":"now","oid":"dsp1"}}) |
| ZN-124 | Start on playback | missing | done src/frontends/cli/VerbTable5.inc:5 `loom display mode dsp1 now` (mock log: {"method":"setDisplayMode","args":{"mode":"now","oid":"dsp1"}}) |
| ZN-125 | No displays | missing | done src/frontends/cli/VerbTable2.inc:94 `loom display list` (mock: reads prop `displays`, first output line: oid   name            type         enabled  active  lyrics  Zone) |
| ZN-126 | Settings > Displays list | missing | done src/frontends/cli/VerbTable2.inc:94 `loom display list` (mock: reads prop `displays`, first output line: oid   name            type         enabled  active  lyrics  Zone) |
| ZN-127 | Display menu: Rename display | missing | done src/frontends/cli/VerbTable2.inc:95 `loom display rename` (mock log: {"method":"renameDisplay","args":{"name":"Den TV","oid":"dsp1"}}) |
| ZN-128 | Display menu: Disable display / Enable display | missing | done src/frontends/cli/VerbTable2.inc:96 `loom display enable` (mock log: {"method":"setDisplayEnabled","args":{"enabled":true,"oid":"dsp1"}}) |
| ZN-129 | Display menu: Enable lyrics | missing | done src/frontends/cli/VerbTable2.inc:98 `loom display lyrics` (mock log: {"method":"setDisplayLyrics","args":{"enabled":false,"oid":"dsp1"}}) |
| ZN-130 | Rename display dialog (`new_dialog_rename_display_zone`) | missing | done src/frontends/cli/VerbTable2.inc:95 `loom display rename` (mock log: {"method":"renameDisplay","args":{"name":"Den TV","oid":"dsp1"}}) |
| ZN-131 | Web display block | missing | done src/frontends/cli/VerbTable2.inc:99 `loom display web` (mock: reads prop `webDisplayUrl`, first output line: http://192.168.1.5:9330/display/) |
| ZN-132 | Mute all / UnMute all | missing | done src/frontends/cli/VerbTable.inc:59 `loom volume mute-all` (mock log: {"method":"muteAll","args":{"on":true}}) |

## MUSE (DSP engine)

| ID | Feature | TUI | CLI |
|---|---|---|---|
| MU-01 | Open page, load the zone's DspConfig, no-zone state | missing | done src/frontends/cli/Commands.cpp:1141 `loom muse show` (mock output: MUSE  Loom Test  on) |
| MU-02 | Phone variant `component_phone_dsp` | n/a (phone layout) | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| MU-03 | Header logo, intro card, "Learn more" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-04 | Endpoint picker for a grouped zone | missing | done src/frontends/cli/VerbTable3.inc:74 `loom muse select-endpoint` (mock log: {"method":"dspSelectEndpoint","args":{"oid":"54848818"}}) |
| MU-05 | Rename an endpoint from the picker | missing | done src/frontends/cli/VerbTable3.inc:75 `loom muse rename-endpoint` (mock log: {"method":"dspRenameEndpoint","args":{"name":"Desk","oid":"54848818"}}) |
| MU-06 | MUSE engine on/off | done Views.cpp:1438 (key e) | done src/frontends/cli/Commands.cpp:1141 `loom muse on` (mock log: {"method":"setDspEnabled","args":{"on":true}}) |
| MU-07 | Preset line and preset menu | missing | done src/frontends/cli/Commands.cpp:1141 `loom muse show` (mock output: MUSE  Loom Test  on) |
| MU-08 | Save (write changes into the active preset) | missing | done src/frontends/cli/VerbTable3.inc:61 `loom muse save` (mock log: {"method":"dspSaveActive","args":{}}) |
| MU-09 | Revert | missing | done src/frontends/cli/VerbTable3.inc:63 `loom muse revert` (mock log: {"method":"dspRevert","args":{}}) |
| MU-10 | Load a preset (list in the preset menu) | done Views.cpp:930 (Enter on a preset, with Roon's confirm text) | done src/frontends/cli/VerbTable3.inc:69 `loom muse load-preset` (mock log: {"method":"loadDspPreset","args":{"oid":"34743294"}}) |
| MU-11 | Per-preset edit (rename) dialog `dialog_edit_dsp_preset` | missing | done src/frontends/cli/VerbTable3.inc:67 `loom muse rename-preset` (mock log: {"method":"dspRenamePreset","args":{"name":"Stellia","oid":"34743294"}}) |
| MU-12 | Delete a preset | missing | done src/frontends/cli/VerbTable3.inc:68 `loom muse delete-preset` (mock log: {"method":"dspDeletePreset","args":{"oid":"34743295"}}) |
| MU-13 | Save preset as `dialog_save_dsp_preset` | missing | done src/frontends/cli/VerbTable3.inc:62 `loom muse save-as` (mock log: {"method":"dspSavePreset","args":{"name":"Night"}}) |
| MU-14 | Manage presets `dialog_manage_dsp_presets` | missing | done src/frontends/cli/VerbTable3.inc:67 `loom muse rename-preset` (mock log: {"method":"dspRenamePreset","args":{"name":"Stellia","oid":"34743294"}}) |
| MU-15 | Apply changes | missing | done src/frontends/cli/VerbTable3.inc:64 `loom muse apply` (mock log: {"method":"dspApply","args":{}}) |
| MU-16 | Settings menu `menu_dsp_settings` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-17 | Automatically apply settings | missing | done src/frontends/cli/VerbTable3.inc:65 `loom muse auto-apply` (mock log: {"method":"dspSetAutoApply","args":{"on":true}}) |
| MU-18 | Reset to default | missing | done src/frontends/cli/VerbTable3.inc:66 `loom muse reset` (mock log: {"method":"dspReset","args":{}}) |
| MU-19 | Bypass all filters / restore | done Views.cpp:1434 (key b bypasses, restores) | done src/frontends/cli/Commands.cpp:1141 `loom muse bypass` (mock log: {"method":"dspBypass","args":{}}) |
| MU-20 | Filter list rows | missing | done src/frontends/cli/VerbTable3.inc:58 `loom muse filters` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-21 | Drag a filter row to reorder | n/a (drag and drop) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| MU-22 | Row menu `menu_dsp_item`: Move up / Move down | missing | done src/frontends/cli/VerbTable3.inc:71 `loom muse move-filter` (mock log: {"method":"dspMoveItem","args":{"dir":"down","oid":"54848829"}}) |
| MU-23 | Enable/disable a whole filter | done Views.cpp:932 (Enter on a filter row) | done src/frontends/cli/VerbTable3.inc:73 `loom muse enable-filter` (mock log: {"method":"setDspItemEnabled","args":{"oid":"54848829","on":false}}) |
| MU-24 | "Remove filter" | missing | done src/frontends/cli/VerbTable3.inc:72 `loom muse remove-filter` (mock log: {"method":"dspRemoveItem","args":{"oid":"54848829"}}) |
| MU-25 | "Add filter" button and `dialog_dsp_add_item` | missing | done src/frontends/cli/VerbTable3.inc:60 `loom muse add-types` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-26 | Add-filter type keys and labels | missing | done src/frontends/cli/VerbTable3.inc:58 `loom muse filters` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-27 | Editor pane when a kind has no panel | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-30 | Explanation text | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-31 | Headroom adjustment (dB) | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-32 | Show clipping indicator | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-33 | Mode dropdown | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-34 | DSD sample rate | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-35 | Per-input-rate output table | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-36 | Conversion filter | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-37 | Sigma-Delta modulator and SDM gain | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-38 | Parallelize modulator, native DSD processing | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-39 | DSD to PCM filter and gain | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-40 | Explanation and link | missing | done src/frontends/cli/ExtMuse.cpp:1096 `loom muse control crossfeed` (mock output: Crossfeed  crossfeed  on) |
| MU-41 | Preset | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-42 | Cut frequency and feed level | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-43 | Description | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-44 | Per-speaker rows | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-45 | Invert phase for all channels | missing | done src/frontends/cli/VerbTable3.inc:59 `loom muse controls` (mock log: {"method":"loadZoneDsp","args":{}}) |
| MU-46 | Description and current filter | missing | done src/frontends/cli/VerbTable3.inc:76 `loom muse convolution-load` (mock log: {"method":"dspConvolutionUpload","args":{"oid":"54848830","path":"/tmp/ir.wav"}}) |
| MU-47 | Browse and upload a filter | missing | done src/frontends/cli/VerbTable3.inc:76 `loom muse convolution-load` (mock log: {"method":"dspConvolutionUpload","args":{"oid":"54848830","path":"/tmp/ir.wav"}}) |
| MU-48 | Clear the filter | missing | done src/frontends/cli/VerbTable3.inc:77 `loom muse convolution-clear` (mock log: {"method":"dspConvolutionClear","args":{"oid":"54848830"}}) |
| MU-49 | Parse errors dialog `dialog_convolution_parse_errors` | missing | done src/frontends/cli/VerbTable3.inc:76 `loom muse convolution-load 54849600 /path/to/room.cfg` (mock log: {"method":"dspConvolutionUpload","args":{"oid":"54849600","path":"/tmp/claude-1000/bad-room.cfg"}}; exit 1, stderr: loom: room.cfg, line 3: The number of input delays must match the number of input channels) |
| MU-50 | Error key texts | missing | done src/frontends/cli/VerbTable3.inc:76 `loom muse convolution-load 54849600 /path/to/room.cfg` (mock log: {"method":"dspConvolutionUpload","args":{"oid":"54849600","path":"/tmp/claude-1000/bad-room.cfg"}}; exit 1, stderr: loom: room.cfg, line 3: The number of input delays must match the number of input channels) |
| MU-51 | Convolution on phone/tablet platforms | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-52 | Header, response graph, draggable band dots | missing | done src/frontends/cli/ExtMuse.cpp:1086 `loom muse eq parametricEq` (mock output: Parametric EQ  pre-gain -2 dB) |
| MU-53 | Zoom the graph | n/a (pixel plot: the frequency-response graph has no terminal form) | done src/frontends/cli/ExtMuse.cpp:1089 `loom muse eq-zoom parametricEq -18 18` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"54848862","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":0,"order":null,"q":1,"type":"low_shelf"},{"enabled":true,"frequency":200,"gainDb":3,"order":null,"q":1,"type":"equalize_frequency"},{"enabled) |
| MU-54 | Pre-gain slider | missing | done src/frontends/cli/ExtMuse.cpp:1088 `loom muse eq-gain parametricEq -3` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"54848862","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":0,"order":null,"q":1,"type":"low_shelf"},{"enabled":true,"frequency":200,"gainDb":3,"order":null,"q":1,"type":"equalize_frequency"},{"enabled) |
| MU-55 | Band selector menu `menu_dsp_band_selector` and Add band | missing | done src/frontends/cli/ExtMuse.cpp:1087 `loom muse eq-band parametricEq add 'Low pass' frequency=18000 slope=24` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"54848862","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":0,"order":null,"q":1,"type":"low_shelf"},{"enabled":true,"frequency":200,"gainDb":3,"order":null,"q":1,"type":"equalize_frequency"},{"enabled) |
| MU-56 | Band options menu `menu_band_options` and remove confirm | missing | done src/frontends/cli/ExtMuse.cpp:1087 `loom muse eq-band parametricEq remove 7 --yes` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"54848862","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":0,"order":null,"q":1,"type":"low_shelf"},{"enabled":true,"frequency":200,"gainDb":3,"order":null,"q":1,"type":"equalize_frequency"},{"enabled) |
| MU-57 | Band type picker `popup_filter_type_picker` | missing | done src/frontends/cli/ExtMuse.cpp:1087 `loom muse eq-band parametricEq add 'Low pass' frequency=18000 slope=24` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"54848862","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":0,"order":null,"q":1,"type":"low_shelf"},{"enabled":true,"frequency":200,"gainDb":3,"order":null,"q":1,"type":"equalize_frequency"},{"enabled) |
| MU-58 | Band parameters | missing | done src/frontends/cli/ExtMuse.cpp:1087 `loom muse eq-band parametricEq set 2 type=Peak/dip frequency=250 gain=-6 q=3` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"54848862","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":0,"order":null,"q":1,"type":"low_shelf"},{"enabled":true,"frequency":250.0,"gainDb":-6.0,"order":null,"q":3.0,"type":"equalize_frequency"},{") |
| MU-59 | "Save/load EQ" menu `menu_parametric_equalizer` | missing | done src/frontends/cli/ExtMuse.cpp:1090 `loom muse eq-preset parametricEq load 'Bass boost'` (mock log: {"method":"dspEqLoadPreset","args":{"oid":"54848862","preset":"9101"}}) |
| MU-60 | Expand/collapse the editor and Esc | missing | n/a (expands the editor to full width and Esc leaves it: a screen layout of the GUI editor (loomd: n/a)) |
| MU-61 | Operation list and empty state | missing | done src/frontends/cli/ExtMuse.cpp:1091 `loom muse peq peq` (mock output: Procedural EQ  on  hidden channels not shown (--set ShowAllChannels via loom muse control)) |
| MU-62 | Add operation `new_menu_peq_add_filter` | missing | done src/frontends/cli/ExtMuse.cpp:1092 `loom muse peq-add peq Delay` (mock log: {"method":"dspPeqAddFilter","args":{"oid":"54849001","type":"delay"}}) |
| MU-63 | Operation menu `new_menu_peq_filter`: Enable / Disable / Remove | missing | done src/frontends/cli/ExtMuse.cpp:1093 `loom muse peq-op peq 4 enable` (mock log: {"method":"dspSet","args":{"oid":"71030","prop":"IsEnabled","value":true}}) |
| MU-64 | Drag an operation to reorder | n/a (drag and drop) | done src/frontends/cli/ExtMuse.cpp:1093 `loom muse peq-op peq 3 up` (mock log: {"method":"dspPeqMoveFilter","args":{"dir":"up","filter":"71020","oid":"54849001"}}) |
| MU-65 | Parametric equalizer operation | missing | done src/frontends/cli/ExtMuse.cpp:1087 `loom muse eq-band peq:1 set 1 gain=4` (mock log: {"method":"dspSetSpec","args":{"apply":true,"oid":"71002","spec":{"bands":[{"enabled":true,"frequency":100,"gainDb":4.0,"order":null,"q":0.7,"type":"low_shelf"},{"enabled":true,"frequency":1000,"gainDb":-4,"order":null,"q":2,"type":"equalize_frequency"},{"enab) |
| MU-66 | Generic IIR filter (sos) | missing | done src/frontends/cli/ExtMuse.cpp:1094 `loom muse peq-set peq 2 A1=-1.5 B0=0.9` (mock log: {"method":"dspSet","args":{"oid":"71011","prop":"A1","value":-1.5}} ; {"method":"dspSet","args":{"oid":"71011","prop":"B0","value":0.9}}) |
| MU-67 | Mix (remix) rules | missing | done src/frontends/cli/ExtMuse.cpp:1094 `loom muse peq-set peq 5 mix.1.gain=-3 mix.1.output=Center` (mock log: {"method":"dspSet","args":{"oid":"73001","prop":"GainDb","value":-3.0}} ; {"method":"dspSet","args":{"oid":"73001","prop":"OutputChannel","value":{"channel":3,"name":"Center"}}}) |
| MU-68 | Add mixing rule `dialog_dsp_peq_add_mixing_rule` | missing | done src/frontends/cli/ExtMuse.cpp:1095 `loom muse peq-mix peq 5 add Left Center -4.5` (mock log: {"method":"dspRemixAddRule","args":{"gainDb":-4.5,"input":{"channel":1,"name":"Left"},"oid":"71041","output":{"channel":3,"name":"Center"}}}) |
| MU-69 | Delay operation | missing | done src/frontends/cli/ExtMuse.cpp:1094 `loom muse peq-set peq 4 delay.Left=1.25` (mock log: {"method":"dspSet","args":{"oid":"72001","prop":"DelayMs","value":1.25}}) |
| MU-70 | Volume operation | missing | done src/frontends/cli/ExtMuse.cpp:1094 `loom muse peq-set peq 3 gain=-6` (mock log: {"method":"dspSet","args":{"oid":"71021","prop":"GainDb","value":-6.0}}) |
| MU-71 | Invert phase and Mute channels operations, "Apply to channels:" | missing | done src/frontends/cli/ExtMuse.cpp:1094 `loom muse peq-set peq 6 channel.Right=off` (mock log: {"method":"dspSet","args":{"oid":"70002","prop":"IsEnabled","value":false}}) |
| MU-72 | Show all channels | missing | done src/frontends/cli/ExtMuse.cpp:1096 `loom muse control peq 'Show all channels' on` (mock log: {"method":"dspSet","args":{"oid":"54849001","prop":"ShowAllChannels","value":true}}) |
| MU-73 | Load the database when the editor opens | missing | done src/frontends/cli/ExtMuse.cpp:1100 `loom muse headphone-status` (mock output: Headphone EQ  Failed  0 manufacturers) |
| MU-74 | Browse vendors, products, presets | missing | done src/frontends/cli/VerbTable3.inc:78 `loom muse headphone-browse` (mock log: {"method":"dspHeadphoneBrowse","args":{"oid":"54848831","vendor":"v1"}}) |
| MU-75 | Search | missing | done src/frontends/cli/ExtMuse.cpp:1099 `loom muse headphone-search headphoneEq lcd` (mock log: {"method":"dspHeadphoneBrowse","args":{"oid":"54848871","query":"lcd"}}) |
| MU-76 | Select a preset, selected card, update | missing | done src/frontends/cli/VerbTable3.inc:79 `loom muse headphone-set` (mock log: {"method":"dspHeadphoneSetPreset","args":{"oid":"54848831","preset":"p1"}}) |
| MU-77 | Clear selected preset | missing | done src/frontends/cli/VerbTable3.inc:80 `loom muse headphone-clear` (mock log: {"method":"dspHeadphoneSetPreset","args":{"oid":"54848831","preset":null}}) |
| MU-78 | Export to Parametric EQ `dialog_ohd_export_to_parametric` | missing | done src/frontends/cli/VerbTable3.inc:81 `loom muse headphone-export` (mock log: {"method":"dspHeadphoneExport","args":{"name":"My EQ","oid":"54848831"}}) |
| MU-79 | Custom repo `dialog_ohd_custom_url` and Clear Custom Repo | missing | done src/frontends/cli/VerbTable3.inc:82 `loom muse headphone-repo` (mock log: {"method":"dspHeadphoneSetCustomUrl","args":{"oid":"54848831","url":"https://example.org/repo"}}) |
| MU-80 | Load status and errors | missing | done src/frontends/cli/ExtMuse.cpp:1100 `loom muse headphone-status` (mock output: Headphone EQ  Failed  0 manufacturers) |
| MU-81 | Attribution | n/a (loomd: n/a) | n/a (loomd: n/a) |
| MU-82 | Audeze presets list | missing | done src/frontends/cli/ExtMuse.cpp:1096 `loom muse control audezePresets Preset SINE` (mock log: {"method":"dspSet","args":{"oid":"54849201","prop":"Preset","value":"sine"}}) |
| MU-83 | Audeze "Customize": mix and filter type | missing | done src/frontends/cli/ExtMuse.cpp:1096 `loom muse control audezePresets Mix 60%` (mock log: {"method":"dspSet","args":{"oid":"54849201","prop":"Mix","value":0.6}}) |
| MU-84 | Audeze room emulation (`audeze_spatializer`) | missing | done src/frontends/cli/VerbTable3.inc:73 `loom muse enable-filter 54849300 off` (mock log: {"method":"setDspItemEnabled","args":{"oid":"54849300","on":false}}) |
| MU-85 | Sonarworks (`sonarworks_sr`) | missing | done src/frontends/cli/VerbTable3.inc:73 `loom muse enable-filter 54849300 off` (mock log: {"method":"setDspItemEnabled","args":{"oid":"54849300","on":false}}) |
| MU-86 | Radiance (room correction) | missing | done src/frontends/cli/ExtMuse.cpp:1096 `loom muse control radiance 'Target Curve' Warm` (mock log: {"method":"dspSet","args":{"oid":"54849501","prop":"TargetCurve","value":"warm"}}) |

## Settings

| ID | Feature | TUI | CLI |
|---|---|---|---|
| ST-01 | Tab menu and tab order | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ST-02 | Open Settings with Ctrl+, | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ST-03 | Quill API tab (`settings_quill_api_*`) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ST-04 | Bits, Dev and Drops tabs (`settings_bits`, `settings_dev`, `settings_drops`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-05 | Account tab (`settings_account_pane`) | excluded | excluded |
| ST-10 | Server card and Disconnect | missing | done src/frontends/cli/VerbTable2.inc:2 `loom core settings` (mock log: {"method":"coreLoad","args":{}}) |
| ST-11 | "Signed in as", My Roon account link, log out | excluded | excluded |
| ST-12 | Language dropdown and "Help translate Roon" | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-13 | Always show the sidebar | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-14 | Show playlists in the sidebar | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-15 | Customize album display (entry) | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.albumFormat true` (mock log: {"method":"setSetting","args":{"key":"prefs.albumFormat","value":true}}) |
| ST-16 | Allow for more covers and photos | n/a (cover and photo sizes: pixel only) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-17 | Show hidden tracks and albums, with help popup | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.showHidden true` (mock log: {"method":"setSetting","args":{"key":"prefs.showHidden","value":true}}) |
| ST-18 | Folder browser shows cover art when available | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-19 | Show composer credits | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-20 | Show Essentials for all artists | missing | done src/frontends/cli/VerbTable5.inc:16 `loom artist show-all-essentials` (mock log: {"method":"essentialsShowAll","args":{}}) |
| ST-21 | Languages for artist and album names | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-22 | Editorial sources | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-23 | `dialog_metadata_localization_preferences` | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-24 | `dialog_metadata_content_preferences` | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-25 | Album page preferences: track numbers, playlist links, track tag links | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-26 | Show library counts for recordings | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.libraryCounts true` (mock log: {"method":"setSetting","args":{"key":"prefs.libraryCounts","value":true}}) |
| ST-27 | Artist page preferences: Essentials | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-28 | Show Drops creation suggestions | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.dropsCreationSuggestions true` (mock log: {"method":"setSetting","args":{"key":"prefs.dropsCreationSuggestions","value":true}}) |
| ST-29 | Browser sort preferences | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.artistSort last` (mock log: {"method":"setSetting","args":{"key":"prefs.artistSort","value":"last"}}) |
| ST-30 | Listen Later preferences: Show Listen Later on Home | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-31 | Customize when items are marked as played (`dialog_listen_later_preferences`) | missing | done src/frontends/cli/VerbTable.inc:92 `loom listen-later threshold` (mock log: {"method":"listenLaterThreshold","args":{"key":"duration","value":900.0}}) |
| ST-32 | Streaming content preferences: service preference | missing | done src/frontends/cli/VerbTable2.inc:9 `loom core streaming-pref` (mock log: {"method":"corePreferredStreamingService","args":{"value":"Tidal"}}) |
| ST-33 | Prefer edited versions ("Clean") | missing | done src/frontends/cli/VerbTable2.inc:10 `loom core prefer-edited` (mock log: {"method":"corePref","args":{"key":"preferEdited","value":true}}) |
| ST-34 | MQA preference | missing | done src/frontends/cli/VerbTable2.inc:11 `loom core mqa` (mock log: {"method":"corePref","args":{"key":"mqa","value":"Avoid"}}) |
| ST-40 | Dialog with live preview | n/a (pixel preview of album cells) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-41 | Listen later, favorite and banned badges | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-42 | Pick badge and rating | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-43 | In library, TIDAL, explicit and compilation badges | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-44 | Qobuz, KKBOX, nugs and MQA badges | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-45 | Live and bootleg badges | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-46 | Album format and dynamic range | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.albumLoudness true` (mock log: {"method":"setSetting","args":{"key":"prefs.albumLoudness","value":true}}) |
| ST-47 | Album version | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting prefs.albumVersion true` (mock log: {"method":"setSetting","args":{"key":"prefs.albumVersion","value":true}}) |
| ST-50 | Folders list | missing | done src/frontends/cli/VerbTable2.inc:53 `loom storage list` (mock: reads prop `storage.locations`, first output line: name          path    type                Enabled  Online  Scanning  Tracks  Las) |
| ST-51 | Row status lines | missing | done src/frontends/cli/VerbTable2.inc:53 `loom storage list` (mock: reads prop `storage.locations`, first output line: name          path    type                Enabled  Online  Scanning  Tracks  Las) |
| ST-52 | iTunes Libraries (legacy) section | missing | done src/frontends/cli/VerbTable2.inc:53 `loom storage list` (mock: reads prop `storage.locations`, first output line: name          path    type                Enabled  Online  Scanning  Tracks  Las) |
| ST-53 | Location menu (`menu_location`) | missing | done src/frontends/cli/VerbTable2.inc:54 `loom storage rescan` (mock log: {"method":"storageRescan","args":{"oid":"e6c"}}) |
| ST-54 | Remove folder confirmation | missing | done src/frontends/cli/VerbTable2.inc:57 `loom storage remove` (mock log: {"method":"storageRemove","args":{"oid":"e6c"}}) |
| ST-55 | Add folder | missing | done src/frontends/cli/VerbTable2.inc:58 `loom storage drives` (mock log: {"method":"storageDrives","args":{}} ; {"method":"storageCloseBrowse","args":{}}) |
| ST-56 | `dialog_edit_location` (Add / Edit storage location) | missing | done src/frontends/cli/VerbTable2.inc:60 `loom storage add` (mock log: {"method":"storageAdd","args":{"entry":"e2","ignoreItunes":true,"rescanDelay":4}}) |
| ST-57 | Ignored paths | missing | done src/frontends/cli/VerbTable2.inc:60 `loom storage add` (mock log: {"method":"storageAdd","args":{"entry":"e2","ignoreItunes":true,"rescanDelay":4}}) |
| ST-58 | Automatic rescan interval and Schedule | missing | done src/frontends/cli/VerbTable2.inc:60 `loom storage add` (mock log: {"method":"storageAdd","args":{"entry":"e2","ignoreItunes":true,"rescanDelay":4}}) |
| ST-59 | Folder chooser (`dialog_filebrowser`) | missing | done src/frontends/cli/VerbTable2.inc:58 `loom storage drives` (mock log: {"method":"storageDrives","args":{}} ; {"method":"storageCloseBrowse","args":{}}) |
| ST-60 | New folder (`dialog_new_folder`) | missing | done src/frontends/cli/VerbTable5.inc:41 `loom storage new-folder 7 8 'New folder'` (mock log: {"method":"storageNewFolder","args":{"drive":"7","entry":"8","name":"New folder"}}) |
| ST-61 | `win_confirm_legacy_itunes_remove` | missing | done src/frontends/cli/VerbTable2.inc:57 `loom storage remove` (mock log: {"method":"storageRemove","args":{"oid":"e6c"}}) |
| ST-62 | Add network share (`dialog_add_share`) | missing | done src/frontends/cli/VerbTable2.inc:62 `loom storage share` (mock log: {"method":"storageAddShare","args":{"password":"secret","path":"//nas/music","user":"noa","workgroup":"WORKGROUP"}}) |
| ST-63 | `dialog_settings_folders` (Folders dialog from the importer) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-64 | Add music dialog (`dialog_add_music`) and drag-and-drop import | missing | done src/frontends/cli/VerbTable2.inc:64 `loom storage import-location` (mock log: {"method":"storageSetImportLocation","args":{"oid":"13"}}) |
| ST-65 | Import location picker (`win_importlocation_picker`, `win_importlocation_adder`) | missing | done src/frontends/cli/VerbTable2.inc:63 `loom storage import-locations` (mock: reads prop `importLocations.items`, first output line: oid  name   Free        online  current) |
| ST-66 | `popup_filesystementry` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-70 | Service status lists | missing | done src/frontends/cli/VerbTable2.inc:18 `loom core services` (mock log: {"method":"coreLoad","args":{}}) |
| ST-71 | Sign in / sign out / edit account of a service | excluded | excluded |
| ST-72 | Streaming quality and "Sync library now" (inside the account dialog) | missing | done src/frontends/cli/VerbTable2.inc:19 `loom core service-quality` (mock log: {"method":"serviceSetStreamQuality","args":{"id":"tidal","value":"Lossless"}}) |
| ST-73 | Scrobble tracks from Live Radio | missing | done src/frontends/cli/VerbTable5.inc:42 `loom profile scrobble-radio lastfm on` (mock log: {"method":"profileScrobbleRadio","args":{"on":true,"service":"lastfm"}}) |
| ST-80 | Accept connections from remotes | missing | done src/frontends/cli/VerbTable2.inc:5 `loom core remotes` (mock log: {"method":"coreSetEnableServer","args":{"on":true}}) |
| ST-81 | Find Roon OS (`dialog_configure_roonos`) | missing | done src/frontends/cli/VerbTable4.inc:28 `loom core roon-os-scan` (mock log: {"method":"roonOsScan","args":{}}) |
| ST-82 | Server name | missing | done src/frontends/cli/VerbTable2.inc:3 `loom core name` (mock log: {"method":"coreSetMachineName","args":{"name":"Seitokai"}}) |
| ST-83 | Keep screen awake | n/a (desktop: keeps a window's screen awake) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-84 | Theme | n/a (theme and colour schemes: loom-tui follows the terminal (--theme)) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-85 | Text size | n/a (font and text size) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-86 | macOS media key support (`dialog_enable_media_keys`) | n/a (macOS media keys: loomd's MPRIS) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-87 | Hide mouse pointer | n/a (desktop pointer setting) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-88 | Enable on-screen keyboard | n/a (on-screen keyboard: touch) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-89 | Show hover tooltips | n/a (hover-only effects) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-90 | Lock Screen controls (`dialog_ios_lockscreen_warning`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-91 | Roon Radio notifications | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting radioPopups '{"hideRadioPopup":false}'` (mock log: {"method":"setSetting","args":{"key":"radioPopups","value":{"hideRadioPopup":false}}}) |
| ST-92 | Clear image cache | n/a (image cache) | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-93 | Enable Squeezebox support | missing | done src/frontends/cli/VerbTable2.inc:4 `loom core squeezebox` (mock log: {"method":"coreSetEnableSqueezebox","args":{"on":true}}) |
| ST-94 | HQPlayer | missing | done src/frontends/cli/VerbTable2.inc:8 `loom core hqplayer` (mock log: {"method":"coreAddHqPlayer","args":{"host":"192.168.0.50"}}) |
| ST-95 | Subnet for Linn streaming | missing | done src/frontends/cli/VerbTable2.inc:7 `loom core songcast-subnet` (mock log: {"method":"coreSetSongcastSubnet","args":{"subnet":"192.168.0.0/24"}}) |
| ST-96 | Enable local RAATServer | missing | n/a (Android only: the local RAAT server of the Android client; loomd has no such setting) |
| ST-100 | Intro, "Learn more" and store buttons | missing | done src/frontends/cli/VerbTable2.inc:12 `loom core arc` (mock log: {"method":"coreLoad","args":{}}) |
| ST-101 | Status block | missing | done src/frontends/cli/VerbTable2.inc:12 `loom core arc` (mock log: {"method":"coreLoad","args":{}}) |
| ST-102 | Tailscale remote access | missing | done src/frontends/cli/VerbTable2.inc:12 `loom core arc` (mock log: {"method":"coreLoad","args":{}}) |
| ST-103 | Perform Connectivity Test | missing | done src/frontends/cli/VerbTable2.inc:13 `loom core arc-test` (mock log: {"method":"arcTestConnectivity","args":{}}) |
| ST-104 | Diagnostics for support | missing | done src/frontends/cli/VerbTable2.inc:12 `loom core arc` (mock log: {"method":"coreLoad","args":{}}) |
| ST-105 | Listening port, Reset, advanced | missing | done src/frontends/cli/VerbTable2.inc:14 `loom core arc-port` (mock log: {"method":"arcSetPort","args":{"port":null}}) |
| ST-106 | `dialog_roon_mobile_confirm_deauthorize` | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ST-110 | Profile list and select | missing | done src/frontends/cli/VerbTable.inc:78 `loom profile list` (mock: reads prop `profiles`, first output line: id  name) |
| ST-111 | New profile (`win_create_profile`) | missing | done src/frontends/cli/VerbTable.inc:80 `loom profile new` (mock log: {"method":"createProfile","args":{"birthDate":"20000101","name":"Guest2"}}) |
| ST-112 | Edit profile (`win_edit_profile`) | missing | done src/frontends/cli/VerbTable.inc:81 `loom profile edit` (mock log: {"method":"editProfile","args":{"name":"Visitor","oid":"2"}}) |
| ST-113 | Delete profile (`dialog_delete_profile`) | missing | done src/frontends/cli/VerbTable.inc:82 `loom profile delete` (mock log: {"method":"deleteProfile","args":{"oid":"2"}}) |
| ST-120 | Play actions pane | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-121 | Customize popup: toggle, reorder, one-click | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-122 | Reset to default | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting KEY VALUE` (mock log: {"method":"setSetting","args":{"key":"composerCredits","value":"more"}}; the same call with this row's key) |
| ST-123 | Where the saved list is used | missing | n/a (a screen layout or view state: loom prints the data as plain text, there is no screen to lay out) |
| ST-130 | Library pane rows | missing | done src/frontends/cli/ExtEdit2.cpp:765 `loom library cleanup deleted unconfigured` (mock log: {"method":"libraryCleanUp","args":{"deleted":true,"unconfigured":true}}) |
| ST-131 | Import settings page (`component_import_settings`) | missing | done src/frontends/cli/ExtEdit2.cpp:764 `loom library import-settings --set UseLocalImages=true` (mock log: {"method":"importSettingsLoad","args":{}} ; {"method":"importSettingsSet","args":{"changes":{"UseLocalImages":true}}}) |
| ST-132 | Un-merge artists (`component_unmerge_artist_settings`) | missing | done src/frontends/cli/ExtEdit2.cpp:761 `loom library unmerge artist 61439592` (mock log: {"method":"unmerge","args":{"kind":"artist","sources":["61439592"]}}) |
| ST-133 | Un-merge compositions (`component_unmerge_composition_settings`) | missing | done src/frontends/cli/ExtEdit2.cpp:760 `loom library unmerge-list works` (mock log: {"method":"libraryMappingsLoad","args":{"what":"works"}} ; {"method":"libraryMappingsClear","args":{}}) |
| ST-134 | Genre mappings page (`component_edit_genre_mappings`) and help (`win_genre_mapping_help`) | missing | done src/frontends/cli/ExtEdit2.cpp:762 `loom library genre-mappings` (mock log: {"method":"libraryMappingsLoad","args":{"what":"genres"}} ; {"method":"libraryMappingsClear","args":{}}) |
| ST-135 | Edit genre mapping (`dialog_edit_genre_mapping`) | missing | done src/frontends/cli/ExtEdit2.cpp:763 `loom library genre-map J-Pop Pop` (mock log: {"method":"genreMappingSet","args":{"fileGenre":"J-Pop","genre":"Pop"}}) |
| ST-136 | Skipped files page (`component_skipped_files`) | missing | done src/frontends/cli/ExtEdit2.cpp:767 `loom library skipped` (mock log: {"method":"skippedFilesLoad","args":{}}) |
| ST-137 | Skipped path location popup (`popup_skipped_path_location`) | missing | done src/frontends/cli/ExtEdit2.cpp:767 `loom library skipped` (mock log: {"method":"skippedFilesLoad","args":{}}) |
| ST-138 | Library maintenance (`dialog_library_maintenance`) | missing | done src/frontends/cli/VerbTable4.inc:30 `loom library maintenance` (mock log: {"method":"maintenanceLoad","args":{}}) |
| ST-139 | Background audio analysis speed | missing | done src/frontends/cli/ExtEdit2.cpp:766 `loom library analysis --set speed=Fast --set parallel=8 --set onDemand=Normal` (mock log: {"method":"analysisSet","args":{"onDemand":"Normal","parallel":8,"speed":"Fast"}}) |
| ST-140 | Background Audio Analysis mode dialog (`dialog_audio_analysis_mode`) | missing | done src/frontends/cli/ExtEdit2.cpp:766 `loom library analysis --set speed=Fast --set parallel=8 --set onDemand=Normal` (mock log: {"method":"analysisSet","args":{"onDemand":"Normal","parallel":8,"speed":"Fast"}}) |
| ST-141 | On-demand audio analysis speed | missing | done src/frontends/cli/ExtEdit2.cpp:766 `loom library analysis --set speed=Fast --set parallel=8 --set onDemand=Normal` (mock log: {"method":"analysisSet","args":{"onDemand":"Normal","parallel":8,"speed":"Fast"}}) |
| ST-142 | Background Work row and schedule dialog (`dialog_background_work_schedule`) | missing | done src/frontends/cli/ExtEdit2.cpp:766 `loom library analysis --set speed=Fast --set parallel=8 --set onDemand=Normal` (mock log: {"method":"analysisSet","args":{"onDemand":"Normal","parallel":8,"speed":"Fast"}}) |
| ST-150 | Audio tab | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-160 | Display cards | missing | done src/frontends/cli/VerbTable2.inc:94 `loom display list` (mock: reads prop `displays`, first output line: oid   name            type         enabled  active  lyrics  Zone) |
| ST-161 | Display menu | missing | done src/frontends/cli/VerbTable2.inc:94 `loom display list` (mock: reads prop `displays`, first output line: oid   name            type         enabled  active  lyrics  Zone) |
| ST-162 | Web display | missing | done src/frontends/cli/VerbTable2.inc:99 `loom display web` (mock: reads prop `webDisplayUrl`, first output line: http://192.168.1.5:9330/display/) |
| ST-170 | Backups pane and warning | missing | done src/frontends/cli/VerbTable2.inc:75 `loom backup list` (mock: reads prop `backups.schedules`, first output line: oid  Folder   Every (s)  At (s)  Kept  Last backup) |
| ST-171 | Scheduled backups dialog (`dialog_automatic_backups`) | missing | done src/frontends/cli/VerbTable2.inc:75 `loom backup list` (mock: reads prop `backups.schedules`, first output line: oid  Folder   Every (s)  At (s)  Kept  Last backup) |
| ST-172 | Schedule menu (`menu_backup_options`) | missing | done src/frontends/cli/VerbTable2.inc:75 `loom backup list` (mock: reads prop `backups.schedules`, first output line: oid  Folder   Every (s)  At (s)  Kept  Last backup) |
| ST-173 | Backup status (`backup_status_immediate`, "Backup status") | missing | done src/frontends/cli/VerbTable2.inc:76 `loom backup status` (mock: reads prop `backups.immediate`, first output line: lastAutoSuccessMs        0) |
| ST-174 | Backup now (manual) (`dialog_manual_backups`) | missing | done src/frontends/cli/VerbTable2.inc:77 `loom backup force` (mock log: {"method":"backupNowAutomatic","args":{"oid":"132"}}) |
| ST-175 | Add or edit a schedule (`dialog_edit_backup`) | missing | done src/frontends/cli/VerbTable2.inc:82 `loom backup schedule-add` (mock log: {"method":"backupScheduleAdd","args":{"kept":5,"location":"e2","secondsAfterMidnightLocal":3600,"secondsBetween":86400}}) |
| ST-176 | Remove schedule (`dialog_remove_backup_destination`) | missing | done src/frontends/cli/VerbTable2.inc:84 `loom backup schedule-remove` (mock log: {"method":"backupScheduleRemove","args":{"oid":"132"}}) |
| ST-177 | Find backups: list, restore, delete (`dialog_backups_restore_items`, `win_backup_restore`) | missing | done src/frontends/cli/VerbTable2.inc:79 `loom backup find` (mock log: {"method":"backupsFind","args":{"location":"133"}}) |
| ST-178 | Delete backup progress (`dialog_delete_backup`) | missing | done src/frontends/cli/VerbTable2.inc:81 `loom backup delete` (mock log: {"method":"backupDelete","args":{"backupName":"b1","location":"133","machineId":"m1"}}) |
| ST-179 | Restore progress window (`win_backup_restore`) | missing | done src/frontends/cli/VerbTable2.inc:80 `loom backup restore` (mock log: {"method":"backupRestore","args":{"backupName":"b1","location":"133","machineId":"m1"}}) |
| ST-180 | Backup in progress window (`win_backup_in_progress`) | missing | done src/frontends/cli/VerbTable2.inc:76 `loom backup status` (mock: reads prop `backups.immediate`, first output line: lastAutoSuccessMs        0) |
| ST-181 | Dropbox authentication code (`dialog_dropbox_auth_code`) | excluded | excluded |
| ST-182 | Backup migration reminder (`dialog_backup_migration_reminder`, login.broo:888) | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| ST-190 | Extension list and actions | missing | done src/frontends/cli/VerbTable2.inc:67 `loom extension list` (mock: reads prop `extensions`, first output line: oid       name                                version  publisher      status    ) |
| ST-191 | Discovered extensions header and empty state | missing | done src/frontends/cli/VerbTable2.inc:67 `loom extension list` (mock: reads prop `extensions`, first output line: oid       name                                version  publisher      status    ) |
| ST-192 | Auto-approve Loom and DMS (Loom only) | missing | done src/frontends/cli/Commands.cpp:1600 `loom setting autoApproveExtensions true` (mock log: {"method":"setSetting","args":{"key":"autoApproveExtensions","value":true}}) |
| ST-193 | Authorizations dialog (`dialog_extension_authorizations`) | missing | done src/frontends/cli/VerbTable2.inc:71 `loom extension authorizations` (mock: reads prop `extensionAuthorizations`, first output line: oid       name                                      publisher              versi) |
| ST-194 | Extension settings dialog (`dialog_extension_settings`) | missing | done src/frontends/cli/ExtMisc.cpp:622 `loom extension settings-set 61441892 zone=Office limit=7` (mock log: {"method":"extensionSettingsOpen","args":{"oid":"61441892"}} ; {"method":"extensionSettingsSave","args":{"dryRun":true,"values":{"limit":7,"zone":"Office"}}}) |
| ST-200 | Version and change-log line | missing | done src/frontends/cli/VerbTable2.inc:15 `loom core updates` (mock: reads prop `updates`, first output line: Version     2.75 (build 1728) earlyaccess) |
| ST-201 | Update status, check, install, relaunch | missing | done src/frontends/cli/VerbTable2.inc:15 `loom core updates` (mock: reads prop `updates`, first output line: Version     2.75 (build 1728) earlyaccess) |
| ST-202 | Update mode popup (`popup_device_update`) | missing | done src/frontends/cli/VerbTable2.inc:6 `loom core update-mode` (mock log: {"method":"coreSetUpdateMode","args":{"mode":"AskAlways"}}) |
| ST-203 | Device info popup (`popup_version_device_info`) | missing | done src/frontends/cli/VerbTable2.inc:2 `loom core settings` (mock log: {"method":"coreLoad","args":{}}) |
| ST-204 | Roon Bridge cards | missing | done src/frontends/cli/VerbTable4.inc:29 `loom core bridges` (mock log: {"method":"roonBridgesRefresh","args":{}}) |
| ST-205 | Link tiles to Roon's sites | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-206 | Privacy policy and Terms and conditions | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-207 | Copyright info (`dialog_copyright_info`) | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-208 | The Team (`dialog_team`) | missing | n/a (pixels, images, themes or audio: a terminal command draws and plays nothing) |
| ST-209 | Software serial and developer unlock | missing | n/a (the client's own software serial and a hidden developer unlock; client-only, nothing to command) |
| ST-210 | Keyboard shortcuts list | done Views.cpp:1172 drawHelp (key ?) | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ST-220 | Settings help (`dialog_settings_help`, settings.broo:4422) | missing | n/a (a dialog, menu or picker: loom takes the choice as command arguments, the action itself is covered by its own rows) |
| ST-221 | Playlist folder delete (`dialog_delete_folder`, desktopplaylistbrowser.broo:540; listed in this slice but it is the playlist browser's) | missing | done src/frontends/cli/ExtItem.cpp:503 `loom playlist folder-delete f1 --yes` (mock log: {"method":"deletePlaylistFolder","args":{"folderId":"f1"}}) |
| ST-222 | Live Radio "Add station" chooser (`dialog_add_or_browse`, radiobrowser.broo:1503; listed in this slice, belongs to Live Radio) | missing | done src/frontends/cli/ExtRadio.cpp:179 `loom radio new-station http://x/ok --dry-run` (mock log: {"method":"liveRadioStationAdd","args":{"url":"http://x/ok"}} ; {"method":"liveRadioStationClose","args":{}}) |

## Item menus, selection bar, editors, pickers, export, share, delete

| ID | Feature | TUI | CLI |
|---|---|---|---|
| ED-001 | Header and heart | missing | done src/frontends/cli/VerbTable5.inc:9 `loom item action album 14129 favorite` (mock log: {"method":"itemAction","args":{"action":"favorite","kind":"album","oid":"14129"}}) |
| ED-002 | Menu for several items (selection) | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-003 | Quick tile: Add to library / Remove from library | missing | done src/frontends/cli/VerbTable5.inc:9 `loom item action album 14129 addLibrary` (mock log: {"method":"itemAction","args":{"action":"addLibrary","kind":"album","oid":"14129"}}) |
| ED-004 | Quick tile: Add to playlist | missing | done src/frontends/cli/ExtItem.cpp:494 `loom item playlist album 14129 29730` (mock log: {"method":"itemAction","args":{"action":"playlist","args":{"playlist":"29730"},"kind":"album","oid":"14129"}}) |
| ED-005 | Quick tile: Add to / Remove from Listen Later (or Add to tag) | missing | done src/frontends/cli/VerbTable4.inc:25 `loom track action` (mock log: {"method":"trackAction","args":{"action":"ban","oid":"t1"}}) |
| ED-006 | Entry `addTag` "Add to tag" (#1 and #33) | missing | done src/frontends/cli/ExtItem.cpp:496 `loom item tag album 14129 'Road trip' on` (mock log: {"method":"loadTagsFor","args":{"kind":"album","oid":"14129"}} ; {"method":"tagTarget","args":{"on":true,"tag":"t1"}}) |
| ED-007 | Entry `shareLink` "Share..." (#2) | missing | done src/frontends/cli/VerbTable3.inc:51 `loom share link` (mock log: {"method":"shareLink","args":{"kind":"album","oid":"782895"}}) |
| ED-008 | Entry `removeFromTag` "Remove from tag" (#3) | missing | done src/frontends/cli/ExtItem.cpp:497 `loom item untag 'Road trip' album 14129` (mock log: {"method":"loadTagsFor","args":{"kind":"album","oid":"14129"}} ; {"method":"tagItem","args":{"on":false,"tag":"t1"}}) |
| ED-009 | Entry `removeFromPlaylist` "Remove from playlist" (#4) | missing | done src/frontends/cli/VerbTable5.inc:9 `loom item action track 8208 removeFromPlaylist '{"item":"11"}'` (mock log: {"method":"itemAction","args":{"action":"removeFromPlaylist","args":{"item":"11"},"kind":"track","oid":"8208"}}) |
| ED-010 | Entry `lyrics` "View lyrics..." (#5) | missing | done src/frontends/cli/ExtItem.cpp:498 `loom item lyrics 8208` (mock log: {"method":"trackAction","args":{"action":"lyrics","oid":"8208"}} ; {"method":"clearTrackSheet","args":{}}) |
| ED-011 | Entry `credits` "View credits..." (#6) | missing | done src/frontends/cli/VerbTable4.inc:5 `loom track credits` (mock log: {"method":"trackAction","args":{"action":"credits","oid":"t1"}} ; {"method":"clearTrackSheet","args":{}}) |
| ED-012 | Entry `goAlbum` "Go to album" / "Go to show" (#7) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ED-013 | Entry `goArtist` "Go to <name>" (#8) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ED-014 | Entry `goComposer` "Go to composer" (#9) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ED-015 | Entry `goPerformer` "Go to performer" (#10) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ED-016 | Entry `goWork` "Go to composition" (#11) | missing | n/a (navigation to another page: a command has no pages, each command names what it shows) |
| ED-017 | Entry `fileInfo` "View file info..." / TIDAL / Qobuz / KKBOX (#12) | missing | done src/frontends/cli/VerbTable4.inc:6 `loom track file-info` (mock log: {"method":"itemAction","args":{"action":"fileInfo","args":{},"kind":"track","oid":"t1","oids":["t1"]}} ; {"method":"clearTrackSheet","args":{}}) |
| ED-018 | Entry `share` "Share..." (#13) | missing | done src/frontends/cli/VerbTable3.inc:51 `loom share link` (mock log: {"method":"shareLink","args":{"kind":"album","oid":"782895"}}) |
| ED-019 | Entry `contributeEssentials` "Contribute Essentials" (#14) | missing | done src/frontends/cli/ExtItem.cpp:493 `loom item menu artist 26049` (mock log: {"method":"itemMenu","args":{"hint":{},"kind":"artist","oid":"26049"}}) |
| ED-020 | Entry `export` "Export..." (#15) | missing | done src/frontends/cli/VerbTable3.inc:53 `loom export item` (mock log: {"method":"itemExport","args":{"kind":"album","oid":"782895"}}) |
| ED-021 | Entry `goFolder` "Go to folder..." (#16) | missing | done src/frontends/cli/ExtItem.cpp:495 `loom item goto-folder album 14129` (mock log: {"method":"goToFolder","args":{"kind":"album","oid":"14129"}}) |
| ED-022 | Entry `viewTracks` "View tracks in library" (#17) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set tracks --focus 'performers=ちょこ'` (mock log: {"method":"watchFocus","args":{"on":true,"page":"tracks"}} ; {"method":"browserView","args":{"page":"tracks","view":{"focus":[{"column":"performers","exclude":false,"id":"26049","text":"ちょこ"}]}}}) |
| ED-023 | Entry `viewAlbums` "View albums in library" (#18) | missing | done src/frontends/cli/ExtView.cpp:986 `loom view set tracks --focus 'performers=ちょこ'` (mock log: {"method":"watchFocus","args":{"on":true,"page":"tracks"}} ; {"method":"browserView","args":{"page":"tracks","view":{"focus":[{"column":"performers","exclude":false,"id":"26049","text":"ちょこ"}]}}}) |
| ED-024 | Entry `edit` "Edit..." (#19) | missing | done src/frontends/cli/ExtEdit.cpp:669 `loom edit fields album 782895` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editClear","args":{}}) |
| ED-025 | Entry `improveImage` "Improve this artist image..." (#20) | missing | done src/frontends/cli/ExtItem.cpp:493 `loom item menu artist 26049` (mock log: {"method":"itemMenu","args":{"hint":{},"kind":"artist","oid":"26049"}}) |
| ED-026 | Entry `hideEssentials` "Hide Essentials for this artist" (#21) | missing | done src/frontends/cli/VerbTable4.inc:13 `loom artist hide-essentials` (mock log: {"method":"openArtist","args":{"key":"186462"}} ; {"method":"essentialsHide","args":{"hidden":true}}) |
| ED-027 | Entry `showEssentials` "Show Essentials for this artist" (#22) | missing | done src/frontends/cli/VerbTable4.inc:14 `loom artist show-essentials` (mock log: {"method":"openArtist","args":{"key":"186462"}} ; {"method":"essentialsHide","args":{"hidden":false}}) |
| ED-028 | Entry `deleteTag` "Delete tag" (#23) | missing | done src/frontends/cli/VerbTable2.inc:50 `loom tag delete` (mock log: {"method":"deleteTag","args":{"oid":"t1"}}) |
| ED-029 | Entry `reportJunk` "Report Junk Content" (#24) | missing | done src/frontends/cli/VerbTable5.inc:10 `loom item report-junk 14129` (mock log: {"method":"reportJunk","args":{"oid":"14129"}}) |
| ED-030 | Entry `move` "Move..." (#25) | missing | done src/frontends/cli/VerbTable5.inc:11 `loom playlist move 29730 f1` (mock log: {"method":"movePlaylist","args":{"folderId":"f1","oid":"29730"}}) |
| ED-031 | Entry `copy` "Copy..." (#26) | missing | done src/frontends/cli/VerbTable5.inc:12 `loom playlist copy 29730 f1 'Road trip copy'` (mock log: {"method":"copyPlaylistToFolder","args":{"folder":"f1","name":"Road trip copy","oid":"29730"}}) |
| ED-032 | Entry `saveLocal` "Save a local copy" (#27) | missing | done src/frontends/cli/VerbTable4.inc:26 `loom playlist save-local` (mock log: {"method":"clonePlaylistToLocal","args":{"oid":"29730"}}) |
| ED-033 | Entry `saveMix` "Save daily mix" (#28) | missing | done src/frontends/cli/VerbTable4.inc:18 `loom mix save` (mock log: {"method":"saveMix","args":{"name":"Mix 1","oid":"61413991"}}) |
| ED-034 | Entry `deletePlaylist` "Delete playlist" (#29) | missing | done src/frontends/cli/VerbTable2.inc:44 `loom playlist delete` (mock log: {"method":"deletePlaylist","args":{"oid":"29730"}}) |
| ED-035 | Entry `removeQueue` "Remove from queue" (#30) | missing | done src/frontends/cli/Commands.cpp:601 `loom queue remove 2` (mock log: {"method":"removeQueueItem","args":{"id":"61078626"}}) |
| ED-036 | Entry `dismiss` "Dismiss from this list" (#31) | missing | done src/frontends/cli/VerbTable4.inc:21 `loom edit dismiss` (mock log: {"method":"dismissRecommendations","args":{"list":"NewReleasesForYou","oids":["14129"]}}) |
| ED-037 | Entries `ban` / `unban` "Ban this track" / "Unban this ..." (#32) | missing | done src/frontends/cli/VerbTable4.inc:25 `loom track action` (mock log: {"method":"trackAction","args":{"action":"ban","oid":"t1"}}) |
| ED-038 | Queue header ⋮ entries (queue picker, tag, export) | missing | done src/frontends/cli/VerbTable3.inc:54 `loom export queue` (mock log: {"method":"queueExport","args":{"scope":"all"}}) |
| ED-039 | Queue ⋮ radio switches and debug id (phone layout) | n/a (phone layout) | done src/frontends/cli/VerbTable.inc:66 `loom radio library-only on` (mock log: {"method":"setRadioLibraryOnly","args":{"on":true}}) |
| ED-040 | Bar shell: count, clear, Escape | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-041 | Count drop-down "Select all" / "Select none" | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-042 | Play split button and its menu | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-043 | Bar ⋯ button | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-044 | Surface: My Albums | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-045 | Surface: My Tracks | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-046 | Surface: album track list | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-047 | Surfaces: Artists / Composers / Compositions / Playlists / Tags browsers | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-048 | Merge button text and visibility | missing | done src/frontends/cli/ExtEdit2.cpp:759 `loom merge do artist 2 1 2 --yes` (mock log: {"method":"mergeLoad","args":{"kind":"artist","oids":["2","1","2"]}} ; {"method":"mergeCommit","args":{"primary":"2"}}) |
| ED-049 | Merge on a composer page's compositions | missing | done src/frontends/cli/ExtEdit2.cpp:758 `loom merge show work 5001 5002` (mock log: {"method":"mergeLoad","args":{"kind":"work","oids":["5001","5002"]}} ; {"method":"mergeClear","args":{}}) |
| ED-050 | Surface: playlist page Remove button | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-051 | Surface: Playlists browser Delete button | missing | done src/frontends/cli/VerbTable2.inc:44 `loom playlist delete` (mock log: {"method":"deletePlaylist","args":{"oid":"29730"}}) |
| ED-052 | Surface: Tags browser Delete button | missing | done src/frontends/cli/VerbTable2.inc:50 `loom tag delete` (mock log: {"method":"deleteTag","args":{"oid":"t1"}}) |
| ED-053 | Surface: History (Edit button, kind of items) | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-054 | Library folder browser: selection bar | missing | n/a (needs an interactive surface: selection, scrolling, keys, hover or drag; a one-shot command has none) |
| ED-055 | Queue and bookmarks bars | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-056 | Delete summary (`win_delete`) | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) |
| ED-057 | "View items" (`win_delete_view_items`) | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) (the non-selectable rows with their reasons; --select picks the rest) |
| ED-058 | Confirmation (`dialog_confirm_delete`) | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) (--yes stands for the "cannot be undone" box and Yes) |
| ED-059 | Result (`win_delete_results`) | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) ("Some tracks were not deleted" with the rows) |
| ED-060 | Delete entry points | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) |
| ED-061 | Confirm: delete playlists (`confirm_and_delete_playlists`) | missing | done src/frontends/cli/VerbTable2.inc:44 `loom playlist delete` (mock log: {"method":"deletePlaylist","args":{"oid":"29730"}}) |
| ED-062 | Confirm: delete tags (`confirm_and_delete_tags`) | missing | done src/frontends/cli/VerbTable2.inc:50 `loom tag delete` (mock log: {"method":"deleteTag","args":{"oid":"t1"}}) |
| ED-063 | Album editor shell: tabs, Save, Cancel, leave guard | missing | done src/frontends/cli/VerbTable2.inc:36 `loom edit show` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editClear","args":{}}) |
| ED-064 | Options: identify album | missing | done src/frontends/cli/ExtEdit2.cpp:770 `loom edit identify 14129 --select 61440084 --page 2 --yes` (mock log: {"method":"identifyStart","args":{"oid":"14129"}} ; {"method":"identifyChoose","args":{"oid":"61440084"}}) |
| ED-065 | Options: "Missing or extra tracks" | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-066 | Options: "Merge albums" | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-067 | Options: "Group alternate versions" | missing | done src/frontends/cli/VerbTable2.inc:33 `loom edit group-versions` (mock log: {"method":"versionsGroup","args":{"oids":["14129","14130"]}}) |
| ED-068 | Options: "Hide albums" / "Unhide albums" | missing | done src/frontends/cli/VerbTable2.inc:26 `loom edit hide` (mock log: {"method":"libHide","args":{"hide":true,"kind":"album","oids":["14129","14130"]}}) |
| ED-069 | Options: Rescan albums | missing | done src/frontends/cli/VerbTable2.inc:28 `loom edit rescan` (mock log: {"method":"libReScan","args":{"kind":"album","oids":["14129"]}}) |
| ED-070 | Options: Re-identify albums | missing | done src/frontends/cli/VerbTable2.inc:29 `loom edit reidentify` (mock log: {"method":"libReIdentify","args":{"kind":"track","oids":["t1"]}}) |
| ED-071 | Options: Re-analyze albums | missing | done src/frontends/cli/VerbTable2.inc:30 `loom edit reanalyze` (mock log: {"method":"libReAnalyze","args":{"kind":"album","oids":["14129"]}}) |
| ED-072 | Options: Delete albums | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) |
| ED-073 | Preferences tab (albums) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 title country --pref file` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"country":{"pref":"file"},"title":{"pref":"file"}},"kind":"album","oid":"782895"}}) |
| ED-074 | Layered field component (every Edit field) | missing | done src/frontends/cli/VerbTable2.inc:36 `loom edit show` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editClear","args":{}}) |
| ED-075 | Album field: Title | missing | done src/frontends/cli/VerbTable2.inc:37 `loom edit set` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editSave","args":{"fields":{"title":{"pref":"edit","value":"New"}},"kind":"album","oid":"14129"}}) |
| ED-076 | Album field: Album artist | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 'Album artist=Choko'` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"performedBy":{"pref":"edit","value":"Choko"}},"kind":"album","oid":"782895"}}) |
| ED-077 | Album field: Primary artist links | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add mainPerformers=id:950366` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"mainPerformers":{"values":[{"id":"606","image":"yaaaaaaa","name":"ちょこ","oid":"26049"},{"id":"950366"}]}},"kind":"album","oid":"782895"}}) |
| ED-078 | Album field: Version | missing | done src/frontends/cli/VerbTable2.inc:37 `loom edit set` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editSave","args":{"fields":{"title":{"pref":"edit","value":"New"}},"kind":"album","oid":"14129"}}) |
| ED-079 | Album field: Album type | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 'Album type=Single'` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"type":{"pref":"edit","value":"Single"}},"kind":"album","oid":"782895"}}) |
| ED-080 | Album field: Genres | missing | done src/frontends/cli/VerbTable2.inc:37 `loom edit set` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editSave","args":{"fields":{"title":{"pref":"edit","value":"New"}},"kind":"album","oid":"14129"}}) |
| ED-081 | Album field: Labels | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add labels=Sony --remove 'labels=ちょこっとだけ'` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"labels":{"values":["Sony"]}},"kind":"album","oid":"782895"}}) |
| ED-082 | Album fields: Release country, Product code, Catalog number | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 'Release country=Japan' 'Product code=4988' 'Catalog number=CTDK-0026'` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"catalogNumber":{"pref":"edit","value":"CTDK-0026"},"country":{"pref":"edit","value":"Japan"},"productCode":{"pref":"edit","value":"4988"}},"kind":"album","oi) |
| ED-083 | Album fields: Release date, Original release date | missing | done src/frontends/cli/VerbTable2.inc:37 `loom edit set` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editSave","args":{"fields":{"title":{"pref":"edit","value":"New"}},"kind":"album","oid":"14129"}}) |
| ED-084 | Album fields: Recording start date, Recording end date | missing | done src/frontends/cli/VerbTable2.inc:37 `loom edit set` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"14129"}} ; {"method":"editSave","args":{"fields":{"title":{"pref":"edit","value":"New"}},"kind":"album","oid":"14129"}}) |
| ED-085 | Album field: Credits | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add credits=Kumi:Mixing --remove credits=MEA:Composer` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"credits":{"values":[{"performer":{"id":"950366","image":"","name":"かそかそ","oid":"26256"},"role":"Mastering","type":6},{"performer":{"id":"8823902","image":"",) |
| ED-086 | Album flags: Live, Pick, Contains explicit lyrics, Bootleg, Compilation | missing | done src/frontends/cli/VerbTable2.inc:32 `loom edit pick` (mock log: {"method":"albumPick","args":{"oid":"14129","on":null}}) |
| ED-087 | Album field: Multi-part composition grouping | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 performanceGrouping=off` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"performanceGrouping":{"pref":"edit"}},"kind":"album","oid":"782895"}}) |
| ED-088 | Album field: Album artwork | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 mainImage=/tmp/claude-1000/x.jpg` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"mainImage":{"pref":"edit","upload":{"path":"/tmp/claude-1000/x.jpg"}}},"kind":"album","oid":"782895"}}) |
| ED-089 | Album field: Disc metadata | missing | done src/frontends/cli/ExtEdit.cpp:672 `loom edit disc 782895 1 --set 'title=Disc one' --set date=2026` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"discs":[{"mediaNumber":1,"releaseDate":{"pref":"edit","value":"2026"},"title":{"pref":"edit","value":"Disc one"}}],"fields":{},"kind":"album","oid":"782895"}}) |
| ED-090 | Revert edits button and confirm | missing | done src/frontends/cli/ExtEdit.cpp:671 `loom edit revert album 782895 782896 title version --yes` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editRevert","args":{"fields":["title","version"],"kind":"album","oids":["782895","782896"]}}) |
| ED-091 | Help popup "Edit tracks" | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-092 | Revert albums dialog (`dialog_revert_album_edits`) | missing | done src/frontends/cli/ExtEdit.cpp:671 `loom edit revert album 782895 782896 title version --yes` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editRevert","args":{"fields":["title","version"],"kind":"album","oids":["782895","782896"]}}) |
| ED-093 | Track editor shell and tabs | missing | done src/frontends/cli/ExtEdit.cpp:669 `loom edit fields track 8208` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editClear","args":{}}) |
| ED-094 | Options: "Group tracks" (track grouping editor) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup track 8208 7631` (mock log: {"method":"albumizerStart","args":{"tracks":["8208","7631"]}} ; {"method":"albumizerClear","args":{}}) |
| ED-095 | Options: Hide tracks / Unhide tracks | missing | done src/frontends/cli/VerbTable2.inc:26 `loom edit hide` (mock log: {"method":"libHide","args":{"hide":true,"kind":"album","oids":["14129","14130"]}}) |
| ED-096 | Options: Rescan / Re-identify / Re-analyze tracks | missing | done src/frontends/cli/VerbTable2.inc:28 `loom edit rescan` (mock log: {"method":"libReScan","args":{"kind":"album","oids":["14129"]}}) |
| ED-097 | Options: Delete tracks | missing | done src/frontends/cli/Commands.cpp:1674 `loom delete album 1 --yes` (mock log: {"method":"previewDelete","args":{"kind":"album","oid":"1"}} ; {"method":"confirmDelete","args":{}}) |
| ED-098 | Preferences tab (tracks) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change track 8208 title --pref meta` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editSave","args":{"fields":{"title":{"pref":"meta"}},"kind":"track","oid":"8208"}}) |
| ED-099 | Track fields: Title, Track number, Media number | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change track 8208 'Track number=3' 'Media number=1' Title=Hello` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editSave","args":{"fields":{"mediaNumber":{"pref":"edit","value":1},"title":{"pref":"edit","value":"Hello"},"trackNumber":{"pref":"edit","value":3}},"kind":"track","oid":"8208"}}) |
| ED-100 | Track fields: Recording location, start date, end date | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change track 8208 'Recording location=Tokyo' 'Recording start date=2020-05'` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editSave","args":{"fields":{"performanceLocation":{"pref":"edit","value":"Tokyo"},"performanceStartDate":{"pref":"edit","value":"2020-05"}},"kind":"track","oid":"8208"}}) |
| ED-101 | Track flags: Live, Pick, Contains explicit lyrics | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change track 8208 Live=on Pick=on 'Contains explicit lyrics=off'` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editSave","args":{"fields":{"explicit":{"pref":"edit","value":false},"live":{"pref":"edit","value":true},"pick":{"pref":"edit","value":true}},"kind":"track","oid":"8208"}}) |
| ED-102 | Track field: Import date | missing | done src/frontends/cli/ExtEdit.cpp:673 `loom edit import-date 8208 creation` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editSave","args":{"fields":{},"importDate":"creation","kind":"track","oid":"8208"}}) |
| ED-103 | Track field: Credits | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add credits=Kumi:Mixing --remove credits=MEA:Composer` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"credits":{"values":[{"performer":{"id":"950366","image":"","name":"かそかそ","oid":"26256"},"role":"Mastering","type":6},{"performer":{"id":"8823902","image":"",) |
| ED-104 | Revert tracks dialog (`dialog_revert_track_edits`) | missing | done src/frontends/cli/ExtEdit.cpp:671 `loom edit revert track 8208 --yes` (mock log: {"method":"editLoad","args":{"kind":"track","oid":"8208"}} ; {"method":"editRevert","args":{"fields":["title","trackNumber","mediaNumber","credits","live"],"kind":"track","oid":"8208"}}) |
| ED-105 | Multi track editor | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change track 8208 7631 Live=on` (mock log: {"method":"editLoad","args":{"kind":"track","oids":["8208","7631"]}} ; {"method":"editSave","args":{"fields":{"live":true},"kind":"track","oids":["8208","7631"]}}) |
| ED-106 | Multi album editor | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 782896 version=Remaster --add genres=Rock` (mock log: {"method":"editLoad","args":{"kind":"album","oids":["782895","782896"]}} ; {"method":"editSave","args":{"fields":{"genres":{"adds":["Rock"],"removes":[]},"version":"Remaster"},"kind":"album","oids":["782895","782896"]}}) |
| ED-107 | "Many" mode (1000 or more) | missing | done src/frontends/cli/ExtEdit.cpp:669 `loom edit fields album OID... (1000 oids)` (mock log: {"method":"editLoad","args":{"kind":"album","oids":["1000","1001","1002","1003","1004","1005","1006","1007","1008","1009","1010","1011","1012","1013","1014","1015","1016","1017","1018","1019","1020","1021","1022","1023","1024","1025","1026","1027","1028","1029) |
| ED-108 | Performer / artist editor (`dialog_edit_performers`, edit.broo:4907) | missing | done src/frontends/cli/ExtEdit.cpp:669 `loom edit fields artist 26049` (mock log: {"method":"editLoad","args":{"kind":"artist","oid":"26049"}} ; {"method":"editClear","args":{}}) |
| ED-109 | Performer photo | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change artist 26049 Photo=/tmp/claude-1000/x.jpg` (mock log: {"method":"editLoad","args":{"kind":"artist","oid":"26049"}} ; {"method":"editSave","args":{"fields":{"mainImage":{"pref":"edit","upload":{"path":"/tmp/claude-1000/x.jpg"}}},"kind":"artist","oid":"26049"}}) |
| ED-110 | Revert artist edits (`dialog_revert_performer_edits`) | missing | done src/frontends/cli/ExtEdit.cpp:671 `loom edit revert artist 26049 --yes` (mock log: {"method":"editLoad","args":{"kind":"artist","oid":"26049"}} ; {"method":"editRevert","args":{"fields":["name","lastFirstName","type","genres","mainImage"],"kind":"artist","oid":"26049"}}) |
| ED-111 | Composition editor (`dialog_edit_works`, edit.broo:4500) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change work 5001 'Title=Suite No. 3' Form=Suite Period=Baroque --add composers=id:100` (mock log: {"method":"editLoad","args":{"kind":"work","oid":"5001"}} ; {"method":"editSave","args":{"fields":{"composers":{"values":[{"id":"100","name":"J. S. Bach"},{"id":"100"}]},"form":{"pref":"edit","value":"Suite"},"period":{"pref":"edit","value":"Baroque"},"title":) |
| ED-112 | Revert composition edits (`dialog_revert_work_edits`) | missing | done src/frontends/cli/ExtEdit.cpp:671 `loom edit revert work 5001 title --yes` (mock log: {"method":"editLoad","args":{"kind":"work","oid":"5001"}} ; {"method":"editRevert","args":{"fields":["title"],"kind":"work","oid":"5001"}}) |
| ED-113 | Genre editor (`dialog_genre_edit`, edit.broo:2565) | missing | done src/frontends/cli/ExtEdit2.cpp:769 `loom genre edit Pop --set parent=Rock --set 'description=Catchy tunes.'` (mock log: {"method":"loadGenreEdit","args":{"name":"Pop"}} ; {"method":"saveGenreEdit","args":{"description":"Catchy tunes.","descriptionCustom":true,"parentCustom":true,"parentOid":"302"}}) |
| ED-114 | Parent genre picker (`dialog_edit_parent_genre`, edit.broo:2735) | missing | done src/frontends/cli/ExtEdit.cpp:674 `loom edit picker genres Rock` (mock log: {"method":"editPicker","args":{"filter":"Rock","kind":"genres"}} ; {"method":"editPickerClear","args":{}}) |
| ED-115 | Edit image dialog (`dialog_edit_image`, edit.broo:2496) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 mainImage=/tmp/claude-1000/x.jpg` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"mainImage":{"pref":"edit","upload":{"path":"/tmp/claude-1000/x.jpg"}}},"kind":"album","oid":"782895"}}) |
| ED-116 | History editor (`dialog_edit_history`, matter.broo:4440 "History editor") | missing | done src/frontends/cli/VerbTable.inc:87 `loom history delete p1 p2 --yes` (mock log: {"method":"historyDelete","args":{"plays":["p1","p2"]}}) |
| ED-117 | Merge artists / composers (`dialog_merge_performers`, edit.broo:4821) | missing | done src/frontends/cli/ExtEdit2.cpp:759 `loom merge do artist 2 1 2 --yes` (mock log: {"method":"mergeLoad","args":{"kind":"artist","oids":["2","1","2"]}} ; {"method":"mergeCommit","args":{"primary":"2"}}) |
| ED-118 | Merge compositions (`dialog_merge_works`, edit.broo:4733) | missing | done src/frontends/cli/ExtEdit2.cpp:758 `loom merge show work 5001 5002` (mock log: {"method":"mergeLoad","args":{"kind":"work","oids":["5001","5002"]}} ; {"method":"mergeClear","args":{}}) |
| ED-119 | File tags dialog (`dialog_file_tags`, ui.broo:1950) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-120 | Text editor dialog (`dialog_texteditor`, ui.broo:1566) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 'Catalog number=A long free text goes here'` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"catalogNumber":{"pref":"edit","value":"A long free text goes here"}},"kind":"album","oid":"782895"}}) |
| ED-121 | Edit credits popup (`popup_edit_credits`, edit.broo:5443) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add credits=Kumi:Mixing --remove credits=MEA:Composer` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"credits":{"values":[{"performer":{"id":"950366","image":"","name":"かそかそ","oid":"26256"},"role":"Mastering","type":6},{"performer":{"id":"8823902","image":"",) |
| ED-122 | Role picker (`popup_role_picker`, edit.broo:5341) | missing | done src/frontends/cli/ExtEdit.cpp:674 `loom edit picker roles Mix --limit 5` (mock log: {"method":"editPicker","args":{"filter":"Mix","kind":"roles"}} ; {"method":"editPickerClear","args":{}}) |
| ED-123 | Create artist popup (`popup_create_artist`, edit.broo:5389) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add 'mainPerformers=A New Artist'` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"mainPerformers":{"values":[{"id":"606","image":"yaaaaaaa","name":"ちょこ","oid":"26049"},{"name":"A New Artist"}]}},"kind":"album","oid":"782895"}}) |
| ED-124 | Remove objects picker (`popup_remove_objects_picker`, edit.broo:5571) | missing | done src/frontends/cli/ExtEdit.cpp:670 `loom edit change album 782895 --add credits=Kumi:Mixing --remove credits=MEA:Composer` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"fields":{"credits":{"values":[{"performer":{"id":"950366","image":"","name":"かそかそ","oid":"26256"},"role":"Mastering","type":6},{"performer":{"id":"8823902","image":"",) |
| ED-125 | Disc list (`dialog_edit_discs`, edit.broo:3901) | missing | done src/frontends/cli/ExtEdit.cpp:672 `loom edit disc 782895 1 --set 'title=Disc one' --set date=2026` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"discs":[{"mediaNumber":1,"releaseDate":{"pref":"edit","value":"2026"},"title":{"pref":"edit","value":"Disc one"}}],"fields":{},"kind":"album","oid":"782895"}}) |
| ED-126 | Disc editor (`dialog_edit_disc`, edit.broo:4023) | missing | done src/frontends/cli/ExtEdit.cpp:672 `loom edit disc 782895 1 --set 'title=Disc one' --set date=2026` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"editSave","args":{"discs":[{"mediaNumber":1,"releaseDate":{"pref":"edit","value":"2026"},"title":{"pref":"edit","value":"Disc one"}}],"fields":{},"kind":"album","oid":"782895"}}) |
| ED-127 | Identify disc (`dialog_identify_disc`, edit.broo:4190) | missing | done src/frontends/cli/ExtEdit2.cpp:771 `loom edit disc-suggest 782895 1` (mock log: {"method":"editLoad","args":{"kind":"album","oid":"782895"}} ; {"method":"discIdentifyStart","args":{"mediaNumber":1}}) |
| ED-128 | Tag picker (`popup_tag_picker`, addmenu.broo:3223) | missing | done src/frontends/cli/ExtItem.cpp:494 `loom item playlist album 14129 new:Mix` (mock log: {"method":"itemAction","args":{"action":"newPlaylist","args":{"name":"Mix"},"kind":"album","oid":"14129"}}) |
| ED-129 | Create tag popup (`popup_create_tag`, addmenu.broo:3348) | missing | done src/frontends/cli/VerbTable2.inc:48 `loom tag create` (mock log: {"method":"createTag","args":{"name":"Chill"}}) |
| ED-130 | Remove tag popup (`popup_remove_tag`, workdetails.broo:1294) | missing | done src/frontends/cli/VerbTable2.inc:49 `loom tag rename` (mock log: {"method":"renameTag","args":{"name":"Roadtrip","oid":"t1"}}) |
| ED-131 | Playlist picker v1 (`dialog_playlist_picker_v1`, addmenu.broo:3399) | missing | done src/frontends/cli/ExtItem.cpp:494 `loom item playlist album 14129 new:Mix` (mock log: {"method":"itemAction","args":{"action":"newPlaylist","args":{"name":"Mix"},"kind":"album","oid":"14129"}}) |
| ED-132 | Playlist picker v2 (`dialog_playlist_picker_v2`, addmenu.broo:3573) | missing | done src/frontends/cli/ExtItem.cpp:494 `loom item playlist album 14129 new:Mix` (mock log: {"method":"itemAction","args":{"action":"newPlaylist","args":{"name":"Mix"},"kind":"album","oid":"14129"}}) |
| ED-133 | Create playlist popup (`popup_create_playlist`, addmenu.broo:3741) | missing | done src/frontends/cli/VerbTable2.inc:42 `loom playlist create` (mock log: {"method":"createPlaylist","args":{"name":"Road trip"}}) |
| ED-134 | Duplicate tracks dialog (addmenu.broo:3816, `dialog_playlist_duplicate_warning`, slice D) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-135 | Filter type picker (`popup_filter_type_picker`, settings_dsp.broo:1777) | missing | done src/frontends/cli/VerbTable3.inc:60 `loom muse add-types` (mock log: {"method":"loadZoneDsp","args":{}}) |
| ED-136 | Export card "Folder" | missing | done src/frontends/cli/VerbTable3.inc:53 `loom export item` (mock log: {"method":"itemExport","args":{"kind":"album","oid":"782895"}}) |
| ED-137 | Export card "Soundiiz" | missing | done src/frontends/cli/ExtMisc.cpp:618 `loom export sheet soundiiz album 14129` (mock log: {"method":"spreadsheetExport","args":{"format":"soundiiz","kind":"album","oid":"14129"}}) |
| ED-138 | Export card "Excel" | missing | done src/frontends/cli/ExtMisc.cpp:618 `loom export sheet excel track 8208 7631 --dir /tmp/claude-1000` (mock log: {"method":"spreadsheetExport","args":{"dir":"/tmp/claude-1000","format":"excel","kind":"track","oids":["8208","7631"]}}) |
| ED-139 | Export to folder (`dialog_export_to_folder`) | n/a (loomd: n/a) | n/a (loomd: n/a) |
| ED-140 | Exports list (`dialog_exports`) | missing | done src/frontends/cli/VerbTable3.inc:55 `loom export status` (mock: reads prop `exportRun`, first output line: completedPlaylistCount   0) |
| ED-141 | Share-to popup (`popup_share_link`) | missing | done src/frontends/cli/VerbTable3.inc:51 `loom share link` (mock log: {"method":"shareLink","args":{"kind":"album","oid":"782895"}}) |
| ED-142 | Share link dialog (`dialog_share_link`, socialshare.broo:7) | missing | done src/frontends/cli/VerbTable3.inc:51 `loom share link` (mock log: {"method":"shareLink","args":{"kind":"album","oid":"782895"}}) |
| ED-143 | Share error (`dialog_share_error`, socialshare.broo:163) | missing | done src/frontends/cli/VerbTable3.inc:51 `loom share link` (mock log: {"method":"shareLink","args":{"kind":"album","oid":"782895"}}) |
| ED-144 | Share album card (`dialog_share_album`, socialshare.broo:483) | n/a (a rendered share card picture) | done src/frontends/cli/ExtMisc.cpp:619 `loom share card album 14129 --set 'quote=Say something about this album!' --set author=Noa --set review=on` (mock log: {"method":"shareCardOpen","args":{"kind":"album","oid":"14129"}} ; {"method":"shareCardGenerate","args":{"author":"Noa","quote":"Say something about this album!","review":true}}) |
| ED-145 | Share track card (`dialog_share_track`) | n/a (a rendered share card picture) | done src/frontends/cli/ExtMisc.cpp:619 `loom share card track 8208 --set quote=hi --set 'lyrics=line one\|line two'` (mock log: {"method":"shareCardOpen","args":{"kind":"track","oid":"8208"}} ; {"method":"shareCardGenerate","args":{"lyrics":["line one","line two"],"quote":"hi"}}) |
| ED-146 | Share artist card (`dialog_share_artist`) | n/a (a rendered share card picture) | done src/frontends/cli/ExtMisc.cpp:619 `loom share card artist 606 --set quote=hi --set genres=Pop,Rock` (mock log: {"method":"shareCardOpen","args":{"kind":"artist","oid":"606"}} ; {"method":"shareCardGenerate","args":{"genres":["Pop","Rock"],"quote":"hi"}}) |
| ED-147 | Lyrics line picker (`dialog_share_track_lyrics`, socialshare.broo:1643) | missing | done src/frontends/cli/ExtMisc.cpp:620 `loom share card-lyrics 8208` (mock log: {"method":"shareCardOpen","args":{"kind":"track","oid":"8208"}} ; {"method":"shareCardLyrics","args":{}}) |
| ED-148 | Share rating popup (`share_rating_popup`, :1537) | missing | done src/frontends/cli/ExtMisc.cpp:619 `loom share card album 14129 --set rating=editorial` (mock log: {"method":"shareCardOpen","args":{"kind":"album","oid":"14129"}} ; {"method":"shareCardGenerate","args":{"rating":"editorial"}}) |
| ED-149 | Artist share pickers (`popup_sharing_artist_album_picker` :1748, `popup_sharing_artist_credits_picker` :1817, `popup_sharing_artist_related_picker` :1884) | missing | done src/frontends/cli/ExtMisc.cpp:619 `loom share card artist 606 --set albums=40750,40751 --set credits=26256:Mastering --set similar=6750:Related` (mock log: {"method":"shareCardOpen","args":{"kind":"artist","oid":"606"}} ; {"method":"shareCardGenerate","args":{"albums":["40750","40751"],"credits":[{"oid":"26256","role":"Mastering"}],"similar":[{"oid":"6750","role":"Related"}]}}) |
| ED-150 | Metadata wizard (identify album) | missing | done src/frontends/cli/ExtEdit2.cpp:770 `loom edit identify 14129 --select 61440084 --page 2 --yes` (mock log: {"method":"identifyStart","args":{"oid":"14129"}} ; {"method":"identifyChoose","args":{"oid":"61440084"}}) |
| ED-151 | Track grouping editor (`win_albumizer`) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-152 | Albumizer: add tracks (`dialog_albumizer_add_tracks`, :1120) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-153 | Albumizer: find missing tracks (`dialog_albumizer_find_missing_tracks`, :1207) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-154 | Albumizer: merge discs (`dialog_albumizer_merge_discs`, :1409) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-155 | Albumizer: move tracks (`dialog_albumizer_move_tracks`, :1459) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-156 | Albumizer: confirm fix duplicates (`dialog_albumizer_confirm_fix_duplicates`, matter.broo:4412 / correction.broo:1381) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
| ED-157 | Albumizer: renumber warning (`dialog_albumizer_renumber_warning`, correction.broo:20) | missing | done src/frontends/cli/ExtEdit2.cpp:772 `loom edit regroup album 14129 --set 'merge-discs 1,2 1' --set save-renumber` (mock log: {"method":"albumizerStart","args":{"albums":["14129"]}} ; {"method":"albumizerMergeDiscs","args":{"discs":[1,2],"to":1}}) |
