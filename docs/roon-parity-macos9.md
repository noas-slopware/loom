# Loom for Mac OS 9: Roon parity

Every row of `roon-parity.md` and where it lives in `macos9-ui.md`. Status: `planned`; `done <file:line>` when it was seen
working in QEMU against a real Core; `not exercised <file:line>` when the code is there but the test build refuses the call
(sign-ins, restores, deletions, Core settings); `n/a (<why>)`; `excluded` (Roon account and identity, as in
`roon-parity.md`). Loom's own extras are at the end.

## Shell: window, navigation, top bar, sidebar, alerts, connection, onboarding, keyboard

| ID | Feature | Where | Status |
|---|---|---|---|
| SH-01 | Window layout: sidebar + top bar + page + footer; sidebar shown permanently on large screens unless the setting always_show_sidebar is hide | Browser window | planned |
| SH-02 | Full screen toggle: F11 / Ctrl+Enter, sidebar "Enter full screen" / "Exit full screen", choosebroker "Toggle fullscreen mode" | none | n/a (Mac OS 9 has no full screen for applications; the zoom box) |
| SH-03 | Resolution warning when the window is smaller than the minimum | none | n/a (windows open no larger than the screen) |
| SH-04 | Burn-in banner and analytics debug overlay | none | n/a (dev/test) |
| SH-05 | Share link opens the shared page at startup | Browser window | planned |
| SH-06 | Back / forward history with Ctrl+Left / Ctrl+Right | Browser: Back and Forward, saved windows | planned |
| SH-07 | Page restore from a saved bookmark | Browser: Back and Forward, saved windows | planned |
| SH-08 | Loading / failed saved page | Browser: Back and Forward, saved windows | planned |
| SH-09 | Navigation stack survives restarts (per Core) | Browser: Back and Forward, saved windows | planned |
| SH-10 | Dialog / popup stack | Movable modal dialogs, one above another | planned |
| SH-11 | Generic confirmation window | Browser: Back and Forward, saved windows | planned |
| SH-12 | Busy spinner window | Browser: Back and Forward, saved windows | planned |
| SH-13 | Type-to-jump on browser pages | Menu bar keys, type to select | planned |
| SH-14 | Scroll keys on lists, grids and page grids | Tables, grids and pages: arrows, Page Up, Page Down, Home, End | planned |
| SH-15 | TAB / ANDROIDMENU: show or hide the sidebar | Menu bar keys, type to select | planned |
| SH-16 | Ctrl+B: add bookmark | Menu bar keys, type to select | planned |
| SH-17 | Ctrl+F / BROWSERSEARCH / ANDROIDSEARCH: open search | Menu bar keys, type to select | planned |
| SH-18 | Ctrl+E: queue page toggle | Menu bar keys, type to select | planned |
| SH-19 | Ctrl+S: now playing page toggle | Menu bar keys, type to select | planned |
| SH-20 | Ctrl+/: DSP page toggle and DSP settings of the first endpoint | Menu bar keys, type to select | planned |
| SH-21 | Ctrl+Y: History | Menu bar keys, type to select | planned |
| SH-22 | Ctrl+, : Settings | Menu bar keys, type to select | planned |
| SH-23 | Ctrl+I: edit the thing on the page | Menu bar keys, type to select | planned |
| SH-24 | Transport keys: SPACE / MEDIAPLAYPAUSE play-pause, MEDIAPLAY, MEDIAPAUSE, ^J / MEDIAPREVIOUSTRACK / MEDIAREVERSE previous, ^K / MEDIANEXTTRACK / ME... | Menu bar keys, type to select | planned |
| SH-25 | Hardware media keys and system volume keys | none | n/a (Mac OS 9 has no media keys an application can take) |
| SH-26 | Ctrl+Up / Ctrl+Down volume, Ctrl+M mute (+ volume feedback panel) | Menu bar keys, type to select | planned |
| SH-27 | Escape | Menu bar keys, type to select | planned |
| SH-28 | Back/forward keys (see SH-06) and mouse / gesture buttons | Menu bar keys, type to select | planned |
| SH-29 | Sidebar keys 1 to 9, 0, - and ? | Menu bar keys, type to select | planned |
| SH-30 | Keyboard shortcuts help | Menu bar keys, type to select | planned |
| SH-31 | Page filter key / and Focus key (listed in tooltips) | Menu bar keys, type to select | planned |
| SH-103 | Tooltips with key hints | Menu bar keys, type to select | planned |
| SH-32 | Top bar title: click scrolls the page to the top | Browser header | planned |
| SH-33 | Search icon and search popup with autocomplete | Browser header | planned |
| SH-34 | Back button | Browser header | planned |
| SH-35 | Forward button | Browser header | planned |
| SH-36 | Refresh button | Browser header | planned |
| SH-37 | Menu (hamburger) button | Browser header | planned |
| SH-38 | Share button on album and artist pages | Browser header | planned |
| SH-39 | Background work state icon (spinner, paused, alert, completed) | Browser header | planned |
| SH-40 | Notifications bell (Core messages) | Browser header | planned |
| SH-41 | Bookmarks button and menu | Browser header | planned |
| SH-42 | Add bookmark dialog | Browser header | planned |
| SH-43 | Manage bookmarks dialog | Browser header | planned |
| SH-44 | Rename bookmark dialog | Browser header | planned |
| SH-45 | Bookmark storage: shared with the Core | Browser header | planned |
| SH-46 | Profile button and profile popup | Browser header | planned |
| SH-47 | "Manage profiles" link in the profile popup | Browser header | planned |
| SH-48 | Account nag in the top bar | none | excluded |
| SH-49 | Sidebar header (logo) and "Back to app" | Source list | planned |
| SH-50 | Browse section: Home, Genres, streaming services, Live Radio, Listen Later, Tags, History | Source list | planned |
| SH-51 | My Library section | Source list | planned |
| SH-52 | Playlists in the sidebar: header link, list, sort menu, "New playlist..." | Source list | planned |
| SH-53 | Sidebar bottom bar: background work, bookmarks, notifications, settings, profile, "..." menu | Source list | planned |
| SH-54 | Sidebar "More" menu | Source list | planned |
| SH-55 | "New playlist" menu | Source list | planned |
| SH-56 | Support dialog | none | excluded (Roon identity: marketing / legal) |
| SH-57 | Sidebar dev rows | none | n/a (dev/test) |
| SH-58 | Sidebar auto-hide and Escape | Source list | planned |
| SH-59 | Playback and device alerts | Activity window, status line, alerts | planned |
| SH-60 | Notification bar | none | n/a (Roon 2.75 never shows it) |
| SH-61 | "Undo play" toast | Activity window, status line, alerts | planned |
| SH-62 | Added-to toasts: library, listen later, tag, playlist(s), folder, no tracks, improver, parametric EQ | Activity window, status line, alerts | planned |
| SH-63 | Streaming playlist sync and service limit toasts | Activity window, status line, alerts | planned |
| SH-64 | Alert bar | Activity window, status line, alerts | planned |
| SH-65 | Alert bar: service login and subscription errors | Activity window, status line, alerts | planned |
| SH-66 | Background work dialog | Activity window, status line, alerts | planned |
| SH-67 | Stale background work dialog | Activity window, status line, alerts | planned |
| SH-68 | Background work info popup | Activity window, status line, alerts | planned |
| SH-69 | Notifications popup | Activity window, status line, alerts | planned |
| SH-70 | Message hero | Activity window, status line, alerts | planned |
| SH-71 | Choose a Roon Server | Connect dialog, browser page while connecting | planned |
| SH-72 | Need help finding your Roon Server | Connect dialog, browser page while connecting | planned |
| SH-73 | Starting the local server | none | n/a (Loom never starts a server) |
| SH-74 | Waiting for the local server | Connect dialog, browser page while connecting | planned |
| SH-75 | Waiting for a remote server | Connect dialog, browser page while connecting | planned |
| SH-76 | Connection lost overlay | Connect dialog, browser page while connecting | planned |
| SH-77 | Library loading, database update and load failures | Connect dialog, browser page while connecting | planned |
| SH-78 | Corrupt database | Connect dialog, browser page while connecting | planned |
| SH-79 | Database storage unavailable | Connect dialog, browser page while connecting | planned |
| SH-80 | Folder setup wizard | First launch dialogs | planned |
| SH-81 | Audio device setup wizard | First launch dialogs | planned |
| SH-82 | New-onboarding test dialog | none | n/a (dev/test) |
| SH-83 | iOS lock screen warning | none | n/a (iOS only) |
| SH-84 | Drop files or folders on the window | Import dialog (drop on a window or the icon) | planned |
| SH-85 | Duplicate files found | Import dialog (drop on a window or the icon) | planned |
| SH-86 | Import location picker | Import dialog (drop on a window or the icon) | planned |
| SH-87 | Systray / taskbar labels | none | n/a (Mac OS 9 has no tray) |
| SH-88 | Other host labels | Apple menu, menu bar | planned |
| SH-89 | App menu entries "About" and "Help" (init.broo:338-348) | Apple menu, menu bar | planned |
| SH-90 | Album documents picker | Apple menu, menu bar | planned |
| SH-91 | Matter menu shells | none | n/a (system menus) |
| SH-92 | Connection and startup help links | none | excluded (Roon identity: marketing / legal) |
| SH-93 | Sidebar and support links | none | excluded (Roon identity: marketing / legal) |
| SH-94 | Alerts and messages | Balloon Help | planned |
| SH-95 | Storage and library help | none | excluded (Roon identity: marketing / legal) |
| SH-96 | Audio, DSP and zone help | none | excluded (Roon identity: marketing / legal) |
| SH-97 | Settings: mobile, about, legal, changelog | none | excluded (Roon identity: marketing / legal) |
| SH-98 | Metadata and art help | none | excluded (Roon identity: marketing / legal) |
| SH-99 | Account, trial and billing links | none | excluded |
| SH-100 | Roon account login, sign-up, nucleus activation, terms, license, membership | none | planned |
| SH-101 | Streaming and scrobbling service sign-in | none | planned |
| SH-102 | Dev and test windows | none | n/a (dev/test) |

## Home, Discover, Listen Later, History

| ID | Feature | Where | Status |
|---|---|---|---|
| HM-01 | Greeting | Home page | planned |
| HM-02 | Library count tiles | Home page | planned |
| HM-03 | Discover tile | Home page | planned |
| HM-04 | Recent activity card and Played / Added tabs | Home page | planned |
| HM-05 | Recent activity item kinds and actions | Home page | planned |
| HM-06 | Recent activity MORE (view all) | Home page | planned |
| HM-07 | Listen Later card on Home | Home page | planned |
| HM-08 | Listen Later card: view all | Home page | planned |
| HM-09 | Daily Picks hero | Home page | planned |
| HM-10 | Daily Picks box templates and reason lines | Home page | planned |
| HM-11 | Daily Picks paging | Home page | planned |
| HM-12 | Daily Picks view all | Home page | planned |
| HM-13 | Daily Picks day rollover | Home page | planned |
| HM-14 | Daily Picks debug lines | none | n/a (dev/test) |
| HM-15 | New releases for you card | Home page | planned |
| HM-16 | New releases sort dropdown | Home page | planned |
| HM-17 | New releases empty text | Home page | planned |
| HM-18 | New releases MORE | Home page | planned |
| HM-19 | Your Daily Mixes | Home page | planned |
| HM-20 | Daily mix tile: play and menu | Home page | planned |
| HM-21 | Playlists by Roon | Home page | planned |
| HM-22 | Recent listening card | Home page | planned |
| HM-23 | Calendar day / week click: listening details | Home page | planned |
| HM-24 | What you've been listening to: period dropdown | Home page | planned |
| HM-25 | Genres donut and legend | Home page | planned |
| HM-26 | Genre legend entries are links | Home page | planned |
| HM-27 | Your top artists card | Home page | planned |
| HM-28 | Your top releases card | Home page | planned |
| HM-29 | MORE on the three stats cards | Home page | planned |
| HM-30 | Radio card: Recent / Local | Home page | planned |
| HM-31 | Qobuz Playlists shelf | Home page | planned |
| HM-32 | TIDAL Playlists shelf | Home page | planned |
| HM-33 | Your recent artists | Home page | planned |
| HM-34 | Genres for you | Home page | planned |
| HM-35 | Recommended artists | Home page | planned |
| HM-36 | Featured covered performer | Home page | planned |
| HM-37 | Featured collaboration | Home page | planned |
| HM-38 | Dismiss from this list | Home page | planned |
| HM-39 | Home empty states | Home page | planned |
| HM-40 | "Needs an update" banner | none | n/a (Roon 2.75 never shows it) |
| HM-41 | Select Home cells | Home page | planned |
| HM-42 | Home reload triggers and scroll restore | Home page | planned |
| HM-43 | Home MORE page | Home page | planned |
| HM-44 | Service sign-up promos on an empty Home | none | excluded |
| HM-45 | Listening details dialog | Listening details dialog | planned |
| HM-46 | Top genres dialog | Listening details dialog | planned |
| HM-47 | Top artists dialog | Listening details dialog | planned |
| HM-48 | Top releases dialog | Listening details dialog | planned |
| HM-49 | Discover page and data | Discover page | planned |
| HM-50 | Box kinds and their captions | Discover page | planned |
| HM-51 | Discover box actions | Discover page | planned |
| HM-52 | "Unavailable" boxes | none | n/a (Roon 2.75 never shows it) |
| HM-53 | Discover empty state and Add Music | Discover page | planned |
| HM-54 | Discover reload (^R) | Discover page | planned |
| HM-55 | Version-incompatible banner | none | n/a (Roon 2.75 never shows it) |
| HM-56 | Discover view-all grid | none | n/a (design sample, no caller) |
| HM-57 | Explore genre view-all | Discover page, more | planned |
| HM-58 | Listen Later page header and counts | Listen Later page | planned |
| HM-59 | Listen Later empty states | Listen Later page | planned |
| HM-60 | Listen Later row | Listen Later page | planned |
| HM-61 | Page menu: Mark all as unplayed | Listen Later page | planned |
| HM-62 | Page menu: Clear all played | Listen Later page | planned |
| HM-63 | Page menu test entries | none | n/a (dev/test) |
| HM-64 | Played section marker and jumps | Listen Later page | planned |
| HM-65 | Filter box | Listen Later page | planned |
| HM-66 | Listen Later preferences dialog | Listen Later page | planned |
| HM-67 | Settings rows for Listen Later | Listen Later page | planned |
| HM-68 | Select items and bulk actions | Listen Later page | planned |
| HM-69 | Add to Listen Later (from items) | Listen Later page | planned |
| HM-70 | History page title and count | History table | planned |
| HM-71 | History columns | History table | planned |
| HM-72 | Relative play times | History table | planned |
| HM-73 | History row click | History table | planned |
| HM-74 | History row ⋯ menu | History table | planned |
| HM-75 | History filter | History table | planned |
| HM-76 | History select, select all, select none | History table | planned |
| HM-77 | History editor dialog | History table | planned |
| HM-78 | Delete plays | History table | planned |
| HM-79 | Move plays | History table | planned |

## Library browsers and Focus

| ID | Feature | Where | Status |
|---|---|---|---|
| LB-01 | Focus toggle | Browser header, second row | planned |
| LB-02 | Favorites heart | Browser header, second row | planned |
| LB-03 | Applied Focus chips | Browser header, second row | planned |
| LB-04 | Create Smart Playlist | Browser header, second row | planned |
| LB-05 | Sort dropdown and direction | Browser header, second row | planned |
| LB-06 | Text filter | Browser header, second row | planned |
| LB-07 | Empty results while narrowed | Browser header, second row | planned |
| LB-08 | Select all and none | Browser header, second row | planned |
| LB-09 | Type to jump (alpha navigation) | Browser header, second row | planned |
| LB-10 | Play everything in view (Loom addition) | Browser header, second row | planned |
| LB-11 | Column header menu | Focus dialog | planned |
| LB-12 | Pin a column | Focus dialog | planned |
| LB-13 | Panel paging and loading | Focus dialog | planned |
| LB-14 | Genres column | Focus dialog | planned |
| LB-15 | Release date column | Focus dialog | planned |
| LB-16 | Year range dialog | Focus dialog | planned |
| LB-17 | People, labels and places columns | Focus dialog | planned |
| LB-18 | Most played column | Focus dialog | planned |
| LB-19 | Played in the last column | Focus dialog | planned |
| LB-20 | Rating column | Focus dialog | planned |
| LB-21 | Added in the last column | Focus dialog | planned |
| LB-22 | Import-date dialog | Focus dialog | planned |
| LB-23 | Album type column | Focus dialog | planned |
| LB-24 | Other column | Focus dialog | planned |
| LB-25 | Format, Sample rate, Bit depth, Channel layout columns | Focus dialog | planned |
| LB-26 | List dialogs for people, places and genres | Focus dialog | planned |
| LB-27 | Inspector columns (Albums) | Focus dialog | planned |
| LB-28 | Number range popup | Focus dialog | planned |
| LB-29 | Tags picker | Focus dialog | planned |
| LB-30 | Focus state is remembered | Focus dialog | planned |
| LB-31 | Details-page mini focus | Focus dialog | planned |
| LB-32 | Title and counts | Albums grid and table | planned |
| LB-33 | Album grid (the only view mode) | Albums grid and table | planned |
| LB-34 | Sort options | Albums grid and table | planned |
| LB-35 | Random sort and "Randomize again" | Albums grid and table | planned |
| LB-36 | Random-sort launch tip | Albums grid and table | planned |
| LB-37 | Settings that reorder the list | none | n/a (the backend asks the Core again) |
| LB-38 | Offline storage and empty library | Albums grid and table | planned |
| LB-39 | Mini-focus and smart-playlist editor dialogs | Albums grid and table | planned |
| LB-40 | Title and counts | Artists grid and table | planned |
| LB-41 | Artist grid | Artists grid and table | planned |
| LB-42 | Sort options | Artists grid and table | planned |
| LB-43 | Focus columns on Artists | Artists grid and table | planned |
| LB-44 | Mini-focus dialog | Artists grid and table | planned |
| LB-45 | Artist ordering preference | none | n/a (the backend asks the Core again) |
| LB-46 | Title, count and classical switch | Composers grid and table | planned |
| LB-47 | Sort options | Composers grid and table | planned |
| LB-48 | Focus columns on Composers | Composers grid and table | planned |
| LB-49 | Empty states | Composers grid and table | planned |
| LB-50 | Mini-focus dialog | Composers grid and table | planned |
| LB-51 | Composer ordering preference | none | n/a (the backend asks the Core again) |
| LB-52 | Title and counts | Tracks table | planned |
| LB-53 | Table and default columns | Tracks table | planned |
| LB-54 | Column chooser (gear) | Tracks table | planned |
| LB-55 | Sort by header click | Tracks table | planned |
| LB-56 | Per-column text filters | Tracks table | planned |
| LB-57 | Resize columns | Tracks table | planned |
| LB-58 | Row contents and in-row actions | Tracks table | planned |
| LB-59 | Tracks Focus columns | Tracks table | planned |
| LB-60 | Track smart-playlist editor | Tracks table | planned |
| LB-61 | Phone track list | none | n/a (no phone layout) |
| LB-62 | Offline storage and empty library | Tracks table | planned |
| LB-63 | Type to jump and Select all | Tracks table | planned |
| LB-64 | Title, count and classical switch | Compositions table | planned |
| LB-65 | Table, columns and gear | Compositions table | planned |
| LB-66 | Sort by header click | Compositions table | planned |
| LB-67 | Per-column text filters | Compositions table | planned |
| LB-68 | Compositions Focus columns | Compositions table | planned |
| LB-69 | Work mini-focus dialog | Compositions table | planned |
| LB-70 | Phone composition list | none | n/a (no phone layout) |
| LB-71 | Title | Genres grid | planned |
| LB-72 | Tile grid | Genres grid | planned |
| LB-73 | Sort | Genres grid | planned |
| LB-74 | Text filter | Genres grid | planned |
| LB-75 | Empty and loading states | Genres grid | planned |
| LB-76 | Select all and none | Genres grid | planned |
| LB-77 | Qobuz genre menu | none | n/a (belongs to the Qobuz page's rows) |
| LB-78 | Header | Genre page | planned |
| LB-79 | Description | Genre page | planned |
| LB-80 | Library tiles | Genre page | planned |
| LB-81 | New releases, recommended | Genre page | planned |
| LB-82 | Top composers and notable compositions | Genre page | planned |
| LB-83 | Stations | Genre page | planned |
| LB-84 | Subgenres header and sort | Genre page | planned |
| LB-85 | Genre not found | Genre page | planned |
| LB-86 | Play genre (Loom addition) | Genre page | planned |
| LB-87 | Title and owner dropdown | Tags grid | planned |
| LB-88 | Sort | Tags grid | planned |
| LB-89 | Filter and "/" | Tags grid | planned |
| LB-90 | Tag grid and select | Tags grid | planned |
| LB-91 | Empty states | Tags grid | planned |
| LB-92 | New tag | Tags grid | planned |
| LB-93 | Title, folder name and counts | Playlists grid and table | planned |
| LB-94 | Folder tiles and navigation | Playlists grid and table | planned |
| LB-95 | Sort options | Playlists grid and table | planned |
| LB-96 | Filter | Playlists grid and table | planned |
| LB-97 | New menu | Playlists grid and table | planned |
| LB-98 | Folder menu | Playlists grid and table | planned |
| LB-99 | New or rename folder dialog | Playlists grid and table | planned |
| LB-100 | Delete folder dialog | Playlists grid and table | planned |
| LB-101 | Move folder dialog | Playlists grid and table | planned |
| LB-102 | Move or copy a playlist | Playlists grid and table | planned |
| LB-103 | Playlist rows | Playlists grid and table | planned |
| LB-104 | Empty and error states | Playlists grid and table | planned |
| LB-105 | Service-folder sign-in errors | Playlists grid and table | planned |
| LB-106 | Old playlist browser | none | n/a (the folder browser is used; no owner dropdown) |
| LB-107 | Pick the kind | New Smart Playlist dialog | planned |
| LB-108 | Name and create | New Smart Playlist dialog | planned |
| LB-109 | Edit an existing smart playlist's focus | New Smart Playlist dialog | planned |
| LB-110 | Details-page columns menu | New Smart Playlist dialog | planned |
| LB-111 | Top level: title and sections | Folders table | planned |
| LB-112 | Folder page header and breadcrumbs | Folders table | planned |
| LB-113 | Counts line | Folders table | planned |
| LB-114 | Filter | Folders table | planned |
| LB-115 | Sort options (list header / phone dropdown) | Folders table | planned |
| LB-116 | Column chooser | Folders table | planned |
| LB-117 | Row kinds | Folders table | planned |
| LB-118 | Skipped-file reasons | Folders table | planned |
| LB-119 | Open file and image viewer | Folders table | planned |
| LB-120 | Select, play and keys | Folders table | planned |
| LB-121 | Phone folder list | none | n/a (no phone layout) |
| LB-122 | Generic inspector dialog | Focus dialog | planned |
| LB-123 | Scrolling list shell | Focus dialog | planned |
| LB-124 | Page memory and bookmarks | Focus dialog | planned |

## Detail pages: album, artist, composition, tag, playlist, mix, label

| ID | Feature | Where | Status |
|---|---|---|---|
| DT-01 | Load, loading, error and deleted states | Album page | planned |
| DT-02 | Cover image, opens the image gallery | Album page | planned |
| DT-03 | Title, copy to clipboard | Album page | planned |
| DT-04 | Artist links and release date line | Album page | planned |
| DT-05 | Header play buttons | Album page | planned |
| DT-06 | "Add to Library" button | Album page | planned |
| DT-07 | Heart (favorite / ban) | Album page | planned |
| DT-08 | Listen later toggle | Album page | planned |
| DT-09 | "More" menu button | Album page | planned |
| DT-10 | Metadata block: Length, Type, Format, Dynamic range, Version, Released, Recorded, Added | Album page | planned |
| DT-11 | Rating stars and Pick badge | Album page | planned |
| DT-12 | Unidentified and Duplicate flags | Album page | planned |
| DT-13 | Images and PDFs links | Album page | planned |
| DT-14 | Review / show notes text | Album page | planned |
| DT-15 | Review source selector | Album page | planned |
| DT-16 | "Mentioned in this review" | Album page | planned |
| DT-17 | Genre and tag chips | Album page | planned |
| DT-18 | Tabs | Album page | planned |
| DT-19 | Track filter | Album page | planned |
| DT-20 | Focus panel (^G) | Album page | planned |
| DT-21 | Disc header and disc actions | Album page | planned |
| DT-22 | Track row: number, title, state marks | Album page | planned |
| DT-23 | Track credit info lines and playlists/tags | Album page | planned |
| DT-24 | Track row right side | Album page | planned |
| DT-25 | Track click, play from here, selection | Album page | planned |
| DT-26 | Scroll ruler and disc flag | Album page | planned |
| DT-27 | Credits tab | Album page | planned |
| DT-28 | Credit role click goes to the label browser | Album page | planned |
| DT-29 | Versions tab | Album page | planned |
| DT-30 | Library version row menu | Album page | planned |
| DT-31 | "View complete album on" banners | Album page | planned |
| DT-32 | Sections under the track list | Album page | planned |
| DT-33 | Quality, source and length labels | Album page | planned |
| DT-34 | album_performers_menu (artist chooser popup) | Album page | planned |
| DT-35 | Album gallery | Album page | planned |
| DT-36 | Full-screen image | Album page | planned |
| DT-37 | Image info popup | Album page | planned |
| DT-38 | Document picker | Album page | planned |
| DT-39 | Disc cover dialog | Album page | planned |
| DT-40 | Big image dialog | Album page | planned |
| DT-41 | Disc versions dialog | Album page | planned |
| DT-42 | Track credits window | Album page | planned |
| DT-43 | Track credits menu | Album page | planned |
| DT-44 | Credited-on listing dialog | Album page | planned |
| DT-45 | Rating menu | Album page | planned |
| DT-46 | Track info dialog | Album page | planned |
| DT-47 | Lyrics window | Album page | planned |
| DT-48 | Load, loading, error and deleted states | Artist page | planned |
| DT-49 | Photo header, name, native name | Artist page | planned |
| DT-50 | "Improve this photo" / "Add a photo" / photo credit | none | excluded (Roon identity: Art Director, a Roon service) |
| DT-51 | Header buttons: play, heart, listen later, More | Artist page | planned |
| DT-52 | Tabs | Artist page | planned |
| DT-53 | Biography | Artist page | planned |
| DT-54 | Facts: born, died, also known as, around the web, relatives | Artist page | planned |
| DT-55 | Genre and tag chips | Artist page | planned |
| DT-56 | Overview: albums in my library | Artist page | planned |
| DT-57 | Top tracks strip | Artist page | planned |
| DT-58 | Top tracks "view all" page | Artist page | planned |
| DT-59 | menu_artist_view_all | Artist page | planned |
| DT-60 | Recommended / latest / appearances albums | Artist page | planned |
| DT-61 | Featured collaboration and "Performing the music of" strips | Artist page | planned |
| DT-62 | People strips | Artist page | planned |
| DT-63 | "In their prime" | Artist page | planned |
| DT-64 | Composer: top performers, conductors, ensembles | Artist page | planned |
| DT-65 | Related artists | Artist page | planned |
| DT-66 | Concerts | Artist page | planned |
| DT-67 | Shows tab (nugs releases) | Artist page | planned |
| DT-68 | Discography tab: albums view | Artist page | planned |
| DT-69 | Discography tab: recordings view | Artist page | planned |
| DT-70 | Compositions tab | Artist page | planned |
| DT-71 | All albums page | Artist page | planned |
| DT-72 | All album versions page | none | n/a (nothing in Roon 2.75 opens it) |
| DT-73 | Generic view-all page | Artist page | planned |
| DT-74 | Other view-all pages | Artist page | planned |
| DT-75 | Essentials strip (Drops) | Artist page | planned |
| DT-76 | Hide / show Essentials | Artist page | planned |
| DT-77 | Essentials deck player | Artist page | planned |
| DT-78 | Card menu | Artist page | planned |
| DT-79 | Muted and retry overlays | Artist page | planned |
| DT-80 | Drops info dialog | Artist page | planned |
| DT-81 | Drops create dialog | none | excluded (Roon identity: Drops contribution) |
| DT-82 | Drops license report | none | n/a (a developer surface) |
| DT-83 | Drops web view PoC | none | n/a (dev/test) |
| DT-84 | Drops modal PoC | none | n/a (dev/test) |
| DT-85 | Drops lifecycle PoC | none | n/a (dev/test) |
| DT-86 | Artist picker popup | Artist page | planned |
| DT-87 | Performer bio selector | Artist page | planned |
| DT-88 | Load, loading and error states | Composition page | planned |
| DT-89 | Title, dates, composers, copy title | Composition page | planned |
| DT-90 | Recording count link and facts line | Composition page | planned |
| DT-91 | Header buttons: play, heart, More | Composition page | planned |
| DT-92 | Tags on the composition | Composition page | planned |
| DT-93 | Description, sources, parts | Composition page | planned |
| DT-94 | Top performers, conductors, ensembles | Composition page | planned |
| DT-95 | More of the same form | Composition page | planned |
| DT-96 | Recordings / albums list header | Composition page | planned |
| DT-97 | Recordings toolbar: view, sort, filters | Composition page | planned |
| DT-98 | Recording row | Composition page | planned |
| DT-99 | Albums list rows | Composition page | planned |
| DT-100 | Load and not-found state | Tag page | planned |
| DT-101 | Header: mosaic, name, counts | Tag page | planned |
| DT-102 | Header buttons: play and More | Tag page | planned |
| DT-103 | Items by kind | Tag page | planned |
| DT-104 | Filter | Tag page | planned |
| DT-105 | "View all" menu | Tag page | planned |
| DT-106 | Remove from tag, owner, empty states | Tag page | planned |
| DT-107 | Load, deleted and error states | Playlist page | planned |
| DT-108 | Cover (mosaic or custom image) | Playlist page | planned |
| DT-109 | Header: name, counts, length, service icon | Playlist page | planned |
| DT-110 | Folder link | Playlist page | planned |
| DT-111 | Header buttons: play, More | Playlist page | planned |
| DT-112 | Smart playlist summary and "Edit Focus" | Playlist page | planned |
| DT-113 | Playlist improver (button and dialog menu_playlist_improver) | Playlist page | planned |
| DT-114 | Improver overlay and save | Playlist page | planned |
| DT-115 | Track list columns and column menu | Playlist page | planned |
| DT-116 | Track row | Playlist page | planned |
| DT-117 | Play from here, row menu, remove from playlist | Playlist page | planned |
| DT-118 | Reorder by drag | Playlist page | planned |
| DT-119 | Playlist filter | Playlist page | planned |
| DT-120 | Edit playlist dialog | Playlist page | planned |
| DT-121 | Duplicate warning | Playlist page | planned |
| DT-122 | Editorial playlist layout | Playlist page | planned |
| DT-123 | Phone layout | none | n/a (no phone layout) |
| DT-124 | Open a mix, loading and error | Mix page | planned |
| DT-125 | Header: cover, name, description, counts | Mix page | planned |
| DT-126 | Play buttons | Mix page | planned |
| DT-127 | Save as playlist | Mix page | planned |
| DT-128 | Track list | Mix page | planned |
| DT-129 | Label page = album browser filtered by label | none | planned |
| DT-130 | Pinned title bar that scrolls to the top | Page view | planned |
| DT-131 | Focus value pickers used on detail pages | Page view | planned |

## Streaming services, Live Radio, Search

| ID | Feature | Where | Status |
|---|---|---|---|
| SV-01 | Tab bar | TIDAL page | planned |
| SV-02 | WHAT'S NEW shelves | TIDAL page | planned |
| SV-03 | EXPLORE: genre buttons | TIDAL page | planned |
| SV-04 | EXPLORE: mood buttons | TIDAL page | planned |
| SV-05 | EXPLORE shelves | TIDAL page | planned |
| SV-06 | PLAYLISTS tab | TIDAL page | planned |
| SV-07 | MY TIDAL COLLECTION (favourites) | TIDAL page | planned |
| SV-08 | Collection load failure text | TIDAL page | planned |
| SV-09 | Shelf header, "More", paging | TIDAL page | planned |
| SV-10 | Shelf load error | TIDAL page | planned |
| SV-11 | Hide empty shelves / loading line | TIDAL page | planned |
| SV-12 | Page-reload alert bar on load failure | TIDAL page | planned |
| SV-13 | Page state: tab, scroll position, reload | TIDAL page | planned |
| SV-14 | Settings button (account) | TIDAL page | planned |
| SV-15 | "Upgrade your TIDAL account." / "You aren't currently signed into TIDAL." | TIDAL page | planned |
| SV-16 | View-all page for albums / artists / playlists / mixes | TIDAL page, more | planned |
| SV-17 | View-all page for tracks | TIDAL page, more | planned |
| SV-18 | Keyboard select all / none on view pages | TIDAL page, more | planned |
| SV-19 | Genre page shelves | TIDAL genre page | planned |
| SV-20 | Mood page shelf | TIDAL genre page | planned |
| SV-21 | Genre / mood "More" pages | TIDAL genre page | planned |
| SV-22 | Tab bar | Qobuz page | planned |
| SV-23 | New releases shelves | Qobuz page | planned |
| SV-24 | Playlists tab shelves | Qobuz page | planned |
| SV-25 | Taste of Qobuz shelves | Qobuz page | planned |
| SV-26 | My Qobuz | Qobuz page | planned |
| SV-27 | "Genres:" filter row | Qobuz page | planned |
| SV-28 | Genre menu | Qobuz page | planned |
| SV-29 | Empty tab text | Qobuz page | planned |
| SV-30 | Settings / upgrade (account) | Qobuz page | planned |
| SV-31 | Qobuz view-all pages | Qobuz page, more | planned |
| SV-32 | Tab bar | KKBOX page | planned |
| SV-33 | FOR YOU shelves | KKBOX page | planned |
| SV-34 | PLAYLISTS shelves | KKBOX page | planned |
| SV-35 | MY LIBRARY shelves | KKBOX page | planned |
| SV-36 | KKBOX view-all pages | KKBOX page | planned |
| SV-37 | Settings / upgrade (account) | KKBOX page | planned |
| SV-38 | Tab bar | nugs page | planned |
| SV-39 | What's New shelves | nugs page | planned |
| SV-40 | Browse tab | nugs page | planned |
| SV-41 | My nugs | nugs page | planned |
| SV-42 | nugs view-all pages | nugs page | planned |
| SV-43 | Artists-by-year page | nugs page | planned |
| SV-44 | nugs tracks page | nugs page | planned |
| SV-45 | Songs-releases page | nugs page | planned |
| SV-46 | Venue-releases page | nugs page | planned |
| SV-47 | View-all nugs search results | nugs page | planned |
| SV-48 | nugs sign-in text and settings (account) | nugs page | planned |
| SV-49 | Page and loads | Live Radio page | planned |
| SV-50 | "Recently played" section | Live Radio page | planned |
| SV-51 | "Local stations" section | Live Radio page | planned |
| SV-52 | "Categories" section | Live Radio page | planned |
| SV-53 | "Popular stations" section | Live Radio page | planned |
| SV-54 | "More" view-all page for stations | Live Radio page | planned |
| SV-55 | Sort dropdowns | Live Radio page | planned |
| SV-56 | Language / region picker | Live Radio page | planned |
| SV-57 | Local stations radius | Live Radio page | planned |
| SV-58 | Filter box | Live Radio page | planned |
| SV-59 | Network error and focus-empty states | Live Radio page | planned |
| SV-60 | Station tile | Live Radio page | planned |
| SV-61 | Library list | My Live Radio grid | planned |
| SV-62 | "Add station" link | My Live Radio grid | planned |
| SV-63 | Filter box | My Live Radio grid | planned |
| SV-64 | Empty library | My Live Radio grid | planned |
| SV-65 | Category page | Live Radio category page | planned |
| SV-66 | Header | Station page | planned |
| SV-67 | Add to library / more menu | Station page | planned |
| SV-68 | Categories, Website, Keywords, Description | Station page | planned |
| SV-69 | Streams list | Station page | planned |
| SV-70 | Load error state | Station page | planned |
| SV-71 | Add dialog: URL | Station dialog | planned |
| SV-72 | Add dialog: knowledge-base link | none | excluded (Roon identity: marketing / legal) |
| SV-73 | Add dialog: errors | Station dialog | planned |
| SV-74 | Editor: fields | Station dialog | planned |
| SV-75 | Editor: image | Station dialog | planned |
| SV-76 | Editor: per-field reset | Station dialog | planned |
| SV-77 | Editor: validation errors | Station dialog | planned |
| SV-78 | Add to library (stations) | Station dialog | planned |
| SV-79 | Search run and heading | Search page | planned |
| SV-80 | Top result | Search page | planned |
| SV-81 | Result sections | Search page | planned |
| SV-82 | Labels section | Search page | planned |
| SV-83 | Classical layout | Search page | planned |
| SV-84 | Live Radio first | Search page | planned |
| SV-85 | Section "More" view-all pages | Search page | planned |
| SV-86 | Filter on the results | Search page | planned |
| SV-87 | Library-only toggle | Search page | planned |
| SV-88 | Remote timeout and error banners | Search page | planned |
| SV-89 | Empty results | Search page | planned |
| SV-90 | nugs shows: Venues / Songs carousel | Search page | planned |
| SV-91 | Result selection and keys | Search page | planned |
| SV-92 | Source badges on results | Search page | planned |
| SV-93 | Phone layout states | none | n/a (no phone layout) |
| SV-94 | Recent searches | Search field, list under it | planned |
| SV-96 | Autocomplete as you type | Search field, list under it | planned |
| SV-97 | "See all results" | Search field, list under it | planned |
| SV-98 | Searching and empty states | Search field, list under it | planned |
| SV-99 | Remote timeout and error in the popup | Search field, list under it | planned |
| SV-95 | Keyboard and dismissal | Search field, list under it | planned |

## Now playing, footer, queue, Roon Radio, volume, signal path, sleep timer

| ID | Feature | Where | Status |
|---|---|---|---|
| NP-01 | Now-playing block: cover, title, artists | Player window | planned |
| NP-02 | Footer variants for internet-radio channel and audio input | Player window | planned |
| NP-03 | "No audio devices found" panel | Player window | planned |
| NP-04 | Previous | Player window | planned |
| NP-05 | Play / Pause | Player window | planned |
| NP-06 | Stop button | Player window | planned |
| NP-07 | Next | Player window | planned |
| NP-08 | Skip and Back placeholders | Player window | planned |
| NP-09 | Transport enable/disable from zone flags | Player window | planned |
| NP-10 | Signal-path dot in the footer | Player window | planned |
| NP-11 | Seek bar with waveform | Player window | planned |
| NP-12 | Seek gesture (begin/end transport seek) | Player window | planned |
| NP-13 | Time display | Player window | planned |
| NP-14 | Loop and shuffle status icons beside the time | Player window | planned |
| NP-15 | Footer Queue button | Player window | planned |
| NP-16 | Footer zone button | Player window | planned |
| NP-17 | Footer volume button | Player window | planned |
| NP-18 | Hotkeys named by the footer and volume tooltips | Player window | planned |
| NP-19 | Phone mini player: panel, play/pause/stop | none | n/a (no phone layout) |
| NP-20 | Phone mini player: progress strip, zone, volume | none | n/a (no phone layout) |
| NP-21 | Play menu entries and texts | Item menu, play button | planned |
| NP-22 | Default and valid actions per category | Item menu, play button | planned |
| NP-23 | Settings "Play actions" overrides and the empty menu | Item menu, play button | planned |
| NP-24 | Play errors | Item menu, play button | planned |
| NP-25 | Page list, filtering and page switching | Now Playing window | planned |
| NP-26 | Page icon bar and Customize button | Now Playing window | planned |
| NP-27 | Now playing page: cover art | Now Playing window | planned |
| NP-28 | Title, performers, "More..." | Now Playing window | planned |
| NP-29 | Album line, show date and location | Now Playing window | planned |
| NP-30 | Favorite heart | Now Playing window | planned |
| NP-31 | "Add album to library" link | Now Playing window | planned |
| NP-32 | Radio: picked by Roon Radio, thumbs | Now Playing window | planned |
| NP-33 | Work parts: "Part X of Y", chips, "N more..." | Now Playing window | planned |
| NP-34 | Format and quality line | Now Playing window | planned |
| NP-35 | Dynamic range and the loudness menu | Now Playing window | planned |
| NP-36 | Internet radio channel on Now Playing | Now Playing window | planned |
| NP-37 | Audio input on Now Playing (Roon Connect, line input) | Now Playing window | planned |
| NP-38 | Disc page | Now Playing window | planned |
| NP-39 | "Artist photo" page (type Clean) | Now Playing window | planned |
| NP-40 | Gallery strip and PDFs | Now Playing window | planned |
| NP-41 | Lyrics page | Now Playing window | planned |
| NP-42 | Credits page | Now Playing window | planned |
| NP-43 | Composition page | Now Playing window | planned |
| NP-44 | Review page | Now Playing window | planned |
| NP-45 | Review page: album metadata block | Now Playing window | planned |
| NP-46 | "About this album/composition" and "Mentioned in this ..." | Now Playing window | planned |
| NP-47 | Bio page | Now Playing window | planned |
| NP-48 | Bio performer selector menu | Now Playing window | planned |
| NP-49 | Background and blur options per page | Now Playing window | planned |
| NP-50 | Rotating album art ("Album art: Cycle through gallery") | Now Playing window | planned |
| NP-51 | Customize dialog | Now Playing window | planned |
| NP-52 | Track ⋮ menu on Now Playing | Now Playing window | planned |
| NP-53 | Close button | Now Playing window | planned |
| NP-54 | Phone Now Playing page | none | n/a (no phone layout) |
| NP-55 | Lyrics window | Now Playing window, lyrics | planned |
| NP-56 | "View lyrics" button on queue rows | Now Playing window, lyrics | planned |
| NP-57 | Queue header: title and remaining time | Queue window | planned |
| NP-58 | Clear link | Queue window | planned |
| NP-59 | Loop toggle | Queue window | planned |
| NP-60 | Shuffle toggle | Queue window | planned |
| NP-61 | Queue ⋮ menu | Queue window | planned |
| NP-62 | Queue picker | Queue window | planned |
| NP-63 | Queue rows: layout and texts | Queue window | planned |
| NP-64 | Queue groups: played, now playing, upcoming | Queue window | planned |
| NP-65 | Skipped items group | Queue window | planned |
| NP-66 | Queue row menu | Queue window | planned |
| NP-67 | Select, selection bar and selection menu | Queue window | planned |
| NP-68 | Move menu | Queue window | planned |
| NP-69 | Remove selected | Queue window | planned |
| NP-70 | Drag to reorder | Queue window | planned |
| NP-71 | Queue parts window | Queue window | planned |
| NP-72 | Performers list | Queue window | planned |
| NP-73 | Undo play | Queue window | planned |
| NP-74 | Radio panel, idle: the Yes/No switch | Queue window, Roon Radio | planned |
| NP-75 | Radio panel, running: seed and status | Queue window, Roon Radio | planned |
| NP-76 | Limit Roon Radio to library | Queue window, Roon Radio | planned |
| NP-77 | End radio | Queue window, Roon Radio | planned |
| NP-78 | Radio ⋮ menu | Queue window, Roon Radio | planned |
| NP-79 | Radio recommendation card and thumbs | Queue window, Roon Radio | planned |
| NP-80 | Thumbs-down feedback popup | Queue window, Roon Radio | planned |
| NP-81 | "Added to queue" popup | Queue window, Roon Radio | planned |
| NP-82 | "Coming up in N seconds" radio bar | Queue window, Roon Radio | planned |
| NP-83 | Disable Roon Radio notifications prompt | Queue window, Roon Radio | planned |
| NP-84 | "Be the DJ" | Queue window, Roon Radio | planned |
| NP-85 | Endpoint list and rename | Player and Zones windows, volume | planned |
| NP-86 | Level slider | Player and Zones windows, volume | planned |
| NP-87 | + and - buttons | Player and Zones windows, volume | planned |
| NP-88 | Incremental volume (no level) | Player and Zones windows, volume | planned |
| NP-89 | Mute per endpoint | Player and Zones windows, volume | planned |
| NP-90 | Mute all / UnMute all | Player and Zones windows, volume | planned |
| NP-91 | Fixed and unavailable controls | Player and Zones windows, volume | planned |
| NP-92 | Standby and zone buttons row | Player and Zones windows, volume | planned |
| NP-93 | Volume limits nag | Player and Zones windows, volume | planned |
| NP-94 | Volume limits tip | Player and Zones windows, volume | planned |
| NP-95 | Volume OSD | Player and Zones windows, volume | planned |
| NP-96 | Signal path window: endpoints and quality | Signal Path window | planned |
| NP-97 | Stage chain and bubbles | Signal Path window | planned |
| NP-98 | Stage titles and explanations (Roon core stages) | Signal Path window | planned |
| NP-99 | Device and vendor DSP stages | Signal Path window | planned |
| NP-100 | Stage explanation popup | Signal Path window | planned |
| NP-101 | Sleep timer dialog: duration and Set / Cancel | Sleep Timer dialog | planned |
| NP-102 | Sleep timer status line and badge | Sleep Timer dialog | planned |
| NP-103 | Phone queue page | none | n/a (no phone layout) |

## Zones, grouping, transfer, zone settings, audio devices, displays

| ID | Feature | Where | Status |
|---|---|---|---|
| ZN-01 | Open the zone picker | Zone menu, Zones window | planned |
| ZN-02 | Zone rows: icon, zone name, one line per endpoint | Zone menu, Zones window | planned |
| ZN-03 | Device detail line under each endpoint | Zone menu, Zones window | planned |
| ZN-04 | Private audio output badge | Zone menu, Zones window | planned |
| ZN-05 | Zone not available marker | Zone menu, Zones window | planned |
| ZN-06 | Rename an endpoint inline | Zone menu, Zones window | planned |
| ZN-07 | Select a zone | Zone menu, Zones window | planned |
| ZN-08 | Per-zone play / pause button | Zone menu, Zones window | planned |
| ZN-09 | Now playing text on a zone row | Zone menu, Zones window | planned |
| ZN-10 | Pause all | Zone menu, Zones window | planned |
| ZN-11 | Group button | Zone menu, Zones window | planned |
| ZN-12 | No zones message | Zone menu, Zones window | planned |
| ZN-13 | Footer empty state | Zone menu, Zones window | planned |
| ZN-14 | Minimal zone list | none | n/a (nothing in Roon 2.75 opens it) |
| ZN-15 | "Transfer zone" menu item | Zone menu | planned |
| ZN-16 | "Zone settings" menu item | Zone menu | planned |
| ZN-17 | "Device setup" menu item | Zone menu | planned |
| ZN-18 | "MUSE" menu item | Window menu, Zone menu | planned |
| ZN-19 | Choose the endpoint to set up | Device Setup dialog | planned |
| ZN-20 | Dialog frame | Group Zones dialog | planned |
| ZN-21 | Ungroup link | Group Zones dialog | planned |
| ZN-22 | "Currently in zone" list | Group Zones dialog | planned |
| ZN-23 | "Add to zone" list | Group Zones dialog | planned |
| ZN-24 | Zones that cannot join, with "Why?" | Group Zones dialog | planned |
| ZN-25 | "Why?" popup | Group Zones dialog | planned |
| ZN-26 | Zone info popup | Group Zones dialog | planned |
| ZN-27 | Save the grouping | Group Zones dialog | planned |
| ZN-28 | Cancel grouping | Group Zones dialog | planned |
| ZN-29 | Transfer dialog layout | Transfer dialog | planned |
| ZN-30 | Transfer action and errors | Transfer dialog | planned |
| ZN-31 | Open Zone settings | Zone Settings dialog | planned |
| ZN-32 | Zone name | Zone Settings dialog | planned |
| ZN-33 | Zone icon row | Zone Settings dialog | planned |
| ZN-34 | Zone icon picker | Zone Settings dialog | planned |
| ZN-35 | "Zone options" header | Zone Settings dialog | planned |
| ZN-36 | Crossfade time | Zone Settings dialog | planned |
| ZN-37 | Volume leveling | Zone Settings dialog | planned |
| ZN-38 | Target volume level | Zone Settings dialog | planned |
| ZN-39 | Volume adjustment when loudness is unknown | Zone Settings dialog | planned |
| ZN-40 | Audio devices of the zone | Zone Settings dialog | planned |
| ZN-41 | DEVICE INFO link | Zone Settings dialog | planned |
| ZN-42 | Auto Standby button | Zone Settings dialog | planned |
| ZN-43 | Volume Limits button | Zone Settings dialog | planned |
| ZN-44 | Device Setup button | Zone Settings dialog | planned |
| ZN-45 | Volume limits tip | Zone Settings dialog | planned |
| ZN-46 | Auto standby popup | Device Setup dialog | planned |
| ZN-47 | Standby delay choices | Device Setup dialog | planned |
| ZN-48 | Volume limits popup frame | Device Setup dialog | planned |
| ZN-49 | Comfort limit | Device Setup dialog | planned |
| ZN-50 | Safety limits | Device Setup dialog | planned |
| ZN-51 | Device limits (read-only) | Device Setup dialog | planned |
| ZN-52 | Reset, Save, Cancel | Device Setup dialog | planned |
| ZN-53 | Dialog frame | Device Setup dialog | planned |
| ZN-54 | Product header and "Identify this device" | Device Setup dialog | planned |
| ZN-55 | Bridged product | Device Setup dialog | planned |
| ZN-56 | Private zone | Device Setup dialog | planned |
| ZN-57 | Exclusive mode | Device Setup dialog | planned |
| ZN-58 | DSD playback strategy | Device Setup dialog | planned |
| ZN-59 | MQA capabilities | Device Setup dialog | planned |
| ZN-60 | Volume control | Device Setup dialog | planned |
| ZN-61 | Resync Delay | Device Setup dialog | planned |
| ZN-62 | External source controls | Device Setup dialog | planned |
| ZN-63 | Show advanced | Device Setup dialog | planned |
| ZN-64 | AirPlay compatibility mode | Device Setup dialog | planned |
| ZN-65 | Squeezebox: Now playing display | Device Setup dialog | planned |
| ZN-66 | Squeezebox: Now playing display (Second Screen) | Device Setup dialog | planned |
| ZN-67 | Squeezebox: Standby display | Device Setup dialog | planned |
| ZN-68 | Squeezebox: Display brightness | Device Setup dialog | planned |
| ZN-69 | Squeezebox: Time zone | Device Setup dialog | planned |
| ZN-70 | Squeezebox: 24 hour clock | Device Setup dialog | planned |
| ZN-71 | Squeezebox: FLAC compression | Device Setup dialog | planned |
| ZN-72 | Max sample rate (PCM) | Device Setup dialog | planned |
| ZN-73 | Max bits per sample (PCM) | Device Setup dialog | planned |
| ZN-74 | Max sample rate (DSD) | Device Setup dialog | planned |
| ZN-75 | RAAT: Zone grouping delay | Device Setup dialog | planned |
| ZN-76 | RAAT: Clock master priority | Device Setup dialog | planned |
| ZN-77 | Enable MQA core decoder | Device Setup dialog | planned |
| ZN-78 | RAAT: Disable MQA USB HID protocol | Device Setup dialog | planned |
| ZN-79 | RAAT: Enable event mode | Device Setup dialog | planned |
| ZN-80 | RAAT: Enable integer mode | Device Setup dialog | planned |
| ZN-81 | RAAT: Force max volume | Device Setup dialog | planned |
| ZN-82 | RAAT: Use maximum buffer size | Device Setup dialog | planned |
| ZN-83 | RAAT: Use power-of-2 buffer sizes | Device Setup dialog | planned |
| ZN-84 | RAAT: misreporting workaround | Device Setup dialog | planned |
| ZN-85 | RAAT: Buffer size | Device Setup dialog | planned |
| ZN-86 | Devialet: Buffer size | Device Setup dialog | planned |
| ZN-87 | Channel layout | Device Setup dialog | planned |
| ZN-88 | Send stereo/mono content as the layout | Device Setup dialog | planned |
| ZN-89 | Swap rear and surround channels | Device Setup dialog | planned |
| ZN-90 | Multichannel mixing | Device Setup dialog | planned |
| ZN-91 | Add external source control menu | Device Setup dialog | planned |
| ZN-92 | Find your device | Device Setup dialog | planned |
| ZN-93 | Endpoint setting help texts | none | n/a (no text of its own) |
| ZN-94 | "This PC" group | Preferences: Audio | planned |
| ZN-95 | "Connected to Roon Server" group | Preferences: Audio | planned |
| ZN-133 | Scan for devices | Preferences: Audio | planned |
| ZN-96 | Device tile | Preferences: Audio | planned |
| ZN-97 | Enable button | Preferences: Audio | planned |
| ZN-98 | Identify the product while enabling (naming flow) | Preferences: Audio | planned |
| ZN-99 | Status line | Preferences: Audio | planned |
| ZN-100 | Rename the zone of a device | Preferences: Audio | planned |
| ZN-101 | HDMI display badge | Preferences: Audio | planned |
| ZN-102 | Output name and system output text | Preferences: Audio | planned |
| ZN-103 | Connection caption | Preferences: Audio | planned |
| ZN-104 | Uncertified Roon Ready device | Preferences: Audio | planned |
| ZN-105 | Uncertified Roon Ready dialog | Preferences: Audio | planned |
| ZN-106 | Device settings menu | Preferences: Audio | planned |
| ZN-107 | Menu: Retry | Preferences: Audio | planned |
| ZN-108 | Menu: Remove (HQPlayer) | Preferences: Audio | planned |
| ZN-109 | Menu: Force Exit | Preferences: Audio | planned |
| ZN-110 | Menu: Disable | Preferences: Audio | planned |
| ZN-111 | Device info popup | Preferences: Audio | planned |
| ZN-112 | Show or hide uncommon devices | Preferences: Audio | planned |
| ZN-113 | Device sections by kind | Preferences: Audio | planned |
| ZN-114 | Squeezebox section | Preferences: Audio | planned |
| ZN-115 | HQPlayer section | Preferences: Audio | planned |
| ZN-116 | Add HQPlayer dialog | Preferences: Audio | planned |
| ZN-117 | HQPlayer added | Preferences: Audio | planned |
| ZN-118 | Enable an AirPlay device | Preferences: Audio | planned |
| ZN-119 | Older software warning | Preferences: Audio | planned |
| ZN-120 | Find Roon OS devices | Preferences: Audio | planned |
| ZN-121 | Endpoint settings menu | none | n/a (its entries are the Zone menu's) |
| ZN-122 | Open the Displays dialog | Displays dialog | planned |
| ZN-123 | Display now / Stop display | Displays dialog | planned |
| ZN-124 | Start on playback | Displays dialog | planned |
| ZN-125 | No displays | Displays dialog | planned |
| ZN-126 | Settings > Displays list | Displays dialog | planned |
| ZN-127 | Display menu: Rename display | Displays dialog | planned |
| ZN-128 | Display menu: Disable display / Enable display | Displays dialog | planned |
| ZN-129 | Display menu: Enable lyrics | Displays dialog | planned |
| ZN-130 | Rename display dialog | Displays dialog | planned |
| ZN-131 | Web display block | Displays dialog | planned |
| ZN-132 | Mute all / UnMute all | Zones window | planned |

## MUSE (DSP engine)

| ID | Feature | Where | Status |
|---|---|---|---|
| MU-01 | Open page, load the zone's DspConfig, no-zone state | MUSE window | planned |
| MU-02 | Phone variant component_phone_dsp | MUSE window | planned |
| MU-03 | Header logo, intro card, "Learn more" | MUSE window | planned |
| MU-04 | Endpoint picker for a grouped zone | MUSE window | planned |
| MU-05 | Rename an endpoint from the picker | MUSE window | planned |
| MU-06 | MUSE engine on/off | none | n/a (Roon has no control) |
| MU-07 | Preset line and preset menu | MUSE window | planned |
| MU-08 | Save (write changes into the active preset) | MUSE window | planned |
| MU-09 | Revert | MUSE window | planned |
| MU-10 | Load a preset (list in the preset menu) | MUSE window | planned |
| MU-11 | Per-preset edit (rename) dialog dialog_edit_dsp_preset | MUSE window | planned |
| MU-12 | Delete a preset | MUSE window | planned |
| MU-13 | Save preset as dialog_save_dsp_preset | MUSE window | planned |
| MU-14 | Manage presets dialog_manage_dsp_presets | MUSE window | planned |
| MU-15 | Apply changes | MUSE window | planned |
| MU-16 | Settings menu menu_dsp_settings | MUSE window | planned |
| MU-17 | Automatically apply settings | MUSE window | planned |
| MU-18 | Reset to default | MUSE window | planned |
| MU-19 | Bypass all filters / restore | MUSE window | planned |
| MU-20 | Filter list rows | MUSE window | planned |
| MU-21 | Drag a filter row to reorder | MUSE window | planned |
| MU-22 | Row menu menu_dsp_item: Move up / Move down | MUSE window | planned |
| MU-23 | Enable/disable a whole filter | MUSE window | planned |
| MU-24 | "Remove filter" | MUSE window | planned |
| MU-25 | "Add filter" button and dialog_dsp_add_item | MUSE window | planned |
| MU-26 | Add-filter type keys and labels | MUSE window | planned |
| MU-27 | Editor pane when a kind has no panel | MUSE window | planned |
| MU-30 | Explanation text | MUSE window: headroom | planned |
| MU-31 | Headroom adjustment (dB) | MUSE window: headroom | planned |
| MU-32 | Show clipping indicator | MUSE window: headroom | planned |
| MU-33 | Mode dropdown | MUSE window: sample rate | planned |
| MU-34 | DSD sample rate | MUSE window: sample rate | planned |
| MU-35 | Per-input-rate output table | MUSE window: sample rate | planned |
| MU-36 | Conversion filter | MUSE window: sample rate | planned |
| MU-37 | Sigma-Delta modulator and SDM gain | MUSE window: sample rate | planned |
| MU-38 | Parallelize modulator, native DSD processing | MUSE window: sample rate | planned |
| MU-39 | DSD to PCM filter and gain | MUSE window: sample rate | planned |
| MU-40 | Explanation and link | MUSE window: crossfeed | planned |
| MU-41 | Preset | MUSE window: crossfeed | planned |
| MU-42 | Cut frequency and feed level | MUSE window: crossfeed | planned |
| MU-43 | Description | MUSE window: speakers | planned |
| MU-44 | Per-speaker rows | MUSE window: speakers | planned |
| MU-45 | Invert phase for all channels | MUSE window: speakers | planned |
| MU-46 | Description and current filter | MUSE window: convolution | planned |
| MU-47 | Browse and upload a filter | MUSE window: convolution | planned |
| MU-48 | Clear the filter | MUSE window: convolution | planned |
| MU-49 | Parse errors dialog dialog_convolution_parse_errors | MUSE window: convolution | planned |
| MU-50 | Error key texts | MUSE window: convolution | planned |
| MU-51 | Convolution on phone/tablet platforms | none | n/a (phones and tablets only) |
| MU-52 | Header, response graph, draggable band dots | MUSE window: parametric EQ | planned |
| MU-53 | Zoom the graph | MUSE window: parametric EQ | planned |
| MU-54 | Pre-gain slider | MUSE window: parametric EQ | planned |
| MU-55 | Band selector menu menu_dsp_band_selector and Add band | MUSE window: parametric EQ | planned |
| MU-56 | Band options menu menu_band_options and remove confirm | MUSE window: parametric EQ | planned |
| MU-57 | Band type picker popup_filter_type_picker | MUSE window: parametric EQ | planned |
| MU-58 | Band parameters | MUSE window: parametric EQ | planned |
| MU-59 | "Save/load EQ" menu menu_parametric_equalizer | MUSE window: parametric EQ | planned |
| MU-60 | Expand/collapse the editor and Esc | MUSE window: parametric EQ | planned |
| MU-61 | Operation list and empty state | MUSE window: procedural EQ | planned |
| MU-62 | Add operation new_menu_peq_add_filter | MUSE window: procedural EQ | planned |
| MU-63 | Operation menu new_menu_peq_filter: Enable / Disable / Remove | MUSE window: procedural EQ | planned |
| MU-64 | Drag an operation to reorder | MUSE window: procedural EQ | planned |
| MU-65 | Parametric equalizer operation | MUSE window: procedural EQ | planned |
| MU-66 | Generic IIR filter (sos) | MUSE window: procedural EQ | planned |
| MU-67 | Mix (remix) rules | MUSE window: procedural EQ | planned |
| MU-68 | Add mixing rule dialog_dsp_peq_add_mixing_rule | MUSE window: procedural EQ | planned |
| MU-69 | Delay operation | MUSE window: procedural EQ | planned |
| MU-70 | Volume operation | MUSE window: procedural EQ | planned |
| MU-71 | Invert phase and Mute channels operations, "Apply to channels:" | MUSE window: procedural EQ | planned |
| MU-72 | Show all channels | MUSE window: procedural EQ | planned |
| MU-73 | Load the database when the editor opens | MUSE window: headphone EQ | planned |
| MU-74 | Browse vendors, products, presets | MUSE window: headphone EQ | planned |
| MU-75 | Search | MUSE window: headphone EQ | planned |
| MU-76 | Select a preset, selected card, update | MUSE window: headphone EQ | planned |
| MU-77 | Clear selected preset | MUSE window: headphone EQ | planned |
| MU-78 | Export to Parametric EQ dialog_ohd_export_to_parametric | MUSE window: headphone EQ | planned |
| MU-79 | Custom repo dialog_ohd_custom_url and Clear Custom Repo | MUSE window: headphone EQ | planned |
| MU-80 | Load status and errors | MUSE window: headphone EQ | planned |
| MU-81 | Attribution | MUSE window: headphone EQ | planned |
| MU-82 | Audeze presets list | none | excluded (Roon's Audeze product pictures, client artwork) |
| MU-83 | Audeze "Customize": mix and filter type | MUSE window: Audeze, Radiance, Sonarworks | planned |
| MU-84 | Audeze room emulation | MUSE window: Audeze, Radiance, Sonarworks | planned |
| MU-85 | Sonarworks | MUSE window: Audeze, Radiance, Sonarworks | planned |
| MU-86 | Radiance (room correction) | MUSE window: Audeze, Radiance, Sonarworks | planned |

## Settings

| ID | Feature | Where | Status |
|---|---|---|---|
| ST-01 | Tab menu and tab order | Preferences | planned |
| ST-02 | Open Settings with Ctrl+, | Preferences | planned |
| ST-03 | Quill API tab | none | n/a (dev/test) |
| ST-04 | Bits, Dev and Drops tabs | none | n/a (dev/test) |
| ST-05 | Account tab | none | excluded |
| ST-10 | Server card and Disconnect | Preferences: General | planned |
| ST-11 | "Signed in as", My Roon account link, log out | Preferences: General | planned |
| ST-12 | Language dropdown and "Help translate Roon" | none | n/a (Loom has one language; nothing to switch) |
| ST-13 | Always show the sidebar | Preferences: General | planned |
| ST-14 | Show playlists in the sidebar | Preferences: General | planned |
| ST-15 | Customize album display (entry) | Preferences: General | planned |
| ST-16 | Allow for more covers and photos | Preferences: General | planned |
| ST-17 | Show hidden tracks and albums, with help popup | Preferences: General | planned |
| ST-18 | Folder browser shows cover art when available | Preferences: General | planned |
| ST-19 | Show composer credits | Preferences: General | planned |
| ST-20 | Show Essentials for all artists | Preferences: General | planned |
| ST-21 | Languages for artist and album names | Preferences: General | planned |
| ST-22 | Editorial sources | Preferences: General | planned |
| ST-23 | dialog_metadata_localization_preferences | Preferences: General | planned |
| ST-24 | dialog_metadata_content_preferences | Preferences: General | planned |
| ST-25 | Album page preferences: track numbers, playlist links, track tag links | Preferences: General | planned |
| ST-26 | Show library counts for recordings | Preferences: General | planned |
| ST-27 | Artist page preferences: Essentials | Preferences: General | planned |
| ST-28 | Show Drops creation suggestions | Preferences: General | planned |
| ST-29 | Browser sort preferences | Preferences: General | planned |
| ST-30 | Listen Later preferences: Show Listen Later on Home | Preferences: General | planned |
| ST-31 | Customize when items are marked as played | Preferences: General | planned |
| ST-32 | Streaming content preferences: service preference | Preferences: General | planned |
| ST-33 | Prefer edited versions ("Clean") | Preferences: General | planned |
| ST-34 | MQA preference | Preferences: General | planned |
| ST-40 | Dialog with live preview | Preferences: album display | planned |
| ST-41 | Listen later, favorite and banned badges | Preferences: album display | planned |
| ST-42 | Pick badge and rating | Preferences: album display | planned |
| ST-43 | In library, TIDAL, explicit and compilation badges | Preferences: album display | planned |
| ST-44 | Qobuz, KKBOX, nugs and MQA badges | Preferences: album display | planned |
| ST-45 | Live and bootleg badges | Preferences: album display | planned |
| ST-46 | Album format and dynamic range | Preferences: album display | planned |
| ST-47 | Album version | Preferences: album display | planned |
| ST-50 | Folders list | Preferences: Storage | planned |
| ST-51 | Row status lines | Preferences: Storage | planned |
| ST-52 | iTunes Libraries (legacy) section | Preferences: Storage | planned |
| ST-53 | Location menu | Preferences: Storage | planned |
| ST-54 | Remove folder confirmation | Preferences: Storage | planned |
| ST-55 | Add folder | Preferences: Storage | planned |
| ST-56 | dialog_edit_location (Add / Edit storage location) | Preferences: Storage | planned |
| ST-57 | Ignored paths | Preferences: Storage | planned |
| ST-58 | Automatic rescan interval and Schedule | Preferences: Storage | planned |
| ST-59 | Folder chooser | Preferences: Storage | planned |
| ST-60 | New folder | Preferences: Storage | planned |
| ST-61 | win_confirm_legacy_itunes_remove | Preferences: Storage | planned |
| ST-62 | Add network share | Preferences: Storage | planned |
| ST-63 | dialog_settings_folders (Folders dialog from the importer) | Preferences: Storage | planned |
| ST-64 | Add music dialog | Preferences: Storage | planned |
| ST-65 | Import location picker | Preferences: Storage | planned |
| ST-66 | popup_filesystementry | none | n/a (nothing in Roon 2.75 opens it) |
| ST-70 | Service status lists | Preferences: Services | planned |
| ST-71 | Sign in / sign out / edit account of a service | Preferences: Services | planned |
| ST-72 | Streaming quality and "Sync library now" (inside the account dialog) | Preferences: Services | planned |
| ST-73 | Scrobble tracks from Live Radio | Preferences: Services | planned |
| ST-80 | Accept connections from remotes | Preferences: Setup | planned |
| ST-81 | Find Roon OS | Preferences: Setup | planned |
| ST-82 | Server name | Preferences: Setup | planned |
| ST-83 | Keep screen awake | none | n/a (phones and tablets only) |
| ST-84 | Theme | none | n/a (the Appearance control panel) |
| ST-85 | Text size | none | n/a (the Appearance control panel's Fonts) |
| ST-86 | macOS media key support | none | n/a (Mac OS X only) |
| ST-87 | Hide mouse pointer | none | n/a (a pointer that hides itself is not a Mac OS 9 habit outside typing, where the system does it) |
| ST-88 | Enable on-screen keyboard | none | n/a (phones and tablets only) |
| ST-89 | Show hover tooltips | none | n/a (Help > Show Balloons) |
| ST-90 | Lock Screen controls | none | n/a (iOS only) |
| ST-91 | Roon Radio notifications | Preferences: Setup | planned |
| ST-92 | Clear image cache | Preferences: Setup | planned |
| ST-93 | Enable Squeezebox support | Preferences: Setup | planned |
| ST-94 | HQPlayer | Preferences: Setup | planned |
| ST-95 | Subnet for Linn streaming | Preferences: Setup | planned |
| ST-96 | Enable local RAATServer | none | n/a (a later stage) |
| ST-100 | Intro | Preferences: Roon ARC | planned |
| ST-101 | Status block | Preferences: Roon ARC | planned |
| ST-102 | Tailscale remote access | Preferences: Roon ARC | planned |
| ST-103 | Perform Connectivity Test | Preferences: Roon ARC | planned |
| ST-104 | Diagnostics for support | Preferences: Roon ARC | planned |
| ST-105 | Listening port, Reset, advanced | Preferences: Roon ARC | planned |
| ST-106 | dialog_roon_mobile_confirm_deauthorize | none | n/a (nothing in Roon 2.75 opens it) |
| ST-110 | Profile list and select | Preferences: Profiles | planned |
| ST-111 | New profile | Preferences: Profiles | planned |
| ST-112 | Edit profile | Preferences: Profiles | planned |
| ST-113 | Delete profile | Preferences: Profiles | planned |
| ST-120 | Play actions pane | Preferences: Play Actions | planned |
| ST-121 | Customize popup: toggle, reorder, one-click | Preferences: Play Actions | planned |
| ST-122 | Reset to default | Preferences: Play Actions | planned |
| ST-123 | Where the saved list is used | Preferences: Play Actions | planned |
| ST-130 | Library pane rows | Preferences: Library | planned |
| ST-131 | Import settings page | Preferences: Library | planned |
| ST-132 | Un-merge artists | Preferences: Library | planned |
| ST-133 | Un-merge compositions | Preferences: Library | planned |
| ST-134 | Genre mappings page | Preferences: Library | planned |
| ST-135 | Edit genre mapping | Preferences: Library | planned |
| ST-136 | Skipped files page | Preferences: Library | planned |
| ST-137 | Skipped path location popup | Preferences: Library | planned |
| ST-138 | Library maintenance | Preferences: Library | planned |
| ST-139 | Background audio analysis speed | Preferences: Library | planned |
| ST-140 | Background Audio Analysis mode dialog | Preferences: Library | planned |
| ST-141 | On-demand audio analysis speed | Preferences: Library | planned |
| ST-142 | Background Work row and schedule dialog | Preferences: Library | planned |
| ST-150 | Audio tab | Preferences: Audio | planned |
| ST-160 | Display cards | Preferences: Displays | planned |
| ST-161 | Display menu | Preferences: Displays | planned |
| ST-162 | Web display | Preferences: Displays | planned |
| ST-170 | Backups pane and warning | Preferences: Backups | planned |
| ST-171 | Scheduled backups dialog | Preferences: Backups | planned |
| ST-172 | Schedule menu | Preferences: Backups | planned |
| ST-173 | Backup status | Preferences: Backups | planned |
| ST-174 | Backup now (manual) | Preferences: Backups | planned |
| ST-175 | Add or edit a schedule | Preferences: Backups | planned |
| ST-176 | Remove schedule | Preferences: Backups | planned |
| ST-177 | Find backups: list, restore, delete | Preferences: Backups | planned |
| ST-178 | Delete backup progress | Preferences: Backups | planned |
| ST-179 | Restore progress window | Preferences: Backups | planned |
| ST-180 | Backup in progress window | Preferences: Backups | planned |
| ST-181 | Dropbox authentication code | Preferences: Backups | planned |
| ST-182 | Backup migration reminder | none | excluded (only shown after a Roon account sign-in) |
| ST-190 | Extension list and actions | Preferences: Extensions | planned |
| ST-191 | Discovered extensions header and empty state | Preferences: Extensions | planned |
| ST-192 | Auto-approve Loom and DMS (Loom only) | none | n/a (that desktop's plugin) |
| ST-193 | Authorizations dialog | Preferences: Extensions | planned |
| ST-194 | Extension settings dialog | Preferences: Extensions | planned |
| ST-200 | Version and change-log line | Preferences: About | planned |
| ST-201 | Update status, check, install, relaunch | Preferences: About | planned |
| ST-202 | Update mode popup | Preferences: About | planned |
| ST-203 | Device info popup | Preferences: About | planned |
| ST-204 | Roon Bridge cards | Preferences: About | planned |
| ST-205 | Link tiles to Roon's sites | none | excluded (Roon identity: marketing / legal) |
| ST-206 | Privacy policy and Terms and conditions | none | excluded (Roon identity: marketing / legal) |
| ST-207 | Copyright info | none | excluded (Roon identity: marketing / legal) |
| ST-208 | The Team | none | excluded (Roon Labs' team list: Loom shows its own credits) |
| ST-209 | Software serial and developer unlock | none | n/a (dev/test) |
| ST-210 | Keyboard shortcuts list | Help > Keyboard Shortcuts | planned |
| ST-220 | Settings help | none | excluded (Roon identity: marketing / legal) |
| ST-221 | Playlist folder delete | Preferences | planned |
| ST-222 | Live Radio "Add station" chooser | Preferences | planned |

## Item menus, selection bar, editors, pickers, export, share, delete

| ID | Feature | Where | Status |
|---|---|---|---|
| ED-001 | Header and heart | Item menu, contextual menu | planned |
| ED-002 | Menu for several items (selection) | Item menu, contextual menu | planned |
| ED-003 | Quick tile: Add to library / Remove from library | Item menu, contextual menu | planned |
| ED-004 | Quick tile: Add to playlist | Item menu, contextual menu | planned |
| ED-005 | Quick tile: Add to / Remove from Listen Later (or Add to tag) | Item menu, contextual menu | planned |
| ED-006 | Entry addTag "Add to tag" (#1 and #33) | Item menu, contextual menu | planned |
| ED-007 | Entry shareLink "Share..." (#2) | Item menu, contextual menu | planned |
| ED-008 | Entry removeFromTag "Remove from tag" (#3) | Item menu, contextual menu | planned |
| ED-009 | Entry removeFromPlaylist "Remove from playlist" (#4) | Item menu, contextual menu | planned |
| ED-010 | Entry lyrics "View lyrics..." (#5) | Item menu, contextual menu | planned |
| ED-011 | Entry credits "View credits..." (#6) | Item menu, contextual menu | planned |
| ED-012 | Entry goAlbum "Go to album" / "Go to show" (#7) | Item menu, contextual menu | planned |
| ED-013 | Entry goArtist "Go to <name>" (#8) | Item menu, contextual menu | planned |
| ED-014 | Entry goComposer "Go to composer" (#9) | Item menu, contextual menu | planned |
| ED-015 | Entry goPerformer "Go to performer" (#10) | Item menu, contextual menu | planned |
| ED-016 | Entry goWork "Go to composition" (#11) | Item menu, contextual menu | planned |
| ED-017 | Entry fileInfo "View file info..." / TIDAL / Qobuz / KKBOX (#12) | Item menu, contextual menu | planned |
| ED-018 | Entry share "Share..." (#13) | Item menu, contextual menu | planned |
| ED-019 | Entry contributeEssentials "Contribute Essentials" (#14) | none | excluded (Roon identity: Drops contribution) |
| ED-020 | Entry export "Export..." (#15) | Item menu, contextual menu | planned |
| ED-021 | Entry goFolder "Go to folder..." (#16) | Item menu, contextual menu | planned |
| ED-022 | Entry viewTracks "View tracks in library" (#17) | Item menu, contextual menu | planned |
| ED-023 | Entry viewAlbums "View albums in library" (#18) | Item menu, contextual menu | planned |
| ED-024 | Entry edit "Edit..." (#19) | Item menu, contextual menu | planned |
| ED-025 | Entry improveImage "Improve this artist image..." (#20) | none | excluded (Roon identity: Art Director, a Roon service) |
| ED-026 | Entry hideEssentials "Hide Essentials for this artist" (#21) | Item menu, contextual menu | planned |
| ED-027 | Entry showEssentials "Show Essentials for this artist" (#22) | Item menu, contextual menu | planned |
| ED-028 | Entry deleteTag "Delete tag" (#23) | Item menu, contextual menu | planned |
| ED-029 | Entry reportJunk "Report Junk Content" (#24) | Item menu, contextual menu | planned |
| ED-030 | Entry move "Move..." (#25) | Item menu, contextual menu | planned |
| ED-031 | Entry copy "Copy..." (#26) | Item menu, contextual menu | planned |
| ED-032 | Entry saveLocal "Save a local copy" (#27) | Item menu, contextual menu | planned |
| ED-033 | Entry saveMix "Save daily mix" (#28) | Item menu, contextual menu | planned |
| ED-034 | Entry deletePlaylist "Delete playlist" (#29) | Item menu, contextual menu | planned |
| ED-035 | Entry removeQueue "Remove from queue" (#30) | Item menu, contextual menu | planned |
| ED-036 | Entry dismiss "Dismiss from this list" (#31) | Item menu, contextual menu | planned |
| ED-037 | Entries ban / unban "Ban this track" / "Unban this ..." (#32) | Item menu, contextual menu | planned |
| ED-038 | Queue header ⋮ entries (queue picker, tag, export) | Item menu, contextual menu | planned |
| ED-039 | Queue ⋮ radio switches and debug id (phone layout) | Item menu, contextual menu | planned |
| ED-040 | Bar shell: count, clear, Escape | Item menu, status line | planned |
| ED-041 | Count drop-down "Select all" / "Select none" | Item menu, status line | planned |
| ED-042 | Play split button and its menu | Item menu, status line | planned |
| ED-043 | Bar ⋯ button | Item menu, status line | planned |
| ED-044 | Surface: My Albums | Item menu, status line | planned |
| ED-045 | Surface: My Tracks | Item menu, status line | planned |
| ED-046 | Surface: album track list | Item menu, status line | planned |
| ED-047 | Surfaces: Artists / Composers / Compositions / Playlists / Tags browsers | Item menu, status line | planned |
| ED-048 | Merge button text and visibility | Item menu, status line | planned |
| ED-049 | Merge on a composer page's compositions | Item menu, status line | planned |
| ED-050 | Surface: playlist page Remove button | Item menu, status line | planned |
| ED-051 | Surface: Playlists browser Delete button | Item menu, status line | planned |
| ED-052 | Surface: Tags browser Delete button | Item menu, status line | planned |
| ED-053 | Surface: History (Edit button, kind of items) | Item menu, status line | planned |
| ED-054 | Library folder browser: selection bar | Item menu, status line | planned |
| ED-055 | Queue and bookmarks bars | none | n/a (the Queue and Bookmarks windows) |
| ED-056 | Delete summary | Delete alert | planned |
| ED-057 | "View items" | Delete alert | planned |
| ED-058 | Confirmation | Delete alert | planned |
| ED-059 | Result | Delete alert | planned |
| ED-060 | Delete entry points | Delete alert | planned |
| ED-061 | Confirm: delete playlists | Delete alert | planned |
| ED-062 | Confirm: delete tags | Delete alert | planned |
| ED-063 | Album editor shell: tabs, Save, Cancel, leave guard | Album editor | planned |
| ED-064 | Options: identify album | Album editor | planned |
| ED-065 | Options: "Missing or extra tracks" | Album editor | planned |
| ED-066 | Options: "Merge albums" | Album editor | planned |
| ED-067 | Options: "Group alternate versions" | Album editor | planned |
| ED-068 | Options: "Hide albums" / "Unhide albums" | Album editor | planned |
| ED-069 | Options: Rescan albums | Album editor | planned |
| ED-070 | Options: Re-identify albums | Album editor | planned |
| ED-071 | Options: Re-analyze albums | Album editor | planned |
| ED-072 | Options: Delete albums | Album editor | planned |
| ED-073 | Preferences tab (albums) | Album editor | planned |
| ED-074 | Layered field component (every Edit field) | Album editor | planned |
| ED-075 | Album field: Title | Album editor | planned |
| ED-076 | Album field: Album artist | Album editor | planned |
| ED-077 | Album field: Primary artist links | Album editor | planned |
| ED-078 | Album field: Version | Album editor | planned |
| ED-079 | Album field: Album type | Album editor | planned |
| ED-080 | Album field: Genres | Album editor | planned |
| ED-081 | Album field: Labels | Album editor | planned |
| ED-082 | Album fields: Release country, Product code, Catalog number | Album editor | planned |
| ED-083 | Album fields: Release date, Original release date | Album editor | planned |
| ED-084 | Album fields: Recording start date, Recording end date | Album editor | planned |
| ED-085 | Album field: Credits | Album editor | planned |
| ED-086 | Album flags: Live, Pick, Contains explicit lyrics, Bootleg, Compilation | Album editor | planned |
| ED-087 | Album field: Multi-part composition grouping | Album editor | planned |
| ED-088 | Album field: Album artwork | Album editor | planned |
| ED-089 | Album field: Disc metadata | Album editor | planned |
| ED-090 | Revert edits button and confirm | Album editor | planned |
| ED-091 | Help popup "Edit tracks" | Album editor | planned |
| ED-092 | Revert albums dialog | Album editor | planned |
| ED-093 | Track editor shell and tabs | Track editor | planned |
| ED-094 | Options: "Group tracks" (track grouping editor) | Track editor | planned |
| ED-095 | Options: Hide tracks / Unhide tracks | Track editor | planned |
| ED-096 | Options: Rescan / Re-identify / Re-analyze tracks | Track editor | planned |
| ED-097 | Options: Delete tracks | Track editor | planned |
| ED-098 | Preferences tab (tracks) | Track editor | planned |
| ED-099 | Track fields: Title, Track number, Media number | Track editor | planned |
| ED-100 | Track fields: Recording location, start date, end date | Track editor | planned |
| ED-101 | Track flags: Live, Pick, Contains explicit lyrics | Track editor | planned |
| ED-102 | Track field: Import date | Track editor | planned |
| ED-103 | Track field: Credits | Track editor | planned |
| ED-104 | Revert tracks dialog | Track editor | planned |
| ED-105 | Multi track editor | Editors | planned |
| ED-106 | Multi album editor | Editors | planned |
| ED-107 | "Many" mode (1000 or more) | Editors | planned |
| ED-108 | Performer / artist editor | Editors | planned |
| ED-109 | Performer photo | Editors | planned |
| ED-110 | Revert artist edits | Editors | planned |
| ED-111 | Composition editor | Editors | planned |
| ED-112 | Revert composition edits | Editors | planned |
| ED-113 | Genre editor | Editors | planned |
| ED-114 | Parent genre picker | Editors | planned |
| ED-115 | Edit image dialog | Editors | planned |
| ED-116 | History editor | Editors | planned |
| ED-117 | Merge artists / composers | Editors | planned |
| ED-118 | Merge compositions | Editors | planned |
| ED-119 | File tags dialog | Editors | planned |
| ED-120 | Text editor dialog | Editors | planned |
| ED-121 | Edit credits popup | Editors | planned |
| ED-122 | Role picker | Editors | planned |
| ED-123 | Create artist popup | Editors | planned |
| ED-124 | Remove objects picker | Editors | planned |
| ED-125 | Disc list | Editors | planned |
| ED-126 | Disc editor | Editors | planned |
| ED-127 | Identify disc | Editors | planned |
| ED-128 | Tag picker | Tag and playlist pickers | planned |
| ED-129 | Create tag popup | Tag and playlist pickers | planned |
| ED-130 | Remove tag popup | Tag and playlist pickers | planned |
| ED-131 | Playlist picker v1 | Tag and playlist pickers | planned |
| ED-132 | Playlist picker v2 | Tag and playlist pickers | planned |
| ED-133 | Create playlist popup | Tag and playlist pickers | planned |
| ED-134 | Duplicate tracks dialog (addmenu.broo:3816, dialog_playlist_duplicate_warning, slice D) | none | n/a (nothing in Roon 2.75 opens it) |
| ED-135 | Filter type picker | Tag and playlist pickers | planned |
| ED-136 | Export card "Folder" | Export dialog, Activity window | planned |
| ED-137 | Export card "Soundiiz" | Export dialog, Activity window | planned |
| ED-138 | Export card "Excel" | Export dialog, Activity window | planned |
| ED-139 | Export to folder | Export dialog, Activity window | planned |
| ED-140 | Exports list | Export dialog, Activity window | planned |
| ED-141 | Share-to popup | Share dialog | planned |
| ED-142 | Share link dialog | Share dialog | planned |
| ED-143 | Share error | Share dialog | planned |
| ED-144 | Share album card | none | excluded (Imgur upload under Roon's Imgur client id) |
| ED-145 | Share track card | none | excluded (Imgur upload under Roon's Imgur client id) |
| ED-146 | Share artist card | none | excluded (Imgur upload under Roon's Imgur client id) |
| ED-147 | Lyrics line picker | Share dialog | planned |
| ED-148 | Share rating popup | Share dialog | planned |
| ED-149 | Artist share pickers | Share dialog | planned |
| ED-150 | Metadata wizard (identify album) | Identify dialog | planned |
| ED-151 | Track grouping editor | Identify dialog | planned |
| ED-152 | Albumizer: add tracks | Identify dialog | planned |
| ED-153 | Albumizer: find missing tracks | Identify dialog | planned |
| ED-154 | Albumizer: merge discs | Identify dialog | planned |
| ED-155 | Albumizer: move tracks | Identify dialog | planned |
| ED-156 | Albumizer: confirm fix duplicates | Identify dialog | planned |
| ED-157 | Albumizer: renumber warning | Identify dialog | planned |

## Loom's own

| Feature | Where | Status |
|---|---|---|
| Your Year On Record, with its pictures and music | Your Year On Record window | planned |
| Share on Mastodon and Bluesky, on every share dialog | none | n/a (cut from this port by Noa) |
| News about a new Loom version | Activity window | planned |
| Album credits page | Album page | planned |
| Loom ARC | none | n/a (not in this port) |
| Dux Modular Shell's lyrics engine, its theme and its plugin | none | n/a (belongs to that desktop) |
| Loom's RAAT endpoint | none | n/a (a later stage) |
