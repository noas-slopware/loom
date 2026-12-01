# Loom IPC Protocol v1

`loomd` is a headless Roon backend daemon (Qt6::Core/Network/WebSockets only, no GUI/QML/Wayland dependencies). Frontends (DMS M3E, GTK4/libadwaita, Kirigami Plasma/PlaMo, DMS Roon bridge, CLI tools) connect to `loomd` over a user-private Unix domain socket.

## Transport
- **Socket path:** `/tmp/codes.noa.Loomd-<uid>` (overridable via `LOOM_DAEMON_SOCKET` or `--socket <name>`).
- **Framing:** UTF-8 newline-delimited JSON (`\n` terminated, one JSON object per line).
- **Permissions:** `0700` / `QLocalServer::UserAccessOption`.

## Handshake
Client sends:
```json
{"v": 1, "cmd": "hello", "client": "loom-gtk", "role": "ui", "subscribe": "full"}
```
- `role`: `"ui"` (receives `open` deep-link events), `"bridge"`, or `"cli"`.
- `subscribe`: `"full"` (full state + models + lyrics + position) or `"mini"` (lightweight now-playing/DSP state for `dms-plugin-roon`).

Daemon replies:
```json
{"v": 1, "event": "hello", "version": "0.1.0", "protocol": 1}
```
followed immediately by a `snapshot` (for `"full"`) or `state` (for `"mini"`).

## Server -> Client Events (`subscribe: "full"`)
- `snapshot`: `{ "event": "snapshot", "props": {...}, "models": { "<id>": {...} }, "position": {"sec": 12.3, "playing": true}, "lyrics": {"lrc": "...", "plain": "...", "source": "Roon"} }`
- `props`: `{ "event": "props", "changes": { "<propName>": <value>, ... } }`
- `position`: `{ "event": "position", "sec": 42.5, "playing": true, "exact": true }`
- `lyrics`: `{ "event": "lyrics", "lrc": "...", "plain": "...", "source": "Roon" }`
- `modelReset`: `{ "event": "modelReset", "id": "queue", "roles": [...], "total": 12, "count": 12, "loading": false, "rows": [...] }` (used for small `RowModel` lists <= 200 rows)
- `modelMeta`: `{ "event": "modelMeta", "id": "albums", "roles": [...], "total": 2400, "count": 2400, "loading": false, "reset": true }` (used for virtual paged models)
- `modelRows`: `{ "event": "modelRows", "id": "albums", "start": 0, "rows": [...] }`
- `message`: `{ "event": "message", "text": "..." }`
- `playlistDeleted`: `{ "event": "playlistDeleted", "oid": "..." }`
- `folderResolved`: `{ "event": "folderResolved", "location": "...", "path": "..." }`
- `open`: `{ "event": "open", "req": { "page": "nowplaying", "zone": "...", ... } }`

## Client -> Server Commands
- `call`: `{ "cmd": "call", "method": "<name>", "args": { ... } }` (e.g. `playPause`, `next`, `previous`, `seek`, `volume`, `mute`, `openAlbum`, `openArtist`, `search`, `playAlbum`, etc.)
- `setProp`: `{ "cmd": "setProp", "name": "currentZoneId" | "autoApproveExtensions" | "manualCoreHost" | "tagsView" | "albumsView" | "folderView", "value": ... }`
- `setSetting` (a `call`): `{ "cmd": "call", "method": "setSetting", "args": { "key": "showTrackNumbers", "value": true } }`. Changes one UI setting in `loomd` (see [Settings](#settings)); the new value comes back to every `full` client as a `props` diff.
- `setPref` (a `call`): `{ "method": "setPref", "args": { "key": "showHidden", "value": true } }`, the older form of `setSetting` with key `prefs.<name>` (no type check).
- `chooseSort` (a `call`): `{ "method": "chooseSort", "args": { "page": "albums", "key": "title" } }`. Picks a sort option; choosing the selected one flips it, `random` reshuffles. The result is the `sorts` prop.
- `clearTrackSheet`, `clearDeletePreview` (calls, no args): reset the `trackSheet` / `deletePreview` props to `{}` in `loomd`. Send one when the sheet or dialog closes: the daemon keeps a single copy, and opening the same sheet again only reaches the frontends if the prop changed in between.
- `fetchRows`: `{ "cmd": "fetchRows", "id": "albums", "start": 200, "count": 100 }`
- `open`: `{ "cmd": "open", "raise": true, "zone": "...", "page": "...", "album": "...", "artist": "...", "search": "..." }`. Goes to every connected `ui` client as an `open` event. With none connected, `loomd` starts a frontend (the one that said hello last, else `loom-kirigami` on KDE or `loom-gtk` on GNOME, else the first installed of `loom-dms`, `loom-kirigami`, `loom-gtk`) and sends it the latest request as an `open` event right after its snapshot. A request older than 60 s is dropped.
- `quit`: `{ "cmd": "quit" }` (stops `loomd`)

## Model IDs
- Top-level: `queue`, `albums`, `artists`, `recent`, `dailyPicks`, `playlists`, `railPlaylists`
- Library browsers: `library:tracks`, `library:composers`, `library:works`, `library:history`
- Named lists: `list:<name>` (e.g. `list:tags`, `list:tagItems`, `list:genres`, `list:listenlater`, `list:folderItems`, `list:playlistTracks`)
- Streaming shelves: `shelf:<key>` (e.g. `shelf:tidal/GetNewAlbums`)

## Settings

The UI settings that `RoonController` keeps in `QSettings` (`~/.config/DuxRoon/DuxRoon.conf`) live in `loomd`. Every one is a prop (present in `snapshot` and in `props` diffs when it changes) and is changed with `call setSetting {key, value}`. `key` is the prop name. `loomd` checks the type, stores the value exactly as the Qt setter does and pushes the diff to all clients, the sender included. There is no reply: a rejected call (unknown key, wrong type, bad enum value) is logged by `loomd` and the current value is sent back as a `props` diff.

A client should not write a value into its own copy and wait: send `setSetting` and apply the `props` diff that follows. The Qt client (`RemoteSource`) does this in remote mode: it updates its copy at once, sends `setSetting`, and a diff that arrives from the daemon never makes it send anything.

| Prop / `setSetting` key | Value | Notes |
|---|---|---|
| `lyricsFromDms`, `lyricsRoonFallback` | bool | Lyrics sources (the DMS frontend's lyrics engine, Roon's own lyrics as fallback). Defaults true. |
| `playlistsInRail` | bool | Default true. |
| `railStartsExpanded` | bool | Default true. |
| `nowPlayingLyrics` | bool | Default true. |
| `nowPlayingFormat` | bool | Roon's "Show track format". Default true. |
| `showTrackNumbers`, `showPlaylistLinks`, `showTagLinks` | bool | Album page options. Default false. |
| `listenLaterOnHome` | bool | Roon's "Show Listen Later on Home". |
| `composersClassicalOnly` | bool | Composers page: classical only (default true) or all. Reruns the composers query. |
| `autoApproveExtensions` | bool | Auto-approve DuxRoon / DMS Roon extensions. Default true. |
| `composerCredits` | `"less"` \| `"default"` \| `"more"` \| `"always"` | Roon's "Show composer credits". |
| `homeStatsPeriod` | `"week"` \| `"month"` \| `"year"` \| `"alltime"` | Home "What you've been listening to". Reloads the stats. |
| `manualCoreHost` | string | Host of a Core that discovery does not find; `""` clears it. The prop shows `LOOM_CORE_HOST` / `DUXROON_CORE_HOST` when set. |
| `nowPlayingPages` | `[{type, bg, checked}]` | Roon's `nowplaying_pages_v2` list, in order. Types: `Nowplaying`, `Lyrics`, `Clean`, `Composition`, `Review`, `Bio`, `Credits`. `type` is required; `bg` may be null. Send the whole list. |
| `nameLanguages` | `[{tag, native, enabled}]` | Languages for artist names, in order. Send the whole list. |
| `editorialList` | `[{name, source, enabled}]` | Editorial sources in order; `source` is `"Wikipedia:ko"`, `"Rovi-albums:en"`, ... Send the whole list. |
| `subgenreOrder` | `{order: "albums" \| "name", ascending: bool}` | Genre page's Subgenres sort. Both fields required. |
| `folderView` | `{columns: [string], sort: int, direction: int}` | Folder table: visible columns (FolderItemOrdering names), sort column (0..13), direction (0 the column's own, 1 up, 2 down). Any subset is a patch. The prop also carries `defaultColumns` (read-only). |
| `playlistsSort`, `railPlaylistsSort` | `{key: "name" \| "tracks" \| "length" \| "modified", ascending: bool}` | My Playlists page and the rail's list. `setSetting` takes `ascending` optionally; without it the key's own direction applies (name up, the rest down). It sets, it never flips. |
| `prefs` | `{<name>: bool \| string}` | Roon's General prefs, see below. |
| `prefs.<name>` (`setSetting` only) | bool or string, per name | One entry of `prefs`. `setSetting {key: "prefs"}` with an object value takes several at once. |

`prefs` names. Bool: `showHidden`, `albumFormat`, `albumLoudness`, `albumCompilation`, `albumExplicit`, `albumTidal`, `albumInLibrary`, `allowMoreCovers`, `libraryCounts`, `onlyCompletePerformances`, `folderArt`, `showScrollToTop`, `albumPick`, `albumRating`. String: `albumDates` (`"original"` \| `"release"`), `artistSort` (`"first"` \| `"last"`), `composerSort` (`"last"` \| `"first"`), `compilationSort` (`"title"` \| `"various"`). Changing one reruns the library queries in `loomd` (not `albumCompilation`, `albumPick`, `albumRating`: they only change what a frontend draws). `albumPick` and `albumRating` are Customize album display's "Show album pick badge" and "Show album rating" (Roon's settings `show_album_pick` / `show_album_rating`, written as `"true"` or `""` by the toggles and never set before: off unless Roon's file says `"true"`); with them on, an album cell draws the pick badge when the row's `isPick` is true and `rating` half stars (the `stars_<n>` icons) when `rating` > 0.

Read-only props that belong with these:
- `webDisplayUrl`: string, Roon's web display (`http://<core>:9330/display/`), empty until the Core is known.
- `sorts`: `{page: {key, asc, seed?}}`, the selected sort of each page. Change it with `chooseSort`, not `setSetting`.
- `sortOptionsAll`: static `{page: [{key, text, button, asc, dir}]}` for every page (`albums`, `artists`, `composers`, `playlists`, `genres`, `tags`, `tracks`, `works`), in Roon's menu order. `text` is the menu row, `button` the dropdown label while selected (empty on table pages, which sort by column header), `asc` the direction the option starts in, `dir` false for Random (no direction). Use it to build sort menus.

Props that already had their own path and still do: `currentZoneId`, `autoApproveExtensions`, `manualCoreHost`, `tagsView`, `albumsView`, `folderView` through `setProp`; Core-side prefs (`corePrefs`, `listenLaterPrefs`) and the MPRIS / RAAT endpoint props through `call`s. `setProp` for `autoApproveExtensions`, `manualCoreHost` and `folderView` is equivalent to `setSetting` for the same key.


## MUSE (zone DSP)

Prop `zoneDsp` follows the selected zone by itself (reloaded when the zone or its endpoints change; `call loadZoneDsp` forces a reload). Roon's MUSE is per endpoint: a grouped zone lists several.

```
zoneDsp {
  supported, loading, endpoints:[{oid, name}], endpoint: oid,
  config: { oid, isEnabled, supportsActivePreset, activePreset:{oid,name}|null, activePresetIsModified,
            autoApply, isApplyPending, canBypass, canRestore, isBypass, supportsOpenHeadphones,
            presets:[{oid,name}], eqPresets:[{oid,name}], addTypes:[{value,label}] },
  items: [ { oid, group: "before"|"items"|"after", kind, title, enabled, canToggle, canRemove, canMoveUp, canMoveDown,
             subOid, description?, controls:[control], ...kind payload } ],
  enabled, activePreset, presets            // old flat keys, kept for the DMS plugin
}
control = { type: "switch"|"number"|"choice", oid, prop, label, help, value, min?, max?, step?, unit?, options?:[{value,label}] }
```

Editing any control: `call dspSet {oid, prop, value}`. loomd turns it into `Set<prop>(<declared type>)` on that object (`IsEnabled` uses `SetEnabled`), only for objects under the loaded config. Only items in group `items` can be moved; `canRemove` comes from the Core.

Kinds and their payload (besides `controls`): `headroom`, `src` (`rules:[{oid, input, value, options}]` -> `dspSet {oid: rule, prop: "OutputSampleRate", value: int|null}`), `crossfeed` (custom cut/feed controls appear when Preset is `custom`), `speakerSetup` (`speakers:[{oid, name, gainDb, distanceCm, delayMs, invertPhase}]`, edit with `dspSet` props `GainDb`, `DistanceCm`, `InvertPhase`), `convolution` (`filterName`, `extensions`), `radiance` (`licensed`), `audezePresets`, `audezeSpatializer`, `sonarworks` (title + switch only, like Roon), `parametricEq` (`spec {gainDb, yMinDb, yMaxDb, bands:[{type, q, gainDb, frequency, order, enabled}]}`), `peq` (`filters:[{oid, subOid, kind, title, enabled, channels:[{oid,name,channel,enabled,hidden}], ...}]`, `addFilterTypes:[{value,label}]`), `headphoneEq` (`loadStatus`, `vendorCount`, `selected {oid, author, product, vendor}`, `hasUpdate`, `customUrl`).

Parametric EQ band types: `equalize_frequency` (Peak/dip: frequency, gain, Q), `low_shelf`/`high_shelf` (frequency, gain, Q), `low_pass`/`high_pass` (frequency, `order` 1..6 = slope), `band_pass`/`band_stop` (frequency, Q). Client clamps (Roon's): frequency 20..22000 Hz, gain -24..24 dB, Q 0.01..100, pre-gain -12..12 dB.

PEQ operation kinds: `parametricEq` (`spec`), `sos` (`A1 A2 B0 B1 B2`, `dspSet` on `subOid`), `gain` (`gainDb`), `delay` (`rules:[{oid, name, hidden, delayMs}]`, `dspSet {oid: rule, prop: "DelayMs"}`), `remix` (`rules:[{oid, input, output, gainDb, invertPhase}]`, `allChannels:[{name, channel}]`), `mute`, `invertPhase` (channels only). Toggle a channel: `dspSet {oid: channel, prop: "IsEnabled"}`; hide `hidden` ones unless `ShowAllChannels`.

Commands (all `call`):
| Command | Args |
|---|---|
| `dspSelectEndpoint` | `oid` |
| `dspApply` / `dspSetAutoApply` | - / `on` |
| `dspBypass` / `dspRestore` / `dspReset` | - (Reset: confirm first, Roon's text: "This will reset MUSE for this zone back to the default settings. It cannot be undone.") |
| `dspSaveActive` / `dspRevert` | - (when `activePresetIsModified`) |
| `loadDspPreset` / `dspSavePreset` / `dspRenamePreset` / `dspDeletePreset` | `oid` / `name` / `oid, name` / `oid` (Load: confirm "This will replace the configuration for MUSE with the selected preset. It cannot be undone.") |
| `dspAddItem` | `type` (from `config.addTypes`) |
| `dspRemoveItem` / `dspMoveItem` / `setDspItemEnabled` | `oid` / `oid, dir: "up"|"down"` / `oid, on` |
| `dspSet` | `oid, prop, value` |
| `dspSetSpec` | `oid` (the parametric EQ's `subOid` or a PEQ filter's `subOid`), `spec`, `apply` (default true). Send the whole spec every time. |
| `dspEqLoadPreset` / `dspEqReset` / `dspEqSavePreset` / `dspEqRenamePreset` / `dspEqDeletePreset` | `oid, preset` / `oid` / `oid, name` / `oid, name` / `oid` |
| `dspPeqAddFilter` / `dspPeqRemoveFilter` / `dspPeqMoveFilter` | `oid` (PEQ `subOid`), `type` / `filter` / `filter, dir` |
| `dspRemixAddRule` / `dspRemixRemoveRule` | `oid` (remix `subOid`), `input {name, channel}`, `output {...}`, `gainDb` / `oid, rule` |
| `dspConvolutionUpload` / `dspConvolutionClear` | `oid` (subOid), `path` (a local file loomd reads) / `oid`. Result in prop `dspUploadResult {ok, errors:[{file,line,error,value}]}` |
| `dspHeadphoneLoad` / `dspHeadphoneBrowse` / `dspHeadphoneSetPreset` / `dspHeadphoneExport` / `dspHeadphoneSetCustomUrl` | `oid` / `oid, vendor?, query?` -> prop `dspHeadphoneDb {vendors:[{oid,name,count}] or products:[{oid,name,vendor,type,presets:[{oid,author,type,details}]}]}` / `oid, preset` / `oid, name` / `oid, url` |

## Signal path

Prop `signalPath` (the selected zone; updates live):
```
{ quality: "Inactive"|"LowQuality"|"HighQuality"|"Lossless"|"Enhanced"|"None", label, tone, clipping, clickable, tooltip,
  processingSpeed, dropoutCount, dropoutSeconds,
  endpoints:[{ id, name, available, supportsMuse, quality, label, tone, clipping, processingSpeed,
               stages:[{ uid, kind, title, subtitle, quality, label, tone, learnMore }] }] }
```
`tone` -> Roon's dot: `purple` Lossless (sparkle, edge #9D88EE), `blue` Enhanced (sparkle, edge #5D9CE1), `green` High quality (#57C6B9), `yellow` Lossy (#E6BB72), `red` clipping (#E02954), `off` grey (light #2C2C2E at 40%, dark #FFFFFF at 10%), not clickable. The dot sits left of Previous; clicking opens the popup: "Signal path: <label>", "Click on any stage of the path to Learn more", per endpoint its stages; clicking a stage shows `learnMore`.

## Roon Radio and the queue

Prop `radioInfo` `{auto, canAutoNow, running, channel, loop, paused, status, recomputing, supportsLibraryOnly, libraryOnly, supportsExplicitFilter, explicitFilter, supportsFeedback, debugId, seed}`. Idle panel (`!running`): "Roon Radio", "Automatically pick music based on your queue" (or "Paused when loop is on" when `paused`), switch Yes/No (`call radio {on}`, insensitive while `paused`). Running panel: `seed` text, "Limit Roon Radio to library" switch when `supportsLibraryOnly` (`setRadioLibraryOnly {on}`), End (`endRadio`). Radio ⋮: "Filter explicit content in Roon Radio" (`setRadioExplicitFilter {on}`), "Limit Roon Radio to library", "Copy Roon Radio Debug ID" (`debugId`).

Prop `queueInfo` `{count, currentIndex (-1 = nothing current), trackCountRemaining, lengthSecondsRemaining, lengthSeconds, clearLabel ("Clear upcoming"|"Clear all"|""), liveRadio}`. Header: "N tracks remaining (m:ss)" / "1 track remaining (m:ss)" / "Nothing queued"; `clearLabel` link -> `call clearQueueAuto` (click and long-press). Queue rows have `kind`: `now`, `upcoming`, `played`, `skipped` (consecutive `skipped` rows show as one "N skipped items" group, Expand/Collapse), and `thumbsUp`. Selection bar: `queueMoveTo {ids, to: "next"|"end"}`, `radioThumb {id, up}`.

## Extensions

`extensions[]` rows carry `userDisabled`. Button per Roon: `needsAuthorization` -> Enable (`authorizeExtension`); else `needsPairing` -> Pair (`pairExtension`); else (not Loom itself) Disable (`deauthorizeExtension`). Disable is remembered per extension id (QSettings `extensions/userDisabled`) so auto-approve never turns it back on; Enable forgets it. Show `status` (red when `statusIsError`).

## Storage

Prop `storage {locations:[{oid, id, name, type: "WatchedFolder"|"DefaultMusicFolder"|"CIFSShare", path, isOnline, isEnabled, offlineReason, isScanning, scannedFileCount, musicFileCount, lastScanMs, realTime, canRemove, canEnableDisable, canRescan, canEditLocation, canEditOptions, config{ignorePatterns, ignoreItunes, ignorePlaylists, rescanDelay, schedule}}], defaultIgnorePatterns}`. Row menu entries only when the matching `can*` is true: Force rescan (`storageRescan {oid}`), Disable/Enable (`storageDisable|storageEnable {oid}`), Edit (`storageEdit {oid, entry?, ignorePatterns?, ignoreItunes?, ignorePlaylists?, rescanDelay?, schedule?}`), Remove (`storageRemove {oid}`, confirm first).

Add folder: `storageDrives` -> prop `storageBrowse {drives:[{oid, title, subtitle, type, error, root, default}]}`; `storageEntries {drive, entry}` -> `storageBrowse {drive, entry, path, isRoot, entries:[{oid, name, path, restricted, readOnly}]}` (folders on the Core machine); `storageNewFolder {drive, entry, name}`; then `storageAdd {entry, ignorePatterns, ignoreItunes, ignorePlaylists, rescanDelay, schedule}`; `storageCloseBrowse` when the dialog closes. Network share: `storageAddShare {path, username, password, workgroup}`, `storageRemoveShare {drive}`. `rescanDelay` is in hours (Roon's "Automatic rescan interval"); `schedule` = "Only rescan during scheduled background work".

## Delete

`call previewDelete {kind, oid}` (album menus may pass a grid album) -> prop `deletePreview {open, kind, oid, title, items:[{index, action, selectable, selected, title, album, reason}], counts{local, tidal, qobuz, kkbox, blocked}, count, summary}`. `summary` holds Roon's lines ("N files will be deleted from your hard drive", "N tracks will be removed from your TIDAL Favorites", ... or "No items selected. View items to view unselected items."). "View items": tick rows, `call setDeleteSelection {indexes}`. "Permanently delete" -> second dialog "Are you sure you want to delete these tracks?" with the "This action cannot be undone." checkbox (unticked: "Please confirm that you understand this action.") -> `call confirmDelete`. Result prop `deleteResult {ok, failed:[{title, status, reason}]}`; when `failed` is not empty show "Some tracks were not deleted" with the rows. Closing any step: `call clearDeletePreview` (loomd then drops the pending list). Several items: `previewDelete {kind, oids}` (loomd2; Roon's AlbumIds / TrackIds in one PreviewDelete, see "Selection bar").

## Library edits

Everything here is a `call` that goes out as one `Library::Edit` / `ReScan` / `SetProfileRating` / ... on the Core; the result is the usual object updates (album page, lists, history) and, on failure, a `message`. Items are named by the object id (`oid`) their rows carry; albums and tracks may be the Lite object or the full one. Roon's texts are the ones its editors use (product name left out).

**Hide / unhide** (`libHide {kind: "album"|"track", oids:[...], hide: bool}`, default hide). Albums go ten to a call, tracks a hundred (the client's batches). Read side: the album prop carries `hidden` (true for user-hidden and for auto-flagged duplicates, like Roon's `IsHidden`), `isDuplicate`, `isPick`, `rating` (editorial) and `profileRating` (this profile's, half stars 0..10, -1 for none); album page track rows carry `hidden` and `isPick`. Menu texts: albums "Hide albums" / "Hide album" - "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings."; "Unhide albums" / "Unhide album" - "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings."; tracks "Hide tracks" / "Hide track" - "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings."; "Unhide tracks" / "Unhide track" - "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings." Section title "Visibility in Roon". The Unhide entry belongs where `hidden` is true. Setting "Show hidden tracks and albums" is `prefs.showHidden`.

**Rescan, re-identify, re-analyze** (`libReScan`, `libReIdentify`, `libReAnalyze` `{kind, oids}`). The Core expands albums to their tracks; streaming-only items are skipped without an error. Section "Your file". Texts, tracks: "Rescan tracks" / "Rescan track" - "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."; "Re-identify tracks" / "Re-identify track" - "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously."; "Re-analyze tracks" / "Re-analyze track" - "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." Albums: "Rescan albums" / "Rescan album" - "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."; "Re-identify albums" / "Re-identify album" (like the track text, for albums); "Re-analyze albums" / "Re-analyze album" - "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis."

**Rating and pick.** `albumRating {oid, stars}`: `stars` is half stars 1..10 (more is clamped); `stars: 0` or `clear: true` removes this profile's rating. Roon's UI names: `edit_stars_0..10`, "Rating", settings "Show album rating" / "Show album pick badge". `albumPick {oid, on}`: `on` true/false sets the pick, `on: null` goes back to what Roon's metadata says; texts "Pick" (editors), "Picks" (Focus).

Album rows that loomd builds from an Album or AlbumLite object (the `albums` model and the other paged album browsers, album lists, tag items, shelves, Home, Search and Discover sections, artist and genre pages) carry `rating` (this profile's rating, `AlbumLite.ProfileRating`: half stars 0..10, -1 for none; what the album cell's stars show) and `isPick` (`AlbumLite.IsPick`). Mind the names: on a row `rating` is the profile's rating, while the `album` prop keeps `rating` for the editorial one and `profileRating` for the profile's. Rows of the paged browsers (`albums`, `library:*`, genre albums, ...) are mapped again when the Core updates their object (the Core recomputes the album after `SetProfileRating`, Library.NotifyRatingDataChanged, and pushes it; Roon's client shows its own value only until the call returns), at the end of that batch, so a frontend gets a `modelRows` for that one row without a new query; other lists follow on their next load.

**Album versions.** The album prop's `versions` rows (library ones have `library: true`, those already grouped with this album `grouped: true`, `current` marks the open album) already existed. `versionsMakePrimary {oid, set?}`: `oid` becomes the primary of `set` (default: the rows of the open album's `versions` with `grouped: true`, its version group; ungrouped library versions are never pulled in), the others point at it. `versionsRemove {oid}` takes one album out of its group. `versionsGroup {oids}` (two or more selected albums): the Core's version set is asked first, its first album becomes primary. Failure text "Warning: Grouping duplicate albums failed.". Texts: "Group alternate versions" - "Groups multiple versions of the same album so they appear as a single cover in Roon. You can still access every version of the album by clicking Other versions of this album"; tab "Other versions", row menu "Make primary" / "Remove from group", marker "Primary version", "Currently viewing", "Mixed track formats", "Group all", "No other versions".

**History.** Rows of the `library:history` model carry `playOid` (the HistoryPlay). `historyDelete {plays:[playOid...]}` and `historyMove {plays:[...], profile: <profiles[].oid>}` (the profile the plays go to) change the list; it reloads by itself. Only the selection overloads are used, never the "delete a whole profile" ones. Roon's texts: "History editor"; "Editing 1 play" / "Editing N plays"; "Move plays to another profile." button "Move plays"; "Remove plays from your history." button "Delete plays"; confirm "Delete history" - "Are you sure you want to remove 1 item from your play history?" / "N items from your play history?"; "Move 1 play" / "Move N plays"; result "Moved 1 play" / "Moved N plays".

**Listen Later bulk.** On the open `list:listenlater`: `listenLaterMarkAllUnplayed` (played items go back to waiting), `listenLaterClearPlayed` (played items are removed), `listenLaterSetState {items:[listenLaterOid...], state: "played"|"unplayed"|"none"}` (the rows' `listenLaterOid`; Roon's UI has no per-item "mark played", the Core accepts it). The list reloads. Texts: "Mark all as unplayed", "Clear all played", "Back to my list", "Jump to played items", "N played item(s)".

**Metadata editors.** `call editLoad {kind: "album"|"track", oid}` fills prop `editInfo`, `call editClear` empties it (send when the editor closes), `call editSave {kind, oid, fields}` saves and reloads it.
```
editInfo { kind, oid, loading, failed?, albumId|trackId, header:{title, performedBy},
           title, version?, originalReleaseDate?, releaseDate?, genres?   (albums)
           performanceStartDate?, performanceEndDate?                       (tracks)
           hidden, pick, rating? }
unit = { value, file, meta, edit, preference: "edit"|"meta"|"file", hasFile, hasMeta, hasEdit }   (dates as "YYYY[-MM[-DD]]")
genres = { values, file, meta, adds, removes, hasFile, hasMeta, hasEdit }
editSave fields: title {pref, value}, version {pref, value}, originalReleaseDate / releaseDate / performanceStartDate / performanceEndDate {pref, value: "1999-12-31"},
                 genres {values:[...]}, hidden: bool, pick {pref, value: bool}
```
`pref` is the layer the field should come from: `"edit"` sets `value` (an empty optional value clears it), `"meta"` / `"file"` go back to Roon's metadata or the file's tag ("Prefer file data"). Only fields present in `fields` are written. Genres are the set the editor ends with; the daemon works out what to add and remove. Not covered: artists, credits, discs, images, labels, type, rating, merge. Texts: "Track editor", "Album editor", "Media number", "Pick", "Prefer file?", "Prefer file data", "Metadata preference" / "Preferences" - "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here.", "Revert edits" - "Are you sure you want to revert this metadata back to its original state? ...", "Localized genre names", "Search for genre".

## Core settings

Frontends send `call coreLoad` when Settings opens; the props below then follow the Core by themselves. None of them carries a token, and there is no logout, account deletion or restore.

Prop `serverSettings`:
```
{ server:{name, nameDefault, deviceClass, deviceType, hardwareVendor, hardwareModel, platform, roonOsVersion, firmwareVersion, coreName},
  account:{status: "LoggedIn"|"NoAccountConfigured"|..., machineStatus, email, firstName, lastName, country},   // read-only, "Signed in as", "Account"
  setup:{name, squeezebox:{supported, enabled, default, activity}, remotes:{supported, enabled, default},
         update:{supported, mode: "AutoCompatible"|"AutoAlways"|"AskAlways", default}, songcast:{supported, subnet, subnets}, hqplayer:{supported}},
  arc:{supported, ready, status: "Ready"|"AutomaticConfigFailed"|"ManualPortInUse"|"MultipleNatDetected"|"NotReady"|"NoInternet", portMode, port (null: automatic, 0: off),
       localIp, mac, externalIp, externalIpv6, routerExternalIp, reason, tailscale: "Unknown"|"Ok"|"NeedsLogin"|"Down"|"Unhealthy", tailscaleText, upnp, natPmp, pcp} }
```
Server card: title " Server", "Signed in as", "Account", "Disconnect" (client-side: back to the Core chooser). Setup tab: `coreSetMachineName {name}` (" Server name"), `coreSetEnableSqueezebox {on}` ("Enable Squeezebox support"), `coreSetEnableServer {on}` ("Accept connections from remotes"; turning it off can cut a remote like loomd off: confirm first), `coreSetUpdateMode {mode}`, `coreSetSongcastSubnet {subnet}` ("Subnet for Linn streaming"), `coreAddHqPlayer {host}` ("Add HQPlayer" - "Type the IP address of the device running HQPlayer below. ...", success "HQPlayer added!", failure "Failed to add HQPlayer"). Roon ARC tab (read-only): "Download Roon ARC to connect Roon from outside your home.", status "Ready" / "Not ready", "Roon ARC can securely access your Roon Server" / "will not be able to access your Roon Server", "Tailscale remote access" with `tailscaleText`, "Listening port" - "Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server.", "Roon Server information": "Hostname", "MAC Address", "IPv6 Address", "IPv4 Address". Which status picks which sentence is Roon's script logic, not in the data: show `status`, `reason` and `tailscaleText`.

Prop `backups`: `{schedules:[{oid, secondsAfterMidnightLocal, secondsAfterMidnightUtc, secondsBetweenBackups, backupsKept, location:{oid, path, name}, status}], immediate: status, restore:{state, result, percent}, items:[{machineName, machineId, backupName, dateMs, description}], itemsFor}` with `status = {state, percent, lastSuccessMs, lastAutoSuccessMs, lastFailedMs, lastFailedError, retentionStalled}`. `call backupsFind {location: schedules[].location.oid}` fills `items` ("Backup manager", "Backups found", "No backups found."). `call backupNowAutomatic {oid: schedules[].oid}` ("Force backup now" on a schedule) and `call backupNowManual {entry}` ("Manual backup" > "Start"; `entry` is a folder from the `storageDrives` / `storageEntries` picker; confirm with "Confirm backup" - "Are you sure you want to start a backup? ... Any music playing will also stop.") start a backup; progress and errors arrive in the status objects. Texts: "Scheduled backups", "You do not have any scheduled backups configured.", "Manual backup" - "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts.", "Last successful backup at ...", "Backup failed at", "Backup canceled at". Adding, editing or removing schedules and restoring are not offered.

Prop `libraryMaintenance`: `{counts:{available, total, deleted, unconfigured, disabled}, skipped:[{storage, path, reason, size, createdMs, modifiedMs}], analysis:{supported, speed: "Off"|"Normal"|"Fast"|"Scheduled", speedDefault, onDemandSupported, onDemand, onDemandDefault, parallelSupported, parallel, parallelDefault, parallelMax, scheduleStart, scheduleEnd, scheduleDisabled}, import:{<LibrarySettingsInfo members>}}`. `call maintenanceLoad` (counts), `call libraryCleanUp {deleted?, unconfigured?, disabled?}` (none given = all three; button "Clean up library"; counts reload), `call skippedFilesLoad` ("Skipped files" - "See a list of files that Roon skipped while importing."; columns "Storage location", "Path to file"), `call importSettingsLoad`, `call importSettingsSet {changes:{UseLocalGenres: true, ...}}` (only the changed members of the Core's LibrarySettingsInfo; "Import settings" - "Settings relating to how your music files are imported into Roon."), `call analysisSet {speed?, onDemand?, parallel?, scheduleStart?, scheduleEnd?, scheduleDisabled?}` (speed as the names above; "Fast (N cores)" is `speed: "Fast"` + `parallel: N`). Texts: "Library maintenance", "Clean up 1 deleted file" / "Clean up N deleted files" - "These files have been deleted via Roon, from the filesystem, or removed from a streaming service.", "Clean up 1 file that is not Associated with a storage location" / "N files ..." - "These files are unavailable because the storage location that they were Associated with no longer exists.", "Clean up N files that are Associated with disabled Storage locations" - "These files are unavailable because the storage location or account that they were associated is disabled.", "Clean up stale data in your library database.", "Background audio analysis speed" - "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays.", "On-demand audio analysis speed" - "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand.", "Unscheduled" - "Analysis can happen at any time, including during playback.", "Background Work" - "Schedule library metadata updates and system maintenance".

Prop `serviceLogins` (read-only): `[{id: "tidal"|"qobuz"|"kkbox"|"nugs"|"lastfm"|"listenbrainz", name, status: "NotSupported"|"Disabled"|"NoAccountConfigured"|"AttemptingLogin"|"LoginSucceeded"|"LoginFailed"|"InvalidSubscription"|"Suspended"|"AttemptExpired", statusText, signedIn, username, streamingCapable?, validSubscription?}]`. `statusText` is Roon's row text: "Signed in", "Not configured", "Attempting login", "Failed to login", "Account suspended", "Account expired", "Premium account required or account is banned"; empty for the others. Last.fm / ListenBrainz are the selected profile's. Header "Connected to your server". There are no login or logout commands. The `services` prop (streaming shelves) now also lists KKBOX and nugs when signed in (nugs: and able to stream).

## Zone settings

Prop `zoneSetup` follows the selected zone: `{zone:{oid, name, iconKey}, endpoints:[{oid, name, available, deviceOid, deviceType, product, bridgeProduct, productState, supportsAutoSleep, autoSleepEnabled, supportsStandby, isStandby, supportsVolumeLimits, volumeHardLimitMin, volumeHardLimitMax, volumeSoftLimit, minVolume, maxVolume}], setup:{active, kind, endpoint, error, loaded, hasUnsavedChanges, autoStandby:{supported, values:[seconds], seconds (null: Never)}, volumeLimits:{supported, hardMin, hardMax, soft}, device:{supportsProduct, product, supportsBridgedProduct, bridgedProduct, supportsIsPrivate, isPrivate}}, products:[{oid, name, model, vendor, roonReady, roonTested}]}`.
- `call zoneIcon {key}`: zone icon ("default", "bed2", "dog", ...; dialogs "Zone icons", "Default icon", "Edit zone icon", "Zone options").
- Auto standby, volume limits and Device Setup go through a setup transaction: `call zoneSetupBegin {endpoint: endpoints[].oid, kind: "autoStandby"|"volumeLimits"|"device"}` opens it (the first two avoid disrupting playback), the controls change it (`zoneSetupAutoStandby {seconds}` with `null` for "Never", `zoneSetupVolumeLimits {hardMin, hardMax, soft}` each a number or `null`), then `zoneSetupSave` (Roon's Save) or `zoneSetupCancel`. A transaction left open is cancelled when another zone is picked. Texts: "Auto standby" - "Roon will automatically set your device to standby if you haven't played anything recently." button "Set auto standby", value "Never"; "Volume limits" - "Set volume limits for safe and comfortable listening." (link "Learn more."), "Comfort limit" - "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit.", "Safety limits" - "Set limits for minimum and maximum volume that reflect the usable volume range for this device.", "Device limits" - "These are the minimum and maximum Volume limits as reported by your device."; volume popup "Volume limits ensure your music doesn't get too loud." button "Set limits now"; "DEVICE INFO", "Device Setup", "Audio devices in group", "Crossfade time".
- Identify this device is choosing the product: with a `device` transaction open, `call zoneSetupProducts {filter}` fills `products`, `call zoneSetupIdentify {product}` sets it, then Save. Texts: "Identify this device", "Unidentified device", "Bridge device", "Not your device?".
- `call pauseAllZones` pauses every zone that can pause (zone picker footer "Pause all"). `call muteAll {on}` mutes / unmutes every endpoint of the selected zone (volume popup "Mute all" / "UnMute all", exactly that casing). Neither is a Core call; the daemon loops like the client.

## Search autocomplete

`call searchSuggest {terms}` (send after your own debounce) fills prop `searchSuggest`; `call searchSuggestClear` empties it. `{terms, state: "Complete"|"Timeout"|"Error"|"Cancelled", notice, loading, rows:[{suggestKind: "text"|"artist"|"album"|"track"|"work"|"tag"|"playlist"|"genre", kind, title, subtitle, image, key, oid, local, score}]}`: rows arrive ranked; `text` rows are query suggestions; the others are the usual row maps of their kind. Enter or "See all results" is the existing `search`. `notice`: Timeout "Can't connect to Roon Search. Library results only.", Error "Can't connect to Roon Search.". Other texts: "See all results", "No results found", "Recents" (`recentSearches`).

## Waveform

Prop `waveform` `{available, points:[0..255]}`: the playing track's 2000 display points of the selected zone, empty and `available: false` until the Core has analysed the file (library tracks only, as far as is known). It is replaced when the track changes; the seek bar draws one bar per point (amplitude = mean of two neighbours, bar height at least a minimum), the part left of the progress in the progress colour. Setting texts: "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working."

## Artist extras

`call openArtist` now also loads prop `artistExtras` (or send `call artistExtrasLoad {key}`): `{key, essentials:{supported, loading, failed, expiresMs, items:[{image, track, album, year, clipUrl, clipLengthMs, sharer:{name, avatar}, collection, roonTrackId, dropId, dropTrackId}], forYou:{count, headline, clumpLabel, tracks:[{title, album, image, year, roonTrackId}]}}, concerts:{loading, failed, featured:[...], all:[...]}}` with concerts `{id, name, artists, type, url, date, endDate, venue, location, distance, canceled}`. `clipUrl` is a plain https audio clip (m4a): the client plays it itself, not through a zone; refetch after `expiresMs`; `failed` means keep the old strip. `call essentialsHide {hidden}` hides / shows Essentials for the open artist ("Hide Essentials for this artist" / "Show Essentials for this artist"). Texts: "Discover the Essentials", "Essentials to explore", "Unmute your device to play Essentials", settings "Show Essentials on artist pages" - "Shows a strip on artist pages, with quick access to the artist's Essentials.", "Upcoming Concerts", "No upcoming concerts". Whether the strip shows (setting, `supported`, non-empty) is the frontend's call.

## Roon Radio feedback

`call radioFeedback {id: <queue row id>, key}` and `call radioThumbDown {id}` (like `radioThumb`; only when `radioInfo.supportsFeedback`). Keys and labels: `dislike` "I don't like this track", `not_right_now` "I don't want to hear this right now", then under "This doesn't fit": `bad_for_seed` "Not related", `bad_for_radio` "Bad for radio", `holiday` "Holiday music". The daemon answers with the message "Got it! your feedback helps improve Roon".

## Live Radio

New `loadList` names (rows are station rows like `myliveradio`): `localradio {radius, languages:[...], ordering?}` (Local stations: `radius` 25, 50, 100, 250 or 500 in the unit of the user's choice, the Core takes the number; `ordering: "popular"` is Popular stations without a radius) and `recentradio` (Recently played). `call liveRadioLanguages {radius?, ordering?}` fills `liveRadio.languages`. Station editor: `call liveRadioStationEdit {key}` (a station row's `key`) fills `liveRadio.stationEdit {key, name, description, website, location, frequency, band, languages, urls}`, `call liveRadioStationSave {key, name?, description?, website?, urls?}` writes it back (urls must be http or https: "Please enter a valid HTTP or HTTPS URL"), `call liveRadioStationClose`. Texts: "Local stations", "Local stations radius", "25 mile radius" ... "500 mile radius", "25 kilometer radius" ..., "Languages", "By popularity", "By frequency", "Recently played", "Popular stations", "Edit station", "Image", "Add image".

## Streaming shelves: TIDAL, Qobuz, KKBOX, nugs

`shelf {service, method, key}` loads `<Service>::<method>(int offset, int count, ...)` into model `shelf:<key>` (keys are the frontend's; by convention `<service>/<method>`, e.g. `shelf:tidal/GetNewAlbums`). `more: true` loads the next 50. The method names are the Core's; the full table with each method's row type is `allShelfSpecs()` in `intern/GapCalls.h`.

TIDAL, in the order of Roon's TIDAL page (desktoptidal.broo): WHAT'S NEW "Mixes for you" `GetDailyMixes`, "Recommended new tracks" `GetNewTracks`, "Suggested new albums" `GetNewAlbums`, "Popular playlists on TIDAL" `GetPopularPlaylists`, "Your listening history" `GetHistoryMixes`, "Just updated" `GetRecentlyUpdatedPlaylists`; EXPLORE genres (`GetGenres`, then `kind: "genre"` with `name` + `path` for `GetGenreAlbums` / `GetGenrePlaylists` / `GetGenreTracks`), "HiRes: Headphone Classics" `GetHiResHeadphoneClassicsPlaylists`, "Staff Picks: Albums / Playlists / Tracks" `GetRecommendedAlbums` / `GetRecommendedPlaylists` / `GetRecommendedTracks`, moods (`GetMoods`, then `kind: "mood"` for `GetMoodPlaylists`), "Top albums" `GetTopAlbums`, "Top tracks" `GetTopTracks`, "TIDAL rising" `GetRisingAlbums`, "Rising tracks" `GetRisingTracks`; PLAYLISTS "New playlists" `GetNewPlaylists`, "Staff picks" `GetRecommendedPlaylists`, "Popular playlists on TIDAL" `GetPopularPlaylists`, "Essentials to explore" `GetEssentialPlaylists`; MY TIDAL COLLECTION (this is what Roon's help calls TIDAL "Collections": there is no other collection call in the API) "Favorite Artists" `GetFavoriteArtists` (artist rows), "Favorite Albums" `GetFavoriteAlbums`, "Favorite Tracks" `GetFavoriteTracks`, with Roon's empty texts "You don't have any favorited albums" and the load error "Failed to load aritists" (sic). Also in the table: `GetExclusivePlaylists`, `GetMastersPlaylists`, `GetMastersAlbums`, `GetForgottenFavoritePlaylists`.

Services are listed in `services` only while signed in. Qobuz album and playlist shelves take a genre filter: pass `path` = comma separated Qobuz genre ids (none = "All genres"; it is part of the shelf key). The ids come from the shelf `qobuz`/`GetGenres` (`parent` = a genre id for its children, none for the top level; rows `{key: <genre id>, title}`). nugs artist shelves show the performer of each `NugsArtist`. Not wired: nugs artist / year / venue / song pages and `GetPlaylistTrackLites`.

## Small additions (round 2b)

- `playpause`, `next`, `previous`, `stop` take an optional `zone` (a zone id): the zone picker's per-zone play/pause. Without it they act on the selected zone.
- Work cards and person rows (artist sections, Home recent artists, similar artists, members, top performers/conductors) carry `oid`, so item menus work on them.
- The item menu map (`trackMenu`) carries `hidden` for tracks and albums (Hide vs Unhide).
- The artist prop carries `favorite`, `listenLater`, `banned` from the start and follows updates.

## Browser views (Tracks, Artists, Composers, Compositions, History, Genres)

The text filter, the heart and the Focus panel of My Albums (`albumsView`, `watchFocus`, `focusColumns`) now exist for the other library browsers too. Everything is additive; the album calls and props are unchanged.

**View state.** Prop `browserViews[page] = {filter, favorites, focus:[{column, id, text, exclude, min, max}], modes:{column: "all"|"any"}, columns:{...}}`, `page` one of `tracks`, `artists`, `composers`, `works` (the Compositions page), `history`, `genres`. `call browserView {page, view}` (or `setBrowserView(page, view)`) stores the view and reruns that page's query; the prop comes back to every client. Members a page doesn't use are ignored: `history` and `genres` only read `filter`. The sort stays `sorts[page]` (`chooseSort`); every restart (sort, Show hidden, languages, profile, reconnect) rebuilds the query from the same view, so a sort click never drops the filter.
- `filter`: `TextFilter` of `PerformerQueryCriteria` (Artists, Composers: PerformerFocus.ToQueryCriteria) and `HistoryQueryCriteria` (HistoryFocus). Tracks and Compositions send `TextFilter` too, but the official client never sets it: Roon's tables search per column. Those are `columns`: tracks `{title, album, albumArtist, artist, composer, path}` (`TrackTitleTextFilter`, `AlbumTitleTextFilter`, `AlbumPerformedByTextFilter`, `TrackMainPerformerTextFilter`, `TrackComposerTextFilter`, `PathTextFilter`), works `{title, composer, period, form, instrumentation}` (`Work*TextFilter`). Genres has no query: Roon filters the list client-side (`GenreBrowser._TransformList`, every word in the localized name), so loomd filters `list:genres` the same way and reloads it when the view changes. Genres has no heart and no Focus in Roon (`GenreFocus` has only the text filter, `RequireInUse`, `LimitToParent`, `MaximumLevel`; there is no `GetGenreQueryInfo`): not offered.
- `favorites`: `RequireIsFavorite` (Tracks, Artists, Composers, Compositions; the heart filter). History has none.
- `focus` / `modes`: the Focus values. Ids and the filter row shape are the Albums panel's.
  - The column sets follow Roon's panels: see "Library browsers (parity batch 4)" below (Tracks without Most played, Rating and Labels, with Picks / Lyrics under Other and Available in the inspector; Artists: Countries, Genres, Performer type, Storage locations, Inspector, Tags; Composers: Periods, Countries, Birth places, Death places, Genres, Storage locations, Inspector, Tags; Compositions: Periods, Instrumentations, Forms, Composers, Storage locations, Inspector, Tags). Album-only columns (album type, cover sizes, track and disc counts, compilation, bootleg) are not sent for Tracks: `TrackQueryCriteria` has no such members. The criteria still take every column PerformerFocus / WorkFocus know (a composition date filter from before keeps working). Match all / any on genres, countries, periods, birth and death places (Artists / Composers) and on composers, periods, forms, instrumentations (Compositions).
  - Not built: year alive / year active ranges and the Tracks-only play count and loudness ranges. The lossy bit-rate limits are the `bitrate` filter.
- **Panel.** `watchFocusFor(page, on)` (`call watchFocus {page, on}`; no `page` = albums) opens the panel of one page; prop `focusPage` says which page `focusColumns` / `focusMore` belong to (one panel at a time; the old page's info is disposed with its own type). `loadFocusMore(column, filter)` asks the open page's info (`GetPerformers`, `GetGenres`, `GetCountries`, `GetPerformerTags` / `GetComposerTags`, `GetComposers`, `GetForms`, `GetInstrumentations`, ... on `TrackQueryInfo` / `PerformerQueryInfo` / `WorkQueryInfo`). `createSmartPlaylist(name, "tracks")` makes a track smart playlist from the Tracks view (`PlaylistParameters.TrackCriteria`). Empty-state texts (Roon): "Try turning off favorites", "Try removing some focus criteria", "Try turning off favorites, or remove some focus criteria".
- Rows of `library:tracks` carry extra table columns (Roon's gear menu): `composer` + `composers:[{key, oid, name}]` (Performance.Work.Composers, then Composer credits: `track_browser_track_composers`), `dateAdded` + `dateAddedMs` (`ImportDate`), `dynamicRange` + `dynamicRangeValue` (`LoudnessRange`), `plays` (`PlayInfoAggregated`, or `PlayInfo` while Show hidden is on, this profile's count), `lastPlayed` + `lastPlayedMs`, `path` (`PathName`). New sort keys for `sorts.tracks`: `artist`, `composer`, `added`, `dynamic_range`, `plays`, `last_played`, `path` (`TrackOrdering` `TrackMainPerformer`, `TrackComposer`, `ImportDate`, `LoudnessRange`, `PlayCount`, `LastPlayed`, `Path`). Texts: "Sorted by composer", "Sorted by artist", "Sorted by date added", "Sorted by dynamic range", "Sorted by play count", "Sorted by last played", "Sorted by path".

**Play everything in view.** `playBrowserView(page, how)` (`call playBrowserView {page, how}`), `how` = `now` | `shuffle` | `next` | `queue` | `radio`, page `tracks`, `artists`, `composers`, `works`: `Transport::PlayTrackQuery` / `PlayPerformerQuery` / `PlayComposerQuery` / `PlayWorkQuery(Zone, Sooid, PlayParameters, <criteria>)` with the view's criteria (the client's `method_play_browser`). `radio` ("Start radio") is `PlaySwim` with the view as `SwimParameters.<Kind>Criteria`; the Core converts those members into a swim seed (`Roon.Broker.Music/Module.cs`), but no client call site fills them, so this one is inferred. History has no play call: `method_play_browser` has no history branch and `Transport` has no `PlayHistoryQuery`; the call answers with a message. Roon's texts: "Play now", "Shuffle", "Add next", "Queue", "Start radio".

## Displays

Rows of prop `displays` gain `active` (the display shows a zone), `automatic` (the selected zone is one of the display's `AutomaticZones`), `supportsEnabled`, `supportsLyrics`, `lyrics` and `typeRaw`. `ZoneDisplay::Type` is a string; the Core's displays set it to `"cast"` (CastDevice), `"rock"` (RoonOS's own display, RockDisplayDevice) or `"roonapi"` (the web display and other Roon API display consumers, TizenDisplayRaatAudioDevice). `type` is the name Roon's Settings > Displays shows for it (settings.broo:2608-2610): "Chromecast", "RoonOS", and "Web display" for anything else. `typeRaw` is the Core's string. (The zone's Displays dialog itself shows no type, only the product picture and the name, "Unnamed" without one.) Roon's dialog has a toggle and a dropdown: `setDisplayMode(oid, mode)` with `now` (Display now: `ZoneDisplay::Activate(zone)`), `stop` (Stop display: `Deactivate`), `start` (Start on playback: `AddAutomaticZone(zone)`), `manual` (Don't start on playback: `RemoveAutomaticZone(zone)`), always for the selected zone. `renameDisplay(oid, name)` is `SetName`; `setDisplayEnabled(oid, enabled)` and `setDisplayLyrics(oid, enabled)` are `SetIsEnabled` / `SetEnableLyrics`. The rows republish when the Core answers. Texts: "Displays", "Display on", "No available displays", "Stop display", "Display now", "Start on playback", "Don't start on playback", "Rename display", "Display name".

## Queue tags and export

The queue's own ⋮ (`itemMenu("queueAll")`) with `scope` `previous` | `upcoming` | `all`:
- **Add to tag.** `loadTagsForQueue(scope)` (`call loadTagsFor {kind: "queueAll", scope}`) loads the tag list checked against the tracks of those queue items; each row has `checked` (every track has the tag) and `partial` (some do). `tagTarget(tagOid, on)` then adds or removes the tag on all of them (`EditTag`, `AddTracks` / `RemoveTracks` with the Track objects). An empty scope answers "Nothing to tag.".
- **Export.** `exportQueue(scope)` (`call queueExport {scope}`) fills prop `exportInfo {scope, loading, failed, count, tracks:[{trackId, oid, title, artist, album, albumArtist, trackNumber, mediaNumber, format, remote, filePath, httpPath, outputPath, tags:[{key, value}]}], manifestCsv}`; `clearExportInfo()` empties it. Roon's Export is not a CSV: the client asks the Core for `Library::GetTrackExportInfoForTracks`, then copies each audio file into a folder the user picks (a local Core: `FilePath`, a remote one: HTTP GET of `HttpPath`), re-tags it with `FileTags` and names it `<album artist>/<album>[ (<version>)]/<[disc-]NN title>.<ext>` (`ExportTrack._ComputeOutputPath`, `ExportUtils.CleanPathComponent`; `.mqa` is added for MQA files). loomd does the Core call and the naming (`outputPath`, without the "make the folder name unique" step, which needs the destination) and nothing else: copying, re-tagging and the Exports list are the frontend's. `manifestCsv` is a plain list (`Output path,Source file,Download path,Format`) of the same rows, for a frontend that wants to show or save the list. The `FileTags` decoding (a list of string pairs) and the tag names it uses for the file name are inferred. Texts: "Export", "Export completed", "Export failed to complete", "Select destination folder for export", "Clean up duplicates", "Exporting", "View exports", "To get a detailed view of your completed, failed, or in-progress exports, check the exports list.".

## Alerts

Prop `alerts {items:[{id, kind, severity: "info"|"warning"|"error"|"progress", title, text, detail?, progress?:{done, total}, complete, action?:{label, target | url}}], toasts:[{id, type, sender, name, textKey, parameters, text, atMs}], count, total}` (toasts as Roon shows them: an alert for another zone than the selected one is left out, a repeat of a shown one (same sender, text, type, `ip_address` and `access`) is dropped, the same alert id replaces its entry): the warning triangle's list; `count` is the rows that need attention (severity `warning` or `error`: bind the triangle to it), `total` every row, including finished and in-progress work ("Adding music to library: Complete" stays listed). Roon has no list call: its script (`topbar.background_work` -> `dialog_bgwork`, plus `topbar_nag_alert`) builds it from the Core's `Broker.BackgroundWork` status objects, the automatic backups' status and `Account.Nag`; loomd does the same and republishes on any of their updates. `kind` is `import`, `rescan`, `reidentify`, `metadataUpdate`, `analysis`, `images`, `improver`, `sync`, `bgworkStale`, `backup`, `storage` or `nag`; `action.target` is a settings page (`settings/backups`, `settings/library`, `settings/storage`). Roon's texts: "Adding music to library:" - "Of N tracks, X added, Y identified" / "Complete" (with "Adding music to your library involves locating your music files and organizing them into albums. ..."), "Rescanning files:" - "Your files and folders are being re-scanned to extract metadata and locate artwork.", "Metadata improver:" - "... is having trouble verifying your connection with our servers, so metadata improvement has been paused. ...", "Automatic backups:" - "Scheduled backup failed" with "An automatic backup task you've previously scheduled was attempted, but failed to complete successfully. View your Automatic backups to Learn more." and "View automatic backups", "Time for background work:" - "Scheduled metadata updates haven't run in 7+ days." with "View Details", "Matching tracks to your TIDAL playlists:" - "Syncing", "It looks like one of your Storage locations could be offline. Go to Storage settings and make sure everything is connected." with "Storage settings". `snoozeBackgroundAlert()` is Roon's "Remind Me Later" (`BackgroundWork::SnoozeAlert()`). `toasts` are the `Broker::AlertIssued` events, the last 20. `text` is what Roon's alert window (`win_alert`) shows for `textKey` + `parameters`, the client's own table (alerts.broo:321-366), e.g. `skipped_unavailable_tracks` {count: "2"} -> "2 tracks skipped due to unavailability.", `playback_error_endpoint_lost` -> "Roon lost control of the Audio device.", `swim_offline_network_error` -> "Network error: Limiting Roon Radio to library". The AirPlay ones name the zone (`zone_name`) and the AirPlay device with the alert's `ip_address` (Settings' AirPlay devices, a disabled one first): "Kitchen needs to be paired again.", "<zone> only accepts AirPlay from some senders. ..." (`access: "restricted"`), "<zone> cannot play from Roon. It refused both AirPlay 2 and AirPlay 1.", "<zone> did not allow Roon to play. Play again, and click Allow on the Mac.", with Roon's generic sentences when neither is known. A key Roon's table doesn't have shows as the key itself, as in Roon (`kkbox_account_error`, `kkbox_media_slow`, `nugs_media_slow`, `upnp_multicast_listen_failed`). Toasts have no title in Roon. The `items` rows already carry Roon's `title` and `text`.

Inferred, to check with a live Core: which row shows when (the script isn't readable), the 7-day staleness, the backup-failed condition (last failed attempt newer than the last success), the titles for the operations Roon's strings don't name (Re-identifying, Updating metadata, Analyzing audio, Retrieving images), the event argument and the `IDictionary<string, string>` blobs' decoding.

## Discover

`loadDiscover(birthYear?, maxCount?)` (`call discoverLoad {birthYear, maxCount}`; zero or none = the defaults below) fills prop `discover {loading, failed, birthYear, shelves}` from `Library::GetDiscoverData(GetDiscoverDataParameters{ProfileId, BirthYear, MaxCount})`; `clearDiscover()` disposes the result. `shelves` keys, with the row fields they add to the usual album / artist / work / track rows: `works`, `mainPerformers` (`biography`, `classicalBiography`, `year`; Roon's label "Featured Artist"), `releasedInThePast` (`period`: `week` | `month`), `recentlyImported` (`importedMs`: the album's import time, for Roon's "Added Today" / "Added Yesterday"), `recentlyReleased`, `blastFromPast` ("Blast from your past"), `fromMuchPlayedStyle` (`style`), `trackCollaborations` (the track row plus `people`), `collaborators` (as `mainPerformers`; Roon's label "Featured Performer"), `labels` (`label`), `styleDecades` (`genre`, `genreImage`, `decade`), `labelDecades` (`label`, `decade`), `styles` (`genre`, `genreImage`), `decades` (`decade`), `hotTracks` ("Hot Track"). Album rows may carry `review`. `year` on performer rows is the performer's birth year (`PerformerLite.BirthDate`), left out when the Core has none. The Core picks `MainPerformers` at random among popular performers with images (DiscoverResult.Discover_GetMainPerformers), not by birthday: the "Born today in 1970" text in Roon's files is a fixed placeholder in the component library's view-all card, never filled in. Defaults follow Roon's own Discover page (explore ui, `get_discover_data`): `MaxCount` 10, and `BirthYear` the profile's `BirthDate` year only when it is at least 25 years before now (else 0). The page's layout, shelf titles beyond the quoted ones and "Featured ..." headings are the frontend's.

## Home statistics lists

`loadHomeStatsMore(kind, period?)` (`call homeStatsMore {kind: "artists"|"albums"|"genres", period}`; no period = the Home card's) fills prop `homeStatsMore {kind, period, periods, loading, failed, max, rows}`: the modals "Your top artists" (Core cap 50), "Your top releases" (cap 50) and "Your top genres" (uncapped), each with its own period dropdown (`week`, `month`, `year`, `alltime`: "Last week", "Last month", "Last year", "All time") and `rows` ordered by play time with `minutes` (and `max` for the bars; artist and album rows are the usual rows, genre rows `{key, oid, title, image, minutes}`). It is its own `GetProfileStats` call, so the Home card's period doesn't move; `clearHomeStatsMore()` discards it. The Home `stats7.genres` rows now also carry `key`, `oid` and `image` (the genre photo tile).

## Share link and Essentials settings

`loadShareLink(kind, oid)` (`call shareLink {kind: "album"|"track"|"artist", oid}`; no oid = the open page's) fills prop `shareLink {kind, oid, loading, url, failed}` via `Sharing::GetShareLink(Sooid, AlbumBase | TrackBase | PerformerBase)` (the "Share" menu entry that copies a link; the image share cards and the Imgur upload are client-side and not offered). `showEssentialsForAllArtists()` is Settings' "Show Essentials for all artists" (`ShowDiscoveryStripForAllPerformers`); `loadEssentialsHiddenCount()` (`call essentialsHiddenCount`) asks `GetHiddenDiscoveryStripCount` and puts it in `artistExtras.essentialsHiddenCount`. `artist.essentialsHidden` and `artistExtras.essentialsHidden` say whether Essentials is hidden for the open artist (`Performer.IsDiscoveryStripHidden`, the flag behind "Hide Essentials for this artist" / "Show Essentials for this artist"; send `essentialsHide {hidden}` to flip it).

## Round 3 additions

- Album `versions` rows carry `primary` (the "Primary version" marker: a row of the version group that is not a duplicate of another; `show_is_primary` is not readable, so this is `AlbumLite.IsDuplicate` inverted: inferred) and `isDuplicate`.
- `oid` (the PerformerLite object, what item menus take) is now on: the album page's `credited` tiles, the `performedBy` / `composedBy` / `lyricsBy` / `arrangedBy` / `mainPerformers` entries of track credits (now playing, album tracks, trackSheet, Home `featured.people`) and `album.artists` parts (only when the album's `MainPerformers` list has arrived; a part without an `oid` has only its `key`, the PerformerId, which is not an object id and must not be used for menus).
- `saveDailyMix(oid, name?)`: Home daily mix menu "Save daily mix": `Mix::GetItems`, then `Playlists::CreatePlaylistFromMediaIds` named "Daily Mix: <genre>" (the client's `mix_name_for_playlist`; a performer mix uses the performer's name the same way: inferred, the script's own call isn't readable).

## Updates (Roon Server)

Prop `updates {supported, disabled, current, available, status, progress, wasJustUpdated, hasChangeLog, changeLog}` from `Broker.Updates`; `status` is `upToDate`, `checking`, `downloading`, `installing`, `available`, `pending`, `error` (plus the `language*` variants and `indeterminate`); `progress` is a percentage or null. Commands: `updatesCheck` (Roon's "Check for updates"), `updatesInstall` (the "Update" button: download, install, relaunch the Core; Loom reconnects by itself), `updatesRelaunch`, `updatesChangeLog` (fills `changeLog`).
- `library:tracks` rows also carry `artist` (the track performers, for the Tracks "Artist" column).

## Item menus (Roon's entries and order)

This is the contract all three frontends implement for right-click / long-press / ⋯ menus. It is read from Roon's own menu, `add_menu` (`addmenu.broo` in `ui.broox`, client 2.75 build 1728): its items, their labels, their visibility functions (`add_menu_show__*`, `add_menu__can_add_to_library`, ...) and the data map every Roon page passes when it opens the menu. The lab survey (`docs/roon-ui-survey.md` N9b, :276-:307) matches it entry for entry where it covers a kind.

### How Roon's menu is built

One menu serves every kind. It has three parts, always in this order:

1. **Header**: the object (cover / round avatar / mosaic, title, subtitle; for several objects "N tracks", "N albums", ...) and, at its right, the **heart** (tooltip "Favorite"). The heart shows when the item can be favourited or is a favourite, unless the opener hides it (`hidefav`).
2. **Quick-action row**: three tiles, always present, greyed (insensitive) when they don't apply:
   - "Add to library" / "Remove from library" (the second text, drawn selected, when the item is in the library and can be added/removed),
   - "Add to playlist",
   - "Add to Listen Later" / "Remove from Listen Later" (Roon's Listen Later feature bit on, as on her Core). With the bit off this tile is "Add to tag" instead and the list's "Add to tag" goes away.
3. **The list**: a flat list, no separators and no submenus (every entry navigates, calls, or opens a dialog). Roon filters its fixed item list by visibility and never reorders it. The fixed order, with every label exactly as Roon writes it (`...` is three full stops, appended by Roon; entries without it have none):

| # | id | Label | Shown when (single item; details per kind below) |
|---|---|---|---|
| 1 | `addTag` | Add to tag | Listen Later on, link sharing off, and an item is a library object (Roon `source == 'Local'`); tags and genres always |
| 2 | `shareLink` | Share... | Roon's link-sharing bit on (off on her Core; then #13 instead) |
| 3 | `removeFromTag` | Remove from tag | opened on an item of a tag's page |
| 4 | `removeFromPlaylist` | Remove from playlist | opened on a row of an editable playlist (not read-only, not Smart, TIDAL, Qobuz, KKBOX or Roon editorial) |
| 5 | `lyrics` | View lyrics... | one track, it has lyrics, opener does not hide lyrics |
| 6 | `credits` | View credits... | one track and the opener passes its credits (album page track rows) |
| 7 | `goAlbum` | Go to album / Go to show | one track (or recording, playlist row) and the opener doesn't hide it (`hidealbum`: album page, My Tracks, library folders, credits list) |
| 8 | `goArtist` | Go to <name> | one entry per performer: the opener's credit list, else the album's main performers, the track's performers or the work's composers; name-only credits left out; at most 3 unless the opener gave the list. Hidden by `hideartist` |
| 9 | `goComposer` | Go to composer | never on her Core (needs an opener flag no page passes) |
| 10 | `goPerformer` | Go to performer | never on her Core (same) |
| 11 | `goWork` | Go to composition | one work with `showworklink`, or one track that has a Performance and the opener passes `showworklink` (album page track rows, credits list) |
| 12 | `fileInfo` | View file info... / View TIDAL info... / View Qobuz info... / View KKBOX info... | not a phone layout; 80 tracks or fewer; at least one library track. The service text when every track's content is that service |
| 13 | `share` | Share... | link sharing off; exactly one track, album, artist or playlist row (not a playlist), identified (browser selections: `selection_is_identified_count == 1`) |
| 14 | `contributeEssentials` | Contribute Essentials | artist page ⋯ only, Essentials available |
| 15 | `export` | Export... | not a phone layout (and not iOS/Android) and the item is exportable as a spreadsheet, a Soundiiz CSV or files: tracks, albums, artists, composers, works, recordings, playlists, mixes, playlist rows. Not tags, genres, stations |
| 16 | `goFolder` | Go to folder... | Core supports the folder browser; one track / album / playlist row whose content is local files (`ContentSource == Local`); opener doesn't hide it (library folder rows do) |
| 17 | `viewTracks` | View tracks in library | artist page ⋯ only |
| 18 | `viewAlbums` | View albums in library | artist page ⋯ only |
| 19 | `edit` | Edit... | see per kind; tracks, albums, artists, composers and works only as library objects and not on a phone layout |
| 20 | `improveImage` | Improve this artist image... | artist page ⋯ only, and the artist has a `RoonPerformerId` |
| 21 | `hideEssentials` | Hide Essentials for this artist | artist page ⋯, Essentials available, the strip is populated and not hidden |
| 22 | `showEssentials` | Show Essentials for this artist | artist page ⋯, Essentials available, the strip is hidden |
| 23 | `deleteTag` | Delete tag | a tag (not when the opener hides it) |
| 24 | `reportJunk` | Report Junk Content | albums, only with Roon's `can_report_junk_content` bit (a staff bit; off for normal accounts) |
| 25 | `move` | Move... | Core supports playlist parameters; own playlists only (Roon or Smart) |
| 26 | `copy` | Copy... | Core supports playlist parameters; any playlist |
| 27 | `saveLocal` | Save a local copy | one read-only playlist on a Core *without* playlist parameters (never on hers) |
| 28 | `saveMix` | Save daily mix | one daily mix |
| 29 | `deletePlaylist` | Delete playlist | every playlist is deletable (`IsDeletable`) |
| 30 | `removeQueue` | Remove from queue | queue rows (the opener passes `showremovequeue`) |
| 31 | `dismiss` | Dismiss from this list | albums of a recommendation list: the opener passes `showdismiss` and `dismiss_list` (the Core's list key; loomd2: `hint.dismissList`, see "Home") |
| 32 | `ban` / `unban` | Ban this track / album / show / artist / composer / work; Unban this ... | Core supports global bans; Ban when not every item is banned, Unban when all are. Plural "Ban N works" etc. for selections |
| 33 | `addTag` | Add to tag | the link-sharing variant of #1 (Listen Later on and link sharing on): Add to tag moves to the bottom |

`smallscreen` (Roon's phone layout) is the frontend's own input: on a phone layout Roon leaves out Export..., View file info..., Edit... (except playlists, tags, genres, stations) and shows the heart even where the desktop row has its own heart.

Right-click in Roon selects the row and the selection bar's ⋯ opens this same menu for the selection (album grids, artist and composer lists, tag lists go only this way). Loom opens the menu directly at the pointer for the clicked item; a frontend with a multi-selection passes the selection as `itemMenu {kind, oids, hint}` (loomd2, see "Selection bar" for the list rules). Play actions are **not** in this menu: they are the play button's own menu (`pawmasher_menu`), labels "Play now", "Shuffle", "Add next", "Queue" (Roon appends the remaining queue time, "Queue (12:34)"), "Start radio", and for album tracks "Play from here", "Add next from here", "Queue from here"; which of them a page offers is Roon's Settings > Play actions. A frontend that keeps play entries in its item menu (no play button on that row) puts them after Roon's entries, never between them.

### What loomd sends: `trackMenu`

`call itemMenu {kind, oid, hint}` fills prop `trackMenu`. The keys that already existed stay as they were (`kind`, `oid`, `title`, `subtitle`, `image`, `favorite`, `banned`, `listenLater`, `hidden`, `inLibrary`, `local`, `service`, `albumKey`, `workKey`, `artists`, `trackOid`, `hasLyrics`, `editable`, `deletable`, `smart`, `current`, `inEditablePlaylist`, ...). loomd2 adds Roon's inputs and the menu itself:

```
trackMenu {
  ...existing keys...,
  libraryObject: bool,        // Roon source == 'Local' (Source is exactly MediaSource.Local): a library object
  localFiles: bool,           // Roon is_local: ContentSource has Local (files on disk)
  contentService: "tidal"|"qobuz"|"kkbox"|"nugs"|"",   // ContentSource's streaming service ("" for files)
  identified: bool,           // IsIdentified (Share)
  exportSupported: bool,      // IsExportSupported (IsComposerExportSupported for kind composer)
  libraryCopy: bool,          // a streaming object whose library copy exists (LibraryAlbumId / LibraryTrackId)
  roonPerformerId: string,    // artists: PerformerLite.RoonPerformerId ("" when none)
  improveImageUrl: string,    // "https://go.roonlabs.com/Roon/artdirector-artist/<roonPerformerId>" or ""
  readOnly: bool, playlistType: string,   // playlists: IsReadOnly, Type ("Sooloos", "Smart", "Tidal", "Qobuz", "KKBox", "RoonEditorial", ...)
  menu: {
    header: {title, subtitle, image, round, heart: "favorite" | "unfavorite" | ""},
    quick: [{id: "library"|"playlist"|"listenLater"|"tag", label, enabled, selected}],
    entries: [{id, label, call?: {method, args}, open?: {page, key | oid | performer} | {url}}]   // Roon's list, filtered, in order
  }
}
```

`menu` is the authoritative output: a frontend draws `header`, the `quick` tiles and `entries` as given, and only maps each `id` to its handler (table below). An entry with `call` is sent as `{"cmd": "call", "method": call.method, "args": call.args}` exactly; one with `open` is navigation (`page` `album` + `key`, `artist` + `oid` and, when loomd knows it, `key` (the PerformerId), `work` + `key`, `tracks` / `albums` + `performer` for the Focus, or an external `url`); the rest open the frontend's dialog first (tag picker, playlist picker, folder picker, editors, confirmations). Entries loomd2 cannot serve are left out of `entries` (Contribute Essentials, the artist / composer / work editors); Dismiss from this list is there only when `hint.dismissList` names the recommendation list. `itemMenu` now also takes kinds `composer`, `performance`, `tag`, `genre`, `station` and `mix` (the object's oid); their title is only in `menu.header`. A tag can also be given by `key` (its TagId hex, what `list:tags` rows have always carried) and a genre by `name`; kind `performance` takes a work page recording row's `performanceOid` (the Performance) or its `oid` (the recording's first Track, which is what Roon's work page passes as `trackperformances`): loomd resolves the Performance for Export and its `IsExportSupported`, and the track's album for Go to album (`hint.albumKey` is only a fallback). trackMenu then also has `performanceOid` and `trackOid`; for kind `queue` it has the row's `partCount` and `viewParts` (below). loomd fills the menu from the item and from what the frontend says about where the menu was opened, in `hint`:

| `hint` key | Roon's opener flag | Who sets it |
|---|---|---|
| `context` | which page opened the menu; one of `albumPage` (album header ⋯), `albumTrack` (track row on an album page), `tracks` (My Tracks / track tables), `folder` (library folder rows), `queue`, `nowPlaying`, `playlistItem`, `tagItem`, `listenLater`, `history`, `artistPage` (artist header ⋯), `workPage`, `workRecording`, `credits`, `home` (recommendation shelves), `search`, `grid` (album / artist / composer / work grids and shelves: Roon's browser selection), `stationPage` | every opener |
| `smallscreen` | `Gsmallscreen` | the frontend when its phone layout is on |
| `playlistItem` | `playlistitems` + `showremoveplaylist` | playlist page rows (the PlaylistItem oid; existing) |
| `tagOid` | `showremovetag` | rows on a tag's page |
| `queueItem` | `queueitems` | queue rows (or `kind: "queue"`, existing) |
| `credited` | `artistlist` | album page track rows: `[{oid, name}]` of the row's credits, for "Go to <name>" |

Entry ids and the loomd call each one maps to (`frontend` entries need no loomd call; the frontend navigates or opens its own dialog):

| id | loomd call |
|---|---|
| heart | `itemAction {kind, oid, action: "favorite"|"unfavorite"}` (track, album, artist, composer as `artist`, work) |
| quick `library` | add: `itemAction {action: "addLibrary"}` (track, album), stations `stationLibrary {oid, add: true}`; remove (selected tile): `previewDelete {kind, oid}` (Roon's "Remove from library" is the streaming branch of Delete), stations `stationLibrary {oid, add: false}` after Roon's confirm "Delete station" - "Are you sure you want to remove 1 station from your library?" |
| quick `playlist` | Roon's playlist picker: `itemAction {action: "playlist", args: {playlist}}` / `{action: "newPlaylist", args: {name}}` |
| quick `listenLater` | add `itemAction {kind, oid, action: "listenLater"}` (track, album, artist; a composer as `artist`); remove `removeListenLater {kind, oid, title}` (`kind` album / artist / track; or `itemOid`, a Listen Later row's `listenLaterOid`) |
| `addTag` (and quick `tag`) | `loadTagsFor {kind, oid}` -> tag picker -> `tagTarget {tag, on}`. Kinds: `album`, `track`, `artist`, `composer`, `work`, `playlist`, `tag` (`oid` or `key`), `genre` (`oid` or `name`), `queue` (the row's track), `queueAll` (`scope`); no `oid` = the open page's album / artist / work / playlist / tag / genre. Any other kind (`performance`, `station`, `mix`) is refused with "Roon can't tag that.": Roon's `add_menu_show__add_to_tag` offers it on none of them and `EditExplicitTagParameters` has no list for them. The kind picks the list `tagTarget` fills, as Roon's `TagBase.method_add_<kind>`: Albums, Tracks, Performers (artist), Composers (composer: not Performers), Works, Playlists, Genres, Tags (a tag tags another tag; never itself, `method_add_tags` drops it). The picker's `checked` reads the same list back: `Tags`, but `PerformerTags` for an artist and `ComposerTags` for a composer |
| `shareLink`, `share` | `shareLink {kind, oid}` (album, track, artist; playlist rows as track) |
| `removeFromTag` | `loadTagsFor {kind, oid}` (sets the item as the tag target), then `tagItem {tag: hint.tagOid, on: false}` |
| `removeFromPlaylist` | `itemAction {action: "removeFromPlaylist", args: {item}}` |
| `lyrics`, `credits` | `trackAction {oid, action: "lyrics"|"credits"}` |
| `goAlbum` | frontend: `openAlbum {key: albumKey}` |
| `goArtist` | frontend: `openArtist {key}` with the entry's `open.key`, or `openArtist {oid}` with `open.oid` (loomd2 reads the PerformerLite's PerformerId; the artist prop's `key` is that PerformerId either way). `openAlbum` and `openWork` keep taking `key`: `goAlbum` / `goWork` carry it, and there is no `openComposer` (a composer's page is the artist page) |
| `goWork` | frontend: `openWork {key: workKey}` |
| `fileInfo` | `itemAction {action: "fileInfo"}` |
| `contributeEssentials` | frontend: Roon's Essentials contribution page (not offered by Loom yet; leave the entry out) |
| `export` | **new** `itemExport {kind, oid}` -> prop `exportInfo` (below) |
| `goFolder` | `goToFolder {kind, oid}` |
| `viewTracks`, `viewAlbums` | frontend: the Tracks / My Albums browser with a Focus on this performer (`browserView` / `albumsView` focus, column `performers`, composers: `composers`) |
| `edit` | track, album: `editLoad {kind, oid}` (Album / Track editor); playlist: rename (`renamePlaylist`) or the smart playlist editor; tag: `renameTag`; genre: `loadGenreEdit`; station: `liveRadioStationEdit {key}`. Artists, composers and works have no editor in loomd: leave the entry out until they do |
| `improveImage` | frontend: open `improveImageUrl` in the browser (Roon: `app.open_web_url`; there is no Core call) |
| `hideEssentials`, `showEssentials` | `essentialsHide {hidden: true|false, performer}` (`performer` is new and optional; default the open artist) |
| `deleteTag` | `deleteTag {oid}` or `{key}` (TagId hex). `renameTag` and `setTagOwner` take the same; with neither they act on the open tag page, and an `oid` / `key` that matches no loaded tag is refused ("That tag isn't loaded any more; open the tags again.") instead of falling back to the open tag |
| `reportJunk` | **new** `reportJunk {oid}` (Library::ReportJunkContent; only reached with the staff bit) |
| `move` | `movePlaylist {oid, folderId}` after Roon's folder picker |
| `copy` | `itemAction {kind: "playlist", action: "copy", args: {name}}` |
| `saveLocal` | not offered (Cores without playlist parameters only) |
| `saveMix` | `saveDailyMix {oid}` |
| `deletePlaylist` | `deletePlaylist {oid}` (Roon confirms first: `confirm_and_delete_playlists`) |
| `removeQueue` | `itemAction {kind: "queue", action: "remove"}` |
| `dismiss` | `call dismissRecommendations {list, oids}` (only with `hint.dismissList`; see "Home") |
| `ban`, `unban` | `itemAction {action: "ban"|"unban"}` (track, album, artist, composer as `artist`, work) |

### Per kind

Each table lists what the menu holds for one item of that kind, in order; "tiles" is the quick-action row (`+` enabled, `-` greyed). Conditions not repeated here are the ones in the master table.

**Track, library** (album page row: `context: albumTrack`). Heart: in the menu only on a phone layout (the desktop row has its own). Tiles: library - (local files) or + "Remove from library" (a streaming track in the library), playlist +, Listen Later +. Survey N9b order: Add to tag, View lyrics... (has lyrics), View credits... (row has credits), Go to composition (has a Performance), View file info..., Share... (identified), Export..., Go to folder... (local files), Edit... (desktop), Ban this track / Unban this track.

**Track, library** (My Tracks, history, track tables: `context: tracks` / `history`; Roon passes `hideartist`, `hidealbum`, `hidefav` from My Tracks, nothing from History). My Tracks: Add to tag, View lyrics..., View file info..., Share..., Export..., Go to folder..., Edit..., Ban this track (survey :304). History rows also get Go to album and Go to <artist> (up to 3) after View lyrics..., and the heart.

**Track, streaming** (search, TIDAL/Qobuz/KKBOX shelves, mixes: `context: search`, not a library object). No heart (Roon's heart needs a library object; it shows only to *un*favourite a streaming track that is a favourite). Tiles: library + (- when its library copy exists), playlist +, Listen Later +. List: View lyrics... (has lyrics), Go to album, Go to <artist> (up to 3), Share... (identified), Export..., Ban this track. No Add to tag, credits, file info, folder or Edit (survey :284).

**Album, library** (`context: albumPage` header ⋯, or `grid`). Heart in the header. Tiles: library - (local files) or + selected "Remove from library" (a streaming album in the library), playlist +, Listen Later +. List (survey :306): Add to tag, Share... (identified), Export..., Go to folder... (local files), Edit... (desktop), Ban this album / Unban this album. Shows say "Ban this show". From Listen Later rows (`context: listenLater`) Roon adds Go to <artist> (up to 3) after Add to tag.

**Album, streaming** (`grid` / `search` / shelves, not a library object). No heart unless it is a favourite (then "unfavorite"). Tiles: library + (- when its library copy exists), playlist +, Listen Later +. List: Share... (identified), Export..., Ban this album.

**Artist** (`context: artistPage`, header ⋯; Roon passes `hidefav`, the page has its own heart). Tiles: library - (always for artists), playlist +, Listen Later +. List (survey :307): Add to tag (a library artist), Share... (identified), Contribute Essentials (left out by Loom), Export..., View tracks in library, View albums in library, Edit... (library artist, desktop; left out until loomd has an artist editor), Improve this artist image... (has `roonPerformerId`), Hide Essentials for this artist / Show Essentials for this artist, Ban this artist / Unban this artist. From a grid or list (`context: grid`): Add to tag, Share..., Export..., Edit..., Ban this artist (no View tracks / albums, no image, no Essentials: those need the artist page).

**Composer** (Composers browser row, `context: grid`, kind `composer`). Heart. Tiles: library -, playlist +, Listen Later +. List: Add to tag (library composer), Export... (spreadsheet; file export when `exportSupported`, Roon's `IsComposerExportSupported`), Edit... (desktop, one composer; left out until loomd has an editor), Ban this composer / Unban this composer. A composer's own page is the artist page: its menu is the artist menu.

**Work / composition** (`context: workPage` header ⋯, Roon passes `hideartist`; or a Compositions grid row, `context: grid`). Heart (library work). Tiles: library -, playlist -, Listen Later - (survey :299: all three greyed). List: Add to tag (library work), Go to <composer> (up to 3; grid rows only, the work page hides it), Export..., Edit... (library work, desktop; left out until loomd has a work editor), Ban this work / Unban this work. "Go to composition" needs `showworklink`, which no work opener passes.

**Performance / recording** (work page recording rows: `context: workRecording`, kind `performance`; Roon passes the recording's first track as `trackperformances`). Header kind "Performance". No heart. Tiles: library -, playlist +, Listen Later -. List: Go to album (that track's album), Export... (file export only, when the recording `IsExportSupported`). Nothing else applies (tags, Share and Ban take tracks / works, not recordings). Work page recording rows carry `oid` (the first Track, as before), `performanceOid` (its Performance, loomd2) and `oids` (all its tracks); the menu takes either id. The playlist tile's `itemAction {kind: "performance", action: "playlist"|"newPlaylist"}` adds the recording's tracks (the row's `oids`; Roon's `Playlist.method_add_performances` adds the same tracks through `InsertPerformances`).

**Playlist, own** (Roon or Smart; playlist row ⋯ or the playlist page header). Tiles: library -, playlist + (adds its tracks to another playlist), Listen Later -. List (survey :276): Add to tag, Export..., Edit... (not read-only, or Smart), Move..., Copy..., Delete playlist. No heart, no Share, no Ban.

**Playlist, streaming** (TIDAL / Qobuz / KKBOX / Roon editorial; read-only). Tiles: library -, playlist +, Listen Later -. List (survey :281): Export..., Copy....

**Tag** (tag page header ⋯, tag list rows). No heart. Tiles: library -, playlist -, Listen Later -. List: Add to tag (tags its contents with another tag), Edit... (one tag: rename), Delete tag.

**Genre** (genre page ⋯ / genre list rows). No heart. Tiles: library -, playlist -, Listen Later -. List: Add to tag, Edit... (one genre).

**Live radio station** (station page ⋯ / My Live Radio rows; Roon passes the station and a delete callback). Header kind "Channel" ("live radio station"). No heart. Tiles: library + "Add to library" / selected "Remove from library" (in My Live Radio: `IsInLibrary`), playlist -, Listen Later -. List: Edit... (the station `IsEditable`). Nothing else.

**Queue row** (`context: queue`, kind `queue`). Two menus:
- Clicking the row opens Roon's row menu (`menu_queue_row`): "Play this now" (an item other than the playing one), "Play from here", "Remove" (not the skipped-group header), "View parts..." when the row's `viewParts` is true. Calls: `itemAction {kind: "queue", action: "playNow"|"playFromHere"|"remove"}`; "View parts..." is `queueParts {id}` (the row's `id`) and the frontend's parts dialog.
- "View parts..." condition, as Roon's (`menu_queue_row`, queue.broo): `perf && ti.tracks.count > 1`, where `ti` is the queue item (TransportItem) and `perf` its first track's Performance when that Performance's Work `IsWorkInteresting`. Queue rows (and a queue row's trackMenu) carry `partCount` (`ti.tracks.count`) and `viewParts` (loomd2). A row whose Performance / Work hasn't landed yet is filled again when it does.
- The parts dialog (Roon's `win_queue_parts`): prop `queueParts {id, loading, gone?, title, image, composers, performers, parts:[{id, trackOid, title, mainPerformers, length, available, corrupt, playing}]}` (loomd2; empty until asked). Header: the Performance's work `title`, the first track's image, its composers and performers (`[{key, oid, name}]`, credit links). One part per TransportTrack: `title` is the track's PartName, "SectionName - PartName" when it has both, else its Title; "Performed by" its main performers; `available` false draws Roon's "Unavailable", `corrupt` "Corrupt"; `playing` is the now-playing track. A part's `id` is its TransportTrack. Clicking a part opens Roon's row menu for it without Remove (`noremove`): "Play this now" / "Play from here" are `itemAction {kind: "queuePart", oid: part.id, action: "playNow"|"playFromHere"}` (Queue.Play(TransportTrack) / Queue.PlayFromHere(TransportTrack)). The prop follows the queue while open; `gone: true` when the item left the queue. `queuePartsClear` empties it.
- Its ⋯ / right-click opens the item menu for its track with `hidefav` on the desktop and `showremovequeue`: heart only on a phone layout; tiles as for the track; list: as the track's (History form: View lyrics..., Go to album, Go to <artist>, ... ) then **Remove from queue** before Ban.

**Queue ⋮** (queue header, `itemMenu {kind: "queueAll", hint: {smallscreen}}`), Roon's `queue_add_menu`, in order: "Add to a playlist..." (always), "Add to tag..." (an available track of any queue item is a library object: `source == 'Local'`), "Export..." (not a phone layout, not iOS / Android). loomd2 builds it as `trackMenu.menu` (`header.title` "Queue", no heart, `quick` empty) with entry ids `queuePlaylist`, `queueTag`, `queueExport` (each with `picker: "queueScope"`: the queue picker comes first; `queueExport` also has `copyToFolder`, Roon's `showcopytofolder`: an available track `IsExportSupported`), then on a phone layout `radioExplicitFilter`, `radioLibraryOnly`, `radioDebugId`. The radio switches have `checkable: true`, `checked` (the current value), `enabled` (Swim `SupportsExplicitFilter` / `SupportsLibraryOnly`) and a `call` that flips it; `radioLibraryOnly` is shown only with a streaming service signed in; `radioDebugId` (shown when there is one) has `copy`, the id the frontend puts on the clipboard (Roon's toast "Copied to clipboard"). Each opens Roon's queue picker ("N previously queued items", "N upcoming items", "To select individual queue items, right-click or long press them in the queue.", Continue / Cancel) and then the playlist picker / tag picker / export: `itemAction {kind: "queueAll", action: "playlist"|"newPlaylist", args: {scope}}`, `loadTagsFor {kind: "queueAll", scope}`, `queueExport {scope}`. On a phone layout the Roon Radio entries follow. On the desktop they are the radio panel's own ⋮ (`radio_add_menu`): "Filter explicit content in Roon Radio" (switch, `setRadioExplicitFilter {on}`), "Limit Roon Radio to library" (switch, a TIDAL or Qobuz account signed in; `setRadioLibraryOnly {on}`), "Copy Roon Radio Debug ID" (there is a debug id; frontend copies `radioInfo.debugId`).

**Queue selection** (selection bar ▾, `queue_menu_selection`): "Select all", "Select none", "Select played" (any played), "Select skipped" (any skipped), "Select from here" (one selected, not the last), "Select added by me", "Select added by others" (shared zones with both). Move menu (`queue_move_menu`): "Move to next", "Move to end" (`queueMoveTo {ids, to}`). Frontend-only except the move.

**Now playing track** (`context: nowPlaying`). Desktop now-playing screen passes `shownowplayingconfig` (nothing in this menu reads it) and the track: heart, tiles as for the track, list as for a History track (View lyrics..., Go to album, Go to <artist>, View file info..., Share..., Export..., Go to folder..., Edit..., Ban).

**History play** (`context: history`): a track menu as above (History form).

**Daily mix** (Home daily mix card ⋯, kind `mix`). No heart. Tiles: library -, playlist +, Listen Later -. List: Export..., Save daily mix (`saveDailyMix`; Roon names it "Daily Mix: <genre>" / "Daily Mix: <performer>").

**Listen Later item** (`context: listenLater`; Roon passes the track, album or performer). The item's own menu (track / album / artist as above, list-row forms: Go to <artist> included); the tile reads "Remove from Listen Later". The page's bulk actions are not item-menu entries (see Library edits, Listen Later bulk).

**Search results** (`context: search`): each row's own kind (track, album, artist, composer, work, playlist, tag, genre, station) with the grid/list form; streaming rows follow the streaming tables.

**Library folder rows** (Settings > Library > Folders browser): only track rows have a menu, with `hideartist`, `hidealbum`, `hidefav`, `hidegotofolder`: Add to tag, View lyrics..., View file info..., Share..., Export..., Edit..., Ban this track. Folder rows have none. Playlist folders (Playlists page) have their own menu: "Rename...", "Move...", "Delete..." (Roon folders only), and the "+" menu "New playlist", "New Smart Playlist", "New folder".

### New calls for item menus (loomd2)

- `itemExport {kind, oid}`: `kind` `track`, `album`, `artist`, `composer`, `work`, `performance`, `playlist`, `queue` (the queue item's track). Fills `exportInfo` exactly like `queueExport` (same row shape, `scope` = the kind, plus `title`): the Core's `Library::GetTrackExportInfoForTracks` / `ForAlbums` / `ForPerformers` / `ForComposers` / `ForWorks` / `ForPerformances`; a playlist's own items (`Playlist::GetItems`, each item's Track) or a daily mix's (`Mix::GetItems`, kind `mix`) through `GetTrackExportInfoForTracks` (Roon's `Export.ExportPlaylists` sends their track ids to `GetTrackExportInfo(IEnumerable<long>)` in batches of 1000; the answer is the same TrackExportInfo list). Copying the files stays the frontend's (see Queue tags and export). Album grid rows can pass their AlbumLite oid.
- `albumImages {oid}`: the album's images (Roon's album gallery, "Set as album cover"): prop `albumImages {oid, album, loading, supportsSetMain, images:[{id, auxFileId, url, title, subtitle, width, height}]}` (`album`: the full Album loomd resolved; `id`: the AuxFile object, what `albumSetMainImage` takes; a prop only loomd2 has, not in the snapshot until first used) from `Album.AssociatedImages` (AuxFile); `url` is the Core's `http://<core>:<port>/auxfile/<AuxFileId>` (add `?scale=<px>sq` for a thumbnail, as `RemoteBroker.GetAuxFileUrl`). `supportsSetMain` is `Library.SupportsSetMainImage`. `albumImagesClear` empties it.
- `albumSetMainImage {oid, image}`: `Library::SetMainImage(AlbumBase, AuxFileBase)` with `image` an `albumImages.images[].id` (the album the gallery was loaded for); confirm first with Roon's text "Are you sure you want to set this image as the album cover?". Message "Set as album cover." and the gallery reloads; the album updates itself.
- `reportJunk {oid}`: `Library::ReportJunkContent(IList<AlbumBase>)` (albums; Roon: "Reported Junk Content", failure `library.report_junk_failed`).
- `stationLibrary {oid, add}`: `Radio::AddToLibrary` / `RemoveFromLibrary(IList<Channel>)` for a station row or the open station; My Live Radio reloads.
- `essentialsHide {hidden, performer?}`: `performer` (a PerformerLite oid) is new and optional.
- `queueParts {id}` / `queuePartsClear`: a queue row's "View parts..." (prop `queueParts`, Queue row above); `itemAction {kind: "queuePart", oid, action: "playNow"|"playFromHere"}` plays a part.
- `openArtist {oid}`: a PerformerLite (or an object that refs one as `Performer`) instead of `key`; refused with a notice when the object isn't loaded any more.
- `openGenre {oid}` and `loadGenreEdit {oid}`: a genre object instead of `name`.
- Object ids on rows (loomd2): `list:tags` rows and the tag and genre rows of a tag's page have `oid` (the Tag / genre object); the `genre` prop has `oid` and its `subgenres` rows `oid`; work page recording rows have `performanceOid`. `list:genres` and search rows already had `oid`.
- Qt frontends: `albumImages` and `queueParts` are RoonController properties (`src/core`); they are not in the Qt loomd's snapshot.

What "Improve this artist image..." does in Roon: it opens Roon's Art Director web page for the artist (`https://go.roonlabs.com/Roon/artdirector-artist/<RoonPerformerId>`); the client makes no Core call, so loomd only supplies the id and URL. The only image choice the Core itself takes is the album cover from the album's own images (above). Inferred / not read: which page opens the menu with `showdismiss` (the list keys are the Core's, LibraryApi `RecommendationList`), who passes `showremovetag` (Roon's tag page; the opener isn't readable), the `can_report_junk_content` and `enable_link_sharing` bits' values (her lab shows the link-sharing-off order). Also inferred: `libraryObject` as `Source == 1` (the script compares the enum's string with 'Local', which a .NET flags enum prints only for exactly Local). Checked: `dialog_export` is opened only from this menu and from the queue picker, so tags, genres and stations have no Export.

## Selection bar

Roon's selection bar, as its client builds it: `selectionbar_unified` (`selectionbars.broo` in `ui.broox`, client 2.75 build 1728), its functions `get_selection_data`, `menu_button_visible`, `edit_visible` / `edit_click`, `merge_visible` / `merge_text` / `merge_click`, `remove_visible` / `remove_click`, `delete_visible` / `delete_sensitivity` / `delete_click`, `selectionbar_count` / `selectionbar_customcount` / `selectionbar_clear`, the play button's `play_button_logic` / `playmenu` (`pawmasher_menu`) with the Settings > Play actions table (`Goverrides_validitems`), the dialogs `dialog_merge_performers`, `dialog_merge_works`, `confirm_and_delete_playlists`, `confirm_and_delete_tags`, the editors `dialog_edit_tracks` / `dialog_edit_albums`, and the client models behind them (`Roon.Client.BrooModels`: `MultiTrackEdit`, `MultiAlbumEdit`, `ManyTrackEdit`, `ManyAlbumEdit`, `VirtualBrowser`, `brooexposure_BROKERZone`, `brooexposure_BROKERLibrary`). Everything loomd2 serves for it is listed here; loomd-qt has none of it.

### How Roon's bar works

- Right-click / long press selects a row and the top bar turns into the selection bar. From left to right: the count, the play button, ⋯, then the surface's own buttons (Edit, Merge, Remove, Delete; most surfaces have none of them), and ✕ (clears the selection).
- **Count**: "N selected" (`selectionbar_customcount`; the library folder browser says "N tracks selected"). On the browsers it is a drop-down (`menu_selection`) with "Select all" and "Select none".
- **Select all** on a paged browser (My Albums, My Tracks, Artists, Composers, Compositions, History) selects the whole query, not only the loaded rows: `VirtualBrowser.AllSelected = true` is `VirtualQuery::SelectAll` on the Core, and the buttons read the items back with `VirtualQuery::GetSelected` (`get_selected_items`) when they need them. A selection is in view order (`SelectedItems` walks the list), never in click order.
- **Play** (shown when the count is above 0 and a button is left): a split button whose arrow opens the play menu. Its buttons are the play-action category of the selection (Roon's Settings > Play actions): the ones on by default and the ones the user may add. For a browser selection the play command first calls the selection's `getdata` (`get_selected_items`, i.e. `GetSelected`) and then plays that list (`play_button_logic`'s play wrapper); with no button left Roon says "No Play actions available - Please visit Settings to customize Play actions". Roon removes "Start radio" for every browser selection (on the Artists and Composers browsers only with more than one selected), for a composers or works list, and for any list of more than one item. Every button sends all items in one Core call.
- **⋯** (`menu_button_visible`: every selection type but labels): the item menu (`add_menu`, see "Item menus") opened with the selection as lists (`tracks`, `albums`, `performers`, ...) or as a browser selection. With one item it is that item's menu; with more, its header says "N tracks" / "N albums" / ..., and only the entries Roon allows for lists remain (table below).
- **Edit** shows on the history browser only (Roon's history editor). Editing tracks or albums goes through ⋯ > "Edit..." (the multi editor below), never through a bar button.
- **Merge** shows on the Artists, Composers and Compositions browsers (2 to 30 selected), on a composer page's compositions (2 to 30, every one a library work) and on any other artist / composer / work selection of two or more library objects; never on a phone layout. Albums have no Merge in the bar: "Merge albums" is a button in the album editor's Options (up to 150 albums, else "Warning"), and it opens Roon's albumizer (the track grouping editor), which Loom doesn't have.
- **Remove** shows on a playlist's page when the playlist isn't read-only. **Delete** shows on the Playlists and Tags browsers when every selected item `IsDeletable`. Neither on a phone layout.
- The file delete flow (`win_delete`) is not a bar button anywhere: it is the editors' Options > "Delete tracks" / "Delete albums" and the library tile ("Remove from library") of the ⋯.

### Per surface

`surface` is what a frontend passes to `selectionBar` (Roon's GMS type in brackets); `kind` is the item kind of its rows.

**My Albums** (`surface: albums`, `albumbrowser`, kind `album`)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count | "N selected", ▾ "Select all" / "Select none" | always | Select all: send `page: "albums", all: true` instead of `oids` |
| play | "Play now", "Add next", "Queue" (+ "Shuffle" when the user adds it) | count > 0 | `playSelection {kind: "album", oids, how}`: `Transport::PlayAlbums(Zone, Sooid, PlayParameters, IEnumerable<AlbumBase>, bool favoritesonly = false, bool includehidden = Show hidden)` |
| ⋯ | the item menu for a list of albums | count > 0 | `itemMenu {kind: "album", oids, hint: {context: "grid"}}` |

**My Tracks** (`surface: tracks`, `trackbrowser`, kind `track`)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count | "N selected", ▾ "Select all" / "Select none" | always | Select all: `page: "tracks", all: true` |
| play | "Play now", "Add next", "Queue" | count > 0 | `playSelection {kind: "track", oids, how}`: `Transport::PlayTracks(Zone, Sooid, PlayParameters, IEnumerable<TrackBase>)` |
| ⋯ | the item menu for a list of tracks | count > 0 | `itemMenu {kind: "track", oids, hint: {context: "tracks"}}` |

**Album track list** (`surface: album`, `albumdetails`, kind `track`; Roon passes `hidealbum` and `hideartist`, and `showcredits` when the first track has credits)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count | "N selected" | always (no drop-down: not a browser) | frontend |
| play | "Play now", "Add next", "Queue"; "Start radio" too with exactly one track | count > 0 | `playSelection {kind: "track", oids, how}` (PlayTracks; radio: `PlaySwim` with `SwimParameters.Tracks`) |
| ⋯ | the item menu for the tracks | count > 0 | `itemMenu {kind: "track", oids, hint: {context: "albumTrack"}}` |

**Artists / Composers** (`surface: artists` / `composers`, `artistbrowser` / `composerbrowser`, kind `artist` / `composer`)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count | "N selected", ▾ | always | Select all: `page: "artists"` / `"composers"`, `all: true` |
| play | "Play now" (+ "Shuffle"); "Start radio" with exactly one selected | count > 0 | `playSelection`: always `Transport::PlaySwim` with `SwimParameters.Performers` / `.Composers` (LimitToSeed unless radio, LimitToLibrary for shuffle) |
| ⋯ | the item menu for the list | count > 0 | `itemMenu {kind, oids, hint: {context: "grid"}}` |
| Merge | "Merge artists" / "Merge composers" | not a phone layout, 2 to 30 selected | `mergeLoad {kind, oids}`, Roon's dialog, then `mergeCommit {primary}` |

**Compositions** (`surface: works`, `workbrowser`, kind `work`; a composer page's compositions: `surface: composer`, `composerdetails`)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count | "N selected", ▾ (browser only) | always | Select all: `page: "works", all: true` |
| play | "Play now", "Add next", "Queue" (+ "Shuffle") | count > 0 | `playSelection {kind: "work", oids, how}`: `Transport::PlayWorks(Zone, Sooid, PlayParameters, IEnumerable<WorkBase>, bool includehidden, bool includeallperformances = true)` |
| ⋯ | the item menu for the list | count > 0 | `itemMenu {kind: "work", oids, hint: {context: "grid"}}` |
| Merge | "Merge compositions" | not a phone layout, 2 to 30 selected (composer page: every one a library work too) | `mergeLoad {kind: "work", oids}`, then `mergeCommit {primary}` |

**A playlist's page** (`surface: playlist`, `playlistdetails`, kind `playlistItem`: the rows' PlaylistItem oids)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count, play, ⋯ | as for tracks | count > 0 | play and ⋯ take the rows' tracks (`kind: "track"`, `hint: {context: "playlistItem"}`) |
| Remove | "Remove" | the playlist isn't read-only, not a phone layout | Roon's confirm (Yes / No) "Delete playlist items" - "Are you sure you want to remove 1 item from the playlist <name>?" / "Are you sure you want to remove N items from the playlist <name>?", then `playlistRemoveItems {items: [PlaylistItem oids]}` (`Playlists::RemoveItems(Playlist, IEnumerable<PlaylistItem>)`); the page reads its items back |

**Playlists** (`surface: playlists`, `playlistbrowser`, kind `playlist`) and **Tags** (`surface: tags`, `tagbrowser`, kind `tag`)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count, play, ⋯ | playlists: "Play now", "Shuffle", "Add next", "Queue"; tags: "Shuffle" | count > 0 | `playSelection {kind: "playlist", oids, how}` (`Transport::PlayPlaylists(..., IEnumerable<Playlist>)`); tags: `PlaySwim` with `SwimParameters.Tags` |
| Delete | "Delete" | not a phone layout, every item `IsDeletable` | playlists: Roon's confirm (Delete / Cancel) "Delete 1 playlist" / "Delete N playlists" - "Are you sure you want to delete the playlist "<name>"?" / "Are you sure you want to delete N playlists?", then a blank line and "Deleting playlists cannot be undone."; then `deletePlaylists {oids}` (one Playlists delete per playlist, as Roon's `_deleteplaylists`). Tags: Roon's confirm (Yes / No) "Delete 1 tag" / "Delete N tags" - "Are you sure you want to delete the tag "<name>"?" / "Are you sure you want to delete N tags?", then `deleteTags {oids}` (`Library::DeleteTags(IList<TagBase>)`) |

**History** (`surface: history`, `historybrowser`, the rows' `playOid`s)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count, play, ⋯ | as for tracks | count > 0 | |
| Edit | "Edit" | always | Roon's history editor: `historyDelete {plays}` / `historyMove {plays, profile}` (Library edits, History); Select all: `page: "history", all: true` fills `plays` |

The queue has its own bar (`queue_menu_selection`, see "Item menus", Queue selection).

### What loomd sends: `selectionBar`

`call selectionBar {surface, kind, oids | page + all, hint: {smallscreen}}` fills prop `selectionBar`; send it again when the selection changes and `selectionBarClear` when the selection ends. A frontend draws what is there and maps each button to its call:

```
selectionBar {
  surface, kind, oids, count,
  countText: "N selected",
  selectAll: bool,                                  // the ▾ with "Select all" / "Select none" (browsers)
  selectMenu: [{id: "selectAll", label: "Select all"}, {id: "selectNone", label: "Select none"}],
  play: [{how: "now"|"next"|"queue"|"shuffle"|"radio", label, default: bool}],   // default false: one the user may add
  more: bool,                                       // ⋯
  edit?: {label: "Edit"},                           // history
  merge?: {label: "Merge artists"|"Merge composers"|"Merge compositions", kind},
  remove?: {label: "Remove", confirmTitle, confirmText, buttons: "YESNO"},
  delete?: {label: "Delete", enabled, confirmTitle, confirmText, buttons: "DELETECANCEL"|"YESNO", call: {method, args}}
}
```

With `page` + `all: true` the count is the query's total; nothing is read from the Core until a button is pressed.

### Selections in the other calls

The calls below take a selection as `oids` (the rows' oids, in view order) or, for a paged browser's Select all, `page` (`albums`, `tracks`, `artists`, `composers`, `works`, `history`) + `all: true` (+ `except: [oids]`, the rows deselected after Select all). With `all`, loomd2 calls `SelectAll`, then `GetSelected` (the query's `IList<AlbumBase | TrackBase | PerformerBase | WorkBase | HistoryPlayBase>`), then `SelectNone`; it drops `except` (by oid, or by AlbumId / TrackId / PerformerId / WorkId) and runs the call with the list. One item behaves exactly like the call's single-`oid` form.

`itemMenu {kind, oids, hint}` with two or more items -> `trackMenu {kind, oids, count, selection: true, title, menu}`; `menu` has the item menu's shape plus `header.count` and `play` (the play menu's entries). Roon's list rules (`add_menu_show__*` over lists):
- Header: "N tracks", "N albums", "N shows" (the first album is a show), "N artists", "N composers", "N compositions", "N playlists", "N tags". Heart: "favorite" when not every item is a favourite and every item is a library object, "unfavorite" when any item is one (selections pass no `hidefav`).
- Tiles: library: enabled when no item is a streaming object with a library copy or a show, a streaming service is signed in, and no item has local files; "Remove from library" (selected) when every item is also a library object (its `call` is `previewDelete {kind, oids}`). Playlist: not for compositions, tags, genres, stations or shows. Listen Later: "Remove from Listen Later" when every item is in it, else "Add to Listen Later" (each with its `call`).
- Entries, in Roon's order:

| # | Label | For a list of two or more |
|---|---|---|
| 1 | Add to tag | any item a library object (tags, genres: always); `tagTarget: {kind, oids}`: the picker is `loadTagsFor {kind, oids}`, then `tagTarget {tag, on}` |
| 3 | Remove from tag | rows of a tag's page (`hint.tagOid`) |
| 12 | View file info... / View TIDAL info... / View Qobuz info... / View KKBOX info... | tracks, not a phone layout, 80 or fewer, any of them a library track: `itemAction {kind: "track", oids, action: "fileInfo"}` -> `trackSheet {kind: "info", heading, title: "N tracks", items: [{title, rows, url}], rows}` |
| 15 | Export... | not a phone layout; tracks, albums, artists, composers, compositions: `itemExport {kind, oids}` (one `GetTrackExportInfoFor<Kind>` with all of them). Playlists: left out (loomd2 exports one playlist at a time) |
| 19 | Edit... | tracks and albums, not a phone layout, every item a library object: `editLoad {kind, oids}` (the multi editor). Artists, composers, compositions, playlists, tags and genres are edited one at a time only |
| 23 | Delete tag | tags: `deleteTags {oids}` after Roon's confirm |
| 29 | Delete playlist | playlists, every one deletable: `deletePlaylists {oids}` after Roon's confirm |
| 32 | Ban N tracks / Ban N albums / Ban N shows / Ban N artists / Ban N composers / Ban N works; Unban N ... | Ban unless every item is banned, Unban when all are: `itemAction {kind, oids, action: "ban"|"unban"}` |

Share..., View lyrics..., View credits..., Go to album, Go to <name>, Go to composition, Go to folder... and Remove from playlist take exactly one item and never show for a list.

- `itemAction {kind, oids, action, args}`: `favorite`, `unfavorite`, `ban`, `unban` (`Library::FavoriteOrBan(Sooid, IEnumerable<base>, FavoriteBanState)`), `listenLater`, `removeListenLater` (`Library::SetListenLaterState(Sooid, IEnumerable<base>, Pending | None)`), batched as Roon's client does it: albums, artists and composers 10 per call, compositions 50, tracks 100; `addLibrary` (`Library::AddToLibrary(Profile, IEnumerable<TrackBase | AlbumBase>)` with the items not in the library yet, Roon's `add_many_to_library`); `playlist {playlist}` / `newPlaylist {name}` (tracks: their TrackIds; albums `InsertAlbums`; artists `InsertPerformers`; a new playlist is created first, then filled); `fileInfo` (tracks).
- `playSelection {kind, oids, how}`: track `PlayTracks`, album `PlayAlbums`, work `PlayWorks`, playlist `PlayPlaylists`, artist / composer / tag `PlaySwim` (Performers / Composers / Tags); `how: "radio"` on tracks, albums or works is `PlaySwim` with `SwimParameters.Tracks` / `.Albums` / `.Works` (Priority Now, PreplayTrackFromSeed, IncludeHidden = Show hidden). Roon offers radio only where `play` has it.
- `previewDelete {kind, oids}`: what Roon's `delete_media` sends, one `Library::PreviewDelete(IEnumerable<long>)` with each album's AlbumId and each track's TrackId (the Core expands albums); the dialogs and `deletePreview` are the Delete section's, with `title` "N albums" / "N tracks". The older `{kind, oid}` form still expands one album to its tracks' ids. A later preview or `clearDeletePreview` wins over a preview still on its way.
- `itemExport {kind, oids}`, `loadTagsFor {kind, oids}`, `libHide` / `libReScan` / `libReIdentify` / `libReAnalyze {kind, oids}` (Library edits) and `historyDelete` / `historyMove` (`plays`) take lists as above.

### Merge

`mergeLoad {kind: "artist"|"composer"|"work", oids}` (two or more) -> prop `mergeInfo`; `mergeCommit {primary}`; `mergeClear` when the dialog closes. loomd2 reads the selection back as Lites first (`Library::GetPerformerLites(IEnumerable<PerformerBase>)` / `Library::GetWorkLites(IEnumerable<WorkBase>)`, Roon's `merge_click` for a browser selection), then fills:

```
mergeInfo {kind, title, prompt, text, loading, saving?,
           items: [{oid, name, image, albums?, compositions?}]                                  (artists, composers)
           items: [{oid, title, image, recordings, period?, dates?, form?, instrumentation?}]}   (compositions)
```

Roon's texts. Artists and composers: "Merge artists" (the dialog's title for both; the bar button says "Merge composers" for composers), "Select a primary artist", "Once the merge is completed, all content associated with the Artists below will be redirected to the primary artist. The merge can be reversed at any time in library settings."; each row has the avatar, the name, the album line (n = MainPerformerAlbumCountIncludingHidden, h = n - MainPerformerAlbumCount; shown when n > 0): "1 hidden album" / "N hidden albums" (all hidden), "1 album", "N albums (including 1 hidden album)", "N albums", "N albums (including H hidden albums)"; and "1 composition" / "N compositions" (WorkCount > 0). Compositions: "Merge compositions", "Select a primary composition", "Once the merge is completed, all performances below will be redirected to the primary composition. The merge can be reversed at any time in library settings."; each row has the image, the title, "1 recording" / "N recordings" (PerformanceCountIncludingHidden with Show hidden, else PerformanceCount), and the labels "Period", "Date", "Form", "For" (instrumentation) with their values.

Clicking a row is the choice: `mergeCommit {primary: <that row's oid>}` sends `Library::EditPerformerMappings(PerformerMappingEdit{AddMappings: [PerformerMapping{SourcePerformer, TargetPerformer: primary}]})` / `Library::EditWorkMappings(WorkMappingEdit{AddMappings: [WorkMapping{SourceWork, TargetWork: primary}]})`, one mapping per other item, duplicates dropped; `mergeInfo` then becomes `{merged: true|false}`. A merge is undone in Roon's Settings > Library (unmerge settings; not in Loom yet).

### The multi editor

`editLoad {kind: "track"|"album", oids}` with two or more items is Roon's multi editor (`dialog_edit_tracks` / `dialog_edit_albums`): one item opens the single editor (as `editLoad {kind, oid}`), 2 to 999 the multi editor, 1000 or more only the metadata preferences and the Options tab (Roon opens straight on "Options"). Reads: `Library::GetTrackEditInfo(IEnumerable<TrackBase>)`; albums `Library::GetMultiAlbumEditInfo(AlbumEditInfoParameters{Albums, LanguagePreferences})` when the Core has `SupportsGetAlbumEditInfoV2`, else `Library::GetAlbumEditInfo(IEnumerable<AlbumBase>)`.

```
editInfo { kind, oids, count, multi: true, mode: "multi"|"many", title: "Edit tracks"|"Edit albums", header: {title: "N tracks"},
           loading, failed?, page?: "Options",
           fields: {<key>: {mixed, value}, ...},            // mode "multi"
           importDate?: {fromCreation, fromModification} }  // tracks: some file has that time
tracks: mediaNumber (int), live, pick, explicit, hidden (bool), performanceLocation (string),
        performanceStartDate, performanceEndDate ("YYYY[-MM[-DD]]")
albums: version, performedBy, country (string), originalReleaseDate, releaseDate, recordingStartDate, recordingEndDate (date),
        compilation, live, bootleg, pick, explicit, hidden (bool),
        genres, labels: {values (every album's, for reference), adds: [], removes: []}
```

`mixed` is Roon's "Mixed" (the items differ; a bool? without a value counts as mixed). `editSave {kind, oids, fields, prefs?, importDate?}` writes what the user set. A field goes out when it changed and isn't mixed any more (Roon's `Multi*EditUnit.Save`): optional fields as ClearEdits + ClearBaseValue + EditValue (an empty string or date clears), `performedBy` and `mediaNumber` (required units) as EditValue, `genres` / `labels` as `{adds, removes}` (AddValues / RemoveValues only, unlike the single editor). `importDate: "creation"|"modification"` sets the import date from the files ("Set from file creation date" / "Set from file modification date"). `prefs` is the "Metadata preference" panel for all items (Roon's `Many*Edit`): `{<key>: "meta"|"file"}` sets that field's PreferLocalValue on every item; tracks: title, mediaNumber, trackNumber, live, performanceLocation, performanceStartDate, performanceEndDate; albums: title, performedBy, originalReleaseDate, releaseDate, compilation, labels, country, productCode, catalogNumber. Saving sends `Library::Edit` per 100 tracks / 10 albums (the fields first, then the preferences) and reloads the editor. The Options tab is the single editor's: Hide / Unhide, Rescan, Re-identify, Re-analyze (`libHide` / `libReScan` / `libReIdentify` / `libReAnalyze {kind, oids}`) and "Delete tracks" / "Delete albums" (`previewDelete {kind, oids}`). Roon's texts: "Edit tracks" / "Edit track", "Edit albums", "Mixed", "(blank)", "No value set", "Track options", "Album options", "Set preference for ", "Set from file creation date", "Set from file modification date", "Are you sure you want to leave without saving your changes?".

Not ported (Roon's editors have them, loomd2 doesn't): credits, main performers, album type, performance grouping, the import date as a typed value, cover images, "Merge albums" (the albumizer), "Group tracks" / "Fix track grouping".

### Props and roles for the Qt frontends

`selectionBar` and `mergeInfo` are RoonController properties (`src/core`), like `albumImages` and `queueParts`: loomd2 only, not in the snapshot until first used. The queue row model has the roles `viewParts` and `partCount` (a queue row's "View parts...").

## Library browsers (parity batch 4)

docs/roon-parity.md "Prioritised gap list", batch 4. loomd2 only; every new prop is unseeded (absent until first set).

**Type-to-jump and the scroll bubble.** `page` is a browser (`albums`, `artists`, `composers`, `tracks`, `works`, `history`) or `folder` (the open folder's items).
- `browserSections {page}` -> prop `browserSections {page, jumpType, dateBubble, sections: [{label, shortLabel, count, start}]}`: the running query's `Sections` (`VirtualQuery.Sections`, `DataList<VirtualQuerySection>`), what Roon's scroll bubble and ruler draw (dynamiclist.broo), with each section's first row (`start`). `dateBubble` is Roon's `$dynamiclist_usedatestylefontforbubble` (the date sorts). Ask again after a sort or view change.
- `browserAlphaNav {page, prefix}` -> prop `browserAlphaNav {page, prefix, chars: [{char, count}], empty, status}`: the `alpha_nav` strip, `Virtual*Query::AlphaNavNextChars(IList<IList<char>>)` with Roon's `AlphaNavPrefix` (the text lower-cased, one list of one UTF-16 unit per character). `empty` is "No suggestions available" when nothing follows.
- `browserAlphaNavJump {page, prefix}` (a letter path of the strip, `AlphaNavIndexOf`) and `browserJump {page, text}` (typed text) -> prop `browserJump {page, text, index, status}`; `index` -1 = nothing to jump to. `browserJump` follows Roon's `VirtualBrowser.JumpTo` by the sort's jump type (`jumpType`, from `AlbumFocus` / `PerformerFocus` / `TrackFocus` / `WorkFocus` / `HistoryFocus.JumpType`): `string` (and WorkFocus' `number`, the Recordings sort) -> `AlphaIndexOf(text, FirstPrefixMatch)`; `date` -> the text normalised to `yyyy/MM` ("199" -> "1990/01", "1990/5" -> "1990/05"), `AlphaIndexOf(.., FirstGreaterThanOrEqual)`; `numeric` -> `NumericIndexOf(int)`; `timelength` -> "m:ss" or seconds, `NumericIndexOf`; `none` (Random, and Compositions by Form, which Roon's WorkFocus doesn't know) answers `{index: -1, status: "cannotJump", title: "Can't jump", message: "You can't quick jump using this sort method."}` without a Core call (Roon's `library.cannot_quick_jump`). Invalid text for the jump type answers `status: "invalid"`, as Roon ignores it.

**Sorts.** `sortOptionsAll.tracks` gains `track_number` ("Track number", `TrackOrdering.TrackNumber`), `format` ("Format", `Format`) and `random` ("Random", `Random`, with a seed like the albums' Random); `sortOptionsAll.works` gains `recordings` ("Recordings", `WorkOrdering.PerformanceCount`, starts descending). Roon's header clicks on the Tracks table don't sort by track number; the mini-focus editor's "Sort by" does.

**Compositions.** `browserViews.works.classical` (set through `browserView {page: "works", view}`) sends `WorkQueryCriteria.RequireHasClassicalComposer`: Roon's "My Classical Compositions" / "My Compositions" switch (`workbrowser_classical_toggle`; link texts "Show all compositions" and "Show Only classical compositions", sic).

**Focus panels.** Column sets and titles as Roon's panels have them (headers from the generic list at focus.broo:785); every column has `empty`, Roon's line when it has no values ("No Storage locations", "No Countries", ...; "Nothing to show" under Other; "None available" for Format, Sample rate, Bit depth, Channel layout).
- Albums: `decade` (Release date) carries `years: [{year, count}]` (menu_focus_year's histogram, `AlbumQueryInfo.Years`); `added` carries `days: [{date, count}]` (menu_focus_added's heat map, `ImportDate`); `samplerate` carries `bitrate {min, max, applied?}` (the lossy bitrates in view, kbps, and the applied limits); a `tags` column (`Tags` histogram, View more through `focusMore {column: "tags"}` = `AlbumQueryInfo::GetTags`). New filter columns: `tags` (`RequireTags` / `ExcludeTags`, the TagLite oid) and `bitrate` (`{column: "bitrate", min, max}` -> `MinLossyBitRate` / `MaxLossyBitRate`).
- Tracks: Roon's set (no Most played, Rating or Labels); Other is MQA, Live, Picks (`IsPick`), Lyrics (`HasLyrics`); the inspector is Exportable, Banned (in library), Identified, Corrupt, Available (`IsAvailable`; Roon shows it when the Core has smart playlists); `tags` and `bitrate` as Albums.
- Artists: Countries, Genres, Performer type, Storage locations, `albumcount` (title "Album count") and `flags` ("Has genres", "Export supported", "Banned (in library)"), Tags. Composers: Periods, Countries, Birth places, Death places, Genres, Storage locations, `flags` ("Export supported", "Banned (in library)"), Tags. Compositions: Periods, Instrumentations, Forms, Composers, Storage locations, `performancecount` ("Recording count"), `flags` ("Banned (in library)" -> `IsBanned`), Tags. The range columns and `flags` carry `group: "Inspector"` (Roon draws them under one "Inspector" header). Roon's mini-focus dialog order for Albums is: Format, Sample rate, Bit depth, Channel layout, Most played, Played in the last, Rating, Added in the last, Release date, Genres, Album type, Other, Performers, Composers, Production, Labels, Storage locations, the inspectors, Tags; a frontend reorders by `id`. Columns with a View more list carry `dialogTitle`, the list dialog's heading (focus_list): "Genres", "Composers", "Performers", "Production", "Labels", "Storage locations", "Countries", "Birth/formed places", "Death/disbanded places", "Periods", "Forms", "Instrumentations", "Focus on tags", and "Format", "Sample rate", "Bit depth", "Channels", "Year", "Import date" for the quality, year and import-date dialogs.
- The genre tree of the genres dialog (`focus_genres.expand_arrow`): `genreTree {name}` -> prop `genreTree {name, status, subgenres: [{name, albums, artists, subgenreCount, expandable}]}` (`Library::GetGenre(GetGenreParameters, name).Subgenres`).

**Genre page.** `openGenre` also fills `genre.topComposers` (`GetOneBoxGenreTopComposers`, person rows) and `genre.worksByForm: [{form, title, works}]` (`GetOneBoxGenreWorksByForm`; "Notable compositions" when the form is empty).

**Smart playlists.** `smartPlaylistFocus {oid}` -> prop `smartPlaylistFocus {oid, kind: album | track, name, criteria}` (the playlist's own `AlbumCriteria` / `TrackCriteria` members, for the summary chips and "Edit Focus"). `updateSmartPlaylist {oid, page: albums | tracks}` saves the open browser's criteria (focus, filter, heart and sort) into the playlist: `Playlists::UpdatePlaylist(Playlist, PlaylistParameters{AlbumCriteria | TrackCriteria})` (brooexposure_Playlists.method_update_smart_playlist; only with `SupportsSmartPlaylistsV2`), then reopens it. `createSmartPlaylist` already sends the view's sort inside the criteria (`Ordering`).

**Playlist folders.** `playlistFolderMove {folder, destination}` (folder ids hex, `""` = the root) is `Playlists::MoveFolder` (dialog_move_folders "Move here"; refused when the destination is the folder itself or inside it, Roon's `$can_move`). `copyPlaylistToFolder {oid, name?, folder?}` is the folder browser's "Copy here": `CreatePlaylistFromPlaylist(profile, name, null, false, playlist)` then `MovePlaylist` into the folder.

**Folder page.** `folderHeart {state: favorite | ban | none}`: `Library::FavoriteOrBan(Sooid, Folder, state)` on the open folder (a click favourites, a double tap bans: `set_banned:common-folder-browser`); `folderInfo.banned` is the ban state next to `favorite`. `list:folderItems` track rows add `favorite`, `banned`, `isLive`, `available`, `corrupt`, `hasLyrics`, `hasLrc`; auxiliary files add `auxFileId` and `auxType` (image | document: "Open file" and the image viewer open `<artBase>/auxfile/<auxFileId>`); skipped files add `reason` (the Core's key) and `reasonText`, Roon's red line: "I/O failure", "File is corrupt", "File not found", "External decoder failed", "Unexpected error", "Audio stream format not supported", "Tag extraction failed", "Unreadable playlist file", "Unreadable image file", "File type not supported".

**My Tracks rows.** `library:tracks` rows add the row marks and heart: `available` ("Unavailable" when false), `corrupt`, `isLive`, `hasLyrics`, `hasLrc`, `favorite`, `banned`, `listenLater` and `service` (TIDAL | Qobuz | KKBOX | nugs, "" = "Local": the source icon).

## Home (parity batch 5)

- Where the Core has them, Home asks `GetRecentsv2(Profile, type, name languages)` (`SupportsGetRecentsv2`) and `GetNewReleasesForYouLocalized(Sooid, editorial sources joined with ",")` (`SupportsGetNewReleasesForYouLocalized`) instead of the plain calls, as Roon's `method_get_recents` / `method_get_new_releases_for_you` do; it adds `GetOneBoxGenresForYou` (`SupportsOneBoxGenresForYou`) and `GetOneBoxRecommendedPerformers(Sooid, cb, name languages)` (`SupportsOneBoxRecommendedPerformers`).
- `home.recents {played, added}`: every `RecentItem` kind, newest first: `kind` album | show | track | artist | work | playlist | tag | station | genre (the usual row of each), plus `recentType` (play | radio | add_to_library), `dataType`, `recentId`, `time` (ISO, for Roon's relative "when") and `count`. The older `recentPlayed` / `recentAdded` stay as they were.
- `home.radio {tab, recent, local, recentHeading, localHeading}`: the Radio card. `recent` is the recently played stations (the recents' channels), `local` the popular local ones; `tab` is "Recent" when there are recent ones, else "Local" (Roon's default); headings "Recently played stations" and "Popular local stations".
- `home.dailyPicksBoxes`: the whole `DailyPicksBox`: `{id, oneBoxType, itemType, reason, date, albums (the full list, each with releaseDays), displayAlbums, performers, tracks, genres, displayArtists, seedAlbum?, seedPerformer?, releaseLine?, viewAllTitle}`. `oneBoxType` picks Roon's template (`album_with_albums`, `new_release`, `performer_with_performers`, `performer_with_albums`, `album_with_performers`); `releaseLine` is "New release today" / "New release 1 day ago" / "New release N days ago" for `new_release` boxes; `viewAllTitle` is "Your Daily Picks (N)" (the view-all page's title; its grid is `albums`). Which `Reason` gets which of Roon's "Because you ..." lines is not readable: frontends show the Core's `reason`. The Home reloads itself at the next local midnight (one single-shot timer per load; Roon's `dp_last_day` rollover).
- `home.stats7.genresDonut: [{title, minutes, isOther?}]`: the donut with Roon's "Other" slice (the first five genres, the rest folded; the limit of `profile_stats_limit_genres` is inferred). `home.stats7.isProfileEmpty` (Roon hides the cards). `home.stats7.albums` rows carry `formatLine` (`AlbumFormat.FormatString`, "FLAC 44/16") and `inLibrary`.
- `home.genresForYou: [{name, oid, image, performers}]` ("Genres for you", a tile opens the genre page) and `home.recommendedArtists: [person rows + touchstones, subtitle "If you like A, B, and C"]` ("Recommended artists").
- `listeningDetails {first, last, tab?}` -> prop `listeningDetails {first, last, tab, loading, status, timeSpanType, header, range, firstDay, lastDay, genres, performers, albums, maxPerformer, maxAlbum}`: dialog_profile_listening_details for a span of the calendar (`ProfileListening::GetDetails(firstdayidx, lastdayidx)` on Home's `GetProfileListening` answer; the indexes are positions in `home.listening.weeks[*].days`, oldest first). `header` is "Since " + date / the date / "Week of " + date by `TimeSpanType`; rows carry `minutes`. `listeningDetailsClear` closes it.
- "Dismiss from this list" (item menu #31): `itemMenu` with `hint.dismissList` = the recommendation list the album is shown in offers it for albums. The Core's lists: `NewReleasesForYou` (Home), `GenreNewReleases`, `PerformerNewReleases`, `AlbumNewReleases`, `PerformerRecommendedAlbums`, `PerformerLatestAlbums`, `PerformerAppearsOnAlbums`. The entry calls `dismissRecommendations {list, oids}`: `Library::DismissRecommendations(rectype, albums)`. The Core keeps an album out of that list for 180 days (`Database.DismissRecommendation(..., Now + 180 days)`) and only takes albums.
- `discover` shelf rows carry `caption`, the box's line in Roon's words: "Featured Artist" (mainPerformers), "Featured Performer" (collaborators), "Featured Composition" (works), "You’ve been listening to a lot of <style>, try this", "Blast from your past", "Released This Week in <year>" / "Released This Month in <year>", "Added Today" / "Added Yesterday" / "Added N days ago" (with `daysAgo`), "Released <short date>", "<decade>s" (decades), "Hot Track", "Featured Collaboration", and "Genre" for the genre boxes with `genreTitle` (the genre, or "<decade>s <genre>").
- History rows (`library:history`) carry `playedAt` (ISO, for Roon's "Just now" / "N minutes ago" / ... "Played" column), `secondsPlayed`, `playedText` ("x% / m:ss": the share of the length played and the length; "m:ss / n/a" without a length), `fromRadio` (`IsFromSwim`), `fromMix`, `isLive`, `available`, `corrupt`, `hasLyrics`, `hasLrc`.

## Detail pages (parity batch 6)

**Load states.** `album`, `artist` and `work` carry `status` (InProgress, Loaded, NotFound, NetworkError, NotLoggedIn, Deleted, Error) and `statusText`, Roon's words: album "Loading album..." / "This album was not found." / "There was a Network error in accessing this album. Please check your internet and try again." / "Album unavailable. Check your Internet connection or your streaming services settings." / "Unexpected error loading album. Please try again later. (<status>)" (shows: "show" for "album"; "Show unavailable. ..."); artist "Loading artist..." / "This performer was not found" / "There was a Network error in accessing this performer. Please check your internet and try again" / "Performer unavailable. ..." / "Unexpected error loading artist. Please try again later. (<status>)"; work "Loading composition..." / "This composition was not found" / "There was a Network error in accessing this work. ..." / "This composition was not found." (not logged in) / "Unexpected error loading work. Please try again later. (<status>)".

**Album page.** `album` adds: `version`, `releaseDate`, `originalReleaseDate`, `recordingStartDate`, `recordingEndDate` (words: "5 December 2022", "December 2022" or "2022"), `catalogNumber`, `productCode`, `country`, `labels`, `explicit`, `identified` ("Unidentified" when false), `available`, `isLive`, `isBootleg`, `isCompilation`, `isShow`, `isVariousArtists`, `type`, `typeLine` (Roon's "Type" row: Show, Single, Soundtrack, EP, Other, then Live, Bootleg, Compilation, joined ", "), `loudnessRange` (raw, for "Dynamic range"), `source` (local | tidal | qobuz | kkbox | nugs), `banned`, `listenLater`, `inLibrary`, `missingTracks` and `completeAlbum: [{service, id, text}]` ("View complete album on TIDAL / Qobuz / KKBOX"; `openStreamingAlbum {service, id}` opens it for TIDAL and Qobuz: `Tidal::GetAlbum` / `Qobuz::GetAlbum(long)`), `imageCount` ("N Images") and `documents: [{id, auxFileId, url, title, subtitle, fileName, relativePath}]` ("1 PDF" / "N PDFs" and popup_document_picker; `url` is the Core's /auxfile/<id>, the "Open file" target). `discHeaders[n]` add `image` (the disc cover: dialog_disc_cover), `date`, `year`, `memberAlbumKey`, `memberAlbumTitle`, `memberAlbumArtist` (a disc that is an album of its own: "Other versions" opens that album's versions). Track rows add `librettistsBy`, `conductedBy`, `ensembles` ([{key, oid, name}]), `location`, `performanceDate`, `performanceEndDate`, `isLive`, `explicit`, `hasLyrics`, `hasLrc`, `available`, `playable`, `corrupt`, `banned`, `listenLater`, `source`, `kbps` (lossy), `sectionName`, `partName`. New sections under the track list: `moreFromCollaborators {people, albums}` (`GetOneBoxAlbumMoreFromCollaborators`) and `similarPerformers` (`GetOneBoxAlbumSimilarPerformers`). Every Roon text (`reviews`, `bioSources`, work `texts`) entry carries `language`, `sourceId` (`<source>:<language>`, Roon's text picker) and `mentions: [{kind: artist | album, key, name}]` ("Mentioned in this review", from the text's [[id|name]] links; artists and albums apart by the id's type byte).
- `albumAction` gains `ban` / `unban` (`FavoriteOrBan(Sooid, AlbumBase, Ban | None)`), `removeListenLater` (`SetListenLaterState(.., None)`) and `addLibrary` (`Library::AddToLibrary(Profile, AlbumBase)`, "Add to Library").
- Track credits (`trackAction {action: "credits"}`): `trackSheet.credits` rows add `oid`, `type` and `section` ("Composers and performers" or "Production"); the sheet adds `albumKey`, `albumTitle`, `mainPerformers` and `releaseInformation: [{role, name, label?}]` (the album's labels, and its country, product code and catalog number when it is the open album page; a `label` row opens the album browser with the label Focus, Roon's DT-28). Lyrics sheets add `author`, `publisher`, `byline` ("-" author " (" publisher ")"), `licensedBy` ("Lyrics Licensed & Provided by LyricFind") and `licenseUrl`. The file info sheet adds `file` (below).
- `file` (dialog_extended_track_info, from `GetExtendedTrackInfo`): `{source, inLibrary, viewOnServiceUrl, path, localPath, directory, format, formatText, sampleRate, bitsPerSample, channels, bitrate, mqaSampleRate, lossless, corrupt, loudnessRange, created, modified, added, volumeLeveling {label, trackGainDb, albumGainDb, trackPeakDb, albumPeakDb}, fileTags: [{key, value}], comment}`. `volumeLeveling.label` is Roon's "Volume leveling (file tags)" / "(legacy Roon analyzer)" / "(R128)" by the data's source.

**Now Playing.** While `nowPlayingDetails` is on, prop `nowPlayingFile` follows the playing track: `{trackKey, source, isLive, albumKey, isShow, albumInLibrary ("In my library"), showDate, showLocation ("<date> · <location>" for shows), file (as above: the format line, bitrate, MQA, "CORRUPT", dynamic range), performers: [{key, oid, name, photo, avatar}] (the Artist photo page's images), credits: [{key, oid, name, role, type, section}] (the Credits page), discNumber, discImage (the Disc art page), album (the Review page's metadata block: the album fields above plus rating, profileRating, isPick, isDuplicate, lengthSeconds, added, documents), releaseInformation: [{label, value}]}`. `nowPlayingFile {}` (the call) asks again.

**Artist page.** `artist` (and `nowPlayingArtist`) add `relatives: [{field, heading, people}]` (Roon's "Married to", "Grandchild of", "Grandparent of", "Parent of", "Child of", "Sibling of", "Relative of", "Studied with", "Member of", "Members of <name>") and `related: [{field, heading, people}]` (the related artists view-all: "Influences" (`Influenced`), "Followers" (`Followed`), "Collaborated with <name>", "Associated with <name>", "Studied with <name>", "<name> conducted", "<name> founded", "<name> founders"; which list feeds Influences vs Followers is by Roon's order, inferred). New one-boxes: `heyday {title "In their prime", startYear, endYear, subtitle, albums}` (`GetOneBoxHeydayAlbums`), `alsoFrom {location, groupsOnly, title "Groups formed in <place>" | "Artists born in <place>", people}` (`GetOneBoxPerformerAlsoFrom`), `featuredCollaboration {people, tracks}` (`GetOneBoxPerformerFeaturedCollaboration`), `coveredPerformer {title "Performing the music of <name>", performer, tracks}` (`GetOneBoxPerformerFeaturedCoveredPerformer`). The view-all pages are these lists (and the existing `popularTracks` / `libraryTracks`: "Popular tracks by" / "Top tracks in my library by" + name).
- `artistPicker {filter}` -> prop `artistPicker {filter, loading, rows}` (popup_artist_picker: `Library::GetPerformersByKeyNameMatchRequest`); `artistPickerClear`.

**Composition page.** `work` adds `topConductors` and `topEnsembles` (`GetOneBoxWorkTopConductors` / `GetOneBoxWorkTopEnsembles(WorkLite, Sooid)`), `parts: [{title, role, firstLine, sequence, alternate, section}]` (`Work.Parts`) and `tags: [{key, oid, name}]` (`work_detail.tag_link.tag`).

**Mix page.** `openMix {oid}` (a Home `mixes` row's oid) -> prop `mix {oid, loading, status, kind: performer | genre, subject, label "Daily Mix", title "<subject> Mix", saveName "Daily Mix: <subject>", touchstones, images, image, trackCount, lengthSeconds, counts ("N tracks"), error?, itemsError?}` (`Library::GetMix(MixId, cb, name languages)` then `Mix::GetItems`) and `list:mixItems` (one track row per MixItem: `index`, `mixItemOid`, `parts` and `trailing` "N parts" for multi-part performances, plus the track row marks above). Errors: "There was an error loading your mix." and "There was an error loading your mix's tracks (<status>).". `mixClear` closes it. `saveMix {oid, name, folder?}` is popup_save_mix: `Mix::GetItems`, `CreatePlaylistFromMediaIds(name)`, then `MovePlaylist` into the folder; `mix.saveError` is "Enter a valid name" or "There was an Unexpected error: <status>". Playing it is the existing `playHome {kind: "mix", oid}`.

**Playlist page.** `playlistExtras {oid}` -> prop `playlistExtras {oid, hasCustomCover, cover, supportsCover, supportsImprover, supportsSmart, readOnly, readOnlyNote, type, folder: {id, oid, name, roonFolder} | null (the root)}` (`Playlists::GetPlaylistFolder(PlaylistFolderId)`; `readOnlyNote` is Roon's "You can't make changes to iTunes / TIDAL / Qobuz playlists." or "... because it comes from an external source." + " To edit this playlist, you can make a copy of it first."), and for Roon's curated playlists (`editorial`, PlaylistType RoonEditorial) `description`, `externalLink` ("more info"), `curatedBy` and `genres` (the genre chips).

**Tag page.** `tagInfo` adds `sampleImages` (up to four image keys of `Tag.SampleImages`: the header mosaic) and `countsText` (the subtitle: "N albums, N artists, N composers, N tracks, N compositions, N genres, N tags, N playlists", non-zero ones only). Every browser's Focus has a `tags` column now, so "View all albums / tracks / artists / composers / compositions" opens the browser with the tag as a Focus value (`{column: "tags", id: <tag oid>}`).
- `playlistCover {oid, path}` sets the image (`Images::AddImage(bytes of the file)` then `UpdatePlaylist(PlaylistParameters{CoverImageId})`), `playlistCover {oid, remove: true}` clears it (`ClearCoverImage`); `playlistExtras.coverResult` is CoverOk | CoverInvalidImage | CoverFailed and `coverError` Roon's "That image couldn't be used. Please choose a PNG or JPEG file." / "Couldn't save changes. Please try again.".
- `clonePlaylistToLocal {oid}` ("Save a local copy": `CreatePlaylistFromPlaylist(profile, pl.Name, null, false, pl)`; a Duplicate answer means it exists already), then opens the copy.
- `playlistImproverItems {oid}` -> prop `playlistImproverItems {oid, loading, items: [{id, improver, improverOid, label, index, playlistItemId, old, new}]}` (the improver overlay; `label` "Missing track found", "Upgrade quality", "Duplicate track will be removed", "Matched to library"), after `loadPlaylistImprover`. `commitImprovements {oid, items: [ids]}` is "Save N improvements": `PlaylistImprover::CommitImprovements` per improver with its chosen items.
- `checkPlaylistDuplicates {playlist, kind: media | performers | composers | performances | playlists, oids}` (track ids for `media`) -> prop `playlistDuplicates {playlist, name, status, total, duplicates, source, title?, text?, detail?}` (`Playlists::CheckDuplicate`); with duplicates: `title` "Duplicate track found" / "Duplicate tracks found", `text` Roon's sentence (which case gets which is inferred from the counts and `DuplicateSource`), `detail` "including 1 duplicate" / "including N duplicates". `clearPlaylistDuplicates`.
