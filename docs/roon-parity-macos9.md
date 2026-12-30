# Loom Legacy: Roon parity

Every row of `roon-parity.md` and where it lives in `macos9-ui.md`. Status: `planned`; `done <file:line>` when it was seen
working in QEMU against a real Core; `different <file> (<how>)` when Mac OS 9 has its own way; `not exercised <file:line>` when the code is there but the test build refuses the call or the test server has nothing to try it with
(sign-ins, restores, deletions, Core settings); `n/a (<why>)`; `excluded` (Roon account and identity, as in
`roon-parity.md`). Loom's own extras are at the end.

## Shell: window, navigation, top bar, sidebar, alerts, connection, onboarding, keyboard

| ID | Feature | Where | Status |
|---|---|---|---|
| SH-01 | Window layout: sidebar + top bar + page + footer; sidebar shown permanently on large screens unless the setting always_show_sidebar is hide | Browser window | done Browser.cpp:260 (source list, header, page and status line; the phone mini player does not apply) |
| SH-02 | Full screen toggle: F11 / Ctrl+Enter, sidebar "Enter full screen" / "Exit full screen", choosebroker "Toggle fullscreen mode" | none | n/a (Mac OS 9 has no full screen for applications; the zoom box) |
| SH-03 | Resolution warning when the window is smaller than the minimum | none | n/a (windows open no larger than the screen) |
| SH-04 | Burn-in banner and analytics debug overlay | none | n/a (dev/test) |
| SH-05 | Share link opens the shared page at startup | Browser window | not exercised App.cpp |
| SH-06 | Back / forward history with Ctrl+Left / Ctrl+Right | Browser: Back and Forward, saved windows | done App.cpp:762 (Back/Forward on Cmd-[ / Cmd-] (Cmd-arrows are previous/next here)) |
| SH-07 | Page restore from a saved bookmark | Browser: Back and Forward, saved windows | not exercised Bookmarks.cpp:176 |
| SH-08 | Loading / failed saved page | Browser: Back and Forward, saved windows | not exercised Bookmarks.cpp:176 ("Looking for…" on the status line, then the page or "Error loading saved page") |
| SH-09 | Navigation stack survives restarts (per Core) | Browser: Back and Forward, saved windows | done Browser.cpp:416 |
| SH-10 | Dialog / popup stack | Movable modal dialogs, one above another | done App.cpp:531 (movable modal dialog stack, native popup menus) |
| SH-11 | Generic confirmation window | Browser: Back and Forward, saved windows | done Dialog.cpp:24 (StandardAlert-style ask()) |
| SH-12 | Busy spinner window | Browser: Back and Forward, saved windows | different Pages.cpp (No animation: status texts replace Roon's spinner window.) |
| SH-13 | Type-to-jump on browser pages | Menu bar keys, type to select | done Table.cpp:550 |
| SH-14 | Scroll keys on lists, grids and page grids | Tables, grids and pages: arrows, Page Up, Page Down, Home, End | done Scroller.cpp:163 (Home/End/Page Up/Page Down; arrows in Table.cpp:413) |
| SH-15 | TAB / ANDROIDMENU: show or hide the sidebar | Menu bar keys, type to select | done App.cpp:752 (View > Hide/Show Source List (menu only; Tab moves focus)) |
| SH-16 | Ctrl+B: add bookmark | Menu bar keys, type to select | done App.cpp:762 (Add Bookmark, Cmd-D) |
| SH-17 | Ctrl+F / BROWSERSEARCH / ANDROIDSEARCH: open search | Menu bar keys, type to select | done App.cpp:729 (Edit > Find, Cmd-F, goes to the search field) |
| SH-18 | Ctrl+E: queue page toggle | Menu bar keys, type to select | done App.cpp:868 (Window > Queue, Cmd-4 (shows the window, no toggle)) |
| SH-19 | Ctrl+S: now playing page toggle | Menu bar keys, type to select | done App.cpp:867 (Cmd-L and Cmd-3) |
| SH-20 | Ctrl+/: DSP page toggle and DSP settings of the first endpoint | Menu bar keys, type to select | done App.cpp:870 (MUSE Cmd-6; device settings via Zone > Device Setup… (:749, menu only)) |
| SH-21 | Ctrl+Y: History | Menu bar keys, type to select | done App.cpp:756 (History in the Go menu (menu only)) |
| SH-22 | Ctrl+, : Settings | Menu bar keys, type to select | done App.cpp:736 (Preferences, Cmd-;) |
| SH-23 | Ctrl+I: edit the thing on the page | Menu bar keys, type to select | done App.cpp:702 (Item menu navigation and actions are there.) |
| SH-24 | Transport keys: SPACE / MEDIAPLAYPAUSE play-pause, MEDIAPLAY, MEDIAPAUSE, ^J / MEDIAPREVIOUSTRACK / MEDIAREVERSE previous, ^K / MEDIANEXTTRACK / ME... | Menu bar keys, type to select | done App.cpp:788 (Space, Cmd-arrows, Cmd-. for stop; media keys n/a) |
| SH-25 | Hardware media keys and system volume keys | none | n/a (Mac OS 9 has no media keys an application can take) |
| SH-26 | Ctrl+Up / Ctrl+Down volume, Ctrl+M mute (+ volume feedback panel) | Menu bar keys, type to select | done App.cpp:131 (Volume steps respect soft and hard limits.) |
| SH-27 | Escape | Menu bar keys, type to select | done Dialog.cpp:132 (Escape cancels dialogs (also Cmd-.)) |
| SH-28 | Back/forward keys (see SH-06) and mouse / gesture buttons | Menu bar keys, type to select | n/a (edge-swipe / hover arrows; OS 9 has Back and Forward buttons in the header (Browser.cpp:145)) |
| SH-29 | Sidebar keys 1 to 9, 0, - and ? | Menu bar keys, type to select | different App.cpp (Command-digit is for windows; sources are in the Go menu and source list.) |
| SH-30 | Keyboard shortcuts help | Menu bar keys, type to select | done App.cpp:292 (Keyboard Shortcuts dialog) |
| SH-31 | Page filter key / and Focus key (listed in tooltips) | Menu bar keys, type to select | done App.cpp:730 (Filter This Page Shift-Cmd-F, Focus Cmd-J (:678)) |
| SH-103 | Tooltips with key hints | Menu bar keys, type to select | done Window.cpp:13 (Balloon Help replaces tooltips, shown while Help > Show Balloons is on (Window.cpp:29); key equivalents show in the menus) |
| SH-32 | Top bar title: click scrolls the page to the top | Browser header | different Scroller.cpp (Home key replaces header click to top.) |
| SH-33 | Search icon and search popup with autocomplete | Browser header | different Browser.cpp (Suggestions only on the Search page.) |
| SH-34 | Back button | Browser header | done Browser.cpp:222 (Back button, enabled by history (:276)) |
| SH-35 | Forward button | Browser header | done Browser.cpp:223 (Forward button (:277)) |
| SH-36 | Refresh button | Browser header | done App.cpp:753 (View > Refresh, Cmd-R) |
| SH-37 | Menu (hamburger) button | Browser header | done App.cpp:752 (View > Hide/Show Source List; the small-screen red dot does not apply) |
| SH-38 | Share button on album and artist pages | Browser header | not exercised App.cpp:699 (File > Share… shares the current item.) |
| SH-39 | Background work state icon (spinner, paused, alert, completed) | Browser header | different App.cpp (Menus instead of state badges: Window menu shows "Activity (n)"; the Activity window lists progress.) |
| SH-40 | Notifications bell (Core messages) | Browser header | different App.cpp (Window menu item "Messages (New)" instead of a badge.) |
| SH-41 | Bookmarks button and menu | Browser header | done App.cpp:763 (Go > Add Bookmark… and Bookmarks submenu (Bookmarks.cpp:148) with Edit Bookmarks…) |
| SH-42 | Add bookmark dialog | Browser header | done Bookmarks.cpp:148 (name prompt; an empty name disables the button instead of an inline error) |
| SH-43 | Manage bookmarks dialog | Browser header | not exercised Bookmarks.cpp:154 (list with multi-selection (instead of check boxes), drag reorder, Rename…, Delete, empty text) |
| SH-44 | Rename bookmark dialog | Browser header | not exercised Bookmarks.cpp:127 (Rename Bookmark prompt) |
| SH-45 | Bookmark storage: shared with the Core | Browser header | not exercised Bookmarks.cpp:37 (bookmarkAddPage on the Core; rename/delete/move too) |
| SH-46 | Profile button and profile popup | Browser header | done App.cpp:706 (Profile switching is in the File menu's Profile submenu.) |
| SH-47 | "Manage profiles" link in the profile popup | Browser header | done App.cpp:683 (File > Profile > Manage Profiles….) |
| SH-48 | Account nag in the top bar | none | excluded |
| SH-49 | Sidebar header (logo) and "Back to app" | Source list | n/a (Roon logo header and "Back to app" (branding / launched-from-app); not on OS 9) |
| SH-50 | Browse section: Home, Genres, streaming services, Live Radio, Listen Later, Tags, History | Source list | done Browser.cpp:628 (Home, Genres, services, Live Radio, Listen Later, Tags, History) |
| SH-51 | My Library section | Source list | done Browser.cpp:636 (My Library section Albums to Folders) |
| SH-52 | Playlists in the sidebar: header link, list, sort menu, "New playlist..." | Source list | done Browser.cpp:676 |
| SH-53 | Sidebar bottom bar: background work, bookmarks, notifications, settings, profile, "..." menu | Source list | different App.cpp (Menus and windows instead of the sidebar bottom bar.) |
| SH-54 | Sidebar "More" menu | Source list | done Browser.cpp:88 (full screen is the zoom box, as macos9-ui.md says) |
| SH-55 | "New playlist" menu | Source list | done App.cpp:685 (Import is in the File menu.) |
| SH-56 | Support dialog | none | excluded (Roon identity: marketing / legal) |
| SH-57 | Sidebar dev rows | none | n/a (dev/test) |
| SH-58 | Sidebar auto-hide and Escape | Source list | n/a (overlay sidebar of small screens; the source list is part of the window) |
| SH-59 | Playback and device alerts | Activity window, status line, alerts | not exercised App.cpp:138 (alert toasts go to the status line (and are repeated when the user comes back)) |
| SH-60 | Notification bar | none | n/a (Roon 2.75 never shows it) |
| SH-61 | "Undo play" toast | Activity window, status line, alerts | done App.cpp:714 (play feedback on the status line, Edit > Undo) |
| SH-62 | Added-to toasts: library, listen later, tag, playlist(s), folder, no tracks, improver, parametric EQ | Activity window, status line, alerts | different App.cpp (Added-to confirmations show in the status line, as the spec says.) |
| SH-63 | Streaming playlist sync and service limit toasts | Activity window, status line, alerts | not exercised App.cpp:138 |
| SH-64 | Alert bar | Activity window, status line, alerts | not exercised Info.cpp:293 (Activity window shows it.) |
| SH-65 | Alert bar: service login and subscription errors | Activity window, status line, alerts | not exercised Info.cpp:293 (Alert action buttons are in the Activity window.) |
| SH-66 | Background work dialog | Activity window, status line, alerts | done Info.cpp:256 (Backup nag with Change Schedule and Remind Me Later.) |
| SH-67 | Stale background work dialog | Activity window, status line, alerts | not exercised Info.cpp:293 (Activity window shows it.) |
| SH-68 | Background work info popup | Activity window, status line, alerts | done Info.cpp:256 (the explanation is shown inline under each row) |
| SH-69 | Notifications popup | Activity window, status line, alerts | not exercised Info.cpp:293 (Messages window: New tag, body, action button, Dismiss) |
| SH-70 | Message hero | Activity window, status line, alerts | not exercised App.cpp:512 (hero message as an alert, marked seen, action and Close) |
| SH-71 | Choose a Roon Server | Connect dialog, browser page while connecting | done Library.cpp:817 (Choose Server dialog shows status, version, system, address.) |
| SH-72 | Need help finding your Roon Server | Connect dialog, browser page while connecting | done Library.cpp:836 (Enter Address with validation, Look Again and Help.) |
| SH-73 | Starting the local server | none | n/a (Loom never starts a server) |
| SH-74 | Waiting for the local server | Connect dialog, browser page while connecting | not exercised Browser.cpp:1057 (strip "Waiting for your Roon Server" with Choose a Roon Server… (own body text)) |
| SH-75 | Waiting for a remote server | Connect dialog, browser page while connecting | done Browser.cpp:1057 (update/legacy/upgrade/incompatible form with Core, Update Now/Relaunch, Retry Now, Choose a Server) |
| SH-76 | Connection lost overlay | Connect dialog, browser page while connecting | done Browser.cpp:1057 (strip under the header, "Uh oh" after 30 s, Choose a Roon Server…) |
| SH-77 | Library loading, database update and load failures | Connect dialog, browser page while connecting | not exercised Browser.cpp:1065 (database update/optimizing/load-failed/incompatible page with the backend's title and lines) |
| SH-78 | Corrupt database | Connect dialog, browser page while connecting | not exercised Browser.cpp:1074 (corrupt-database page with Backups…) |
| SH-79 | Database storage unavailable | Connect dialog, browser page while connecting | not exercised Browser.cpp:1065 (storage-unavailable page from the backend title and lines) |
| SH-80 | Folder setup wizard | First launch dialogs | not exercised Library.cpp:997 (Onboarding folders step has Watch for music and Storage….) |
| SH-81 | Audio device setup wizard | First launch dialogs | different Library.cpp (Devices step opens Preferences in a window via Audio….) |
| SH-82 | New-onboarding test dialog | none | n/a (dev/test) |
| SH-83 | iOS lock screen warning | none | n/a (iOS only) |
| SH-84 | Drop files or folders on the window | Import dialog (drop on a window or the icon) | done Drag.cpp:45 (Files dropped on a window are imported.) |
| SH-85 | Duplicate files found | Import dialog (drop on a window or the icon) | not exercised Transfer.cpp:164 (Duplicates list is there.) |
| SH-86 | Import location picker | Import dialog (drop on a window or the icon) | not exercised Transfer.cpp:113 (Import dialog shows location, free space, offline reason and Storage….) |
| SH-87 | Systray / taskbar labels | none | n/a (Mac OS 9 has no tray) |
| SH-88 | Other host labels | Apple menu, menu bar | not exercised Devices.cpp:350 ("This Mac" for the local host) |
| SH-89 | App menu entries "About" and "Help" (init.broo:338-348) | Apple menu, menu bar | done App.cpp:641 (About in the Apple menu; Roon's Help link excluded) |
| SH-90 | Album documents picker | Apple menu, menu bar | not exercised AlbumParts.cpp:197 (album documents menu (used at Pages.cpp:614) opens each in the browser) |
| SH-91 | Matter menu shells | none | n/a (system menus) |
| SH-92 | Connection and startup help links | none | excluded (Roon identity: marketing / legal) |
| SH-93 | Sidebar and support links | none | excluded (Roon identity: marketing / legal) |
| SH-94 | Alerts and messages | Balloon Help | not exercised App.cpp:512 (hero and message actions open actionUrl (Info.cpp:233)) |
| SH-95 | Storage and library help | none | excluded (Roon identity: marketing / legal) |
| SH-96 | Audio, DSP and zone help | none | excluded (Roon identity: marketing / legal) |
| SH-97 | Settings: mobile, about, legal, changelog | none | excluded (Roon identity: marketing / legal) |
| SH-98 | Metadata and art help | none | excluded (Roon identity: marketing / legal) |
| SH-99 | Account, trial and billing links | none | excluded |
| SH-100 | Roon account login, sign-up, nucleus activation, terms, license, membership | none | not exercised Library.cpp (login and license steps in the setup dialog; logout in Preferences > Setup) |
| SH-101 | Streaming and scrobbling service sign-in | none | not exercised Library.cpp (service sign-in form, also from the wizard (:909)) |
| SH-102 | Dev and test windows | none | n/a (dev/test) |

## Home, Discover, Listen Later, History

| ID | Feature | Where | Status |
|---|---|---|---|
| HM-01 | Greeting | Home page | done Pages.cpp:2037 (greeting heads the library block) |
| HM-02 | Library count tiles | Home page | done Pages.cpp:2037 |
| HM-03 | Discover tile | Home page | done Pages.cpp:2052 (Discover button on Home opens the Discover page.) |
| HM-04 | Recent activity card and Played / Added tabs | Home page | done Pages.cpp:2061 (Played/Added buttons, remembered; block shown while either list has items) |
| HM-05 | Recent activity item kinds and actions | Home page | done Pages.cpp:2081 (Recent items open by kind; a track cover opens its album with the track selected.) |
| HM-06 | Recent activity MORE (view all) | Home page | done Page.cpp:391 ("Show all N" expands the block in place) |
| HM-07 | Listen Later card on Home | Home page | done Pages.cpp:2098 (pending items, empty text and "You're all caught up" (own wording)) |
| HM-08 | Listen Later card: view all | Home page | not exercised Pages.cpp:2096 (Show all shows the whole shelf.) |
| HM-09 | Daily Picks hero | Home page | not exercised Pages.cpp:2102 (the box is a titled cover row with its date) |
| HM-10 | Daily Picks box templates and reason lines | Home page | not exercised Pages.cpp:2108 (reason or release line in the title; performers or albums covers) |
| HM-11 | Daily Picks paging | Home page | not exercised Pages.cpp:2102 (all boxes are stacked on the page instead of paged) |
| HM-12 | Daily Picks view all | Home page | done Page.cpp:391 |
| HM-13 | Daily Picks day rollover | Home page | not exercised Pages.cpp:2102 (Handled by the in-process backend.) |
| HM-14 | Daily Picks debug lines | none | n/a (dev/test) |
| HM-15 | New releases for you card | Home page | done Pages.cpp:2111 |
| HM-16 | New releases sort dropdown | Home page | done Pages.cpp:2111 (Sort by Relevance / Sort by Newest, remembered) |
| HM-17 | New releases empty text | Home page | not exercised Pages.cpp:2125 (Both empty texts are there.) |
| HM-18 | New releases MORE | Home page | done Pages.cpp:2123 ("Show all N") |
| HM-19 | Your Daily Mixes | Home page | done Pages.cpp:2137 (Your Daily Mixes) |
| HM-20 | Daily mix tile: play and menu | Home page | done Pages.cpp:2138 (opens the mix page; play actions and Save daily mix come from the contextual item menu) |
| HM-21 | Playlists by Roon | Home page | done Pages.cpp:2127 (Playlists by Roon, with Show all) |
| HM-22 | Recent listening card | Home page | done Pages.cpp:2156 |
| HM-23 | Calendar day / week click: listening details | Home page | done Pages.cpp:2150 |
| HM-24 | What you've been listening to: period dropdown | Home page | done Pages.cpp:2176 (period popup, stored on the Core) |
| HM-25 | Genres donut and legend | Home page | different Pages.cpp (Genre list with hours instead of a donut graph.) |
| HM-26 | Genre legend entries are links | Home page | done Pages.cpp:2187 (Genres have Open links.) |
| HM-27 | Your top artists card | Home page | different Pages.cpp (Time as text instead of a bar.) |
| HM-28 | Your top releases card | Home page | done Pages.cpp:2188 |
| HM-29 | MORE on the three stats cards | Home page | done Pages.cpp:2191 (View-all links are there.) |
| HM-30 | Radio card: Recent / Local | Home page | done Pages.cpp:2206 (Recent/Local choice; clicking opens the station.) |
| HM-31 | Qobuz Playlists shelf | Home page | not exercised Pages.cpp (Qobuz Playlists shelf while signed in) |
| HM-32 | TIDAL Playlists shelf | Home page | done Pages.cpp:2053 (TIDAL Playlists shelf) |
| HM-33 | Your recent artists | Home page | done Pages.cpp:2208 (Your recent artists with Show all) |
| HM-34 | Genres for you | Home page | done Pages.cpp:2209 (Genres for you grid) |
| HM-35 | Recommended artists | Home page | done Pages.cpp:1773 (Recommended artists) |
| HM-36 | Featured covered performer | Home page | not exercised Pages.cpp:2223 (Featured has Play Tracks.) |
| HM-37 | Featured collaboration | Home page | not exercised Pages.cpp:2223 (View All Tracks… is there.) |
| HM-38 | Dismiss from this list | Home page | not exercised Pages.cpp:94 |
| HM-39 | Home empty states | Home page | not exercised Pages.cpp:2085 (Dismiss hint and action exist on Home releases.) |
| HM-40 | "Needs an update" banner | none | n/a (Roon 2.75 never shows it) |
| HM-41 | Select Home cells | Home page | done Page.cpp:191 (Shift/Cmd-click selects cells; contextual menu acts on the selection) |
| HM-42 | Home reload triggers and scroll restore | Home page | done Browser.cpp:381 (scroll offset kept in history; Home follows the Core's republished data) |
| HM-43 | Home MORE page | Home page | done Page.cpp:378 (the whole shelf expands in place with the same menus) |
| HM-44 | Service sign-up promos on an empty Home | none | excluded |
| HM-45 | Listening details dialog | Listening details dialog | different Extras.cpp (Popup list with times instead of tabs and bars.) |
| HM-46 | Top genres dialog | Listening details dialog | different Extras.cpp (List without photos.) |
| HM-47 | Top artists dialog | Listening details dialog | different Extras.cpp (List without photos or bars.) |
| HM-48 | Top releases dialog | Listening details dialog | done Extras.cpp:253 |
| HM-49 | Discover page and data | Discover page | done Pages.cpp:555 (Discover boxes from the Core, loading/failed texts) |
| HM-50 | Box kinds and their captions | Discover page | done Pages.cpp:562 (All box kinds and captions are shown.) |
| HM-51 | Discover box actions | Discover page | done Pages.cpp:463 |
| HM-52 | "Unavailable" boxes | none | n/a (Roon 2.75 never shows it) |
| HM-53 | Discover empty state and Add Music | Discover page | not exercised Pages.cpp:2283 (Empty Discover offers Add Music….) |
| HM-54 | Discover reload (^R) | Discover page | done Browser.cpp:1290 (Reload button and View > Refresh (Cmd-R)) |
| HM-55 | Version-incompatible banner | none | n/a (Roon 2.75 never shows it) |
| HM-56 | Discover view-all grid | none | n/a (design sample, no caller) |
| HM-57 | Explore genre view-all | Discover page, more | not exercised Pages.cpp:1255 |
| HM-58 | Listen Later page header and counts | Listen Later page | done Browser.cpp:147 (Item count in the status line.) |
| HM-59 | Listen Later empty states | Listen Later page | done Browser.cpp:149 (Empty and all-caught-up texts are there.) |
| HM-60 | Listen Later row | Listen Later page | different Browser.cpp (List columns and menus instead of tiles.) |
| HM-61 | Page menu: Mark all as unplayed | Listen Later page | not exercised PageBar.cpp:344 (Mark All as Unplayed) |
| HM-62 | Page menu: Clear all played | Listen Later page | not exercised PageBar.cpp:345 (Clear All Played) |
| HM-63 | Page menu test entries | none | n/a (dev/test) |
| HM-64 | Played section marker and jumps | Listen Later page | not exercised PageBar.cpp:347 (Jump to Played and Back; played rows are dimmed.) |
| HM-65 | Filter box | Listen Later page | done Browser.cpp:764 (filter field (Shift-Cmd-F)) |
| HM-66 | Listen Later preferences dialog | Listen Later page | done Preferences.cpp:178 (duration and percentage thresholds as choices) |
| HM-67 | Settings rows for Listen Later | Listen Later page | done Preferences.cpp:171 (Show on Home plus the thresholds) |
| HM-68 | Select items and bulk actions | Listen Later page | not exercised ItemMenu.cpp:267 (multi-selection with item menu (context listenLater)) |
| HM-69 | Add to Listen Later (from items) | Listen Later page | not exercised ItemMenu.cpp:285 (Add and remove work; confirmation in the status line, page via Go menu.) |
| HM-70 | History page title and count | History table | done Browser.cpp:136 (History page, "N plays" in the status line) |
| HM-71 | History columns | History table | done Browser.cpp:136 |
| HM-72 | Relative play times | History table | done Dates.cpp:41 (Played column in relative words (Dates.cpp agoText)) |
| HM-73 | History row click | History table | done Browser.cpp:142 (double-click plays; the album is reached from the menu) |
| HM-74 | History row ⋯ menu | History table | done Browser.cpp:142 (contextual menu with context history) |
| HM-75 | History filter | History table | done Browser.cpp:282 (filter field) |
| HM-76 | History select, select all, select none | History table | done PageBar.cpp:356 (table selection (Cmd-A / Shift-Cmd-A), Edit… button and item menu) |
| HM-77 | History editor dialog | History table | done Editors.cpp:1660 (Edit History form: N plays, move to profile, delete) |
| HM-78 | Delete plays | History table | not exercised Editors.cpp (confirmation, then historyDelete) |
| HM-79 | Move plays | History table | not exercised Editors.cpp (History editing reports moved plays.) |

## Library browsers and Focus

| ID | Feature | Where | Status |
|---|---|---|---|
| LB-01 | Focus toggle | Browser header, second row | done Browser.cpp:265 (Focus… button and View > Focus (Cmd-J)) |
| LB-02 | Favorites heart | Browser header, second row | done App.cpp:746 (View > Show Only Favorites) |
| LB-03 | Applied Focus chips | Browser header, second row | different Focus.cpp (Status line and Focus window instead of chips.) |
| LB-04 | Create Smart Playlist | Browser header, second row | done Focus.cpp:539 ("Make Smart Playlist…" in the Focus dialog on Albums and Tracks (also offered when nothing is narrowed)) |
| LB-05 | Sort dropdown and direction | Browser header, second row | done App.cpp:744 (View > Sort By: picking the current sort again flips it (menu only; the pop-up ignores a re-pick)) |
| LB-06 | Text filter | Browser header, second row | done Browser.cpp:1258 (filter field, applied while typing) |
| LB-07 | Empty results while narrowed | Browser header, second row | done Browser.cpp:865 (Filtering and counts are there.) |
| LB-08 | Select all and none | Browser header, second row | done Table.cpp:465 (Select All / Select None; Shift/Cmd click) |
| LB-09 | Type to jump (alpha navigation) | Browser header, second row | done Browser.cpp:320 |
| LB-10 | Play everything in view (Loom addition) | Browser header, second row | done App.cpp:809 (Play Everything in View; a Loom addition, not in Roon.) |
| LB-11 | Column header menu | Focus dialog | done Focus.cpp:306 (Match All/Any popup for columns that have a mode) |
| LB-12 | Pin a column | Focus dialog | different Focus.cpp (Focus window lists one category at a time; there are no columns to pin.) |
| LB-13 | Panel paging and loading | Focus dialog | done Focus.cpp:486 (column list plus value list instead of paged columns) |
| LB-14 | Genres column | Focus dialog | done Focus.cpp:509 (Genres with counts and a subgenre tree, applied ones kept in sight) |
| LB-15 | Release date column | Focus dialog | done Focus.cpp:241 (release decades from the backend's columns) |
| LB-16 | Year range dialog | Focus dialog | different Focus.cpp (Number fields instead of drag handles and graph.) |
| LB-17 | People, labels and places columns | Focus dialog | done Focus.cpp:483 (people, label, place columns from the backend, with search where paged) |
| LB-18 | Most played column | Focus dialog | done Focus.cpp:229 (Most played values) |
| LB-19 | Played in the last column | Focus dialog | done Focus.cpp:483 (Played in the last values) |
| LB-20 | Rating column | Focus dialog | done Focus.cpp:229 (Rating values and Picks) |
| LB-21 | Added in the last column | Focus dialog | done Focus.cpp:252 (Date ranges can be chosen.) |
| LB-22 | Import-date dialog | Focus dialog | different Focus.cpp (Year popup with counts and From/To instead of a heat map.) |
| LB-23 | Album type column | Focus dialog | done Focus.cpp:229 (Album type values with counts) |
| LB-24 | Other column | Focus dialog | done Focus.cpp:302 (Other column, "Nothing to show") |
| LB-25 | Format, Sample rate, Bit depth, Channel layout columns | Focus dialog | done Focus.cpp:240 (format columns listing all values; lossy bit rate range) |
| LB-26 | List dialogs for people, places and genres | Focus dialog | done Focus.cpp:226 |
| LB-27 | Inspector columns (Albums) | Focus dialog | different Focus.cpp (three Inspector columns become "Inspector" and "Covers, counts" in one list) |
| LB-28 | Number range popup | Focus dialog | done Focus.cpp:344 (From/To prompt clamped to the stat range) |
| LB-29 | Tags picker | Focus dialog | not exercised Focus.cpp:225 (Tag owner popup is there.) |
| LB-30 | Focus state is remembered | Focus dialog | done Browser.cpp:947 (View state is kept by the backend.) |
| LB-31 | Details-page mini focus | Focus dialog | done Pages.cpp:1287 (Focus… on discography, works (:857) and composition pages (:1122)) |
| LB-32 | Title and counts | Albums grid and table | done Browser.cpp:833 (Status line says "N of M albums" when narrowed.) |
| LB-33 | Album grid (the only view mode) | Albums grid and table | done Browser.cpp:102 (cover grid (plus a list view)) |
| LB-34 | Sort options | Albums grid and table | done App.cpp:744 (sort options from the backend) |
| LB-35 | Random sort and "Randomize again" | Albums grid and table | done Browser.cpp:1278 (View > Sort By: picking Random again asks for a new shuffle (menu only; the pop-up ignores a re-pick)) |
| LB-36 | Random-sort launch tip | Albums grid and table | different (One-time tip left out.) |
| LB-37 | Settings that reorder the list | none | n/a (the backend asks the Core again) |
| LB-38 | Offline storage and empty library | Albums grid and table | not exercised Browser.cpp:909 (Empty texts are there.) |
| LB-39 | Mini-focus and smart-playlist editor dialogs | Albums grid and table | n/a (small-screen Focus dialog variant; OS 9 has the one Focus dialog (Focus.cpp:335), sorting is on the page) |
| LB-40 | Title and counts | Artists grid and table | done Browser.cpp:833 (Status line says "N of M artists".) |
| LB-41 | Artist grid | Artists grid and table | done Browser.cpp:103 (artist grid (and list)) |
| LB-42 | Sort options | Artists grid and table | done Browser.cpp:92 (sort options from the backend) |
| LB-43 | Focus columns on Artists | Artists grid and table | done Focus.cpp:173 (artist focus columns from the backend, Tags included) |
| LB-44 | Mini-focus dialog | Artists grid and table | done Focus.cpp:529 (the Focus dialog with Done) |
| LB-45 | Artist ordering preference | none | n/a (the backend asks the Core again) |
| LB-46 | Title, count and classical switch | Composers grid and table | done Browser.cpp:104 (View menu check switches and shows classical-only; count in status line.) |
| LB-47 | Sort options | Composers grid and table | done Browser.cpp:92 (sort options from the backend) |
| LB-48 | Focus columns on Composers | Composers grid and table | done Focus.cpp:173 (composer focus columns from the backend) |
| LB-49 | Empty states | Composers grid and table | not exercised Browser.cpp:906 (Empty and no-match texts; View menu toggles classical back.) |
| LB-50 | Mini-focus dialog | Composers grid and table | done Focus.cpp:529 (the Focus dialog with Done) |
| LB-51 | Composer ordering preference | none | n/a (the backend asks the Core again) |
| LB-52 | Title and counts | Tracks table | done Browser.cpp:833 (Counts and empty texts are there.) |
| LB-53 | Table and default columns | Tracks table | done Browser.cpp:109 |
| LB-54 | Column chooser (gear) | Tracks table | done Focus.cpp:612 (Columns dialog with Restore Defaults; widths remembered.) |
| LB-55 | Sort by header click | Tracks table | done Table.cpp:497 (header click sorts and flips) |
| LB-56 | Per-column text filters | Tracks table | done Focus.cpp:443 (Filter by Column exists for tracks and works.) |
| LB-57 | Resize columns | Tracks table | done Table.cpp:97 (Column widths are remembered.) |
| LB-58 | Row contents and in-row actions | Tracks table | done Browser.cpp:900 |
| LB-59 | Tracks Focus columns | Tracks table | done Focus.cpp:173 (track focus columns from the backend) |
| LB-60 | Track smart-playlist editor | Tracks table | not exercised Browser.cpp:947 (Smart playlist takes the view's sort, chosen in the Sort by popup.) |
| LB-61 | Phone track list | none | n/a (no phone layout) |
| LB-62 | Offline storage and empty library | Tracks table | not exercised Browser.cpp:909 (Empty texts are there.) |
| LB-63 | Type to jump and Select all | Tracks table | done Table.cpp:465 (type-to-jump and Select All/None) |
| LB-64 | Title, count and classical switch | Compositions table | done Browser.cpp:829 (Count and title are there.) |
| LB-65 | Table, columns and gear | Compositions table | done Browser.cpp:126 |
| LB-66 | Sort by header click | Compositions table | done Table.cpp:36 (header click sorting) |
| LB-67 | Per-column text filters | Compositions table | done Focus.cpp:443 (Empty texts are there.) |
| LB-68 | Compositions Focus columns | Compositions table | done Focus.cpp:173 (composition focus columns from the backend) |
| LB-69 | Work mini-focus dialog | Compositions table | done Focus.cpp:486 (the Focus dialog with Done) |
| LB-70 | Phone composition list | none | n/a (no phone layout) |
| LB-71 | Title | Genres grid | done Browser.cpp:105 (Genres page) |
| LB-72 | Tile grid | Genres grid | done Browser.cpp:105 (genre grid with pictures, click opens) |
| LB-73 | Sort | Genres grid | done Browser.cpp:267 (View > Sort By: picking the current sort again flips it (menu only; the pop-up ignores a re-pick)) |
| LB-74 | Text filter | Genres grid | done Browser.cpp:282 (filter field on Genres) |
| LB-75 | Empty and loading states | Genres grid | not exercised Browser.cpp:906 (Loading and empty states are there.) |
| LB-76 | Select all and none | Genres grid | done Grid.cpp:76 (Select All / None on the grid) |
| LB-77 | Qobuz genre menu | none | n/a (belongs to the Qobuz page's rows) |
| LB-78 | Header | Genre page | done Pages.cpp:1733 (picture head with "Subgenre of" link; menu is the contextual menu) |
| LB-79 | Description | Genre page | done Pages.cpp:1630 (description with Show more) |
| LB-80 | Library tiles | Genre page | done Pages.cpp:1757 ("N albums/artists in your library" links that open a focused browser) |
| LB-81 | New releases, recommended | Genre page | done Pages.cpp:1232 (recommended artists (new releases and albums at :1183)) |
| LB-82 | Top composers and notable compositions | Genre page | done Pages.cpp:1788 (composers and compositions by form, expanding in place) |
| LB-83 | Stations | Genre page | done Pages.cpp:361 (stations block) |
| LB-84 | Subgenres header and sort | Genre page | done Pages.cpp:1803 (Sort setting is in Preferences.) |
| LB-85 | Genre not found | Genre page | not exercised Pages.cpp:1759 (Genre not-found text is there.) |
| LB-86 | Play genre (Loom addition) | Genre page | done Pages.cpp:1775 (play actions on the genre head) |
| LB-87 | Title and owner dropdown | Tags grid | done PageBar.cpp:242 (Whose popup and New Tag.) |
| LB-88 | Sort | Tags grid | not exercised Browser.cpp:1278 (View > Sort By: picking the current sort again flips it (menu only; the pop-up ignores a re-pick)) |
| LB-89 | Filter and "/" | Tags grid | not exercised Browser.cpp:106 (filter field (Shift-Cmd-F)) |
| LB-90 | Tag grid and select | Tags grid | not exercised Browser.cpp:106 (tag grid with selection) |
| LB-91 | Empty states | Tags grid | done Browser.cpp:106 (Empty and no-match texts.) |
| LB-92 | New tag | Tags grid | not exercised PageBar.cpp:241 (New Tag… prompt) |
| LB-93 | Title, folder name and counts | Playlists grid and table | different Browser.cpp (Folder name is the title; counts are in the Folders menu.) |
| LB-94 | Folder tiles and navigation | Playlists grid and table | different PageBar.cpp (Folders popup with hierarchy and counts instead of tiles.) |
| LB-95 | Sort options | Playlists grid and table | done Browser.cpp:1278 (View > Sort By: picking the current sort again flips it (menu only; the pop-up ignores a re-pick)) |
| LB-96 | Filter | Playlists grid and table | done Browser.cpp:764 (Filter narrows playlists; no-match text.) |
| LB-97 | New menu | Playlists grid and table | done PageBar.cpp:313 |
| LB-98 | Folder menu | Playlists grid and table | done PageBar.cpp:295 (Rename / Move / Delete Folder) |
| LB-99 | New or rename folder dialog | Playlists grid and table | not exercised PageBar.cpp:284 (Folder name errors are shown.) |
| LB-100 | Delete folder dialog | Playlists grid and table | not exercised PageBar.cpp (Delete warning with counts.) |
| LB-101 | Move folder dialog | Playlists grid and table | different PageBar.cpp (Popup target choice; New Folder is in the Folders menu.) |
| LB-102 | Move or copy a playlist | Playlists grid and table | not exercised Editors.cpp:1609 |
| LB-103 | Playlist rows | Playlists grid and table | done Browser.cpp:107 |
| LB-104 | Empty and error states | Playlists grid and table | done Browser.cpp:900 |
| LB-105 | Service-folder sign-in errors | Playlists grid and table | not exercised  |
| LB-106 | Old playlist browser | none | n/a (the folder browser is used; no owner dropdown) |
| LB-107 | Pick the kind | New Smart Playlist dialog | done App.cpp:685 (File > New Smart Playlist.) |
| LB-108 | Name and create | New Smart Playlist dialog | done Focus.cpp:541 (Name dialog with focus summary and error.) |
| LB-109 | Edit an existing smart playlist's focus | New Smart Playlist dialog | not exercised PageBar.cpp:105 (Edit Focus… opens the browser with Save Focus / Cancel (:276); focus summary in the status note) |
| LB-110 | Details-page columns menu | New Smart Playlist dialog | done Browser.cpp:934 |
| LB-111 | Top level: title and sections | Folders table | done Browser.cpp:150 (Favorites popup menu.) |
| LB-112 | Folder page header and breadcrumbs | Folders table | done PageBar.cpp:198 (Path menu as breadcrumbs, More: Favorite / Ban This Folder) |
| LB-113 | Counts line | Folders table | done PageBar.cpp:198 (counts in the status line, sizes in the Size column) |
| LB-114 | Filter | Folders table | done Browser.cpp:282 (folder filter) |
| LB-115 | Sort options (list header / phone dropdown) | Folders table | done Browser.cpp:180 (Folder columns are there and sortable.) |
| LB-116 | Column chooser | Folders table | done Focus.cpp:618 (Columns are there.) |
| LB-117 | Row kinds | Folders table | done Browser.cpp:150 |
| LB-118 | Skipped-file reasons | Folders table | not exercised Browser.cpp:185 (skipped-file reason in the Artist column) |
| LB-119 | Open file and image viewer | Folders table | done Browser.cpp:636 (Documents and pictures open.) |
| LB-120 | Select, play and keys | Folders table | done PageBar.cpp:45 (folder play menu, filter, selection, back) |
| LB-121 | Phone folder list | none | n/a (no phone layout) |
| LB-122 | Generic inspector dialog | Focus dialog | done Focus.cpp:179 (Inspector column in the Focus dialog) |
| LB-123 | Scrolling list shell | Focus dialog | different (No hover or animation on Mac OS 9.) |
| LB-124 | Page memory and bookmarks | Focus dialog | done Browser.cpp:398 (Back restores scroll, and filter and Focus come back.) |

## Detail pages: album, artist, composition, tag, playlist, mix, label

| ID | Feature | Where | Status |
|---|---|---|---|
| DT-01 | Load, loading, error and deleted states | Album page | not exercised Pages.cpp:592 (load/error/deleted texts come from backend statusText, shown while the page has nothing) |
| DT-02 | Cover image, opens the image gallery | Album page | done Pages.cpp:1004 (Cover press opens the pictures.) |
| DT-03 | Title, copy to clipboard | Album page | done Pages.cpp:1029 |
| DT-04 | Artist links and release date line | Album page | done Pages.cpp:971 |
| DT-05 | Header play buttons | Album page | done Pages.cpp:971 |
| DT-06 | "Add to Library" button | Album page | not exercised Pages.cpp:1022 |
| DT-07 | Heart (favorite / ban) | Album page | not exercised Pages.cpp:385 (Favorite / Banned in the Album menu) |
| DT-08 | Listen later toggle | Album page | not exercised Pages.cpp:385 |
| DT-09 | "More" menu button | Album page | done Pages.cpp:1076 (Album menu plus the Item menu of the page) |
| DT-10 | Metadata block: Length, Type, Format, Dynamic range, Version, Released, Recorded, Added | Album page | done Pages.cpp:799 |
| DT-11 | Rating stars and Pick badge | Album page | done Pages.cpp:1015 (rating line, Album pick in the meta line) |
| DT-12 | Unidentified and Duplicate flags | Album page | done Pages.cpp:1017 (Unidentified links to the editor; Duplicate shown.) |
| DT-13 | Images and PDFs links | Album page | different Pages.cpp (Menus instead of badges: Images… and Documents are in the Album menu, without counts.) |
| DT-14 | Review / show notes text | Album page | done Pages.cpp:1108 |
| DT-15 | Review source selector | Album page | done Pages.cpp:1115 (Each review is its own block titled with source and language.) |
| DT-16 | "Mentioned in this review" | Album page | done Pages.cpp:1110 (Mentioned in this review list.) |
| DT-17 | Genre and tag chips | Album page | done Pages.cpp:125 |
| DT-18 | Tabs | Album page | done Pages.cpp:767 (sections of one long page instead of tabs) |
| DT-19 | Track filter | Album page | done Pages.cpp:610 (Filter This Page filters the tracks, with a no-match line.) |
| DT-20 | Focus panel (^G) | Album page | done Pages.cpp:931 |
| DT-21 | Disc header and disc actions | Album page | done Pages.cpp:1158 (Disc heads with Play disc; Disc Covers and Other Versions of Disc are in the Album menu.) |
| DT-22 | Track row: number, title, state marks | Album page | done Pages.cpp:1176 |
| DT-23 | Track credit info lines and playlists/tags | Album page | done Pages.cpp:1176 (Credit, playlist and tag lines under tracks.) |
| DT-24 | Track row right side | Album page | done Pages.cpp:1114 (Heart, ban, plays, length and recording counts shown; favoriting is in the Item menu.) |
| DT-25 | Track click, play from here, selection | Album page | done Page.cpp:169 (Click plays from here; Edit menu Select All and Select None cover the track list.) |
| DT-26 | Scroll ruler and disc flag | Album page | different Pages.cpp (No drag rails on Mac OS 9; Show Only Disc N jumps to a disc.) |
| DT-27 | Credits tab | Album page | done Pages.cpp:1204 |
| DT-28 | Credit role click goes to the label browser | Album page | done Info.cpp:528 (Label links open albums of the label, track credits included.) |
| DT-29 | Versions tab | Album page | done AlbumParts.cpp:221 (Versions lists version, format and tracks; dynamic range and storage show on the opened version.) |
| DT-30 | Library version row menu | Album page | not exercised AlbumParts.cpp:264 (Make Primary / Remove from Group in the Versions… dialog) |
| DT-31 | "View complete album on" banners | Album page | not exercised Pages.cpp:1126 (View complete album links, as text.) |
| DT-32 | Sections under the track list | Album page | done Pages.cpp:1221 (All strips are under the tracks, one below another instead of tabs.) |
| DT-33 | Quality, source and length labels | Album page | done Pages.cpp:760 (Quality, source and length labels.) |
| DT-34 | album_performers_menu (artist chooser popup) | Album page | done Pages.cpp:111 (+N more expands the artists.) |
| DT-35 | Album gallery | Album page | done AlbumParts.cpp:145 |
| DT-36 | Full-screen image | Album page | done AlbumParts.cpp:34 |
| DT-37 | Image info popup | Album page | done AlbumParts.cpp:33 |
| DT-38 | Document picker | Album page | different Pages.cpp (Menus instead of pop-overs: documents are a submenu of names, without paths.) |
| DT-39 | Disc cover dialog | Album page | done Pages.cpp:1101 (Disc Covers submenu opens each disc's cover.) |
| DT-40 | Big image dialog | Album page | done AlbumParts.cpp:130 |
| DT-41 | Disc versions dialog | Album page | done AlbumParts.cpp:301 (Other versions of a disc with tracks, format and source.) |
| DT-42 | Track credits window | Album page | done Sheets.cpp:61 (Album link, performers, sort by name or role.) |
| DT-43 | Track credits menu | Album page | different Sheets.cpp (Menus and windows instead of pop-overs: Go to entries and the Credits window.) |
| DT-44 | Credited-on listing dialog | Album page | done Pages.cpp:1206 (The "N tracks" link on a credit filters the album to that person's tracks.) |
| DT-45 | Rating menu | Album page | done Pages.cpp:1064 (Rating menu shows the editorial rating.) |
| DT-46 | Track info dialog | Album page | done Sheets.cpp:63 |
| DT-47 | Lyrics window | Album page | done Sheets.cpp:66 |
| DT-48 | Load, loading, error and deleted states | Artist page | done Pages.cpp:1382 (backend statusText) |
| DT-49 | Photo header, name, native name | Artist page | done Pages.cpp:1385 |
| DT-50 | "Improve this photo" / "Add a photo" / photo credit | none | excluded (Roon identity: Art Director, a Roon service) |
| DT-51 | Header buttons: play, heart, listen later, More | Artist page | done Pages.cpp:1390 |
| DT-52 | Tabs | Artist page | done Pages.cpp:1282 (one long page instead of tabs) |
| DT-53 | Biography | Artist page | done Pages.cpp:1410 |
| DT-54 | Facts: born, died, also known as, around the web, relatives | Artist page | done Pages.cpp:1426 (Around the web links in the facts.) |
| DT-55 | Genre and tag chips | Artist page | done Pages.cpp:125 |
| DT-56 | Overview: albums in my library | Artist page | done Pages.cpp:1500 |
| DT-57 | Top tracks strip | Artist page | done Pages.cpp:1445 |
| DT-58 | Top tracks "view all" page | Artist page | done Pages.cpp:1463 |
| DT-59 | menu_artist_view_all | Artist page | done Pages.cpp:1413 (View All Tracks and View All Albums.) |
| DT-60 | Recommended / latest / appearances albums | Artist page | done Pages.cpp:1232 |
| DT-61 | Featured collaboration and "Performing the music of" strips | Artist page | done Pages.cpp:1617 |
| DT-62 | People strips | Artist page | done Pages.cpp:1572 |
| DT-63 | "In their prime" | Artist page | done Pages.cpp:1574 |
| DT-64 | Composer: top performers, conductors, ensembles | Artist page | done Pages.cpp:1569 (Tiles open the artist filtered to this composer.) |
| DT-65 | Related artists | Artist page | done Pages.cpp:1596 |
| DT-66 | Concerts | Artist page | done Pages.cpp:1549 (Concerts list with "No upcoming concerts.") |
| DT-67 | Shows tab (nugs releases) | Artist page | not exercised Pages.cpp (Loading and empty texts for nugs shows.) |
| DT-68 | Discography tab: albums view | Artist page | done Pages.cpp:1275 |
| DT-69 | Discography tab: recordings view | Artist page | done Pages.cpp:1311 |
| DT-70 | Compositions tab | Artist page | done Pages.cpp:1331 |
| DT-71 | All albums page | Artist page | done Pages.cpp:1291 (Groups expand in place, View menu filters and focuses, badges as text.) |
| DT-72 | All album versions page | none | n/a (nothing in Roon 2.75 opens it) |
| DT-73 | Generic view-all page | Artist page | done Pages.cpp:1986 |
| DT-74 | Other view-all pages | Artist page | done Pages.cpp:1986 (All these strips are on the page; their missing filter is counted at DT-73.) |
| DT-75 | Essentials strip (Drops) | Artist page | done Pages.cpp:1411 |
| DT-76 | Hide / show Essentials | Artist page | not exercised Pages.cpp:1423 (Hide link at Pages.cpp:947; setting at Preferences.cpp:109) |
| DT-77 | Essentials deck player | Artist page | different Extras.cpp (Menus and windows instead of the card deck: a table with Play, Stop and Listen Later.) |
| DT-78 | Card menu | Artist page | done Extras.cpp:152 (Album button; Contribute is excluded) |
| DT-79 | Muted and retry overlays | Artist page | different Extras.cpp (Failure is an alert; no card overlays in a table.) |
| DT-80 | Drops info dialog | Artist page | done Extras.cpp:210 (About Drops dialog with Roon's text.) |
| DT-81 | Drops create dialog | none | excluded (Roon identity: Drops contribution) |
| DT-82 | Drops license report | none | n/a (a developer surface) |
| DT-83 | Drops web view PoC | none | n/a (dev/test) |
| DT-84 | Drops modal PoC | none | n/a (dev/test) |
| DT-85 | Drops lifecycle PoC | none | n/a (dev/test) |
| DT-86 | Artist picker popup | Artist page | done Editors.cpp:110 |
| DT-87 | Performer bio selector | Artist page | done Info.cpp:577 |
| DT-88 | Load, loading and error states | Composition page | not exercised Pages.cpp:592 (backend statusText) |
| DT-89 | Title, dates, composers, copy title | Composition page | done Pages.cpp:1306 |
| DT-90 | Recording count link and facts line | Composition page | done Pages.cpp:1614 (Recording count shown; the recordings are on the same page.) |
| DT-91 | Header buttons: play, heart, More | Composition page | done Pages.cpp:1029 |
| DT-92 | Tags on the composition | Composition page | not exercised Pages.cpp:1075 (Remove Tag menu on the composition.) |
| DT-93 | Description, sources, parts | Composition page | done Pages.cpp:1636 |
| DT-94 | Top performers, conductors, ensembles | Composition page | done Pages.cpp:1570 |
| DT-95 | More of the same form | Composition page | done Pages.cpp:1765 (View All opens the composer filtered to the form.) |
| DT-96 | Recordings / albums list header | Composition page | done Pages.cpp:1712 |
| DT-97 | Recordings toolbar: view, sort, filters | Composition page | done Pages.cpp:1704 (Sorts with Ascending, filter and Focus.) |
| DT-98 | Recording row | Composition page | done Pages.cpp:1731 (Columns name performers, album, date and length; covers omitted in the list.) |
| DT-99 | Albums list rows | Composition page | done Pages.cpp:1712 (Album cells carry the date.) |
| DT-100 | Load and not-found state | Tag page | not exercised Pages.cpp:1805 (Not-found and error texts.) |
| DT-101 | Header: mosaic, name, counts | Tag page | different Pages.cpp (One sample cover in the page head instead of a mosaic, with name and counts.) |
| DT-102 | Header buttons: play and More | Tag page | not exercised Pages.cpp:1813 (More is the Item menu of the page) |
| DT-103 | Items by kind | Tag page | not exercised Pages.cpp:1830 |
| DT-104 | Filter | Tag page | not exercised Pages.cpp:1845 (Filter This Page filters tag items.) |
| DT-105 | "View all" menu | Tag page | not exercised Pages.cpp:1827 (View All menu.) |
| DT-106 | Remove from tag, owner, empty states | Tag page | not exercised Pages.cpp:1857 (Smart and empty tag texts; Remove from tag in the Item menu.) |
| DT-107 | Load, deleted and error states | Playlist page | not exercised PageBar.cpp:135 (status text in the bar; empty text in Browser.cpp:115) |
| DT-108 | Cover (mosaic or custom image) | Playlist page | done PageBar.cpp:146 |
| DT-109 | Header: name, counts, length, service icon | Playlist page | done PageBar.cpp:96 |
| DT-110 | Folder link | Playlist page | not exercised PageBar.cpp:114 (Folder name in the bar and Show Its Folder.) |
| DT-111 | Header buttons: play, More | Playlist page | done PageBar.cpp:110 |
| DT-112 | Smart playlist summary and "Edit Focus" | Playlist page | not exercised PageBar.cpp:105 (Smart type, focus words, sort text and Edit Focus.) |
| DT-113 | Playlist improver (button and dialog menu_playlist_improver) | Playlist page | different PageBar.cpp (Menus instead of badges: Improve Playlist… lists each improvement with its kind.) |
| DT-114 | Improver overlay and save | Playlist page | not exercised PageBar.cpp:453 (Select all, per-row choice and Save.) |
| DT-115 | Track list columns and column menu | Playlist page | done Browser.cpp:123 |
| DT-116 | Track row | Playlist page | done Browser.cpp:153 |
| DT-117 | Play from here, row menu, remove from playlist | Playlist page | done Browser.cpp:107 |
| DT-118 | Reorder by drag | Playlist page | not exercised Browser.cpp:533 |
| DT-119 | Playlist filter | Playlist page | done Backend.cpp:108 (Matches title, artist, album, composer and path; status shows the match count.) |
| DT-120 | Edit playlist dialog | Playlist page | done Editors.cpp:1578 (Edit window applies at once; delete is in the Item menu; read-only note and local copy.) |
| DT-121 | Duplicate warning | Playlist page | not exercised ItemMenu.cpp:388 |
| DT-122 | Editorial playlist layout | Playlist page | done PageBar.cpp:47 |
| DT-123 | Phone layout | none | n/a (no phone layout) |
| DT-124 | Open a mix, loading and error | Mix page | done PageBar.cpp:170 (Mix and items load errors shown.) |
| DT-125 | Header: cover, name, description, counts | Mix page | done PageBar.cpp:170 |
| DT-126 | Play buttons | Mix page | not exercised PageBar.cpp:176 |
| DT-127 | Save as playlist | Mix page | not exercised PageBar.cpp:178 |
| DT-128 | Track list | Mix page | done Browser.cpp:171 |
| DT-129 | Label page = album browser filtered by label | none | done Pages.cpp:82 |
| DT-130 | Pinned title bar that scrolls to the top | Page view | different Scroller.cpp (Header click to top is the Home key.) |
| DT-131 | Focus value pickers used on detail pages | Page view | done Pages.cpp:1287 (Focus pickers on artist and composition pages; the album page's missing Focus is DT-20.) |

## Streaming services, Live Radio, Search

| ID | Feature | Where | Status |
|---|---|---|---|
| SV-01 | Tab bar | TIDAL page | done Pages.cpp:2332 (tab popup) |
| SV-02 | WHAT'S NEW shelves | TIDAL page | done Pages.cpp:1462 (View all opens a titled page with filter and select all.) |
| SV-03 | EXPLORE: genre buttons | TIDAL page | done Pages.cpp:401 (Services.inc Genres shelf) |
| SV-04 | EXPLORE: mood buttons | TIDAL page | done Pages.cpp:2546 (Services.inc Moods shelf) |
| SV-05 | EXPLORE shelves | TIDAL page | done Pages.cpp:2093 |
| SV-06 | PLAYLISTS tab | TIDAL page | done Pages.cpp:2093 |
| SV-07 | MY TIDAL COLLECTION (favourites) | TIDAL page | done Pages.cpp:2093 (Favorite shelves, empty texts and View all.) |
| SV-08 | Collection load failure text | TIDAL page | not exercised Pages.cpp:2404 (The Core's failure text is shown.) |
| SV-09 | Shelf header, "More", paging | TIDAL page | done Pages.cpp:1461 (View all link; no paging arrows on a list page.) |
| SV-10 | Shelf load error | TIDAL page | not exercised Pages.cpp:2404 |
| SV-11 | Hide empty shelves / loading line | TIDAL page | done Pages.cpp:1758 (Shelves hide when empty, except those with Roon's empty text; Loading line.) |
| SV-12 | Page-reload alert bar on load failure | TIDAL page | not exercised Pages.cpp:1999 (Try Again after a failed list.) |
| SV-13 | Page state: tab, scroll position, reload | TIDAL page | done Browser.cpp:587 (Chosen tab is kept with the history entry.) |
| SV-14 | Settings button (account) | TIDAL page | done Pages.cpp:2332 (Settings… button opens Services preferences.) |
| SV-15 | "Upgrade your TIDAL account." / "You aren't currently signed into TIDAL." | TIDAL page | not exercised Pages.cpp:2390 (Signed-out and upgrade texts on the service page.) |
| SV-16 | View-all page for albums / artists / playlists / mixes | TIDAL page, more | done Pages.cpp:1461 (Titled view-all page.) |
| SV-17 | View-all page for tracks | TIDAL page, more | done Pages.cpp:1461 (View-all page for tracks.) |
| SV-18 | Keyboard select all / none on view pages | TIDAL page, more | done Page.cpp:821 (Select All and Select None from the Edit menu.) |
| SV-19 | Genre page shelves | TIDAL genre page | done Pages.cpp:429 (Genre shelves have View all.) |
| SV-20 | Mood page shelf | TIDAL genre page | done Pages.cpp:2546 (Mood shelf has View all.) |
| SV-21 | Genre / mood "More" pages | TIDAL genre page | done Pages.cpp:429 (View all opens the genre or mood list.) |
| SV-22 | Tab bar | Qobuz page | not exercised Pages.cpp |
| SV-23 | New releases shelves | Qobuz page | not exercised Pages.cpp (View all on new release shelves.) |
| SV-24 | Playlists tab shelves | Qobuz page | not exercised Pages.cpp (View all on playlist shelves.) |
| SV-25 | Taste of Qobuz shelves | Qobuz page | not exercised Pages.cpp (View all on Taste of Qobuz.) |
| SV-26 | My Qobuz | Qobuz page | not exercised Pages.cpp (My Qobuz shelves with empty texts and View all.) |
| SV-27 | "Genres:" filter row | Qobuz page | not exercised Pages.cpp |
| SV-28 | Genre menu | Qobuz page | not exercised Pages.cpp |
| SV-29 | Empty tab text | Qobuz page | not exercised Pages.cpp |
| SV-30 | Settings / upgrade (account) | Qobuz page | not exercised Pages.cpp (Settings button and signed-out or upgrade text.) |
| SV-31 | Qobuz view-all pages | Qobuz page, more | not exercised Browser.cpp (Titled view-all pages, tracks included.) |
| SV-32 | Tab bar | KKBOX page | not exercised Pages.cpp |
| SV-33 | FOR YOU shelves | KKBOX page | not exercised Pages.cpp (View all.) |
| SV-34 | PLAYLISTS shelves | KKBOX page | not exercised Pages.cpp (View all.) |
| SV-35 | MY LIBRARY shelves | KKBOX page | not exercised Pages.cpp (Favorite shelves with empty texts and View all.) |
| SV-36 | KKBOX view-all pages | KKBOX page | not exercised Browser.cpp (Titled view-all pages; header art is product art.) |
| SV-37 | Settings / upgrade (account) | KKBOX page | not exercised Pages.cpp (Settings button and signed-out text.) |
| SV-38 | Tab bar | nugs page | not exercised Pages.cpp |
| SV-39 | What's New shelves | nugs page | not exercised Pages.cpp (Shelves, empty texts and View all.) |
| SV-40 | Browse tab | nugs page | not exercised Pages.cpp |
| SV-41 | My nugs | nugs page | not exercised Pages.cpp (My nugs shelves with View all.) |
| SV-42 | nugs view-all pages | nugs page | not exercised Browser.cpp (View-all pages for albums and artists.) |
| SV-43 | Artists-by-year page | nugs page | not exercised Browser.cpp (The artists of a year page up to 1000.) |
| SV-44 | nugs tracks page | nugs page | n/a (no way to that page in Roon either) |
| SV-45 | Songs-releases page | nugs page | not exercised Pages.cpp |
| SV-46 | Venue-releases page | nugs page | not exercised Pages.cpp |
| SV-47 | View-all nugs search results | nugs page | not exercised Pages.cpp |
| SV-48 | nugs sign-in text and settings (account) | nugs page | not exercised Pages.cpp (Signed-out text and Settings button; Loading line.) |
| SV-49 | Page and loads | Live Radio page | done Pages.cpp:2524 |
| SV-50 | "Recently played" section | Live Radio page | done Pages.cpp:2214 ("Show all" in place) |
| SV-51 | "Local stations" section | Live Radio page | done Pages.cpp:2487 (Sort menu with direction on local stations.) |
| SV-52 | "Categories" section | Live Radio page | done Pages.cpp:2500 |
| SV-53 | "Popular stations" section | Live Radio page | done Pages.cpp:2518 (Sort menu on popular stations.) |
| SV-54 | "More" view-all page for stations | Live Radio page | done Pages.cpp:361 (Show all expands in place with the section's sort.) |
| SV-55 | Sort dropdowns | Live Radio page | done Pages.cpp:2520 (Popularity, Name, Frequency and direction.) |
| SV-56 | Language / region picker | Live Radio page | done Pages.cpp:2469 (Multi-language menu with All Languages.) |
| SV-57 | Local stations radius | Live Radio page | done Pages.cpp:2404 (units follow the Mac's metric setting, not the Core country) |
| SV-58 | Filter box | Live Radio page | done Pages.cpp:2524 (Filter This Page with no-match text.) |
| SV-59 | Network error and focus-empty states | Live Radio page | not exercised Pages.cpp:2524 (Network error and focus-empty texts.) |
| SV-60 | Station tile | Live Radio page | done Pages.cpp:361 (Opening a station shows its window with Play; Item menu acts on it.) |
| SV-61 | Library list | My Live Radio grid | n/a (the Core sends no columns to focus radio on) |
| SV-62 | "Add station" link | My Live Radio grid | done Editors.cpp:1337 (Add Station… and Browse Live Radio buttons.) |
| SV-63 | Filter box | My Live Radio grid | not exercised Browser.cpp:108 (No stations match text.) |
| SV-64 | Empty library | My Live Radio grid | done Browser.cpp:108 (Empty text and Browse Live Radio button.) |
| SV-65 | Category page | Live Radio category page | done Pages.cpp:2576 (Category page with sorts and direction.) |
| SV-66 | Header | Station page | done Pages.cpp:1646 |
| SV-67 | Add to library / more menu | Station page | not exercised Pages.cpp:1022 (Add to Library or Remove from Library.) |
| SV-68 | Categories, Website, Keywords, Description | Station page | done Pages.cpp:2634 |
| SV-69 | Streams list | Station page | done Pages.cpp:2646 |
| SV-70 | Load error state | Station page | not exercised Pages.cpp:1980 |
| SV-71 | Add dialog: URL | Station dialog | not exercised Editors.cpp:1337 (Roon's explanation; paste with Command-V.) |
| SV-72 | Add dialog: knowledge-base link | none | excluded (Roon identity: marketing / legal) |
| SV-73 | Add dialog: errors | Station dialog | not exercised Editors.cpp (backend texts (LiveCatalog2.cpp:104)) |
| SV-74 | Editor: fields | Station dialog | not exercised Editors.cpp (Stream URL is a text field; Edit menu Copy works.) |
| SV-75 | Editor: image | Station dialog | not exercised Editors.cpp |
| SV-76 | Editor: per-field reset | Station dialog | not exercised Editors.cpp |
| SV-77 | Editor: validation errors | Station dialog | not exercised Editors.cpp (texts from LiveCatalog2.cpp:97) |
| SV-78 | Add to library (stations) | Station dialog | not exercised Pages.cpp |
| SV-79 | Search run and heading | Search page | done Browser.cpp:232 (Terms stay in the search field; loading and result states shown.) |
| SV-80 | Top result | Search page | done Pages.cpp:1925 |
| SV-81 | Result sections | Search page | done Pages.cpp:1925 (Sections with Show all; album results carry service badges.) |
| SV-82 | Labels section | Search page | not exercised Pages.cpp:1944 |
| SV-83 | Classical layout | Search page | done Pages.cpp:1936 |
| SV-84 | Live Radio first | Search page | done Browser.cpp:230 (Live Radio first only when searched from a radio page.) |
| SV-85 | Section "More" view-all pages | Search page | done Page.cpp:391 (Show all expands in place and the page filter applies.) |
| SV-86 | Filter on the results | Search page | done Pages.cpp:1290 (Filter This Page filters results.) |
| SV-87 | Library-only toggle | Search page | done Pages.cpp:1290 (Everything or Only My Library, with Try Again after a timeout.) |
| SV-88 | Remote timeout and error banners | Search page | not exercised Pages.cpp:1980 (Banner and Try Again.) |
| SV-89 | Empty results | Search page | done Pages.cpp:595 (Terms and spelling hint.) |
| SV-90 | nugs shows: Venues / Songs carousel | Search page | not exercised Pages.cpp |
| SV-91 | Result selection and keys | Search page | done Page.cpp:821 (Select All, Select None and filter.) |
| SV-92 | Source badges on results | Search page | done Pages.cpp:224 |
| SV-93 | Phone layout states | none | n/a (no phone layout) |
| SV-94 | Recent searches | Search field, list under it | done Pages.cpp:1868 (Remove menu deletes a single recent search.) |
| SV-96 | Autocomplete as you type | Search field, list under it | different Browser.cpp (Suggestions only on the Search page.) |
| SV-97 | "See all results" | Search field, list under it | done Pages.cpp:1884 (Return in the field runs the full search.) |
| SV-98 | Searching and empty states | Search field, list under it | done Pages.cpp:598 |
| SV-99 | Remote timeout and error in the popup | Search field, list under it | not exercised Pages.cpp:1980 |
| SV-95 | Keyboard and dismissal | Search field, list under it | done Browser.cpp:235 (Return runs, down arrow enters the list, Escape empties the field.) |

## Now playing, footer, queue, Roon Radio, volume, signal path, sleep timer

| ID | Feature | Where | Status |
|---|---|---|---|
| NP-01 | Now-playing block: cover, title, artists | Player window | done Player.cpp:102 (Player shows now playing.) |
| NP-02 | Footer variants for internet-radio channel and audio input | Player window | done Player.cpp:286 (Player shows radio and audio input lines filled by the backend.) |
| NP-03 | "No audio devices found" panel | Player window | not exercised Player.cpp:1 (Empty texts in Player and Zones.) |
| NP-04 | Previous | Player window | done Player.cpp:214 (Previous button, Cmd-Left) |
| NP-05 | Play / Pause | Player window | done Player.cpp:232 (Play/Pause button, Space; Stop is Cmd-.) |
| NP-06 | Stop button | Player window | done Player.cpp:286 (Stop is the Player button for streams, and in Controls.) |
| NP-07 | Next | Player window | done Player.cpp:102 (Next button, Cmd-Right) |
| NP-08 | Skip and Back placeholders | Player window | not exercised App.cpp:788 (Skip replaces Next for skip-only streams.) |
| NP-09 | Transport enable/disable from zone flags | Player window | done Player.cpp:285 (buttons follow the zone's can* flags) |
| NP-10 | Signal-path dot in the footer | Player window | done Player.cpp:232 (Transport commands in Controls.) |
| NP-11 | Seek bar with waveform | Player window | done Info.cpp:300 (waveform seek bar in Now Playing (as macos9-ui.md places it), plain seek slider in the Player) |
| NP-12 | Seek gesture (begin/end transport seek) | Player window | done Player.cpp:64 (drag shows the time and seeks on release) |
| NP-13 | Time display | Player window | done Player.cpp:162 (Elapsed and remaining time shown.) |
| NP-14 | Loop and shuffle status icons beside the time | Player window | done Player.cpp:34 (Position is shown and updated.) |
| NP-15 | Footer Queue button | Player window | done App.cpp:787 (Window > Queue (Cmd-4)) |
| NP-16 | Footer zone button | Player window | done Player.cpp:64 (zone popup; the zone's commands are in the Zone menu) |
| NP-17 | Footer volume button | Player window | different Zones.cpp (Level and Muted show in the Zones list column; volume feedback in the status line.) |
| NP-18 | Hotkeys named by the footer and volume tooltips | Player window | done App.cpp:788 (key equivalents are on the menu items) |
| NP-19 | Phone mini player: panel, play/pause/stop | none | n/a (no phone layout) |
| NP-20 | Phone mini player: progress strip, zone, volume | none | n/a (no phone layout) |
| NP-21 | Play menu entries and texts | Item menu, play button | done ItemMenu.cpp:82 (Play actions include queue times.) |
| NP-22 | Default and valid actions per category | Item menu, play button | done ItemMenu.cpp:82 (the backend's per-category defaults and valid actions) |
| NP-23 | Settings "Play actions" overrides and the empty menu | Item menu, play button | done Pages.cpp:718 |
| NP-24 | Play errors | Item menu, play button | not exercised App.cpp:121 ("No Audio device selected!" and tracks still loading are alerts, the rest goes to the status line) |
| NP-25 | Page list, filtering and page switching | Now Playing window | done Info.cpp:88 (Left and Right keys change pages.) |
| NP-26 | Page icon bar and Customize button | Now Playing window | done Info.cpp:370 (page popup and Customize… button instead of the icon bar) |
| NP-27 | Now playing page: cover art | Now Playing window | done Info.cpp:592 (Lyrics page is there.) |
| NP-28 | Title, performers, "More..." | Now Playing window | done Info.cpp:517 (Credits page is there.) |
| NP-29 | Album line, show date and location | Now Playing window | done Info.cpp:592 (album link and show date/location) |
| NP-30 | Favorite heart | Now Playing window | not exercised App.cpp:816 |
| NP-31 | "Add album to library" link | Now Playing window | not exercised Info.cpp:680 (Add Album to Library when it isn't in it) |
| NP-32 | Radio: picked by Roon Radio, thumbs | Now Playing window | not exercised Info.cpp:677 (Picked by Roon Radio with I Like It and Skip It.) |
| NP-33 | Work parts: "Part X of Y", chips, "N more..." | Now Playing window | not exercised Queue.cpp:83 (Play Now and Play From Here.) |
| NP-34 | Format and quality line | Now Playing window | done Info.cpp:735 (Format fact, following the "Show the track's format" setting) |
| NP-35 | Dynamic range and the loudness menu | Now Playing window | done Info.cpp:736 (Dynamic range with Learn more) |
| NP-36 | Internet radio channel on Now Playing | Now Playing window | done Info.cpp:712 (Station facts, Add/Remove My Live Radio and link.) |
| NP-37 | Audio input on Now Playing (Roon Connect, line input) | Now Playing window | not exercised Info.cpp:376 (Audio input source and Stop.) |
| NP-38 | Disc page | Now Playing window | done Info.cpp:37 (Disc art page.) |
| NP-39 | "Artist photo" page (type Clean) | Now Playing window | done Info.cpp:36 |
| NP-40 | Gallery strip and PDFs | Now Playing window | not exercised Info.cpp:651 (Pictures and PDF buttons.) |
| NP-41 | Lyrics page | Now Playing window | done Lyrics.cpp (line larger and in the middle, in step with the music; also in the Player) |
| NP-42 | Credits page | Now Playing window | done Info.cpp:603 (Label in credits links to albums.) |
| NP-43 | Composition page | Now Playing window | done Info.cpp:616 (title, Composed by, description texts) |
| NP-44 | Review page | Now Playing window | done Info.cpp:621 (album review with links and mentions) |
| NP-45 | Review page: album metadata block | Now Playing window | done Info.cpp:543 (Album facts are in Review.) |
| NP-46 | "About this album/composition" and "Mentioned in this ..." | Now Playing window | done Info.cpp:617 (Texts in every language, titled by language.) |
| NP-47 | Bio page | Now Playing window | done Info.cpp:582 |
| NP-48 | Bio performer selector menu | Now Playing window | done Info.cpp:37 (Performers menu) |
| NP-49 | Background and blur options per page | Now Playing window | different (No blurred backgrounds on Mac OS 9.) |
| NP-50 | Rotating album art ("Album art: Cycle through gallery") | Now Playing window | not exercised Info.cpp:450 (Pictures rotate.) |
| NP-51 | Customize dialog | Now Playing window | done Info.cpp:513 (Customize pages dialog.) |
| NP-52 | Track ⋮ menu on Now Playing | Now Playing window | done Info.cpp:380 (the track's item and contextual menu) |
| NP-53 | Close button | Now Playing window | done Info.cpp:376 (window close box; "Nothing is playing." when empty) |
| NP-54 | Phone Now Playing page | none | n/a (no phone layout) |
| NP-55 | Lyrics window | Now Playing window, lyrics | done Sheets.cpp:32 |
| NP-56 | "View lyrics" button on queue rows | Now Playing window, lyrics | done Queue.cpp:175 (View lyrics in item menu and queue Lyrics column.) |
| NP-57 | Queue header: title and remaining time | Queue window | done Queue.cpp:232 (Queue header text.) |
| NP-58 | Clear link | Queue window | done Queue.cpp:232 (Clear button with the Core's label) |
| NP-59 | Loop toggle | Queue window | done App.cpp:812 (Controls > Repeat (menu only)) |
| NP-60 | Shuffle toggle | Queue window | done App.cpp:791 (Controls > Shuffle (menu only)) |
| NP-61 | Queue ⋮ menu | Queue window | done Queue.cpp:331 (Delete removes.) |
| NP-62 | Queue picker | Queue window | different Queue.cpp (What Comes and What Was Played submenus instead of a picker.) |
| NP-63 | Queue rows: layout and texts | Queue window | different Queue.cpp (Columns instead of covers; artist links via the item menu.) |
| NP-64 | Queue groups: played, now playing, upcoming | Queue window | done Queue.cpp:160 (played and skipped dimmed, current bold with a mark, Show What Plays) |
| NP-65 | Skipped items group | Queue window | different Queue.cpp (Flat queue list; Select > Skipped then Remove covers the group.) |
| NP-66 | Queue row menu | Queue window | done Queue.cpp:276 (Play This Now / From Here / Remove / View Parts in the Queue menu) |
| NP-67 | Select, selection bar and selection menu | Queue window | done Queue.cpp:335 (Select submenu; Select All/None in Edit) |
| NP-68 | Move menu | Queue window | done Queue.cpp:329 (Move to Next / Move to End) |
| NP-69 | Remove selected | Queue window | done Queue.cpp:372 (Add to Playlist, Tag and Export.) |
| NP-70 | Drag to reorder | Queue window | done Queue.cpp:160 (drag to reorder, multiple rows) |
| NP-71 | Queue parts window | Queue window | different Queue.cpp (Parts dialog without cover; credits as text.) |
| NP-72 | Performers list | Queue window | done Info.cpp:696 ("Performed by" lists every performer with links) |
| NP-73 | Undo play | Queue window | done App.cpp:714 (status line text and Edit > Undo) |
| NP-74 | Radio panel, idle: the Yes/No switch | Queue window, Roon Radio | not exercised Queue.cpp:248 (Roon Radio checkbox, "Paused when loop is on") |
| NP-75 | Radio panel, running: seed and status | Queue window, Roon Radio | not exercised Queue.cpp:92 |
| NP-76 | Limit Roon Radio to library | Queue window, Roon Radio | not exercised Queue.cpp:304 (Limit to Library (checked item)) |
| NP-77 | End radio | Queue window, Roon Radio | not exercised Queue.cpp:310 (End) |
| NP-78 | Radio ⋮ menu | Queue window, Roon Radio | done Queue.cpp:304 (Explicit filter, Limit to Library, Copy Debug ID) |
| NP-79 | Radio recommendation card and thumbs | Queue window, Roon Radio | different Queue.cpp (Be the DJ window instead of a card: Add to Queue and Other Suggestions.) |
| NP-80 | Thumbs-down feedback popup | Queue window, Roon Radio | different Queue.cpp (Flat reason list in a dialog, no timeout.) |
| NP-81 | "Added to queue" popup | Queue window, Roon Radio | not exercised RadioNotice.cpp:42 ("Added to the queue: <title>" on the status line) |
| NP-82 | "Coming up in N seconds" radio bar | Queue window, Roon Radio | not exercised RadioNotice.cpp:44 (Notice with cover, Add to Queue and Pick Another.) |
| NP-83 | Disable Roon Radio notifications prompt | Queue window, Roon Radio | not exercised RadioNotice.cpp:50 ("Don't show this again" in the window, re-enabled in Preferences (:296)) |
| NP-84 | "Be the DJ" | Queue window, Roon Radio | not exercised Queue.cpp:92 (Feedback is asked after thumbs down.) |
| NP-85 | Endpoint list and rename | Player and Zones windows, volume | done Zones.cpp:38 (outputs listed under a grouped zone; renaming in Zone Settings (Devices.cpp:529)) |
| NP-86 | Level slider | Player and Zones windows, volume | done Player.cpp:64 |
| NP-87 | + and - buttons | Player and Zones windows, volume | done App.cpp:131 (Limits respected.) |
| NP-88 | Incremental volume (no level) | Player and Zones windows, volume | not exercised App.cpp:583 (Volume feedback in the status line.) |
| NP-89 | Mute per endpoint | Player and Zones windows, volume | done Zones.cpp:27 (Mute checkbox per output) |
| NP-90 | Mute all / UnMute all | Player and Zones windows, volume | done App.cpp:590 (Controls > Mute mutes/unmutes every output of the zone) |
| NP-91 | Fixed and unavailable controls | Player and Zones windows, volume | done Zones.cpp:26 (Level column says Fixed, Unavailable or Not available.) |
| NP-92 | Standby and zone buttons row | Player and Zones windows, volume | done App.cpp:842 (Zone menu entries are there.) |
| NP-93 | Volume limits nag | Player and Zones windows, volume | done Zones.cpp:62 (Volume limits strip with Set Limits….) |
| NP-94 | Volume limits tip | Player and Zones windows, volume | different (One-time tip left out.) |
| NP-95 | Volume OSD | Player and Zones windows, volume | different App.cpp (Volume feedback in the status line.) |
| NP-96 | Signal path window: endpoints and quality | Signal Path window | different Info.cpp (Endpoints as window sections with quality in words; settings are in Zones and menus.) |
| NP-97 | Stage chain and bubbles | Signal Path window | done Info.cpp:173 |
| NP-98 | Stage titles and explanations (Roon core stages) | Signal Path window | done Info.cpp:173 (stage titles and Learn more from the backend) |
| NP-99 | Device and vendor DSP stages | Signal Path window | not exercised Info.cpp:730 (vendor stage titles and texts from the backend) |
| NP-100 | Stage explanation popup | Signal Path window | done Info.cpp:187 (explanation alert) |
| NP-101 | Sleep timer dialog: duration and Set / Cancel | Sleep Timer dialog | done Devices.cpp:647 (Sleep Timer form with a popup of durations and Cancel) |
| NP-102 | Sleep timer status line and badge | Sleep Timer dialog | done Player.cpp:35 (Sleep and stop-after-track state shown.) |
| NP-103 | Phone queue page | none | n/a (no phone layout) |

## Zones, grouping, transfer, zone settings, audio devices, displays

| ID | Feature | Where | Status |
|---|---|---|---|
| ZN-01 | Open the zone picker | Zone menu, Zones window | done Player.cpp:91 (zone pop-up in the Player; also Zone menu and Zones window) |
| ZN-02 | Zone rows: icon, zone name, one line per endpoint | Zone menu, Zones window | different Zones.cpp (Zone icon art is product art; names in pop-up and menu, Zones window lists zones with outputs and playing state.) |
| ZN-03 | Device detail line under each endpoint | Zone menu, Zones window | done Devices.cpp:628 (Kind column shows the type; Zone Settings has Type, Device and Address.) |
| ZN-04 | Private audio output badge | Zone menu, Zones window | not exercised Zones.cpp:43 (Kind column appends "(Private)".) |
| ZN-05 | Zone not available marker | Zone menu, Zones window | not exercised Zones.cpp:24 (Volume column and Group dialog say "Not available".) |
| ZN-06 | Rename an endpoint inline | Zone menu, Zones window | not exercised Devices.cpp:307 (Zone Settings names the zone and each output of a group.) |
| ZN-07 | Select a zone | Zone menu, Zones window | done App.cpp:822 (Zone menu; also Player pop-up and double-click in Zones window) |
| ZN-08 | Per-zone play / pause button | Zone menu, Zones window | done Zones.cpp:58 (one button acting on the selected row, not one per row) |
| ZN-09 | Now playing text on a zone row | Zone menu, Zones window | done Zones.cpp:39 (Playing column shows title and artist, "Paused:" or "Nothing playing".) |
| ZN-10 | Pause all | Zone menu, Zones window | not exercised Zones.cpp:58 (also Zone menu; button always shown) |
| ZN-11 | Group button | Zone menu, Zones window | not exercised App.cpp:833 (Group Zones item is enabled only when there is something to group.) |
| ZN-12 | No zones message | Zone menu, Zones window | not exercised Zones.cpp:45 (Empty Zones window says so and points to Audio in Preferences.) |
| ZN-13 | Footer empty state | Zone menu, Zones window | different Player.cpp (Player says "No zone selected"; the Zones window points to Audio preferences instead of a footer link.) |
| ZN-14 | Minimal zone list | none | n/a (nothing in Roon 2.75 opens it) |
| ZN-15 | "Transfer zone" menu item | Zone menu | done App.cpp:834 (Transfer item is enabled only with more than one zone.) |
| ZN-16 | "Zone settings" menu item | Zone menu | done App.cpp:835 |
| ZN-17 | "Device setup" menu item | Zone menu | done App.cpp:836 (Device Setup with several outputs goes to Zone Settings to pick one.) |
| ZN-18 | "MUSE" menu item | Window menu, Zone menu | done App.cpp:837 (MUSE is in the Zone menu.) |
| ZN-19 | Choose the endpoint to set up | Device Setup dialog | different Devices.cpp (Per-output Device Setup buttons in Zone Settings replace the endpoint picker dialog.) |
| ZN-20 | Dialog frame | Group Zones dialog | done Devices.cpp:454 (Dialog says the zone is not available and disables Save.) |
| ZN-21 | Ungroup link | Group Zones dialog | not exercised Devices.cpp:524 (side button) |
| ZN-22 | "Currently in zone" list | Group Zones dialog | done Devices.cpp:478 (Currently in zone rows with type, private and unavailable text.) |
| ZN-23 | "Add to zone" list | Group Zones dialog | done Devices.cpp:485 (Candidates show what they play; play and pause are in the Zones window.) |
| ZN-24 | Zones that cannot join, with "Why?" | Group Zones dialog | done Devices.cpp:507 (Count of zones that can't be grouped, with a Why? button.) |
| ZN-25 | "Why?" popup | Group Zones dialog | done Devices.cpp:507 (Why? lists the zones and the reason.) |
| ZN-26 | Zone info popup | Group Zones dialog | done Devices.cpp:632 (Zone Settings carries grouped name and per-output facts.) |
| ZN-27 | Save the grouping | Group Zones dialog | not exercised Devices.cpp:465 (Linking… is shown and failures are said in the dialog.) |
| ZN-28 | Cancel grouping | Group Zones dialog | done Devices.cpp:454 |
| ZN-29 | Transfer dialog layout | Transfer dialog | different Devices.cpp (Pop-up of target zones instead of a list with headers and play buttons.) |
| ZN-30 | Transfer action and errors | Transfer dialog | not exercised Devices.cpp:555 (Transferring… and the error are shown.) |
| ZN-31 | Open Zone settings | Zone Settings dialog | done Devices.cpp:581 |
| ZN-32 | Zone name | Zone Settings dialog | done Devices.cpp:581 (Name field is filled with the current name.) |
| ZN-33 | Zone icon row | Zone Settings dialog | different Devices.cpp (Zone icons are product art; the icon is chosen by name.) |
| ZN-34 | Zone icon picker | Zone Settings dialog | different Devices.cpp (Pop-up menu of names instead of an icon art grid.) |
| ZN-35 | "Zone options" header | Zone Settings dialog | done Devices.cpp:581 ("Zone options" head.) |
| ZN-36 | Crossfade time | Zone Settings dialog | done Devices.cpp:581 (backend turns analysis on) |
| ZN-37 | Volume leveling | Zone Settings dialog | done Devices.cpp:605 |
| ZN-38 | Target volume level | Zone Settings dialog | done Devices.cpp:612 |
| ZN-39 | Volume adjustment when loudness is unknown | Zone Settings dialog | done Devices.cpp:618 |
| ZN-40 | Audio devices of the zone | Zone Settings dialog | different Devices.cpp (One group per endpoint with facts; no product line art.) |
| ZN-41 | DEVICE INFO link | Zone Settings dialog | different Devices.cpp (Device Info is in the Audio preferences device menu rather than on the zone card.) |
| ZN-42 | Auto Standby button | Zone Settings dialog | not exercised Devices.cpp:88 |
| ZN-43 | Volume Limits button | Zone Settings dialog | done Devices.cpp:163 (Volume Limits disabled for Fixed or None.) |
| ZN-44 | Device Setup button | Zone Settings dialog | done Devices.cpp:163 |
| ZN-45 | Volume limits tip | Zone Settings dialog | done Zones.cpp:62 (Set Limits button in the Zones window suggests and opens the limits.) |
| ZN-46 | Auto standby popup | Device Setup dialog | different Devices.cpp (Pop-up menu instead of slider; no device art.) |
| ZN-47 | Standby delay choices | Device Setup dialog | not exercised Devices.cpp:100 |
| ZN-48 | Volume limits popup frame | Device Setup dialog | different Devices.cpp (Typed number fields instead of a slider; no device art.) |
| ZN-49 | Comfort limit | Device Setup dialog | done Devices.cpp:113 |
| ZN-50 | Safety limits | Device Setup dialog | done Devices.cpp:115 |
| ZN-51 | Device limits (read-only) | Device Setup dialog | done Devices.cpp:120 (Device limits of the endpoint being set up.) |
| ZN-52 | Reset, Save, Cancel | Device Setup dialog | done Devices.cpp:154 (Save enabled only with unsaved changes; Reset gated.) |
| ZN-53 | Dialog frame | Device Setup dialog | done Devices.cpp:163 (Restore Defaults; Save gated on changes.) |
| ZN-54 | Product header and "Identify this device" | Device Setup dialog | not exercised Devices.cpp:136 (Identify This Device or Not Your Device; art is product art.) |
| ZN-55 | Bridged product | Device Setup dialog | not exercised Devices.cpp:33 (Bridged product can be identified.) |
| ZN-56 | Private zone | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-57 | Exclusive mode | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-58 | DSD playback strategy | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-59 | MQA capabilities | Device Setup dialog | done Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-60 | Volume control | Device Setup dialog | done Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-61 | Resync Delay | Device Setup dialog | done Devices.cpp:150 (choice field) |
| ZN-62 | External source controls | Device Setup dialog | not exercised Devices.cpp:150 |
| ZN-63 | Show advanced | Device Setup dialog | done Devices.cpp:150 |
| ZN-64 | AirPlay compatibility mode | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-65 | Squeezebox: Now playing display | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-66 | Squeezebox: Now playing display (Second Screen) | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-67 | Squeezebox: Standby display | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-68 | Squeezebox: Display brightness | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-69 | Squeezebox: Time zone | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-70 | Squeezebox: 24 hour clock | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-71 | Squeezebox: FLAC compression | Device Setup dialog | done Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-72 | Max sample rate (PCM) | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-73 | Max bits per sample (PCM) | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-74 | Max sample rate (DSD) | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-75 | RAAT: Zone grouping delay | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-76 | RAAT: Clock master priority | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-77 | Enable MQA core decoder | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-78 | RAAT: Disable MQA USB HID protocol | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-79 | RAAT: Enable event mode | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-80 | RAAT: Enable integer mode | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-81 | RAAT: Force max volume | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-82 | RAAT: Use maximum buffer size | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-83 | RAAT: Use power-of-2 buffer sizes | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-84 | RAAT: misreporting workaround | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-85 | RAAT: Buffer size | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-86 | Devialet: Buffer size | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-87 | Channel layout | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-88 | Send stereo/mono content as the layout | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-89 | Swap rear and surround channels | Device Setup dialog | not exercised Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-90 | Multichannel mixing | Device Setup dialog | done Devices.cpp:150 (generic field list; backend LiveDeviceSetup2.cpp) |
| ZN-91 | Add external source control menu | Device Setup dialog | not exercised Devices.cpp:150 |
| ZN-92 | Find your device | Device Setup dialog | different Devices.cpp (Find Your Device with pop-ups, no product art.) |
| ZN-93 | Endpoint setting help texts | none | n/a (no text of its own) |
| ZN-94 | "This PC" group | Preferences: Audio | not exercised Devices.cpp:350 ("This Mac", when the Mac plays itself) |
| ZN-95 | "Connected to Roon Server" group | Preferences: Audio | done Devices.cpp:343 |
| ZN-133 | Scan for devices | Preferences: Audio | not exercised Devices.cpp:379 |
| ZN-96 | Device tile | Preferences: Audio | done Devices.cpp:379 (Tile shows zone name when enabled, with IP and details.) |
| ZN-97 | Enable button | Preferences: Audio | not exercised Devices.cpp:249 |
| ZN-98 | Identify the product while enabling (naming flow) | Preferences: Audio | not exercised Devices.cpp:213 |
| ZN-99 | Status line | Preferences: Audio | done Devices.cpp:379 |
| ZN-100 | Rename the zone of a device | Preferences: Audio | not exercised Devices.cpp:307 (Rename Zone... in the More menu) |
| ZN-101 | HDMI display badge | Preferences: Audio | not exercised Devices.cpp:364 (text, no badge) |
| ZN-102 | Output name and system output text | Preferences: Audio | done Devices.cpp:314 |
| ZN-103 | Connection caption | Preferences: Audio | done Devices.cpp:343 |
| ZN-104 | Uncertified Roon Ready device | Preferences: Audio | not exercised Devices.cpp:375 ("(Uncertified)" suffix; explanation in Device Info) |
| ZN-105 | Uncertified Roon Ready dialog | Preferences: Audio | not exercised Devices.cpp:266 (Uncertified alert gives name and IP.) |
| ZN-106 | Device settings menu | Preferences: Audio | done Devices.cpp:307 ("More" button menu) |
| ZN-107 | Menu: Retry | Preferences: Audio | not exercised Devices.cpp:310 |
| ZN-108 | Menu: Remove (HQPlayer) | Preferences: Audio | not exercised Devices.cpp |
| ZN-109 | Menu: Force Exit | Preferences: Audio | not exercised Devices.cpp:312 |
| ZN-110 | Menu: Disable | Preferences: Audio | not exercised Devices.cpp:313 |
| ZN-111 | Device info popup | Preferences: Audio | done Devices.cpp:314 (Device Info lists version, serial, vendor, model, firmware, network and Configure Device.) |
| ZN-112 | Show or hide uncommon devices | Preferences: Audio | done Devices.cpp:354 |
| ZN-113 | Device sections by kind | Preferences: Audio | done Devices.cpp:361 (text section labels, no images) |
| ZN-114 | Squeezebox section | Preferences: Audio | not exercised Devices.cpp:393 (Squeezebox section with LMS warning and Enable button.) |
| ZN-115 | HQPlayer section | Preferences: Audio | not exercised Devices.cpp (HQPlayer section with Add HQPlayer.) |
| ZN-116 | Add HQPlayer dialog | Preferences: Audio | not exercised Preferences.cpp (Explanation and "localhost" default.) |
| ZN-117 | HQPlayer added | Preferences: Audio | not exercised App.cpp ("HQPlayer added!" dialog.) |
| ZN-118 | Enable an AirPlay device | Preferences: Audio | not exercised Devices.cpp (Asks for password or PIN as the device needs.) |
| ZN-119 | Older software warning | Preferences: Audio | not exercised Devices.cpp:50 |
| ZN-120 | Find Roon OS devices | Preferences: Audio | done Preferences.cpp:362 (Version and serial shown, Open button, Searching state.) |
| ZN-121 | Endpoint settings menu | none | n/a (its entries are the Zone menu's) |
| ZN-122 | Open the Displays dialog | Displays dialog | done Devices.cpp:430 (Displays dialog for the current zone.) |
| ZN-123 | Display now / Stop display | Displays dialog | done Devices.cpp:412 ("Show this zone now" check box) |
| ZN-124 | Start on playback | Displays dialog | done Devices.cpp:413 |
| ZN-125 | No displays | Displays dialog | not exercised Devices.cpp:402 |
| ZN-126 | Settings > Displays list | Displays dialog | done Devices.cpp:423 |
| ZN-127 | Display menu: Rename display | Displays dialog | not exercised Devices.cpp:412 (inline Name field) |
| ZN-128 | Display menu: Disable display / Enable display | Displays dialog | not exercised Devices.cpp:417 |
| ZN-129 | Display menu: Enable lyrics | Displays dialog | done Devices.cpp:415 |
| ZN-130 | Rename display dialog | Displays dialog | not exercised Devices.cpp:412 (inline field instead of dialog) |
| ZN-131 | Web display block | Displays dialog | done Devices.cpp:423 (Web display text, Open and Copy Address with a confirmation.) |
| ZN-132 | Mute all / UnMute all | Zones window | done App.cpp:610 (Controls > Mute mutes every output of the zone (no Mute all wording)) |

## MUSE (DSP engine)

| ID | Feature | Where | Status |
|---|---|---|---|
| MU-01 | Open page, load the zone's DspConfig, no-zone state | MUSE window | done Muse.cpp:462 |
| MU-02 | Phone variant component_phone_dsp | MUSE window | n/a (phone layout) |
| MU-03 | Header logo, intro card, "Learn more" | MUSE window | done Muse.cpp:757 ("Precision audio control" intro; the logo is product art.) |
| MU-04 | Endpoint picker for a grouped zone | MUSE window | not exercised Muse.cpp:612 |
| MU-05 | Rename an endpoint from the picker | MUSE window | not exercised Muse.cpp:625 |
| MU-06 | MUSE engine on/off | none | n/a (Roon has no control) |
| MU-07 | Preset line and preset menu | MUSE window | done Muse.cpp:622 |
| MU-08 | Save (write changes into the active preset) | MUSE window | not exercised Muse.cpp:456 |
| MU-09 | Revert | MUSE window | done Muse.cpp:645 |
| MU-10 | Load a preset (list in the preset menu) | MUSE window | done Muse.cpp:434 (Loads without asking when nothing would be lost.) |
| MU-11 | Per-preset edit (rename) dialog dialog_edit_dsp_preset | MUSE window | not exercised Muse.cpp:434 (Rename asks before replacing a preset; empty name is not accepted.) |
| MU-12 | Delete a preset | MUSE window | not exercised Muse.cpp:434 (Delete submenu) |
| MU-13 | Save preset as dialog_save_dsp_preset | MUSE window | not exercised Muse.cpp:434 (Save asks before replacing; empty name disables the button.) |
| MU-14 | Manage presets dialog_manage_dsp_presets | MUSE window | not exercised Muse.cpp:434 (Rename/Delete submenus cover it) |
| MU-15 | Apply changes | MUSE window | done Muse.cpp:632 |
| MU-16 | Settings menu menu_dsp_settings | MUSE window | done Muse.cpp:630 (in the general pane, no gear menu) |
| MU-17 | Automatically apply settings | MUSE window | done Muse.cpp:541 |
| MU-18 | Reset to default | MUSE window | done Muse.cpp:650 |
| MU-19 | Bypass all filters / restore | MUSE window | done Muse.cpp:629 |
| MU-20 | Filter list rows | MUSE window | different Muse.cpp (Names with check boxes instead of badge icons.) |
| MU-21 | Drag a filter row to reorder | MUSE window | different Muse.cpp (Move Up and Move Down instead of drag.) |
| MU-22 | Row menu menu_dsp_item: Move up / Move down | MUSE window | done Muse.cpp:665 |
| MU-23 | Enable/disable a whole filter | MUSE window | done Muse.cpp:663 |
| MU-24 | "Remove filter" | MUSE window | done Muse.cpp:665 |
| MU-25 | "Add filter" button and dialog_dsp_add_item | MUSE window | done Muse.cpp:486 (pop-up menu, no icons) |
| MU-26 | Add-filter type keys and labels | MUSE window | done Muse.cpp:530 (labels come from the backend) |
| MU-27 | Editor pane when a kind has no panel | MUSE window | not exercised Muse.cpp:658 (Intro shown for kinds without a panel.) |
| MU-30 | Explanation text | MUSE window: headroom | done Muse.cpp:665 |
| MU-31 | Headroom adjustment (dB) | MUSE window: headroom | done Muse.cpp:302 |
| MU-32 | Show clipping indicator | MUSE window: headroom | done Muse.cpp:302 |
| MU-33 | Mode dropdown | MUSE window: sample rate | done Muse.cpp:302 |
| MU-34 | DSD sample rate | MUSE window: sample rate | not exercised Muse.cpp:302 |
| MU-35 | Per-input-rate output table | MUSE window: sample rate | done Muse.cpp:758 |
| MU-36 | Conversion filter | MUSE window: sample rate | done Muse.cpp:302 |
| MU-37 | Sigma-Delta modulator and SDM gain | MUSE window: sample rate | not exercised Muse.cpp:302 |
| MU-38 | Parallelize modulator, native DSD processing | MUSE window: sample rate | not exercised Muse.cpp:302 |
| MU-39 | DSD to PCM filter and gain | MUSE window: sample rate | done Muse.cpp:302 |
| MU-40 | Explanation and link | MUSE window: crossfeed | done Muse.cpp:665 |
| MU-41 | Preset | MUSE window: crossfeed | done Muse.cpp:302 |
| MU-42 | Cut frequency and feed level | MUSE window: crossfeed | done Muse.cpp:302 |
| MU-43 | Description | MUSE window: speakers | done Muse.cpp:776 |
| MU-44 | Per-speaker rows | MUSE window: speakers | done Muse.cpp:786 (Invert phase only when supported.) |
| MU-45 | Invert phase for all channels | MUSE window: speakers | done Muse.cpp:302 |
| MU-46 | Description and current filter | MUSE window: convolution | done Muse.cpp:790 |
| MU-47 | Browse and upload a filter | MUSE window: convolution | not exercised Muse.cpp:800 |
| MU-48 | Clear the filter | MUSE window: convolution | done Muse.cpp:802 |
| MU-49 | Parse errors dialog dialog_convolution_parse_errors | MUSE window: convolution | not exercised Muse.cpp:545 (listed inline instead of a dialog) |
| MU-50 | Error key texts | MUSE window: convolution | not exercised Muse.cpp:545 (Upload errors are listed with file and line.) |
| MU-51 | Convolution on phone/tablet platforms | none | n/a (phones and tablets only) |
| MU-52 | Header, response graph, draggable band dots | MUSE window: parametric EQ | done Muse.cpp:663 (dots numbered, not coloured) |
| MU-53 | Zoom the graph | MUSE window: parametric EQ | done Muse.cpp:249 (Zoom In and Zoom Out buttons.) |
| MU-54 | Pre-gain slider | MUSE window: parametric EQ | different Muse.cpp (Number field instead of a vertical slider.) |
| MU-55 | Band selector menu menu_dsp_band_selector and Add band | MUSE window: parametric EQ | done Muse.cpp:287 (Add Band has a type menu; every band is listed; empty hint shown.) |
| MU-56 | Band options menu menu_band_options and remove confirm | MUSE window: parametric EQ | done Muse.cpp:278 (Remove Band asks first.) |
| MU-57 | Band type picker popup_filter_type_picker | MUSE window: parametric EQ | different Muse.cpp (Pop-up menu with the chosen type's description; no pictures.) |
| MU-58 | Band parameters | MUSE window: parametric EQ | different Muse.cpp (Number fields instead of sliders.) |
| MU-59 | "Save/load EQ" menu menu_parametric_equalizer | MUSE window: parametric EQ | not exercised Muse.cpp:807 (Save/load menu; saving an existing name asks.) |
| MU-60 | Expand/collapse the editor and Esc | MUSE window: parametric EQ | different Muse.cpp (The window resizes and zooms instead of an expand mode.) |
| MU-61 | Operation list and empty state | MUSE window: procedural EQ | done Muse.cpp:380 (different empty text) |
| MU-62 | Add operation new_menu_peq_add_filter | MUSE window: procedural EQ | done Muse.cpp:380 |
| MU-63 | Operation menu new_menu_peq_filter: Enable / Disable / Remove | MUSE window: procedural EQ | done Muse.cpp:430 |
| MU-64 | Drag an operation to reorder | MUSE window: procedural EQ | different Muse.cpp (Move Up and Move Down instead of drag.) |
| MU-65 | Parametric equalizer operation | MUSE window: procedural EQ | done Muse.cpp:382 |
| MU-66 | Generic IIR filter (sos) | MUSE window: procedural EQ | done Muse.cpp:382 |
| MU-67 | Mix (remix) rules | MUSE window: procedural EQ | done Muse.cpp:380 |
| MU-68 | Add mixing rule dialog_dsp_peq_add_mixing_rule | MUSE window: procedural EQ | done Muse.cpp:360 (Add Mixing Rule dialog.) |
| MU-69 | Delay operation | MUSE window: procedural EQ | done Muse.cpp:383 (Hidden delay channels follow Show all channels.) |
| MU-70 | Volume operation | MUSE window: procedural EQ | done Muse.cpp:394 |
| MU-71 | Invert phase and Mute channels operations, "Apply to channels:" | MUSE window: procedural EQ | done Muse.cpp:425 |
| MU-72 | Show all channels | MUSE window: procedural EQ | done Muse.cpp:380 (Show all channels applies to delay rows and channel boxes.) |
| MU-73 | Load the database when the editor opens | MUSE window: headphone EQ | different Muse.cpp (The logo is brand art; own line names the open headphone database.) |
| MU-74 | Browse vendors, products, presets | MUSE window: headphone EQ | different Muse.cpp (Manufacturer and Model pop-ups with preset rows and All Manufacturers.) |
| MU-75 | Search | MUSE window: headphone EQ | done Muse.cpp:668 (Search field with "No matches" text; clearing the field resets.) |
| MU-76 | Select a preset, selected card, update | MUSE window: headphone EQ | done Muse.cpp:675 (Selected preset with author, and Update.) |
| MU-77 | Clear selected preset | MUSE window: headphone EQ | done Muse.cpp:650 (Clear is enabled with a selected preset.) |
| MU-78 | Export to Parametric EQ dialog_ohd_export_to_parametric | MUSE window: headphone EQ | not exercised Muse.cpp:671 |
| MU-79 | Custom repo dialog_ohd_custom_url and Clear Custom Repo | MUSE window: headphone EQ | not exercised Muse.cpp:735 (Custom repository address field and Clear Custom Repository.) |
| MU-80 | Load status and errors | MUSE window: headphone EQ | not exercised Muse.cpp:658 |
| MU-81 | Attribution | MUSE window: headphone EQ | done Muse.cpp:716 ("Preset created by" and "Distributed by OPRA from Roon".) |
| MU-82 | Audeze presets list | none | excluded (Roon's Audeze product pictures, client artwork) |
| MU-83 | Audeze "Customize": mix and filter type | MUSE window: Audeze, Radiance, Sonarworks | done Muse.cpp:302 (generic controls; option descriptions not shown) |
| MU-84 | Audeze room emulation | MUSE window: Audeze, Radiance, Sonarworks | not exercised Muse.cpp:302 |
| MU-85 | Sonarworks | MUSE window: Audeze, Radiance, Sonarworks | not exercised Muse.cpp:741 |
| MU-86 | Radiance (room correction) | MUSE window: Audeze, Radiance, Sonarworks | not exercised Muse.cpp:754 |

## Settings

| ID | Feature | Where | Status |
|---|---|---|---|
| ST-01 | Tab menu and tab order | Preferences | done Preferences.cpp:832 (Keyboard Shortcuts is in Help) |
| ST-02 | Open Settings with Ctrl+, | Preferences | different App.cpp (Preferences is Command-; on purpose, as the interface spec lists it (docs/macos9-ui.md:128).) |
| ST-03 | Quill API tab | none | n/a (dev/test) |
| ST-04 | Bits, Dev and Drops tabs | none | n/a (dev/test) |
| ST-05 | Account tab | none | excluded |
| ST-10 | Server card and Disconnect | Preferences: General | done Preferences.cpp:116 (Server name and Disconnect; IP in About. Server picture is product art.) |
| ST-11 | "Signed in as", My Roon account link, log out | Preferences: General | done Preferences.cpp:317 |
| ST-12 | Language dropdown and "Help translate Roon" | none | n/a (Loom has one language; nothing to switch) |
| ST-13 | Always show the sidebar | Preferences: General | done App.cpp:756 |
| ST-14 | Show playlists in the sidebar | Preferences: General | done Preferences.cpp:167 ("Show playlists in the list at the left".) |
| ST-15 | Customize album display (entry) | Preferences: General | done Preferences.cpp:143 |
| ST-16 | Allow for more covers and photos | Preferences: General | done Preferences.cpp:134 |
| ST-17 | Show hidden tracks and albums, with help popup | Preferences: General | done Preferences.cpp:118 (Switch with explanation of duplicates and hidden items.) |
| ST-18 | Folder browser shows cover art when available | Preferences: General | done Browser.cpp:181 |
| ST-19 | Show composer credits | Preferences: General | done Pages.cpp:768 (Composer credits level is applied to track lines.) |
| ST-20 | Show Essentials for all artists | Preferences: General | done Preferences.cpp:124 (Count of hidden artists shown with the button.) |
| ST-21 | Languages for artist and album names | Preferences: General | done Preferences.cpp:131 (Move Up/Down instead of drag) |
| ST-22 | Editorial sources | Preferences: General | done Preferences.cpp:131 |
| ST-23 | dialog_metadata_localization_preferences | Preferences: General | different Preferences.cpp (Move Up and Move Down instead of drag.) |
| ST-24 | dialog_metadata_content_preferences | Preferences: General | different Preferences.cpp (Move Up and Move Down instead of drag.) |
| ST-25 | Album page preferences: track numbers, playlist links, track tag links | Preferences: General | done Pages.cpp:797 (Track numbers, playlist and tag lines on the album page.) |
| ST-26 | Show library counts for recordings | Preferences: General | done Pages.cpp:794 (Recording counts follow the setting.) |
| ST-27 | Artist page preferences: Essentials | Preferences: General | done Preferences.cpp:122 |
| ST-28 | Show Drops creation suggestions | Preferences: General | done Preferences.cpp:155 |
| ST-29 | Browser sort preferences | Preferences: General | done Preferences.cpp:160 |
| ST-30 | Listen Later preferences: Show Listen Later on Home | Preferences: General | done Preferences.cpp:171 |
| ST-31 | Customize when items are marked as played | Preferences: General | done Preferences.cpp:178 (Offers only the choices the Server takes, including Never.) |
| ST-32 | Streaming content preferences: service preference | Preferences: General | done Preferences.cpp:182 |
| ST-33 | Prefer edited versions ("Clean") | Preferences: General | done Preferences.cpp:183 |
| ST-34 | MQA preference | Preferences: General | done Preferences.cpp:147 |
| ST-40 | Dialog with live preview | Preferences: album display | different Preferences.cpp (Check boxes without a preview tile.) |
| ST-41 | Listen later, favorite and banned badges | Preferences: album display | done Pages.cpp:385 (Listen Later, favorite and banned in the cover note.) |
| ST-42 | Pick badge and rating | Preferences: album display | done Pages.cpp:379 (Pick and rating stars in the cover note.) |
| ST-43 | In library, TIDAL, explicit and compilation badges | Preferences: album display | done Pages.cpp:393 (In library, TIDAL, explicit and compilation in the cover note.) |
| ST-44 | Qobuz, KKBOX, nugs and MQA badges | Preferences: album display | done Pages.cpp:388 (in the cover note; seen with MQA, the other services have no account here) |
| ST-45 | Live and bootleg badges | Preferences: album display | done Pages.cpp:388 (Live and Bootleg in the cover note.) |
| ST-46 | Album format and dynamic range | Preferences: album display | done Pages.cpp:389 (Format with dynamic range in the cover note.) |
| ST-47 | Album version | Preferences: album display | done Pages.cpp:397 (Version in the cover note.) |
| ST-50 | Folders list | Preferences: Storage | done Preferences.cpp:201 |
| ST-51 | Row status lines | Preferences: Storage | done Preferences.cpp:227 (Status, counts and offline sentences; Edit button.) |
| ST-52 | iTunes Libraries (legacy) section | Preferences: Storage | not exercised Preferences.cpp:238 |
| ST-53 | Location menu | Preferences: Storage | done Preferences.cpp:228 |
| ST-54 | Remove folder confirmation | Preferences: Storage | not exercised Preferences.cpp:230 |
| ST-55 | Add folder | Preferences: Storage | not exercised Preferences.cpp:201 |
| ST-56 | dialog_edit_location (Add / Edit storage location) | Preferences: Storage | done Library.cpp:185 (Choose button changes the folder when editing.) |
| ST-57 | Ignored paths | Preferences: Storage | done Library.cpp:185 (Several patterns separated by semicolons.) |
| ST-58 | Automatic rescan interval and Schedule | Preferences: Storage | not exercised Library.cpp:172 (Rescan interval and schedule for network shares only.) |
| ST-59 | Folder chooser | Preferences: Storage | different Library.cpp (Folders-only list with Up button and path; Add Network Share is in Storage.) |
| ST-60 | New folder | Preferences: Storage | not exercised Library.cpp:106 (errors come as backend messages) |
| ST-61 | win_confirm_legacy_itunes_remove | Preferences: Storage | not exercised Preferences.cpp ("I understand" check box.) |
| ST-62 | Add network share | Preferences: Storage | done Library.cpp:223 |
| ST-63 | dialog_settings_folders (Folders dialog from the importer) | Preferences: Storage | done Transfer.cpp:105 (Open Preferences goes to Storage.) |
| ST-64 | Add music dialog | Preferences: Storage | done Transfer.cpp:118 (Storage button adds a folder.) |
| ST-65 | Import location picker | Preferences: Storage | done Transfer.cpp:119 (Storage button adds a location.) |
| ST-66 | popup_filesystementry | none | n/a (nothing in Roon 2.75 opens it) |
| ST-70 | Service status lists | Preferences: Services | done Preferences.cpp:286 |
| ST-71 | Sign in / sign out / edit account of a service | Preferences: Services | not exercised Library.cpp:752 |
| ST-72 | Streaming quality and "Sync library now" (inside the account dialog) | Preferences: Services | not exercised Preferences.cpp:287 |
| ST-73 | Scrobble tracks from Live Radio | Preferences: Services | done Preferences.cpp:292 |
| ST-80 | Accept connections from remotes | Preferences: Setup | not exercised Preferences.cpp:329 |
| ST-81 | Find Roon OS | Preferences: Setup | done Preferences.cpp:344 (Name or model, version, serial, Open button, Searching state.) |
| ST-82 | Server name | Preferences: Setup | done Preferences.cpp:324 |
| ST-83 | Keep screen awake | none | n/a (phones and tablets only) |
| ST-84 | Theme | none | n/a (the Appearance control panel) |
| ST-85 | Text size | none | n/a (the Appearance control panel's Fonts) |
| ST-86 | macOS media key support | none | n/a (Mac OS X only) |
| ST-87 | Hide mouse pointer | none | n/a (a pointer that hides itself is not a Mac OS 9 habit outside typing, where the system does it) |
| ST-88 | Enable on-screen keyboard | none | n/a (phones and tablets only) |
| ST-89 | Show hover tooltips | none | n/a (Help > Show Balloons) |
| ST-90 | Lock Screen controls | none | n/a (iOS only) |
| ST-91 | Roon Radio notifications | Preferences: Setup | done Preferences.cpp:353 |
| ST-92 | Clear image cache | Preferences: Setup | different (The picture cache is memory only, so there is nothing to clear.) |
| ST-93 | Enable Squeezebox support | Preferences: Setup | not exercised Preferences.cpp:330 |
| ST-94 | HQPlayer | Preferences: Setup | not exercised Preferences.cpp:332 (HQPlayer description.) |
| ST-95 | Subnet for Linn streaming | Preferences: Setup | not exercised Preferences.cpp:337 |
| ST-96 | Enable local RAATServer | Preferences: Audio, Zone menu | done Devices.cpp:345 ("Let Roon play on this Mac") |
| ST-100 | Intro | Preferences: Roon ARC | done Preferences.cpp:362 |
| ST-101 | Status block | Preferences: Roon ARC | done Preferences.cpp:362 |
| ST-102 | Tailscale remote access | Preferences: Roon ARC | not exercised Preferences.cpp:391 |
| ST-103 | Perform Connectivity Test | Preferences: Roon ARC | not exercised Preferences.cpp:373 |
| ST-104 | Diagnostics for support | Preferences: Roon ARC | not exercised Preferences.cpp:408 |
| ST-105 | Listening port, Reset, advanced | Preferences: Roon ARC | not exercised Preferences.cpp:375 (Hostname, MAC, IPv6 and IPv4.) |
| ST-106 | dialog_roon_mobile_confirm_deauthorize | none | n/a (nothing in Roon 2.75 opens it) |
| ST-110 | Profile list and select | Preferences: Profiles | done Preferences.cpp:459 |
| ST-111 | New profile | Preferences: Profiles | done Preferences.cpp:405 (Birth date explanation and validation.) |
| ST-112 | Edit profile | Preferences: Profiles | done Preferences.cpp:405 (Picture add and remove; Last.fm and ListenBrainz are under Services.) |
| ST-113 | Delete profile | Preferences: Profiles | not exercised Preferences.cpp (Full warning, cannot be undone.) |
| ST-120 | Play actions pane | Preferences: Play Actions | done Preferences.cpp:468 |
| ST-121 | Customize popup: toggle, reorder, one-click | Preferences: Play Actions | different Preferences.cpp (Move Up and Move Down; help says which is in the menu.) |
| ST-122 | Reset to default | Preferences: Play Actions | done Preferences.cpp:86 (Defaults button) |
| ST-123 | Where the saved list is used | Preferences: Play Actions | done Pages.cpp:718 |
| ST-130 | Library pane rows | Preferences: Library | done Preferences.cpp:629 (Genre Mappings hint when file genres are off.) |
| ST-131 | Import settings page | Preferences: Library | done Library.cpp:277 |
| ST-132 | Un-merge artists | Preferences: Library | different Preferences.cpp (Filterable two-column list without pictures.) |
| ST-133 | Un-merge compositions | Preferences: Library | different Preferences.cpp (Filterable two-column list without covers.) |
| ST-134 | Genre mappings page | Preferences: Library | not exercised Library.cpp:361 |
| ST-135 | Edit genre mapping | Preferences: Library | not exercised Library.cpp:364 |
| ST-136 | Skipped files page | Preferences: Library | done Library.cpp:409 (Explanation of skipped and unlisted files.) |
| ST-137 | Skipped path location popup | Preferences: Library | not exercised Library.cpp:413 (alert with storage, path and reason) |
| ST-138 | Library maintenance | Preferences: Library | not exercised Preferences.cpp:553 (Three checked kinds with counts.) |
| ST-139 | Background audio analysis speed | Preferences: Library | done Preferences.cpp:654 |
| ST-140 | Background Audio Analysis mode dialog | Preferences: Library | not exercised Preferences.cpp:658 (one pop-up with Scheduled among the speeds) |
| ST-141 | On-demand audio analysis speed | Preferences: Library | done Preferences.cpp:669 |
| ST-142 | Background Work row and schedule dialog | Preferences: Library | not exercised Preferences.cpp:587 (Disable switch, four hour check, Defaults and stale warning.) |
| ST-150 | Audio tab | Preferences: Audio | done Preferences.cpp:840 |
| ST-160 | Display cards | Preferences: Displays | done Devices.cpp:423 |
| ST-161 | Display menu | Preferences: Displays | not exercised Devices.cpp:412 |
| ST-162 | Web display | Preferences: Displays | done Devices.cpp:423 (Explanation and "address is on the Clipboard" message.) |
| ST-170 | Backups pane and warning | Preferences: Backups | done Preferences.cpp:709 |
| ST-171 | Scheduled backups dialog | Preferences: Backups | done Preferences.cpp:580 (Schedules show status and explanation.) |
| ST-172 | Schedule menu | Preferences: Backups | not exercised Preferences.cpp:728 (Restore or Clean for a schedule.) |
| ST-173 | Backup status | Preferences: Backups | done Preferences.cpp:700 (Friendly state, failure and last success lines.) |
| ST-174 | Backup now (manual) | Preferences: Backups | not exercised Preferences.cpp:727 (Warns that playback stops.) |
| ST-175 | Add or edit a schedule | Preferences: Backups | done Library.cpp:487 (Remove is on the list instead of a Delete button) |
| ST-176 | Remove schedule | Preferences: Backups | not exercised Preferences.cpp |
| ST-177 | Find backups: list, restore, delete | Preferences: Backups | not exercised Library.cpp:575 (Server, date and description columns.) |
| ST-178 | Delete backup progress | Preferences: Backups | not exercised Library.cpp |
| ST-179 | Restore progress window | Preferences: Backups | not exercised Library.cpp (dialog, not full screen) |
| ST-180 | Backup in progress window | Preferences: Backups | different Preferences.cpp (Snapshotting text is a status line in the panel, not a window.) |
| ST-181 | Dropbox authentication code | Preferences: Backups | not exercised Library.cpp (service sign-in form) |
| ST-182 | Backup migration reminder | none | excluded (only shown after a Roon account sign-in) |
| ST-190 | Extension list and actions | Preferences: Extensions | done Preferences.cpp:757 |
| ST-191 | Discovered extensions header and empty state | Preferences: Extensions | done Preferences.cpp:755 |
| ST-192 | Auto-approve Loom and DMS (Loom only) | none | n/a (that desktop's plugin) |
| ST-193 | Authorizations dialog | Preferences: Extensions | done Library.cpp:610 |
| ST-194 | Extension settings dialog | Preferences: Extensions | different Library.cpp (Groups are shown open under headings instead of collapsing.) |
| ST-200 | Version and change-log line | Preferences: About | done Preferences.cpp:774 |
| ST-201 | Update status, check, install, relaunch | Preferences: About | not exercised Preferences.cpp:796 |
| ST-202 | Update mode popup | Preferences: About | done Preferences.cpp:341 (The three update modes with correct values.) |
| ST-203 | Device info popup | Preferences: About | different Library.cpp (OS version is in the System column of Choose a Roon Server, not in About.) |
| ST-204 | Roon Bridge cards | Preferences: About | done Preferences.cpp:798 |
| ST-205 | Link tiles to Roon's sites | none | excluded (Roon identity: marketing / legal) |
| ST-206 | Privacy policy and Terms and conditions | none | excluded (Roon identity: marketing / legal) |
| ST-207 | Copyright info | none | excluded (Roon identity: marketing / legal) |
| ST-208 | The Team | none | excluded (Roon Labs' team list: Loom shows its own credits) |
| ST-209 | Software serial and developer unlock | none | n/a (dev/test) |
| ST-210 | Keyboard shortcuts list | Help > Keyboard Shortcuts | done App.cpp:292 (made from the menus) |
| ST-220 | Settings help | none | excluded (Roon identity: marketing / legal) |
| ST-221 | Playlist folder delete | Preferences | not exercised PageBar.cpp (Counts and "permanently deleted" warning.) |
| ST-222 | Live Radio "Add station" chooser | Preferences | different PageBar.cpp (Add Station and Browse Live Radio are two buttons instead of a chooser.) |

## Item menus, selection bar, editors, pickers, export, share, delete

| ID | Feature | Where | Status |
|---|---|---|---|
| ED-001 | Header and heart | Item menu, contextual menu | different ItemMenu.cpp (Menus instead of pop-overs: no cover or title header; Favorite is a menu item.) |
| ED-002 | Menu for several items (selection) | Item menu, contextual menu | done ItemMenu.cpp:216 |
| ED-003 | Quick tile: Add to library / Remove from library | Item menu, contextual menu | not exercised ItemMenu.cpp:272 |
| ED-004 | Quick tile: Add to playlist | Item menu, contextual menu | done ItemMenu.cpp:283 |
| ED-005 | Quick tile: Add to / Remove from Listen Later (or Add to tag) | Item menu, contextual menu | not exercised ItemMenu.cpp:272 |
| ED-006 | Entry addTag "Add to tag" (#1 and #33) | Item menu, contextual menu | done ItemMenu.cpp:76 |
| ED-007 | Entry shareLink "Share..." (#2) | Item menu, contextual menu | done ItemMenu.cpp:110 |
| ED-008 | Entry removeFromTag "Remove from tag" (#3) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-009 | Entry removeFromPlaylist "Remove from playlist" (#4) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-010 | Entry lyrics "View lyrics..." (#5) | Item menu, contextual menu | done ItemMenu.cpp:70 (backend call, sheet at Sheets.cpp:57) |
| ED-011 | Entry credits "View credits..." (#6) | Item menu, contextual menu | done ItemMenu.cpp:70 (backend call, sheet at Sheets.cpp:72) |
| ED-012 | Entry goAlbum "Go to album" / "Go to show" (#7) | Item menu, contextual menu | done ItemMenu.cpp:83 |
| ED-013 | Entry goArtist "Go to <name>" (#8) | Item menu, contextual menu | done ItemMenu.cpp:289 |
| ED-014 | Entry goComposer "Go to composer" (#9) | Item menu, contextual menu | not exercised ItemMenu.cpp:85 |
| ED-015 | Entry goPerformer "Go to performer" (#10) | Item menu, contextual menu | not exercised ItemMenu.cpp:85 |
| ED-016 | Entry goWork "Go to composition" (#11) | Item menu, contextual menu | done ItemMenu.cpp:87 |
| ED-017 | Entry fileInfo "View file info..." / TIDAL / Qobuz / KKBOX (#12) | Item menu, contextual menu | done Sheets.cpp:93 (sheet at Sheets.cpp:61) |
| ED-018 | Entry share "Share..." (#13) | Item menu, contextual menu | not exercised ItemMenu.cpp:110 |
| ED-019 | Entry contributeEssentials "Contribute Essentials" (#14) | none | excluded (Roon identity: Drops contribution) |
| ED-020 | Entry export "Export..." (#15) | Item menu, contextual menu | not exercised Transfer.cpp:76 |
| ED-021 | Entry goFolder "Go to folder..." (#16) | Item menu, contextual menu | done ItemMenu.cpp:116 |
| ED-022 | Entry viewTracks "View tracks in library" (#17) | Item menu, contextual menu | done ItemMenu.cpp:89 |
| ED-023 | Entry viewAlbums "View albums in library" (#18) | Item menu, contextual menu | done ItemMenu.cpp:89 |
| ED-024 | Entry edit "Edit..." (#19) | Item menu, contextual menu | done ItemMenu.cpp:91 |
| ED-025 | Entry improveImage "Improve this artist image..." (#20) | none | excluded (Roon identity: Art Director, a Roon service) |
| ED-026 | Entry hideEssentials "Hide Essentials for this artist" (#21) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-027 | Entry showEssentials "Show Essentials for this artist" (#22) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-028 | Entry deleteTag "Delete tag" (#23) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-029 | Entry reportJunk "Report Junk Content" (#24) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-030 | Entry move "Move..." (#25) | Item menu, contextual menu | done Editors.cpp:1584 (Move… works.) |
| ED-031 | Entry copy "Copy..." (#26) | Item menu, contextual menu | done Editors.cpp:1522 (Copy asks name and folder.) |
| ED-032 | Entry saveLocal "Save a local copy" (#27) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-033 | Entry saveMix "Save daily mix" (#28) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-034 | Entry deletePlaylist "Delete playlist" (#29) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-035 | Entry removeQueue "Remove from queue" (#30) | Item menu, contextual menu | done ItemMenu.cpp:70 |
| ED-036 | Entry dismiss "Dismiss from this list" (#31) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-037 | Entries ban / unban "Ban this track" / "Unban this ..." (#32) | Item menu, contextual menu | not exercised ItemMenu.cpp:70 |
| ED-038 | Queue header ⋮ entries (queue picker, tag, export) | Item menu, contextual menu | done Queue.cpp:346 (Add to Playlist, Add to Tag and Export for upcoming or played.) |
| ED-039 | Queue ⋮ radio switches and debug id (phone layout) | Item menu, contextual menu | not exercised Queue.cpp:305 (in the desktop Roon Radio submenu) |
| ED-040 | Bar shell: count, clear, Escape | Item menu, status line | done App.cpp:731 (Count in status line; Select None is Shift-Command-A.) |
| ED-041 | Count drop-down "Select all" / "Select none" | Item menu, status line | done Grid.cpp:76 (also Grid.cpp:326 and Browser.cpp:774 (whole query)) |
| ED-042 | Play split button and its menu | Item menu, status line | done ItemMenu.cpp:244 |
| ED-043 | Bar ⋯ button | Item menu, status line | done ItemMenu.cpp:272 |
| ED-044 | Surface: My Albums | Item menu, status line | done ItemMenu.cpp:302 |
| ED-045 | Surface: My Tracks | Item menu, status line | done Browser.cpp:1106 |
| ED-046 | Surface: album track list | Item menu, status line | done Browser.cpp:1106 (Selection menu offers the track actions; Select All works on the album.) |
| ED-047 | Surfaces: Artists / Composers / Compositions / Playlists / Tags browsers | Item menu, status line | done Browser.cpp:1106 |
| ED-048 | Merge button text and visibility | Item menu, status line | done AlbumParts.cpp:333 |
| ED-049 | Merge on a composer page's compositions | Item menu, status line | done AlbumParts.cpp:335 |
| ED-050 | Surface: playlist page Remove button | Item menu, status line | not exercised PageBar.cpp:510 |
| ED-051 | Surface: Playlists browser Delete button | Item menu, status line | not exercised ItemMenu.cpp:70 |
| ED-052 | Surface: Tags browser Delete button | Item menu, status line | not exercised ItemMenu.cpp:70 |
| ED-053 | Surface: History (Edit button, kind of items) | Item menu, status line | done PageBar.cpp:457 |
| ED-054 | Library folder browser: selection bar | Item menu, status line | done Browser.cpp:1106 (Counts tracks inside chosen folders.) |
| ED-055 | Queue and bookmarks bars | none | n/a (the Queue and Bookmarks windows) |
| ED-056 | Delete summary | Delete alert | not exercised Sheets.cpp:196 |
| ED-057 | "View items" | Delete alert | not exercised Sheets.cpp:239 (Select All and None, kind and source; file information is in the Item menu.) |
| ED-058 | Confirmation | Delete alert | not exercised Sheets.cpp:239 (Per-kind sections with their own ticks.) |
| ED-059 | Result | Delete alert | not exercised Sheets.cpp:306 (iTunes message and failed list.) |
| ED-060 | Delete entry points | Delete alert | not exercised Editors.cpp:461 |
| ED-061 | Confirm: delete playlists | Delete alert | not exercised ItemMenu.cpp:70 (Cannot be undone text.) |
| ED-062 | Confirm: delete tags | Delete alert | not exercised ItemMenu.cpp:70 |
| ED-063 | Album editor shell: tabs, Save, Cancel, leave guard | Album editor | done Editors.cpp:795 (Unsaved changes ask before closing.) |
| ED-064 | Options: identify album | Album editor | not exercised Editors.cpp:467 |
| ED-065 | Options: "Missing or extra tracks" | Album editor | not exercised Editors.cpp:468 |
| ED-066 | Options: "Merge albums" | Album editor | done Editors.cpp:486 |
| ED-067 | Options: "Group alternate versions" | Album editor | done Editors.cpp:484 (Versions open after grouping.) |
| ED-068 | Options: "Hide albums" / "Unhide albums" | Album editor | not exercised Editors.cpp:458 |
| ED-069 | Options: Rescan albums | Album editor | not exercised Editors.cpp:464 |
| ED-070 | Options: Re-identify albums | Album editor | not exercised Editors.cpp:464 |
| ED-071 | Options: Re-analyze albums | Album editor | not exercised Editors.cpp:464 |
| ED-072 | Options: Delete albums | Album editor | done Editors.cpp:497 |
| ED-073 | Preferences tab (albums) | Album editor | done Editors.cpp:649 |
| ED-074 | Layered field component (every Edit field) | Album editor | done Editors.cpp:222 (Source menu checks the current source.) |
| ED-075 | Album field: Title | Album editor | done Editors.cpp:657 |
| ED-076 | Album field: Album artist | Album editor | done Editors.cpp:657 (generic field from the backend) |
| ED-077 | Album field: Primary artist links | Album editor | done Editors.cpp:328 (Multi editor removes primary artist links.) |
| ED-078 | Album field: Version | Album editor | done Editors.cpp:657 |
| ED-079 | Album field: Album type | Album editor | done Editors.cpp:657 |
| ED-080 | Album field: Genres | Album editor | n/a (no effect with an English interface) |
| ED-081 | Album field: Labels | Album editor | done Editors.cpp:589 (Label picker with filter.) |
| ED-082 | Album fields: Release country, Product code, Catalog number | Album editor | done Editors.cpp:275 (Choose Country… picker.) |
| ED-083 | Album fields: Release date, Original release date | Album editor | done Editors.cpp:275 (one text field with a format hint) |
| ED-084 | Album fields: Recording start date, Recording end date | Album editor | done Editors.cpp:275 |
| ED-085 | Album field: Credits | Album editor | done Editors.cpp:328 |
| ED-086 | Album flags: Live, Pick, Contains explicit lyrics, Bootleg, Compilation | Album editor | done Editors.cpp:738 |
| ED-087 | Album field: Multi-part composition grouping | Album editor | done Editors.cpp:275 |
| ED-088 | Album field: Album artwork | Album editor | done Editors.cpp:241 (Artwork preview and No image.) |
| ED-089 | Album field: Disc metadata | Album editor | done Editors.cpp:426 |
| ED-090 | Revert edits button and confirm | Album editor | done Editors.cpp:514 |
| ED-091 | Help popup "Edit tracks" | Album editor | different Editors.cpp (One-time tips are left out.) |
| ED-092 | Revert albums dialog | Album editor | done Editors.cpp:508 (Confirms before reverting.) |
| ED-093 | Track editor shell and tabs | Track editor | done Editors.cpp:777 (Unsaved changes guard.) |
| ED-094 | Options: "Group tracks" (track grouping editor) | Track editor | done Editors.cpp:494 |
| ED-095 | Options: Hide tracks / Unhide tracks | Track editor | done Editors.cpp:461 |
| ED-096 | Options: Rescan / Re-identify / Re-analyze tracks | Track editor | done Editors.cpp:474 |
| ED-097 | Options: Delete tracks | Track editor | done Editors.cpp:497 |
| ED-098 | Preferences tab (tracks) | Track editor | done Editors.cpp:654 |
| ED-099 | Track fields: Title, Track number, Media number | Track editor | done Editors.cpp:525 |
| ED-100 | Track fields: Recording location, start date, end date | Track editor | done Editors.cpp:525 |
| ED-101 | Track flags: Live, Pick, Contains explicit lyrics | Track editor | done Editors.cpp:738 |
| ED-102 | Track field: Import date | Track editor | done Editors.cpp:559 (Import date from creation or modification date.) |
| ED-103 | Track field: Credits | Track editor | done Editors.cpp:589 |
| ED-104 | Revert tracks dialog | Track editor | done Editors.cpp:514 (Confirms before reverting.) |
| ED-105 | Multi track editor | Editors | done Editors.cpp:600 (Credits add and remove, file dates, differing values marked.) |
| ED-106 | Multi album editor | Editors | done Editors.cpp:589 (Adds and removes of genres, labels, credits and links.) |
| ED-107 | "Many" mode (1000 or more) | Editors | done Editors.cpp:681 |
| ED-108 | Performer / artist editor | Editors | done Editors.cpp:275 |
| ED-109 | Performer photo | Editors | done Editors.cpp:241 (Photo preview.) |
| ED-110 | Revert artist edits | Editors | done Editors.cpp:514 (Confirms before reverting.) |
| ED-111 | Composition editor | Editors | done Editors.cpp:275 (Multi composition editor adds and removes composers.) |
| ED-112 | Revert composition edits | Editors | done Editors.cpp:514 (Confirms before reverting.) |
| ED-113 | Genre editor | Editors | done Editors.cpp:1289 |
| ED-114 | Parent genre picker | Editors | done Editors.cpp:155 |
| ED-115 | Edit image dialog | Editors | done Editors.cpp:49 (File chooser or From an Address…; no drag-in.) |
| ED-116 | History editor | Editors | done Editors.cpp:1693 |
| ED-117 | Merge artists / composers | Editors | done AlbumParts.cpp:334 |
| ED-118 | Merge compositions | Editors | done AlbumParts.cpp:334 |
| ED-119 | File tags dialog | Editors | done Editors.cpp:32 (File tags window.) |
| ED-120 | Text editor dialog | Editors | done Editors.cpp:275 |
| ED-121 | Edit credits popup | Editors | done Editors.cpp:307 |
| ED-122 | Role picker | Editors | done Editors.cpp:148 |
| ED-123 | Create artist popup | Editors | done Editors.cpp:116 |
| ED-124 | Remove objects picker | Editors | done Editors.cpp:572 (Multi editor lists values to remove.) |
| ED-125 | Disc list | Editors | done Editors.cpp:417 |
| ED-126 | Disc editor | Editors | done Editors.cpp:424 |
| ED-127 | Identify disc | Editors | done Editors.cpp:833 |
| ED-128 | Tag picker | Tag and playlist pickers | done ItemMenu.cpp:76 (Profile and shared choice, filter; ticks apply at once.) |
| ED-129 | Create tag popup | Tag and playlist pickers | done ItemMenu.cpp:332 |
| ED-130 | Remove tag popup | Tag and playlist pickers | not exercised Pages.cpp:1075 (Remove Tag menu on album and composition tags.) |
| ED-131 | Playlist picker v1 | Tag and playlist pickers | done ItemMenu.cpp:514 |
| ED-132 | Playlist picker v2 | Tag and playlist pickers | done ItemMenu.cpp:445 |
| ED-133 | Create playlist popup | Tag and playlist pickers | done Editors.cpp:1552 |
| ED-134 | Duplicate tracks dialog (addmenu.broo:3816, dialog_playlist_duplicate_warning, slice D) | none | n/a (nothing in Roon 2.75 opens it) |
| ED-135 | Filter type picker | Tag and playlist pickers | done Muse.cpp:269 |
| ED-136 | Export card "Folder" | Export dialog, Activity window | done Transfer.cpp:76 |
| ED-137 | Export card "Soundiiz" | Export dialog, Activity window | n/a (another service's promotion) |
| ED-138 | Export card "Excel" | Export dialog, Activity window | done Transfer.cpp:88 |
| ED-139 | Export to folder | Export dialog, Activity window | done Transfer.cpp:68 |
| ED-140 | Exports list | Export dialog, Activity window | done Info.cpp:262 (No current exports text.) |
| ED-141 | Share-to popup | Share dialog | not exercised Sheets.cpp:383 (Copy Link and Email.) |
| ED-142 | Share link dialog | Share dialog | not exercised Sheets.cpp:383 (Share window with Copy Link and Email.) |
| ED-143 | Share error | Share dialog | not exercised App.cpp (No-access and region states shown.) |
| ED-144 | Share album card | none | excluded (Imgur upload under Roon's Imgur client id) |
| ED-145 | Share track card | none | excluded (Imgur upload under Roon's Imgur client id) |
| ED-146 | Share artist card | none | excluded (Imgur upload under Roon's Imgur client id) |
| ED-147 | Lyrics line picker | Share dialog | not exercised Extras.cpp:400 |
| ED-148 | Share rating popup | Share dialog | not exercised Extras.cpp:315 |
| ED-149 | Artist share pickers | Share dialog | done Extras.cpp:396 |
| ED-150 | Metadata wizard (identify album) | Identify dialog | done Editors.cpp:1024 |
| ED-151 | Track grouping editor | Identify dialog | not exercised Editors.cpp:1109 |
| ED-152 | Albumizer: add tracks | Identify dialog | not exercised Editors.cpp:952 |
| ED-153 | Albumizer: find missing tracks | Identify dialog | not exercised Editors.cpp:952 |
| ED-154 | Albumizer: merge discs | Identify dialog | done Editors.cpp:1202 |
| ED-155 | Albumizer: move tracks | Identify dialog | done Editors.cpp:1228 |
| ED-156 | Albumizer: confirm fix duplicates | Identify dialog | done Editors.cpp:1163 |
| ED-157 | Albumizer: renumber warning | Identify dialog | done Editors.cpp:1248 |

## What the Core gained up to 2.76

| ID | Feature | Where | Status |
|---|---|---|---|
| NC-01 | Continue Listening on Home, and its switch | Home, Preferences: General | not exercised Pages.cpp:2107 (the switch and the look of the block were seen, a session to go on with was not) |
| NC-02 | "Copy edits to another version" | Versions dialog | not exercised AlbumParts.cpp:277 (the test build refuses the call) |
| NC-03 | Disc metadata display | Import Settings, album editor, Sources | done Library.cpp:250 (Sources for several albums: Editors.cpp:657; saving is refused by the test build) |
| NC-04 | Library maintenance's album list and its export | Clean Up Library | done Preferences.cpp:577 (the export is refused by the test build) |
| NC-05 | Storage problems | Activity, Preferences: Storage | not exercised Preferences.cpp:230 (seen with made-up problems; Activity: Info.cpp:248) |
| NC-06 | Previews of an album's PDFs | Album page | different AlbumParts.cpp:197 (PDFs open from a menu by name; nothing on Mac OS 9 draws their first page) |
| NC-07 | "Set play count" | A track's menu | not exercised ItemMenu.cpp:71 (the test build refuses the call) |

## Loom's own

| Feature | Where | Status |
|---|---|---|
| Your Year On Record, with its pictures and music | Your Year On Record window | in the code YearOnRecord.cpp |
| Share on Mastodon and Bluesky, on every share dialog | none | n/a (cut from this port by Noa) |
| News about a new Loom version | none | n/a (the release feed is of Loom for Linux) |
| Album credits page | Album page | in the code Pages.cpp |
| Loom ARC | none | n/a (not in this port) |
| Dux Modular Shell's lyrics engine, its theme and its plugin | none | n/a (belongs to that desktop) |
| Loom's RAAT endpoint | Preferences: Audio, Zone menu | done Devices.cpp:345 (see macos9-output.md) |
