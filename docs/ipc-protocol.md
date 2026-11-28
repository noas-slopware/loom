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

