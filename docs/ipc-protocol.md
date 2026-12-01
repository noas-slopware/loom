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
- `open`: `{ "cmd": "open", "raise": true, "zone": "...", "page": "...", "album": "...", "artist": "...", "search": "..." }`. Goes to every connected `ui` client as an `open` event. With none connected, `loomd` starts a frontend (the one that said hello last, else `loom-kirigami` on KDE or `loom-gtk` on GNOME, else the first installed of `loom`, `loom-kirigami`, `loom-gtk`) and sends it the latest request as an `open` event right after its snapshot. A request older than 60 s is dropped.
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

`prefs` names. Bool: `showHidden`, `albumFormat`, `albumLoudness`, `albumCompilation`, `albumExplicit`, `albumTidal`, `albumInLibrary`, `allowMoreCovers`, `libraryCounts`, `onlyCompletePerformances`, `folderArt`, `showScrollToTop`. String: `albumDates` (`"original"` \| `"release"`), `artistSort` (`"first"` \| `"last"`), `composerSort` (`"last"` \| `"first"`), `compilationSort` (`"title"` \| `"various"`). Changing one reruns the library queries in `loomd`.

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

`call previewDelete {kind, oid}` (album menus may pass a grid album) -> prop `deletePreview {open, kind, oid, title, items:[{index, action, selectable, selected, title, album, reason}], counts{local, tidal, qobuz, kkbox, blocked}, count, summary}`. `summary` holds Roon's lines ("N files will be deleted from your hard drive", "N tracks will be removed from your TIDAL Favorites", ... or "No items selected. View items to view unselected items."). "View items": tick rows, `call setDeleteSelection {indexes}`. "Permanently delete" -> second dialog "Are you sure you want to delete these tracks?" with the "This action cannot be undone." checkbox (unticked: "Please confirm that you understand this action.") -> `call confirmDelete`. Result prop `deleteResult {ok, failed:[{title, status, reason}]}`; when `failed` is not empty show "Some tracks were not deleted" with the rows. Closing any step: `call clearDeletePreview` (loomd then drops the pending list).
