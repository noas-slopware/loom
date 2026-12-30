# Loom IPC Protocol v1

`loomd` is a headless, Qt-free Roon backend daemon (`libsystemd` `sd-event` / `sd-bus`, `nlohmann-json`, OpenSSL, TagLib, image libraries, and optional `libraat-endpoint.so`; no Qt/GUI/Wayland dependencies). Frontends (DMS M3E, GTK4/libadwaita, Kirigami Plasma/PlaMo, TUI `loom-tui`, CLI `loom`, DMS Roon bridge) connect to `loomd` over a user-private Unix domain socket.

## Transport
- **Socket path:** `/tmp/codes.noa.Loomd-<uid>` (overridable via `LOOM_DAEMON_SOCKET` or `--socket <name>`).
- **Framing:** UTF-8 newline-delimited JSON (`\n` terminated, one JSON object per line).
- **Permissions:** `0700` on the Unix domain socket (owner-only).

## Handshake
Client sends:
```json
{"v": 1, "cmd": "hello", "client": "loom-gtk", "role": "ui", "subscribe": "full"}
```
- `role`: `"ui"` (receives `open` deep-link events), `"bridge"`, or `"cli"`.
- `subscribe`: `"full"` (full state + models + lyrics + position) or `"mini"` (lightweight now-playing/DSP state for `dms-plugin-roon`).

Daemon replies:
```json
{"v": 1, "event": "hello", "version": "0.1.0", "protocol": 1, "apiLevel": 4}
```
followed immediately by a `snapshot` (for `"full"`) or `state` (for `"mini"`).

`apiLevel` (src/base/ApiLevel.h `kApiLevel`) rises whenever this document gains calls, props or fields a frontend relies
on; `protocol` only changes when the wire format itself does. A frontend built for a higher level than the loomd it
reaches (a loomd without `apiLevel` counts as 1) warns: "loomd is older than this app expects. Update loomd and restart
it." with both levels. Level 2: everything in this document as of 2026-12-02.
Level 4: [Newer Core features](#newer-core-features-loomd2) as well.

An upgrade replaces loomd's file on disk while the loomd a frontend started keeps running (it outlives its clients), so
the old program would keep serving the new frontends until logout. A frontend that may start the user's own loomd (the
default socket; the GTK and Qt frontends and the TUI, not the one-shot CLI) checks its peer when it connects
(src/base/PeerExe.h: SO_PEERCRED, then `/proc/<pid>/exe` against the file at that path). When that file was replaced or
is gone, it starts the installed loomd with `--replace`, which sends the running one `quit`, waits for it to exit (a pidfd,
at most 15 s) and takes over its socket; the frontend reconnects to it.
A window left open through an upgrade never says hello again, so the frontends with a window check once more whenever it comes
to the front. Then nothing is replaced while a zone plays; the next time does it.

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
- `call`: `{ "cmd": "call", "method": "<name>", "args": { ... } }` (e.g. `playpause`, `next`, `previous`, `seek`, `volume`, `mute`, `openAlbum`, `openArtist`, `search`, `playAlbum`, etc.)
- `setProp`: `{ "cmd": "setProp", "name": "currentZoneId" | "autoApproveExtensions" | "manualCoreHost" | "tagsView" | "albumsView" | "folderView", "value": ... }`
- `setSetting` (a `call`): `{ "cmd": "call", "method": "setSetting", "args": { "key": "showTrackNumbers", "value": true } }`. Changes one UI setting in `loomd` (see [Settings](#settings)); the new value comes back to every `full` client as a `props` diff.
- `setPref` (a `call`): `{ "method": "setPref", "args": { "key": "showHidden", "value": true } }`, the older form of `setSetting` with key `prefs.<name>` (no type check).
- `chooseSort` (a `call`): `{ "method": "chooseSort", "args": { "page": "albums", "key": "title" } }`. Picks a sort option; choosing the selected one flips it, `random` reshuffles. The result is the `sorts` prop.
- `clearTrackSheet`, `clearDeletePreview` (calls, no args): reset the `trackSheet` / `deletePreview` props to `{}` in `loomd`. Send one when the sheet or dialog closes: the daemon keeps a single copy, and opening the same sheet again only reaches the frontends if the prop changed in between. `snapshot` always resets transient `trackSheet` and `trackMenu` to `{}` for newly connected clients, and `loomd` also clears them when the last client disconnects.
- `fetchRows`: `{ "cmd": "fetchRows", "id": "albums", "start": 200, "count": 100 }`
- `open`: `{ "cmd": "open", "raise": true, "zone": "...", "page": "...", "album": "...", "artist": "...", "search": "..." }`. Goes to every connected `ui` client as an `open` event. With none connected, `loomd` starts a frontend (the one that said hello last, else `loom-kirigami` on KDE or `loom-gtk` on GNOME, else the first installed of `loom-dms`, `loom-kirigami`, `loom-gtk`) and sends it the latest request as an `open` event right after its snapshot. A request older than 60 s is dropped.
- `quit`: `{ "cmd": "quit" }` (stops `loomd`)

## Model IDs
- Top-level: `queue`, `albums`, `artists`, `recent`, `dailyPicks`, `playlists`, `railPlaylists`
- Library browsers: `library:tracks`, `library:composers`, `library:works`, `library:history`
- Named lists: `list:<name>` (e.g. `list:tags`, `list:tagItems`, `list:genres`, `list:listenlater`, `list:folderItems`, `list:playlist`)
- Streaming shelves: `shelf:<key>` (e.g. `shelf:tidal/GetNewAlbums`)

## Settings

The UI settings live in `loomd`'s INI config (`~/.config/noa.codes/Loom.conf`, migrated from `~/.config/noa.codes/DuxRoon.conf`). Every one is a prop (present in `snapshot` and in `props` diffs when it changes) and is changed with `call setSetting {key, value}`. `key` is the prop name. `loomd` checks the type, stores the value, and pushes the diff to all clients, the sender included. There is no reply: a rejected call (unknown key, wrong type, bad enum value) is logged by `loomd` and the current value is sent back as a `props` diff.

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
| `autoApproveExtensions` | bool | Auto-approve the DMS plugin's extension (and that of a Loom older than 1.0.0-beta.8). Default true. |
| `composerCredits` | `"less"` \| `"default"` \| `"more"` \| `"always"` | Roon's "Show composer credits". |
| `homeStatsPeriod` | `"week"` \| `"month"` \| `"year"` \| `"alltime"` | Home "What you've been listening to". Reloads the stats. |
| `manualCoreHost` | string | Host of a Core that discovery does not find; `""` clears it. The prop shows `LOOM_CORE_HOST` / `DUXROON_CORE_HOST` when set. |
| `nowPlayingPages` | `[{type, bg, checked}]` | Roon's `nowplaying_pages_v2` list, in order. Types: `Nowplaying`, `Lyrics`, `Clean`, `Composition`, `Review`, `Bio`, `Credits`. `type` is required; `bg` may be null. Send the whole list. |
| `nameLanguages` | `[{tag, native, enabled}]` | Languages for artist names, in order. Send the whole list. |
| `editorialList` | `[{name, source, enabled}]` | Editorial sources in order; `source` is `"Wikipedia:ko"`, `"Rovi-albums:en"`, ... Send the whole list. |
| `subgenreOrder` | `{order: "albums" \| "name", ascending: bool}` | Genre page's Subgenres sort. Both fields required. |
| `folderView` | `{columns: [string], sort: int, direction: int}` | Folder table: visible columns (FolderItemOrdering names), sort column (0..13), direction (0 the column's own, 1 up, 2 down). Any subset is a patch. The prop also carries `defaultColumns` (read-only). |
| `playlistsSort`, `railPlaylistsSort` | `{key: "name" \| "tracks" \| "length" \| "modified", ascending: bool}` | My Playlists page and the rail's list. `setSetting` takes `ascending` optionally; without it the key's own direction applies (name up, the rest down). It sets, it never flips. |
| `playActions` | see [Play actions](#play-actions) | Settings > Play actions. `setSetting` takes `{id, items}` or a list of them. |
| `radioPopups` | `{hideRadioPopup: bool, hideDisablePopup: bool, count: int}` | Roon Radio's "coming up" popups (Roon's `hide_radio_popup`, `hide_disable_popup`, `radio_popup_count`); `setSetting` takes any subset. See [Roon Radio and the queue](#roon-radio-and-the-queue). |
| `prefs` | `{<name>: bool \| string}` | Roon's General prefs, see below. |
| `prefs.<name>` (`setSetting` only) | bool or string, per name | One entry of `prefs`. `setSetting {key: "prefs"}` with an object value takes several at once. |

`prefs` names. Bool: `showHidden`, `albumFormat`, `albumLoudness`, `albumCompilation`, `albumExplicit`, `albumTidal`, `albumInLibrary`, `allowMoreCovers`, `libraryCounts`, `onlyCompletePerformances`, `folderArt`, `showScrollToTop`, `albumPick`, `albumRating`, `albumListenLater`, `albumFavorite`, `albumBanned`, `albumQobuz`, `albumKkbox`, `albumNugs`, `albumMqa`, `albumLive`, `albumBootleg`, `albumVersion`, `dropsCreationSuggestions`, `radioNotifications`, `nowPlayingRotateArt`. The twelve before `nowPlayingRotateArt` are the rest of Customize album display and two General / Setup switches, seeded from Roon's own files the way its toggles write them (settings.broo:269-597, 1621-1635, 2015-2024): on unless "hide" for `show_album_listen_later`, `show_album_favorite`, `show_album_ban`, `show_album_qobuz`, `show_album_kkbox`, `show_album_nugs` and `show_drops_creation_suggestions`; off unless "true" for `show_album_mqa`, `show_album_live`, `show_album_bootleg` and `album_version`; `radioNotifications` is Roon's `hide_radio_popup` inverted ("Enable Roon Radio notifications" - "30 seconds before the next track starts, Roon Radio will let you know what's coming up."). Labels: "Show album listen later badge", "Show album favorite badge", "Show album banned badge" (only with the Core's global bans), "Show Qobuz badge", "Show KKBOX badge" (only while KKBOX is signed in), "Show nugs badge", "Show MQA badge", "Show live badge", "Show bootleg badge", "Show album version" (the text "Album version"), "Show Drops creation suggestions" - "Points out tracks in your library that do not have Drops yet." (under "Show Drops on artist pages"). None of them reruns a library query. `nowPlayingRotateArt` is Now Playing's "Album art: Cycle through gallery" (dialog_customize_nowplaying: Roon's `nowplaying_rotate_art`, "true" or ""), with the string `nowPlayingRotateArtSpeed`, the interval in ms (`nowplaying_rotate_art_speed`; Roon writes "22000" when it is empty and has no control for it): while it is on and the album has more than one image (`albumImages`), the Now playing page's cover steps to the next image on a repeating timer of that interval (`reset_rotating_art_timer`, queue.broo:3804-3814); the frontend runs the timer, and stops it when the user picks an image or leaves the page. String: `albumDates` (`"original"` \| `"release"`), `artistSort` (`"first"` \| `"last"`), `composerSort` (`"last"` \| `"first"`), `compilationSort` (`"title"` \| `"various"`). Changing one reruns the library queries in `loomd` (not `albumCompilation`, `albumPick`, `albumRating`: they only change what a frontend draws). `albumPick` and `albumRating` are Customize album display's "Show album pick badge" and "Show album rating" (Roon's settings `show_album_pick` / `show_album_rating`, written as `"true"` or `""` by the toggles and never set before: off unless Roon's file says `"true"`); with them on, an album cell draws the pick badge when the row's `isPick` is true and `rating` half stars (the `stars_<n>` icons) when `rating` > 0, in the accent when `ratingMine` is true and in grey when the stars are the editorial rating (as Roon's cell does).

Read-only props that belong with these:
- `webDisplayUrl`: string, Roon's web display (`http://<core>:9330/display/`), empty until the Core is known.
- `sorts`: `{page: {key, asc, seed?}}`, the selected sort of each page. Change it with `chooseSort`, not `setSetting`.
- `sortOptionsAll`: static `{page: [{key, text, button, asc, dir}]}` for every page (`albums`, `artists`, `composers`, `playlists`, `genres`, `tags`, `tracks`, `works`), in Roon's menu order. `text` is the menu row, `button` the dropdown label while selected (empty on table pages, which sort by column header), `asc` the direction the option starts in, `dir` false for Random (no direction). Use it to build sort menus.

Props that already had their own path and still do: `currentZoneId`, `autoApproveExtensions`, `manualCoreHost`, `tagsView`, `albumsView`, `folderView` through `setProp`; Core-side prefs (`corePrefs`, `listenLaterPrefs`) and the MPRIS / RAAT endpoint props through `call`s. `setProp` for `autoApproveExtensions`, `manualCoreHost` and `folderView` is equivalent to `setSetting` for the same key.


## MUSE (zone DSP)

Prop `zoneDsp` follows the selected zone by itself (reloaded when the zone or its endpoints change; `call loadZoneDsp` forces a reload). Roon's MUSE is per endpoint: a grouped zone lists several.

```
zoneDsp {
  supported, loading, endpoints:[{oid, name, type, device}], endpoint: oid, groupedZone,
  config: { oid, isEnabled, supportsActivePreset, activePreset:{oid,name}|null, activePresetIsModified,
            autoApply, isApplyPending, canBypass, canRestore, isBypass, supportsOpenHeadphones,
            presets:[{oid,name}], eqPresets:[{oid,name}], addTypes:[{value,label}] },
  items: [ { oid, group: "before"|"items"|"after", kind, title, enabled, canToggle, canRemove, canMoveUp, canMoveDown,
             subOid, description?, controls:[control], ...kind payload } ],
  enabled, activePreset, presets            // old flat keys, kept for the DMS plugin
}
control = { type: "switch"|"number"|"choice", oid, prop, label, help, value, min?, max?, step?, unit?, options?:[{value,label}] }
```

The endpoint picker (MU-04, settings_dsp.broo:4247-4289): when `groupedZone` (the zone has more than one endpoint) each endpoint block starts with "Grouped zone", then the endpoint's name ("Unnamed" placeholder) and `device`, Roon's line for its audio device by `type`: Squeezebox the model, Meridian "<model>#<serial>", HQPlayer "HQPlayer", Sonavox / Raat / AirPlay / Devialet the device name, other networked types (Sonos, KEF, Linn, Cast, Songcast) "<name> (<ip>)", Local nothing (Roon reads `endpoint.local_device`, which its Endpoint exposure doesn't have), and nothing while the endpoint is unavailable (no audio device then). Tapping the block opens the audio device picker.

Editing any control: `call dspSet {oid, prop, value}`. loomd turns it into `Set<prop>(<declared type>)` on that object (`IsEnabled` uses `SetEnabled`), only for objects under the loaded config. Only items in group `items` can be moved; `canRemove` comes from the Core.

Kinds and their payload (besides `controls`): `headroom`, `src` (`rules:[{oid, input, value, options}]` -> `dspSet {oid: rule, prop: "OutputSampleRate", value: int|null}`), `crossfeed` (cut / feed controls always listed, `sensitive` only while the Core supports them, i.e. the custom preset), `speakerSetup` (`speakers:[{oid, name, gainDb, distanceCm, delayMs, invertPhase}]`, edit with `dspSet` props `GainDb`, `DistanceCm`, `InvertPhase`), `convolution` (`filterName`, `extensions`), `radiance` (`licensed`), `audezePresets` (its `Mix` is 0..1 here like Radiance's; the Core keeps it as 0..100), `audezeSpatializer`, `sonarworks` (title + switch only, like Roon), `parametricEq` (`spec {gainDb, yMinDb, yMaxDb, bands:[{type, q, gainDb, frequency, order, enabled}]}`), `peq` (`filters:[{oid, subOid, kind, title, enabled, channels:[{oid,name,channel,enabled,hidden}], ...}]`, `addFilterTypes:[{value,label}]`), `headphoneEq` (`loadStatus`, `vendorCount`, `selected {oid, author, product, vendor}`, `hasUpdate`, `customUrl`).

Roon's texts and the extras the editors need (settings_dsp.broo):
- `description` is Roon's text verbatim (paragraphs split by a blank line) for headroom, crossfeed, speaker setup, convolution and Radiance; `descriptionLinks: [{text, url}]` names the words to link (crossfeed's "see here" to the bs2b project; Roon's own help links are not offered).
- A control with `section` starts a sub-title (`sectionHelp` its note): "Sample rate conversion settings" - "These settings are also taken into account when conversions are performed for compatibility reasons.", "DSD processing settings", Audeze's "Customize" expander.
- `sensitive: false` on a number control: listed but insensitive (crossfeed "Cut frequency (Hz)" / "Feed level (dB)" until the preset is custom); `rangeHint` is the line under it ("<min>Hz-<max>Hz.", "<min>dB-<max>dB").
- Mix sliders (Audeze, Radiance) are 0..1 with `percent: true` (show the value times 100 and "%"), `minLabel: "Dry"`, `maxLabel: "Wet"`.
- SRC: mode `none` is "For compatibility only", unknown modes / filters / target curves "Unknown: <key>"; the per-rate table only with `SupportsSampleRateConversionRules`, its first entry "Default" (`null`); "DSD to PCM Gain" is a choice of 6..0 dB, "+6.0dB" .. "+0.0dB"; the help texts "Select a sample rate for DSD output", "The Sigma Delta modulator converts PCM to DSD" (label "Sigma-Delta modulator"), "Enables the use of multiple CPU cores. ...", "Enables processing and resampling of DSD source material ...".
- `config.addTypes`: the Headphone EQ key is `ohd_presets`; a key the client doesn't know reads "Unknown filter".
- Audeze presets: options carry `presetKey`, Roon's model name as `label` (LCD-4, CRBN Electrostatic, ...), `series` (the header Roon shows above that model: "Flagship Series", "Reference Series", "Origins Series", "Gaming & Multimedia", "EL-8 Series", "SINE Series", "In-ears"), `description`. Filter values are `lowlatency` ("Audeze low-latency") and `clear` ("Audeze linear").
- Radiance: "Choose Your Measurement" - "Choose which measurement to use" (only when the Core lists measurements; no "None" entry), option label "<server> - <endpoint> - <YYYY-MM-DD HH:MM UTC>" plus `measureMs`; "Target Curve" - "Choose your preferred target curve.".
- Convolution: `filterLabel` is the name or "(none)" under "Currently selected filter". `dspUploadResult.errors[].text` is Roon's sentence for the error key ("IR file not found: <value>", ..., "Unknown <key>").
- Headphone EQ: `loadErrorText` ("There was a problem loading the open headphone database: <err>" / "...your custom repo: <err>", `<err>` one of "Invalid URL", "Database file not found", "Invalid database file", "Can't load repository"); `updatedPreset {oid, author, details}` for "There's an updated version of this preset [Update]" (Update = `dspHeadphoneSetPreset {oid, preset: updatedPreset.oid}`); `dspHeadphoneSetPreset {oid, preset: null}` is "Clear". `dspHeadphoneDb` vendors carry `image` (logo), products `count` ("<n> preset(s)"), `image` / `imageSvg` (line art); a vendor's product list is whole (a text search stays capped at 100).
- PEQ remix rules carry `inputChannel` / `outputChannel` `{name, channel}`; `dspSet {oid: rule, prop: "InputChannel"|"OutputChannel", value: {name, channel}}` (one of `allChannels`) sets them by value.
- `call dspRenameEndpoint {oid, name}`: the picker's name field (`Endpoint::SetName(string)`, an endpoint of the selected zone; "Unnamed" is the placeholder).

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
               stages:[{ uid, kind, title, subtitle, quality, label, tone, learnMore, bubble }] }] }
```
Stage texts are Roon's (`win_signal_path`): `title`, `learnMore` and, for stages loomd has no own subtitle for (vendor DSP,
amplifiers, MQA, WiSA, EQ, ...), `subtitle` come from the popup's rules (`src/daemon2/live/SignalPathTexts2.inc`, generated
from the disassembly: about 270 titles, 270 explanations and 320 subtitles, first match wins). The Output title stays the
device model of the first output and RAAT's the device name. A stage loomd can't name is "Unknown filter" with "Unknown
element in the Signal path. Check to make sure your software is up to date.". `bubble` is the stage's leading image:
`signal_path_meridian`, `_airplay` (also Cast), `_devialet`, `_sonos`, `_kef`, `_songcast_direct`, `_roonspeakers` (also
RAAT), `signal_path_mqa` (the first MQA stage), `signal_path_default_output` (the last stage), or "" (the source shows the
format in caps, other stages the circle and dot).
`tone` -> Roon's dot: `purple` Lossless (sparkle, edge #9D88EE), `blue` Enhanced (sparkle, edge #5D9CE1), `green` High quality (#57C6B9), `yellow` Lossy (#E6BB72), `red` clipping (#E02954), `off` grey (light #2C2C2E at 40%, dark #FFFFFF at 10%), not clickable. The dot sits left of Previous; clicking opens the popup: "Signal path: <label>", "Click on any stage of the path to Learn more", per endpoint its stages; clicking a stage shows `learnMore`.

## Roon Radio and the queue

Prop `radioInfo` `{auto, canAutoNow, running, channel, loop, paused, status, recomputing, supportsLibraryOnly, libraryOnly, supportsExplicitFilter, explicitFilter, supportsFeedback, debugId, seed}`. Idle panel (`!running`): "Roon Radio", "Automatically pick music based on your queue" (or "Paused when loop is on" when `paused`), switch Yes/No (`call radio {on}`, insensitive while `paused`). Running panel: `seed` text, "Limit Roon Radio to library" switch when `supportsLibraryOnly` (`setRadioLibraryOnly {on}`), End (`endRadio`). Radio ⋮: "Filter explicit content in Roon Radio" (`setRadioExplicitFilter {on}`), "Limit Roon Radio to library", "Copy Roon Radio Debug ID" (`debugId`).

Prop `queueInfo` `{count, currentIndex (-1 = nothing current), trackCountRemaining, lengthSecondsRemaining, lengthSeconds, clearLabel ("Clear upcoming"|"Clear all"|""), liveRadio}`. Header: "N tracks remaining (m:ss)" / "1 track remaining (m:ss)" / "Nothing queued"; `clearLabel` link -> `call clearQueueAuto` (click and long-press). Queue rows have `kind`: `now`, `upcoming`, `played`, `skipped` (consecutive `skipped` rows show as one "N skipped items" group, Expand/Collapse), and `thumbsUp`. Selection bar: `queueMoveTo {ids, to: "next"|"end"}`, `radioThumb {id, up}`.

Queue rows also carry (loomd2, `queue_row` in queue.broo): `secondsPlayed`, `playedPercent` (0..100) and `playedBy` (the
profile) for "Played <percent> by <profile> <when>" with `lastPlayed` (ISO date, "" = never), `available` / `corrupt`
("Unavailable" / "Corrupt" after the title), `favorite` (the heart), `hasLyrics` (the "View lyrics" button: `trackAction
{oid: trackOid, action: "lyrics"}`), `artists` (`[{key, name}]`, the artist line's links) and `currentPart`
(1-based playing part of a multi-track item, 0 = none: Now Playing's "Part <currentPart> of <partCount>").

Drag and drop with a selection: `call queueMoveItems {ids: [row ids], where: "before"|"after", relativeTo: row id}`
(`Queue::MoveItems(IEnumerable<TransportItem>, InsertionPoint, TransportItem)`); the current item can't be dragged.

Roon Radio's next pick (the recommendation card at the end of the queue and the "Coming up" bar): send `call
radioRecommendation {on: true}` while a queue page or the bar is showing (`on: false` when none is; Roon builds its swim
browser only then). Prop `radioRecommendation {zone, swim, loading, status, item: {id, trackOid, title, workTitle, artist,
image, albumKey, length} | null}` (`Swim::UpcomingItemsQuery`, the first item); hide the card while `loading`. Thumbs up
`call radioAddToQueue {id: item.id}` (`Swim::AddToQueue`; Roon then shows "ADDED TO QUEUE" with the title and an arrow to the
queue), thumbs down `call radioPickAnother {id}` (`Swim::PickAnother`, then the feedback popup). "Be the DJ"
(`dialog_mortal_combat`): the prop also has `items` (the first two upcoming items, the same card shape: Roon's
`$radio_track_1_index` 0 and `$radio_track_2_index` 1; the dialog's header "Be the DJ" shows only with two of them) and
`reloadable` (Roon Radio on and the zone not on a live radio channel: the "Reload suggestions" link); "Music Similar to" +
`radioInfo.seed`, "VS" between the cards; a card's cover opens its album (`albumKey`), its add button is `radioAddToQueue
{id}`; "Reload suggestions" is `radioPickAnother {ids: [items[1].id, items[0].id]}` (one `Swim::PickAnother` with both, in
Roon's order). The bar: "Coming up in
<n> seconds" when Roon Radio is on, the zone isn't a live radio channel, loop is off, and
`queueInfo.lengthSecondsRemaining` minus the position is small; dismiss X. Its popup settings are the `radioPopups` setting:
after a few bars ("count", raised by the frontend each time one shows) Roon asks "Disable Roon Radio notifications? You
can turn them back on in Settings > Setup." with "Disable Roon Radio notifications" (`hideRadioPopup: true`) and "Keep
notifications enabled" (`hideDisablePopup: true`); no bar while `hideRadioPopup`.

Lyrics credit: prop `lyricsCredit {trackOid, author, publisher}` follows the playing track's Roon lyrics (" - <author>
(<publisher>)" under the text, then "Lyrics Licensed & Provided by LyricFind"); the "View lyrics..." sheet
(`trackSheet` kind `lyrics`) carries `author` and `publisher` too, and `albumKey` / `albumTitle` of the track's album.

## Zones and outputs

`zones` is Roon's `Transport.Zones`: zone ids are `hex(ZoneId)`, output ids `hex(EndpointId)` (unavailable outputs are left
out). The basics (name, state, loop, shuffle, radio, outputs with their volume, `nowPlaying`) follow the Core's own rules for
the zones it lists to other programs; `nowPlaying.position` is the position when the list last changed, the `position` event
carries the running one. On top of those, zone: `zoneOid`, `mode` ("Track" | "Channel" | "AudioInputTrack" |
"AudioInputChannel"), `canPlay`, `canPause`, `canSkip` (transport buttons follow these with `canNext`, `canPrevious`,
`canSeek`), `canUndo`, `sleepPendingAtTrackEnd` (the `sleep_badge`), `iconKey`, `isPrivate`, `canGroup` (Roon's "Group"
button: the first endpoint has a link candidate), `supportsLevelingTarget` / `levelingTarget`, `supportsLevelingDefault` /
`levelingDefault`; in mode Channel `channel {oid, key, name, location, image, title, subtitle, trackTitle, albumTitle,
mainPerformer, trackImage, length}` (the station page is `key`), in the AudioInput modes `audioInput {displayName, oneLine1,
twoLine1, twoLine2, threeLine1, threeLine2, threeLine3, icon, image, length}` (the X stops the zone: `stop`). Each output:
`endpointOid`, `endpointName` ("" shows as "Unnamed"), `type` (Local, Meridian, AirPlay, Sonavox, Raat, Squeezebox,
HQPlayer, Sonos, Devialet, Kef, Linn, Cast), `typeText` (Zone info: "Connected Audio device", "Meridian Audio networked
device", "AirPlay networked device", "Devialet AIR device", "Sonos networked device", "KEF networked device", "Squeezebox
networked device", "RAAT Audio device" or the RAAT server's machine name, else "Networked Audio device"), `device` (the line
under the name: the device name, Squeezebox its model, Meridian "<model>#<serial>"), `deviceInfo` (interface name or IP
address), `isPrivate` (the `matter_private` badge, "Private audio output"), `available` (else `bgwork_error`, "Zone is not
available"), `controlType` (None, DigitalAttenuationDb, Meridian, Other, Fixed, Incremental, TemporarilyUnavailable,
HiddenNumber), `supportsVolumeLimits`, `hardMin`, `hardMax`, `softLimit`, `supportsStandby`, `isStandby`, `linkCandidates
[{output, zone}]` (what may join this zone; every other output is one of "<n> zones can't be grouped here.").

Calls (all `call`, `zone` = a zone id, default the selected zone; `output` = an output id):
- `skip {zone?}` (`Zone::Skip()`, the "Skip" button of skip-only streams), `stop {zone?}` (long press on Pause).
- `undo {zone?}` (`Zone::Undo()`): the play toast's "Undo". Prop `playFeedback {seq, zone, text, undo}` after every play:
  `text` is Roon's ("Playing 1 track", "Playing <n> tracks", "Playing tracks", "1 track Added to queue", "<n> tracks Added to
  queue", "1 track will play next", "<n> tracks will play next", "Shuffling ...", "Started live radio", "Playing <artist>",
  "Started Roon Radio", "Started shuffle", "Wait until Measurement is Complete", "Nothing to play"); show "Undo" while `undo`
  and the zone's `canUndo`. One toast per play: the snapshot carries `{}`, so a frontend shows every value with `text`
  (a new `seq`) and never an older play's.
- `outputRename {output, name}` (`Endpoint::SetName`; "" = Unnamed).
- `volumeStep {output, dir: "up"|"down", limit: "softlimit"|"hardlimit", step?}`: Roon's + / - buttons (tooltips "Volume
  up" / "Volume down"): an Incremental control gets `IncrementVolumeDouble(±step)`, the rest `SetVolumeDouble` of the stepped
  value, stopping at the soft limit (`limit: "softlimit"`) or the hard maximum and at the hard minimum; a press unmutes.
  Repeat while held. The slider's drag stops at `softLimit` until released.
- `standby {output}` (`Endpoint::ToggleStandby()`), `convenienceSwitch {output}` (`Endpoint::ConvenienceSwitch`).
- `group {zone?, outputs: [output ids]}`: Roon's grouping dialog's Save: the zone keeps its first output and ends up with loomd refuses the whole save, before any Core call, when an output to add has another transport (`Endpoint.Type`) than the zone's first output or is not in its `LinkCandidates` (private zones, other technologies): `zoneOp` `{op: link, state: failed, error: "IncompatibleZones"}` and the message "The following can't be grouped with the currently selected zone: <names>. It is only possible to group zones with other zones of the same type (e.g., AirPlay with AirPlay)".
  exactly `outputs` (`Transport::UnlinkEndpoints` of the unticked, then `LinkEndpoints(zone, ticked candidates)`);
  `ungroup {zone?}` (`UnlinkEndpoints` of all of them). The selected zone then follows the first output's new zone.
- `transfer {zone?, to}` (`Transport::Transfer(from, to)`); on success the selected zone becomes `to`.
- Prop `zoneOp {op: "link"|"transfer", state: "busy"|"done"|"failed", text: "Linking..."|"Transferring...", error, seq}`
  drives the spinner and the error (Roon's transfer error text lives in its translation table, not in the client: show the
  status).
- `zoneSetting {key: "levelingTarget", value: -14..-25}` ("-14LUFS (Default)" ... "-25LUFS") and `{key: "levelingDefault",
  value: 0..-24}` ("No Adjustment", "-1dB" ... "-24dB"); a crossfade above 0 seconds from 0 also sets the analysis speed to
  Normal when it is Off. `zoneSettings` carries `sleepPendingAtTrackEnd` ("Playback will stop at the end of this track"),
  the leveling fields and `analysisSupported` (the Crossfade row shows only then).

## Extensions

`extensions[]` rows carry `userDisabled`. Button per Roon: `needsAuthorization` -> Enable (`authorizeExtension`); else `needsPairing` -> Pair (`pairExtension`); else Disable (`deauthorizeExtension`). Loom itself is no extension. Disable is remembered per extension id (`extensions/userDisabled` in `Loom.conf`) so auto-approve never turns it back on; Enable forgets it. Show `status` (red when `statusIsError`).

`extensionAuthorizations[]` rows (ST-193, `dialog_extension_authorizations`, settings.broo:4230-4250) also carry `email` (Roon: a link that copies it, alert "Copied to clipboard" / "Failed to copy to clipboard"), `website` ("Website" link), `services` (RoonApiAuthorization.Services) with `servicesText` "Services authorized: <services joined by ", ">", `lastConnectedMs` and `lastSeenText` "Last seen: <when> at <lastIp>". `<when>` is Roon's `format_last_seen` as of the publish: "Just now" under 5 s, "N second(s) ago", "N minute(s) ago", "N hour(s) ago", "N day(s) ago" under 10 days, then "<Mon> <day>" ("Jan 5"; the bytes have "Nov" without its space: "Nov5") under 180 days, and nothing after that (Roon's function returns undefined there). A frontend that keeps the dialog open can recompute `<when>` from `lastConnectedMs` with these rules.

## Storage

Prop `storage {locations:[{oid, id, name, type: "WatchedFolder"|"DefaultMusicFolder"|"CIFSShare", path, isOnline, isEnabled, offlineReason, isScanning, scannedFileCount, musicFileCount, lastScanMs, realTime, canRemove, canEnableDisable, canRescan, canEditLocation, canEditOptions, config{ignorePatterns, ignoreItunes, ignorePlaylists, rescanDelay, schedule}}], defaultIgnorePatterns}`. Row menu entries only when the matching `can*` is true: Force rescan (`storageRescan {oid}`), Disable/Enable (`storageDisable|storageEnable {oid}`), Edit (`storageEdit {oid, entry?, ignorePatterns?, ignoreItunes?, ignorePlaylists?, rescanDelay?, schedule?}`), Remove (`storageRemove {oid}`, confirm first).

Add folder: `storageDrives` (`{dropbox: true}` from the backup choosers: also the Core's linked Dropbox, drive `type` 2, as in Roon) -> prop `storageBrowse {drives:[{oid, title, subtitle, type, error, root, default}]}`; `storageEntries {drive, entry}` -> `storageBrowse {drive, entry, path, isRoot, restricted, readOnly, entries:[{oid, name, path, restricted, readOnly}], files}` (folders on the Core machine; top-level `restricted` is the open folder's `IsRestrictedAccess`: Roon's warning "Using this directory is not recommended in Roon. Using paths in this directory will most likely cause usability and potentially data loss problems now, and in the future."; the macOS /Volumes warning needs a macOS client and never shows); `storageEntries {drive, entry, up: n}` goes `n` folders up from `entry` (Roon's breadcrumb: Drive.CdUp(count), `GetParent` n times) and lists that folder; `storageNewFolder {drive, entry, name}`; then `storageAdd {entry, ignorePatterns, ignoreItunes, ignorePlaylists, rescanDelay, schedule}`; `storageCloseBrowse` when the dialog closes. Network share: `storageAddShare {path, username, password, workgroup}`, `storageRemoveShare {drive}`. `rescanDelay` is in hours (Roon's "Automatic rescan interval"); `schedule` = "Only rescan during scheduled background work".

Files in the chooser (ST-59): `storageBrowse` also has `files: [{oid, name, path, restricted, readOnly, isDirectory: false, size, sizeText}]`, the folder's files that aren't hidden (Roon's Drive.Cd lists folders first, then files, each by name; `entries` stay folders only and now carry `isDirectory: true`, `size`, `sizeText: ""`). Roon draws the size on file rows only, as `format_file_size` prints it (`sizeText`): "N bytes" under 1000, "N KB" (rounded up) under 1000000, "N.N MB" / "N.N GB" (one decimal, rounded down). A file row isn't a folder: tapping it only selects it, as in Roon.

Error banners (ST-56, ST-62): prop `callResult {call, seq, ok, status, text}` is the outcome of the last call whose dialog shows Roon's error banner (`seq` grows with each result, so the same failure twice still arrives). `call` `storageAdd` / `storageEdit` (`dialog_edit_location`, settings_storage.broo:704-709): "Invalid path specified", "Network error: Please check your connection", "Network time out: Please check your connection", "This folder has already been added.", else "There was an Unexpected error: <status>"; Roon keeps the dialog open and shows the banner (close glyph), and closes it on `ok`. `storageAddShare` (`dialog_add_share`, filebrowser.broo:137-144): "Could not connect to share: Unauthorized", "Could not connect to share: This account does not have access to it", "Could not connect to share: Windows does not allow guest access. Enter the user name and password of an account on the server", "Invalid network path specified", "Could not connect to share: Host not found", "Network error: Please check your connection", else "There was an Unexpected error: <status>". The location dialog's note "Backup in progress. Please save after backup is complete." shows while a backup destination's status has a progress state (settings_storage.broo:712: a non-empty `status.state` on a `backups.schedules` row).

## Delete

`call previewDelete {kind, oid}` (album menus may pass a grid album) -> prop `deletePreview {open, kind, oid, title, items:[{index, action, selectable, selected, title, album, reason}], counts{local, tidal, qobuz, kkbox, blocked}, count, summary}`. `summary` holds Roon's lines ("N files will be deleted from your hard drive", "N tracks will be removed from your TIDAL Favorites", ... or "No items selected. View items to view unselected items."). "View items": tick rows, `call setDeleteSelection {indexes}`. "Permanently delete" -> second dialog "Are you sure you want to delete these tracks?" with the "This action cannot be undone." checkbox (unticked: "Please confirm that you understand this action.") -> `call confirmDelete`. Result prop `deleteResult {ok, failed:[{title, artist, status, reason}], title?, text?, columns?, okLabel?, itunes?}` (win_delete_results, edit.broo:785-788): when anything failed, `title` "Some tracks were not deleted", `okLabel` "Ok" and `columns` "Track name", "Artist", "Error"; `failed` rows have Roon's error texts ("Permisson denied", sic, "File not available", "File not found", "File in use", "Unknown error", "TIDAL failure", "Qobuz failure", "KKBOX failure") and `text` "These tracks could not be deleted because they were either not found, or because you don't have permission to delete files from the hard drive."; tracks that only iTunes can delete are not table rows but `itunes {count, text: "1 track from iTunes couldn't be deleted." | "N tracks from iTunes couldn't be deleted.", hint: "To remove these tracks from your library, delete them from iTunes.", link: "iTunes track", tracks}`. Closing any step: `call clearDeletePreview` (loomd then drops the pending list). Several items: `previewDelete {kind, oids}` (loomd2; Roon's AlbumIds / TrackIds in one PreviewDelete, see "Selection bar").

"View items" rows (ED-057, `win_delete_view_items`, edit.broo:291-425): each `items` row also has `kind` ("track" or "album"), `kindLabel` ("(Track)" / "(Album)", drawn on its own line under the title), `title` (the album's title on an album row), `artist` (a track's `track_performers_summary`, an album's main performers, names joined by "/"), `source` ("Local", "TIDAL", "Qobuz", "KKBOX" or "": the Source column's icon), `trackOid` on track rows (the file icon opens the file info: `itemAction {kind: "track", oids: [trackOid], action: "fileInfo"}`) and `albumOid`. Title: "1 item selected" / "N items selected"; columns "Title", "Artist", "Source"; footer "Close".

## Library edits

Everything here is a `call` that goes out as one `Library::Edit` / `ReScan` / `SetProfileRating` / ... on the Core; the result is the usual object updates (album page, lists, history) and, on failure, a `message`. Items are named by the object id (`oid`) their rows carry; albums and tracks may be the Lite object or the full one. Roon's texts are the ones its editors use (product name left out).

**Hide / unhide** (`libHide {kind: "album"|"track", oids:[...], hide: bool}`, default hide). Albums go ten to a call, tracks a hundred (the client's batches). Read side: the album prop carries `hidden` (true for user-hidden and for auto-flagged duplicates, like Roon's `IsHidden`), `isDuplicate`, `isPick`, `rating` (editorial) and `profileRating` (this profile's, half stars 0..10, -1 for none); album page track rows carry `hidden` and `isPick`. Menu texts: albums "Hide albums" / "Hide album" - "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings."; "Unhide albums" / "Unhide album" - "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings."; tracks "Hide tracks" / "Hide track" - "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings."; "Unhide tracks" / "Unhide track" - "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings." Section title "Visibility in Roon". The Unhide entry belongs where `hidden` is true. Setting "Show hidden tracks and albums" is `prefs.showHidden`.

**Rescan, re-identify, re-analyze** (`libReScan`, `libReIdentify`, `libReAnalyze` `{kind, oids}`). The Core expands albums to their tracks; streaming-only items are skipped without an error. Section "Your file". Texts, tracks: "Rescan tracks" / "Rescan track" - "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."; "Re-identify tracks" / "Re-identify track" - "Tries to match these tracks to Roon's database, just like a new import. This will not affect any edits you've made previously."; "Re-analyze tracks" / "Re-analyze track" - "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." Albums: "Rescan albums" / "Rescan album" - "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."; "Re-identify albums" / "Re-identify album" (like the track text, for albums); "Re-analyze albums" / "Re-analyze album" - "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis."

**Rating and pick.** `albumRating {oid, stars}`: `stars` is half stars 1..10 (more is clamped); `stars: 0` or `clear: true` removes this profile's rating. Roon's UI names: `edit_stars_0..10`, "Rating", settings "Show album rating" / "Show album pick badge". `albumPick {oid, on}`: `on` true/false sets the pick, `on: null` goes back to what Roon's metadata says; texts "Pick" (editors), "Picks" (Focus).

Album rows that loomd builds from an Album or AlbumLite object (the `albums` model and the other paged album browsers, album lists, tag items, shelves, Home, Search and Discover sections, artist and genre pages) carry `rating` (Roon's `AlbumLite` `rating`, brooexposure property_get_rating: this profile's rating, `AlbumLite.ProfileRating`, or else the editorial `AlbumLite.Rating`; half stars 0..10, -1 for none; what the album cell's stars show), `ratingMine` (true when `rating` is the profile's own) and `isPick` (`AlbumLite.IsPick`). Mind the names: on a row `rating` is what the cell shows, while the `album` prop keeps `rating` for the editorial one and `profileRating` for the profile's. Rows of the paged browsers (`albums`, `library:*`, genre albums, ...) are mapped again when the Core updates their object (the Core recomputes the album after `SetProfileRating`, Library.NotifyRatingDataChanged, and pushes it; Roon's client shows its own value only until the call returns), at the end of that batch, so a frontend gets a `modelRows` for that one row without a new query; other lists follow on their next load.

The same rows carry the album cell's badges, each one what Roon's cell tests (componentlibrary.broo:24376-24441, brooexposure_BROKERAlbumLite), for the Customize album display switches (the `album...` prefs): `favorite` (this profile's IsFavorite), `banned` (IsBanned; false unless the Core's Library.SupportsGlobalBans), `listenLater` (IsListenLater; false unless Library.SupportsListenLater), `isTidal` / `isQobuz` / `isKkbox` (the ContentSource flags 0x80 / 0x100 / 0x800), `isShow` (the nugs badge: AlbumType Show or a ShowPerformanceDate), `isMqa` (Roon's test is "the compact format starts with MQA": the AlbumFormat has an MQASampleRate and isn't "Mixed Formats"), `isLive`, `isBootleg`, `explicit` (ContainsExplicitContent), `inLibrary` (the "in library" badge Roon draws outside the library pages: source Local or a LibraryAlbumId), `version` (shown after the format when "Show album version" is on: Roon's line is format, version, then the rating stars). A badge shows when its pref is on and its field is true. The paged album models list these names (and `rating`, `ratingMine`, `isPick`) in their roles, so a delegate reads them as roles.

**Album versions.** The album prop's `versions` rows (library ones have `library: true`, those already grouped with this album `grouped: true`, `current` marks the open album) already existed. `versionsMakePrimary {oid, set?}`: `oid` becomes the primary of `set` (default: the rows of the open album's `versions` with `grouped: true`, its version group; ungrouped library versions are never pulled in), the others point at it. `versionsRemove {oid}` takes one album out of its group. `versionsGroup {oids}` (two or more selected albums): the Core's version set is asked first, its first album becomes primary. Failure text "Warning: Grouping duplicate albums failed.". Texts: "Group alternate versions" - "Groups multiple versions of the same album so they appear as a single cover in Roon. You can still access every version of the album by clicking Other versions of this album"; tab "Other versions", row menu "Make primary" / "Remove from group", marker "Primary version", "Currently viewing", "Mixed track formats", "Group all", "No other versions".

**History.** Rows of the `library:history` model carry `playOid` (the HistoryPlay). `historyDelete {plays:[playOid...]}` and `historyMove {plays:[...], profile: <profiles[].oid>}` (the profile the plays go to) change the list; it reloads by itself. Only the selection overloads are used, never the "delete a whole profile" ones. Roon's texts: "History editor"; "Editing 1 play" / "Editing N plays"; "Move plays to another profile." button "Move plays"; "Remove plays from your history." button "Delete plays"; confirm "Delete history" - "Are you sure you want to remove 1 item from your play history?" / "N items from your play history?"; "Move 1 play" / "Move N plays"; result "Moved 1 play" / "Moved N plays".

**Listen Later bulk.** On the open `list:listenlater`: `listenLaterMarkAllUnplayed` (played items go back to waiting), `listenLaterClearPlayed` (played items are removed), `listenLaterSetState {items:[listenLaterOid...], state: "played"|"unplayed"|"none"}` (the rows' `listenLaterOid`; Roon's UI has no per-item "mark played", the Core accepts it). `listenLaterOid` is the oid of the album / track / artist the item points at: `ListenLaterItem` is `[ByVal]`, the Core sends the items inline in the `DataList` (no oid of their own), and loomd sends the typed `SetListenLaterState(Sooid, AlbumBase | TrackBase | PerformerBase, ...)` overloads. The list reloads. Texts: "Mark all as unplayed", "Clear all played", "Back to my list", "Jump to played items", "N played item(s)".

**Metadata editors.** `call editLoad {kind: "album"|"track", oid}` fills prop `editInfo`, or, when it can't (no such object, Core not connected), `editInfo {kind, oid, failed: true, status}` so the editor stops loading; `call editClear` empties it (send when the editor closes), `call editSave {kind, oid, fields}` saves and reloads it.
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
`pref` is the layer the field should come from: `"edit"` sets `value` (an empty optional value clears it), `"meta"` / `"file"` go back to Roon's metadata or the file's tag ("Prefer file data"). Only fields present in `fields` are written. Genres are the set the editor ends with; the daemon works out what to add and remove. Every other field, the artist and composition editors, credits, discs, images and per-field revert: see "Editors" at the end. Texts: "Track editor", "Album editor", "Media number", "Pick", "Prefer file?", "Prefer file data", "Metadata preference" / "Preferences" - "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here.", "Revert edits" - "Are you sure you want to revert this metadata back to its original state? ...", "Localized genre names", "Search for genre".

## Core settings

Frontends send `call coreLoad` when Settings opens; the props below then follow the Core by themselves. None of them carries a token, and there is no login, logout or account deletion (restoring a backup is offered, see `backups`).

Prop `serverSettings`:
```
{ server:{name, nameDefault, deviceClass, deviceType, hardwareVendor, hardwareModel, platform, roonOsVersion, firmwareVersion, coreName},
  account:{status: "LoggedIn"|"NoAccountConfigured"|..., machineStatus, email, firstName, lastName, country},   // read-only, "Signed in as", "Account"
  setup:{name, squeezebox:{supported, enabled, default, activity}, remotes:{supported, enabled, default},
         update:{supported, mode: "AutoCompatible"|"AutoAlways"|"AskAlways", default}, songcast:{supported, subnet, subnets}, hqplayer:{supported}},
  arc:{supported, ready, status: "Ready"|"AutomaticConfigFailed"|"ManualPortInUse"|"MultipleNatDetected"|"NotReady"|"NoInternet", portMode, port (null: automatic, 0: off),
       localIp, mac, externalIp, externalIpv6, routerExternalIp, reason, tailscale: "Unknown"|"Ok"|"NeedsLogin"|"Down"|"Unhealthy", tailscaleText, upnp, natPmp, pcp} }
```
Server card: title " Server", "Signed in as", "Account", "Disconnect" (client-side: back to the Core chooser). Setup tab: `coreSetMachineName {name}` (" Server name"), `coreSetEnableSqueezebox {on}` ("Enable Squeezebox support"), `coreSetEnableServer {on}` ("Accept connections from remotes"; turning it off can cut a remote like loomd off: confirm first), `coreSetUpdateMode {mode}`, `coreSetSongcastSubnet {subnet}` ("Subnet for Linn streaming"), `coreAddHqPlayer {host}` ("Add HQPlayer" - "Type the IP address of the device running HQPlayer below. ...", success "HQPlayer added!", failure "Failed to add HQPlayer"). Roon ARC tab: "Download Roon ARC to connect Roon from outside your home.", status "Ready" / "Not ready", "Roon ARC can securely access your Roon Server" / "will not be able to access your Roon Server", "Tailscale remote access" with `tailscaleText`, "Listening port" - "Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server.", "Roon Server information": "Hostname", "MAC Address", "IPv6 Address", "IPv4 Address". Which status picks which sentence is Roon's script logic, not in the data: show `status`, `reason` and `tailscaleText`.

Prop `backups`: `{schedules:[{oid, secondsAfterMidnightLocal, secondsAfterMidnightUtc, secondsBetweenBackups, backupsKept, location:{oid, path, name}, status}], immediate: status, restore:{state, result, percent}, items:[{machineName, machineId, backupName, dateMs, description}], itemsFor, itemsState, itemsText}` (`itemsState` loading | error | ready, `itemsText` Roon's line: "Loading", "There was an error retrieving the backup listing (<status>). Please check the backup folder and try again.", "No backups found. Please check your backup location." (BackupNotFound), "No backups found. Please check the backup folder and try again.", "Backups found"; dialog_backups_restore_items), with `status = {state, percent, lastSuccessMs, lastAutoSuccessMs, lastFailedMs, lastFailedError, retentionStalled}`. `call backupsFind {location: schedules[].location.oid}` fills `items` ("Backup manager", "Backups found", "No backups found."). `call backupNowAutomatic {oid: schedules[].oid}` ("Force backup now" on a schedule) and `call backupNowManual {entry}` ("Manual backup" > "Start"; `entry` is a folder from the `storageDrives` / `storageEntries` picker; confirm with "Confirm backup" - "Are you sure you want to start a backup? ... Any music playing will also stop.") start a backup; progress and errors arrive in the status objects. Texts: "Scheduled backups", "You do not have any scheduled backups configured.", "Manual backup" - "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts.", "Last successful backup at ...", "Backup failed at", "Backup canceled at". Schedules, restore and delete: see "Settings that need the Core" below.

Prop `libraryMaintenance`: `{counts:{available, total, deleted, unconfigured, disabled}, skipped:[{storage, path, reason, size, createdMs, modifiedMs}], analysis:{supported, speed: "Off"|"Normal"|"Fast"|"Scheduled", speedDefault, onDemandSupported, onDemand, onDemandDefault, parallelSupported, parallel, parallelDefault, parallelMax, scheduleStart, scheduleEnd, scheduleDisabled}, import:{<LibrarySettingsInfo members>}}`. `call maintenanceLoad` (counts), `call libraryCleanUp {deleted?, unconfigured?, disabled?}` (none given = all three; button "Clean up library"; counts reload), `call skippedFilesLoad` ("Skipped files" - "See a list of files that Roon skipped while importing."; columns "Storage location", "Path to file"), `call importSettingsLoad`, `call importSettingsSet {changes:{UseLocalGenres: true, ...}}` (only the changed members of the Core's LibrarySettingsInfo; "Import settings" - "Settings relating to how your music files are imported into Roon."), `call analysisSet {speed?, onDemand?, parallel?, scheduleStart?, scheduleEnd?, scheduleDisabled?}` (speed as the names above; "Fast (N cores)" is `speed: "Fast"` + `parallel: N`). Texts: "Library maintenance", "Clean up 1 deleted file" / "Clean up N deleted files" - "These files have been deleted via Roon, from the filesystem, or removed from a streaming service.", "Clean up 1 file that is not Associated with a storage location" / "N files ..." - "These files are unavailable because the storage location that they were Associated with no longer exists.", "Clean up N files that are Associated with disabled Storage locations" - "These files are unavailable because the storage location or account that they were associated is disabled.", "Clean up stale data in your library database.", "Background audio analysis speed" - "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays.", "On-demand audio analysis speed" - "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand.", "Unscheduled" - "Analysis can happen at any time, including during playback.", "Background Work" - "Schedule library metadata updates and system maintenance".

Added (agent J): `skipped` rows also carry `fullPath` (Roon's Path column and the key its filter and Path sort use: the location folder's DisplayPath without trailing slashes, "/", the relative path without leading slashes, backslashes as "/"), `storageLocation` (the folder's DisplayPath, else the location's name), `sizeText` (`format_file_size`), `createdText` / `modifiedText` (DateTime.ToString() as Roon's export writes it, en-US "M/d/yyyy h:mm:ss AM"). Roon's sorts (SkippedFiles.cs): Path by `fullPath`; Size, Created, Modified and Reason by that value, then by `path`; each ascending or descending. `call skippedFilesExport {indexes?, dir?}` is the page menu's "Export to Excel" (spinner "Saving"): loomd writes the rows (`indexes` into `skipped` in the order the page shows them after its filter and sort; all of them without it) as Roon's client does with ClosedXML: sheet "Skipped Files", header "Reason", "Size", "Created", "Modified", "StorageLocation", "Path", text cells, to `<dir or the desktop>/SkippedFiles-<DateTime.Now.Ticks>.xlsx`; the outcome is prop `spreadsheetExport {format: "excel", kind: "skippedFiles", count, status, failed, path}`. Roon's filter box is its TextFilterHelper regex (accent- and punctuation-insensitive), a frontend matter.

`analysis` also has the Background Work rows' state (settings_library.broo:181-189): `working`, `completedItems`, `totalItems` (the audio analysis status: Roon shows "<completed>/<total>" while working, speed Scheduled and `withinWindow`), `withinWindow` (BackgroundWork.IsWithinMaintenanceWindow), `pausedUntilText` ("Paused until <start hour>", shown while working, speed Scheduled and not `withinWindow`), `scheduleStartText` / `scheduleEndText` ("12 AM", "N AM", "12 PM", "N PM": "Current schedule: <start>-<end>."), `schedulingEnabled`, `lastSuccessfulRunMs`, `staleThresholdMinutes` (10080), `stale` (`$Gbgworkstale`: the last successful run is older than the threshold, as of this publish; recompute from the two fields for a page left open) and `alertSnoozed`. With `stale` the row shows "Background work hasn't run in 7+ days! Consider adjusting your schedule."

Prop `serviceLogins`: `[{id: "tidal"|"qobuz"|"kkbox"|"nugs"|"dropbox"|"lastfm"|"listenbrainz", name, status: "NotSupported"|"Disabled"|"NoAccountConfigured"|"AttemptingLogin"|"LoginSucceeded"|"LoginFailed"|"InvalidSubscription"|"Suspended"|"AttemptExpired", statusText, signedIn, username, streamingCapable?, validSubscription?}]`. `statusText` is Roon's row text: "Signed in", "Not configured", "Attempting login", "Failed to login", "Account suspended", "Account expired", "Premium account required or account is banned"; empty for the others. Last.fm / ListenBrainz are the selected profile's. Header "Connected to your server". Signing in and out: "Signing in" below; the account dialog's quality, sync and scrobble rows are below. The `services` prop (streaming shelves) now also lists KKBOX and nugs when signed in (nugs: and able to stream).

## Zone settings

Prop `zoneSetup` follows the selected zone: `{zone:{oid, name, iconKey}, endpoints:[{oid, name, available, deviceOid, deviceType, product, bridgeProduct, productState, supportsAutoSleep, autoSleepEnabled, supportsStandby, isStandby, supportsVolumeLimits, volumeHardLimitMin, volumeHardLimitMax, volumeSoftLimit, minVolume, maxVolume}], setup:{active, kind, endpoint, error, loaded, hasUnsavedChanges, autoStandby:{supported, values:[seconds], seconds (null: Never)}, volumeLimits:{supported, hardMin, hardMax, soft}, device:{supportsProduct, product, supportsBridgedProduct, bridgedProduct, supportsIsPrivate, isPrivate}}, products:[{oid, name, model, vendor, roonReady, roonTested}]}`.
- `call zoneIcon {key}`: zone icon ("default", "bed2", "dog", ...; dialogs "Zone icons", "Default icon", "Edit zone icon", "Zone options").
- Auto standby, volume limits and Device Setup go through a setup transaction: `call zoneSetupBegin {endpoint: endpoints[].oid, kind: "autoStandby"|"volumeLimits"|"device"}` opens it (the first two avoid disrupting playback), the controls change it (`zoneSetupAutoStandby {seconds}` with `null` for "Never", `zoneSetupVolumeLimits {hardMin, hardMax, soft}` each a number or `null`), then `zoneSetupSave` (Roon's Save) or `zoneSetupCancel`. A transaction left open is cancelled when another zone is picked (not when one only shows because the picked one is off the list for a moment). Texts: "Auto standby" - "Roon will automatically set your device to standby if you haven't played anything recently." button "Set auto standby", value "Never"; "Volume limits" - "Set volume limits for safe and comfortable listening." (link "Learn more."), "Comfort limit" - "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit.", "Safety limits" - "Set limits for minimum and maximum volume that reflect the usable volume range for this device.", "Device limits" - "These are the minimum and maximum Volume limits as reported by your device."; volume popup "Volume limits ensure your music doesn't get too loud." button "Set limits now"; "DEVICE INFO", "Device Setup", "Audio devices in group", "Crossfade time".
- Identify this device is choosing the product: with a `device` transaction open, `call zoneSetupProducts {filter}` fills `products`, `call zoneSetupIdentify {product}` sets it, then Save. Texts: "Identify this device", "Unidentified device", "Bridge device", "Not your device?".
- `call pauseAllZones` pauses every zone that can pause (zone picker footer "Pause all"). `call muteAll {on}` mutes / unmutes every endpoint of the selected zone (volume popup "Mute all" / "UnMute all", exactly that casing). Neither is a Core call; the daemon loops like the client.
- Device Setup (Roon's `dialog_audio_device_setup`, device_setup.broo). `zoneSetupBegin {kind: "device"}` now sends the plain `BeginSetup(ResultCallback<AudioDeviceSetup>)` like Roon's `begin_setup`. `call zoneSetupBeginDevice {oid}` opens it on a Settings > Audio device row (its endpoint; a RAAT server device that is not enabled is enabled first, as Roon's `show_device_settings`); it publishes even with no zone selected. `setup.device` then also has `deviceOid`, `deviceType`, `deviceName`, `bridgedDeviceName`, `productState`, `bridgedProductState` and `fields`: every field Roon shows, in its order, only the supported ones: `{key, kind: "switch"|"choice"|"number"|"sources", label, help, advanced, value, options?:[{value,label}], locked?, placeholder?, addLabel?}` (`advanced` ones go under Roon's "Show advanced" / "Hide advanced"). Edit one with `call zoneSetupSet {field: key, value}` (the value's JSON type must match: switch bool, choice one of `options[].value`, `raatSyncAdjustment` a number or `null`, `externalSourceControls` the full list of oids: the set ones plus one from `options` to add, minus one to remove). Keys and Roon's labels: `isPrivate` "Private zone", `exclusiveMode` "Exclusive mode" (`locked` = AlwaysExclusiveMode), `dsdStrategy` "DSD playback strategy" (`ConvertToPcm` "Convert to PCM", `EncapsulateDop` "DSD over PCM v1.0 (DoP)", `EncapsulateDcs` "Initial dCS method", `Native`), `mqaCapabilities` "MQA capabilities" (every label reads "No MQA support" unless exclusive mode is on, as Roon draws it), `volumeControl` "Volume control" (options are keys Loom makes from type, device and name, the same across the Core's updates: "Fixed volume", "DSP volume", "Device volume", "OS Mixer", another device's name, "<extension>: <name>", "NADAC controls"), `resyncDelay` "Resync Delay" (0 .. 10 s shown as ms), `externalSourceControls` "External source controls" (`addLabel` "Add external source control"), advanced: `airplayCompatMode` "Compatibility Mode", `squeezeboxNowPlayingDisplay` "Now playing display", `squeezeboxNowPlayingDisplay2` "Now playing display(Second Screen)", `squeezeboxInactiveDisplay` "Standby display", `squeezeboxBrightness` "Display brightness" (-1 "Blank", 1..5), `squeezeboxTimeZone` "Time zone", `squeezeboxUse24HourClock` "Use 24 hour clock format?", `squeezeboxUseFlacCompression` "Use FLAC compression?", `maxSampleRateMultiplier` "Max sample rate (PCM)" ("Up to 48kHz" .. "Up to 768kHz"), `maxBitsPerSample` "Max bits per sample (PCM)", `maxDsdSampleRateMultiplier` "Max sample rate (DSD)" ("Up to DSD64" .. "Up to DSD512"), `raatSyncAdjustment` "Zone grouping delay (ms)" (placeholder "0.00"), `raatClockMasterPriority` "Clock master priority" ("Default", "1 (highest)" .. "10 (lowest)"), `enableMqaCoreDecoder` "Enable MQA core decoder", `raatDisableMqaDeviceSupport` "Disable MQA USB HID protocol", `raatEventDrivenMode` "Enable event mode", `raatIntegerMode` "Enable integer mode", `raatForceMaxVolume` "Force max volume at playback start", `raatUseMaxBufferSize` "Use maximum Buffer size", `raatUsePowerOfTwoBufferSize` "Use power-of-2 Buffer sizes", `raatNastyFormatProbe` "Work around devices that misreport capabilities", `raatBufferSize` / `devialetBufferSize` "Buffer size" ("Default", then ms), `outputChannels` "Channel layout", `enableStereoChannelMapping` "Send stereo/mono content as <layout>", `swapRearAndSurroundChannels` "Swap rear and surround channels", `outputMixing` "Multichannel mixing" ("Channel mapping only", "Downmix as needed", "Downmix and Upmix"). `call zoneSetupRestoreDefaults` is "Load defaults"; `call zoneSetupIdentifyBridged {product}` sets the bridged device's product ("Bridge device", `null` clears); `call zoneSetupIdentify {product: null}` is the picker's "Clear". The dialog title is "Device setup".
- Volume limits "Reset": `call zoneSetupVolumeLimitsReset` (the device's own min / max, the comfort limit at max); `setup.volumeLimits.canReset` is its sensitivity.
- The device picker (`dialog_device_picker`: "Find your device" - "By selecting your device Roon can use the proper artwork and audio settings for your setup.", "Search by model name or manufacturer", "All manufacturers", "Possible matches", "No devices found that match \"<filter>\"", "Reset filter", "Current device" / "Clear", in the enable flow "Enable this device" and "My device isn't here"): `call zoneSetupVendors {filter?, device?, bridged?}` fills `zoneSetup.vendors [{oid, name, image}]`; `call zoneSetupProducts {filter?, vendor?, device?, bridged?}` fills `products` (a vendor's page with `vendor`; the auto-detected "Possible matches" with `device` = the audio device oid, `bridged` for the bridged one). Products carry `lineArt` (an image key).

## Audio devices (Settings > Audio)

`audioDevices` keeps its shape (`[{host, ip, os, version, devices}]`, the last group "Networked & Other") and adds, per RAAT server group: `oid`, `machineId`, `isCore` (the Core's own RAAT server: header "Connected to Roon Server" - "These devices are connected to your Roon Server directly."), `isThisMachine` (loomd's host by machine name: "This PC"), `configVersion`, `refreshing` ("Refreshing..."). The other group now also lists Devialet, Meridian, Songcast Direct (kind "Linn") and Sonavox devices. Per device: `endpointOid`, `productState` (`candidate_match` = identify before enabling), `productOid`, `productName`, `statusText` (Roon's: "Disabled", "Enabled", "Enabling...", "Device initialization failed", "Device not found", "Invalid configuration", "Failed: <error>", "Unexpected: <status>"), `statusFailed`, `errorMessage`, `isHdmiPort` / `sinkConnected` / `hdmiText` ("Display connected" / "No display connected"), `isSystemOutput`, `outputText` ("Audio will play out the default device." or the driver "ASIO", "WASAPI", "ALSA", "CoreAudio", "Android"), `outputName`, `connectionText` ("<ip>, via AirPlay2", "via KEF streaming", "via Sonos streaming", "via Devialet AIR", "via Linn streaming", "via Sooloos streaming", "via Chromecast streaming", "via Squeezebox streaming"), `listSection` (`raatServer`, `roonReady`, `roonTested`, `other`, `squeezebox`, `hqplayer`: Roon's "Roon Ready", "Roon Tested", "Other network devices", "Squeezebox", "HQPlayer"; `roonTested` is a networked device whose product is Roon Tested, inferred), `supportsDeviceSetup` (the menu's "Device setup"), `canRetry` ("Retry", a failed RAAT server device), `canRemove` ("Remove", HQPlayer), `supportsForceExit` ("Force Exit"), `notCertified` ("Uncertified": "This device has not been certified by Roon Labs and may not function properly."; dialog "There's a problem with this device." ...), AirPlay `requiresPassword` / `requiresVerification` / `pinStarted`, `hasDeviceInfo` and `deviceInfo {version, raatVersion, configUrl ("Configure device"), serial, vendor, model, softwareVersion, roomName (Songcast Direct), firmwareUpdateRecommended, firmwareText, networkMode, networkText ("WiFi connection" / "Ethernet connection"), signalText ("<dBm> dBm, <bars> bars") (Devialet)}` for the "Device info" popup.

Commands (all `call`): `audioDeviceRefresh {server}` ("Scan for devices"; failure: "Error refreshing device list: <status>"), `enableAudioDevice {oid, password?}` (the real device type is read from the object; AirPlay sends the code or password, `Unauthorized` gives "AirPlay code not accepted. Please try again." / "AirPlay password not accepted. Please try again."), `airplayStartPin {oid}` (the device shows a code; `pinStarted` turns true, then ask "Enter the code shown on <name>"; with `requiresPassword` ask "Please enter your AirPlay device's password" at once), `enableAudioDeviceAs {oid, product}` (a `candidate_match` device: BeginSetup, SetProduct, Commit, then Enable; `product: null` enables it as it is), `retryAudioDevice {oid}` (`RaatServerAudioDevice::Retry`; `resetAudioDevice` stays for older frontends), `forceExitAudioDevice {oid}` (`RaatAudioDevice::ForceExit()`), `removeAudioDevice {oid}` (`HQPlayerAudioDevice::Remove`), `disableAudioDevice` and `renameAudioZone` as before, `zoneSetupBeginDevice {oid}` (above).

## Signing in and the first run

The Core signs in; loomd starts it, passes the browser's answer on and says where it stands. No password, code or token is ever in a prop or a log.

Prop `onboarding` `{step, login?, license?}`: what stands between this server and music. A frontend shows the step over everything else and leaves it when `step` is `""`.
- `step: "login"` (`login.broo` `win_login`): the server has no Roon account, or has to sign in again. `login {state: "idle"|"starting"|"waiting"|"checking"|"failed", supported, url, text, error}`. `call accountSignIn` asks the Core for the address (`waiting`, `url`): the frontend opens it in the browser, which ends at `roon://login?code=...`. The desktop entry hands that to `loomd --open-url`; `call accountSignInCode {url}` takes a pasted one (or the bare code). `accountSignInCancel` goes back to `idle`. `supported: false`: the server is too old for it (`Accounts.IsSSOSupported`).
- `step: "license"` (`win_nolicense`): `license {kind: "none"|"expired"|"move"|"issue"|"offline", title, text, server, machines: [{id, name}], busy, error}`. `accountRetry` asks again, `accountUseMachine {id}` puts this server in that one's place (`Accounts::BumpMachine`), `accountLater` hides it until the next connection. `call accountSignOut` signs the server out.
- `step: "folders" | "services" | "audio"` (`win_wizard_folders`, `_streaming`, `_audio_devices`): after a sign-in made here, or on a server that has neither a music folder nor a service; once per server (`onboarding/done_<core id>` in `Loom.conf`). The pages are made of the `storage`, `serviceLogins` and `audioDevices` props and their calls. `onboardingNext`, `onboardingBack`, `onboardingSkip`.

`serviceLogins` rows add `signInHow` (`"browser"` TIDAL, KKBOX, nugs; `"password"` Qobuz; `"code"` Dropbox; `"token"` ListenBrainz; `""`: Loom can't, `signInNote` says why), `canSignIn`, `canSignOut`, `canRetry`, `canDisable` (off is `status: "Disabled"`).

Prop `signIn` `{id, name, how, state: "starting"|"waiting"|"checking"|"done"|"failed", url?, error}`, `{}` when there is none: the one sign-in going on.
- `call serviceSignIn {id}` (`browser`, `code`): `waiting` with the `url` to open. The browser services then finish by themselves (the Core asks for five minutes); Dropbox shows a code, sent with `serviceLogin {id, code}`.
- `call serviceLogin {id, username, password}` (Qobuz), `{id, token}` (ListenBrainz: checked with listenbrainz.org first, then put on the profile), `{id, code}` (Dropbox).
- `serviceSignInCancel` gives up (the Core stops asking), `serviceSignInClear` drops a finished one. `serviceSignOut {id}`, `serviceRetry {id}` (with the saved sign-in), `serviceEnable {id, on}`.

Links: `{"cmd":"open","shareLink":"roon://..."}` takes `roon://login?code=` and `roon://refreshaccount` as well as `roon://open/...`.

## Settings that need the Core

All `call`s; the props follow by themselves.
- `serverSettings.streaming {supported, value: "None"|"Tidal"|"Qobuz"|"KKBox", options:[{value,label}]}` ("Streaming content preferences" - "Choose what content your Roon Server prioritizes for radio, artist discographies, search results, and other recommendation features in Roon. When available, Roon will always feature the highest quality content from your library.", dropdown "Streaming service preference": "No preference", "Prefer TIDAL", "Prefer Qobuz", "Prefer KKBOX", the last three for signed-in services; `supported` needs the Core's V2 flag and a signed-in service): `corePreferredStreamingService {value}`.
- `serverSettings.server` adds `serialNumber`, `vendorVersion`, `ipAddress` (the "Device info" popup: "Roon Server version", "Hardware Serial number", "Vendor version", "IP address"). `serverSettings.arc` adds `testing` / `testStatus`: `arcTestConnectivity` ("Perform Connectivity Test", "Testing..."), `arcSetPort {port}` (`null` or "" = automatic, "Reset"; 0 = off; else 1024..65535; "Port" field, error style on `ManualPortInUse`).
- `storage` adds `itunes {supported, defaultPath, locations:[{oid, name, isOnline, isEnabled, offlineReason, canRemove}]}` ("iTunes Libraries (Roon 1.2 and older)"; remove one with `storageRemove {oid}` after Roon's `win_confirm_legacy_itunes_remove` texts), `importLocations [{oid, name, isOnline, offlineReason, freeMb, freeText ("<N> GB free"), current}]`, `importLocation` and `importLocationMissingText` ("The current import location is not available. Please select another."): `storageSetImportLocation {oid}`.
- `serviceLogins` rows add `connectedTo` ("server" | "profile": the "Connected to your server" / "Connected to your profile" lists), `profileName` (the profile list's header), `upgradeText` ("Upgrade your <service> account"), `streamingQuality {supported, value, options, emptyText}` (TIDAL "Max", "High", "Low (320 kbps)", "Low (96 kbps)" or "Master", "HiFi", "High", "Normal"; Qobuz "Hi-Res 24-Bit / up to 192 kHz", "Hi-Res 24-Bit / up to 96 kHz", "CD 16-Bit / 44.1 kHz", "MP3 320 kbps"; KKBOX "24bit Hi-Res Quality", "16-bit CD Quality", "320k"; nugs "Best quality available", "AAC"; "No stream formats available"), `librarySync {supported, syncing, lastSyncMs, text}` ("Last library sync", "Syncing library now", link "Sync library now"), Last.fm / ListenBrainz `scrobbleRadio` ("Scrobble tracks from Live Radio"). Calls: `serviceSetStreamQuality {id, value}`, `serviceSyncLibrary {id}` (TIDAL, Qobuz, KKBOX), `profileScrobbleRadio {service: "lastfm"|"listenbrainz", on}`.
- `profile {id}`: this loomd's profile (`profileId`; Roon keeps the choice per client). Home starts over empty and loads as the new profile, and the lists and pages opened so far (album, artist, composition, genre, playlist, tag, folder, search, Discover and `loadList` pages) are asked for again by loomd itself: a frontend only sends the call.
- `editProfile {oid?, name?, birthDate? ("YYYYMMDD", "" removes), imagePath? (a local file loomd reads and sends as it is), removeImage?}`: `win_edit_profile`'s Save (`Profile::Edit`; only what changed). `profiles[]` rows carry `birthDate`. Errors: "Could not load image file".
- `backups` adds `restoreSupported`, `restore.text` / `restore.resultText` (Roon's progress and result sentences: "Preparing", "<N>%", "Restoring files", "Cleaning up", "Completed", "Restore canceled", "Restore successfully completed. Please relaunch to continue.", "Restore failed. ..."), `deleting {state, percent, stalled, done, result, text}` ("Locating Selected backup Files", "Deleting selected backup files", "Stalled due to network issues"). Calls: `backupScheduleAdd {secondsAfterMidnightLocal | secondsAfterMidnightUtc, secondsBetween, kept (2..99), location (a folder from storageDrives / storageEntries)}`, `backupScheduleEdit {oid, ..., location?}` (`dialog_edit_backup`; errors "Invalid path specified", "Network error: Please check your connection", "Network time out: Please check your connection", "Backup destination already exists at this directory", "Backup in progress. Please save after backup is complete.", "There was an Unexpected error: <status>"), `backupScheduleRemove {oid}` ("Are you sure you want to remove this backup destination?" - "This will not remove any backup files."), `backupDelete {location, machineId, backupName}` (after "Confirm delete"), `backupDeleteCancel`, `backupDeleteRetry` (while stalled), `backupDeleteClose` ("Hide"), `backupRestore {location, machineId, backupName}` (after "Confirm restore"; the Core restores and relaunches, loomd reconnects), `backupRestoreClear`.
- Extension settings (`dialog_extension_settings`): `extensions[]` rows carry `supportsSettings`; `extensionSettingsOpen {oid}` fills that row's `settings {loading, title, version, settings: {layout, values, has_error}, saving?, result?: {status, ok, dryRun, errors, message}}` (the extension's own JSON). `extensionSettingsSave {values, dryRun?, feedback?}` (Roon saves with a dry run first for the field errors; a real save that succeeds closes it), `extensionSettingsButton {buttonId, values}`, `extensionSettingsClose`.

## Search autocomplete

`call searchSuggest {terms}` (send after your own debounce) fills prop `searchSuggest`; `call searchSuggestClear` empties it. `{terms, state: "Complete"|"Timeout"|"Error"|"Cancelled", notice, loading, rows:[{suggestKind: "text"|"artist"|"album"|"track"|"work"|"tag"|"playlist"|"genre", kind, title, subtitle, image, key, oid, local, score}]}`: rows arrive ranked; `text` rows are query suggestions; the others are the usual row maps of their kind. Enter or "See all results" is the existing `search`. `notice`: Timeout "Can't connect to Roon Search. Library results only.", Error "Can't connect to Roon Search.". Other texts: "See all results", "No results found", "Recents" (`recentSearches`).

## Waveform

Prop `waveform` `{available, points:[0..255]}`: the playing track's 2000 display points of the selected zone, empty and `available: false` until the Core has analysed the file (library tracks only, as far as is known). It is replaced when the track changes; the seek bar draws one bar per point (amplitude = mean of two neighbours, bar height at least a minimum), the part left of the progress in the progress colour. Setting texts: "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working."

## Artist extras

`call openArtist` now also loads prop `artistExtras` (or send `call artistExtrasLoad {key}`): `{key, essentials:{supported, loading, failed, expiresMs, items:[{image, track, album, year, clipUrl, clipLengthMs, sharer:{name, avatar}, collection, roonTrackId, dropId, dropTrackId}], forYou:{count, headline, clumpLabel, tracks:[{title, album, image, year, roonTrackId}]}}, concerts:{loading, failed, featured:[...], all:[...]}}` with concerts `{id, name, artists, type, url, date, endDate, venue, location, distance, canceled}`. `clipUrl` is a plain https audio clip (m4a): the client plays it itself, not through a zone; refetch after `expiresMs`; `failed` means keep the old strip. `call essentialsHide {hidden}` hides / shows Essentials for the open artist ("Hide Essentials for this artist" / "Show Essentials for this artist"). Texts: "Discover the Essentials", "Essentials to explore", "Unmute your device to play Essentials", settings "Show Essentials on artist pages" - "Shows a strip on artist pages, with quick access to the artist's Essentials.", "Upcoming Concerts", "No upcoming concerts". Whether the strip shows (setting, `supported`, non-empty) is the frontend's call.

### Essentials deck (loomd2)

Roon's deck over the artist page (`essentials_hero` on the desktop, `essentials_sheet` on a phone; client models `DropsDeck` /
`DropsDeckCard`, rules in `Roon.Essentials`): the clips play on this device, not through a zone ("Drops play on this device, not
through your Roon zone."), so playback, the card motion, LEFT / RIGHT / ESCAPE and the volume / mute stay in the frontend. loomd
serves the cards' links:

- `essentialsDeckLoad {focus}` (the open artist's `artistExtras.essentials.items`) -> prop `essentialsDeck {key, focus,
  listenLaterSupported, cards, outcome}`. Each card's track is looked up with `Library::GetDropsTrack(string RoonTrackId)`, one at a
  time, nearest the focused card first (later before earlier, `DropsCardLinks.NextToResolve`); send it again with the new `focus`
  when the user moves, and again after `artistExtras` is refetched (the clip URLs expire: the cards keep their lookups and take the
  new URLs). The cards follow changes of their tracks and albums at the Core. `essentialsDeckClear` drops it.
- A card: `{index, dropId, roonTrackId, image, clipUrl, clipMs, trackTitle, albumTitle, subtitle, sharer, sharedBy, resolving,
  settled, failure ("no_track" | "lookup_failed" | ""), trackOid, albumKey, albumKnown, listenLaterReady, listenLaterTarget
  ("track" | "album" | "none"), inListenLater, menu}`. `subtitle` is `DropsDeckRules.Subtitle` ("<album> · <year>", the album, the
  year or ""); `sharedBy` is "Shared by: " + the sharer's name ("" without one; tapping it opens the Drops info dialog); the
  track title is a link to the album (`albumKey`). The listen-later toggle shows when `listenLaterSupported` and
  `listenLaterReady`, lit when `inListenLater`.
- `essentialsListenLater {index}`: `DropsDeckCard.ToggleListenLater`: adds when the card's target is not in Listen Later, removes
  when it is (`Library::SetListenLaterState(Sooid, TrackBase | AlbumBase, Pending | None)`); a track the Core answers NotFound
  while adding falls back to its album, which is the card's target from then on. A second tap while one is on its way does
  nothing. Then `outcome {index, target, change: "added" | "removed" | "none"}` (Roon's `done(target, change)`).
- `menu` is `menu_essentials_card`: "Go to album" (`goAlbum`, `open {page: "album", key}`, only when `albumKnown`). Roon's
  "Contribute Essentials" entry is Drops contribution, a Roon-account service (Roon identity): loomd has no such entry.
- The Drops info dialog (`dialog_drops_info`, from "Shared by"; Roon also opens it from "Contribute Essentials", which Loom drops; the two origins differ only in
  Roon's analytics): the Drops logo, "Share the part that hits.", "Drops is a music discovery app built around short song clips.
  Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly
  what they heard in it.", "Make your own Drops, save finds to collections, and follow people whose taste you love.", the pills
  "No thanks" (closes) and "Get Drops" (Roon Drops is Roon identity: Loom offers no link there). It has no Core call.
- Roon's "create" surface (`dialog_drops_create`, the artist page's "For you" nudge) and its calls (`dropsCreateLoad`,
  `dropsCreateInstalled`, prop `dropsCreate`) are Drops contribution, a Roon-account service tied to Roon identity: loomd2 has
  none of them (removed 2026-12-02). `artistExtras.essentials.forYou.tracks` rows keep `mediaTrackId`.

## Now Playing: bio performers (loomd2)

Roon's Bio page shows `np.bioperformers[np.bioindex]`: the playing track's `track_performers_summary` (the album's main
performers, the main-performer credits, conductors on a Classical album, ensembles when the work is interesting; Various Artists
dropped when anyone else is there) kept to those `IsComposerInteresting` or `IsPerformerInteresting`, then to those whose
biography Roon has (`Library::GetPerformer`, then `GetLocalizedEntityText(..., "biography", editorial sources)`), in that order.
While Now Playing's details are on, prop `nowPlayingBio {trackOid, performers: [{key, oid, name}], index}` lists them (it grows as
the biographies answer) and `nowPlayingArtist` is `performers[index]` (the first one by default; the main performer until one is
known). With two or more Roon draws a dropdown arrow by the name (`menu_performer_bio_selector`: the list, the current one
marked); `call nowPlayingBioIndex {index}` picks one and `nowPlayingArtist` follows. The pick is kept by performer (a late
answer for an earlier person doesn't move it); the list is built again while people of the track are still arriving.

## Roon Radio feedback

`call radioFeedback {id: <queue row id>, key}` and `call radioThumbDown {id}` (like `radioThumb`; only when `radioInfo.supportsFeedback`). Keys and labels: `dislike` "I don't like this track", `not_right_now` "I don't want to hear this right now", then under "This doesn't fit": `bad_for_seed` "Not related", `bad_for_radio` "Bad for radio", `holiday` "Holiday music". The daemon answers with the message "Got it! your feedback helps improve Roon".

## Live Radio

New `loadList` names (rows are station rows like `myliveradio`): `localradio {radius, languages:[...], ordering?}` (Local stations: `radius` 25, 50, 100, 250 or 500 in the unit of the user's choice, the Core takes the number; `ordering: "popular"` is Popular stations without a radius) and `recentradio` (Recently played). `call liveRadioLanguages {radius?, ordering?}` fills `liveRadio.languages`. Station editor: `call liveRadioStationEdit {key}` (a station row's `key`) fills `liveRadio.stationEdit {key, name, description, website, location, frequency, band, languages, urls}`, `call liveRadioStationSave {key, ...}` writes it back (every field, the image and Roon's error texts: see "Streaming catalogs and Live Radio pages"), `call liveRadioStationClose`. Texts: "Local stations", "Local stations radius", "25 mile radius" ... "500 mile radius", "25 kilometer radius" ..., "Languages", "By popularity", "By frequency", "Recently played", "Popular stations", "Edit station", "Image", "Add image".

## Streaming shelves: TIDAL, Qobuz, KKBOX, nugs

`shelf {service, method, key}` loads `<Service>::<method>(int offset, int count, ...)` into model `shelf:<key>` (keys are the frontend's; by convention `<service>/<method>`, e.g. `shelf:tidal/GetNewAlbums`). `more: true` loads the next 50; `count` (1..100) sets the first page's size instead of 50. The method names are the Core's; the full table with each method's row type is `allShelfSpecs()` in `intern/GapCalls.h`.

TIDAL, in the order of Roon's TIDAL page (desktoptidal.broo): WHAT'S NEW "Mixes for you" `GetDailyMixes`, "Recommended new tracks" `GetNewTracks`, "Suggested new albums" `GetNewAlbums`, "Popular playlists on TIDAL" `GetPopularPlaylists`, "Your listening history" `GetHistoryMixes`, "Just updated" `GetRecentlyUpdatedPlaylists`; EXPLORE genres (`GetGenres`, then `kind: "genre"` with `name` + `path` for `GetGenreAlbums` / `GetGenrePlaylists` / `GetGenreTracks`), "HiRes: Headphone Classics" `GetHiResHeadphoneClassicsPlaylists`, "Staff Picks: Albums / Playlists / Tracks" `GetRecommendedAlbums` / `GetRecommendedPlaylists` / `GetRecommendedTracks`, moods (`GetMoods`, then `kind: "mood"` for `GetMoodPlaylists`), "Top albums" `GetTopAlbums`, "Top tracks" `GetTopTracks`, "TIDAL rising" `GetRisingAlbums`, "Rising tracks" `GetRisingTracks`; PLAYLISTS "New playlists" `GetNewPlaylists`, "Staff picks" `GetRecommendedPlaylists`, "Popular playlists on TIDAL" `GetPopularPlaylists`, "Essentials to explore" `GetEssentialPlaylists`; MY TIDAL COLLECTION (this is what Roon's help calls TIDAL "Collections": there is no other collection call in the API) "Favorite Artists" `GetFavoriteArtists` (artist rows), "Favorite Albums" `GetFavoriteAlbums`, "Favorite Tracks" `GetFavoriteTracks`, with Roon's empty texts "You don't have any favorited albums" and the load error "Failed to load aritists" (sic). Also in the table: `GetExclusivePlaylists`, `GetMastersPlaylists`, `GetMastersAlbums`, `GetForgottenFavoritePlaylists`.

Services are listed in `services` only while signed in. Qobuz album and playlist shelves take a genre filter: pass `path` = comma separated Qobuz genre ids (none = "All genres"; it is part of the shelf key). The ids come from the shelf `qobuz`/`GetGenres` (`parent` = a genre id for its children, none for the top level; rows `{key: <genre id>, title}`). nugs artist shelves show the performer of each `NugsArtist`. The nugs years grid, artists of a year, song and venue pages are shelves too (see "Streaming catalogs and Live Radio pages"); not wired: `GetPlaylistTrackLites`. A shelf that fails to load is in `modelStatus`.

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
- **Export.** `exportQueue(scope)` (`call queueExport {scope}`) fills prop `exportInfo {scope, loading, failed, count, tracks:[{trackId, oid, title, artist, album, albumArtist, trackNumber, mediaNumber, format, remote, filePath, httpPath, outputPath, tags:[{key, value}]}], manifestCsv}`; `clearExportInfo()` empties it. Roon's Export is not a CSV: the client asks the Core for `Library::GetTrackExportInfoForTracks`, then copies each audio file into a folder the user picks (a local Core: `FilePath`, a remote one: HTTP GET of `HttpPath`), re-tags it with `FileTags` and names it `<album artist>/<album>[ (<version>)]/<[disc-]NN title>.<ext>` (`ExportTrack._ComputeOutputPath`, `ExportUtils.CleanPathComponent`; `.mqa` is added for MQA files). loomd does the Core call and the naming here (`outputPath`, before the "make the folder name unique" step, which needs the destination): one function (`daemon2/live/ExportNaming2`) names the file for both this preview and `exportRun`, from `MusicTags` of the file's tags alone (AlbumArtist, else Artist, else "Unknown Artist"; Album or "Unknown Album"; Title or "Unknown Title"; TrackNumber and MediaNumber, 0 when missing; a DISCNUMBER "1/2" is disc 1), the album's Version, MQA and the extension of the path the Core serves, CleanPathComponent on each part, then NFC (so an NFD accent, not being a letter, becomes "_" as in Roon). The rows' `title`, `album`, `albumArtist`, `trackNumber` and `mediaNumber` are the same tag values, falling back to the library's for display only; `call exportRun {dest}` then does the copying, re-tagging, cover, journal and M3U as Roon's client does ("Export to a folder" below). `manifestCsv` is a plain list (`Output path,Source file,Download path,Format`) of the same rows, for a frontend that wants to show or save the list. The `FileTags` decoding (a list of string pairs) and the tag names it uses for the file name are inferred. Texts: "Export", "Export completed", "Export failed to complete", "Select destination folder for export", "Clean up duplicates", "Exporting", "View exports", "To get a detailed view of your completed, failed, or in-progress exports, check the exports list.".

## Alerts

Prop `alerts {working, items:[{id, kind, severity: "info"|"warning"|"error"|"progress", title, text, detail?, progress?:{done, total}, complete, action?:{label, target | url}}], toasts:[{id, type, sender, name, textKey, parameters, text, atMs}], count, total}` (toasts as Roon shows them: an alert for another zone than the selected one is left out, a repeat of a shown one (same sender, text, type, `ip_address` and `access`) is dropped, the same alert id replaces its entry): `working`: what Roon's icon spins for (import, rescan, playlist sync; exports are `exportRun`), not the metadata improver or audio analysis; the warning triangle's list; `count` is the rows that need attention (severity `warning` or `error`: bind the triangle to it), `total` every row, including finished and in-progress work ("Adding music to library: Complete" stays listed). Roon has no list call: its script (`topbar.background_work` -> `dialog_bgwork`, plus `topbar_nag_alert`) builds it from the Core's `Broker.BackgroundWork` status objects, the automatic backups' status and `Account.Nag`; loomd does the same and republishes on any of their updates. `kind` is `import`, `rescan`, `reidentify`, `metadataUpdate`, `analysis`, `images`, `improver`, `sync`, `bgworkStale`, `backup`, `storage`, `service` ("TIDAL login failed", "Upgrade your TIDAL account") or `nag`; `action.target` is a settings page (`settings/backups`, `settings/library`, `settings/storage`, `settings/services`). Roon's texts: "Adding music to library:" - "Of N tracks, X added, Y identified" / "Complete" (with "Adding music to your library involves locating your music files and organizing them into albums. ..."), "Rescanning files:" - "Your files and folders are being re-scanned to extract metadata and locate artwork.", "Metadata improver:" - "... is having trouble verifying your connection with our servers, so metadata improvement has been paused. ...", "Automatic backups:" - "Scheduled backup failed" with "An automatic backup task you've previously scheduled was attempted, but failed to complete successfully. View your Automatic backups to Learn more." and "View automatic backups", "Time for background work:" - "Scheduled metadata updates haven't run in 7+ days." with "View Details", "Matching tracks to your TIDAL playlists:" - "Syncing", "It looks like one of your Storage locations could be offline. Go to Storage settings and make sure everything is connected." with "Storage settings". `snoozeBackgroundAlert()` is Roon's "Remind Me Later" (`BackgroundWork::SnoozeAlert()`). `toasts` are the `Broker::AlertIssued` events, the last 20. `text` is what Roon's alert window (`win_alert`) shows for `textKey` + `parameters`, the client's own table (alerts.broo:321-366), e.g. `skipped_unavailable_tracks` {count: "2"} -> "2 tracks skipped due to unavailability.", `playback_error_endpoint_lost` -> "Roon lost control of the Audio device.", `swim_offline_network_error` -> "Network error: Limiting Roon Radio to library". The AirPlay ones name the zone (`zone_name`) and the AirPlay device with the alert's `ip_address` (Settings' AirPlay devices, a disabled one first): "Kitchen needs to be paired again.", "<zone> only accepts AirPlay from some senders. ..." (`access: "restricted"`), "<zone> cannot play from Roon. It refused both AirPlay 2 and AirPlay 1.", "<zone> did not allow Roon to play. Play again, and click Allow on the Mac.", with Roon's generic sentences when neither is known. A key Roon's table doesn't have shows as the key itself, as in Roon (`kkbox_account_error`, `kkbox_media_slow`, `nugs_media_slow`, `upnp_multicast_listen_failed`). Toasts have no title in Roon. The `items` rows already carry Roon's `title` and `text`.

Inferred, to check with a live Core: which row shows when (the script isn't readable), the 7-day staleness, the backup-failed condition (last failed attempt newer than the last success), the titles for the operations Roon's strings don't name (Re-identifying, Updating metadata, Analyzing audio, Retrieving images), the event argument and the `IDictionary<string, string>` blobs' decoding.

## Discover

`loadDiscover(birthYear?, maxCount?)` (`call discoverLoad {birthYear, maxCount}`; zero or none = the defaults below) fills prop `discover {loading, failed, birthYear, shelves}` from `Library::GetDiscoverData(GetDiscoverDataParameters{ProfileId, BirthYear, MaxCount})`; `clearDiscover()` disposes the result. `shelves` keys, with the row fields they add to the usual album / artist / work / track rows: `works`, `mainPerformers` (`biography`, `classicalBiography`, `year`; Roon's label "Featured Artist"), `releasedInThePast` (`period`: `week` | `month`), `recentlyImported` (`importedMs`: the album's import time, for Roon's "Added Today" / "Added Yesterday"), `recentlyReleased`, `blastFromPast` ("Blast from your past"), `fromMuchPlayedStyle` (`style`), `trackCollaborations` (the track row plus `people`), `collaborators` (as `mainPerformers`; Roon's label "Featured Performer"), `labels` (`label`), `styleDecades` (`genre`, `genreImage`, `decade`), `labelDecades` (`label`, `decade`), `styles` (`genre`, `genreImage`), `decades` (`decade`), `hotTracks` ("Hot Track"). Album rows may carry `review`. `year` on performer rows is the performer's birth year (`PerformerLite.BirthDate`), left out when the Core has none. The Core picks `MainPerformers` at random among popular performers with images (DiscoverResult.Discover_GetMainPerformers), not by birthday: the "Born today in 1970" text in Roon's files is a fixed placeholder in the component library's view-all card, never filled in. Defaults follow Roon's own Discover page (explore ui, `get_discover_data`): `MaxCount` 10, and `BirthYear` the profile's `BirthDate` year only when it is at least 25 years before now (else 0). The page's layout, shelf titles beyond the quoted ones and "Featured ..." headings are the frontend's.

## Home statistics lists

`loadHomeStatsMore(kind, period?)` (`call homeStatsMore {kind: "artists"|"albums"|"genres", period}`; no period = the Home card's) fills prop `homeStatsMore {kind, period, periods, loading, failed, max, rows}`: the modals "Your top artists" (Core cap 50), "Your top releases" (cap 50) and "Your top genres" (uncapped), each with its own period dropdown (`week`, `month`, `year`, `alltime`: "Last week", "Last month", "Last year", "All time") and `rows` ordered by play time with `minutes` (and `max` for the bars; artist and album rows are the usual rows, genre rows `{key, oid, title, image, minutes}`). It is its own `GetProfileStats` call, so the Home card's period doesn't move; `clearHomeStatsMore()` discards it. The Home `stats7.genres` rows now also carry `key`, `oid` and `image` (the genre photo tile).

## Year On Record (loomd2)

Roon's yearly recap. The Core (2.76 build 1736 or later) computes it per profile from Roon and ARC plays; Roon's own client shows it in a web page, Loom draws it from the same data. Not in ARC: `arcd` has no such call.

Prop `libraryStatus.yearOnRecord` (bool): the Core offers it (`Library.SupportsYearInSound` and a non-empty `Library.YearInSoundUrl`, the test Roon's gift button uses). Frontends show the entry only then.

Calls: `yearOnRecordOpen` (loads it with `Library::GetYearInSoundRecap(Profile)`; while the answer is `pending`, loomd asks again after the Core's `RetryAfterSeconds` until it is closed), `yearOnRecordClose` (stops asking, empties the prop), `yearOnRecordSavePlaylist`, `yearOnRecordPlay`, `yearOnRecordListenLater`, `yearOnRecordSoundtrack`. If the UI that opened it, a client that opened it with `{hold: true}`, or the client that started its music disconnects, loomd closes it.

Prop `yearOnRecord`:

| Field | Meaning |
|---|---|
| `status` | `loading`, `pending`, `ok`, `none`, `error`; the prop is `{}` while closed |
| `title`, `text` | the message for `pending`, `none` and `error` |
| `canRetry` | `error` only: offer "Try again" (`yearOnRecordOpen`) |
| `year` | the recap's year (January still shows the past one) |
| `pages` | the pages in order; a section the Core left out, or one that fails its test, has no page |
| `playlist` | `{state: "" / "busy" / "saved" / "failed", text, name}` of Save as a playlist |
| `play` | `{state, text}` of playing the top tracks |
| `listenLater` | `{state: "" / "busy" / "added" / "failed", text}` of the "Start <year> with" album |

Its music: Roon plays one of the year's most played tracks quietly behind the recap, on the device that shows it. The Core picks the track and hands it out as PCM (`Library::OpenYearInSoundSoundtrack`, `ReadTrackAudio`, `CloseTrackAudio`; needs `Library.SupportsTrackAudio`); loomd plays it through PipeWire on the default output, looped with a short crossfade, fading in and out. It goes to no zone, and the Core learns how much was heard, as from Roon's own client. A zone that plays through this device's system output is paused when the music starts, and the music pauses when such a zone starts.

`yearOnRecordSoundtrack` takes one or more of: `{action: "start"}` (once, when the recap is on screen with `status` `ok`), `{action: "pause"}`, `{action: "resume"}`, `{volume}` (0 to 1), `{muted}`, `{sharing}` (`true` on the page that shares: silent there, back on `false` unless it was paused by hand).

Prop `yearOnRecordSound`: `{state: "playing" / "paused", volume, muted}`, or `{}` when there is no music: not started, no track, no sound output, or closed. `volume` is 0 while muted; loomd remembers the level.

`none` covers both no listening at all and too little of it (under 15 hours, or neither an artist with an hour nor three albums that count).

Every page has `kind`, `eyebrow` (its small heading) and `fact` (its one-line summary for the closing list). Texts are finished English. A *rich text* is a list of `{t, s?}` runs; `s` is `num` (a figure to stand out), `title` (a record's title) or `em`; join the `t`s for plain text. An *album* is `{title, artist, image}`; `image` is a Loom image key, an `https://` or `data:` URL, or empty. Durations are finished texts ("48h 07m"), shares whole percents unless noted. Empty texts and lists are left out of the picture.

| `kind` | Fields |
|---|---|
| `opening` | `headline`, `lines[]`, `began` (rich), `albums[]` (the collage, biggest first) |
| `timeWellSpent` | `headline`, `minutes`, `minutesText`, `unit`, `comparison`, `streak`, `days` (texts), `calendar {from, through, played[]}` (ISO dates with music) |
| `topArtist` | `name`, `image`, `time`, `share` (text), `discography` (rich), `also`, `albums[]` with `played`, `more`, `moreImages[]` |
| `soundedLike` | `headline` (rich), `line`, `albums[]` |
| `yourComposer` | `name`, `image`, `line` (rich), `hook` (rich), `performers[] {name, time, albums[]}` (albums with `work`), `others {name, detail, time}` or `{}` |
| `creditedPerformer` | `name`, `image`, `line` (rich), `summary`, `groups[] {label (rich), albums[]}` |
| `genres` | `headline`, `line` (rich), `top[] {name, share, artist, album, image, round}` (three), `rest[] {name, share}`, `othersShare` |
| `shelf` | `headline` (rich), `line`, `tiles[]`: `{month}` or an album with `lead`; `more` |
| `startToFinish` | `headline` (rich), `line`, `albums[]`, `more` |
| `biggestMonth` | `month`, `headline`, `line` (rich), `calendar {year, month, played[]}` (days of the month), `through`, `albums[]` with `time`, `note` |
| `soundOfYourYear` | `headline`, `line`, `note`, `bars[] {label, share, parts[] {label, share}}` (lossy, CD quality, hi-res), `sources[]` |
| `topAlbums` | `headline`, `albums[]` with `time` and, on the first, `note` |
| `topTracks` | `line`, `tracks[] {rank, title, artist, album, image, plays}`, `canSave` |
| `forNext` | `headline`, `reason` (rich), `album`, `year`, `canAdd` |
| `endCredits` | `headline`, `rows[] {role, name}`, `months[] {month, tracks[] {title, artist}}` |

## Share link and Essentials settings

`loadShareLink(kind, oid)` (`call shareLink {kind: "album"|"track"|"artist", oid}`; no oid = the open page's) fills prop `shareLink {kind, oid, loading, url, failed}` via `Sharing::GetShareLink(Sooid, AlbumBase | TrackBase | PerformerBase)` (the "Share" menu entry that copies a link; the image share cards are in "Export and share", the Imgur upload stays the frontend's). `showEssentialsForAllArtists()` is Settings' "Show Essentials for all artists" (`ShowDiscoveryStripForAllPerformers`); `loadEssentialsHiddenCount()` (`call essentialsHiddenCount`) asks `GetHiddenDiscoveryStripCount` and puts it in `artistExtras.essentialsHiddenCount`. `artist.essentialsHidden` and `artistExtras.essentialsHidden` say whether Essentials is hidden for the open artist (`Performer.IsDiscoveryStripHidden`, the flag behind "Hide Essentials for this artist" / "Show Essentials for this artist"; send `essentialsHide {hidden}` to flip it).

## Round 3 additions

- Album `versions` rows carry `primary` (the "Primary version" marker: a row of the version group that is not a duplicate of another; `show_is_primary` is not readable, so this is `AlbumLite.IsDuplicate` inverted: inferred) and `isDuplicate`.
- `oid` (the PerformerLite object, what item menus take) is now on: the album page's `credited` tiles, the `performedBy` / `composedBy` / `lyricsBy` / `arrangedBy` / `mainPerformers` entries of track credits (now playing, album tracks, trackSheet, Home `featured.people`) and `album.artists` parts (only when the album's `MainPerformers` list has arrived; a part without an `oid` has only its `key`, the PerformerId, which is not an object id and must not be used for menus).
- `openAlbum {key, performer?}`: `performer` is the PerformerId (`artist.key`) of the artist page the album is opened from. When they are credited on the album but aren't one of its main performers (the "With ...", Appearances, Production and Compilations groups), the album prop gets `openFocus: {key, oid, name}`, and the page starts with a Focus on them: their tracks, "N tracks with <name>" and "View complete album". Seen in Roon 1732: John Lennon's page opens Young Americans and Abbey Road that way, Double Fantasy without. The artist page's album rows (`libraryGroups`, `discography`, `appearsOn`) of those groups carry `openFrom`, the value to pass as `performer`; rows without it open whole.
- `saveDailyMix(oid, name?)`: Home daily mix menu "Save daily mix": `Mix::GetItems`, then `Playlists::CreatePlaylistFromMediaIds` named "Daily Mix: <genre>" (the client's `mix_name_for_playlist`; a performer mix uses the performer's name the same way: inferred, the script's own call isn't readable).

## Newer Core features (loomd2)

What the Core gained up to 2.76. Each feature hangs on a flag the Core sends; without it loomd asks and sends nothing, and
a frontend shows nothing of it. `src/daemon2/live/LiveFeatures2.cpp` unless named otherwise.

`coreFeatures` (prop, always there; all `false` without a session): `{continueListening, copyAlbumEdits, displayDiscMetadata,
maintenanceExport, auxFilePreview, profilePlayCount}`. A frontend looks here before it offers an entry, a button or a row.

### Continue Listening

What the profile played elsewhere (another zone, or Roon ARC) and did not finish, to go on with in the selected zone.

`continueListening` (prop): `{supported, enabled, session}`. `session` is `null` (nothing to show) or

| Key | Value |
|---|---|
| `zoneId`, `zoneName`, `arc` | where it played; `arc`: Roon ARC on a phone (show its logo with the name) |
| `startedAt`, `state`, `kind`, `title` | as the Core sent them |
| `line`, `text` | the line under the title: `[{text, strong}]` (artists strong) and the same as one string, "With A, B, and more" or "A Radio" |
| `countText` | "12 tracks left", "1 track left" or "Miles Davis Radio" |
| `radio` | it stands for a radio: no progress ring, a radio look |
| `progress` | 0 to 1, what has played |
| `portraits` | at most three `{name, image}`; an empty `image` means initials |
| `image` | a cover, for when there are no portraits |

loomd asks again when the Core says so, and when the profile or the selected zone changes (the Core leaves out a session of
the zone that asks while it still plays). The tile is published once its pictures are known.

- `continueListeningPlay`: goes on in the selected zone. A failure is a `message`.
- `continueListeningDismiss`: the tile goes at once.
- `continueListeningSet {on}`: the Core's switch, for every profile and for Roon ARC too.

The tile is the first one of Home's recently played row, with the title "Continue Listening" and `line` under it. The switch is in
Settings > General: "Show Continue Listening on Home", "For every profile on this Roon Server, in Roon and Roon ARC".

### Copy edits to another version

`albumCopyEdits {from, to}` (album oids: the open album and one of its `versions` with `library: true`) answers with
`callResult {call: "albumCopyEdits", ok, status, text}`, `text` ready to show ("Edits copied: artist, credits, genres", or that there
was nothing to copy). The dialog says: "Choose the version to copy this version's edits to. Title, artist, original release and
recording dates, performers, credits, genres, tags and flags are copied. Edits the other version already has are kept. The version
name, its release date, label, catalogue number, images and track edits are not copied."

### Disc metadata

Whether an album's discs show their own title, cover, date and "Other versions" link.

- `album.hidesDiscMetadata`: on, and `discHeaders` hold the disc numbers only. The page is sent again when it changes.
- One album: the editor field `displayDiscMetadata` ("Disc metadata", a bool that can go back to the default), in `editInfo` only where the
  Core has it, and the revert row of the same key.
- Several albums: `editSave`'s `prefs.displayDiscMetadata`: `"display"` or `"hide"`.
- The library's default: `libraryMaintenance.import.DisplayDiscMetadata` (absent or `null` where the Core lacks it), changed with
  `importSettingsSet {changes: {DisplayDiscMetadata: true | false}}`. The Core's own default is `true`, and it ignores `null`: "reset" sends `true`.

### Library maintenance

`maintenanceLoad` also fills `libraryMaintenance.cleanUp`:

- `rows`: always three, `{key: "deleted" | "unconfigured" | "disabled", count, label, detail, split}`; `split` tells tracks from images and
  PDFs ("3 tracks, 2 images or PDFs"), empty where there is nothing to tell. The clean-up itself is still `libraryCleanUp`.
- `albums`: `{key, title, artist, text, tracks, more}`, the albums those files belong to ("Albums with deleted or unavailable files"); `tracks` are
  the first titles, `more` is "and 3 more" or empty.
- `note`: that the list is cut off, or empty.

`maintenanceExport {dir?}` ("Export to Excel"; LiveShare2.cpp) saves the list as `LibraryMaintenance-<ticks>.xlsx` in `dir` (the desktop folder without
one). `libraryMaintenance.export`: `{busy, state: "busy" | "saved" | "failed", text, path}`.

### Storage problems

What Roon OS says about its drives (LiveStorage2.cpp). `storage.issues`: `{key, kind, severity: "warning" | "error", drive, title, text, snoozed}`, `storage.issuesUrl`: Roon
OS' own storage page, there with the first issue. `storageIssueSnooze {key}` or `{keys: [...]}` is "Remind me tomorrow".

`alerts.items` has one entry for all that are not snoozed: `{id: "storage-problems", kind: "storageProblems", ..., action: {label: "View details", target:
"settings/storage"}, snooze: {label: "Remind me tomorrow", call: {command, args}}}`. `snooze` is a second button that sends `call`.

### Document previews

`album.documents[]` have `preview`, the image key of the first page, or empty. The Core draws none itself: Roon makes one when
somebody opens the document. So a frontend sends `documentOpened {id}` (the row's `id`; a folder row's `oid`) when it opens one; loomd draws the page with
poppler's `pdftoppm` and stores it, once, if the Core takes previews and has none. Without `pdftoppm` nothing is stored.

### A profile's play count

`trackMenu.menu` has `{id: "setPlayCount", label: "Set play count", oid, plays}` for a track of the library, before "Edit...". The dialog has a number field and
"Use recorded plays". `trackPlayCount {oid, count}` sets it for the profile in use; `count: null` goes back to the recorded plays. The answer is
`callResult {call: "trackPlayCount", ok, status, text}`, `text` being what to show under the field when it failed. The open album's `plays` follow.

## A newer Loom

`loomReleaseCheck {current}` (`current` = a release tag, "v1.0.0-beta.8") asks GitHub for the project's newest release and fills prop `loomRelease {current, newest, url}`; `newest` is empty while `current` is the newest, or was never released. Without an answer the prop stays as it was. Only the AppImages ask, when Settings > About opens: packages and Flatpaks are updated by their own tools. Works without a server, and in `arcd` too.

## Updates (Roon Server)

Prop `updates {supported, disabled, current, available, status, progress, wasJustUpdated, hasChangeLog, changeLog}` from `Broker.Updates`; `status` is `upToDate`, `checking`, `downloading`, `installing`, `available`, `pending`, `error` (plus the `language*` variants and `indeterminate`); `progress` is a percentage or null. Commands: `updatesCheck` (Roon's "Check for updates"), `updatesInstall` (the "Update" button: download, install, relaunch the Core; Loom reconnects by itself), `updatesRelaunch`, `updatesChangeLog` (fills `changeLog`).
- `library:tracks` rows also carry `artist` (the track performers, for the Tracks "Artist" column).

## Streaming catalogs and Live Radio pages

loomd2 only (backend batch 7 of `docs/roon-parity.md`). The props below are RoonController properties in `src/core` too.

**Load failures.** Prop `modelStatus` maps a model id to its last load failure: `{"shelf:<key>" | "list:<name>": {failed: true, status, network, text}}`; the entry goes away when the model loads again. `status` is the Core's (`NetworkError`, `NetworkTimeout`, `NotFound`, ...), `network` is true for the first two. `text` is Roon's line for shelves: "Error loading content" (`app.content_row_load_failed`), and "Failed to load aritists" (sic) for TIDAL's `GetFavoriteArtists` (desktoptidal.broo:536). `list:listenlater` gets an entry when `Library::GetListenLater` fails (the Core's status; loomd logs it too), and the Listen Later page then shows `page_reload`. Live Radio lists (`liveradio`, `radiocategories`, `localradio`, `recentradio`, `myliveradio`, and the category page lists below) carry an empty `text`: Roon only names them by analytics key (`library.radio_browse_network`); with `network` the page shows its network error in place of the sections, and "No stations match the current focus" when a language pick leaves every list empty.

**nugs pages.** More `shelf` methods for `service: "nugs"` (the key is the frontend's, as for every shelf):
- `GetAllPerformanceYears`: the Browse tab's years grid (`Nugs::GetAllPerformanceYears`). Rows `{kind: "decade", key, title: DecadeText, years: [int]}`, one per decade. Empty: "No years available".
- `GetArtistsByYear {year}`: the artists of one performance year (`Nugs::GetArtistsByYear(int)`, not paged). Artist rows plus `shows`, `albums` and `showsText` ("1 show" / "N shows"). Empty: "No artists available".
- `GetSongReleases {song}`: the shows of a song (`Nugs::GetSongReleases(string, int, int)`), paged with `more`. Album rows. Roon's page: header "Song" + the title, "1 show" / "N shows", "Live shows", a "Filter" box (client-side), empty "No releases found for this song", filter miss `No matches for "..."`.
- `GetReleasesByVenues {venues: [id]}` (or `venue`): the shows at a venue (`Nugs::GetReleasesByVenues(IList<int>, int, int)`), paged. Header "Location" + the venue name, empty "No releases found for this location".
- Every nugs artist row (these and `GetAllArtists`, `GetFeaturedArtists`, ...) carries `shows`, `albums`, `showsText` from the Core's `NugsArtist`; a click opens the artist page (its Shows tab: `tab=Shows` in Roon).
- The nugs tracks page ("nugs Tracks", "No tracks available") is a list the caller hands over; there is no call of its own.

**Search.** `searchView` gains `labels` (`{kind: "label", key: name, oid, title}`, `UnifiedSearchResults.Labels`; view-all title "All label search results for "<terms>""), `nugsSongs` (`{kind: "nugsSong", key: title, title}`) and `nugsVenues` (`{kind: "nugsVenue", key: id as text, id, title: name}`) for the "Shows" section with its "Venues" / "Songs" tabs (a song opens `GetSongReleases {song}`, a venue `GetReleasesByVenues {venues: [id]}`; the view-all titles are "All show location search results for "<terms>"" and "All show song search results for "<terms>"", empties `No venues match "<filter>"`, `No songs match "<filter>"`, `No matches for "<filter>"`, the filter is client-side), and `isClassical`: when true Roon draws the classical background and puts "Composers" and "Compositions" before "Live Radio", "Artists", "Albums", ...; otherwise they follow "Tags".

**Live Radio category page.** `call radioCategoryOpen {key}` (a category row's key) fills prop `radioCategory {key, oid, loading, failed?, status?, network?, name, description, image, locations, stationsTitle}` from `Radio::GetCategory(Sooid)`; `radioCategoryClose` clears it. Its sections are lists: `loadList("radiocategorylocal", {category: key, ordering: "location"})` ("Local stations", sort dropdown), `loadList("radiocategorychildren", {category: key})` ("Categories": child categories as cards; "Locations" is the parent whose page lists its places this way, `locations` is true for it) and `loadList("radiocategorystations", {category: key, ordering?})` ("Stations", sort dropdown; its More page is titled `stationsTitle`, "<category name> stations"). `ordering` is `"popular"` (default) or `"location"` (`RadioBrowseOrdering`). `radiocategories` and `liveradio` take the same `category` / `ordering` too. Category rows now carry `image` and `description`.

**Live Radio station page.** `call radioStationOpen {key}` (a station row's key) fills prop `radioStation` from `Radio::GetChannel(Sooid)` and keeps it current (the Channel and its streams update in place): `{key, oid, loading, name, image, type, location, frequency, band, frequencyBand, description, website, keywords: [...], languages: [...], explicit, adFree, hasAdvertising, isExplicit, inLibrary, editable, deletable, categories: [{key, title, oid}], streams: [{oid, id, format, url, available, default, label, unavailableText?}], complete}`. Roon's page: the header with "Explicit" and "Ad-free" badges (long press on the name copies it: "Copied to clipboard" / "Failed to copy to clipboard"), small buttons per category (open the category page), "Website", "Keywords" (comma list), "Description", then "Streams": per stream a play button (`call radioStreamPlay {oid}`: `Transport::PlayChannel(Zone, Sooid, Channel, ChannelStream)`), the format, the URL, "This stream is unavailable in your country" when not available, and "Default stream" or a "Make default" link (`call radioStreamDefault {oid}`: `Radio::MakeStreamDefault(Channel, ChannelStream)`). Load failure: `{failed, status, error: {title, text?}}` with "Station unavailable" + "Please check your internet connection." (NetworkError / NetworkTimeout), "Station no longer exists" (NotFound) or "Error loading station". `radioStationClose` releases it.

**Add station and the station editor.** `call liveRadioStationAdd {url}` is Roon's Add dialog: `Radio::AddChannelByUrl`; on success the result opens the editor in create mode (`liveRadio.stationEdit` with `mode: "create"`, `title: "Add station"`, `saveLabel: "Add station"`, `url`); on failure `liveRadio.addError {status, text}` (the closable banner; `liveRadioAddErrorClear` closes it) with Roon's texts: InvalidUrl "Please enter a valid HTTP or HTTPS URL", NetworkError "Network error: Please check your internet connection.", NotFound "Roon could not find a radio station at this URL", otherwise "There was an Unexpected error: <status>". `liveRadioStationEdit {key}` opens the same editor in edit mode (`mode: "edit"`, `title: "Edit station"`, `saveLabel: "Save"`); both carry `image` (the current picture's key or URL). `call liveRadioStationSave {key, name?, description?, website?, location?, frequency?, band?, languages?: [...], urls?: [...], image?: "<local file>", removeImage?: true}` writes every field through `Radio::CreateOrEdit(ChannelData)`; `image` is a file the frontend picked (loomd reads it and hands it to `Images::AddImage(byte[])` first), `removeImage` is Roon's "Remove image". Failures land in `liveRadio.stationEdit.error {status, text}` (and `saving` goes false) with Roon's words: NameMissing "Please enter radio station name", NoMediaUrls "Please enter a valid URL", InvalidUrl "Please enter a valid HTTP or HTTPS URL", NetworkError, NotFound and the unexpected one as above; success sets `saved`, sends the message "Saved." ("Added to My Live Radio." in create mode) and reloads `myliveradio`. Field labels (Roon): "Name", "Description", "Website", "Broadcast location", "Frequency", "Band", "Languages", "Stream URL" (with a copy button), "Image", "Remove image", "Cancel"; every field has a reset check mark that puts back the received value (client-side).

## Shell services

loomd2 only (backend batch 11). The props are RoonController properties in `src/core` too.

**Bookmarks on the Core.** Roon keeps bookmarks on the Core, per user, so every Roon client of that Core shows the same ones: `ClientData` entries with key `bookmark_<id>` and a one-line JSON value `{mode: <id>, type, name, data}` (topbar.broo `add_bookmark`; yes, the id rides in `mode`). Prop `bookmarks {supported, loaded, items: [{id, name, type, data}]}`, ordered by Loom's saved order (Loom.conf `coreBookmarks/order`; Roon keeps its order client-side too, `settings.bookmarks`) and then the Core's. Calls: `bookmarkAdd {name, type, data}` (`ClientData::Put`; a new GUID id), `bookmarkRename {id, name}` (`Put` with the same id), `bookmarkDelete {id | ids: [...]}` (`ClientData::Delete`), `bookmarkMove {ids: [...]}` (the order, Loom-side only). An empty name is refused with the message "Enter a name for your bookmark" (Roon's inline error). `type` is Roon's page name and `data` the page's own map; the types Roon restores (`GMS_restore_bookmark`, verified) are `home`, `explore`, `qobuz`, `tidal`, `kkbox`, `nugs`, `nugsalbums`, `nugsartists`, `nugsartistsbyyear`, `albumdetails`, `artistdetails`, `composerdetails`, `workdetails`, `genrebrowser`, `mixdetails`, `playlistdetails`, `editorialplaylistdetails`, `playlistbrowser`, `concerts`, `composerbrowser`, `workbrowser`, `tagbrowser`, `tagdetails`, `artistbrowser`, `albumbrowser`, `historybrowser`, `internetradiobrowser`, `internetradiodetails`, `internetradiolibrary`, `internetradiocategorydetails`, `trackbrowser`, `search`, `unifiedsearch`, `folderbrowsertoplevel`, `folderbrowser`, `queue`, `nowplaying`, `settings`, `unmergeartistsettings`, `unmergecompositionsettings`. Each item also carries `target`, Roon's `data` decoded (see "Bookmarks: Roon's page data" below); `bookmarkOpen` resolves it and `bookmarkAddPage` writes a bookmark Roon's own restore opens. A Loom-only page still uses a type Roon doesn't know (`loom:<page>`), which Roon's restore ignores. Dialog texts: "Bookmarks", "Add bookmark...", "Manage bookmarks...", "Bookmark name", "Save", "Cancel", "Rename", "You don't have any bookmarks", "Enter a name for your bookmark".

**Core messages.** Prop `coreMessages {items: [{oid, status: "Delivered"|"Seen"|"Engaged", isNew, createdMs, expiresMs, templates, notification?: {title, body, actionLabel, actionUrl}, hero?: {...}}], hasMessages, unread, hero}` from `Broker.Messaging.Messages` (loomd asks `Messaging::GetMessages` once per connection, like Roon), filtered by each message's `Rule` the way Roon's `Messages.eval_rule` does (and / or, `==` / `!=`, numeric ops on `roonVersion` only, unknown fields false). The bell shows when `hasMessages` (a message with a `notification` template), with a dot when `unread` (one still Delivered); its popup "Notifications" lists them with a "New" tag while Delivered, the title, the body, an action button (`actionLabel`, opens `actionUrl`) and a dismiss X. `hero` is the first message with a `hero` template (a full-window card: title, body, the action link, a close X). Calls: `messageSeen {oid}` (`Message::NotifySeen`: the hero when shown), `messagesSeen` (every Delivered notification: when the popup closes), `messageEngaged {oid}` (the action was used: `NotifyEngaged`, then Roon dismisses the hero), `messageDismiss {oid}` (`Message::Dismiss`). Inferred: Roon evaluates the rule with the client's own version, platform and product; loomd uses the Core's `Updates.CurrentVersion.MachineValue` (a client and its Core run the same build), the Core's `Broker.Platform` (Roon has no Linux client) and "Roon".

**Library and database states.** Prop `libraryStatus {state, title, lines: [...], switchCoreLabel, internetConnected, startup, transportLoading, libraryLoading, cleaningDatabase, upgradingDatabase, loadFailed, loadIncompatible, incompatibleReason: "unknown"|"newerBuild"|"cannotOpen", backupInProgress, databaseCorrupt, storageUnavailable, sqliteMigration?}` from `Broker.LoadStatus` and `Broker.NetworkStatus`. `state` and Roon's words (login.broo `win_apploading`, `win_database_is_corrupt`, `win_database_storage_unavailable`): `upgrading` "The new version of Roon you installed requires a database update."; `cleaning` "Optimizing your database." / "This improves performance but can take a while." / "Please be patient."; `failed` "There was an issue loading your library" (no help line: Roon's Help Center link is not offered); `incompatible` "This version of Roon is not compatible with your database." / "This usually indicates that Roon was downgraded after installing a version that changed the database format."; `cannotOpen` "This version of Roon cannot open your database." / "Your database was not changed."; `corrupt` "There was an issue loading your library" / "To avoid data loss, restore a backup now." (the restore action is Settings > Backups); `storageUnavailable` "Roon Server is out of storage space" / "Roon Server can't save changes because the disk that holds its database is full or can't be written to. Your library is safe. Free up space on that disk, then restart Roon Server."; `loading` while the Core is still starting; `ready` otherwise. Every failure screen has the link "Select a different Roon Server" (`switchCoreLabel`). Which screen wins when several flags are up is inferred (corrupt, storage, failed, cannot open, incompatible, upgrading, cleaning, loading).

**Alert bar additions.** `alerts.items` gains `{id: "no_internet", kind: "network", severity: "error", title: "No internet access", text: "For the best experience Roon needs access to the Internet. Please check your connection."}` while the Core has no internet (`NetworkStatus.IsInternetConnected`). Roon's `page_reload` ("Error loading page" / "Please check your network connection." / "Reload page") is the page's own load failure: a frontend shows it from `modelStatus` or a failed page prop. `alerts.toasts` gains the streaming playlist sync results of loomd's playlist edits (Roon's `Playlists.UpdateSyncItem`, alerts.broo:474-496; `sticky: true`, they stay until clicked): `textKey` `playlist_sync_error` "There was a problem syncing your changes to <TIDAL|Qobuz|KKBOX>" and `playlist_sync_matching` "N tracks couldn't be matched to your streaming service", and the TIDAL favourites limit (`Tidal.FavoritesLimitBump` going up): `tidal_favorites_limit` "Can't add more tracks to your TIDAL account" / "Can't add more albums to your TIDAL account".

**Opening a share link.** `{cmd: "open", shareLink: "roon://open/album?..."}` (or `call openShareLink {url}`): loomd does what Roon's `_ParseBackToAppUrl` does (everything after `://` must start with `open`, split at `?` into path and query) and asks `Sharing::TranslateShareLink(profile, path, query)`; prop `shareLinkOpen {url, loading, status, resolveStatus, resolvePriority?, type: "album"|"track"|"artist", albumKey, trackKey, artistKey, failed?, error?}`. Then loomd sends every UI client an `open` event with `album` (+ `highlightTrack` for a track) or `artist` and `shareLinkStatus` (the ResolveStatus), starting a frontend when none runs, as for any `open`: Roon's `win_main` opens the page whatever the status is (main.broo:2665-2672) and hands the status to it; when the album then can't load, the page shows `dialog_share_error` (albumdetails.broo:3534) whose state `error` carries: `NotAvailableNoServices` "Can't Access this Content" / "You don't have access to this content with your current library/streaming services", `NotAvailablRegion` (Roon's spelling) "Not available in your region". `roon://victrola` is Roon's "open Settings > Extensions" link: an `open` with `page: "settings/extensions"`. A link that arrives before the Core is connected is translated once it is.

**Import locations.** Prop `importLocations {items: [{oid, id, name, online, offlineReason, current, freeMb, totalMb, freeText: "N GB free"}], current, notice?, empty?}` from `Locations.ImportLocations` (import.broo `importlocation_picker`). `notice` is "The current import location is not available. Please select another."; `empty` is {"Import error", "No import locations are available. Please add or enable one before importing."}. `call importLocationSet {oid}` is `Locations::SetImportLocation(Location)`. The GB rounding of `freeText` is inferred. The drag-and-drop import itself is `importFiles` ("Import" below); it takes the picker's row as `location`.

## Export and share

loomd2 only (backend batch 13). The props are RoonController properties in `src/core` too.

**Excel and Soundiiz.** `call spreadsheetExport {format: "excel"|"soundiiz", kind, oid | oids: [...], dir?}` is the export dialog's "Excel" and "Soundiiz" cards ("Save to desktop"). Roon builds both files on the Core: Excel through `Library::DumpToExcel2(DumpToExcelSpec{<list>, OrderByLastFirstName, OrderComposersByLastFirstName, LanguagePreferences, PreserveOrder})` (the client's `method_dump_xls_*`; not `RequestCsvExport`, which no client calls), Soundiiz through `Library::DumpTracksSoundiiz` / `DumpAlbumsSoundiiz` / `DumpPerformersSoundiiz` / `DumpPlaylistSoundiiz`; loomd writes the returned bytes to `dir`, else the desktop (`XDG_DESKTOP_DIR`, else `~/Desktop`), named as Roon names them: `LibraryAlbums-<ticks>.xls` (`LibraryTracks-`, `LibraryPerformers-`, `LibraryWorks-`; the Core's `.xml` becomes `.xls`), `<playlist name>.<ext>` per playlist, `TracksForSoundiiz-<yyyy-MM-dd>.<ext>` (`AlbumsForSoundiiz-`, `PerformersForSoundiiz-`), ` (2)`, ` (3)`, ... when the name is taken. Kinds: `album`, `track`, `artist` and `composer` (performers; by last name per Settings' artist / composer sort), `work` (Excel only: Roon has no Soundiiz export of compositions), `playlist` (Excel: every item through `Playlist::GetItemsForPlayback`, in order), `queue` and `history` (their tracks). Prop `spreadsheetExport {format, kind, count, loading, status, failed, path}`. Prop `shareSupport {excel, soundiiz, linkSharing}`: Roon shows the Excel card only when the Core has `Library.SupportsDumpToExcel2` (its client answers NotSupported otherwise), and the "Share..." entry copies a link when `Sharing.SupportsLinkSharing`, else opens the image card. Roon's card texts: "Excel" - "Detailed information about these artists / albums / tracks / compositions / composers / items"; "Soundiiz" - "Generate a CSV list of artists / albums / tracks / composers for importing to Soundiiz" or "Generate a CSV for importing to Soundiiz" (link `https://soundiiz.com/`); "Save to desktop".

**Export to folder.** loomd copies, re-tags and names the files itself: `call exportRun {dest}` on the current `exportInfo` (see "Export to a folder" below). No frontend copies anything.

**Share cards.** Roon's "Share..." image cards (socialshare.broo `dialog_share_album` / `_track` / `_artist`): `call shareCardOpen {kind: "album"|"track"|"artist", oid}` asks `Sharing::NewImageShare` and fills prop `shareCard {kind, oid, title: "Share album"|"Share show"|"Share track"|"Share artist", isShow, loading, ready, generating, generated, imageUrl, fileName, error?, shared?, lyricsLines?}` (a nugs release is a show). `call shareCardGenerate {artistName, albumTitle, trackTitle, date, location, rating, quote, author, credits: [{oid, role}], genres: [...], review, lyrics: [...], albums: [oid], similar: [{oid, role}], contents: [{header, content}]}` renders the card on the Core (`ImageShare::GenerateAlbumImage` / `GenerateTrackImage` / `GenerateArtistImage`, what each kind takes; a blank quote is left out, `lyrics` up to 8 lines, `review: true` adds the album's review: Rovi's text as it is, another source's first paragraph, as Roon's `MarkdownConverter.FirstDisplayChunk` is read here: inferred); `imageUrl` is the picture (`http://<core>:<port>/tempimage/<key><ext>`), `fileName` Roon's `RoonShareImage-<ticks>.png` for "Save image to desktop". The Imgur upload ("Post your image to the free Imgur service. ...") and saving are the frontend's; afterwards it sends `shareCardShared` (`ImageShare::NotifyShared(Profile)`). `shareCardLyrics` fills `lyricsLines` for a track card ("Choose up to 8 lyrics"; `Library::GetLyrics`, timed lyrics without their tags), `shareCardClose` ends the card (`ImageShare::Destroy`). The rating line ("Editorial rating", "Your rating", "Do not show rating" / "Don't share rating"), the album / credit / related-artist pickers and the profile picker are filled from the album, artist and track props the frontend already has. Texts: "Comment", "Say something about this album!" / "...show!" / "...track!" / "...artist!", "Your name", "Share rating", "Share genres", "Share artist", "Share album title" / "Share venue", "Share location", "Share Album review", "Share credits", "Share date", "Share lyrics", "No lyrics selected", "Share albums", "Share related artists", "Add", "Remove", "Preview image", "Uploading", "Sharable link created", "Copy link", "Failed to share image", "Check your network connection", "Retry", "How to share on social media:", "Save image to desktop", "Open Facebook, Twitter, etc", "Share image", "Next", "Back", "Cancel", "Done", "Confirm", "Are you sure you want to leave without sharing your image?".

## Version mismatch, Roon OS and Roon Bridges (loomd2, parity round 2)

**The Core refuses our version (SH-75).** loomd replays Roon's ConnectRequest (ProtocolVersion 28, its ProtocolHash, ClientBranch `production`). The Core answers on the same request id with Sooloos.Msg messages in FSE binary form (`roon2/intern/FseMessage`): normally ConnectResponse; when it refuses (Roon.Broker.Distributed.ServerConnectionV2: another branch on the strict list, or another protocol version / hash) InvalidVersionResponse {ProtocolVersion, ProtocolHash, Reason `IncompatibleBranch`|`IncompatibleProtocol`, ServerBranch}, then UpdatesChangedResponse {IsSupported, Status, Progress, CurrentVersion, AvailableVersion} whenever its update state changes. Like Roon's RemoteBrokerV2, loomd keeps that link (it never gets the root service, so `internalLink` stays `connecting`) and publishes prop `coreVersionMismatch`:
`{active, coreName, reason: "incompatibleProtocol"|"incompatibleBranch", serverBranch, serverBranchLabel, serverProtocolVersion, serverProtocolHash, localBranch, localBranchLabel, localProtocolVersion, localProtocolHash, serverUpdates: {supported, status (lowerCamel UpdateStatus: upToDate, checking, available, pending, downloading, installing, error, ...), progress, currentVersion: {displayValue, machineValue, branch}, availableVersion, updateAvailable, updateError, updateWorking}, wrongProtocol, wrongBranch, roon2AndLegacy, roon2AndStable, legacyAndStable, coreNotCompatible, notCompatible, screen, updateNowVisible, retryNowVisible}`, `{}` otherwise. These are login.broo `win_disconnected_broker`'s variables (`wrong_protocol`, `wrong_branch`, `roon2_and_legacy` = one side `production` and the other `production1x`, `roon2_and_stable`, `legacy_and_stable`, `core_not_compatible` = server branch `stable`, updates supported and up to date or failed, `remote_update_available` = Available or Pending, `remote_update_error`); `screen` is the first block it shows: `softwareUpdateNeeded` ("Software update needed" / "<Roon> is trying to connect, but it looks like one or more devices on your network need a software update."), `incompatibleVersions` ("Incompatible versions" / "... your <Roon> Server and <Roon> Remote are running different versions."), `legacy` ("One of your devices is running <Roon> Legacy"), `upgrade` ("Time for an upgrade" / "Install a new version of <Roon> to continue." or "This device does not support <Roon> 2.0"). Branch labels on the cards: production "Roon 2.0", production1x "Roon 1.8 Legacy", stable "Roon 1.8", else the branch capitalised. Loom has no updater of its own, so "this device" never shows "Not compatible". Calls (RemoteUpdates on the refused link, SENDMSG without an answer): `coreVersionCheck` (CheckForUpdatesRequest; the window's show action and "Retry now"), `coreVersionUpdate` ("Update now": DownloadAndInstallRequest while `available`, RelaunchRequest while `pending`).

**Find Roon OS (ST-81).** `call roonOsScan`: a SOOD query `{who_has_service_id: ecb37afa-665f-4693-9fba-54823b6f1ff1}` (RootBase.method_scan_for_roonboxes), answers for 10 s. Prop `roonOs {searching, items: [{ip, webPort, url: "http://<ip>:<webPort>/", version, vendor, model, serial}]}` (the reply's `http_port`, `display_version`, `device_vendor`, `device_model`, `serial_number`). Texts (`dialog_configure_roonos`): "Roon OS Devices", "Searching for Roon OS Server...", "Make sure your Nucleus or Roon OS Server is turned on and connected to your network.", rows "Version: " / "Serial: ", a row opens `url`. Round 3: Roon's internet discovery too (`daemon2/live/RoonDiscovery2`, ServiceManager.Client.Query): `POST https://discovery.roonlabs.net/1/query` `{"domains":["addr:__ADDR__"],"serviceIds":["com.roonlabs.roonos.config.http"]}` (no signature or account: the client's proxy keeps the NullAuthProvider), answers taken for 20 s; each `roonos/` device gives a row per IPv4 local endpoint of its `com.roonlabs.roonos.config.http` service (web port from the first endpoint; `displayVersion`, `vendor`, `model`, `serialNumber` from its properties). `searching` goes false when the SOOD window ends at 10 s while internet rows can still arrive until 20 s, as in Roon (the dialog draws rows whenever `roonOs.items` changes). Rows carry `isInternetDiscovery`; they are merged by `serial` as settings.broo does (the same serial is replaced when the old row came from the internet or the new one did not; else the old row stays). A query is throttled to one per 30 s and the last good answer is kept in Loom.conf (`internetDiscovery/inetqr_<sha1>`) for when the service fails. `LOOM_DISCOVERY_URL` replaces the service's base URL (Roon's `-discoveryservice=`; the tests point it at the fake Core).

**Roon Bridges (ST-203, ST-204).** On start and on `call roonBridgesRefresh` (settings About's show action): a SOOD query `{service_id: 5a955bb8-9673-4f8d-9437-4c6b7b18fba8}` for 3 s; a reply needs unique_id, machine_name, machine_id, os_version, tcp_port and protocol_version 1 and must not be `is_dev` (RoonBridgeDiscovery / RoonBridges). loomd then opens Roon's rnet JSON link to the bridge's tcp_port (`roon2/RnetJsonClient`: u32 length, u32 type, request 0x80000001 = rid + JSON, response 0x80000002 = rid + final flag + JSON) and sends `{"request":"updates_subscribe"}`; a failed connect is retried up to 6 times (500 ms, then x1.5), a dropped link starts over. Round 3: the same internet query for `com.roonlabs.roonbridge.tcp` on start and on every refresh (throttled to 30 s): every local endpoint of every device becomes a SOOD unicast target from then on (Connection.AddUserIP), and a new one makes SOOD ask again 1 s later (debounced); a `roonbridge/<unique id>` device is taken as a bridge directly (port from the first endpoint of its tcp service, `protocolVersion` from that service's properties, `machineName`, `machineId` (a Guid), `osVersion`, `isDev` from the device's), one per IPv4 local endpoint. A known bridge (same unique id, or same address and port) is updated only when its data came from the internet or the new data did not (RoonBridge.Update). Prop `roonBridges {searching, items: [{uniqueId, machineName, machineId, ipAddress, port, osVersion, protocolVersion, isDev, isInternetDiscovery, connected, updates: {supported, status, progress, updateMode, currentVersion: {displayValue, machineValue, branch}, availableVersion, installVisible, relaunchVisible}}]}` (only connected bridges, as `roon_bridges.all`). Card texts: "<Roon> Bridge", "<machine name> (<ip>)", "Version <v>" (Roon's "Read Change Log" link is not offered), the update status line, "Click here to install" (`installVisible`), "Click here to relaunch" (`relaunchVisible`). `call roonBridgeUpdate {uniqueId, action: "check"|"downloadAndInstall"|"install"|"relaunch"|"setUpdateMode", mode?}` sends updates_check_for_updates / updates_download_and_install / updates_download_and_install_and_relaunch (both card links: `install` and `relaunch`) / set_update_mode. Not the bare `relaunch` request Roon's `RoonBridgeUpdates.Relaunch` names: the Bridge (RoonBridgeHelperServer) only knows `updates_relaunch` and answers other names `{"status":"InvalidRequest"}`; its `Updates.Relaunch()` is `DownloadAndInstallAndRelaunch()` anyway. loomd logs any reply status other than Success. The Device info popup (`popup_version_device_info`) for a bridge: "Unique ID", "IP address", "OS version", "Machine name" from these rows; for the Core, `serverSettings.server.osVersion` (the Core's SOOD `os_version`, what RemoteBroker.OSVersion is) next to `ipAddress`, `serialNumber`, `vendorVersion`.

**RAAT server older than this client (ZN-119).** `audioDevices` RAAT server groups carry `softwareOlder` (`configVersion > 1`: Roon's own RAAT config version is the constant 1, settings `$ctx.data.config_version > 1`); text "Warning: The software running on this <PC/Mac/Phone/Tablet> is older than the software managing your Audio devices."

## Import (loomd2, parity round 2)

`call importFiles {paths: [...], location?}` imports by copy, as Roon's drag and drop does (`win_dragdrop` "Yes, copy!"). `paths` are files and folders (a folder is walked, one group per folder); `location` is a row of `importLocations` (its `oid` or `id`), else the Core's current import location, else the only one; with none: message "No import locations are available. Please add or enable one before importing." (`storage.import_no_locations`); an offline one: "The current import location is not available. Please select another." What loomd does per group (Roon.Client.Models.Import): a Roon.Storage.MediaFile per file (tags as Roon's tag extractor lists them, read with TagLib; DSF, DSDIFF and Wave64 facts and audio regions read from the files as libroonmedia reads them (round 3: a .w64 imports with its facts, its signature and an ID3 / LIST chunk's tags; DSDIFF gives no tags, as in Roon); FileSignature; creation / write times; size; type; target path `<this machine's name>/imported at <yyyy-MM-ddTHH-mm UTC+zz:zz>/<path below the dropped items' folder>`, one stamp per folder for 300 s), `Library::FindImportDuplicates` (path + signature), `RemoteImport::Begin(location id)`, an HTTP PUT of each file to the Core's `/import/upload?transaction_id=&extension=&is_backpatch=false&length=` (embedded covers go up as their own image file and are named in the track's `imagefilekeys`), `RemoteImport::AddFile(transaction, MediaFile bytes)` for each, `RemoteImport::Commit`; on failure Cancel and a retry 1, 2, 4 s later, then the group's files fail (`LocationUnavailable`). All files are copied, booklets and other files included (as Unknown_File). Prop `importStatus {inProgress, total, completed, fileName, error, duplicates: [{path, fileName, directory, existingTrack (a track row: title, artist, ..., contentSource)}], duplicatesTitle, duplicatesText, duplicatesHint, duplicatesColumns}`: the duplicates dialog (`win_import_dups`): "Import duplicates", "Duplicate files were found while importing.", "Select which files you would like to import.", columns "New file name", "Existing track", "Source", button "Import 1 duplicate" / "Import N duplicates" and "Cancel". `call importDuplicates {paths}` imports the chosen ones anyway; `call importDuplicatesDismiss` drops the list; `call importStatusClear` resets the counters when idle. Texts of `win_dragdrop`: "Do you want to copy these files to your Roon library?", "If you would prefer to leave them where they are, you can Add A Folder.", "Copy these files to:", "Yes, copy!", "Cancel"; a drop of image files only is not an import (it goes to the open editor), nor are http(s) URLs. Roon's "not logged in" guard is left out.

## Export to a folder (loomd2, parity round 2)

`call exportRun {dest, cleanUp?}` exports the tracks of the current `exportInfo` (`queueExport` / `itemExport`) into `dest` (an absolute folder; message "Select destination folder for export" otherwise), as Roon's ExportGroup / ExportTrack / ExportPlaylist do: `Library::GetTrackExportInfoForTracks` again for the raw facts; the folder's journal (`.rooncontents`, `.roonjournal`: version 1, then `<track sooid hex>|<format>|<base64 SHA-1 of the tags>|<path>`) and `Library::GetAlbumIdsForTrackIds` for album folders made before; per track the output path `<album artist>/<album>[ (<version>)]/<[disc-]NN title>[.mqa]<ext>` from the file's own tags (a new album folder gets " (2)", " (3)", ... when taken), the file over HTTP from the Core (`httpPath`), Roon's MusicTags from the file tags with the album's release dates, the credits' main performers / ensembles / conductors as artist (else the album's), album artist, album, title and version put in, then ToCleanTags + `roonid` (the track's sooid) + TRACKNUMBER / MEDIANUMBER "n/m" + `year` written into the copy (in the file's own tag format, Roon's names: ID3 TIT2 TPE1 TPE2 TALB TRCK TPOS TCON TCOM TDRC TDRL TPUB TSID TSSE TTAG TVER COMM, other names as TXXX; Xiph names with TRACKTOTAL / DISCTOTAL, DESCRIPTION, ORGANIZATION, TAGS, DATE; MP4 atoms with ©lab ©mvn ©sid ©tag ©ver ©wrk and iTunes freeform names) together with the album cover (not for .dff and .ogg; round 3, `daemon2/live/ExportCover2`: the album Image's Url with `broker://` on the Core's base URL and `__ROON_IMAGE_SIZE__` as `original`, as `GetImageSpec(image, ORIGINAL_SIZE)` asks; its stated size from the answer's `Original-Size` header, else the Image's OriginalWidth / OriginalHeight; with no stated size or the bitmap's own aspect (within 0.001) the bytes go in untouched, else the bitmap is stretched to Roon's `(num3, num4)` with libimagescaler's Lanczos (Pillow-SIMD, ported byte for byte) and saved as Imagoo's JPEG (libjpeg-turbo, quality 95: byte-identical to libjpegdds); an image Imagoo can't decode, a 1-channel bitmap or a target over 16384 leaves the track without a cover, as Roon's catch does. Decoders: JPEG, PNG, GIF, TIFF, BMP, WebP, checked against Roon's own. The picture is written as soom_update_tags writes it (checked against Roon's writer): FLAC a PICTURE block of type Other with no MIME type, description, width, height, depth or colours, placed right before the Vorbis comment (after STREAMINFO and any SEEKTABLE), the old pictures gone; with no cover a FLAC that had pictures keeps one such block with no data, MP3, AIFF, DSF and MP4 lose theirs, a WAV keeps its own; ID3 (MP3, WAV, AIFF, DSF) an APIC front cover with the MIME type sniffed from the bytes (image/jpeg, png, gif, bmp, tiff), Latin-1, no description, and any other bytes fail the track; MP4 `covr` PNG for PNG, else JPEG); a track whose tags hash and path match the journal is skipped; the journal line, then the folder and the file. Older copies of the same tracks (an earlier export under another path) and the folders they leave empty are removed after each track, as Roon's ExportDirectoryContents does after every journal line (`cleanUp`, the group's own flag, runs the same clean-up and changes nothing more). A playlist / mix export also writes `Playlists/<name>.m3u` (UTF-8 with BOM, lines `../<output path>`; an older one is renamed `<name> <yyyy-MM-dd HH:mm:ssZ>.m3u`). Prop `exportRun {running, status ("InProgress", "Success", "Failed", "Paused", "NotAvailable", ...), title ("Exporting", "Export completed", "Export failed to complete"), dest, trackCount, completedTrackCount, failedTrackCount, playlistCount, completedPlaylistCount, failedPlaylistCount, current, items: [{outputPath, status}]}`; `call exportCancel` (pause), `call exportRunClear`. Web image URLs (an https album image) are fetched with OpenSSL (`daemon2/live/HttpFetch2`). Left as it is: FLAC padding (Roon's writer resizes the padding block its own way; loomd keeps TagLib's).

## Bookmarks: Roon's page data (loomd2, parity round 2)

Each `bookmarks` item has `target`: `{page, restorable, ...}` decoded from Roon's `type` and `data` (each page's GMS_save_bookmark): `home`, `explore`, `tidal`, `qobuz`, `kkbox`, `nugs`, `queue`, `nowPlaying`, `settings` (no data); `search {terms}` (unifiedsearch / search); `genres` or `genre {genre}` (genrebrowser {genre: name}); `album` / `artist` / `work {persistentId: {type, brokerId, libraryId, externalIds}}` (albumdetails {album_id}, artistdetails / composerdetails {performer_id}, workdetails {work_id, filter}: Base64 of PersistentAlbumId / PerformerId / WorkId .ToBinary()); `playlist` / `mix` / `tag {sooid}` (playlistdetails / editorialplaylistdetails {playlist_id}, mixdetails {mix_id}, tagdetails {tag_id}: Sooid text "<type>:<datatype>:<data>"; tagdetails' legacy {tagname} as `tagName`); `playlists {filter, sort, folder}`; `folder {locationId, location, relativePath, textFilter}` (`location`: the id as `openFolder` takes it); the browsers `albums`, `artists`, `composers`, `works`, `tracks`, `tags`, `history`, `radioLibrary` (their `focus` {type, focusdata} rides along: the Core's serialized query, optional); `radio`, `radioStation {channelId}`, `radioCategory {categoryId}`; the nugs pages with their state; `{page: "roon", type}` otherwise (`concerts` has no restore in Roon: `restorable` false). `call bookmarkOpen {id}` resolves it into prop `bookmarkOpen {id, page, ..., oid, key?, title?, failed?}`, sent for every call even when it equals the last answer (reopening the same bookmark; loomd resends it, and the Qt core emits it again): album / artist / work through `Library::GetAlbumLite` / `GetPerformerLite` / `GetWork` on the persistent id (RootBase.get_*_by_bookmark_id), playlists / mixes / tags by their id among the objects loomd has. A library browser target (`albums`, `tracks`, `artists`, `composers`, `works`) with a saved Focus (`focus.focusdata`) goes through `Library::Deserialize<Album|Track|Performer|Work>Query` (<X>Focus.restore_from_bookmark): loomd puts the Focus values, match modes, text filter and heart (and the Compositions classical toggle) into `albumsView` / `browserView <page>` (chips with the panel's texts) and answers `focusApplied: true`; the frontends send such a bookmark through `bookmarkOpen` and open the page when it answers. A Deserialize failure opens the page without its Focus, as Roon does. `call bookmarkAddPage {name, page, oid | terms | genre}` writes a bookmark Roon opens: plain pages with Roon's type and `{}` (playlists: `{filter: "", sortv2: "DateD"}`; the library browsers with the page's criteria (Focus, text filter, heart, sort) as Roon's save_for_bookmark writes them: `{focus: {type: "album" | "track" | "performer" | "work", focusdata}}`, Base64 of `Library::Serialize<X>Query`, every IList member filled (the Core's serializers never answer a null list, as Roon's ToQueryCriteria never sends one); checked both ways against the Roon client), search `unifiedsearch {terms}`, genre `genrebrowser {genre}`, album / artist / work through `Library::GetPersistentAlbumId` / `GetPersistentPerformerId` / `GetPersistentWorkId` (generate_bookmark_id: Base64 of ToBinary), playlist / mix / tag with the object's Sooid text. The value stored is one-line JSON (RootBase.serialize_map: BrooJSON, System.Text.Json); Roon reads every number back as a double.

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
| 9 | `goComposer` | Go to composer | one performer whose `IsComposerInteresting`, opened with Roon's `showcomposerlink` (`hint.showComposerLink`); no page of Roon 1728 passes it, so never in practice |
| 10 | `goPerformer` | Go to performer | one composer whose `IsPerformerInteresting` or `IsProductionInteresting`, opened with `showperformerlink` (`hint.showPerformerLink`); never in practice, as #9 |
| 11 | `goWork` | Go to composition | one work with `showworklink`, or one track that has a Performance and the opener passes `showworklink` (album page track rows, credits list) |
| 12 | `fileInfo` | View file info... / View TIDAL info... / View Qobuz info... / View KKBOX info... | not a phone layout; 80 tracks or fewer; at least one library track. The service text when every track's content is that service |
| 13 | `share` | Share... | link sharing off; exactly one track, album, artist or playlist row (not a playlist), identified (browser selections: `selection_is_identified_count == 1`) |
| 14 | (`contributeEssentials`) | Contribute Essentials | never: Roon's Drops contribution is Roon identity, so Loom has no such entry (the number stays Roon's) |
| 15 | `export` | Export... | not a phone layout (and not iOS/Android) and the item is exportable as a spreadsheet, a Soundiiz CSV or files: tracks, albums, artists, composers, works, recordings, playlists, mixes, playlist rows. Not tags, genres, stations |
| 16 | `goFolder` | Go to folder... | Core supports the folder browser; one track / album / playlist row whose content is local files (`ContentSource == Local`); opener doesn't hide it (library folder rows do) |
| 17 | `viewTracks` | View tracks in library | artist page ⋯ only |
| 18 | `viewAlbums` | View albums in library | artist page ⋯ only |
| 19 | `edit` | Edit... | see per kind; tracks, albums, artists, composers and works only as library objects and not on a phone layout |
| 21 | `hideEssentials` | Hide Essentials for this artist | artist page ⋯, Essentials available, the strip is populated and not hidden |
| 22 | `showEssentials` | Show Essentials for this artist | artist page ⋯, Essentials available, the strip is hidden |
| 23 | `deleteTag` | Delete tag | a tag (not when the opener hides it) |
| 24 | `reportJunk` | Report Junk Content | albums, only with Roon's `can_report_junk_content` bit (a staff bit; off for normal accounts) |
| 25 | `move` | Move... | Core supports playlist parameters; own playlists only (Roon or Smart) |
| 26 | `copy` | Copy... | Core supports playlist parameters; any playlist |
| 27 | `saveLocal` | Save a local copy | one read-only playlist on a Core *without* playlist parameters (never on hers); calls `clonePlaylistToLocal {oid}` |
| 28 | `saveMix` | Save daily mix | one daily mix |
| 29 | `deletePlaylist` | Delete playlist | every playlist is deletable (`IsDeletable`) |
| 30 | `removeQueue` | Remove from queue | queue rows (the opener passes `showremovequeue`) |
| 31 | `dismiss` | Dismiss from this list | albums of a recommendation list: the opener passes `showdismiss` and `dismiss_list` (the Core's list key; loomd2: `hint.dismissList`, see "Home") |
| 32 | `ban` / `unban` | Ban this track / album / show / artist / composer / work; Unban this ... | Core supports global bans; Ban when not every item is banned, Unban when all are. Plural "Ban N works" etc. for selections |
| 33 | `addTag` | Add to tag | the link-sharing variant of #1 (Listen Later on and link sharing on): Add to tag moves to the bottom |

`smallscreen` (Roon's phone layout) is the frontend's own input: on a phone layout Roon leaves out Export..., View file info..., Edit... (except playlists, tags, genres, stations) and shows the heart even where the desktop row has its own heart.

Right-click in Roon selects the row and the selection bar's ⋯ opens this same menu for the selection (album grids, artist and composer lists, tag lists go only this way). Loom opens the menu directly at the pointer for the clicked item; a frontend with a multi-selection passes the selection as `itemMenu {kind, oids, hint}` (loomd2, see "Selection bar" for the list rules). Play actions are **not** in this menu: they are the play button's own menu (`pawmasher_menu`), labels "Play now", "Shuffle", "Add next", "Queue" (Roon appends the remaining queue time, "Queue (12:34)"), "Start radio", and for album tracks "Play from here", "Add next from here", "Queue from here"; which of them a page offers is Roon's Settings > Play actions. A frontend that keeps play entries in its item menu (no play button on that row) puts them after Roon's entries, never between them.

### What loomd sends: `trackMenu`

`call itemMenu {kind, oid, hint}` fills prop `trackMenu`. A page's own ⋯ (album, artist, playlist, work page) sends an empty `oid`: `trackMenu.oid` is then the object loomd resolved for that page, the one the entries act on (Edit... sends it to `editLoad`), never `"0"`. The keys that already existed stay as they were (`kind`, `oid`, `title`, `subtitle`, `image`, `favorite`, `banned`, `listenLater`, `hidden`, `inLibrary`, `local`, `service`, `albumKey`, `workKey`, `artists`, `trackOid`, `hasLyrics`, `editable`, `deletable`, `smart`, `current`, `inEditablePlaylist`, ...). loomd2 adds Roon's inputs and the menu itself:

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
  readOnly: bool, playlistType: string,   // playlists: IsReadOnly, Type ("Sooloos", "Smart", "Tidal", "Qobuz", "KKBox", "RoonEditorial", ...)
  menu: {
    header: {title, subtitle, image, round, heart: "favorite" | "unfavorite" | ""},
    quick: [{id: "library"|"playlist"|"listenLater"|"tag", label, enabled, selected}],
    entries: [{id, label, call?: {method, args}, open?: {page, key | oid | performer} | {url}}]   // Roon's list, filtered, in order
  }
}
```

`menu` is the authoritative output: a frontend draws `header`, the `quick` tiles and `entries` as given, and only maps each `id` to its handler (table below). An entry with `call` is sent as `{"cmd": "call", "method": call.method, "args": call.args}` exactly; one with `open` is navigation (`page` `album` + `key`, `artist` + `oid` and, when loomd knows it, `key` (the PerformerId), `work` + `key`, `tracks` / `albums` + `performer` for the Focus, or an external `url`); the rest open the frontend's dialog first (tag picker, playlist picker, folder picker, editors, confirmations). Entries loomd2 cannot serve are left out of `entries`; Dismiss from this list is there only when `hint.dismissList` names the recommendation list. `itemMenu` now also takes kinds `composer`, `performance`, `tag`, `genre`, `station` and `mix` (the object's oid); their title is only in `menu.header`. A tag can also be given by `key` (its TagId hex, what `list:tags` rows have always carried) and a genre by `name`; kind `performance` takes a work page recording row's `performanceOid` (the Performance) or its `oid` (the recording's first Track, which is what Roon's work page passes as `trackperformances`): loomd resolves the Performance for Export and its `IsExportSupported`, and the track's album for Go to album (`hint.albumKey` is only a fallback). trackMenu then also has `performanceOid` and `trackOid`; for kind `queue` it has the row's `partCount` and `viewParts` (below). loomd fills the menu from the item and from what the frontend says about where the menu was opened, in `hint`:

| `hint` key | Roon's opener flag | Who sets it |
|---|---|---|
| `context` | which page opened the menu; one of `albumPage` (album header ⋯), `albumTrack` (track row on an album page), `tracks` (My Tracks / track tables), `folder` (library folder rows), `queue`, `nowPlaying`, `playlistItem`, `tagItem`, `listenLater`, `history`, `artistPage` (artist header ⋯), `workPage`, `workRecording`, `credits`, `home` (recommendation shelves), `search`, `grid` (album / artist / composer / work grids and shelves: Roon's browser selection), `stationPage` | every opener |
| `smallscreen` | `Gsmallscreen` | the frontend when its phone layout is on |
| `plainRows` | none | a frontend whose rows have no heart and no links (Loom Legacy): the favorite and "Go to" entries stay in the menu |
| `playlistItem` | `playlistitems` + `showremoveplaylist` | playlist page rows (the PlaylistItem oid; existing) |
| `tagOid` | `showremovetag` | rows on a tag's page |
| `queueItem` | `queueitems` | queue rows (or `kind: "queue"`, existing) |
| `credited` | `artistlist` | album page track rows: `[{oid, name}]` of the row's credits, for "Go to <name>" |
| `showComposerLink`, `showPerformerLink` | `showcomposerlink`, `showperformerlink` | no Roon page (entries #9 / #10) |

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
| `goComposer`, `goPerformer` | frontend: `openArtist` with the entry's `open` (`oid`, and `key` when known): the person's own page (Roon's `GMS_go_artist_details(data.performers / data.composers)`) |
| `goWork` | frontend: `openWork {key: workKey}` |
| `fileInfo` | `itemAction {action: "fileInfo"}` |
| `export` | **new** `itemExport {kind, oid}` -> prop `exportInfo` (below) |
| `goFolder` | `goToFolder {kind, oid}` |
| `viewTracks`, `viewAlbums` | frontend: the Tracks / My Albums browser with a Focus on this performer (`browserView` / `albumsView` focus, column `performers`, composers: `composers`) |
| `edit` | track, album: `editLoad {kind, oid}` (Album / Track editor); playlist: rename (`renamePlaylist`) or the smart playlist editor; tag: `renameTag`; genre: `loadGenreEdit`; station: `liveRadioStationEdit {key}`. Artists, composers and works have no editor in loomd: leave the entry out until they do |
| `hideEssentials`, `showEssentials` | `essentialsHide {hidden: true|false, performer}` (`performer` is new and optional; default the open artist) |
| `deleteTag` | `deleteTag {oid}` or `{key}` (TagId hex). `renameTag` and `setTagOwner` take the same; with neither they act on the open tag page, and an `oid` / `key` that matches no loaded tag is refused ("That tag isn't loaded any more; open the tags again.") instead of falling back to the open tag |
| `reportJunk` | **new** `reportJunk {oid}` (Library::ReportJunkContent; only reached with the staff bit) |
| `move` | `movePlaylist {oid, folderId}` after Roon's folder picker |
| `copy` | `itemAction {kind: "playlist", action: "copy", args: {name}}` |
| `saveLocal` | `clonePlaylistToLocal {oid}` (the entry's `call`; Cores without playlist parameters only) |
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

**Artist** (`context: artistPage`, header ⋯; Roon passes `hidefav`, the page has its own heart). Tiles: library - (always for artists), playlist +, Listen Later +. List (survey :307): Add to tag (a library artist), Share... (identified), Export..., View tracks in library, View albums in library, Edit... (library artist, desktop: `editLoad {kind: artist}`), Hide Essentials for this artist / Show Essentials for this artist, Ban this artist / Unban this artist. From a grid or list (`context: grid`): Add to tag, Share..., Export..., Edit..., Ban this artist (no View tracks / albums, no image, no Essentials: those need the artist page).

**Composer** (Composers browser row, `context: grid`, kind `composer`). Heart. Tiles: library -, playlist +, Listen Later +. List: Add to tag (library composer), Export... (spreadsheet; file export when `exportSupported`, Roon's `IsComposerExportSupported`), Edit... (desktop, one composer: `editLoad {kind: composer}`), Ban this composer / Unban this composer. A composer's own page is the artist page: its menu is the artist menu.

**Work / composition** (`context: workPage` header ⋯, Roon passes `hideartist`; or a Compositions grid row, `context: grid`). Heart (library work). Tiles: library -, playlist -, Listen Later - (survey :299: all three greyed). List: Add to tag (library work), Go to <composer> (up to 3; grid rows only, the work page hides it), Export..., Edit... (library work, desktop: `editLoad {kind: work}`), Ban this work / Unban this work. "Go to composition" needs `showworklink`, which no work opener passes.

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

- `itemExport {kind, oid}`: `kind` `track`, `album`, `artist`, `composer`, `work`, `performance`, `playlist`, `queue` (the queue item's track). Fills `exportInfo` exactly like `queueExport` (same row shape, `scope` = the kind, plus `title`): the Core's `Library::GetTrackExportInfoForTracks` / `ForAlbums` / `ForPerformers` / `ForComposers` / `ForWorks` / `ForPerformances`; a playlist's own items (`Playlist::GetItems`, each item's Track) or a daily mix's (`Mix::GetItems`, kind `mix`) through `GetTrackExportInfoForTracks` (Roon's `Export.ExportPlaylists` sends their track ids to `GetTrackExportInfo(IEnumerable<long>)` in batches of 1000; the answer is the same TrackExportInfo list). Copying the files is `exportRun` ("Export to a folder"). Album grid rows can pass their AlbumLite oid.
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

Roon's "Improve this artist image..." (its Art Director web page) is Roon identity and not offered. The only image choice the Core itself takes is the album cover from the album's own images (above). Inferred / not read: which page opens the menu with `showdismiss` (the list keys are the Core's, LibraryApi `RecommendationList`), who passes `showremovetag` (Roon's tag page; the opener isn't readable), the `can_report_junk_content` and `enable_link_sharing` bits' values (her lab shows the link-sharing-off order). Also inferred: `libraryObject` as `Source == 1` (the script compares the enum's string with 'Local', which a .NET flags enum prints only for exactly Local). Checked: `dialog_export` is opened only from this menu and from the queue picker, so tags, genres and stations have no Export.

## Play actions

Roon's play buttons and play menus (`pawmashers.broo`: `setup_play_button_logic`, `play_button_logic`, `pawmasher_menu`) and
Settings > Play actions (`settings.broo`: `settings_play_actions_pane`, `menu_customize_play_buttons`). loomd evaluates them;
a frontend draws the lists it gets.

Actions (`how`, Roon's id, Roon's name): `now` play_now "Play now", `next` add_next "Add next", `queue` add_to_queue "Queue",
`shuffle` shuffle_play "Shuffle", `radio` start_radio "Start radio", `nowFromHere` play_now_from_here "Play from here",
`nextFromHere` add_next_from_here "Add next from here", `queueFromHere` add_to_queue_from_here "Queue from here".

Prop `playActions` (a setting, like the keys under [Settings](#settings)):
```
playActions {
  categories: [{id, name, items: [how], valid: [how], defaults: [how], customized: bool}],   // Roon's order, below
  labels: {how: label}
}
```
Categories (Settings rows, in order; `valid` in Roon's order): `albums` "Albums" (default now, next, queue, radio; valid
shuffle, now, next, queue, radio), `tracks_in_album` "Tracks in albums" (nowFromHere, now, next, queue, radio; valid
nowFromHere, nextFromHere, queueFromHere, now, next, queue, radio), `playlists` "Playlists and mixes" (now, shuffle, next,
queue; valid shuffle, now, next, queue), `tags` "Tags" (shuffle), `tracks_in_playlist` "Tracks in playlists and mixes" (as
Tracks in albums), `tracks_and_performances` "Tracks and recordings" (now, next, queue, radio), `compositions` "Compositions"
(now, next, queue; valid adds shuffle), `composers_artists` "Composers and artists" (now, radio; valid adds shuffle),
`labels` "Labels" (shuffle). `items` is the user's list in the user's order (the first is the one-click action), else the
defaults. Roon's two unnamed categories, `uncounted` (genres, a browser's "play all": now, shuffle, next, queue, radio) and
`channels` (live radio: now), are not customisable and not listed.

`call setSetting {key: "playActions", value}`: `value` is `{id, items}` or a list of them. `items` is a list of `how` (order
kept, duplicates and actions the category doesn't allow dropped); `items: null` is Roon's "Reset to default". An unknown or
unnamed `id` rejects the whole call. loomd writes Roon's format (`[{id, items: [roon ids]}]`, every named category) to
Loom.conf `ui/playActions`; until then it reads Roon's own `play_actions` setting. As in Roon, a list saved empty stays empty
until loomd restarts, then the category is back to its defaults.

Settings texts: header "Play actions", "Customize which options are displayed when playing different kinds of content.",
per row the category name and a "Customize" link; the popup has one switch per `valid` action with a drag handle, "One click
action" under the first row, and "Reset to default" (`items: null`); every change is saved at once.

Where the lists go (`play_button_logic`): `selectionBar.play`, `trackMenu.menu.play` (one item and lists) and the play
buttons of the pages. Each entry is `{how, label, default: true}` (`default` is always true now: the list is the user's).
The category: tracks on an album page (`context: "albumTrack"`) are Tracks in albums, tracks on a playlist page (`context:
"playlistItem"`) Tracks in playlists and mixes, other tracks and recordings Tracks and recordings; albums and discs Albums;
artists and composers Composers and artists; compositions Compositions; playlists and mixes Playlists and mixes; tags Tags;
labels Labels; genres and browsers uncounted; stations channels. Then Roon removes: Start radio for any browser selection
except one artist or composer, a browser, tags, recordings, composers, compositions, labels, discs, a show, and more than one
of anything; Play now for more than one artist or composer (`selection_count` > 1) and for station lists other than one;
Shuffle when an artist or composer isn't a library one; for genres that are all outside the library everything but Start
radio, else Add next and Queue; everything when no track of the selection is playable. A queue row and the now-playing track
have no play menu (`play: []`). The page buttons use the same lists: the frontend takes `playActions` for the page's
category and leaves out what the rules above remove for that one item (a show album: no Start radio; an artist that isn't in
the library: no Shuffle; a composition: no Start radio).

The menu row for `queue` reads "Queue (<time>)" when a zone is selected: `<time>` is `queueInfo.lengthSecondsRemaining`
minus the playing position, as Roon's clock text (m:ss, h:mm:ss).

Calls: `playSelection {kind, oids, how}`, `playAlbumTrack {index, how}` (album page; `nowFromHere`, `nextFromHere`,
`queueFromHere` play that track and the rest of the album, `PlayTracks` with `PlayParameters.IsFromHere`; `radio` is
`PlaySwim` seeded by the track; the older `how: "from"` is `nowFromHere` without IsFromHere), `playPlaylist {playlist?, from,
how}` (a playlist row; the `...FromHere` actions send `IsFromHere`). Roon's alerts, as `message` events: a `how` no action
has: "No Play actions available - Please visit Settings to customize Play actions"; no zone: "No Audio device selected!
Choose an output below, then try again."; tracks not loaded yet: "Null Tracks: <n> out of <m> tracks are still loading,
please try again." (Roon's title "Null Tracks" before the colon). The empty play menu shows "No Play actions available" and
"Visit [Settings] to customize Play actions." (the link opens Settings > Play actions).

## Selection bar

Roon's selection bar, as its client builds it: `selectionbar_unified` (`selectionbars.broo` in `ui.broox`, client 2.75 build 1728), its functions `get_selection_data`, `menu_button_visible`, `edit_visible` / `edit_click`, `merge_visible` / `merge_text` / `merge_click`, `remove_visible` / `remove_click`, `delete_visible` / `delete_sensitivity` / `delete_click`, `selectionbar_count` / `selectionbar_customcount` / `selectionbar_clear`, the play button's `play_button_logic` / `playmenu` (`pawmasher_menu`) with the Settings > Play actions table (`Goverrides_validitems`), the dialogs `dialog_merge_performers`, `dialog_merge_works`, `confirm_and_delete_playlists`, `confirm_and_delete_tags`, the editors `dialog_edit_tracks` / `dialog_edit_albums`, and the client models behind them (`Roon.Client.BrooModels`: `MultiTrackEdit`, `MultiAlbumEdit`, `ManyTrackEdit`, `ManyAlbumEdit`, `VirtualBrowser`, `brooexposure_BROKERZone`, `brooexposure_BROKERLibrary`). Everything loomd2 serves for it is listed here; loomd-qt has none of it.

### How Roon's bar works

- Right-click / long press selects a row and the top bar turns into the selection bar. From left to right: the count, the play button, ⋯, then the surface's own buttons (Edit, Merge, Remove, Delete; most surfaces have none of them), and ✕ (clears the selection).
- **Count**: "N selected" (`selectionbar_customcount`; the library folder browser says "N tracks selected"). On the browsers it is a drop-down (`menu_selection`) with "Select all" and "Select none".
- **Folders in the folder browser** (surface `folder`, ED-054): the frontend puts folder rows' `oid`s in the selection next to
  file rows'. When the list has a folder in it, loomd selects those rows on its `VirtualFolderItemQuery` (`Select`), reads
  `GetSelectedTracksRecursive` (the Core answers `TrackLink`s; `Library.GetTrackLites` turns them into tracks) and selects
  nothing again, as Roon's `folderbrowserselection` / `get_selected_tracks_recursive` does. `selectionBar` then answers
  `kind: "track"` with `count` = the tracks under the selection ("N tracks selected", Roon's `SelectedTrackCountRecursive`)
  and `oids` = those tracks; every command that takes a selection (`itemMenu`, `itemAction`, `editLoad`, `itemExport`,
  `playSelection`, ...) runs on those tracks. Rows must be from the open folder (rows of a folder left behind: the bar
  counts 0 and commands answer "Some of the selected items aren't loaded any more; select them again.").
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

**Listen Later** (`surface: listenLater`, `component_view_all_listen_later`; kind `album`, `track` or `artist`: the rows' `oid`s)

| Button | Label | Shown when | Call |
|---|---|---|---|
| count | "N selected" | always (no ▾: the page registers no Select all) | frontend |
| play, ⋯ | as for that kind's list | count > 0 | `playSelection {kind, oids, how}`; `itemMenu {kind, oids, hint: {context: "listenLater"}}` |

Roon's selection holds one type at a time (`album` / `showalbum`, `track` / `showtrack`, `performer`; the row covers toggle it), so
a Listen Later selection is one kind; removing them is the ⋯ tile "Remove from Listen Later" (every item is in it).

The queue has its own bar (`queue_menu_selection`, see "Item menus", Queue selection).

### What loomd sends: `selectionBar`

`call selectionBar {surface, kind, oids | page + all, hint: {smallscreen}}` fills prop `selectionBar`; send it again when the selection changes and `selectionBarClear` when the selection ends. A frontend draws what is there and maps each button to its call:

```
selectionBar {
  surface, kind, oids, count,
  countText: "N selected",
  selectAll: bool,                                  // the ▾ with "Select all" / "Select none" (browsers)
  selectMenu: [{id: "selectAll", label: "Select all"}, {id: "selectNone", label: "Select none"}],
  play: [{how, label, default: true}],              // the user's Play actions for the selection (see "Play actions"); empty: no play button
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

`itemMenu {kind, oids, hint}` with two or more items -> `trackMenu {kind, oids, count, selection: true, title, menu, req}` (`req` is `hint.req`, as for one item); `menu` has the item menu's shape plus `header.count` and `play` (the play menu's entries). Roon's list rules (`add_menu_show__*` over lists):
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

Clicking a row is the choice: `mergeCommit {primary: <that row's oid>}` sends `Library::EditPerformerMappings(PerformerMappingEdit{AddMappings: [PerformerMapping{SourcePerformer, TargetPerformer: primary}]})` / `Library::EditWorkMappings(WorkMappingEdit{AddMappings: [WorkMapping{SourceWork, TargetWork: primary}]})`, one mapping per other item, duplicates dropped; `mergeInfo` then becomes `{merged: true|false}`. A merge is undone in Roon's Settings > Library (`libraryMappingsLoad` / `unmerge`, see "Editors").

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

Credits and primary artist links ("Remove credits", "Remove primary artist links", created artists) are in "Editors" below, as are the single editor's other fields (album type, performance grouping, the typed import date, cover images) and "Merge albums" / "Group tracks" / "Fix track grouping" (the albumizer).

### Props and roles for the Qt frontends

`selectionBar` and `mergeInfo` are RoonController properties (`src/core`), like `albumImages` and `queueParts`: loomd2 only, not in the snapshot until first used. The queue row model has the roles `viewParts` and `partCount` (a queue row's "View parts...").

## Editors (loomd2)

Roon's editors and merges beyond the first single editor (batches 8 and 14 of docs/roon-parity.md): `src/daemon2/live/LiveEditors2.cpp`,
`LiveMappings2.cpp`, `LiveIdentify2.cpp`, `LiveAlbumizer2.cpp`; the Core calls in `src/roon2/intern/EditCalls.h`. The props `editPicker`,
`libraryMappings`, `identify` and `albumizer` are RoonController properties (`src/core`), loomd2 only, not in the snapshot until first used.

### Single editors: album, track, artist, composer, composition

`editLoad {kind: "album"|"track"|"artist"|"composer"|"work", oid}` fills `editInfo`; `editSave {kind, oid, fields, discs?, importDate?}` saves
and reloads it; `editClear` empties it. Reads: albums `Library::GetAlbumEditInfoV2(AlbumEditInfoParameters{Albums, LanguagePreferences})` when
the Core has `SupportsGetAlbumEditInfoV2`, else `GetAlbumEditInfo(AlbumBase)`; tracks `GetTrackEditInfo(TrackBase)`; artists and composers
`GetPerformerEditInfoV2` (`SupportsGetPerformerEditInfoV2`) or `GetPerformerEditInfo(PerformerBase)`; compositions `GetWorkEditInfo(WorkBase)`.
The item menu's "Edit..." now also appears for library artists, composers and works (desktop layout).

```
editInfo { kind, oid, loading, failed?, albumId | trackId | performerId | workId, header: {title, performedBy?},
           order: [<key>...],                      // the fields the Core sent, in the editor's order
           <key>: unit | list,
           revert: [{key, label}],                 // the Revert edits dialog's rows, in Roon's order
           images?: [image], discs?: [disc], discStatus?, discText?, albumOptions?   (albums) }
unit = { label, kind: "string"|"date"|"int"|"bool"|"enum"|"datetime"|"image"|"grouping", value, file, meta, base, edit,
         preference: "edit"|"meta"|"file"|"base", required, canBase?, choices? (enum), hasFile, hasMeta, hasEdit,
         fileTimes?: {fromCreation, fromModification} (importDate) }
list = { label, kind: "strings"|"performers"|"credits", values, file, meta, base, adds, removes, preference? (labels),
         hasFile, hasMeta, hasEdit }
date "YYYY[-MM[-DD]]"; datetime local "YYYY-MM-DDTHH:MM:SS"; enum: Roon's names ("Main", "Single", "ExtendedPlay", "Soundtrack",
"Other", also "Compilation", "Show", "Unknown"; "Individual", "Group"); image {oid, key, width, height, format};
grouping {trackCount, performanceCount}; performer {oid, id, name, image}; credit {performer, role, type}.
```

Fields (key and Roon's label):

- album: `title` "Title", `performedBy` "Album artist", `mainPerformers` "Primary artist links", `version` "Version", `type` "Album type",
  `genres` "Genres", `labels` "Labels", `country` "Release country", `productCode` "Product code", `catalogNumber` "Catalog number",
  `releaseDate` "Release date", `originalReleaseDate` "Original release date", `recordingStartDate` "Recording start date",
  `recordingEndDate` "Recording end date", `credits` "Credits", `live` "Live", `pick` "Pick", `explicit` "Contains explicit lyrics",
  `bootleg` "Bootleg", `compilation` "Compilation", `performanceGrouping` "Multi-part composition grouping", `mainImage` "Album artwork"
  (`canBase`: "Prefer best"), `hidden` "Hidden", `rating` "Rating".
- track: `title`, `trackNumber` "Track number", `mediaNumber` "Media number", `performanceLocation` "Recording location",
  `performanceStartDate` "Recording start date", `performanceEndDate` "Recording end date", `credits`, `live`, `pick`, `explicit`,
  `importDate` "Import date", `hidden`.
- artist / composer: `name` "Name", `lastFirstName` "Last-first sort name", `type` "Individual or group", `birthPlace` "Birth/formed place",
  `birthDate` "Birth/formed date", `deathPlace` "Death/disbanded place", `deathDate` "Death/disbanded date", `country` "Country", `genres`,
  `classicalComposer` "Is classical composer?", `mainImage` "Photo".
- composition: `title`, `composers` "Composers", `period` "Period", `form` "Form", `type`, `compositionStartDate` "Composition start date",
  `compositionEndDate` "Composition end date".

`preference` is where the value comes from (EditRefUnit / EditValUnit.Init): `edit` (the user's), `meta` (Roon), `file` (the tag), `base`
("Prefer best", artwork). Save a field as `{pref, value}`: `edit` writes `value` (an empty optional value clears it), `meta` / `file` / `base`
go back to that layer ("Prefer Roon", "Prefer file", "Prefer best"). Send only the fields that changed (Roon saves a unit only when it
changed). The units go out byte for byte as Roon's: optional fields ClearEdits + ClearBaseValue (+ EditValue), required ones EditValue or
ClearEdits, PreferLocalValue / ClearPreferLocalValue for the layer (value units only when the field has a file and a metadata layer).

Lists save as `{values: [...]}`, the set the editor ends with; loomd works out AddValues / RemoveValues against the layers it loaded
(genres, primary artist links, composers: the metadata and file values; credits: `base`, Roon's "Roon and file tag credits"; labels: `base`
plus the `pref` layer, `pref` "meta" / "file" being "Prefer Roon" / "Prefer file"). A performer element is `{id}` (PerformerId) or `{name}` for
an artist made in the editor ("Create artist", `popup_create_artist`): loomd adds a PerformerEdit with a temporary id (`(n << 8) | 0x1F`, Name =
the name) to the same Library::Edit, as Roon's FakePerformer does; an empty name is "Invalid artist name". A credit is `{performer: {id} |
{name}, role}`.

Images ("Add an image", `dialog_edit_image`): `mainImage: {pref: "edit", upload: {path} | {data: base64}}` (path: a file on this machine; a URL
is fetched by the frontend). loomd checks Roon's limits ("This image is too large" over 15728640 bytes; "The following files did not get
added. Are they valid JPG or PNG files?"), sends `Images::AddImage(byte[])`, then the edit with the returned Image. `{pref: "edit", value:
{oid}}` picks one of `images`. Import date: `importDate {pref: "edit", value: "1999-12-31T23:59:59"}` (local time, written in the kind of the
Core's own value), or `editSave {..., importDate: "creation"|"modification"}` for "Set from file creation date" / "Set from file modification
date". `hidden: true|false` (the older form) still works as Hide / Unhide. "Disable multi-part compositions on this album" is `performanceGrouping {pref: "edit"}` with no value (Roon only switches the unit to Edit: ClearEdits + ClearBaseValue, no EditValue).

Discs ("Disc metadata", box sets; only when the Core sends `Discs`): `discs[]` = `{mediaNumber, trackCount, lengthSeconds, displayTitle, title,
releaseDate, artwork (units), image, identified, memberAlbumId?, memberAlbumTitle?, memberAlbumArtist?, memberAlbumYear?, linkSource?,
hasLinkEdit}`, `discStatus` "N discs · N identified" / "N discs · none identified", `discText` "Add disc titles, years and artwork" / "Edit disc
titles, years and artwork". Save the changed discs in `editSave {discs: [{mediaNumber, title?, releaseDate?, artwork?: {pref, upload?}, link?:
"identify"|"deny"|"revert", memberAlbumId?}]}` (DiscEditUnit.ToEdit: `identify` with the chosen album's `linkId`; `deny` clears an
identification). Texts: "Discs", "Disc N", "An album in Roon", "Not identified", "Match this disc to an album to fill in title, year and
artwork.", "Or edit manually", "Roon has no per-disc details for this set yet. Open a disc to add a title, year or artwork, or to identify it.",
"Disc N identified as ...", "Disc N left as it is", "Reverting the title also removes the link to <album>, and the year and artwork that came
from it."

Revert: `editRevert {kind, oids | oid, fields: [<key>...]}` sends ClearEdits on each chosen field of every item (RevertAlbumEdit and its
siblings: albums 10 / tracks 100 / artists 10 / works 50 to a Library::Edit) and reloads the open editor. Title "Revert edits", "Select all",
"Revert", confirm "Revert edits" - "Are you sure you want to revert this metadata back to its original state? Be careful -- this can permanently
undo the edits you've made in Roon."

### Pickers

`editPicker {kind, filter}` -> prop `editPicker {kind, filter, loading, failed?, items, total, model?}`; `editPickerClear`. `artists` ("Choose artist",
Roon's people browser: `app.new_virtual_people_browser()` with a focus ordered by Name, Ascending and the filter as its text filter
(edit.broo:5233-5248): `Library::VirtualPerformerQuery` paged like the Artists browser into model `library:editPickerArtists`
(rows {key, oid, name, image, subtitle}); the prop then has `model` and no `items`), `roles` ("Choose role",
`CreditRoleQuery{Ordering Precedence, TextFilter, IncludeUnreferenced}`; items {name, type}), `genres` (the tree of "Parent genre" and the genre
mapping dialog: `GenreQuery{Relevance, RequireDirectlyInUse false, MaximumLevel 255}`, the matches with their parents, each subgenre under its
parent; items {oid, name, level, isDefault, parent}), `places` / `countries` / `labels` (the editors' autocomplete: PlaceQuery / CountryQuery /
LabelQuery; items {name}). At most 500 rows (`total` is the Core's count) for the lists that are not paged.

### The multi editor's credits and primary artist links

`editLoad {kind, oids}` (2..999 items) also fills `fields.credits` and, for albums, `fields.mainPerformers` as `{values (every item's, for
reference), adds: [], removes: []}`; `editSave` takes `{adds, removes}` with the elements above (created artists included): AddValues /
RemoveValues only (MultiCreditsEditUnit / MultiPerformersEditUnit); "Remove credits" / "Remove primary artist links"
(`popup_remove_objects_picker`) are the removes.

### Settings > Library: un-merge and genre mappings

`libraryMappingsLoad {what?: "artists"|"works"|"genres"}` -> prop `libraryMappings {supported: {settings, performers, works, genres,
skippedFiles}, loading?, failed?, artists?: [{source, target}], works?: [{source, target}], genres?: [{fileGenre, genre, hidden, edited}]}`;
`libraryMappingsClear`. `supported` is the Library service's IsSettingsSupported / IsPerformerMappingSupported / IsWorkMappingSupported /
IsGenreMappingSupported / IsSkippedFilesSupported, the conditions of the rows "Import settings", "Un-merge artists" - "This allows you to
un-merge artists previously merged via editing.", "Un-merge compositions" - "This allows you to un-merge works previously merged via
editing.", "Genre mappings" - "Map genres embedded in your music files to genres within Roon." (with import setting `UseLocalGenres` off: 'In
order to use this feature, "Use genres from file tags" must be enabled in import settings.'), "Skipped files". Lists: `GetPerformerMappingEditInfo`
/ `GetWorkMappingEditInfo` / `GetGenreMappingEditInfo`. `unmerge {kind: "artist"|"work", sources: [source oid...]}` is a row's "Unmerge"
(`EditPerformerMappings` / `EditWorkMappings` with RemoveMappings = the sources), then the list again. Genre mappings ("Edit genre mappings",
"Filter genres", "Genres from your files", "Genres in Roon", "Hidden"; dialog "Filter Roon genres", "Select genre above", "Save", "Cancel"):
`genreMappingSet {fileGenre, genre}` (Save), `genreMappingHide {fileGenre}` ("Hide": a mapping to no genre), `genreMappingReset {fileGenre,
genre}` ("Set to default": the mapping removed), each `EditGenreMappings(GenreMappingEdit{AddMappings | RemoveMappings: [{LocalGenre, Genre}]})`,
then the list again. Help "Genre mapping": "Genre mappings let you customize Roon's handling of the genre tags embedded in your files. This
ensures everything is organized properly.", "These mappings only affect how your genres are displayed in Roon, and Your files are not
modified.", 'Note that to see mapped Genres in Roon, you will need to choose "Show Genres From File tags" in Import settings.'

### Metadata wizard (album Options: identify) and disc identify

`identifyStart {oid}` reads the album's files (`GetAlbumTrackLites`, `GetExtendedTrackInfo(IEnumerable<long>, Raw)`, RoonApp's MusicTags over
FileTagsMulti: the clean tags the Core reads back) and sends `Metadata::AutomaticSearch(tocs, files)`:

```
identify { mode: "autofind"|"search"|"reorder", status: "InProgress"|"Success"|<Core status>, error?, album, albumHint, artistHint,
           useFileTags, hasAutoFind?, list?: [album row], searchStatus?,
           chosen?, editions?: [{confidence, releaseDate, releaseTitle, labels, format, performedBy, metadataAlbumId, tracks}], selected?,
           header?, rows?: [{track, file, badLength?, editable?}], mismatchText?, saving?, saved? }
album row = {oid, albumId, linkId, title, performedBy, year?, image}
```

AutoFind ("Automatically detecting your album", "Please check if your album is below. If so, select it to continue.", "Error while trying to
detect your album: <status>", "Manually search for album") goes on to the search when nothing, or only the album itself, was found.
`identifySearch {album, artist}` (`Metadata::UserSearch`; "Manually search for your album", "Give us some clues to help find your album.",
"Search for an album or artist.", "No results found.", "Please check your network connection and try again."), `identifyUseFileTags {on}`
("Use file tag info": the album artist and album most files agree on), `identifyChoose {oid}` (`Metadata::GetMatchingEditions`, the Reorder
phase: editions by confidence, "We found 1 different edition of This album" / "We found N different editions of This album", "CD release" ...
"Other release", "Let's make sure everything is in order", "Match your files with the correct metadata track"), `identifyEdition {index}`
("x of y", rebuilds the rows), `identifyMoveFile {from, to}` (up / down: the files move, the tracks stay), `identifyAddRow` ("If you have files on
the right side that don't match with anything on the left side, adding a row can help you fix up the album."), `identifyEditRow {row,
mediaNumber, trackNumber, title}` (rows without a metadata track; "Disc", "Track", "Title", "Untitled"), `identifySave`
(ConfirmationAlbum.method_commit: AlbumEdit{MetadataAlbumId, ClearMetadataEdits}, per file TrackEdit{MetadataTrackId or the typed title /
numbers, ClearMetadataEdits}; failure "Error Saving changes. Please try again later."), `identifyRevertToTags` ("Use basic File information":
MetadataAlbumId / MetadataTrackId ClearBaseValue), `identifyBack`, `identifyClear`. Rows pair files with the edition's tracks as Roon does
(positional when both are complete, else by numbers, then by title; the title score is an edit-distance stand-in for Roon's
FuzzyStringCompare, which isn't in the decompiled sources). `badLength`: 5 s or more apart. "1 track doesn't match. If you're sure everything is
in order, click Save." / "N tracks don't match. ...".

Disc (`dialog_identify_disc`, with the album's editor open): `discIdentifyStart {mediaNumber}` -> `identify {mode: "disc", title: "Identify disc
N of M", text: "“<album>” stays as it is and no tracks move.", phase, suggestions: [album row + linkedElsewhere | {isSet: true}], noSuggestions,
albumHint, artistHint, useFileTags, showingResults?, results?, searchPhase?, error?}`: AutomaticSearch over that disc's files ("Suggested from
this disc's track layout", "No albums match this disc's track layout", "Couldn't look up suggestions"); `discIdentifySearch {album, artist}`
(UserSearch; "Search results", "No albums found. Try fewer words.", "The search failed."), `discIdentifyBack` ("Back to suggestions"),
`discIdentifyUseFileTags {on}`. The choice is saved with the album: `editSave {discs: [{mediaNumber, link: "identify", memberAlbumId:
<linkId>}]}`, or `link: "deny"` for the set itself ("This is the set you are editing. Choosing it leaves the disc as "Disc N"."); "Already
linked to another disc in this set." for `linkedElsewhere`.

### Track grouping editor (albumizer): "Group tracks", "Missing or extra tracks", "Merge albums"

`albumizerStart {albums: [oid...]}` (one album: "Missing or extra tracks"; several: "Merges the selected albums into one new album."; more than
150: "Please try this action with 150 or fewer albums at a time.") or `{tracks: [oid...]}` ("Opens the track grouping editor, where you can
confirm the track list and create a new album.") reads the files (`GetAlbumTrackLitesIncludingHidden`, `GetExtendedTrackInfo(IEnumerable<
TrackBase>, Raw)`); loomd keeps the session (AlbumizerSession):

```
albumizer { title: "Edit track grouping", loading, failed?, discs: [{mediaNumber, title: "Disc N", trackCount, lengthSeconds, current,
            markers: ["Currently editing", "Has duplicates", "Multiple album values", "Multiple artist values", "Multiple subdirectory values"],
            canRenumberTracks, canSortTracks, didReorderTracks,
            tracks: [{oid, trackId, mediaNumber, trackNumber, title, album, artist, path, duration, fileMediaNumber, fileTrackNumber,
                      edited, duplicate}]}],
            summary, warning?, hasDuplicates, isEdited, canRenumberDiscs, canSortDiscs, didReorderDiscs, didReorderTracks, didReorderAny,
            currentDisc, supportsFileSearch, saveLabel: "Create album (N discs, N tracks)",
            confirmFixDuplicates?, renumberWarning?, confirmSave?, findMissing?, saving?, saved?, album? }
```

Commands: `albumizerSelectDisc {disc}`, `albumizerOrganize` ("Organize discs"), `albumizerSortAll` / `albumizerSortDiscs` / `albumizerSortTracks
{disc}`, `albumizerRenumberDiscs` / `albumizerRenumberTracks {disc}` ("Re-number discs?" / "This will re-number the discs from 1 to N according
to the current order on the screen. Are you sure?"), `albumizerMoveDisc {from, to}` / `albumizerMoveTrack {disc, from, to}` (drag),
`albumizerSetDisc {disc, mediaNumber}`, `albumizerSetTrack {track, trackNumber?, mediaNumber?}`, `albumizerMergeDiscs {discs, to}` ("1 track will
be merged into:" / "N tracks will be merged into:", "Merge discs"), `albumizerMoveTracks {tracks, to}` ("Move to disc N", "Move tracks to new
disc"), `albumizerRemoveDiscs {discs}` / `albumizerRemoveTracks {tracks}`, `albumizerRevert` ("Revert changes?" / "This will revert all changes
made on this screen."), `albumizerFindMissing {text}` (`Library::FileSearch` with 5000: `findMissing {text, loading, results: [{track, number,
title, album, artist, path}], countText}`, "Displaying N tracks", "Found 5000+ tracks. Try searching for something more specific."),
`albumizerAddTracks {tracks, mediaNumber?}` (without it: "Keep original disc numbers"), `albumizerSave {renumber?, confirmDuplicates?}`
(`renumberWarning`: "Save without re-numbering?", "Re-number and save" = renumber true; duplicates need confirmDuplicates after `confirmSave`
"Are you sure?"), `albumizerClear`. The save is one `Library::Edit` with a TrackEdit per track {AlbumId = a new album's temporary id
`(n << 8) | 0x1E`, MediaNumber, TrackNumber}; then `albumizer {saved: true, album: <the first track's album oid>}` (Roon opens that album).
Summary: "All tracks are from TIDAL.", "All tracks are from Qobuz.", "Some tracks are from TIDAL, remaining tracks are located in ...", "Some
tracks are from TIDAL, remaining tracks are local.", "All tracks are located in ...", "All tracks are local."; "Warning: This album has more than
one track with the same disc and track numbers."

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
- `listeningDetails {first, last, tab?}` -> prop `listeningDetails {first, last, tab, loading, status, timeSpanType, header, range, firstDay, lastDay, genres, performers, albums, maxPerformer, maxAlbum}`: dialog_profile_listening_details for a span of the calendar (`ProfileListening::GetDetails(firstdayidx, lastdayidx)` on Home's `GetProfileListening` answer; the indexes are positions in `home.listening.weeks[*].days`, oldest first, `last` included). `header` is "Since " + date / the date / "Week of " + date by `TimeSpanType`; rows carry `minutes`. `listeningDetailsClear` closes it.
- "Dismiss from this list" (item menu #31): `itemMenu` with `hint.dismissList` = the recommendation list the album is shown in offers it for albums. The Core's lists: `NewReleasesForYou` (Home), `GenreNewReleases`, `PerformerNewReleases`, `AlbumNewReleases`, `PerformerRecommendedAlbums`, `PerformerLatestAlbums`, `PerformerAppearsOnAlbums`. The entry calls `dismissRecommendations {list, oids}`: `Library::DismissRecommendations(rectype, albums)`. The Core keeps an album out of that list for 180 days (`Database.DismissRecommendation(..., Now + 180 days)`) and only takes albums.
- `discover` shelf rows carry `caption`, the box's line in Roon's words: "Featured Artist" (mainPerformers), "Featured Performer" (collaborators), "Featured Composition" (works), "You’ve been listening to a lot of <style>, try this", "Blast from your past", "Released This Week in <year>" / "Released This Month in <year>", "Added Today" / "Added Yesterday" / "Added N days ago" (with `daysAgo`), "Released <short date>", "<decade>s" (decades), "Hot Track", "Featured Collaboration", and "Genre" for the genre boxes with `genreTitle` (the genre, or "<decade>s <genre>").
- Home's streaming playlist rows (Roon's Home boxes `qobuz` and `tidal`, home.broo:2266-2301): while Qobuz is signed in (`services`
  has it) "Qobuz Playlists" (header image `detail_header_qobuz`) is `shelf {service: "qobuz", method: "GetAllEditorPickPlaylists",
  count: 30}` (no genre filter: Roon passes an empty list); while TIDAL is, "TIDAL Playlists" is `shelf {service: "tidal", method:
  "GetRecommendedPlaylists", count: 30}`. In Roon's order they come after the Discover tile, Qobuz first.
- `home.featured`: the collaboration card's `label` is Roon's all-caps "Collaborators" (the card template's header,
  componentlibrary.broo:34389-34391, in Home's copy) and its `title` Roon's `translate_more_from_x` over every performer: one name,
  "A and B", "A, B, and C", "A, B, C, and D" (Roon's own four-name branch reads names 0, 1, 1, 2, "A, B, B, and C"; Noa's decision: Loom names all four), more
  joined with ", ". "Play tracks" plays `tracks`; Roon's "view all tracks" (`GMS_go_viewall_collaboration_tracks`) lists the same
  `tracks`.
- History rows (`library:history`) carry `playedAt` (ISO, for Roon's "Just now" / "N minutes ago" / ... "Played" column), `secondsPlayed`, `playedText` ("x% / m:ss": the share of the length played and the length; "m:ss / n/a" without a length), `fromRadio` (`IsFromSwim`), `fromMix`, `isLive`, `available`, `corrupt`, `hasLyrics`, `hasLrc`.

## Detail pages (parity batch 6)

**Load states.** `album`, `artist` and `work` carry `status` (InProgress, Loaded, NotFound, NetworkError, NotLoggedIn, Deleted, Error) and `statusText`, Roon's words: album "Loading album..." / "This album was not found." / "There was a Network error in accessing this album. Please check your internet and try again." / "Album unavailable. Check your Internet connection or your streaming services settings." / "Unexpected error loading album. Please try again later. (<status>)" (shows: "show" for "album"; "Show unavailable. ..."); artist "Loading artist..." / "This performer was not found" / "There was a Network error in accessing this performer. Please check your internet and try again" / "Performer unavailable. ..." / "Unexpected error loading artist. Please try again later. (<status>)"; work "Loading composition..." / "This composition was not found" / "There was a Network error in accessing this work. ..." / "This composition was not found." (not logged in) / "Unexpected error loading work. Please try again later. (<status>)".

**Album page.** `album` adds: `version`, `releaseDate`, `originalReleaseDate`, `recordingStartDate`, `recordingEndDate` (words: "5 December 2022", "December 2022" or "2022"), `catalogNumber`, `productCode`, `country`, `labels`, `explicit`, `identified` ("Unidentified" when false), `available`, `isLive`, `isBootleg`, `isCompilation`, `isShow`, `isVariousArtists`, `type`, `typeLine` (Roon's "Type" row: Show, Single, Soundtrack, EP, Other, then Live, Bootleg, Compilation, joined ", "), `loudnessRange` (raw, for "Dynamic range"), `source` (local | tidal | qobuz | kkbox | nugs), `banned`, `listenLater`, `inLibrary`, `missingTracks` and `completeAlbum: [{service, id, text}]` ("View complete album on TIDAL / Qobuz / KKBOX"; `openStreamingAlbum {service, id}` opens it for TIDAL and Qobuz: `Tidal::GetAlbum` / `Qobuz::GetAlbum(long)`), `imageCount` ("N Images") and `documents: [{id, auxFileId, url, title, subtitle, fileName, relativePath}]` ("1 PDF" / "N PDFs" and popup_document_picker; `url` is the Core's /auxfile/<id>, the "Open file" target). `discHeaders[n]` add `image` (the disc cover: dialog_disc_cover), `date`, `year`, `memberAlbumKey`, `memberAlbumTitle`, `memberAlbumArtist` (a disc that is an album of its own: "Other versions" opens that album's versions; the key is the album to open for it, from `Library::GetOpenableAlbumsForMetadataAlbums`, and "" when there is none). Track rows add `librettistsBy`, `conductedBy`, `ensembles` ([{key, oid, name}]), `location`, `performanceDate`, `performanceEndDate`, `isLive`, `explicit`, `hasLyrics`, `hasLrc`, `available`, `playable`, `corrupt`, `banned`, `listenLater`, `source`, `kbps` (lossy), `sectionName`, `partName`. New sections under the track list: `moreFromCollaborators {people, albums}` (`GetOneBoxAlbumMoreFromCollaborators`) and `similarPerformers` (`GetOneBoxAlbumSimilarPerformers`). Every Roon text (`reviews`, `bioSources`, work `texts`) entry carries `language`, `sourceId` (`<source>:<language>`, Roon's text picker) and `mentions: [{kind: artist | album, key, name}]` ("Mentioned in this review", from the text's [[id|name]] links; artists and albums apart by the id's type byte).
- `albumAction` gains `ban` / `unban` (`FavoriteOrBan(Sooid, AlbumBase, Ban | None)`), `removeListenLater` (`SetListenLaterState(.., None)`) and `addLibrary` (`Library::AddToLibrary(Profile, AlbumBase)`, "Add to Library").
- Track credits (`trackAction {action: "credits"}`): `trackSheet.credits` rows add `oid`, `type` and `section` ("Composers and performers" or "Production"); the sheet adds `albumKey`, `albumTitle`, `mainPerformers` and `releaseInformation: [{role, name, label?}]` (the album's labels, and its country, product code and catalog number when it is the open album page; a `label` row opens the album browser with the label Focus, Roon's DT-28). Lyrics sheets add `author`, `publisher`, `byline` ("-" author " (" publisher ")"), `licensedBy` ("Lyrics Licensed & Provided by LyricFind") and `licenseUrl`. The file info sheet adds `file` (below).
- `file` (dialog_extended_track_info, from `GetExtendedTrackInfo`): `{source, inLibrary, viewOnServiceUrl, path, localPath, directory, format, formatText, sampleRate, bitsPerSample, channels, bitrate, mqaSampleRate, lossless, corrupt, loudnessRange, created, modified, added, volumeLeveling {label, trackGainDb, albumGainDb, trackPeakDb, albumPeakDb}, fileTags: [{key, value}], comment}`. `volumeLeveling.label` is Roon's "Volume leveling (file tags)" / "(legacy Roon analyzer)" / "(R128)" by the data's source.

**Now Playing.** While `nowPlayingDetails` is on, prop `nowPlayingFile` follows the playing track: `{trackKey, source, isLive, albumKey, isShow, albumInLibrary ("In my library"), showDate, showLocation, showLine (Roon's second label under a show, verbatim: "<date as words> · <city> <state>"; see NP-29), file (as above: the format line, bitrate, MQA, "CORRUPT", dynamic range), performers: [{key, oid, name, photo, avatar}] (the Artist photo page's images), credits: [{key, oid, name, role, type, section}] (the Credits page), discNumber, discImage (the Disc art page), album (the Review page's metadata block: the album fields above plus oid (what `albumImages` wants), rating, profileRating, isPick, isDuplicate, lengthSeconds, added, documents), releaseInformation: [{label, value}]}`. `nowPlayingFile {}` (the call) asks again.

**Artist page.** `artist` (and `nowPlayingArtist`) add `relatives: [{field, heading, people}]` (Roon's "Married to", "Grandchild of", "Grandparent of", "Parent of", "Child of", "Sibling of", "Relative of", "Studied with", "Member of", "Members of <name>") and `related: [{field, heading, people}]` (the related artists view-all: "Influences" (`Followed`: whom the artist followed), "Followers" (`Influenced`), "Collaborated with <name>", "Associated with <name>", "Studied with <name>", "<name> conducted", "<name> founded", "<name> founders"). New one-boxes: `heyday {title "In their prime", startYear, endYear, subtitle, albums}` (`GetOneBoxHeydayAlbums`), `alsoFrom {location, groupsOnly, title "Groups formed in <place>" | "Artists born in <place>", people}` (`GetOneBoxPerformerAlsoFrom`), `featuredCollaboration {people, tracks}` (`GetOneBoxPerformerFeaturedCollaboration`), `coveredPerformer {title "Performing the music of <name>", performer, tracks}` (`GetOneBoxPerformerFeaturedCoveredPerformer`). The view-all pages are these lists (and the existing `popularTracks` / `libraryTracks`: "Popular tracks by" / "Top tracks in my library by" + name).
- `artistPicker {filter}` -> prop `artistPicker {filter, loading, total, rows: [{key, oid, name, title, image}]}` (popup_artist_picker: the first 100 artists of Roon's people browser by name, narrowed by the text; no filter = all of them); `artistPickerClear`. `editPicker {kind: "artists"}` is the same as a paged model.

**Composition page.** `work` adds `topConductors` and `topEnsembles` (`GetOneBoxWorkTopConductors` / `GetOneBoxWorkTopEnsembles(WorkLite, Sooid)`), `parts: [{title, role, firstLine, sequence, alternate, section}]` (`Work.Parts`) and `tags: [{key, oid, name}]` (`work_detail.tag_link.tag`).

**Mix page.** `openMix {oid}` (a Home `mixes` row's oid) -> prop `mix {oid, loading, status, kind: performer | genre, subject, label "Daily Mix", title "<subject> Mix", saveName "Daily Mix: <subject>", touchstones, images, image, trackCount, lengthSeconds, counts ("N tracks"), error?, itemsError?}` (`Library::GetMix(MixId, cb, name languages)` then `Mix::GetItems`) and `list:mixItems` (one track row per MixItem: `index`, `mixItemOid`, `parts` and `trailing` "N parts" for multi-part performances, plus the track row marks above). Errors: "There was an error loading your mix." and "There was an error loading your mix's tracks (<status>).". `mixClear` closes it. `saveMix {oid, name, folder?}` is popup_save_mix: `Mix::GetItems`, `CreatePlaylistFromMediaIds(name)`, then `MovePlaylist` into the folder; `mix.saveError` is "Enter a valid name" or "There was an Unexpected error: <status>". Playing it is the existing `playHome {kind: "mix", oid}`.

**Playlist page.** `playlistExtras {oid}` -> prop `playlistExtras {oid, hasCustomCover, cover, supportsCover, supportsImprover, supportsSmart, readOnly, readOnlyNote, type, folder: {id, oid, name, roonFolder} | null (the root)}` (`Playlists::GetPlaylistFolder(PlaylistFolderId)`; `readOnlyNote` is Roon's "You can't make changes to iTunes / TIDAL / Qobuz playlists." or "... because it comes from an external source." + " To edit this playlist, you can make a copy of it first."), and for Roon's curated playlists (`editorial`, PlaylistType RoonEditorial) `description`, `externalLink` ("more info"), `curatedBy` and `genres` (the genre chips).

**Tag page.** `tagInfo` adds `sampleImages` (up to four image keys of `Tag.SampleImages`: the header mosaic) and `countsText` (the subtitle: "N albums, N artists, N composers, N tracks, N compositions, N genres, N tags, N playlists", non-zero ones only). Every browser's Focus has a `tags` column now, so "View all albums / tracks / artists / composers / compositions" opens the browser with the tag as a Focus value (`{column: "tags", id: <tag oid>}`).
- `playlistCover {oid, path}` sets the image (`Images::AddImage(bytes of the file)` then `UpdatePlaylist(PlaylistParameters{CoverImageId})`), `playlistCover {oid, remove: true}` clears it (`ClearCoverImage`); `playlistExtras.coverResult` is CoverOk | CoverInvalidImage | CoverFailed and `coverError` Roon's "That image couldn't be used. Please choose a PNG or JPEG file." / "Couldn't save changes. Please try again.".
- `clonePlaylistToLocal {oid}` ("Save a local copy": `CreatePlaylistFromPlaylist(profile, pl.Name, null, false, pl)`; a Duplicate answer means it exists already), then opens the copy.
- `playlistImproverItems {oid}` -> prop `playlistImproverItems {oid, loading, items: [{id, improver, improverOid, label, index, playlistItemId, old, new}]}` (the improver overlay; `label` "Missing track found", "Upgrade quality", "Duplicate track will be removed", "Matched to library"), after `loadPlaylistImprover` (when Roon refuses that, `playlistImprover` is `{oid, loading: false, failed: true, total: 0}`). `commitImprovements {oid, items: [ids]}` is "Save N improvements": `PlaylistImprover::CommitImprovements` per improver with its chosen items.
- `checkPlaylistDuplicates {playlist, kind: media | performers | composers | performances | playlists, oids}` (object oids for every kind; for `media` loomd sends the objects' Core ids, `TrackId` / `AlbumId` / `WorkId`, as Roon does, and drops an oid that has none) -> prop `playlistDuplicates {playlist, name, status, total, duplicates, source, seq, title?, text?, detail?, buttons?}` (`Playlists::CheckDuplicate`; `source` is the Core's DuplicateSource number: 0 None, 1 Playlist, 2 Selection, 3 Both); with duplicates: `title` "Duplicate track found" / "Duplicate tracks found", `text` Roon's sentence (which case gets which is inferred from the counts and `DuplicateSource`), `detail` "including 1 duplicate" / "including N duplicates". `clearPlaylistDuplicates`.

## Artist and composition pages, round 2 (loomd2)

docs/roon-parity.md DT-29, DT-32, DT-41, DT-67, DT-68, DT-69, DT-131, LB-113 (parity round 2, agent F). Everything is additive and
lives in the existing `artist`, `album`, `work` and `folderInfo` props; no new top-level prop.

**Focus panels of the detail pages.** One shape for every panel, the Albums panel's: `[{id, title, mode?, multi, values, all, more}]`
with `values [{id, text, count, selected, exclude, icon?}]` (the first six by count plus every applied one), `all` (every value by
count) and `more` ("local" when there are more than six). Filter rows are the Albums panel's `{column, id, exclude}`; `modes
{column: "all" | "any"}`, a column's default is Roon's (`mode` on the column). Ids: `format` (Qualities: "cd" "CD Quality",
"lossy" "Lossy", "mqa" "MQA", "dsd" "DSD", "high" "Hi-Res"), `type` (the discography group: MainAlbums "Main albums", OtherAlbums
"Singles and EPs", ComposerAlbums "Composed by", ProductionAlbums "Production", AppearanceAlbums "Appearances", Compilations,
DeemphasizedMainAlbums "More from", Bootlegs), `source` (MediaSource: id the number, text "TIDAL", "Qobuz", "KKBOX", "" for Local,
`icon` local | tidal | qobuz | kkbox | nugs), `performers`, `composers`, `conductors`, `ensembles`, `producers`, `genre` (id the
object's oid), `role`, `label`, `instrumentation`, `form`, `period` (the string), `works` (titled "Compositions", the WorkLite oid).
Column sets and order are Roon's per panel and performer class (artistdetails.broo `$focus_artist_details_*_defaults`,
workdetails.broo `$focus_work_details_*_defaults`). Each panel comes with `...FocusCounts {inLibrary, notInLibrary, favorite,
notFavorite, played, notPlayed, live, notLive, complete, notComplete}` from the FilterInfo's Is*Count members. The applied values
become the browser filter's Require* / Exclude* members, with `<column>Mode` Or for a Match-any column that has values.

**Discography: albums view (DT-68).** `artistDiscographyView {view: {sort, ascending?, text, library, favorites, focus, modes}}`
stores `artist.discographyView` and reloads `Library::BrowsePerformerAlbums` with Roon's spec: `sort` "Popularity" (default),
"Date" (Ordering OriginalReleaseDate) or "Title"; `ascending` defaults to false for Popularity, true for the others (picking a sort
sets the flip that way in Roon); `text` is trimmed; `library` = RequireInLibrary, `favorites` = RequireIsFavorite. Without a
streaming service the spec also has IncludeHidden = Show hidden and DisableEquivalenceBasedDuplicateHandling (Roon's
`!has_streaming_service`). Roon's "Library" toggle shows with a streaming service; its count is `discographyFocusCounts.inLibrary`.
The artist prop carries `discography: [{type, title, viewAllTitle, collaborator, total, more, albums}]` (`title`
Roon's group header, "With <collaborator>" and "More from <artist>" included; `viewAllTitle` "All Main albums", "All singles and EPs", "All production",
"All with <names>" or "All appearances"), albums as album rows plus `year`, `releaseDate`, `originalReleaseDate`, `version`,
`mediaCount` ("Multi-disc set"), `isLive`, `isBootleg`, `isCompilation`, `favorite`, `banned`, `inLibrary`, `service`, `type`,
`source`, `date` and `showType` (the "More from" group shows each album's type); `discographyCount`, `discographyLoading`,
`discographyStatus` (InProgress, Loaded, or the Core's status) with `discographyStatusText` "Discography unavailable" and
`discographyStatusDetail` "Make sure your storage device is connected or check your internet connection and streaming services
settings." on failure; `discographyFocus` / `discographyFocusCounts`; `discographyViews` (["albums", "recordings"], or ["albums"]
for a classical composer only: Roon's View menu), `classicalPerformer`, `classicalComposerOnly`.
`total` counts a group's albums, `more` is true when not all of them are in `albums`. That happens only in a frontend that
runs loomd's code itself and calls `LiveSource2::setDiscographyWindow(n)`: it gets the first n of each group, and
`artistDiscographyMore {type, collaborator, count}` for more (count: how many in all). loomd sends everything.

**Discography: recordings view (DT-69).** `artistRecordingsView {view: {sort, ascending?, complete?, text, library, favorites, focus,
modes}}` stores `artist.recordingsView` and asks `Library::BrowsePerformerTracks(Profile, PerformerLite, TrackBrowserSpec)` (Grouping
Performance; `sort` "Popularity" (default), "ReleaseDate" (Ordering OriginalReleaseDate), "Date" (recording date) or "Title";
`complete` = RequireIsCompletePerformance, "Only complete performances", default the `onlyCompletePerformances` pref).
A row's `complete` is false only where the Core knows of complete recordings (`IsCompletePerformanceCount`); it is true for a
work or artist without any, on the work page too.
`artistRecordingsMore` loads the next 24 groups (`PerformerTracksGroup::Load`). Prop: `recordings: [{index, oid, oids, trackKey,
performanceOid, title (the work's), tracks, length, complete, image, album, albumKey, performedBy (the album's line),
performedByPeople, composedBy, conductedBy, featuring, ensembles, mainPerformers ([{key, oid, name}]), performedLabel ("Performed
at" | "Performed", inferred), performedText, recordingDate, releaseDate, dateText (by the sort), appearsOn}]`, `recordingsTotal`,
`recordingsMore`, `recordingsLoading`, `recordingsStatus` / `recordingsStatusText` ("Recordings unavailable"), `recordingsFocus` /
`recordingsFocusCounts`. Roon's rule for the people (artistdetails.broo:5386-5509, over every track of the performance):
"Performed by" lists `performedByPeople` (the ensembles, else the main performers) and falls back to the `performedBy` line when
both are empty; "Featuring" is `featuring` (the main performers, only next to ensembles). Roon's texts: "Performed by", "Composed
by", "Conducted by", "Featuring", "Performed at", "Performed", "Appears on". Play a row with `playSelection {kind: "track", oids,
how}`; the album link opens the album (Roon highlights the performance: `performanceOid`).

**Compositions tab and composition page Focus.** `artistWorksView` and `workView` take `focus` and `modes` too; the artist prop gets
`worksFocus` / `worksFocusCounts` (Instrumentation, Form, Period), the work prop `focus` / `focusCounts` (the recordings or albums
panel: Format, Source, Performers, Conductors / Ensembles for classical works, Composers, Producers, Genre, Label).

**nugs Shows (DT-67).** While nugs is signed in, opening an artist fills `artist.nugsRecent {title "Shows", tabs ["Latest",
"Popular"], latest, popular}` from `GetArtistRecentReleases` / `GetPopularArtistReleases(performer, 0, 30)`, and, when the account
can also stream (`IsStreamingCapable`), `artist.shows {loading, loadingText "Loading shows...", empty "No nugs releases found",
rows (album cards plus `year`, `showDate`, `isShow`), sections [{label: year, count}] (one per run of the same year, as Roon's
section headers), total, more, status}` from `Nugs::GetArtistReleases(performer, offset, 30)` (Roon shows the Shows tab when
`rows` is non-empty). `artistShowsMore` loads the next 30.

**Album page sections (DT-32).** `album.moreFromGenre: [{genre, header "Explore", title, startYear, endYear, subheader
"<start>-<end>", albums}]` (`Library::GetOneBoxMoreFromGenre(AlbumLite, Sooid)`, only on a Core with
`SupportsOneBoxMoreFromGenre`); with nugs signed in `album.nugsLiveShows {title "More shows from <album artist>", tabs, latest,
popular}` (`GetArtistRecentReleases` / `GetPopularArtistReleases` of the album's first main performer, 0..100) and
`album.nugsFansAlsoListenedTo {albums}` (`Nugs::GetSimilarReleases(album, 0, 100)`).

**Versions (DT-29) and disc versions (DT-41).** `album.versions` rows add `version`, `tracksText` ("1 track" / "N tracks"),
`formats`, `formatText` ("Mixed track formats" or the one format), `onTidal`, `onQobuz`, `onKkbox`, `isLocal`, `dynamicRange`,
`storageLocations` (relative paths) and `canAddToLibrary` (a streaming version: add it with `itemAction {kind: "album", oid, action:
"addLibrary"}`). `discVersions {disc, key?}` (key: the disc's `discHeaders[n].memberAlbumKey`, the default) loads the member album
(`Library::GetAlbum(long)`) and sets `album.discVersions {disc, memberAlbumKey, title "Other versions", loading, status ("loaded" |
"notfound"), rows}`: its versions ordered as Roon's `by_quality` (library first, primary first, FLAC first, then bit rate, MQA rate,
explicit), rows as the versions rows above. `discVersionsClear` closes it.

**Folder counts (LB-113).** `folderInfo` adds `folderCount`, `fileCount` and `countText` ("1 folder" / "N folders" and "1 file" /
"N files" joined by " · ", a part left out when zero) from the running `VirtualFolderItemQuery`'s FolderCount / FileCount, read
again on every folder query restart. `subtitle` stays the folder's own "N tracks · size".

**View-all lists (DT-71 to DT-74).** Roon's view-all pages take their data from the page that opens them (`GMS_go_viewall*`,
main.broo:1818-2047); `artist.newReleases` now carries the whole one-box list (it stopped at 30) so its view-all page has it all.

## Gaps the frontend round reported, part 2 (loomd2, agent K)

All additive; every existing field and call keeps its shape. Each item was read from Roon's client first (the reference in
brackets).

**Fixes.** The `decade` focus filter honours `min` / `max` (menu_focus_year's range; a decade row alone still means its ten
years). `album.source` reads nugs as MediaSource 0x1000. Shelf keys append `/year=`, `/song=`, `/venues=` when those arguments
are given and the caller gave no `path` (src/core and loomd), so nugs shelves no longer share a model; keys with a `path` are unchanged. `list:liveradio`, `list:radiocategories`,
`list:radiocategorystations` / `radiocategorylocal` / `radiocategorychildren` take `languages: [..]`
(RadioBrowseCriteria.RequireLanguages, popup_radio_language_region_picker). Qobuz's favourite-artists shelf failure reads
"Failed to load artists" (desktopqobuz.broo:694).

**Rows and props.**
- `nowPlayingInfo.banned`, queue rows `banned` (the heart's ban state).
- `libraryStatus`: `supportsGlobalBans`, `supportsListenLater` (Library flags), `mainPerformerCount`,
  `mainPerformerCountIncludingHidden` (artistbrowser_title "N of M artists": M by Show hidden), `hiddenTrackCount`,
  `hiddenAlbumCount`, `hiddenWorkCount`, `localizedNamesEnabled` (library.localized_names_enabled: the genre editor's
  "Localized genre names" switch shows only with it). Republished when the Library object changes.
- Bio / review entries (`artist.bio`, `bioSources[]`, album reviews, composition texts) carry `links`: every `[[id|name]]` of
  the text the client can open, `kind` artist / album / work (Utils.IsWorkId types 193, 116, 124, 174, 100; `key` is the id,
  openWork takes it). `mentions` stays Roon's "Mentioned in ..." list (performers and albums only,
  method_translate_performer_album_links_to_ids).
- `artist`: `oid` (its PerformerLite, a "performers" Focus value), `age` (-1 = none) and `agedText` " (aged N)" (artistdetails.broo:2864: Individuals with a birth date,
  floor((birth.days_ago - death.days_ago) / 365.25); use it next to `born` / `died` instead of the "(aged N)" that `died` already
  carries by a calendar count, which stays for backward compatibility), `tags` / `composerTags` ([{key: TagId hex, oid, name}], PerformerTags /
  ComposerTags), `roonPerformerId` (the photo credit), `topEnsembles` (GetOneBoxComposerTopEnsembles).
- `work`: `oid` (the WorkLite), `compositionDates` (composition_dates: "1910", "1910 - 1917"). `work.rows` (recordings) add
  the artist recording row's `composedBy`, `conductedBy`, `featuring`, `ensembles`, `mainPerformers`, `performedByPeople`,
  `performedLabel`, `performedText`, `recordingDate`, `releaseDate`, `dateText`, `appearsOn`.
- `album.tags` ([{key, oid, name}]), album track rows `lastPlayed` / `lastPlayedMs`, track rows' `tags[]` carry `oid` (the
  TagLite, what tagItem takes). `album.moreFromArtistTimeline` (AlbumMoreFromArtist.Timeline.Albums) with
  `moreFromArtistTimelineTitle` "Popular releases" (Timeline.IsFallback) or "Selected discography" (albumdetails.broo:5126).
- `albumImages.images[]`: `fileSize` (-1 = unknown), `relativePath`, `format` (ImageFormat name), `bpp`, `imageType`,
  `frontCover` (type "frontcover"), `tooLarge` (albumdetails.broo:1577: image properties, file_size > 16777216, and the front
  cover or the album's only image: "This image is too large to use as a cover").
- `list:playlist` rows add the spreadsheet columns: `albumArtist`, `album`, `format`, `composer`, `composers`, `dateAdded`,
  `dateAddedMs`, `dynamicRange`, `dynamicRangeValue`, `plays`, `lastPlayed`, `lastPlayedMs`, `path`. `openPlaylist
  {oid, onlyDuplicates?}`: "Only show duplicates" = Playlist::GetItems(Sooid, PlaylistItemQueryCriteria{RequireDuplicates}).
  `playlistInfo` adds `onlyDuplicates`, `was` (after a reconnect: the `oid` this playlist was opened by before it), `status` (InProgress, Loaded, Error, Deleted) and `statusText` ("There was an error
  loading your playlist (<status>).", "This playlist has been deleted. Please select another.").
- `playlists` rows: `images` (up to four image keys), `coverImage` (the custom cover, only with
  Playlists.SupportsPlaylistCoverImages), `hasCustomCover`, `collage` (no custom cover and not exactly one image: the
  four-quarter cell, componentlibrary.broo:35121-35174), `shared` (no owner: matter_global_icon), `playlistType`, `service`
  ("TIDAL" / "Qobuz" / "KKBOX"). `playlistFolders` rows: `isRoonFolder`, `subPlaylists`, `subFolders`
  (get_all_sub_playlists / get_all_sub_folders for dialog_delete_folder's count line). `folderType` is PlaylistFolderType:
  Custom 0, Profile 1, Shared 2, Imported 3, ITunes 4, Tidal 5, Qobuz 6, KKBox 7.
- `list:folderItems` track rows: `listenLater`, `service`. My Tracks rows (`library:tracks`): `location` (storage location id,
  hex) and `relativePath` (TrackLite.ContentLocation).
- `home.featured[]` cards carry `trackRows` (the tracks as track rows: the "view all tracks" page).
- `zones[].channel.inLibrary` (Channel.IsInLibrary: radio_favorite's heart; `stationLibrary` toggles it).
- `signalPath.endpoints[]`: `productManualUrl`, `bridgeManualUrl` ("View product manual", popups.broo:4072).
- `audioDevices` RAAT server groups: devices carry `shown` (settings_audio.broo:764-767 is_shown_device: every device of a
  Nucleus / Nucleus+, else enabled, system output, USB, or a (candidate) product that isn't a secondary driver); groups carry
  `shownCount` / `hiddenCount` for "Show all" / "Show <n> more" / "Hide <n>".
- `alerts.nextScheduled {startHour, hours, startText, text, staleText, schedulingDisabled}`: dialog_bgwork's "Next
  scheduled: Starting at 2 AM (in 5 hours)." and the stale dialog's "Next Scheduled: starting at 2 AM (in 5 hours)"
  (hours_until_next_scheduled, as of the publish).
- `exportInfo`: `itemCount`, `itemKind`, `itemsText` (dialog_export_to_folder: "1 album will be exported", "N playlists will
  be exported" for artists, sic).
- Tag picker rows (`tags`): `profile` (owner profile id, "" = shared), `profileName`, `shared`, `mine`.
- `identify.rows[].file.fileTags` and `albumizer` tracks `fileTags`: [{key, value}] (ExtendedTrackInfo.file_tags:
  FileTagsMulti without RoonApp's BannedFileTags), for dialog_file_tags.
- `albumizer.saved` adds `albumKey`; `bookmarkOpen` adds `key` for artists (PerformerId) and works (WorkId).
- Multi editor: album `fields.type` ({mixed, value: "Main" ...}, saved as EditOptionalVal<AlbumType>), track
  `fields.importDate` ({mixed, value: local "YYYY-MM-DDTHH:MM:SS"}, saved as EditRequiredVal<System.DateTime>).
- `playlistDuplicates`: Roon's case logic (addmenu.broo:3816-3819) and `buttons: [{label, action: add | addNew | cancel}]`:
  new playlist or duplicates in the selection: "Add anyway", "Skip duplicates"; one or all already in the playlist: "Don't
  add", "Add anyway"; some: "Add all tracks", "Add only new tracks". `checkPlaylistDuplicates` takes `newPlaylist`; with `newPlaylist: true` and no `playlist` (Roon's "New playlist": G_check_playlist_duplicates with a null target, playlistbrowser.broo:93-116) it takes the new playlist's `name` and the Core checks the selection against itself (source 2 = Selection). Every check is answered (`status` "NotChecked" when there is nothing the Core can check: no playlist, no Playlists service or no ids for the items), and every answer carries a new `seq`. `itemAction {action: "newPlaylist", name, excludeDuplicates: true}` ("Skip duplicates") puts each track in once, at its first place.

**Calls.**
- `itemAction {action: "playlist", excludeDuplicates: true}` (and the selection bar's): the add with exclude_duplicates,
  Playlists::InsertMediaUnified(Playlist, PlaylistInsertionParameters{ExcludeDuplicates, MediaIds | Performers | Composers |
  Performances | Playlists, Profile}) when the Core has SupportsPlaylistInsertionParameters.
- `itemAction {action: "newPlaylist", folder}`: create in that folder (CreatePlaylistFromParameters with PlaylistFolderId),
  then add the items.
- `createPlaylist {name, folder?}`: `folder` is a playlist folder's id (hex, as in prop `playlistFolders`); without it the
  playlist is made at the top.
- `callResult` for `createPlaylistFolder` / `renamePlaylistFolder` ("Enter a valid name", "This folder cannot be renamed",
  "This folder does not support sub-folders", "Folder hierarchy is too deep.", "There was an Unexpected error: <status>"),
  `createSmartPlaylist` ("Enter a valid name" / "There was an Unexpected error: <status>") and `versionsGroup` (ok with
  `albumKey` / `albumOid` of the primary album, to open its versions as Roon does).
- Exports are Roon's client queue (Export.cs): every `exportRun {dest, cleanUp?}` adds a group made from the current
  `exportInfo` to the active list, and the groups run one at a time (Export._Spin). Prop `exports {active, completed,
  failed, isActive}`: rows `{id, status, statusText, location, started, ended?, trackCount, completedTrackCount,
  failedTrackCount, playlistCount, completedPlaylistCount, failedPlaylistCount, progressText, failedText}` (dialog_exports,
  topbar.broo:1914-1962: statusText "Exporting" / "Queued" / "Paused" / "" (Success) / "Failed, out of space" / "Failed,
  destination not available" / "Failed, not authorized" / "Failed"; progressText "X of 1 track" / "X of N tracks", a
  queued group "N tracks"; failedText "1 track failed" / "N tracks failed"; Roon lists failed, then active, then
  completed). `exportRun` stays the running (or last) group's detail.
- `exportPauseAll` (= exportCancel; Export.PauseAll: every active group Paused, the running one after its current track),
  `exportResumeAll` (Export.RetryAll: failed groups back to the active list, Paused ones Pending; the destination's
  .roonjournal skips what is done), `exportCleanUp` (RemoveAllCompleted: the completed list empties).
- `artistLibrarySort {sort: "Popularity" | "ReleaseDate" | "Title", ascending?}` (DT-56): the artist page's "Albums in my
  library" Sort by and direction. Roon sorts on the Core (AlbumBrowserSpec Ordering / OrderingIsAscending,
  artistdetails.broo:4390-4434); loomd keeps the choice in its settings, reloads `artist.libraryGroups` in that order
  and sets prop `artistLibrarySort {sort, ascending}`. Default: Popularity descending; the others ascending. Frontends
  show `libraryGroups` in the order given (no client-side sort).
- Prop `playlistsError`: "MissingLibrary" when the Core's Playlists service has no root folder (PlaylistBrowser.ErrorLoading;
  Roon's playlist browser then says "An error has occurred.", componentlibrary.broo:35104), else "". FolderDeleted is
  the frontend's own check (the open folder id is no longer in `playlistFolders`). Folder track rows (`list:folderItems`)
  carry `composers` with keys like My Tracks' rows (LB-117: artist, composer and album links).
- `cores[]` (the Core chooser, win_choosebroker, SH-71): `{id, name, version, host, ipAddress, osVersion, lastSeenMs,
  status, statusText}`. `status` connecting | initializing | ready | connectionFailed | updateRequired, `statusText`
  "Connecting..." / "Initializing..." / "Ready" / "Connection failed" / "Update required". Roon's DistributedBroker
  connects to every Core it discovers (RemoteBrokerV2.Heartbeat); loomd opens a short Session to each Core other than
  its own when discovery finds it (again at most once a minute while discovery answers), takes the first handshake
  reply (ConnectResponse -> ready, InvalidVersionResponse -> updateRequired, closed -> connectionFailed) and closes
  it. Its own Core's status is the live session's. `lastSeenMs` is the last discovery reply (RemoteBrokerV2._last_seen;
  Roon: "Last seen <time ago>" under "Connection failed"). `osVersion` comes from the discovery reply when the Core
  sends one.
- `disconnectCore`: the Server card's "Disconnect": both links drop, the chosen Core is forgotten, discovery keeps `cores`
  filled and nothing connects until `chooseCore` / `connectManualCore`.
- `focusMore {column: "tags", tagProfile?, sharedTags?}`: the Tags picker's whose-tags drop-down; rows carry `profile`,
  `profileName`, `shared` (QueryInfo::GetTags has no profile argument). `sharedTags` without a `tagProfile` means one's own tags; neither, every tag.
- `smartPlaylistFocus` adds `page` (albums | tracks) and `view` (the criteria as the browser view: filter, favorites, focus,
  modes); `smartPlaylistEdit {oid}` loads it into that page (albumsView / browserView tracks), Roon's "Edit Focus".
- `playHome {kind: "mix", oid, from}`: PlayMix from_index (a mixItems row's `index`: play from here).
- `editSave` on one album or track takes `prefs` as the multi editor does (artwork, grouping, the album's tracks, import date).
- `editLoad {kind: "work", oids: [2..]}` / `editSave`: the multi composition editor (MultiWorkEdit, create_multi_work_edit):
  `Library::GetWorkEditInfo(IEnumerable<WorkBase>)`; fields `type`, `period`, `form` ({mixed, value}),
  `compositionStartDate` / `compositionEndDate` ("YYYY[-MM[-DD]]"), `composers {values, adds, removes}` (performer keys);
  saved as one WorkEdit per work, 50 to a `Library::Edit`.
