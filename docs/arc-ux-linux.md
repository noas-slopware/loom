# Roon ARC's screens in Loom's Linux frontends

Loom ARC on Linux is the normal frontend with `--arc`, on `arcd` instead of `loomd`. The pages are Loom's own; `arcd`
answers in `loomd`'s words (docs/arc-ipc.md), and what ARC has and Roon's remote app doesn't sits in each frontend's ARC
pages. What a page contains, its order, texts and defaults follow ARC (docs/arc-ux.md); the look follows the framework.
Loom-only extras stay.

Tags: [cap] seen on the wire, [core] and [app] learned by studying the Core and the ARC app, [inf] inferred, [impl] our choice.

## Where each ARC screen is

Kirigami and DMS files are relative to `src/frontends/<name>/qml`, GTK's to `src/frontends/gtk`.

| ARC | Kirigami | DMS | GTK |
|---|---|---|---|
| Sign-in, app keys, Roon Server and profile picker | `arc/ArcSignIn.qml` | `arc/ArcSignIn.qml` | `arc.cpp` |
| Home, Recent activity, Continue Listening | Home, `arc/ArcContinueCard.qml` | Home, `arc/ArcContinueCard.qml` | Home |
| My library browsers, Focus, album, artist, composition, playlist, TIDAL, Search | the same pages as with `loomd` | the same | the same |
| Downloads, Smart Downloads, offline mode | `arc/DownloadsPage.qml`, `arc/SmartDownloadsPage.qml` | `arc/DownloadsPage.qml`, `arc/SmartDownloadsPage.qml` | `pages/arc_*.cpp` |
| MUSE, its presets, Device setup, headphone EQ (OPRA) | `arc/ArcMuse*.qml`, `arc/ArcOpraPicker.qml` | `arc/ArcMuse*.qml`, `arc/ArcOpraPicker.qml` | `pages/arc_muse.cpp` |
| Output, exclusive and bit-perfect switch | `arc/ArcOutputPicker.qml` | `arc/ArcOutputPicker.qml` | `arc.cpp` |
| Settings: account, playback and downloads | `arc/ArcAccountSection.qml`, `arc/ArcPlaybackSection.qml` | the same names | `pages/arc_*.cpp` |

The command line has all of it as `loom --arc` commands (`loom(1)`), the terminal frontend as `loom-tui --arc` pages.

Left out: Car library sort (Linux has no car surface; the Android app has it), and ARC's privacy policy, terms and
"Improve this image" links (Roon's own services).

## Survey reading (round 3)

### My library browsers
| Browser | Sort menu (ARC order) | Default [app] | Other |
|---|---|---|---|
| Albums | Artist, Most played, Date added, Date, Album title, Random | `AlbumBrowserSort.artist`, ascending | Random: "New random sort" / "Your collection, reshuffled every time!" (client seed `randomSortSeed`, tip shown once). Header ⋯ "ALBUMS / N albums": Play now, Shuffle, Download N albums (N = download-supported). Focus button. |
| Artists | Artist name, Most played, Album count | `ArtistBrowserSort.name` | Rows "name" (native-script prefix). No header menu. |
| Tracks | Artist, Album title, Track title, Most played | `TrackBrowserSort.albumArtist` | Rows "title / artists · album". Header ⋯ "TRACKS / N Items": Play now, Shuffle. |
| Composers | Composer name, Most played, Composition count, then switch **Classical only** | `ComposerBrowserSort.name`, Classical only **on** | Classical only filters the list by `page.composerbrowser.items.is_classical` (client side; `requireIsClassical` preference, default true). |
| Compositions | Composer name, Date, Composition title, then switch **Classical only** | `CompositionBrowserSort.composerName`, Classical only **on** | Rows "title / year · composer". Filter by `page.compositionbrowser.items.is_classical`. |
| Playlists | Name, Track count, Length, Date modified | Date modified | **TIDAL** row on top (TIDAL playlists). Rows "name / N tracks · H hours", ⋯ per row. Header ⋯: New playlist..., New folder.... Empty: "You haven't created any playlists yet". |
| Downloads | Date downloaded, File size, Download format | `dateDownloaded`, descending | Tabs Your Downloads / Smart Downloads / Queued Downloads; rows "title / artist / OPUS 48 kHz, 256kbps · 6 MB"; header ⋯ "DOWNLOADS / N Item(s)": Play now, Shuffle, Remove N downloaded item(s) from device. |

### Menus
- Album ⋯: header title/artist; Play now, Add next, Add to queue (queue time), Start radio; Favorite,
  Listen Later, Download (downloaded: **Remove from downloads**), Add to playlist..., Add to tag..., Go to folder,
  Go to <artist>, Ban this album, Permanently delete from library.
- Album header download icon when downloaded: sheet header "<title> / OPUS · 6 MB · Balanced",
  **Remove from downloads**, **View all downloads**.
- Track ⋯: ... Go to composition, Go to folder, Go to <artist>, **Ban this track**.
- Track ⋯ in a playlist: Add to playlist..., **Remove from playlist**, Add to tag..., View credits,
  **Go to album**, Go to composition, Go to folder, Go to <artist>, Ban this track.
- Playlist ⋯ (row and page): header "name / N tracks · H hours"; Play now, Shuffle,
  Add next, Add to queue (queue time); Download, Add to playlist..., Move playlist..., Copy playlist,
  Rename playlist..., Delete playlist.
- Daily Mix ⋯: Add to playlist..., Save as a playlist....
- Composition ⋯: header "title / Composed by X"; Favorite, Add to tag..., Go to <composer>,
  Ban this composition.
- Composer ⋯: Play now, Start radio, Favorite, Listen Later, Add to tag..., Improve this image...,
  Ban this artist. ("Improve this image..." opens `https://go.roonlabs.com/ARC/artdirector-artist/`: excluded,
  Roon help link.)
- Download item ⋯: the album menu with Remove from downloads.

### Pages
- **Composition**: year, serif title, "Composed by <composer>" (link),
  "N RECORDINGS", "<period>, <N> minutes", favorite heart; ⋯ top right. Tabs **OVERVIEW / INFO**. Overview: Top
  performers (MORE), **All recordings** with a view/sort button ("Recordings by popularity"): menu VIEW Albums /
  Recordings, SORT BY Recording date / Release date / Popularity / Track, switch **Only complete performances**.
  Recording rows: title, length, ⋯, cover, RELEASE DATE, PERFORMED BY, APPEARS ON, COMPOSED BY, PERFORMED (date,
  venue). INFO: Parts (numbered). Wire: `POST /browse/composition/{recordings,albums}` `{compositionId, ordering,
  ascending, requireIsComplete}`; [app] defaults `RecordingsDetailsBrowserSort.popularity` / `AlbumsDetailsBrowserSort
  .popularity`, descending; Core orderings `Popularity, Date, ReleaseDate, OriginalReleaseDate, AlbumTitle, Title`
  (tracks) and `Popularity, ReleaseDate, OriginalReleaseDate, Title` (albums); anything else throws.
- **Composer**: header portrait with "First | Last" name, Play now + heart; header icons Listen
  Later and ⋯. Tabs **OVERVIEW / INFO / DISCOGRAPHY / COMPOSITIONS**. Overview: **From my library** (sort "By
  popularity"), **Compositions in my library** (MORE; rows "title / Composed by X"), **Recommended albums**
  (DISCOGRAPHY; "Album • date / title"), **Notable Compositions** grouped by form (SONGS, BALLETS, NOCTURNES; rows
  "title / year"), **Similar composers**, **Top conductors of <composer>** (MORE).
- **Artist** (round 1): tabs OVERVIEW / INFO / DISCOGRAPHY; Popular / My library tabs above the tracks.
- **Album**: "All discs" chip and "Disc N / N tracks, M min" headers; RECOMMENDED ALBUMS at
  the end. A single: "All tracks also performed by <artist>", then the track, then a discography block with tabs
  **Selected discography / My library**.
- **Playlist**: title, "N tracks · H hours", Play now, Shuffle, rows "title / artist · album" with ⋯.
- **Daily Mix**: name, "Featuring ...", "N tracks | 1hr 26min", Play now, Shuffle, rows.
- **Daily Picks**: Home shows a pager of cards, one per `page.home.daily_picks` box (date, "Daily Picks",
  "Recommendations from A, B, and C" / "New releases from ..."); the second card peeks. The detail page:
  header "DECEMBER 12TH / Daily Picks", collage, "Your Daily Picks (N)", album rows with ⋯.
- **Downloads**: see the table.
- **Device setup** (MUSE gear): close X, serif title, device icon + name, a chip with the max rate
  ("48 kHz", status dot).
- **MUSE**: presets row with a device-type icon per preset.
- **TIDAL**: tabs WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION; What's new: Mixes for you
  (MORE, Play now), Recommended new tracks, Suggested new albums, Popular playlists on TIDAL, Your listening history.
- **Offline mode**: bottom banner "Offline mode enabled"; Home keeps the last loaded sections; My
  library unchanged; Albums: "No albums match the selected filters" + Reset when nothing is downloaded; Search answers
  a search done before from what was loaded, track rows the device can't play are marked **Unavailable**.

### Settings
Header shows the app language ("English"; 16 choices). ROON SERVER card. PROFILE (avatar + name,
Offline mode). BROWSING: Theme (Dark / Light / Device theme), Show hidden tracks and albums, Folder browser shows
cover art, Album dates for sorting (Original release date / Release date), Name for artist sorting (First name /
Last name), Name for composer sorting (First name / Last name), Name for compilation sorting (Use album title /
Use "Various artists"), Editorial sources (Edit: "Roon can display long form text ..." + ordered list), Language
preferences for names (Edit: "Roon will try to display album and artist names in the languages you can read ...").
LISTEN LATER: Show Listen Later on Home. PLAYBACK: Automatically pick best quality, Volume leveling (Off / Auto /
Track / Album), DSD Playback Strategy, Enable USB Driver (BETA). ROON RADIO: Filter explicit content, Limit to library.
DOWNLOADS: Download on Wi-Fi only, Download quality (Original Format / CD Quality / Balanced / Bandwidth Optimized),
Smart Downloads (Configure), storage line, Remove all downloads from device. CAR LIBRARY SORT: Albums (A-Z by artist /
Recently added / Most played), Artists (A-Z by name / Most played), Playlists (A-Z by name / Track count / Length /
Date modified). ABOUT: Software version, Privacy policy, Terms and Conditions, Copyright information, Disconnect from
<Core>.
