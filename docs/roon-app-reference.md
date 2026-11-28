# Roon app reference

DuxRoon has the official Roon app's features: every screen, flow, menu and shortcut below, each with where it came from. It does not copy Roon's layout. Where things sit and how they look follows Dux Modular Shell and Material 3 Expressive (`docs/material3-expressive-reference.md`):
- the sidebar is an M3E navigation rail (expanded/collapsed) with Search as its FAB
- pages sit in a rounded content pane
- the queue is a docked side pane
- the footer is a rounded player toolbar
- lists are expressive segmented lists, Home rows are carousels, and toggles between views are connected button groups

The "Window", "Sidebar" and "Footer" sections below list what Roon has, not where DuxRoon puts it.

Sources:
- **[help:x]** = `https://help.roonlabs.com/portal/en/kb/articles/x`
- **[shot:x]** = screenshots of the official app:
  - **shot:247**: hifi.blog, Roon 2.0.47, Feb 2025, light theme
  - **shot:2042a** / **shot:2042b**: community.roonlabs.com, "Roon 2.0.42 and ARC 1.0.58 are live", dark theme
  - **shot:emm**: EMM Labs firmware page, "Roon 2.0 Albums"
  - **shot:2028**: headphonesty.com, Feb 2024, older sidebar

Anything without a source isn't known yet and must not be invented. Open questions are listed at the end.

## Window

- A left sidebar, a content area, and a footer bar across the full width at the bottom. [shot:247, shot:2042a]
- Content top bar:
  - left: back `<` [shot:2042a], plus forward `>` [shot:emm]
  - right: bookmark, search, profile avatar [shot:247, shot:emm]
- Tab toggles the sidebar ("navigation menu"). [help:keyboard-shortcuts]

## Sidebar

Top row: roon logo, settings gear, `⋯`. [shot:247]

The sections, in order:

1. **BROWSE** [shot:247]: Home, Genres, Live Radio, Listen Later, Tags, History.
   - Each signed-in streaming service gets its own entry here ("Qobuz" in [shot:2028]; "TIDAL" is in the browser list in [help:browsers]). DuxRoon shows the services whose `LoginStatus` is `LoginSucceeded` (4), live.
   - The TIDAL page holds What's New, TIDAL's Rising list, Playlists, Genres, your Favorites and Collections. Albums open the album page, with "+ Add To Library" there. [help:tidal]. DuxRoon adds Top and Masters, which the service exposes. Collections isn't mapped to a call yet.
2. **MY LIBRARY** [shot:247, shot:2042a]: Albums, Artists, Tracks, Composers, Compositions, My Live Radio, Folders.
3. **PLAYLISTS ›** [shot:247, shot:2042a]:
   - The header has a `+` and a `⋯`, and is followed by the playlist names.
   - The `+` creates playlists or smart playlists. [blog.roonlabs.com/smart-playlists]
   - Shown only while Settings › General › "Show playlists in the sidebar" is on. [help:playlists]

The current page's entry is highlighted in the accent colour. [shot:2042b]

## Footer (now-playing bar)

- **Left:** cover art, title, artist. With nothing loaded it reads "Nothing playing". [shot:247, shot:2042a]
- **Centre:** Roon Radio dot, previous, play/pause, next, queue button [shot:2042a]. Below them sits the seek bar, with elapsed time on the left and total on the right. [shot:2042a]
- **Right:** zone picker (device icon over the zone name), then the volume icon over the volume number. [shot:2042a, shot:247]
- **Interactions:**
  - Clicking the current track or the queue icon opens the queue. [help:the-queue]
  - Right-clicking the zone picker gives Transfer Zone, Zone Settings, Device Setup and Roon DSP. [help:zone]
  - The volume popup holds the zone switcher, a transfer (double-arrow) button, a Zone Settings gear, and a Displays button when Displays exist. [help:zone, help:displays]
  - A lyrics icon appears for library content, with a clock badge for real-time lyrics. [help:the-queue, via the help summary]

## Browser pages (Albums, Artists, Tracks, …)

- A big serif page title ("My Albums"), with a count under it: "1395 albums", or "9 of 2155 albums" when filtered. [shot:emm, shot:2042b]
- A **Play now** split button (primary, with a dropdown arrow). [shot:emm]
- Then a row of controls [shot:2042b, shot:emm]:
  - `› Focus`, a heart (favourites) toggle and a tag toggle.
  - The active Focus chips, each removable with `×`, plus "Create Smart Playlist".
  - On the right: the sort dropdown ("By date added", "By artist") and Filter.
- A cover grid with the title (bold) and artist under each cover. Badges on the cover show the streaming source and the version count ("2"). [shot:emm, shot:2042b]
- `/` opens the filter, Ctrl-G toggles Focus. [help:keyboard-shortcuts]
- My Albums mixes local and streaming albums. [help:albums]
- Sort includes most played and recently added. [help:albums]

## Home

- **Recent activity** with PLAYED / ADDED tabs and a Filter. Each cover shows "Added 9 days ago", the title, the artist and the format ("FLAC 44/16"). [shot:247]
- **Daily Picks**: 3–5 per day, per profile. Each pick says "Because you played…" and opens a set of albums you can play or Listen Later. The section is hidden when there's no streaming service or not enough history. [help:faq-daily-picks, help:discover]
- **New Releases for you** and **Discover**: collaborations, works, decades, labels and artists, with a refresh button. [help:discover]

## Queue

[help:the-queue]

- Opens with the current track under "Now playing".
- Loop and Shuffle sit at the top. Loop cycles queue → track → off, and while Loop is on Roon Radio won't start. [help:faq-where-s-the-loop-button]
- Roon Radio is a switch at the bottom.
- History:
  - Played tracks stay visible for the whole session.
  - Skipped tracks are grouped behind Expand.
  - "Jump to Now playing" appears once you scroll away from the current track.
- Clearing: "Clear upcoming", which then becomes "Clear all".
- The queue `⋯` menu has Add to playlist, Add to tag and Export, each with a choice of previously queued, upcoming or all.
- Per track:
  - a `⋯` menu with artist, album and remove
  - a six-dot drag handle
  - clicking the track gives "Play from here" or "Remove"
- Multi-select brings up a selection bar.

## Zones

[help:zone]

- **Grouping:** Group, pick zones, Save.
  - The group gets an auto name, "A + B", which can be renamed.
  - Ungroup reverses it.
  - Only zones of the same type can be grouped.
- **Transfer** moves the track, the queue and radio together.
- **Zone settings:** name, crossfade, volume leveling, volume limits, auto standby.
- Private zones are not shown.

## Album page

[help:albums]

- Top: play, start radio, add to library.
- Then the review, genres, ratings and browsable credits.
- Track list, with per-track play, Focus/Filter and `⋯`.
- Valence recommendations at the end.

## Playlists

[help:playlists]

- **Adding:** selection bar → Add To Playlist. The duplicate prompts come in three cases: single, all, some.
- **Editing:**
  - Edit renames a playlist, moves it to another folder or deletes it.
  - Remove tracks, or drag to reorder (the numbers update).
  - "+ Copy" makes an editable copy of an imported playlist.
- **Cover:** a custom cover from a file or URL, center-cropped.
- **Sync and folders:** TIDAL/Qobuz playlists sync both ways, and Copy/Move work between folders.
- **Column view:** a cogwheel with sortable columns.
- **Playing:**
  - Play Playlist queues everything.
  - Clicking a track queues it and the rest after it.
  - Right-click → Play queues only that track.
- **My Playlists page:** service folders (Qobuz, TIDAL, local folders) and a `+ New` menu (New playlist, New Smart Playlist, New folder). [shot:2042a]

## Tags, Folders, Search, Displays

- **Tags:**
  - Tag anything from `⋯`, the Tags button or the selection bar.
  - Manage Tags has search, tri-state checkboxes and New Tag.
  - Tags are shared or private per profile. [help:tags]
- **Folders:**
  - Drill down, play a folder recursively, favourite folders (pinned on top).
  - Corrupt files are shown in red. [help:browsing-your-folders-in-roon]
- **Search** (Ctrl-F): searches the library and streaming services, with a Library-only toggle. [help:albums]
- **Displays:** Display now / Start on playback / Don't start on playback. [help:displays]

## Keyboard shortcuts

[help:keyboard-shortcuts] (Ctrl on Linux)

| Key | Action |
|---|---|
| Tab | navigation menu |
| Ctrl-E | Now Playing / Queue |
| Ctrl-S | screensaver |
| Ctrl-Y | History |
| Ctrl-I | Editor |
| Ctrl-← / Ctrl-→ | back / forward |
| Space | play/pause |
| Ctrl-J / Ctrl-K | previous / next |
| Ctrl-↑ / Ctrl-↓ | volume |
| Ctrl-M | mute |
| Ctrl-B | bookmark |
| Ctrl-F | search |
| Ctrl-A / Ctrl-D | select all / none |
| Ctrl-T | stop |
| / | filter |
| Ctrl-G | Focus |

## Open questions (don't invent; find a source first)

- The full Now Playing screen layout (Ctrl-E) and the screensaver.
- The Artist page layout, and the Artists/Tracks/Composers browser layouts (grid or list).
- The full sort option lists per browser.
- The bookmark feature (Ctrl-B): what a bookmark stores and where bookmarks are listed.
