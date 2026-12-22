# Roon ARC: screens, flows and texts (survey, ARC 1.88.451, 2026-12-11)

What the real app shows, driven against a real Core. UX (what exists, order, texts, flows) comes from here; the look comes from the KDE HIG (Kirigami) and Material 3 Expressive (Android).

Tags: [cap] seen on the wire, [core] and [app] learned by studying the Core and the ARC app, [inf] inferred, [impl] our choice.

## Shell

- Bottom navigation, 4 tabs: **Home**, **Search**, **My library**, **DSP** (labelled "DSP", page title "MUSE").
- Mini player above the tabs: art, title, artists, play/pause, progress line. Tap opens Now Playing.
- Home header: ARC logo, then three icons: **Listen Later** (clock with check; not a history page), downloads, settings (gear).

## Onboarding

1. "All your music, everywhere you go." + **Continue**; footer "By continuing, you agree to the Terms and Conditions and the Privacy policy", **Language**, **Need help?**
2. "Login to your Roon account" + **Login** (browser SSO).
3. Account row (name, email, back arrow) + Core card: name, status dot "Online and ready", **Connect**.
4. Notification permission prompt (Android only).
5. "Who's listening today?": profile avatars.

## Home, top to bottom

1. **RECENT ACTIVITY**: tabs **Played** / **Added**, **MORE**. Horizontal row. First tile may be **Continue Listening** ("CONTINUE", count "N tracks left", "from <zone>", dismiss x; caption "Continue Listening / With <artists>"). Then album / "Track" tiles.
2. **Listen Later** banner with **MORE**; empty: "You're all caught up" / "Go find more stuff to add to Listen Later."
3. **Because you played <title> by <artist>** banner.
4. **Daily Picks** card: date ("DECEMBER 11TH"), "Recommendations from <artists>".
5. **NEW RELEASES FOR YOU** (**MORE**), tabs **Albums** / **Singles**: wide tiles (artist, title, date, cover).
6. **Your Daily Mixes**: large "DAILY MIX" cards (name, "Featuring ...").
7. **Playlists by Roon** (**MORE**): editorial playlists.
8. **Your recent artists** (**MORE**): round portraits.
9. Feature banners: "PERFORMING THE MUSIC OF <composer>" and "COLLABORATORS <a> and <b>", each with **PLAY TRACKS**.
10. **TIDAL Playlists** (**BROWSE TIDAL**): playlist tiles "Playlist / <name> / TIDAL".
(Section list and order come from the Core's `/pages/home` fragments; render what arrives, in order.)

## Search

- Field "Search for artists, tracks, albums, etc." with clear button.
- Empty state: **RECENT** list (each with remove x), then **Services** chips (TIDAL).
- Typing = instant results list: rows "Artist | ...", "Album | ...", "Track | ...".
- Enter = full results: **Top result** card, **Artists** row, **Albums** row, **Tracks** (**MORE**), **Composers**.

## My library

- List: **Albums, Artists, Tracks, Composers, Compositions, Playlists, Folders, Downloads**.
- Albums browser: title with sort ("New random sort", "Your collection, reshuffled every time!"), **Focus** button, sort label right ("Artist"), list rows (title | artist).
- Playlists: sort "Date modified", **TIDAL** entry, rows "<name> | N tracks · H hours".
- Downloads: tabs **Your Downloads**, **Smart Downloads**, **Queued Downloads**, sort "Date downloaded"; empty: "You haven't downloaded anything yet", **Find music to download**, **Set up Smart Downloads**.

## Album

- Top bar: back, **download**, **Listen Later** (clock +), **⋯**.
- Cover, title, album artist, release date, **Play now** (pill) + **favorite** (heart).
- Tabs **TRACKS** / **INFO** / **CREDITS**. Track rows: title, "Performed by ...", ⋯. The playing row shows an equalizer marker.

## Artist

- Header name (plus native name), **Play now**.
- Popular tracks (**MORE**), **Albums in my library** with sort ("By popularity"), date-captioned album tiles, **Show more**.
- **Recommended albums**, **DISCOGRAPHY**, **Similar artists** ("If you like ..."), **NEW RELEASES FOR FANS OF <ARTIST>** (**MORE**), footer "Groups formed in <country>" chips.

## Playlist

- Title, "N tracks · H hours", **Play now**, **Shuffle**, rows "title | artist · album".

## Now Playing

- Top: collapse chevron, quality pill ("High Quality" with status dot), signal-path/MUSE button (opens the MUSE sheet, "Playing to <device>").
- Big cover, title, artists, seek bar with elapsed/total, controls: repeat, previous, play/pause, next, shuffle.
- Bottom row: **queue**, **favorite**, **lyrics** (mic), **⋯**.
- Empty: "Nothing playing" / "Go find something to play!".
- Queue sheet: **Roon Radio** toggle ("Starts after the music ends"), **Queue**, **Clear upcoming**, **Upcoming** rows.
- Track ⋯ menu (also on rows): header "title | artist · album", **Play now, Add next, Add to queue** (shows queue length), **Start radio, Favorite, Listen Later, Add to playlist..., Add to tag..., View lyrics, View credits, Go to album, Go to composition, Go to folder, Go to <artist>**.

## MUSE / DSP

- "MUSE / Precision Audio Control". **Presets** row (**EDIT**): New preset + saved presets (synced per account via the cloud `/2/arc/sync`).
- "Playing to <device>" + settings gear.
- Tiles with switches: **Equalizer**, **Headphone EQ**, **Crossfeed** ("700 Hz · +6dB"), **Volume leveling** ("Auto"), **Balance** ("L: 0dB · R: 0dB"), then rows **Sample rate conversion** ("For Compatibility Only"), **DSD**, **Headroom management** ("Auto").
- Equalizer: 5 bands, each "gain · freq · Q", band selector 1-5, filter type (Low shelf ...), gain/Hz/Q fields, **Save EQ preset**. All DSP runs on the device, not the Core.

## TIDAL

- Title TIDAL, **Mixes for you** (**MORE**, **Play now**), **Recommended new tracks**, **Suggested new albums**, **Popular playlists on TIDAL**, **Your listening history**.

## Settings

- Header: language ("English"). Card **ROON SERVER**: Core name, app version/build, "Signed in as <email>", **ARC**, connection status rows **Connection**, **Cloud**, **Roon Server** with **Status**.
- **PROFILE**: profile, **Offline mode**.
- **BROWSING**: **Theme** (Dark), **Show hidden tracks and albums**, **Folder browser shows cover art**, **Album dates for sorting** (Original release date), **Name for artist sorting** (First name), **Name for composer sorting** (Last name), **Name for compilation sorting** (Use album title), **Editorial sources** (Edit), **Language preferences for names** (Edit).
- **LISTEN LATER**: **Show Listen Later on Home**.
- **PLAYBACK**: **Automatically pick best quality**, **Volume leveling** (Auto), **DSD Playback Strategy**, **Enable USB Driver** (BETA).
- **ROON RADIO**: **Filter explicit content in Roon Radio**, **Limit Roon Radio to library**.
- **DOWNLOADS**: **Download on Wi-Fi only**, **Download quality** (Balanced), **Smart Downloads** (Configure), storage line ("Internal Storage | Used · 1.7 GB | Roon · 0 B | Free · 8.0 GB"), **Remove all downloads from device**.
- **CAR LIBRARY SORT**: Albums (A-Z by artist), Artists (A-Z by name), Playlists (A-Z by name).
- **ABOUT**: Software version, Privacy policy, Terms and Conditions, Copyright information, **Disconnect from <Core>** (confirm dialog "This will disconnect you from <Core>. Continue?" Cancel / Disconnect).

## Round 2 survey (2026-12-11, ARC 1.88.451)

### Signal path sheet (tap quality pill while playing)
- Title = quality name ("High Quality"), subtitle "Click on any stage of the path to learn more". Close X top left.
- Stages, each with a quality star: **Source** "FLAC 48 kHz 24bit 2ch"; **Streaming to ARC** "MUSE Precision Audio Control"; **Bit depth conversion** "24bit to 64bit Float"; **Volume leveling** "-8.9dB"; **Bit depth conversion** "64bit Float to 24bit"; **Output** "<device model>" (green dot).
- While paused the pill shows only a dot and does nothing.

### Lyrics: inside Now Playing, not a separate page
- The mic button (bottom row) toggles lyrics mode; it shows a filled accent circle when on.
- The big cover is replaced by lyrics filling the top; the cover shrinks to a small row (thumb + title + artist) above the seek bar. Controls stay.
- Synced (LRC): current line block bright white and large, past and future lines dimmed; top and bottom fade out; auto-scrolls. The quality pill shows "High Quality" with a green dot while playing.

### Track ⋯ sheet
- Header: cover, title, "artist · album", close X right.
- **Top row of four round icon buttons** with labels: Play now, Add next, Add to queue (**second line is the queue's total duration, e.g. "49:53", not a count**), Start radio. Divider.
- List: Favorite, Listen Later, Add to playlist..., Add to tag... / divider / View lyrics, View credits, Go to album, Go to composition, Go to folder, Go to <artist>.

### Credits: bottom sheet over Now Playing
- Header: cover, playing-bars icon + title, "artist · album", a small library/format icon line; close X.
- Section "Composers and performers": two-column rows, role right-aligned in UPPERCASE grey (PRIMARY ARTIST, COMPOSER, LYRICIST, ARRANGER), name left-aligned in accent colour (tappable -> artist page). Grouped by role in credit order.

### Focus sheet (Albums browser "Focus" button)
- Full-height bottom sheet, title "Focus" with sliders icon, close X. Footer fixed: **Reset** (grey) | **Apply (N)** (accent, N = live result count from `/focus/albumbrowser`).
- Sections, each collapsible (chevron), in order: **Genres** (with a two-rings any/all mode icon), **Release date** (From / To year fields + **Set**), **Performers** (rings icon), **Composers**, **Production**, **Most played** (chips Top 25/50/100/250/500/1000 played), **Played in the last** (chips Day, Week, Month, 3 Months, 6 Months, Year, All time), **Added in the last** (same chips), **Album Type** (Single, Main, EP, Soundtrack, Other ... with counts), **Other** (MQA, Live, Compilation ...), **Labels**, **Storage Locations** (Music, TIDAL Library).
- Checkbox rows "Name (count)", top 3 then **View more**. Counts are the Core's histograms.
- Selecting adds a chip at the top ("+ Stage & Screen x"; the + marks include), recomputes every other section's histogram and the Apply count live (Performers changed to the genre's performers).
- Applied focus shows on the browser (Focus button state) and filters the list.

### Downloads
- Title "Downloads". Two big buttons on top: **Find music to download** | **Set up Smart Downloads**. Tabs **Your Downloads / Smart Downloads / Queued Downloads**, sort label right "Date downloaded". Empty: "You haven't downloaded anything yet".

### Smart Downloads setup
- Title "Smart Downloads" with download icon and an on/off switch in the header.
- **STATUS** card: "Your favorite music, downloaded automatically." (a collage of bundled sample covers: Roon artwork, not ours), button **Enable Smart Downloads**, warning "You must have at least 10 GB of free space to use Smart Downloads."
- **STORAGE** card: "<N> days of music" left, right "Not enough free space" (warning icon) + "<x> GB Free"; slider with a value bubble ("5 GB"), "<y> GB Total"; fun line with an emoji, e.g. "🚗 Enough music for a drive from Rio de Janeiro to Asunción".
- **QUALITY**: "Balanced". Footer **Submit feedback** (Roon support link: excluded, no-marketing rule).

### MUSE sub-screens (all run on the device; each is a full page: close X, big serif title, status dot, on/off switch where the tile has one, a description paragraph, then controls)
- **Presets row** on the DSP tab: "New preset" + the account's synced presets, **EDIT**. Presets sync through the cloud (`/2/arc/sync`).
- **Headphone EQ**: OPRA ("OPRA from Roon") logo + ⋮, text "OPRA is an open, community-maintained directory of product information and EQ compensation curves that optimize a wide range of headphone models. For more information or to contribute see here." Graph -24..+24 dB, 20 Hz..16 kHz, with a card "Select your headphones / Browse by manufacturer or model and find the perfect preset for you. [Select]". Picker sheet "Select headphone preset": search "Search by model name or manufacturer", grid of manufacturer logo tiles (Sennheiser, Sony, Moondrop, beyerdynamic, KZ, AKG, HIFIMAN, FiiO, Audeze, ...). Data from `https://opra.roonlabs.net/` ([app] log string "OPRA database loading cache hit").
- **Crossfeed**: text "Crossfeed provides a more authentic and immersive listening experience by simulating the sound of speakers when using headphones. This effect is most noticeable in early stereo recordings where instruments are hard-panned to each side." Chips LOW / MEDIUM / HIGH (presets), sliders **Frequency** (700 Hz) and **Feed level** (+6 dB).
- **Volume leveling**: text about EBU R128 and the Music Loudness Alliance. Chips AUTO / TRACK / ALBUM, sliders **Target volume level** (-14 LUFS) and **Volume adjustment when loudness is unknown** (-5 dB).
- **Balance**: text "The balance control in ARC is tailored to the headphone listener ...". Sliders **Left gain** / **Right gain** (0 dB, attenuation only), switch **Enable Mono mode**.
- **Sample rate conversion**: dropdowns **Sample rate conversion** ("For Compatibility Only") and **Sample rate conversion filter** ("Precise, Minimum Phase (default)").
- **DSD**: dropdowns **DSD to PCM Filter** ("Recommended (30kHz Low Pass Filter)"), slider **DSD to PCM Gain** (+6 dB), dropdown **Sigma-Delta modulator** ("5th order (CLANS) (default)").
- **Headroom management**: text about clipping, dropdown **Headroom management** ("Automatic").
- **Presets EDIT**: page "Presets": "New preset" (+ circle), then every preset as a row with drag handle (reorder), round device-type icon (car, USB dongle, earbuds, over-ear headphones, USB stick), name, ⋯ menu. Presets carry a device type (ARC ties presets to outputs; auto-select per output is not checked).

### Home header icons (correction to arc-ux.md "Shell")
- The clock-with-check icon opens **Listen Later**, not a history page. Then downloads, then settings gear.
- Home tiles carry a small source badge at the cover's bottom left (TIDAL logo or library icon).

### Listen Later page
- Back + search icon; header banner: 2x2 collage (profileSettings.listenLaterImageUris) + big serif "Listen Later".
- Section "<N> item(s)" with ⋯ (bulk menu: Mark all as unplayed / Clear all); rows: cover, title, artist, source icon, ⋯. Pending items include tracks.
- Divider "<N> played items": rows with a circled X (remove) and ⋯. Played = `status: "played"` items.
- Home's Listen Later banner said "You're all caught up" while one pending item (a track) existed: which pending items Home counts is not known (likely albums only, or a played filter).

### Settings, PLAYBACK and quality
- **Automatically pick best quality** switch (on by default). Off -> two dropdown rows **WiFi** (default "Original Format") and **Cellular** (default "Balanced").
- Quality options, in order: **Original Format**, **CD Quality**, **Balanced**, **Bandwidth Optimized** (wire `original`, `cd`, `lossyHigh`, `lossy`). The label for `lossyHigh` is "Balanced" (the Kirigami client's "High Quality (lossy)" is wrong). The NP pill names the quality actually playing ("High Quality" seen with auto on for a FLAC 48/24 source).
- Then Volume leveling (Auto), DSD Playback Strategy (dropdown), Enable USB Driver (BETA, Android only).
- **ROON RADIO**: Filter explicit content in Roon Radio; Limit Roon Radio to library (map to `filterExplicitContent`, `limitToLibrary` in /radio/session/new).
- **DOWNLOADS**: Download on Wi-Fi only (on), Download quality (Balanced), Smart Downloads (Configure), storage line "Internal Storage | Used · x GB | Roon · y B | Free · z GB", Remove all downloads from device.
- **CAR LIBRARY SORT** (Android Auto/CarPlay library order): Albums "A-Z by artist", Artists "A-Z by name", Playlists "A-Z by name".
- **PROFILE**: avatar, name, **Offline mode** switch.

### Album page and ⋯
- Header icons: back; right: **download**, **Listen Later** (clock+), **⋯**. Hero: cover, serif title, artist, date ("January 1, 2001"), **Play now** pill + round heart. Tabs **TRACKS, INFO, CREDITS, VERSIONS**. Track list with disc/work headers; played tracks look dimmed? (check).
- ⋯ sheet: header cover/title/artist + X; round buttons Play now, Add next, Add to queue (queue duration "41:50"), Start radio; then **Favorite, Listen Later, Download, Add to playlist..., Add to tag...** / divider / **Go to folder, Go to <artist>, Ban this album, Permanently delete from library**. No Share entry in ARC 1.88.
- **VERSIONS** tab: "<n> library version(s)" (library icon), "Currently viewing" (accent) above the current one; rows cover/title/artist/source icon, download button, ⋯. Streaming versions follow (TIDAL) when present.
- **INFO** tab: genre chips ("POP/ROCK", tap -> genre page), stats line "54 min | Album | FLAC 48 kHz 24bit | <DR icon> 4 | Added January 1, 2001", then review/labels etc.

### Genre page (from a genre chip)
- Big title "Pop/Rock", **Start radio** button (genreRadio).
- Sections: **Albums in my library** (MORE), **Artists in my library** (MORE), **New releases for fans of <GENRE>**, **Recommended albums**, **Recommended Artists**, **Subgenres** (grid of genre tiles: Alternative/Indie Rock, Asian Pop, Dance-Rock, Glam Rock, Heavy Metal, ...). Maps to `/pages/genre` fragments (spec 5).


## Round 3 survey (2026-12-12, ARC 1.88.451, a real Core)

Defaults come from ARC's `*BrowserPreferences` [app] where the survey could only show a remembered choice.

### Library browsers

- Title bar: back, large serif title, **search** (text filter), and **⋯** on Albums, Tracks, Playlists and Downloads only (Artists, Composers and Compositions have no ⋯).
- Filter row: **Focus** (outlined pill, sliders icon) on Albums, Artists, Tracks, Composers and Compositions; then round icon toggles: **heart** (favorites, `requireFavorite`), **tag** (tag filter, `requireTagIds`), and on Albums and Tracks a **download** toggle (downloaded only, `requireDownloadedIds` / `requireIsDownloaded`). Playlists: only the download toggle. Sort label at the right with an arrow (up = ascending); tapping it opens **SORT BY** with an arrow on the chosen sort; choosing it again flips the direction.
- Rows: cover (portraits round; no photo = initials in a grey circle), title, subtitle, **⋯** per row. Subtitles: Albums "<album artist>"; Tracks "<artists> · <album>"; Compositions "<year> · <composer>"; Artists and Composers none. Names follow the name-language preference ("Mina Alder", not "Mina Alder|<native name>"): rows come from the objects (`/metadata`), the page's `items.filter` keys are only for the text filter ([core] `TextFilterKeys`).
- Sorts (in order) and defaults ([app] `*BrowserPreferences`):
  - Albums: **Artist** (default, `album_artist`), Most played, Date added, Date, Album title, Random. Random shows a one-time tip "New random sort / Your collection, reshuffled every time!" (`showRandomSortTooltip`, `randomSortSeed`: a client shuffle).
  - Artists: **Artist name** (default), Most played, Album count.
  - Tracks: **Artist** (default, `album_artist`), Album title, Track title, Most played.
  - Composers: **Composer name** (default), Most played, Composition count; divider; **Classical only** switch, on.
  - Compositions: **Composer name** (default), Date, Composition title; divider; **Classical only** switch, on (`requireIsClassical`). Rows read like "Quiet Window (theme by Mina Alder) | 1901 · Mina Alder"; composers are ordered by last name with "Name for composer sorting" = Last name.
  - Playlists: Name, Track count, Length, **Date modified** (default).
- Header ⋯ sheet: header "<KIND> | <N> albums" (Albums: "ALBUMS | N albums"; Tracks: "TRACKS | N Items"), round **Play now**, **Shuffle**; Albums adds **Download N albums** (the download-supported ones). Playlists ⋯: header "Playlists", **New playlist...**, **New folder...**.
- Playlists list: playlist folders first as tiles (TIDAL folder with the TIDAL logo), then the playlists at the top level: 2x2 collage, "<name> | N tracks · H hours", ⋯. A folder opens its own list ("TIDAL playlists"; empty: "You haven't created any playlists yet").

### Composition page

- Top bar: back, ⋯. Hero (no art): year "1901", big serif title, "Composed by <composer>" (link), "N RECORDINGS", "Modern, 9 minutes" (period, length), round heart.
- Tabs **OVERVIEW** / **INFO**. OVERVIEW: **Top performers** (MORE) as large portrait cards, then **All recordings**: a library toggle (round icon) and the view/sort label "Recordings by popularity". Recording rows: title, duration, ⋯, cover, then label/value pairs RELEASE DATE, PERFORMED BY, APPEARS ON, COMPOSED BY, PERFORMED (date and venue).
- View/sort menu: **VIEW**: Albums, Recordings (default); **SORT BY**: Recording date, Release date, **Popularity** (default), Track; divider; **Only complete performances** switch (off). ([app] `CompositionRecordingsBrowserPreferences` `RecordingsDetailsBrowserSort.popularity`, `requireIsComplete`; `CompositionAlbumsBrowserPreferences` `AlbumsDetailsBrowserSort.popularity`.)
- INFO: **Parts**, one line per part, sub-parts indented with a bar.
- ⋯ sheet: header "<title> | Composed by <composer>"; **Favorite**, **Add to tag...**; divider; **Go to <composer>**, **Ban this composition**.

### Composer page

- Hero: full-bleed photo, name split over two lines (first / last: "Mina | Alder"), **Play now**, round heart. Top bar: back, Listen Later (clock +), ⋯.
- Tabs **OVERVIEW**, **INFO**, **DISCOGRAPHY**, **COMPOSITIONS** (plain artists have the first three).
- OVERVIEW: **From my library** with sort "By popularity" (album tiles with date); **Compositions in my library** (MORE): cards "<title> | Composed by <composer>" with ⋯ (`page.artist.library_compositions`); **Recommended albums** (DISCOGRAPHY link): "Album • <date> | <title>"; **Notable Compositions** grouped by form, each group "SONGS >", "BALLETS >", "NOCTURNES >" with cards "<title> | <year>" (`page.artist.notable_compositions {forms:[{form, localizedForm, compositions}]}`); **Similar composers** (two-column portraits, `page.artist.similar_composers`); **Top conductors of <composer>** (MORE, large portrait cards, `page.artist.top_conductors_of`).
- ⋯ sheet: header "<name>"; round **Play now**, **Start radio**; **Favorite**, **Listen Later**, **Add to tag...**, **Improve this image...**, **Ban this artist**.

### Album page

- Top bar: back, **download** (state icon), Listen Later, ⋯. Hero: cover, title, artist, date, **Play now**, round heart. Tabs **TRACKS / INFO / CREDITS** (VERSIONS only when there are other versions).
- TRACKS: **All discs** dropdown (disc filter) on multi-disc albums; disc headers "Disc 1 | N tracks, M min" with a round play button; rows "<title> | Performed by ...", ⋯. After the list: **RECOMMENDED ALBUMS**.
- A single's page: "All tracks also performed by <artist>" above the list; under the tracks the artist's discography block: artist name in caps ("MINA ALDER") with tabs **Selected discography** / **My library**.
- Album ⋯: round Play now, Add next, Add to queue (queue time), Start radio; **Favorite, Listen Later, Download** (downloaded: **Remove from downloads**), **Add to playlist..., Add to tag...**; **Go to folder, Go to <artist>, Ban this album, Permanently delete from library**.
- Track ⋯ on an album page: round buttons; **Favorite, Listen Later, Add to playlist..., Add to tag...**; **View lyrics, View credits, Go to composition, Go to folder, Go to <artist>, Ban this track** (no Go to album: you are on it).
- Download icon of a downloaded album: sheet "<title> | OPUS · 6 MB · Balanced" (format, size, quality), **Remove from downloads**, **View all downloads**.

### Playlists

- Page: back, download, ⋯; 2x2 collage, serif title, "N tracks · H hours", **Play now**, round shuffle; rows with a drag handle (own playlists), cover, "<title> | <artists> · <album>", source icon, ⋯.
- Playlist ⋯ (page and row are the same): header "<name> | N tracks · H hours"; round **Play now, Shuffle, Add next, Add to queue** (queue time); **Download, Add to playlist..., Move playlist..., Copy playlist, Rename playlist..., Delete playlist**.
- Track ⋯ in a playlist: **Favorite, Listen Later, Add to playlist..., Remove from playlist, Add to tag...**; **View credits, Go to album, Go to composition, Go to folder, Go to <artist>, Ban this track**.

### Daily Mix and Daily Picks

- Daily Mix page: big image, serif "<name> Mix" ("Mina Alder Mix"), "Featuring Juno, Lumi, Vesper and more", "N tracks | 1hr 26min", **Play now** + round shuffle, track rows with ⋯. ⋯: header "<name> Mix", **Add to playlist..., Save as a playlist...**.
- Daily Picks page: header "DECEMBER 12TH / Daily Picks", collage banner, "Your Daily Picks (N)", rows "<album> | <artist>" with source icon and ⋯.

### Home

Same sections as rounds 1-2, ending with TIDAL Playlists. Daily Mix cards: "DAILY MIX | Mina Alder Mix | Featuring Juno, Lumi, Vesper, Ansel, wren and more". Daily Picks card: "DECEMBER 12TH | Daily Picks | Recommendations from Juno, Lumi, and Vesper". No "What you've been listening to" and no "Local stations" (Loom shows both from the Core's fragments).

### Downloads

- Title bar: back, search, ⋯. **Find music to download** | **Set up Smart Downloads**; tabs **Your Downloads / Smart Downloads / Queued Downloads**; heart and tag toggles; sort "Date downloaded".
- Sort: **Date downloaded** (default), **File size**, **Download format**.
- Rows: cover, "<title> | <artist> | OPUS 48 kHz, 256kbps · 6 MB", downloaded check, ⋯ (the album menu with **Remove from downloads**).
- Page ⋯: "DOWNLOADS | 1 Item", round **Play now, Shuffle**, **Remove 1 downloaded item from device**.

### Offline mode

- Settings PROFILE **Offline mode** switch; while on, a white bar **Offline mode enabled** sits at the very bottom on every page.
- Home keeps the pages it had (Recent activity, Listen Later, New releases ...). My library list unchanged. Albums: Focus disabled, download toggle on, "No albums match the selected filters" + **Reset** when nothing is downloaded. Search keeps RECENT and Services; a search answers from what is cached, unplayable tracks marked **Unavailable**.

### MUSE

- Presets row: round icon per preset by device type (car, USB dongle, earbuds, headphones), "New preset" (+).
- The gear next to "Playing to <device>" opens **Device setup**: close X, serif title, the device row (phone icon + name), its rate chip "• 48 kHz".

### Settings

- Header right: the app **language** ("English") opens LANGUAGE: English, Deutsch, Français, Nederlands, Polski, Svenska, Norsk, Русский, Italiano, Magyar, 简体中文, 日本語, 한국어, Español, 繁體中文, Português Brasileiro.
- Theme: **Dark, Light, Device theme**. Album dates for sorting: Original release date, Release date. Name for artist sorting: First name (default), Last name. Name for composer sorting: First name, Last name (default). Name for compilation sorting: **Use album title** (default), **Use "Various artists"**.
- **Editorial sources** page: text "Roon can display long form text like album descriptions and artist biographies from multiple sources."; rows with drag handle, language overline, name, switch: ENGLISH TiVo album reviews, ENGLISH English Wikipedia, ENGLISH TiVo artist biographies, ENGLISH TiVo composition synopses (the four on), then the other Wikipedias (DEUTSCH Deutschsprachige Wikipedia, FRANÇAIS Wikipédia en français, NEDERLANDS, POLSKI, SVENSKA, NORSK, DANSK, РУССКИЙ, ITALIANO, MAGYAR, 汉语, 漢語, 日本語, 한국어, ESPAÑOL, TIẾNG VIỆT, ภาษาไทย, PORTUGUÊS, УКРАЇНСЬКА, SIMPLE ENGLISH). Wire: `<source>:<language>` pairs ([app] map of 24).
- **Language preferences for names** page: text "Roon will try to display album and artist names in the languages you can read. Tell us which languages you can read and prioritize the languages you're most comfortable with."; rows with drag handle and switch, enabled ones first in priority order (English, on, the last one cannot be turned off), then the others by name: Dansk, Deutsch, Español, Français, Italiano, Magyar, Nederlands, Norsk, Polski, Português, Svenska, Tiếng Việt ... (rest of the list [inf] from ARC's table).
- Volume leveling: Off, Auto, Track, Album. Download quality: Original Format, CD Quality, Balanced, Bandwidth Optimized. CAR LIBRARY SORT: Albums A-Z by artist / Recently added / Most played; Artists A-Z by name / Most played; Playlists A-Z by name / Track count / Length / Date modified.
- ABOUT: Software version "RoonARC 1.88 (451)", Privacy policy, Terms and Conditions, Copyright information (View), **Disconnect from <Core>**.

## ARC vs Loom Android (round 3 gap list)

Status after this round: **done** (file) or **not done** (why). Loom-only extras are kept and listed as such.

Files below are under `android/app/src/main/kotlin/codes/noa/arc/` unless they start with `android/` or `tests/`.

**Sync and status (live bugs)**
1. Synced library lost on restart: SyncState was memory only while the token was kept, so the Core answered "no changes" and Playlists was empty. **done**: the state is kept with its token per Core in `sync-<coreId>.json` (`data/ArcRepository.kt` loadSyncState/saveSyncState, `android/proto/.../SyncState.kt` toJson/fromJson); a token without its state is dropped (full sync). Playlist folders and `profileSettings` are synced too. Tests `AppMockTest.k_syncedLibraryOutlivesARestart`, `SyncStateTest`.
2. Settings Cloud row said "Signed out" when no email was known. **done**: `ConnState.signedIn` follows the session on every change (`data/ArcRepository.kt`, `ui/screens/SettingsScreens.kt`).

**Library browsers**
3. Rows drawn from the filter keys: tracks showed the album title (the same title on every row), artists "Mina Alder|<native name>". **done**: rows come from `/tracks` and `/metadata` for what is on screen (`data/ArcRepository.kt` browserRows, `ui/BrowserPane.kt`); compositions read "1901 · Mina Alder".
4. Only the first sorted list was used, no sort menu, Loom defaults ("Date added", "Name"). **done**: every `items.sorted.<key>` kept, ARC's SORT BY per list with its labels and arrow, choosing again flips (the Core's `_ascending` list or reversed, fallback last), defaults from `*BrowserPreferences`, remembered per browser (`ui/model/Browser.kt`, `ui/screens/BrowserScreen.kt` SortMenu, `data/Settings.kt` browserPrefs).
5. Classical only (Composers, Compositions; on by default). **done** (`items.is_classical`; `ui/model/Browser.kt`). Loom had listed every composition and composer.
6. Random sort with "New random sort" tip. **done**: a seeded shuffle kept until Random is chosen again; the tip shows once (`ui/BrowserPane.kt`).
7. Filter row: Focus on all five browsers (Loom: Albums only), heart, tag filter, download filter. **done**: Focus for Artists/Tracks/Composers/Compositions from `/focus/<x>browser` (`ui/model/Focus.kt` GenericFocus, `ui/screens/ObjectMenus.kt` GenericFocusContent); heart = `requireFavorite`, tag = `requireTagIds` (tag picker), download = what is on the device, filtered locally as ARC does (Albums, Tracks, Playlists). Focus criteria keep the Core's types (sample rates and bit depths are integers: `FocusHelpers.PopulateInt`); test `AppMockTest.p_tracksFocus`. The Favorites chip became ARC's heart toggle. Loom extra kept: the row count next to the sort.
8. Title bar search (text filter) and ⋯ on Albums, Tracks, Playlists. **done** (`ui/screens/BrowserScreen.kt`); header sheets "ALBUMS | N albums" Play now / Shuffle / Download N albums (confirm), "TRACKS | N Items" Play now / Shuffle, Playlists New playlist... / New folder... (`ui/ArcUi.kt` HeaderSheet, `ui/screens/ObjectMenus.kt`). Albums Play now / Shuffle queue album after album, 50 albums at most [impl].
9. Row ⋯ on every row (album, track, artist, composer, composition, playlist menus) and initials for portraits without a photo. **done** (`ui/screens/BrowserScreen.kt`, `ui/screens/ObjectMenus.kt`).
10. Playlists: the page is the content of the Core's folder named "root" ([app] `Playlist._getRootFolderInternal`), folders as tiles first (TIDAL folder, own folders), folder pages ("TIDAL playlists", empty "You haven't created any playlists yet"), sorts Name / Track count / Length / Date modified. **done** (`data/ArcRepository.kt` playlistPage, `ui/ArcUi.kt` Route.PlaylistFolder; mock folders in `tests/arc/mock/uidata.py`).

**Composition and composer pages**
11. Composition page layout: year, serif title, "Composed by", N RECORDINGS, period and minutes, heart, OVERVIEW/INFO, Top performers (MORE), All recordings with VIEW / SORT BY / Only complete performances, recording rows with RELEASE DATE, PERFORMED BY, APPEARS ON, COMPOSED BY, INFO Parts. **done** (`ui/screens/DetailScreens.kt` CompositionScreen, `android/proto/.../Library.kt` ordering/ascending/requireIsComplete, `data/ArcRepository.kt` composition). The library toggle left of the label filters on the reply's `isInLibrary`. Loom extras kept: Play now / Shuffle of a recording, About, the composition facts, more works by the composer. Not done: the PERFORMED line (recording date and venue): neither TrackLite nor the recordings reply carries it.
12. Composition ⋯: Favorite, Add to tag...; Go to <composer>, Ban this composition. **done** (`ui/screens/ObjectMenus.kt` CompositionMenuContent).
13. Composer page: two-line name, tabs OVERVIEW / INFO / DISCOGRAPHY / COMPOSITIONS, From my library, Compositions in my library (MORE), Recommended albums (DISCOGRAPHY), Notable Compositions by form, Similar composers, Top conductors (MORE). **done** (`ui/screens/DetailScreens.kt` ArtistScreen, `ui/model/PageMappers.kt` artist, `data/ArcRepository.kt` artist). Plain artists got the OVERVIEW / INFO / DISCOGRAPHY tabs and Popular / My library.
14. Artist ⋯: round Play now, Start radio; Favorite, Listen Later, Add to tag..., Ban this artist. **done** (`ui/screens/ObjectMenus.kt` ArtistMenuContent). "Improve this image..." opens go.roonlabs.com Art Director: **not done** (Roon identity rule).

**Albums, tracks, playlists, mixes**
15. Album: VERSIONS only with other versions, All discs filter, "Disc N | X tracks, Y min" headers with a disc play button, "All tracks also performed by", the artist block with Selected discography / My library, RECOMMENDED ALBUMS. **done** (`ui/screens/AlbumScreen.kt`, `ui/model/Mapping.kt`).
16. Album download icon when downloaded: "<title> | OPUS · 6 MB · Balanced", Remove from downloads, View all downloads. **done** (`ui/screens/ObjectMenus.kt` DownloadInfoContent, `ui/screens/DownloadScreens.kt` downloadLine).
17. Track ⋯ by context: no Go to album on the album page; Remove from playlist after Add to playlist... in an own playlist; Ban this track last. **done** (`ui/screens/NowPlayingScreen.kt` TrackMenuContent, `ui/Actions.kt` TrackContext).
18. Playlist ⋯ (page and rows): Play now, Shuffle, Add next, Add to queue (queue time); Download, Add to playlist..., Move playlist..., Copy playlist, Rename playlist..., Delete playlist (Are you sure?). **done** (`ui/screens/ObjectMenus.kt` PlaylistMenuContent, `data/ArcRepository.kt` delete/rename/move/copy, mutations in `android/proto/.../SyncState.kt`, mock in `tests/arc/mock/uidata.py`).
19. Playlist page: download icon, ⋯ sheet, drag handles on own playlists. **done** (`ui/screens/DetailScreens.kt` PlaylistScreen, `data/ArcRepository.kt` movePlaylistItem).
20. Daily Mix page ("<name> Mix", Featuring ... and more, "N tracks | 1hr 26min", Play now, shuffle) and its ⋯ (Add to playlist..., Save as a playlist...); Home mix cards open it, titled "<name> Mix" with five names. **done** (`ui/screens/MixPicksScreens.kt`, `data/ArcRepository.kt` mix, `ui/model/Mapping.kt`).
21. Daily Picks page ("DECEMBER 12TH / Daily Picks", collage, "Your Daily Picks (N)", rows with ⋯); Home card opens it; the card line has ARC's comma ("..., and Vesper"). **done** (`ui/screens/MixPicksScreens.kt`). Multiple days: the Core keeps one day (`page.home.daily_picks.generatedForDate`, [core] HomePage) and ARC only refreshes at the day rollover (`_DayRolloverRefresher`), so the page shows today's picks.

**Downloads, offline**
22. Downloads: sort Date downloaded / File size / Download format, row line "OPUS 48 kHz, 256kbps · 6 MB", row ⋯ = the album's menu with Remove from downloads, page ⋯ "DOWNLOADS | N Item" Play now / Shuffle / Remove N downloaded items from device. **done** (`ui/screens/DownloadScreens.kt`, `ui/ArcUi.kt` dlActions). Loom extras kept: Keep in downloads for smart downloads, the manager status line.
23. Offline mode: pages seen before open from a disk cache, "Offline mode enabled" bar at the bottom, Home as it was, browsers with Focus disabled, "No albums match the selected filters" + Reset, search tracks marked "Unavailable". **done** (`data/ArcRepository.kt` page cache, `ui/ArcUi.kt` OfflineBar, `ui/BrowserPane.kt`). Loom extra kept: the offline notice and downloads when Home was never seen.

**MUSE**
24. Preset icons per type: one glyph per ARC asset, following ARC's `DSPPresetIcon` to asset table (car / car2, USB DAC dongle vs USB stick, earbuds, headphones, Bluetooth ...). **done** (`ui/screens/MuseScreens.kt` presetIcon). Loom had shown the Bluetooth glyph on an earbuds preset where ARC shows earbuds; ARC draws `genericBluetooth` with its Bluetooth asset, so that preset's own icon value decides it (checked with the mock only).
25. Device setup page from the gear: device row and its rate chip ("• 48 kHz"). **done** (`ui/screens/MuseScreens.kt` DeviceSetupScreen). Loom extras kept on it: Max PCM sample rate, DSD Playback Strategy (USB).

**Settings**
26. App LANGUAGE picker (header): **done**, drives `uiLanguage` in browse settings and `/sync`; Loom's own texts stay English [impl] (`ui/screens/SettingsScreens.kt`, `data/Settings.kt`, `android/proto/.../Sync.kt`).
27. Theme Dark / Light / Device theme; compilation sorting 'Use "Various artists"'. **done** (`ui/screens/SettingsScreens.kt`).
28. Editorial sources: all 24 sources as `<source>:<language>` pairs with language overlines, priority order; Language preferences for names: native names, the read ones first in priority, the last one cannot be turned off. **done** (`ui/screens/SettingsScreens.kt`, `android/proto/.../BrowseSettings.kt`); superseded by 55: the rows say only "Edit" and open ARC's full pages with drag handles.
29. Folder browser shows cover art now changes the folder page; Show Listen Later on Home reloads Home; browse settings reload the browsers. **done** (`ui/ArcUi.kt`, `ui/BrowserPane.kt`).
30. ABOUT: Privacy policy, Terms and Conditions, Copyright information. **not done** (Roon identity: legal).

**Home**
31. "What you've been listening to" and "Local stations": not in ARC's Home; **Loom extras, kept** (the Core sends the fragments).

**Found on the real Core after this round**
32. Composition header counted every recording and said "Modern, 10 minutes" on a composition where ARC counts only its own and says "Modern, 9 minutes". ARC's header [app] takes the composition object's `performanceCount` and `page.composition.info.lengthSeconds`, written in whole minutes with an integer division (`DurationDisplayFormatter.shortDurationPhrase`). Loom took the recordings list's `filterInfo` (every recording, streaming ones too) and rounded. **done** (`ui/model/PageMappers.kt` composition, `data/ArcRepository.kt` composition; mock case in `tests/arc/mock/uidata.py`; test `AppMockTest.o_compositionRecordingOptions`).
33. Settings PLAYBACK Volume leveling said "Off" where ARC says "Auto" on the same account. ARC's row is a device preference, `TransportPreferences.volumeLevelType` (default index 3 = `VolumeLeveling.auto`, with target -14 LUFS and -5 dB for unknown loudness), not the MUSE preset. Loom showed the current preset's leveling. **done**: the row shows Loom's own preference (default Auto); a change still sets the MUSE preset's leveling too [impl] (`data/Settings.kt` volumeLeveling, `ui/ArcUi.kt`, `ui/screens/SettingsScreens.kt`; test `MenusTest.volumeLevelingDefaultsToAuto`).

**TIDAL landing (added after round 3)**
34. TIDAL page, from Search > Services > TIDAL (and Home's BROWSE TIDAL): serif "TIDAL", then the tabs **WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION** (custom-drawn). Each list has MORE = `POST /tidal/<kind>/<category>`; null sections are hidden. **done** (`ui/model/Tidal.kt` TABS, `ui/screens/TidalScreens.kt`, `data/ArcRepository.kt` tidalLanding/tidalList/tidalSubPage; tests `MappersTest.tidalLanding`, `AppMockTest.q_tidalLandingAndMore`).
    - WHAT'S NEW: Mixes for you (`mixes_for_you`, mixes/mixesForYou), Recommended new tracks (`recommended_new_tracks`, tracks/recommendedNewTracks), Suggested new albums (`suggested_new_albums`, albums/suggestedNewAlbums), Popular playlists on TIDAL (`playlists_popular`, playlists/popular), Your listening history (`history_mixes`, mixes/historyMixes).
    - EXPLORE: Genres (`explore_genres`, wide tiles, no MORE), HiRes: Headphone classics (`hires_headphone_playlists`, playlists/hiresHeadphone), Staff picks: Albums (`staff_picks_albums`, albums/staffPicksAlbums), Staff picks: Playlists (`staff_picks_playlists`, playlists/staffPicks), Staff picks: Tracks (`staff_picks_tracks`, tracks/staffPicksTracks), Moods (`explore_moods`, square tiles, no MORE), Top albums (`top_albums`, albums/topAlbums), Top tracks (`top_tracks`, tracks/topTracks), TIDAL rising (`rising_albums`, albums/risingAlbums), Rising tracks (`rising_tracks`, tracks/risingTracks).
    - PLAYLISTS: New playlists (`playlists_new`, playlists/new), Staff picks (`playlists_staff_picks`, playlists/staffPicks), Popular playlists on TIDAL (`playlists_popular_playlist_tab`, playlists/popular); then, when the Core sends them, Essentials to explore (`playlists_essential`, playlists/essentials) and Just updated (`just_updated_playlists`, playlists/justUpdated) [inf: place, ARC's strings].
    - MY TIDAL COLLECTION: Favorite albums (`collection_favorite_albums`, albums/favoriteAlbums); when non-null, Favorite tracks (`collection_favorite_tracks`, tracks/favoriteTracks) and Favorite artists (`collection_favorite_artists`, no view-all route) [inf: order].
    - Genre page "TIDAL | Blues" (`POST /pages/landing-page/tidal/genre {genrePath, genreName}`): New playlists, New albums, New tracks (`page.tidallanding.genre.new_*`), MORE = `/tidal/genre/<kind>/<path>`. Mood page (`/mood {moodPath, moodName}`): its playlists (`page.tidallanding.mood.playlists`).

36. The saved sync state carries a schema number (`SyncState.SCHEMA`, now 2: playlist folders and profile settings). A file without it or with an older one is dropped together with its token, so the next `/sync` is a full one: a state saved by an older build would otherwise never get what the newer build keeps (the Core answers a known token with changes only; seen live on the Linux side with folders). **done** (`android/proto/.../SyncState.kt` toJson/fromJson; tests `SyncStateTest.stateAndTokenRoundTrip`, `AppMockTest.k_syncedLibraryOutlivesARestart`).

**Search RECENT (found live)**
35. RECENT listed every search recent (dozens, with repeats), pushing Services > TIDAL far down; ARC shows three (checked live on a real Core, with older searches, plain text ones included, left out). ARC builds it in `RecentManager._getRecents(["search"], limit)`: the profile's recents newest first, each `Recent.dedupeKeys` (the object, or the text) once, a recent whose object cannot be read skipped, stopping at the limit; the section drops tag recents (`_processedRecentSet`); each row has its x (`deleteRecent`, that one recent); there is no MORE and no Clear all. **done** with three (`android/proto/.../SyncState.kt` recentSearches, `data/ArcRepository.kt` recentSearches). Recents also sort by their time as instants now (as strings "…:02.5Z" sorted after "…:02.56Z"). Tests `SyncStateTest.recentSearchesDedupeAndLimit`, `AppMockTest.r_recentSearchesDedupe`. Correction: an earlier static reading gave another number; the live behaviour is three, so the count comes from the live check, and how the app arrives at three is not pinned down [inf].

Wire and mock: `tests/arc/mock/uidata.py` now sends playlist folders, `profileSettings`, the Core's filter key shapes, `is_download_supported`, count sorts, `requireTagIds`/`requireDownloadedIds`, and handles the folder and delete mutations.

37. Recent Activity was broken four ways. (0) The root one: nothing played in Loom ever reached it. ARC sends a `recent` mutation when a play starts ([cap] `{"mutationType":"recent","type":"play","objectType":"album","objectId":...}`, then a sync); the Core files it as a recent ([core] `SyncRecentMutation` -> `ReportRecent`), and that is what Recent Activity lists. `playHistory` makes no recent ([core] `SyncPlayHistoryMutation` records the play, scrobbles and telemetry only). Loom sent only `playHistory`; arcd sent a recent, but for the starting track's album on every play. ARC records the album, playlist, artist or composition a play starts from, and a radio session's seed as type `radio`; a lone track records nothing (its Track tile play left no recent on a real Core, and none of the profile's recents is a lone track). (a) Home's Played row took the 20 newest recents and only then dropped repeats, so when an album was replayed often it came out as a handful of tiles. (b) The row was read once with the page and never followed new plays. (c) MORE did nothing. What ARC does, surveyed live on a real Core:
    - Played, on Home and on the page: the profile's `play` and `radio` recents newest first, each `Recent.dedupeKeys` once (a play of an album that names its track carries both the album and the track, so a later recent of either is the same entry), **50** at most; a recent whose object cannot be read is skipped. Home and page listed the same albums.
    - Home tiles: an album has no caption; a play that names its track is a **Track** tile (track title, then the album's artist line and the album title, "Various Artists · Mock Compilation"); tapping it plays the track. On the page the same entry is its **Album** row.
    - Added: the Core's newest imported albums, captioned by `addedDaysAgoText` ("Added today", "Added yesterday", "Added N days ago", whole days since the album's `importDate`), "Album" without one. Two TIDAL albums showed "Album" in ARC though their `importDate` is set: ARC drew them from its own cached TIDAL copy (under another title); Loom follows the rule.
    - The page: back, serif "Recent Activity", a search button that turns the title into a filter field; tabs PLAYED / ADDED; rows with the caption, title, artist, source marks and ⋯ (the object's menu). The filter keeps rows whose title or artist contains the text, any case, and marks the hit in the accent color.
    - `RecentActivityCubit` listens to `getRecentlyPlayed` and `getRecentlyAdded`, so a play shows up as soon as `/sync` brings it.
    **done** (`player/PlayerHub.kt` play(from)/startRadio and `data/ArcRepository.kt` recordPlay send the recent; checked live: Play now on an album in Loom, the Core filed it at once and ARC's Recent Activity page listed it first; `android/proto/.../SyncState.kt` recentlyPlayed, `Models2.kt` dedupeKeys, `data/ArcRepository.kt` recentActivity, `ui/ArcUi.kt` (follows `library.recents`), `ui/screens/RecentActivityScreen.kt`, `ui/screens/HomeScreen.kt` MORE; test `SyncStateTest.recentlyPlayedDedupeAndLimit`; checked live on a real Core against ARC's list, all 50 in ARC's order).

38. Four MORE buttons did nothing on Android. What ARC opens, surveyed live on a real Core:
    - **NEW RELEASES FOR YOU** MORE: serif "New Releases For You", search button (filter), tabs ALBUMS / SINGLES, one row per release: cover with the "E" mark for explicit content, caption = release date ("October 16, 2026"), title, artist, source mark, ⋯. All of `page.home.new_releases_for_you` (albums and singles), in the fragment's order.
    - **Your recent artists** MORE: serif title, search button, one row per artist: round photo (initials "Jo" on a dark disc when there is none), name, ⋯. All of `page.home.your_recent_artists`.
    - Search **Tracks** MORE: serif "All tracks", search button, rows: cover, title, artists · album, library/service marks, ⋯; a tap plays from that row. All of `page.search.tracks.tracks` (the results page shows the first few).
    - Artist page **NEW RELEASES FOR FANS OF <ARTIST>** MORE: the same page as New Releases For You, titled "New releases for fans of <artist>", ALBUMS / SINGLES.
    - Full search sections in ARC's order: Top result, Artists, Albums, Tracks (MORE), Composers, Compositions, Genres.
    - Search with the field focused and no text: RECENT lists up to 10, each with its x; the Search tab itself shows the first 3 and Services under them. This corrects item 35's "ARC shows three": three is the tab, ten the focused list (limit 10 [app]).
39. Artist photos and avatars never loaded on Android: `__ROON_IMAGE_SIZE_ASPECT__` was filled with `300sq`, which the Core answers with 404; it takes only `<a>by<b>_<n>[w|h|sq]` (checked on a real Core: `1by1_300sq` 200, `300sq` 404). ARC's `populateImageSpec` writes `<aspect>_<size>`, "1by1" almost everywhere and "4by3" for the artist page banner (`4by3_1080w`, 1080x810). **done** (`android/proto/.../CoreClient.kt` expandImage aspect, `ui/components/Images.kt` aspect; Kirigami already sent `1by1_<n>sq`).
40. Recent Activity (and the whole synced library) could stay empty for good after a full sync: the first sync after start ran in a screen's coroutine; the screen left the composition while the Core's answer was being read, the coroutine was cancelled after the engine had stored the new token and before the library was applied. Every later sync sent that token and got "no changes". Reproduced against a real Core five times out of five (a fresh full sync left a tiny state file). **done**: the engine returns the token and the repository commits it only after the library is applied and saved; a sync runs to its end even when its caller is cancelled; sync state files of schema 2 or older are dropped once (SCHEMA 3), which repairs a phone already in that state (checked: the old file dropped, full sync, the recents and the folders back). Five out of five fresh full syncs now keep the library. `ArcSession.update` is atomic too (it was a plain read-modify-write from several threads).

41. Artist page, surveyed in full on one artist (here "Lumi"):
    - Header: the photo (`photoUri`, `4by3_1080w`) as a full-width banner, the serif name, native name, Play now and the heart over its lower part; top bar back, Listen Later, ⋯. Without a photo: the round portrait or ARC's initials.
    - Tabs OVERVIEW / INFO / DISCOGRAPHY / COMPOSITIONS. COMPOSITIONS shows for Lumi, whose page is not a composer page (`isComposer` false, no notable compositions): `/browse/artist/compositions` lists some, so the tab follows that list.
    - OVERVIEW: Popular | My library as a grid two rows high that scrolls sideways, MORE = "POPULAR TRACKS BY / Lumi" (all of `popular_tracks`); Albums in my library = the `mainAlbums` group of `page.artist.library_albums`, sort menu Popularity / Release date / Title ("By popularity", "By date", "By title"; popularity highest first, the others ascending), two columns, six then Show more; Show more lists them all and adds MORE FROM MY LIBRARY with Singles & EPs | Appearances, then Show less; Recommended albums (DISCOGRAPHY); Similar artists two rows sideways, each "If you like <touchstones>" (`similar_artists[].touchstones`, "A, B and C"); NEW RELEASES FOR FANS OF <ARTIST> with Albums | Singles, wide cards, MORE (item 38).
    - INFO: Around the web as icons (X, globe; ARC filters `around_the_web` refs to the types it draws: of Twitter, YouTube, SoundCloud, Discogs and OfficialWebsite it shows Twitter and OfficialWebsite; Facebook and Instagram kept as well [inf]), Member of (portraits).
    - DISCOGRAPHY: "Albums by popularity" (tap: popularity, release date, original release date, title), groups from `/browse/artist/albums`: Main Albums (N), Singles & EPs (N), Appearances (N), Compilations (N), two columns with the date caption.
    - COMPOSITIONS: "Compositions by popularity" (popularity, composition date, title, catalog number), composition cards "Composed by ...".
    - Initials (ARC `_nameInitialsString`): one word starting with a digit -> its first two characters ("77zo" -> "77"), any other one word -> first and last ("Hall42" -> "H2", "Juno" -> "Jo", "glimmer" -> "gr"), several words -> first characters of the first and last ("Alto room" -> "Ar"); shown also when a picture fails to load (seen with an artist whose two images were 404 on a real Core).
    Bugs this found and fixed: Albums in my library never showed on a real Core (its `sortKeys.popularity` is a string (number, newline, name, tab, ...), read as a number, so the section failed to decode); the page names objects it does not carry (the library albums, the Member of groups), now read with `/metadata` as ARC does. **done** (`ui/screens/DetailScreens.kt` ArtistScreen/ArtistHero/AlbumGrid/SimilarArtistsGrid/ReleaseCardRow/WebRefsRow, `ui/model/PageMappers.kt` artist, `ui/model/Browser.kt` initials, `data/ArcRepository.kt` artist/artistDiscography/artistCompositions, `android/proto/.../Library.kt` artistList, `Models2.kt` SortKeys/SimilarArtistRef/WebRefs; checked on a real Core against ARC: library albums, discography and compositions in ARC's order, the Member of groups).

42. Search results, compared on a real Core ("Lumi"): ARC lists each section from the Core's main list in its order (`artists`, `albums`, `tracks`, and `page.search.composers.artists`); Loom put the library lists first (its first track was a library track where ARC has another). Loom's Composers section was always empty: `page.search.composers` carries `artists` / `libraryArtists`, not `composers`. ARC also has **Compositions** ("<title> / Composed by <composer>") and **Genres** after Composers. RECENT keeps ten; the tab shows three above Services, the focused empty field all ten without Services, each row with the object's picture (artist photo, album cover and its artist) or the search icon. **done** (`ui/model/PageMappers.kt` search, `android/proto/.../Models2.kt` SearchComposers/SearchCompositions/SearchGenres, `ui/screens/SearchLibraryScreens.kt`, `SyncState.kt` RECENT_SEARCHES 10 / RECENT_SEARCHES_TAB 3; checked on a real Core).

43. Album page against ARC on a real Core: ARC has, after the artist block, **Similar artists** (`page.album.similar_artists`, "If you like ...") and **Credited on "<title>"** (`page.album.credits.creditedOn`, portrait, name, first role: Juno, Vocals); Loom had neither. The track row has no performer line there, because every track's performers are the album's artists plus the "also performed by" one [inf: from this album; another album's rows keep "Performed by"]. Loom's New releases section is a Loom extra and stays. **done** (`ui/model/Mapping.kt` AlbumMapper, `ui/screens/AlbumScreen.kt`; checked on a real Core).
44. Home against ARC on a real Core: the same sections in the same order (Recent Activity, Listen Later, Because you played, Daily Picks, New releases for you, Your daily mixes, Playlists by Roon, Your recent artists, Performing the music of, Collaborators, TIDAL playlists); Loom extras What you've been listening to and Local stations stay. The Daily Mix line: ARC adds "and more" when there are five names ("Featuring Juno, Lumi, Vesper, Ansel, wren and more"); Loom ended five with "and wren". **done** (`ui/model/UiModels.kt` featuring).

45. No player in the notification shade or on the lock screen on a foldable phone (One UI). On stock Android Loom's media notification was there with and without the notification permission (Android exempts media sessions), but Loom never asked for that permission, while ARC does at startup (it ships the request through its notification plugins); One UI hides the notifications of an app that never asked, the media player included [inf: not checkable without that phone; Samsung reports of the same]. Two more faults showed up on the way: the notification and lock screen cover never loaded (the session's bitmap loader fetched the Core's https image URL without the Core's pinned certificate: "Trust anchor for certification path not found"), and a tap on the notification opened nothing (no session activity). **done**: Loom asks for notifications once at start (Android 13+), the artwork goes through `ArtworkProvider` (content:// over the pinned client), the session opens Loom (`MainActivity.kt`, `player/PlayerHub.kt` metadata, `player/PlaybackService.kt`; checked against a real Core: permission dialog, shade player with the cover, headset pause).
46. Album INFO line on a single: ARC "3 min | Single | FLAC 48 kHz 24bit | <DR> 12 | Added January 1, 2001", Loom "Flac 1 kbps". ARC's `audioFormatString`: the format name mapped (Flac -> FLAC, Alac -> ALAC, Opus, ...), the sample rate, the bit depth for a lossless format, the channels unless stereo, ", MQA <rate>", and the Core's `lossyBitrate` + "kbps" only for a lossy format (AAC, MP3, OGG, Opus, WMA); the Core fills `lossyBitrate` for lossless files too (the average), which Loom took for a lossy bitrate and divided by 1000. Mixed: "Mixed Track Formats". The length is `shortDurationPhrase`: whole minutes rounded down, "1hr 26min" from an hour. **done** (`ui/model/Mapping.kt` formatLabel and stats; test `MenusTest.albumFormatAsArcWritesIt`). The channel names past stereo ("2.1" ... "7.1") are read from the string table, their mapping to counts [inf].
47. Playlist lengths: ARC "N tracks · 12 hours" (row and page), Loom "11 h 8 min". ARC's `longSimpleDurationDisplayString` [app]: under a minute in seconds, under 100 minutes whole minutes (rounded down), under 48 hours hours rounded up (rounding up is the default), else days rounded up; "1 track". **done** (`ui/components/Common.kt` longDuration/tracksCount, `ui/model/PageMappers.kt` playlistCard, `ui/screens/DetailScreens.kt` PlaylistScreen).
48. Queue: ARC's button is "Clear upcoming" while tracks follow the current one and "Clear all" (the whole queue) otherwise (`ClearButton`: upcoming = count - index - 1); Loom always showed "Clear upcoming", which did nothing with one track left. **done** (`player/PlayerHub.kt` clearAll, `ui/screens/NowPlayingScreen.kt`). ARC's queue is a full page (serif "Queue", ×, Clear all with a trash icon, drag handles, Roon Radio at the bottom); Loom keeps its M3 sheet (look, not flow). Now Playing had the same controls but not ARC's gestures (cover and artist taps, the queue pager); see 51 to 54.
49. Collapsed top bar: once the hero has scrolled away ARC's bar shows the page title, an album's with its artist above ("MINA ALDER" / "Quiet Window"), a playlist's name ("Mock Playlist"); Loom's bar stayed empty. The tabs (TRACKS / INFO / CREDITS, OVERVIEW / INFO / DISCOGRAPHY ...) stay pinned under the bar while the page scrolls (album and artist pages: "Mina Alder" over the pinned tabs). **done** for album, artist and playlist pages, composition pages the same way [inf], tabs pinned with `stickyHeader` (`ui/screens/AlbumScreen.kt` DetailTopBar/collapsedTitle/DetailLayout state).
50. Some covers never loaded in either client ("Mock Compilation" in Recent Activity and Now Playing; many "image failed" in the live arcd's log). Their URIs carry the plain `__ROON_IMAGE_SIZE__` token; ARC's `populateImageSpec` fills that with the bare pixel count (`300`) and only the aspect token with `<a>by<b>_<n>[w|h|sq]`. Both clients wrote `300sq`, which a real Core answers with HTTP 500 on a cover that is not square (checked: one cover, 300 and 300w 200, 300sq and 1by1_300sq 500). Android also left the tokens in when the URI was a full Core URL rather than `api:`. **done**: arcd fills each token from one scale (`arc::fillImageTokens` in src/arcd/arc/Core.cpp, used by `expandApiUri` and `Images::get`), Android `CoreClient.expandImage` writes the bare count and handles full URLs (checked on a real Core: that cover loads in both).

51. Now Playing taps ([app] `_albumImageTapHandler`): a tap on the cover closes Now Playing and opens the playing track's album; the artist line is one link per artist (", " between them), each opening that artist with Now Playing closed; the title is not tappable. Loom had no taps there. **done**: `TrackItem.artistIds` carries the id of each name in `artists` (the main performers' credits, else the album's main artists; name-only artists stay plain text) and `TrackItem.artistLine` pairs them (`ui/model/UiModels.kt`); Now Playing is a layer over the pages now, not a page in the stack, and any page opened from it closes it first, so back returns to the page under Now Playing as in ARC (`ui/ArcUi.kt` push/npOpen, `ui/screens/NowPlayingPlayer.kt` QueuePager/ArtistLine). A live radio station's cover opening its station page is **not done**: Loom does not play live radio (see Not covered). Test `PolishTest.artistLineLinksEachNameWithAnId`.
52. Queue pager ([app] `ActiveTrackPagedBuilder`): the cover and track details on Now Playing, and the mini player's track part, are a horizontal pager over the queue that follows its current index; settling on the next page is next(), any other page plays from that index. Loom had fixed covers and no swipe. **done**: `rememberQueuePager` (`ui/screens/NowPlayingPlayer.kt`) only skips on a settle the user made (programmatic scrolls to the index never skip); `PlayerHub.skipTo` keeps the queue, its original order and a running radio session (`play()` ended radio), and the page before always goes back a track (`previous()` restarts after 3 s) (`player/PlayerHub.kt` pagerSkip/skipTo). A tap on an Upcoming row in the queue sheet uses the same `skipTo` now. On the wide layout the cover pages and the details slide with the track change (ARC `AnimatedContentSwapper`). Test `PolishTest.pagerSettleSkipsLikeArc`.
53. Now Playing look and motion (ARC `NowPlayingImagePaletteContainer`, `CrossFadeSwitcher`): the backdrop takes its colour from the cover (one vivid hue at a fixed tone, pale in light mode and deep in dark, fading to the surface, animated between tracks); lyrics replace the cover with a cross-fade; the heart cross-fades between its states; play / pause morphs round to square with the icon swapping; the seek thumb glides between the half-second ticks, follows the finger and seeks once on release (it used to seek on every drag step). Now Playing grows out of the mini player and shrinks back into it (shared container and cover, `SharedTransitionLayout`); a drag down or predictive back drives that same transition with the finger, and letting go early springs it back. **done** (`ui/components/Motion.kt` rememberCoverColor/dominantVivid/coverBackdrop/npSharedBounds, `ui/screens/NowPlayingPlayer.kt`, `ui/components/Player.kt`, `ui/ArcUi.kt` npSeek; test `PolishTest.coverColourIsTheVividHue`). No animation runs while idle: the mini player's wave is still when paused, the seek glide runs only on ticks.
54. Page motion [impl, M3 Expressive]: pages move on M3's shared axis X (forward and back), tabs fade through, a library side-by-side swap fades; predictive back (Android 14+, `enableOnBackInvokedCallback`) seeks the page transition with the finger and shows the page underneath. A page coming back keeps its scroll position (`rememberSaveableStateHolder`) and shows at once from a cache of the last 24 pages read while it is read again; loaded content fades in; covers cross-fade in (Coil `crossfade`); album track rows and queue rows glide with `animateItem()`; icon buttons use M3E press shapes. Tile-to-hero shared covers are **not done**: the album page loads after the tap, so there is no hero to match during the transition. (`ui/ArcUi.kt` pageSeek/Loaded/PageCache, `ui/components/Images.kt`, `ui/screens/AlbumScreen.kt`, `ui/screens/NowPlayingScreen.kt`, `AndroidManifest.xml`.)
55. Settings > BROWSING, Editorial sources and Language preferences for names: ARC's rows show only a trailing "Edit" and open full pages (serif title, ARC's intro, rows with a drag handle, then the caps language overline and source name, or the language in its own name, and a switch). Enabled entries come first in priority order and are reordered by dragging the handle (haptic tick on pick-up, the other rows glide aside, the order is saved once on drop); disabled ones follow with dimmed handles; the last language read is dimmed and cannot be turned off. Loom had dialogs with up arrows and "Edit · <list>" rows. **done** (`ui/screens/SettingsPages.kt` EditorialSourcesScreen/NameLanguagesScreen, `ui/components/Reorder.kt`, `ui/screens/SettingsScreens.kt` EditRow, routes in `ui/ArcUi.kt`); changes still go through `onChange` -> settings -> `/sync`. `SettingsStore.update` now applies each change to the stored settings inside the DataStore transaction, so quick changes in a row (a toggle, then a drag) no longer build on a snapshot one change behind (`data/Settings.kt`). Tests `PolishTest.editorialSourcesPage`, `nameLanguagesPage`, `reorderMovesOneItem`.
56. ALAC never played on an arm64 phone ("AlacAudioRenderer error ... format_supported=YES" on a 48 kHz 24 bit track). Reproduced with only the arm64 libraries: `OutOfMemoryError` allocating 73 MB in `AlacDecoder` init. Apple's `EndianPortable.c` set `TARGET_RT_LITTLE_ENDIAN` only for i386, x86_64 and Win32, so on arm64 the magic cookie's fields were never byte-swapped and `maxFrameBytes` (the input buffer size) came out huge; x86_64 builds had always worked. **done**: the byte order comes from the compiler (`__BYTE_ORDER__`), in both copies (`android/app/src/main/cpp/alac/EndianPortable.c`, `third_party/alac/EndianPortable.c` for arcd, which would have failed the same way on arm64 Linux); checked: the same track plays with the arm64 library against a real Core; ctest alac_decode passes.
57. A relaunch opened on the Connecting page until a new Core handshake (keypair, `/hello` race) finished. **done**: a picked profile opens at Ready; pages connect on first use and AppGraph connects in the background, one handshake at a time (`ArcSession.ensureCore` lock); only a Core that doesn't answer brings up "Roon Server Offline".
58. Repeat, shuffle and the queue were lost at every relaunch. ARC stores its queue (`RoonQueue.toJSON`: shuffleActive, history, current, upcoming, upcomingShuffled; position with seekP, duration, loopMode). **done**: `player/QueueStore.kt` writes the same on change; the queue comes back paused for the same Core and profile and asks the Core nothing until Play; checked against a real Core: shuffle on, repeat one and 2:34 came back after a force-stop, shuffle off restored the album order, Play went on from 2:34, the notification showed the track. arcd does the same (docs/arc-ux-linux.md 52).
59. Repeat and shuffle on and off differed only by icon colour. **done**: on sits in a tonal container, off is a dimmed icon.
60. Random sort had no reshuffle (Loom: "Randomize again"). **done**: a dice next to the sort reseeds it; tiles animate to their places. Only the Albums browser has Random, in ARC as here. The browser count now gives way on a narrow screen; it had squeezed the dice to a dot.
61. Start speed. **done**: what the first frame needs is built off the main thread from `Application.onCreate`; Home opens on the cached page, then the fresh one; settings no longer flash defaults; duplicate start syncs removed; a hand-written baseline profile ships in release builds. Measured on an Android emulator against a real Core: release build 0.66 to 0.71 s to first frame (`am start -W`), cached Home with covers at about 0.8 s, fresh page at about 1.7 s; before, Home's content arrived at about 4.4 s.
62. Artist names that ARC links were plain text, then (first fix) linked only some of the time. ARC's album line renders the album info's `albumArtistWithLinks` from the Core ("[[94:9:1014|Mina Alder]] feat. [[122:9:565363|Juno]]", `buildArtistLinksFromAlbumArtistWithLinks`); the first fix matched main-artist names inside `albumArtist`, which differs from them on many albums (localized names, feat. lines, character names), so those names had no link. **done**: both clients render the Core's tokens (Android `linkedTokens`, Kirigami `Util.linkedTokens`), plain `albumArtist` only when the Core gives none; "All tracks also performed by" and CREDITS link through the tracks' own credit ids. Daily Picks' "Recommendations from" is not linked in ARC (its DailyPicksHeader links a seed-artist row), so it stays plain text. Checked against a real Core: a " feat. " line (the " feat. " is not a link), a solo album, "also performed by", CREDITS, Now Playing's line; ui test `albumArtistLinks` with the mock sending the Core's token format.
63. The notification showed Media3's generic icon. **done**: `ic_notification`, the launcher glyph in white, set on the session's notification provider; checked in the notification shade.

## Not covered yet

TIDAL sub-pages beyond the landing (genre/mood), live radio (not on the surveyed screens; the app has its pages and plays the stream URL itself), the Focus sheets of the Artists, Tracks, Composers and Compositions browsers (only their buttons were seen), the tag filter picker.
