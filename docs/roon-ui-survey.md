# Roon 2.75 UI survey (driven in the lab, 2026-11-26)

What the real Roon offers, screen by screen. Screenshots: scratchpad lab/survey/*.png.
Layout/look in DuxRoon follows DMS/M3E; this file is about WHAT exists and how it behaves.

## Rail
Browse: Home, Genres, TIDAL, Live Radio, Listen Later, Tags, History. My Library: Albums, Artists, Tracks,
Composers, Compositions, My Live Radio, Folders. Playlists (> opens list, + new, ⋯ menu), playlist names.
Top-left: roon logo, gear (Settings), ⋯ menu. Top bar: back, (refresh on some pages), page title when scrolled,
warning triangle (alerts), bookmark, search, profile avatar.

## Genres
Mosaic of big genre tiles (duotone photo + serif name), sort "By number of albums". (genre page: see below)

## TIDAL
Header "TIDAL" logo, refresh button, tabs WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION.
What's new: Mixes for you (My Mix 1-5, play overlay, "artists, and more"), Recommended new tracks (3-column
track list: title, length, "on <album> by <artist>", TIDAL/library icons), Suggested new albums, Popular playlists...
Explore: Genres row of chip tiles (Blues, Clásica, Comedia, Country, Dance, Electrónica...), shelves of TIDAL
playlists (HiRes: Headphone Classics...) as wide cards (PLAYLIST tag, serif title, play button), Staff Picks: Albums
(covers with release date, TIDAL badge, E explicit badge).
Playlists: New playlists, Staff picks, Popular playlists on TIDAL (wide cards, MORE per shelf).
My TIDAL Collection: Favorite Artists / Favorite Albums / Favorite Tracks ("You don't have any favorited ...").
Each shelf: < > arrows + MORE (opens full list).

## Album page (her screenshots + lab)
Header: cover, release date, serif title, artist line (links), Play now split (▼: play options), heart, Listen Later
(clock+), ⋯. Meta line: length | type (EP/Compilation) | stars rating | format | dynamic range | Added <date>.
Tabs TRACKS / CREDITS / VERSIONS (versions only when >1). Tracks: Focus + favourite-filter, Filter (text).
Track row: play button, NOW-PLAYING bars icon on the playing track (her report 2026-11-26: DuxRoon lacks it),
title, format line (when mixed), Performed/Composed/Lyrics by (per her composer-credits setting), versions count,
heart, length, play count (▶ n), ⋯. Below: artist block with POPULAR RELEASES / MY LIBRARY tabs + View discography,
Similar artists, Credited on "<album>" circles (name, role, n tracks), Versions tab (library + TIDAL, storage path,
Primary version).

## Live Radio
Title + globe (location picker) + Filter. Local stations (big logo tiles: name, city), Categories as photo tiles
(Music, News & Talk, Sports, Locations), Popular stations grid (logo, name, city/frequency, AD-FREE badge), MORE.
## Listen Later
Banner header (mosaic of 4 covers + serif title). "No items" + Filter + ⋯. Empty: "You're all caught up / Go find
more stuff to add to Listen Later". Then "N played items" (State 2) rows: cover, title, artist - album, source
icon, ✕ remove, ⋯.
## Tags
"My Tags" title, dropdown "My Tags" (scope), sort "By name", Filter; empty card "You have no tags".
## History
"My History", "601814 plays" (= Roon's own count: VirtualHistoryQuery with empty criteria, the same query DuxRoon sends; the number grows with plays). Columns: Played (n
minutes ago), cover, Track name, played % / length (e.g. 100% / 4:25), Artist (links), Album/Show (link), ⋯.
## My Albums
"My Albums" 777 albums, Play now split (play all in view), Focus ▸ + heart (favourites) filter, sort dropdown
("By artist"; there's a random sort: tooltip "New random sort - Your collection, reshuffled every time!"), Filter.
Grid: cover, title, artist (2-line clamp). Default sort here: By artist.
## My Tracks
"My Tracks 6754 tracks", Play now split, Focus + heart. TABLE with sortable/searchable columns: #, Track (search),
heart, Length, Album artist (search, link), Album (search, link), Release date; gear = choose columns; ⋯ per row.
## Composers
"My Classical Composers" — "4 of 879 composers · Show all composers" (default = classical only!), Play now split,
Focus + heart, By name, Filter, round portraits grid.
## Compositions
"My Classical Compositions" — "Show all compositions"; table: Composition (search), heart, Composer (search),
Date, Period (search), Form (search), Instrumentation (search); gear; ⋯; Play now split.
## My Artists
"My Artists" 386 artists, Play now split, Focus + heart, "By name", Filter; round portraits, initials when none.
## My Live Radio
"+ Add station" (custom stream URL), Filter; empty card "You have no radio stations" + Browse Live Radio button.
## Folders
FAVORITES (empty hint "Click the favorite button on a folder to add it to your favorites"), FOLDERS: storage roots
(folder icon, name "Music", breadcrumb path "<Core name> > / > Music").
## Folder page
Breadcrumb "All folders > Music", title, Play now split + heart (favourite folder). Table: #, Name ▲, Length,
Album Artist, Album, Format, Date Added, Size ("6 tracks · 110.6 MB"); gear; Filter. Rows: folder icon or track.
## My Playlists
Sort "By date modified", + New, Filter. Group tile "TIDAL 0 playlists" (service-synced playlists), then rows:
cover mosaic, name, "181 tracks, 12 hours", ⋯.
## Playlist page
Mosaic cover, serif title, "181 Tracks | 12 hours", "Improve" chip (Roon suggests tracks), Play now split, ⋯.
Table: drag handle, play button, cover, Track (search), Length, Artist (search, link), Album (search, link), gear, ⋯.
## Menus
Play-now split ▼: Play now / Shuffle / Add next / Queue (with queue length "Queue (0:00)").
Playlist ⋯: header (mosaic, name, "181 tracks"), quick actions Add to library (disabled for own) / Add to playlist /
Add to Listen Later, then Add to tag, Export…, Edit…, Move…, Copy…, Delete playlist.
Track ⋯ (in a playlist): header (cover, title, artist, heart), quick actions (library/playlist/Listen Later), Add to
tag, Remove from playlist, View lyrics…, Go to album, Go to <artist>, View file info…, Share…, Export…, Go to folder…
(+ more below, scrolls). Track ⋯ elsewhere (her screenshots): + View credits…, Go to composition, View TIDAL info…,
Edit…, Ban this track.

## Settings (left tab list; language picker + "Help translate Roon" at bottom)
- General: ROON SERVER card (server name + IP, Signed in as <account>, Logout, View account info, ✕ Disconnect);
  Browsing prefs (sidebar always, playlists in sidebar, Customize album display ▼, more covers/photos, show hidden,
  folder cover art, composer credits Default ▼, Languages ▼, Editorial sources ▼); Album page prefs (track numbers,
  playlist links, track tag links, library counts for recordings); Browser sort prefs (album dates: Original release
  date ▼, artist sorting First name ▼, composer sorting Last name ▼, compilation sorting Use album title ▼);
  Listen Later prefs (Show on Home, Customize when marked played ▼); Streaming content prefs (Prefer "Clean",
  MQA treatment ▼).
- Storage: FOLDERS + Add folder; entries (folder, Disabled / "Watching for new files in real time · 6752 tracks
  imported", ⋮ menu). [Core-side]
- Services: Connected to your server: TIDAL (Signed in <acct>, Edit), Qobuz/KKBOX/nugs (Login), Dropbox (Connect);
  Connected to your profile: last.fm (Connect), ListenBrainz (Connected <user>, Edit).
- Setup: Find Roon OS, Roon Server name (text field), Theme (Light ▼), Text size, Hide mouse pointer, on-screen
  keyboard, hover tooltips, Roon Radio notifications, Clear image cache, Squeezebox support, HQPlayer (Add),
  Subnet for Linn streaming.
- Roon ARC: status card (Not ready / port 50000 in use), Listening port, Show Advanced.
- Profiles: avatar + name rows with Edit, + New profile.
- Play actions: Customize ▼ per Albums / Tracks in albums / Playlists and mixes / Tracks in playlists and mixes /
  Tracks and recordings / Compositions / Composers and artists (which play options each split button shows).
- Library: Import settings (View), Un-merge artists, Un-merge compositions, Genre mappings, Skipped files,
  Library maintenance (Clean up library), Background Audio Analysis (Unscheduled ▸), On-demand analysis speed
  (Fast ▼), Background Work (schedule, Change).
- Audio: per device/bridge groups ("This PC", Roon Bridge hosts with IP/OS) listing outputs (ALSA) with Enable /
  zone settings.
- Displays: known displays (e.g. "DMS Roon on <hostname>, Web display", gear) + Web display URL
  (http://core:9330/display/, Copy link).
- Backups: Scheduled backups (View), Backup now, Find backups (Browse).
- Extensions: Authorizations (View); Discovered Roon extensions: publisher, name link (settings), version, status
  ("Connected"). DuxRoon shows here as "noas-slopware / DuxRoon 0.1.0 Connected".
- About: Roon Remote / Roon Server / Roon Bridge cards (version, change log, update state, gear), Learn more links.
- Keyboard shortcuts: Tab nav, Ctrl-E queue, Ctrl-S Now playing, Ctrl-/ MUSE, Ctrl-Y history, Ctrl-, settings,
  Ctrl-I editor, Ctrl-LEFT/RIGHT back/forward, Space play/pause, Ctrl-J/K prev/next, Ctrl-UP/DOWN volume, Ctrl-M mute,
  Ctrl-B bookmark, Ctrl-F search, Ctrl-A/D select all/none, F11 fullscreen, Ctrl-T stop, / filter, Ctrl-G focus.

## Top bar menus
- ⋯ (next to the gear): Community, Support, Roon Store, Enter full screen.
- ⚠ alerts: modal list of system notices (e.g. "Automatic backups: Scheduled backup failed" + View automatic
  backups; "Adding music to library: Complete").
- Bookmark: "Add bookmark…" (+ saved bookmarks list).
- Profile avatar: current profile name + "Manage profiles" (switching lives here when >1 profile).
- Forward arrow appears next to back ONLY when there is forward history (Noa: keep it removed in DuxRoon).
- Escape closes a menu and also navigates back when nothing is open.

## Album page (lab, compilation "ご注文はうさぎですか？ order the songs")
Header: cover, date, serif title (wraps 3 lines, CJK), artist, Play now split, heart, Listen Later, ⋯. Genre chips
(ANIME MUSIC / SOUNDTRACKS / STAGE & SCREEN). Meta: "1hr 55min | Compilation | ☆☆☆☆☆ | FLAC 44.1kHz 16bit | ∫4 |
Added 5 December 2022". Tabs TRACKS / CREDITS. Toolbar: Focus, "All discs ▼", heart filter, Filter.
Disc header rows: ▶ (play disc) "Disc 1" … "14 tracks · 58 min". Track row: ▶, title, ONE credit line
("Performed by …" on compilations with Default composer credits; her album with her setting "all" shows
"Composed by …" instead), versions-count icon (◉5 = other performances), heart, length, ▶24 play count, ⋯.
Scrolled: sticky header with album title+artist and the tabs/toolbar. Below tracks: "Recommended albums" panel
(FOR YOU / NEW RELEASES tabs), "Credited on "<album>"" circles (name + role: Primary Artist, Vocals…).
CREDITS tab: "Credits & roles" search; "Credited on "<album>"" grid of circles: name, role (Primary Artist, Vocals,
Composer, Lyricist…), "N tracks" link (filters the track list to that person).
Album ⋯: header (cover, title, artist, heart), quick actions (Add to library / Add to playlist / Add to Listen
Later), Add to tag, Share…, Export…, Go to folder…, Edit…, Ban this album.

## Track credit lines ("Show composer credits": Less / Default / More / Always; Noa's Roon = all = Always)
Observed (lab, Always): "Performed by" only when the performers differ from the album artist (compilations);
"Composed by", "Arranged by", "Lyrics by" each a line; "Lyrics by" is left out when its people equal the composers
(her ラブパレット: キジバト composed+wrote lyrics -> only "Composed by"; 甘色メルティータイム picco Remix: composers
Capchii, choko + lyrics Capchii -> both lines). Default (lab, compilation): "Performed by" only.
Rows: no track numbers (album page pref off), pencil icon = edited metadata, ◉N versions count only when >1.
◉N = Album::GetWorkCounts(All, only_complete_performances): TotalCount (library + streaming recordings of the
composition) by default, LibraryCount with "Show library counts for recordings" (performances_count); two icons
(global_performances_count / library_performances_count).
Artists without a picture (AvatarCount 0, no legacy image): circle with initials (client
brooexposure_BROKERPerformerLite.initials: punctuation -> spaces, drop OF/THE/TO/FROM/A, one word -> first + last
char, else first char of first and last word: "C.H.I.N.O." -> CO, シャロ -> シロ).

## Now Playing (Ctrl-S)
Full-screen. Top-left ✕ (close), top-right page switcher: Artist photo (big 16:7 artist photo hero, the default) /
Album cover (cover on blurred backdrop) / Artist bio (serif name, "Artist bio", text with links, side: Born,
About this artist sources) / gear "Customize": ordered, toggleable pages — Lyrics, Artist photo, Disc art, Album art,
Composition description, Album review, Artist bio, Track credits (drag to reorder) + "Show track format",
"Album art: Cycle through gallery". (Lyrics on/off = this list; Noa's Roon keeps it in Settings/nowplaying_pages_v2.)
Bottom info: cover, title (link) + heart, "On <album>" (link), "Performed by …", "Composed by …", ⋮ menu; ⌄ collapses
to the browser. Transport bar stays (radio, prev, play/pause, next, queue toggle, waveform seek with times,
zone button, volume).
## Queue (Ctrl-E)
"Queue 8 tracks remaining (30:47)", ✕ Clear upcoming, loop, shuffle, ⋯. "Now playing" label; "Scroll up to see
previously queued items". Current row highlighted with animated bars at the left. Row: cover, title, performers,
"Composed by …", "Added by <profile avatar> <profile>", length, heart, ⋯, drag handle. Footer: Roon Radio
("Paused when loop is on") + ⋯.
## Zone picker (transport bar zone button)
Rows: speaker icon, zone name with tiny now-playing bars when playing, per-zone pause/play button; "Pause all".
## Playing indication (Noa 2026-11-26: missing in DuxRoon)
The playing track is marked in every track list (album, playlist, queue, history...): animated equalizer bars in
place of the play button / number.
## Volume popup (zone button area)
Icon row: sleep timer (moon), Displays, DSP (waveform/MUSE), Transfer (⇄), Zone settings (gear); then per-output
volume ("Volume control is fixed" for fixed outputs).
- Zone settings dialog: Zone name (field, device name under it), Zone icon (Edit zone icon), Zone options: Crossfade
  time (0 seconds ▼), Volume leveling (Off ▼); Audio device card (name, IP) with Volume Limits / Device Setup.
- Sleep timer dialog: zone, slider 15 min / 30 min / 45 min / 1 hr / 2 hrs, "Set sleep timer".
## Genre page
Hero: genre photo (Genre.Image) with serif name, Play now split, ⋯. Description (expandable ⌄). Albums in your library
(carousel, MORE), Artists in your library (circles, MORE), New releases for fans of <genre> (release cards),
(sub-genres when any).
## Artist page tabs
OVERVIEW (Born, Around the web links, Member of; Tracks POPULAR / MY LIBRARY; Albums in my library (sort, Show
more); Recommended albums; New releases for fans; Similar artists) / DISCOGRAPHY (Focus, library filter, heart,
"Albums by popularity ▼", Filter; groups "Main albums (24)", Singles & EPs, Appears on…) / COMPOSITIONS (Focus,
filters, By popularity, list of works with cover). Header: 16:7 Photo banner across the top, round Avatar on it
(Roon's placeholder: pink circle with a guitar when there's no avatar), name + localized native name under it,
Play now split, heart, Listen Later, ⋯, "Improve this photo".
Image keys: <key> = 8 letters, base-26 little-endian of Image.ImageId (a=0): ttpaaaaa = 10653, zaaaaaaa = 25.
The lab's Choko banner is ImageId 25 (works); DuxRoon's GetPerformerLite gives Photo ImageId 10653 (404). Unresolved.

## Neko Hacker artist page (lab, Noa's reference)
Banner: full-width 16:7 photo (rounded card), name in big serif white bottom-left (no avatar when the photo is the
group art), Play now split, heart, Listen Later, ⋯, "Improve this photo". Sticky header on scroll: name + tabs.
OVERVIEW: genre chip (POP/ROCK); facts row "Formed 2018 · Osaka, Japan", "Around the web" icons (Facebook,
Instagram, X, web), "Members of Neko Hacker: Sera, かっさん" (links). Tracks POPULAR / MY LIBRARY, MORE: 3-column
track cells (title, length, cover, "on <album>", "also by <featured>", source icon). Albums in my library ("By
popularity ▼"): covers with release date, title, artist; "Show more ⌄". Recommended albums (accent panel, ‹ › and
DISCOGRAPHY button; cards "Single · 24 December 2022", title, artists, TIDAL badge). KEY MEMBERS OF Neko Hacker
(circles: かっさん, Sera). Similar artists (2x3 grid, ‹ ›: photo circle, name, "If you like A, B, and C").
New releases for fans of Neko Hacker (release cards: artist serif, title, date, cover, source icon).

## With Noa's settings (en, ko, ja names; editorial: 한국어 위키백과, TiVo, English Wikipedia, ja Wikipedia; credits Always)
Artist OVERVIEW gets a bio block left of the facts: first paragraph of the first enabled editorial source that has
text (Neko Hacker: ja Wikipedia; Mitsukiyo: 한국어 위키백과 "미츠키요(ミツキヨ Mitsukiyo, 1995년 2월 3일)는 대한민국의
음악 프로듀서이다."), clamped to 3 lines with ⌄ to expand. Facts column: Born <date> (aged N) / place, Formed <year> /
place, Also known as <aliases>, Around the web (icons), Member of / Members of (links).
Names: Mitsukiyo shows ミツキヨ, Wotoha をとは, Neko Hacker stays Latin, credits 水瀬いのり etc.
Sections vary by data: "Tracks POPULAR | MY LIBRARY" when streaming knows the artist, else "My library" tracks;
"Albums in my library" (sort By popularity, Show more/less); "More from my library" (SINGLES & EPS / APPEARANCES /
COMPILATIONS carousel, appears after Show more or when there are such releases); "Recommended albums" (ALBUMS /
LATEST tabs, DISCOGRAPHY button); KEY MEMBERS OF (groups); Similar artists ("If you like A, B, and C");
New releases for fans of <artist>.
Album display prefs (her show_album_* / album_format): album cells show a format line "FLAC 48/24 | ∫6" and
badges (library icon, TIDAL icon, explicit E, group/"various" icon).

## Settings matrix results (lab, real setting files, 2026-11-26)
- composer_verbosity (credit lines on a compilation, ご注文はうさぎですか？ order the songs):
  Less = "Performed by" only; Default = "Performed by" only (no composer lines on this album); More = Performed,
  Composed, Arranged, Lyrics (same as Always here). Non-compilation check pending (Kessoku Band).
- track_numbers_on_album_details=true: "1 - 1", "1 - 2" (disc - track) between play button and title.
- playlists_on_album_details / tags_on_album_details: no visible change on that album (no track in a playlist or
  tagged) — recheck on 急ブレーキなんてできない！ (tracks in "Songs for driving").
- localized_name_preferences removed (English only): artist header shows the English name big ("Mitsukiyo") with the
  native name under it ("ミツキヨ"); bio language unchanged (bios follow editorial sources, not name languages).
- album display (show_album_* / album_format / album_loudness_range / album_version) removed = Roon default:
  album cells show title + artist only. Noa's values add a third line "FLAC 44/16 | ∫4" (format, version text when
  present, loudness range as ∫N = round(LoudnessRange) (verified: 3.67→∫4, 3.43→∫3, 5.09→∫5)) and a compilation badge (group icon) on the cover.
- artists_sort_to=lastname: no visible change for her artists (mostly single names / Japanese).
- hide_listen_later_on_home_<profile> removed: Home shows a "Listen Later" card after Recent activity (serif title,
  MORE; empty: "You're all caught up / Go find more stuff to add to Listen Later"). Recent activity cards: tracks
  as "<track> / on <album> / by <artist>", albums with the format line; MORE button.

## Album page, Kessoku Band (lab, Noa's settings, reference album)
Header: date, serif title "Kessoku Band" (localized title), album artist under it "結束バンド", Play now split, heart,
Listen Later, ⋯. Genre chip POP/ROCK. Review block: first paragraph of the first editorial source with text
(한국어 위키백과 here), ⌄ expands to the full markdown review (headings, links). Facts column: Length 54 minutes,
Rating ☆☆☆☆☆, Format FLAC 48kHz 24bit, Dynamic range ∫4, (expanded) Added 4 January 2023, "Read more" = list of the
other sources with text (current one bold): 한국어 위키백과, English Wikipedia, ウィキペディア日本語版.
Tabs TRACKS / CREDITS / VERSIONS. No "Performed by" (performers = album artist); Composed / Arranged / Lyrics lines.
VERSIONS: "1 library version" (Currently viewing; cover, title, artist, 14 tracks, format, Dynamic range, Storage
location path, ⋯) and "1 TIDAL version". Below tracks: "<album artist> SELECTED DISCOGRAPHY | MY LIBRARY" carousel
(this album marked "This album"), Recommended albums FOR YOU / NEW RELEASES, Similar Albums.

## Home with Noa's settings (lab baseline, 2026-11-26)
Order: Hi, Noa + library counts (386 artists / 778 albums / 6773 tracks / 4 composers) → Recent activity PLAYED|ADDED
(MORE) → Daily Picks hero ("Because you recently played …") → New releases for you ALBUMS|SINGLES (MORE; first card
expanded with review text) → Your Daily Mixes → Playlists by Roon (MORE) → Recent listening ("12h 49m time listened
last 4 weeks" + per-week bars and a M–S dot grid) → What you've been listening to (Last week ▼): Genres donut,
Your top artists (time bars, MORE), Your top releases (MORE) → Popular local stations (MBC FM4U, More live radio) →
Your recent artists (circles, ‹ › MORE) → Genres for you. Listen Later card hidden (her hide_listen_later_on_home).
## My Tracks table
Columns: #, Track (cover, title, edited-pencil), heart, Length, Album artist (sortable ▼, filter 🔍), Album (🔍),
Release date, gear (choose columns), ⋯. Header: "My Tracks 6754 tracks", Focus, heart filter, Play now split.
## Playlist page
Mosaic cover, serif title, "181 Tracks | 12 hours", Improve chip, Play now split, ⋯. Table: drag handle, ▶, cover,
Track (🔍), Length, Artist (🔍), Album (🔍), gear, ⋯. Names localized (ことの with ja enabled; kotono without).

### Credit levels, verified on Kessoku Band (non-compilation) + the compilation (fmatrix4)
Less = Default: "Performed by" only, and only when performers ≠ album artist (Kessoku: no lines at all).
More = Always: Performed (if ≠ album artist), Composed, Arranged, Lyrics (Lyrics dropped when = composers).

# Survey batch 2 (lab, 2026-11-26): composer, work, tags, focus, sorts, TIDAL, menus, settings dialogs, bookmarks, genres, home period, now playing, artists
Driven in the lab Roon with Noa's client prefs (ko/ja names, editorial ko WP first, credits Always). Screenshots: scratchpad wf/s/*.png.

## [N12] Home "What you've been listening to" (period dropdown)
Dropdown at top right of the panel ("Last week ▾"), 4 options in this order: Last week, Last month, Last year, All time. Current one is not highlighted; menu is a small white popup under the label, arrow flips ▲ while open. Selecting one changes ALL three cards at once (Genres donut + legend, Your top artists, Your top releases); the "Recent listening" block above (14h 43m last 4 weeks) is independent.
Observed (lab): Last week: genres Electronic, Stage & Screen, Asian Pop, International; artists Neko Hacker 5h43m, 花宮 莉歌 5h43m, 早見沙織 2h45m, HoneyWorks 2h44m. Last month: Neko Hacker 5h43m, 花宮 莉歌 5h43m, ちょこ 2h56m, 早見沙織 2h45m; genres add R&B. Last year: ことの 701h19m, miya 462h25m, ちょこ 325h32m, ckwa 324h54m (initials circle "この" / "MA" when there is no photo); releases 超かぐや姫！350h38m ... All time: ちょこ 5530h5m, をとは 2718h44m, irucaice 2564h16m, ことの 2547h18m; releases Angel Gelato 1502h11m, チョコレートシンドローム 702h46m ... Always 4 artists and 4 releases (bars scaled to the first; time as "5h 43m" / "5530h 5m", never days). Genre donut legend shows up to 6 names (+ "Other" for the rest), colors from the accent in descending tints; the donut with a single genre is a full ring. Genres MORE opens a modal "Your top genres" with its own period dropdown (same 4 options) and photo tiles (duotone genre photo, serif name, time at the bottom right e.g. "6h 2m", "5m", "2m", "1m"), ordered by time. Releases rows: cover, title, artist, format line (e.g. "FLAC 44/16 | ∫3", "Mixed Formats | ∫4"), library icon, time right-aligned, bar. Top artists/releases MORE open full lists (not opened). The chosen period is a client setting (file profile_stats_period_selection, value week = Last week; restored to Last week).
## [N3] Tag page / empty state
Rail Tags: title "My Tags" (serif, large). Left dropdown "My Tags ▾": menu with "My Tags" (selected, accent), "Shared Tags" with a toggle switch (on), divider, "+ New Tag...". Right: "By name ▾" sort menu (header SORT BY): Name (↑ arrow, selected), Date created, Date modified; Filter (search). Empty state: card with tag icon "You have no tags" centered. "+ New Tag..." opens modal "Create tag" with Name text field, buttons Create (accent) and Cancel; I pressed Cancel. No tag existed so no tag page; (existing DuxRoon notes say "Add to tag" lives in item ⋯ menus).
## [N7] Rail Playlists
"PLAYLISTS >" label (click opens My Playlists page). "+" menu: New Playlist, New Smart Playlist (2 items). "⋯" menu: header SORT BY with Name, Track count, Length, Date modified (selected, arrow down = descending). Nothing created. My Playlists page: "By date modified ▾" (same 4 sort options), "+ New" menu: New playlist, New Smart Playlist, New folder. Filter. TIDAL group tile "TIDAL 0 playlists"; row "Songs for driving 181 tracks, 12 hours" with ⋯.
Playlist row ⋯ (My Playlists page): header (mosaic, name, "181 tracks"), quick actions Add to library (disabled), Add to playlist, Add to Listen Later (disabled), then Add to tag, Export..., Edit..., Move..., Copy..., Delete playlist.
## [N6] TIDAL page
Top: TIDAL logo centered, refresh button (circular arrow) at the top left next to back (on a tab; forward arrow appears between them once there is forward history); tabs WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION (selected one dark with a red underline). Each shelf: title, ‹ › arrows (‹ disabled at the start) and MORE pill; track shelves have only MORE (3-column cells, 9 shown); every MORE page has the TIDAL logo glyph before its title.
WHAT'S NEW, top to bottom: Mixes for you (5 square mosaic cards, play button overlay, "My Mix N", artists line "A, B, C, and more"; MORE opens a grid of ALL mixes: My Mix 1 to 8, 5 per row); Recommended new tracks (3-col, 9 cells: title, length, "on <album> by <artist>", tiny TIDAL/library icons; MORE opens a table page "Recommended new tracks" with Play now split at the top right: cover, title (+ icons), artist link, album link, length, ⋯; ~25+ rows); Suggested new albums (5 covers: E explicit badge top-left, TIDAL badge bottom-left, date, title, artist, format line "FLAC 48/24"; MORE = grid 5 per row, many rows); Popular playlists on TIDAL (wide 3-up cards: TIDAL "PLAYLIST" tag, serif title, play button; MORE = 3-per-row grid, many rows); Your listening history (one card "My Most Listened", artists line). No Staff picks etc. here.
EXPLORE: Genres (chip tiles, accent fill, serif name, ‹ › : Blues, Clásica, Comedia, Country, Dance, Electrónica ... names are in the TIDAL account locale (Spanish here), no MORE); a chip opens a page titled with the genre (Blues): New playlists (wide cards, ‹ › MORE), New albums (covers, MORE), New tracks (3-col, MORE) ... ; HiRes: Headphone Classics (wide playlist cards: R&B / Gospel / Hip-Hop: Headphone Classics...); Staff Picks: Albums (covers+date+title+artist+format); Staff Picks: Playlists; Staff Picks: Tracks (3-col); Moods (chip tiles: Relajación, Fiesta, Ejercicio, Romántico, Concentración); Top albums; Top tracks; TIDAL rising (albums); Rising tracks. Every shelf except the chip rows has MORE.
PLAYLISTS: New playlists (Thanksgiving Classics, ...), Staff picks, Popular playlists on TIDAL (each: 3 wide cards, ‹ › MORE). MORE on Staff picks = grid 3 per row (Upload Spotlight: Rock, Office Rotation..., EastHaus..., Moon Songs, ...). Opening a TIDAL playlist card: page with cover, serif title, Play now split (greyed while loading), ⋯, table header Track / Length / Artist / Album (+ gear for columns); it showed "This playlist is empty." and header "0 of 20 Tracks | 68 minutes" with a "Reset" chip: tracks never loaded in the lab (TIDAL playlist content not fetched), so row layout not observed. TIDAL playlist ⋯ menu: header (cover, name, "20 tracks"), quick actions Add to library (disabled), Add to playlist, Add to Listen Later (disabled), then Export..., Copy... (no Edit, no Delete). 
MY TIDAL COLLECTION: Favorite Artists ("You don't have any favorited artists."), Favorite Albums (cover grid, no MORE; badges: TIDAL, group icon on a shared/various one), Favorite Tracks ("You don't have any favorited tracks."). Empty shelf = title + one centered bold sentence, no arrows.
## [N9a] TIDAL track (search results "Bohemian Rhapsody" by Daisy Gray, TIDAL-only)
Search results page: sections Tracks (3-col cells, MORE), Composers (circles with initials "BR"; hits are composers whose name matches), Compositions (cards: cover, title, "Composed by <name>"), top-right: library-only toggle icon + Filter. Track cells have no visible row ⋯; right-click on a cell selects it (accent tint, radio circle at the right of every cell, top bar turns into selection bar: "1 selected ▾", Play now split, ⋯ circle, ✕ at the far right). Selection ⋯ menu for a TIDAL track: header (cover, title, artist), quick actions Add to library, Add to playlist, Add to Listen Later, then Go to album, Go to <artist>, Share..., Export..., Ban this track. (No Add to tag, no lyrics/credits/file info for streaming tracks.)
## [N5a] Composers sort + toggle
Composers page: "My Classical Composers", subtitle "4 of 879 composers" + link "Show all composers" (default is classical only). Link toggles: title "My Composers", "879 composers", link "Show only classical composers" (round portraits sorted by name, initials circles for those without a photo: "16", "42", "5U"; names starting with digits sort first, ascending). Play now split, Focus >, heart filter, sort "By name ▾" with SORT BY: Name (↑, selected), Number of compositions, Most played; Filter.
## [N1] Composer page (Handel; Noa's settings: ko Wikipedia first)
Opening a composer (round portrait on Composers) gives the same layout as an artist page: full-width 16:7 photo banner (the page background is tinted warm grey from the photo), name in big serif white bottom-left (wraps: "George / Frideric Handel"), under it Play now split, heart, Listen Later (clock +), ⋯; bottom-right "(i) Improve this photo". Tabs OVERVIEW / DISCOGRAPHY / COMPOSITIONS (red underline = current; scrolled: sticky header with composer name + tabs). Genre chips row (centered, uppercase pills): CHAMBER MUSIC, CHORAL, CLASSICAL, CONCERTO, HOLIDAY, KEYBOARD, OPERA, ORCHESTRAL, VOCAL (alphabetical). OVERVIEW: bio at left (first paragraph of first enabled editorial source with text, clamped to 2 lines + centered ⌄ below it); clicking ⌄ expands to the FULL source article inline (headings 초년 / 가족, links in accent, many paragraphs; no collapse chevron seen at the top, the article just runs on). Right facts column: Born "23 February 1685 / Halle (Saale), Germany", Died "14 April 1759 (aged 74) / London, England, UK", Around the web (icon buttons: only Facebook here), "Read more" = list of the other sources with text: 한국어 위키백과 (bold = current), English Wikipedia, ウィキペディア日本語版, TiVo artist biographies. Then "From my library" section.
Expanded bio: full Wikipedia article inline (images with captions, section headings, links), ends with "Wikipedia article <title>, released under CC BY-SA 3.0" and a centered ⌃ to collapse again.
Composer OVERVIEW order after the bio: "From my library" (album cards for albums whose tracks he composed: cover, date, title, artist, format line; the lab shows a らき☆すた BGM CD credited with Handel's "Joy to the World"); "Compositions in my library" (MORE; cards in a 2-col grid: title + "Composed 1742"); "Recommended albums" (accent panel, ‹ › + DISCOGRAPHY button; cards "Album · 5 July 2011", title, performers, format, TIDAL badge); "Notable compositions": one row per form, label with ▸ icon (OPERAS, ORATORIOS, SUITES, CONCERTOS), each a 2-card carousel with ‹ › (cards: title with catalogue no., "Composed 1724"); "Similar composers" (2x3 grid of portrait circles + name, ‹ ›); "Top conductors of <composer>" (3 big photo cards, serif name, ‹ › MORE); "Top performers" (blue banner, 3 duotone portraits with serif names: Cecilia Bartoli, Renée Fleming, Anne Sofie von Otter); "INFLUENCES / FOLLOWERS" red banner with the composer name and circle portraits. (Banners are clickable.)
Banners are links: red banner opens a page "Influences / Followers" (red hero, then "Influences" circle row, "Followers" circle carousel ‹ ›). Top performers banner opens page "Top performers" (title + Filter; 6 portrait circles per row: Cecilia Bartoli, Renée Fleming, Anne Sofie von Otter, Maurice André, Lorraine Hunt Lieberson, Joyce DiDonato; no sort).
Composer DISCOGRAPHY tab: toolbar "> Focus", library-only icon (circle, looks pressed by default), heart (favourites) filter, sort "Albums by popularity ▾" (SORT BY: Date, Popularity (↓ default), Title), Filter. One group heading "Composed by (5483)" (count of albums with his compositions, library + TIDAL), then a 5-per-row cover grid: TIDAL badge (+ group/various icon), date, title, artist(s), format line (FLAC 44/16, MQA 44kHz). (Only one group here; artists have Main albums / Singles & EPs / ... groups instead.)
Composer COMPOSITIONS tab: toolbar (sticky): "> Focus" (tooltip Ctrl G), Library icon (tooltip "Library"; outlined = off; click = accent filled = only compositions that are in my library, Handel goes 100s -> 1 "Joy to the World (theme by Handel)", Song, Composed 1742; click again = off), heart filter, sort "By popularity ▾" (SORT BY: Composition date, Popularity (↓ default), Title, HWV number, Opus number: the catalogue-number choices are per composer, Handel has HWV), Filter. List: one full-width grey card per work: bold title with catalogue no. ("Messiah, oratorio, HWV 56"), grey form line ("Oratorio", "Opera", "Concerto for Orchestra, Solo Instrument", "Suite for Solo Keyboard"), "Composed 1741" (or "Composed 1710 – 1717"), 2-line description excerpt (Roon's work blurb). Infinite scroll, thousands of works.
## [N5b] Compositions table sort + columns
My Classical Compositions: title (serif, smaller), link "Show all compositions" (toggles to the full list), "> Focus", heart filter, Play now split (top right). No sort dropdown: the TABLE headers sort. Columns: Composition (🔍), Composer (🔍), Date, Period (🔍), Form (🔍), Instrumentation (🔍), gear. Default sort = Composition ascending (accent header with small ▲). Clicking another header (Date) sorts it ascending (▲), clicking again flips to descending (▼); the active header is accent. Gear menu (toggles): Composition, Composer, Date (disabled/greyed while it is the sort column), Period, Form, Instrumentation, Recordings (off by default), divider, "Restore defaults". Rows: cover, title (2-line clamp), heart (accent outline = favourite-able), Composer link, Date ("1889 - 1897" ranges), Period (Baroque, Modern), Form (Gigue, Song, Symphony, may be empty), Instrumentation (Mixed Ensemble, Solo Keyboard, Orchestra, Mixed Duet), ⋯.
## [N2] Composition (work) page, "Je te veux (I Want You), café-concert song for voice & piano" (Satie), opened from Compositions
Opening a row from the table. Header (no banner): year "1897" (small), huge serif title (wraps), "Composed by Erik Satie" (name = link), "66 recordings", grey meta "Modern, Mixed Duet, Song, 5 minutes" (period, instrumentation, form, length), Play now split, heart, ⋯ (circle). Description at left (first paragraph of the first editorial source with text, clamped 3 lines, centered ⌄ expands to the full Wikipedia text with images + captions and "Wikipedia article <title>, released under CC BY-SA 3.0", ⌃ collapses); right "Read more" with sources (current bold: English Wikipedia, ウィキペディア日本語版, TiVo composition synopses). Then: "Top performers" (3 photo cards, serif names, ‹ ›), "Popular Songs by Erik Satie" (2-col cards with title + "Composed 1904", ‹ › MORE), then "All recordings" (centered serif heading). Toolbar: "> Focus", Library icon (only recordings in my library), heart, then a dropdown "Recordings by popularity ▾" with TWO groups: VIEW: Albums / Recordings (selected), SORT BY: Recording date, Release date, Popularity (↓ default), Album; below a divider the toggle "Only complete recordings" (on by default); Filter. In Albums view the dropdown label becomes "Albums by popularity" and the sort list shrinks to Date, Popularity, Title; the body becomes a 5-per-row cover grid (TIDAL / library / group badges, date, title, artists, format line).
Recordings view: rows (hover = accent tint): small cover, "Released 1984" (grey, small) over the title (bold), then three columns "PERFORMED BY" (artists, wraps), "APPEARS ON" (album titles), "PERFORMED" (date range + venue, e.g. "May 1983, Kingsway Hall, London, England"; absent when unknown); right: length (5:14) and ⋯; hovering a row shows the play control over the cover (Play now split: Play now / Add next / Queue (0:00)). Sorted by popularity by default; includes TIDAL and library recordings mixed.
Work page buttons: Play now split ▼ = Play now / Add next / Queue (0:00) (NO Shuffle). ⋯ menu: header (cover, title, "Composed 1897", heart), quick actions Add to library / Add to playlist / Add to Listen Later (all three greyed out here), Add to tag, Export..., Edit..., Ban this work.
## [N5c] My Tracks sorting + columns
No sort dropdown; the table headers sort. Sortable (click = ascending ▲ in accent, click again = descending): Track, Length, Album artist, Album, Release date (verified Track asc starts with "!", Release date asc starts 2005; Length asc shortest first 0:06). "#" is NOT sortable (no-op). Default = Album artist ▲. Gear menu toggles: Track number (on), Track name (on), Length (on), Album artist (on; greyed while it is the sort column), Artist (off), Composer (off), Album (on), Release date (on), Date added (off), Dynamic range (off), Plays (off), Last played (off), Path (off), divider, Restore defaults. Search icons on Track, Album artist, Album (+ Artist/Composer when shown) filter that column only.
## [N9b] Track ⋯ menus
Library track, album page row ⋯: header (cover, title, "artist" line), quick actions Add to library (disabled, it is already), Add to playlist, Add to Listen Later; then Add to tag, View credits..., Go to composition, View file info..., Share..., Export..., Go to folder..., Edit..., Ban this track. (No Go to album / Go to artist on the album page itself; they appear in lists elsewhere, e.g. playlists, queue.)
Library track, My Tracks table row ⋯: same header + quick actions, then Add to tag, View file info..., Share..., Export..., Go to folder..., Edit..., Ban this track (no View credits / Go to composition there).
Album page track rows (this album 40mP "だんだん早くなる"): ▶ circle, title (+ pencil icon = edited, "Also performed by GUMI, IA, galaco" second line), ◉2 versions count (only when >1; accent), heart, length, "▶32" play count, ⋯. Right-clicking a row selects it (tint) the same way as in TIDAL lists.
Album ⋯ (header: cover, title, artist, format line "ALAC 44/16 | ∫3", heart): quick actions Add to library (disabled), Add to playlist, Add to Listen Later; Add to tag, Share..., Export..., Go to folder..., Edit..., Ban this album. (Share... is on this one as well.)
Artist ⋯ (40mP): header (round avatar, name), quick actions Add to library (disabled), Add to playlist, Add to Listen Later; then Add to tag, Share..., Export..., View tracks in library, View albums in library, Edit..., Improve this artist image..., Ban this artist.
Playlist ⋯: see N7 (Add to tag, Export..., Edit..., Move..., Copy..., Delete playlist). Work ⋯ see N2. TIDAL playlist ⋯: Export..., Copy... only.
Artist split ▼: Play now / Start radio (artists only; works: Play now/Add next/Queue; albums: Play now/Shuffle/Add next/Queue).
Search popup (top bar magnifier): dims the page, field at top right with ✕; before typing it shows "RECENT" with the last searches (query rows with a magnifier circle, or picked items such as an album with cover/"Album"/title/localized title), each with a ✕ to remove.
Search results page ("Search results for "Mitsukiyo""): top right Library icon (library-only toggle) + Filter. Sections in order: Top result (big round photo, "Top result", type label ARTIST, name), Artists (circle row), Albums (MORE; 3x2 compact rows: cover, title, artists, small source badges: TIDAL, library, group; format line "FLAC 48/24 | ∫2" for library albums), Tracks (MORE; 3-col 9 cells with a library or TIDAL icon at the right), Composers (circles), Compositions (2-col cards with cover, title, "Composed by"). Names follow the localized-name prefs (ミツキヨ).
## [N14a] Mitsukiyo artist page (Noa's settings: ミツキヨ, ko Wikipedia first)
Banner: 16:7 photo (the artwork), "ミツキヨ" big sans (CJK) white bottom-left, Play now split (▼: Play now / Start radio), heart, Listen Later, ⋯, "(i) Improve this photo". Tabs OVERVIEW / DISCOGRAPHY / COMPOSITIONS. Genre chip POP/ROCK.
OVERVIEW: bio at left: first paragraph of the ko Wikipedia text clamped to ONE line + ⌄. Click ⌄: expands the full article inline (headings "활동", "Unwelcome School" bold, paragraphs, links), ends with "Wikipedia article 미츠키요, released under CC BY-SA 3.0" and ⌃ to collapse. Right column: Born "3 February 1995 (aged 31) / South Korea", "Around the web" (X, web globe icons), "Read more" (한국어 위키백과 bold = current, ウィキペディア日本語版), "Member of" (circle with initials ユリ + "ユメガタリ"). Then "Tracks POPULAR | MY LIBRARY" (MORE): POPULAR = 4 TIDAL tracks (title, length, cover, "on <album>", "also by ..." only when other artists, source icon); MY LIBRARY = the 2 library tracks (未完成ロマンチック 4:23 and [Instrumental]), "also by ことの". "From my library" with tabs SINGLES & EPS | APPEARANCES: singles = 1 card (未完成ロマンチック, date, "Mitsukiyo / kotono", "FLAC 48/24 | ∫2"); APPEARANCES = 4 library albums (Neko Hacker IV: Mirai Post, えんどれすにゅーわーるど, 순애몽(純愛夢), Neko-Write, Vol. 1) with format lines. Recommended albums (blue accent panel, ‹ ›, DISCOGRAPHY pill): 5 cards ("EP · 21 December 2023", "Single · 31 July 2023", title, artists, TIDAL badge). Similar artists (2x3 grid; "If you like A, B, and C"). "New releases for fans of ミツキヨ" (6 release cards, ‹ ›): artist (serif), title, date, source icons, cover right.
DISCOGRAPHY: toolbar Focus, library icon, heart, "Albums by popularity ▾" (VIEW: Albums (selected) / Recordings; SORT BY: Date, Popularity (↓), Title), Filter. Groups in order with counts: "Main albums (2)", "Singles and EPs (11)" (5-per-row, first 10 then "Show more ⌄" (click reveals the rest: 11th card), "Appearances (9)", "Compilations (2)". Cards: cover with source badges (TIDAL, library, group "various"), date, title, artists, format line for library albums. Switching VIEW to Recordings: flat list (cover, title, "PERFORMED BY", "APPEARS ON", release date, length, ⋯), sort list becomes Release date, Recording date, Popularity (↓), Title + a DISABLED toggle "Only complete performances" (greyed).
COMPOSITIONS: Focus is greyed/disabled here; library icon, heart, "By popularity ▾" (SORT BY: Composition date, Popularity (↓), Title), Filter. Cards: cover + title only (no form/date/description when the work has no metadata: 未完成ロマンチック, 私だけday by day, take off, ふしぎな夜に冒険を, Hero in the heart, 그림자까지 좋아...), tall grey cards with empty lower area.
## [N14b] wotoha (をとは) artist page
Banner: collage artwork, "をとは" big sans white bottom-left, buttons as above. Genre chip STAGE & SCREEN. NO bio and NO ⌄ (no enabled editorial source has text for this artist). OVERVIEW starts with the facts row centered in one line (no bio block): Born "28 October 2002 (aged 24) / Japan", Also known as 海月ねう, Around the web (6 icons: X, Instagram, X, Instagram, X, web), Member of "2年C組のともだち, をなもみだっ, Generation Z, 地球平面説" (names as plain text links, no circles when several). Then "My library" (instead of Tracks POPULAR | MY LIBRARY: there are no popular streaming tracks) with MORE: 3-col, 6 library tracks (title, length, cover, "on <album>", "also by ..."). "Albums in my library" with "By popularity ▾" (SORT BY: Popularity (↓), Release date, Title): 4 cards (date, title, artist, "FLAC 48/24 | ∫5"; group icon on WotoHacker The Best). Under it "Show more ⌄" / "Show less ⌃": it toggles the section "More from my library" with tabs SINGLES & EPS | APPEARANCES | COMPILATIONS and ‹ › carousel arrows (cards 5 visible, incl. a video-thumbnail 16:9 cover for ワクセイラボ, 2025). The section is shown expanded by default after landing from the artist link here (Show less ⌃), and collapsing it hides the whole section. "Recommended albums" accent panel: tabs ALBUMS | LATEST, ‹ › (not on LATEST when it fits), DISCOGRAPHY pill; ALBUMS = 5+ cards "Album · 26 October 2025" / "Single · 6 November 2022", title, artists, library/TIDAL format line; LATEST = 3 newest ("Single · 24 July 2026" Classmates..., "EP · 26 April 2026"). Similar artists (2x3, initials circle "YC", "SF" when no photo), "New releases for fans of をとは".
DISCOGRAPHY: same toolbar; groups "Main albums (6)", "Singles and EPs (27)" (shows 10, "Show more ⌄"), "Appearances (14)" (10 + Show more), "Compilations (2)". Library items carry the library badge (and TIDAL badge when both exist). A video release shows as a 16:9 cover.
COMPOSITIONS: plain tall cards with cover + title only (O108ROCKET, J'sRPG, クリエイティブになろう, クラスメイト, ワクセイラボ, Digital Life Hacker ...), same toolbar as Mitsukiyo (Focus disabled).
## [N11] Genres page + a genre page (Pop/Rock)
Genres rail page: big serif "Genres", sort dropdown "By number of albums ▾" (SORT BY: Number of albums (↓, default), Name). Mosaic with rows of 3 tiles of varying width (wide + narrow) in a fixed 3-column rhythm, each a duotone photo (accent tint over greyscale) with a centered serif genre name: Stage & Screen, Pop/Rock, Electronic, International, Classical, Rap, (Jazz?...), Easy Listening, Religious, Children's, Reggae, Country, Folk, Blues, Comedy/Spoken (last). Sticky title "Genres" appears in the top bar after scrolling. The sort popup does not close on Escape, only on an outside click.
Genre page (Pop/Rock): hero photo banner (rounded card, 16:7), serif name bottom-left, Play now split, ⋯ circle (NO heart, NO Listen Later). Below: description (Roon's TiVo-style text, clamped to 4 lines with a centered ⌄; click expands the full text + ⌃). Sections in order: "Albums in your library" (‹ › MORE; covers with title, artists, "FLAC 44/16 | ∫4"), "Artists in your library" (round photos 5 visible, names, ‹ › MORE), "New releases for fans of Pop/Rock" (release cards; the FIRST card is double height with the album blurb text), blue accent panel with "Recommended albums" (cards, TIDAL badge, ‹ ›) and "Recommended artists" (circles + "If you like A, B, and C", ‹ ›), "Popular stations" (‹ ›: logo, name, "London, UK, 105.8 FM", AD-FREE chip), "Subgenres" (heading + its own sort dropdown "By number of albums ▾") with the same duotone tile mosaic (Asian Pop, Pop, Heavy Metal, Alternative..., Hard Rock, Dance-Rock, Art Rock, Glam Rock, Arena Rock, Power Pop, Dance-Pop, Adult Contemporary, Asian Rock, ... Baroque Pop, Boogie Rock, Brill Building Pop, British Folk-Rock, British Invasion, British Trad Rock, Bubblegum, Canterbury Scene, Celebrity, ... alphabetical in the Name sort; ~100 tiles). Clicking a subgenre tile opens its own genre page of the same layout (its subgenres section only when it has children).
Genre page buttons: Play now split ▼ = Play now / Shuffle / Start radio; ⋯ menu: header (small cover tile labelled "Genre", name), quick actions Add to library / Add to playlist / Add to Listen Later (all disabled), Add to tag, Edit... Escape also re-collapses the expanded description (page relayout).
## [N4] Focus panel on My Albums
"> Focus" (tooltip "Focus  Ctrl G") sits left of the heart filter under the Play now row; click toggles the panel (chevron turns ⌄ and the label accent). The panel is a grey rounded card with category COLUMNS in a horizontal scroller (‹ › arrows at the card's left/right middle; ‹ disabled at the start). Each column: header (uppercase, ▾ arrow when it has a menu), up to 6 value rows "Name (count)" and a "View more" link. Order (scrolling right): GENRES, RELEASE DATE, PERFORMERS, COMPOSERS, PRODUCTION, MOST PLAYED, PLAYED IN THE LAST, ADDED IN THE LAST, RATING, ALBUM TYPE, OTHER, LABELS, STORAGE LOCATIONS, INSPECTOR (twice: first column Track count [All], Disc count [All], Exportable, Banned (in library), Identified, Corrupt, Duplicates, Hidden, Multiple audio formats, Contiguous tracks, Has genres, Has cover, Has date; second column Large Cover, Medium Cover, Small Cover, Has back cover, Has liner notes, Has PDF, Has additional images), FORMAT, SAMPLE RATE, BIT DEPTH, CHANNEL LAYOUT.
Values (this library): GENRES Stage & Screen (164), Pop/Rock (130), Electronic (104), International (9), Classical (3), Rap (3) + View more; RELEASE DATE 1990s, 2000s, 2010s, 2020s (+ View more; no counts); PERFORMERS name (n) sorted by count (ななひら (69) ...) ; COMPOSERS (畑亜貴 (102) ...); PRODUCTION (浅野浩伸 (14) ...); MOST PLAYED Top 25 / 50 / 100 / 250 / 500 / 1000 played; PLAYED IN THE LAST and ADDED IN THE LAST: Day, Week, Month, 3 Months, 6 Months, Year, (All time on played; Added also has View more); RATING 1+ stars (4) ... 5 stars (0), Picks (0); ALBUM TYPE Single (331), Main release (252), EP (110), Soundtrack (58), Other (20); OTHER MQA (10), Live (10), Compilation (45); LABELS PONY CANYON (107) ... [no label] (41) + View more; STORAGE LOCATIONS Music (775), TIDAL Library (2); FORMAT ALAC (136), FLAC (610), WAV (6), AAC (12), MP3 (11), TIDAL (2); SAMPLE RATE 44.1kHz (599), 48kHz (158), 88.2kHz (1), 96kHz (35), 192kHz (2); BIT DEPTH 16bit (563), 24bit (207), 32bit (2); CHANNEL LAYOUT Other (1), 1.0 (1), 2.0 (776).
Behaviour: clicking a value (e.g. "Top 25 played") applies it: title becomes "25 of 777 albums", an accent chip "+ 25 Most played ✕" appears next to the heart, plus a link "Create Smart Playlist" (opens the smart-playlist builder from the current filters); the selected value turns accent/bold and ALL other columns recompute their counts and lists to the filtered set (Genres: Pop/Rock (7), Electronic (3), Stage & Screen (1)). More values in other columns can be added (AND across columns). Chip ✕ (or deselecting) removes it and the list returns to 777. Header ▾ menus: PERFORMERS/GENRES/COMPOSERS/PRODUCTION headers carry an "eye/overlap" icon = match mode; clicking the header opens a small popup: "Pin" (keep that column at the left of the panel) and, for the multi-select columns, MODE: "Match all" (selected, default) / "Match any". Single-select columns (MOST PLAYED etc.) only have "Pin". "View more" opens a modal titled with the category (Genres): list of ALL values (Stage & Screen (164), Pop/Rock (130), Electronic (104), International (9), Classical (3), Rap (3), Jazz (1), Latin (1), R&B (1)), a chevron ⌄ per row that has sub-genres to expand, "Sort by library ▾" at the top right of the modal (also Sort by name/count presumably, not opened), and a Done button. Left the filter removed and the panel closed (777 albums).
## [N5d] Sort dropdowns (all "SORT BY" popups; selected option = accent with an arrow showing the direction; the label on the button becomes "By <option lowercase>")
My Albums: Artist (↑, default), Most played (↓), Date added (↓, newest first), Date (↑, oldest first), Album title (↑), Random (no arrow; tooltip "New random sort - Your collection, reshuffled every time!"). Verified: Most played starts with Angel Gelato, チョコレートシンドローム (library play counts); Date added starts with the newest imports (可愛くてごめん, 好きになったのは×××でした); Date starts with 2000s MP3s (Sweet♥Heart); Album title starts with 39×YOU, 100%ちゅ～学生 (digits then kana/latin).
My Artists: Name (↑ default, digits/CJK first: 2年C組のともだち, 40mP, 429, A4。), Most played, Album count. Round portraits, initials ("AS", "AN", "BJ") when no photo.
My Tracks: no dropdown (column headers, see N5c). Composers: Name (↑), Number of compositions, Most played. Compositions: no dropdown (column headers, N5b). My Playlists page and the rail ⋯ menu: Name, Track count, Length, Date modified (default, ↓). Genres: Number of albums (↓), Name. Tags: Name (↑), Date created, Date modified. Artist/composer Discography: Date, Popularity (↓), Title (+ VIEW Albums/Recordings). Artist Overview "Albums in my library": Popularity (↓), Release date, Title. Work page recordings: Recording date, Release date, Popularity (↓), Album (+ toggle). Composer compositions: Composition date, Popularity, Title + catalogue number. Home period: Last week/month/year/All time.
Re-selecting the already selected option: not verified (did not want to disturb the lab).
## [N8] Settings > General dialogs (opened, read, closed with Escape; nothing changed)
General page (top to bottom): ROON SERVER card (name, IP, Signed in as <account>, Logout, View account info, ✕ Disconnect); BROWSING PREFERENCES: Always show the sidebar (when space permits) [toggle Yes], Show playlists in the sidebar [Yes], Customize album display [Edit ▾], Allow for more covers and photos [No], Show hidden tracks and albums (?) [No], Folder browser shows cover art when available [Yes], Show composer credits [Always ▾], Languages for artist and album names [Edit ▾], Editorial sources [Edit ▾]; ALBUM PAGE PREFERENCES: Show track numbers, Show playlist links, Show track tag links, Show library counts for recordings (toggles, all No here); BROWSER SORT PREFERENCES: Album dates for sorting [Original release date ▾], Name for artist sorting [First name ▾], Name for composer sorting [Last name ▾], Name for compilation sorting [Use album title ▾]; LISTEN LATER PREFERENCES: Show Listen Later on Home [No], Customize when items are marked as played [Edit ▾]; STREAMING CONTENT PREFERENCES: Prefer edited versions ("Clean") [No] (sub text "This does not block access to explicit content", More info link), How would you like Roon to treat MQA encoded content? [▾ "Treat MQA as worse than CD quality, but not as bad as lossy codecs"]. Toggles show "Yes"/"No" text next to the switch. "Edit ▾" opens a modal dialog with NO buttons: it saves each change immediately and closes with Escape or a click outside.
Customize album display: modal, left a live preview tile (grey cover with the E explicit badge and all badge glyphs, then "Album name", "Artist name", "Album format | Album version | Dynamic range"), right a list of toggles (switch + label), in order: Show album listen later badge (on), Show album favorite badge (on), Show album banned badge (on), Show album pick badge (OFF), Show "in library" badge (on), Show Qobuz badge (on), Show TIDAL badge (on), Show explicit badge (on), Show album rating (OFF), Show live badge (on), Show compilation badge (on), Show bootleg badge (on), Show MQA badge (on), Show nugs badge (on), Show album format (on), Show album version (on) (the dialog is cut off at the bottom of the window, a dynamic range toggle is probably below it; the real keys are show_album_* / album_format / album_loudness_range / album_version).
Customize when items are marked as played (modal titled "Listen Later"): "Move content to the Played section after either:" two sliders. Duration played: stops Never / 15 min / 30 min / 1 hr / 2 hrs (currently 30 min). Percentage played (albums and tracks only): Never / 25% / 50% / 75% / 100% (currently 25%). Not changed.
Languages for artist and album names: modal, text "Roon will display artist and album names in the languages you can read. Order the list below to reflect which languages you're most comfortable with." Ordered list with drag handles and a switch each: English (always on, faded/locked, first), 한국어 (on), 日本語 (on), then off: Deutsch, Français, Nederlands, Русский, Italiano, Polski, Magyar, 简体中文, Svenska, Norsk, Español. Languages in the language's own script. Order = priority; off ones are greyed with faded handles. 
Editorial sources: modal, text "Roon can display long form text like album descriptions and artist biographies from multiple sources." Ordered list with drag handles, a small grey language label above each source name and a switch: 한국어 한국어 위키백과 (on), English TiVo album reviews (on), English English Wikipedia (on), English TiVo artist biographies (on), English TiVo composition synopses (on), 日本語 ウィキペディア日本語版 (on), then off: English Simple English Wikipedia, Dansk Dansk Wikipedia, Deutsch Deutschsprachige Wikipedia, Español Wikipedia en español, Français Wikipédia en français, Italiano Wikipedia in italiano, Magyar Magyar Wikipédia, Nederlands Nederlandstalige Wikipedia. Order = which source's text is shown first (the "Read more" list on pages shows the enabled ones that have text for that item); only enabled sources are used. Not changed.
Re-selecting the SELECTED sort option flips its direction (verified on My Albums: Artist ↑ -> click Artist again -> ↓ and the grid order reverses, label stays "By artist"; clicking again restores ↑). Restored.
## [N10] Bookmarks
Top-bar bookmark button (ribbon, Ctrl-B): popup menu directly under it with only "Add bookmark..." when there are no bookmarks (saved bookmarks would be listed above it, not verified: bookmarks are stored with the profile on the Core, so I did not save one). "Add bookmark..." opens a small modal "Add bookmark": field "BOOKMARK NAME" (EMPTY, not prefilled with the page name, on Settings and on My Albums alike), buttons Save (accent) and Cancel (grey pill). Cancelled.
## [N13] Now Playing "Customize"
Not reachable without a zone: with no zone selected the transport bar shows only the pill "Select an audio zone", Ctrl-S does nothing and there is no Now Playing view or gear (I did not open the picker or select a zone). What the lab's client keeps for it: Settings/nowplaying_pages_v2 (her copy) = ordered JSON list of pages, each {type, bg, checked}: Nowplaying (bg Album, checked), Lyrics (bg Blur, checked), Clean (no bg, UNchecked), Composition (Blur, checked), Review (Blur, checked), Bio (Blur, checked), Credits (Blur, checked). So the Customize list = these pages in that order with checkboxes, and drag to reorder; the exact labels/Show track format/Cycle-through-gallery toggle are as in the earlier "Now Playing" section above (from her screenshots).
## Client-side state files the survey touched (all put back)
artist_detail_library_expand (true = the "More from my library" carousel section on artist pages is expanded; the "Show more ⌄ / Show less ⌃" link under Albums in my library toggles it; restored to true), artist_toptracks_tab (Popular | InLibrary: the Tracks POPULAR / MY LIBRARY tab choice persists across artists; left on Popular, it was InLibrary before the survey), profile_stats_period_selection (week | month | year | all; Home dropdown; restored to week), genrebrowser_order/direction (AlbumCount/Descending, untouched), artist_library_albums_sort/_flip (Popularity/Descending, untouched).
