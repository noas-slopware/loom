# Loom Legacy: the interface

What exists comes from the DMS frontend: features, menu entries, texts, conditions. How it looks and how it is used comes
from Mac OS 9. Where the two disagree on how something is used, Mac OS 9 wins. The rows of `roon-parity.md` and where each
one lives here are in `roon-parity-macos9.md`.

References: Apple's "Mac OS 8 Human Interface Guidelines" (1997) for controls, layout and menus, Technical Note TN2009 for
the Data Browser, and the Finder and Sherlock 2 of 9.2.2 themselves.

## Ground rules

- System controls, system fonts, system colours. Nothing is drawn by hand that the Appearance Manager can draw.
- Sizes come from `GetThemeMetric`, fonts from `GetThemeFont`. The numbers below are spacing only.
- Every command is in the menu bar. A contextual menu is a shortcut to some of them and never has one of its own.
- No animation, no hover-only button, no tooltip that isn't Balloon Help, no dimmed window behind a dialog.
- Nothing runs while nothing changes. The seek bar moves once a second, only while music plays and the window is open.
- 640 x 480 works. Windows open no larger than the screen they are on and remember where they were.
- Only what can be seen is read from the backend, drawn and fetched.

## Fonts

| Where | Theme font |
|---|---|
| Buttons, checkboxes, menus, window titles, dialog text | `kThemeSystemFont` |
| Lists, grids, page text | `kThemeViewsFont`, so the Views font of the Appearance control panel applies |
| Labels under bevel buttons, status line, small print | `kThemeSmallSystemFont` |
| Section headings, column titles | `kThemeSmallEmphasizedSystemFont` |

Text from the Core is drawn by `Text.cpp`: a line with Korean, Japanese or Chinese in it is wholly in that script's own
font, emoji are pixel pictures. Text the system draws itself (window titles, menu items, pop-up buttons) can only be in one
script. A menu item gets the font of its script. A window whose title can't be shown is called by its kind ("Album") and
shows the real title in its header.

## Text entry

MLTE (`TXN…`), one line or many. `CreateEditUnicodeTextControl` isn't in CarbonLib. Tested in QEMU: U.S., Russian, the
Korean Power Input Method and Kotoeri, with conversion inside the field. MLTE doesn't find a font for text it is given, so
`TextField` sets the font of each script run itself. The "direct Hangul" method (한글 직접 입력)
posts bytes with key code 0, which `TextField` puts together itself.

## Windows

| Window | Kind | Contents |
|---|---|---|
| Loom | document window, any number | the browser: header, source list, page, status line |
| Player | document window without grow box | cover, a display with the track, its time and a bar to drag in, transport, volume, zone pop-up, a triangle that opens the lyrics |
| Now Playing | document window | large cover, credits, reviews, "on tour", waveform, signal path, lyrics |
| Queue | document window | the queue as a list, Roon Radio below it |
| Zones | document window | zones and their outputs, play and pause for each, volume for each output |
| MUSE | document window | the chain on the left, the selected filter on the right |
| Activity | document window | alerts, background work with progress bars, exports |
| Messages | document window | the Core's messages |
| Signal Path | utility window | the steps of the current signal |
| Bookmarks | document window | the list, to rename, reorder and delete |
| Your Year On Record | document window | the recap |
| Preferences | movable modal | a list of panels on the left, the panel on the right |

Everything else is a movable modal dialog with its default button at the lower right. A question with one answer and
Cancel is `StandardAlert`: a caution alert before something is lost, a note alert otherwise. The button says what it does
("Delete"), never "OK" for a deletion, and Cancel is the default there.

### The browser window

- **Header** (`DrawThemeWindowHeader`): back and forward bevel buttons, the page's title, the search field at the right.
  Below it, on pages that have them, a second row: view pop-up, sort pop-up, Focus button, filter field, the play button.
  A playlist or a mix has a strip there with its cover, whose it is, its length and its description. An album, artist,
  composition or genre page gets a filter field with Filter This Page: only the rows and covers that match stay.
- **Source list**: Home, Genres, the streaming services, Live Radio, Listen Later, Tags, History; My Library with its seven
  entries; Playlists with folders. Small icons, disclosure triangles, one click opens. Drop tracks on a playlist to add
  them. View > Hide Source List hides it.
- **Page**: one of the four views below.
- **Status line** at the bottom, as in the Finder's header: "776 albums, 3 selected". What the other frontends show as a
  toast ("Added to library") shows here for a few seconds, and Undo is in the Edit menu. It also says how many are selected
  (in a folder: how many tracks that is), what the Focus is and that only favorites are shown.
- **Away strip**: when the Server hasn't been there for three seconds, a strip under the header says so, with a button to
  choose another one. After half a minute it says that something isn't right. A library that can't be opened is explained
  on the page itself.

### Opening things

- Double-click, Return or File > Open opens in the same window. With the Command key, or File > Open in New Window, in a
  new one. A double-click on a track plays it, on a station it opens its page.
- Every browser window has its own Back and Forward. The windows, their pages and their places on the screen come back at
  the next launch, with the last twenty pages to go back to. Pages Roon only names for one connection (playlists) are left out.
- The backend has one open album, artist, composition, playlist, tag, genre and search at a time. The frontmost browser
  window owns them. Another window keeps showing what it had, and when it comes to the front and something else of its kind
  was opened since, it asks for its page again. Nothing in it is clickable until that page is there.

### Views

- **Table** (Data Browser list view, custom cells): track lists, folders, history, queue, skipped files. Sort by clicking
  a title, resize and move columns, View > Columns… to choose them; a table remembers its columns. View > Filter by Column…
  asks for a text for each column of Tracks and Compositions. A folder opens as a page of its own.
  A narrow column shows a track's marks: favorite or banned, lyrics, Listen Later, Pick.
- **Grid**: covers of 100 pixels (or smaller ones, Preferences > General) with two lines of text, as the Finder's icon view. Arrow keys, Shift and Command click,
  a selection rectangle. Albums, artists, playlists, genres, tags, stations.
- **Page**: a scrolling column of blocks (heading, text with links, row of covers, short table, facts, chart), each with a
  disclosure triangle where Roon has "show more". Home, album, artist, composition, genre, streaming, search and radio pages
  are lists of such blocks. Only visible blocks are drawn and only their covers fetched. "Show all" and "View all" open the
  whole shelf as a grid or a table on a page of its own.
- **Form**: system controls laid out by the distances below. Preferences, zone settings, device setup, MUSE's filters, the
  editors and all dialogs. A dialog with a Cancel button starts in its first text field, Tab and Shift-Tab go through the
  fields, Return presses the default button.

Typing selects by name in tables and grids. Space plays and pauses, unless a name is being typed (within the system's
own delay) or a text field has the focus.

Covers are fetched at the size they're shown in, for what is visible, and dropped from the queue when scrolled away. The
cache takes at most a quarter of the memory free at launch.

### Layout numbers

From the guidelines: push button 20 high and at least 58 wide, 8 beside its text, 12 between buttons and to the window's
edge; checkbox and radio button 18 high, no gap; pop-up button 20 (small 18), 6 apart; text field 22, 6 apart; label 16 high,
5 before its control; list title 6 above the list; group box 10 at the sides and bottom, 12 at the top; 16 between groups;
progress bar 12.

## Menu bar

`…` as in Mac OS 9: only where a dialog asks something first.

### File

New Playlist… ⌘N, New Smart Playlist ▸ (Of Tracks…, Of Albums…), New Browser Window ⌥⌘N, Open ⌘O, Open in New Window ⇧⌘O,
Close ⌘W, Edit… ⌘I (the editor of the selection), Share…, Export…, Import Music… ⇧⌘I, Import Folder…, Open Share Link…,
Profile ▸, Choose Roon Server…, Quit ⌘Q.

### Edit

Undo ⌘Z (typing, the last play, the last queue change), Cut ⌘X, Copy ⌘C, Paste ⌘V, Clear, Select All ⌘A, Select None ⇧⌘A,
Find… ⌘F (the search field), Filter This Page ⇧⌘F, Preferences… ⌘;.

### View

as Icons, as List, Sort By ▸, Columns…, Show Only Favorites, Show Only Classical Composers, Show Only Classical Compositions,
Focus… ⌘J, Filter by Column…, Hide Source List, Refresh ⌘R.

### Go

Back ⌘[, Forward ⌘], Now Playing ⌘L, Your Year On Record, Add Bookmark… ⌘D, Bookmarks ▸, then every entry of the source list.

### Item

The item menu of what is selected, as the backend builds it (`trackMenu.menu`): favorite, the play actions, library,
playlist, Listen Later, tags, then its entries. It is asked for when a selection has stood still for a moment, and its
title is dimmed until it is there. The contextual menu is the same list with Help at the top, opened when the answer
arrives. When nothing is selected it is about the open page's object.

### Controls

Play or Pause (Space), Stop ⌘., Next ⌘→, Previous ⌘←, Volume Up ⌘↑, Volume Down ⌘↓, Mute ⌥⌘↓, Play Everything in View,
Shuffle, Repeat ▸, Roon Radio, Clear Queue, and for what is playing: favorite, ban, thumbs down. The Queue window has its own
Queue menu for the rows and for saving the queue as a playlist.

### Zone

The zones with a check mark at the current one, Group Zones…, Transfer to Zone…, Zone Settings…, Device Setup…, MUSE, Sleep
Timer…, Standby (devices that have it), Displays…, Pause All Zones.

### Window

Player ⌘1, Browser ⌘2, Now Playing ⌘3, Queue ⌘4, Zones ⌘5, MUSE ⌘6, Activity ⌘7, Messages ⌘8, Signal Path, then the open
browser windows when there are several.

### Help

Keyboard Shortcuts, made from the menus. Balloon Help covers the controls whose title doesn't say it all; menu items have none,
CarbonLib doesn't show them. About Loom Legacy… is in the Apple menu.

### Capitals

Menu items, buttons and window titles have capitals as in Mac OS 9 ("Add to Playlist…"), whatever case Roon's texts are in.

### Coming up

When Roon Radio is about to go on by itself, a small floating window says what comes in the last 30 seconds: Add to Queue,
Pick Another, and "Don't show this again" (Preferences has the same setting). Its close box is "not this time".

### While another application is in front

Floating windows hide. When a message comes, Loom's icon blinks in the menu bar, and the message is in the status line again
when the user is back.

### Keys that differ from the other frontends

The Mac's own meanings stay: ⌘S, ⌘P, ⌘E, ⌘Y, ⌘M and ⌘T do nothing here, where Roon has Now Playing, History, Queue, Mute
and Stop.

## Dialogs that differ

- **Focus**: the criteria on the left, their values on the right with the counts, disclosure triangles for the genres under a
  genre, by number of albums or by name, "Show Only" or "Leave Out" as a pop-up. An album page has one for its tracks. What is chosen applies at once. Make Smart Playlist… says which Focus it keeps.
- **Add to Tag**: a pop-up for whose tags (mine, shared, another profile's), a field to find one, a tick applies at once.
- **Delete**: a list of what goes, with where it is, then a second question with a box for each kind of copy. What is only on a
  streaming service is removed from the library without the second question.
- **Library clean-up**: one dialog with a line for each kind of leftover.
- **Editors**: one form instead of tabs. The button right of a field holds where its value comes from. Pictures come from a file or
  from an address. A description opens in a window of its own, with many lines. For several albums or tracks, Sources… says
  for each field whether Roon's metadata or the files' is preferred.
- **Choose a Roon Server**: name, state, version and address of each, above them the system of the chosen one and when it was last seen, Look Again, Enter Address…, Help.
- **Zones**: the volume limits' advice is a line in the window, with Set Limits….

## What Mac OS 9 does instead

| Elsewhere | Here |
|---|---|
| Theme, text size, tooltips setting | Appearance control panel, Show Balloons |
| Media keys over MPRIS, tray icon | none on Mac OS 9 |
| Notification of the desktop | Notification Manager: a blinking icon while Loom is in the background |
| Full screen | the zoom box |
| A click on the page's title | the Home key |
| Pictures behind pages, pictures of devices, logos of formats and services | words |
| Tips shown once | Balloon Help |
| The picture cache on disk | memory only |
| Covers in the queue | the Player and Now Playing windows show the cover |
| Tiles for playlist folders | a pop-up button on the Playlists page |
| The import heat map | a list of years |
| Files dropped on the window | also on Loom's icon (`odoc`) |
| A link | the browser set in the Internet control panel |
| Loom's own RAAT output | "Let Roon play on this Mac" in Preferences: Audio ([how](macos9-output.md)) |
| Loom ARC | not in this port. Settings > Roon ARC stays, it belongs to the Core |

**Sharing.** A link or a text can be copied, a picture card copied or saved. Mastodon and Bluesky are not in this port.

**Lyrics** are Roon's. They are in the Player under its triangle, and in Now Playing beside the cover or on a page of their own.
The line that is sung is larger, blue and in the middle. A click on a line goes there. After scrolling by hand the text stays
put for a few seconds. One timer waits for the next line; nothing runs in between or while the music is paused.

**Covers** have a thin frame and a shadow, titles have two lines, and an album or artist without a picture shows a record or a person.

**Simplified Chinese** without the Chinese language kit is drawn in the traditional or Japanese form where the installed fonts
have one (`tools/gen-macos9-variants.py`). A few characters have none and stay "?".

The Lyrics window has a larger text size, which it remembers.

## Code (`src/frontends/macos9/`)

| File | |
|---|---|
| `App` | launch, menus, events, windows, Apple events |
| `Backend` | props, rows and calls, in this process: `callMethod`, `PropStore`, `Models` |
| `Window` | a window: its events, its place on the screen, its controls |
| `Table`, `Grid`, `Page`, `Form`, `TextField` | the views |
| `Covers`, `Images` | decoding, fetching, cache |
| `Text`, `Emoji` | drawing text |
| `Browser`, `Player`, `Queue`, … | the windows and their pages |

Limits: no step over 80 ms on the G3 in QEMU, drawing included.
Over it, with a library of 6,750 tracks: opening Tracks takes about 100 ms, going back to a page up to 125, a turn of Home's timer 90, and a list
that loses thousands of rows at once (a filter on Tracks) 176, most of it one call that empties the Data Browser.

The Data Browser gets no compare callback. It would call it for every pair while rows go in, half a second for Tracks, and the
backend has sorted them already. `Table::rowOf` and `itemOf` turn the numbers round for a descending column.
