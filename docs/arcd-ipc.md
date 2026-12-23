# arcd IPC protocol v1

`arcd` is the Roon ARC client daemon. Loom's Linux frontends talk to it over a Unix socket with
newline-delimited JSON. The wire design is Loom IPC v1 (hello, snapshot, props, models, call, setProp,
fetchRows), so the same client code patterns apply.

## Transport

- Socket: `$ARC_DAEMON_SOCKET`, else `/tmp/codes.noa.Arcd-<uid>`; `arcd --socket <path>` overrides it. A name without
  a `/` lives in `/tmp`. Mode `0700`.
- Framing: one UTF-8 JSON object per line, `\n` terminated, both directions.

## Handshake

Client:

```json
{"v": 1, "cmd": "hello", "client": "my-frontend", "role": "ui", "subscribe": "full"}
```

Daemon:

```json
{"v": 1, "event": "hello", "version": "1.0.0", "protocol": 1, "apiLevel": 1, "backend": "arc", "features": ["arcAccount", "arcOffline", "arcStreaming", "arcMuse", "arcOutputs"]}
```

then, for `subscribe: "full"`, a `snapshot`. Any other `subscribe` value gets no events (one-shot clients such as
`arcd --callback`), but calls still answer.

## Server to client events (full subscribers)

| Event | Shape |
|---|---|
| `snapshot` | `{event, props: {...}, models: {<id>: <modelReset payload without "event">}, position: {sec, playing}}` |
| `props` | `{event, changes: {<prop>: <value>, ...}}`. Changes made in one loop iteration go out together. |
| `modelReset` | `{event, id, roles: [...], total, count, loading, rows: [...]}` for models of up to 200 rows |
| `modelMeta` | `{event, id, roles, total, count, loading, reset: true}` for bigger models; fetch rows with `fetchRows` |
| `modelRows` | `{event, id, start, rows: [...]}`, the answer to `fetchRows` |
| `result` | `{event, id, method, ok, result | error}`, the answer to a `call` that carried an `id` |
| `position` | `{event, sec, playing, seeked?}` about once a second while playing, and on pause, seek and stop |
| `pageFragment` | `{event, page, seq, type, id, value}` for every page part as it streams in (see Pages) |
| `pageDone` | `{event, page, seq, ok, cancelled?}` (`cancelled: true` when a newer request or signing out ended it) |
| `message` | `{event, text}`: something the user should see (a track that failed to play) |
| `error` | `{event, error}`: a malformed line or unknown `cmd` |

## Client to server commands

- `call`: `{"cmd": "call", "method": "<name>", "args": {...}, "id": <any>}`. With an `id` the daemon answers with a
  `result` event to that client only. Without one, it answers nothing.
- `{"cmd": "call", "method": "calls"}` (raw clients): `{calls: [...]}`, every `loomd` call `arcd` answers; the tests hold the
  map in docs/arc-ipc.md against it.
- `setProp`: `{"cmd": "setProp", "name": "profileId", "value": "<guid>"}`. A rejected value is answered with a `props`
  event carrying the current one.
- `fetchRows`: `{"cmd": "fetchRows", "id": "<model>", "start": 0, "count": 100}` (count up to 1000).
- `quit`: stops the daemon.

## Configuration

`$XDG_CONFIG_HOME/arc/arcd.conf` (INI). All keys are optional.

| Key | Meaning |
|---|---|
| `constants` | Path of an app constants JSON (`keyId`, `signKey`, `serverKeypairA`, `serverKeypairB`, `entitlementKey`, hex). `$ARC_CONSTANTS` overrides it. When set, it is the only source (no APK download). |
| `apkUrl` | Where the app constants come from when `constants` is not set (docs/arc-protocol.md 14): default `https://download.roonlabs.net/builds/RoonARC.apk`. `$ARC_APK_URL` overrides it. See the `constants` prop. |
| `audioSink` | `pipewire` (default), `null`, or `file:<path>[,speed=<x>]` (raw float32 interleaved PCM, plus `<path>.formats` lines `<frame offset> <rate> <channels>`; `speed` paces at that multiple of real time, 0 or absent = as fast as it decodes). `$ARC_AUDIO_SINK` overrides it. |
| `openBrowser` | `true` (default): `login` runs `xdg-open` on the SSO URL. `false`: only the `loginUrl` prop. |
| `mpris` | `true` (default). `$ARC_NO_MPRIS=1` turns it off. |
| `corePin` | SHA-256 (hex) of the Core's leaf certificate. Default: the bundled RoonBroker certificate. |
| `dataDir` | Where downloads live (default `$XDG_DATA_HOME/arc`). |
| `downloadStorageBufferMiB` | Free space downloads leave on the disk (ARC's `out_of_storage_threshold`, default 5120). |
| `cloudPin` | Tests only: pin the cloud and CDN hosts to this certificate instead of CA checks. |
| `loopbackOnly` | Tests only: refuse every connection to a non-loopback address. `$ARC_LOOPBACK_ONLY=1` too. |
| `[bases] sso, account, accounts, auth, roonservice, opra` | Base URL overrides (tests point them at the mock). `opra` is the headphone EQ database (default `https://opra.roonlabs.net`). |

### DSD and claims on PipeWire

- A bit-perfect PipeWire output gets DSD as it is when its sink lists a DSD format that goes high enough (`EnumFormat`), unless
  `dsd_playback_strategy` was set to `convert_to_pcm`. No guess is needed there, unlike DoP.
- `bitPerfect` is only claimed on a sound card's sink (`device.api` `alsa`) that runs at the track's rate, with no software
  volume on the sink or the stream, for up to 24 bits: the graph is 32-bit float. Otherwise `why` has the reason.
- Before another format the stream waits until the device has played the old one.

### ALSA devices

An `alsa:` output has the device to itself (`exclusive` is always true) and runs it at the track's rate. Its `bitPerfect` is on
unless switched off: samples then go out as the file's integers in the narrowest format that holds them all; off, MUSE and
volume leveling work on it as elsewhere. What the device can't take is converted, and the signal path says so: a rate or channel
count it lacks goes through MUSE's resampler and mixdown, a depth it lacks is dithered. A mono track plays on both front
channels. An interface that only opens with all its channels gets silence on the ones the track doesn't have. When conversion
can't help either (one channel), playback pauses with a `message`.

- Before the device is opened, `org.freedesktop.ReserveDevice1.Audio<n>` is asked for on the session bus, priority 0.
  WirePlumber hands it over; a holder that refuses keeps it, playback pauses and a `message` names who has it. While it
  plays, requests are answered with no. Device and name are given back on stop, and 5 s after a pause; what the device had
  not played yet by then is kept and played first.
- Another format: the old one is heard to its end, then the device is opened anew. Same format: gapless.
- DSD: with `dsd_playback_strategy` `dop` its bits go out over PCM (DoP) when the device has the rate (176.4 kHz for DSD64).
  `arcd` can't know whether a DAC understands DoP; one that doesn't plays noise, so it is off until chosen. DST-compressed
  DSD is always converted.
- Unplugged: pauses, as every picked output.
- The handover from WirePlumber follows its `monitors/alsa.lua` (it holds the name with priority -20, lets go when asked and
  takes the card back once the name is free). It is tested against stand-ins on a private bus, not in a live session.
- Tests: `$ARC_ALSA_DEVICES` (`<pcm>[@<number to reserve>]=<name>;...`) replaces the machine's cards; `tests/arc/unit/fake_dac.c` is a card. They
  prove what is handed to ALSA, not what a real DAC does with it.

State: `$XDG_STATE_HOME/arc/` (0700) holds `state.json` (tokens, keys, ids, settings, pending mutations) and
`sync-<coreId>.json`, all 0600. The sync file carries `stateVersion`; one written by an older build (another number,
or none) is dropped at start so the next `/sync` is a full one (ARC's `initialSyncVersion`). It is now 3: a `/sync`
reply's token goes into the state only together with the changes it belongs to (one atomic write; if the write fails,
memory keeps the old token so the next `/sync` asks for them again), and states written before that are dropped once. Cache: `$XDG_CACHE_HOME/arc/images/`. Downloads: `$XDG_DATA_HOME/arc/downloads/<coreId>-<userId>/`
(docs/arc-protocol.md 22). The system bus is read (NetworkManager, UPower), never written to. Log level: `$LOOM_LOG_LEVEL`
(`debug|info|warning|error`).

## Props

| Prop | Value |
|---|---|
| `daemon` | `{version, socket, stateDir, cacheDir, mpris}` |
| `session` | `{state, userId, email, arcZone, canLogin, opensBrowser, entitlementEnd?, error?, constantsError?}`. `state`: `loggedOut`, `awaitingBrowser` (SSO URL out, waiting for the callback), `loggingIn`, `loggedIn`. `canLogin`: the app constants are known, or their APK candidates are (identified at sign-in). `opensBrowser`: `login` runs `xdg-open` itself (`openBrowser=true`), so a frontend must not open the URL again. |
| `constants` | Where the app constants stand: `{state, source, received, total, url, error?}`. `state`: `none`, `downloading` (`received` of `total` bytes of `libapp.so`), `candidates` (read from the APK, identified by use at the next sign-in), `resolving` (identifying: arcv2 tries), `ready`, `cancelled`, `error`. `source`: `apk`, `file` (imported), `config` (`constants=`). Values are never published or logged. |
| `loginUrl` | The SSO URL while a login waits for its callback, else `""`. |
| `cores` | `[{coreId, name, displayVersion, platform, accessStatus, accountStatus, machineStatus, loadStatus, updateStatus, localEndpoints, publicEndpoints}]` from discovery. |
| `coreId` | The selected Core (`""` before one is picked). |
| `connection` | `{state, endpoint, keypairValidTo, error?}`. `state`: `idle`, `connecting`, `connected`, `unreachable` (retries with backoff, and again on any network change), `error`. |
| `profiles` | `[{profileId, name, imageUrl}]` (`GET /profiles`). |
| `profileId` | The profile every request uses. Change it with `setProp`. |
| `page:<kind>` | The last page of that kind, see Pages. |
| `browser:<kind>` | `{sort, descending, sortKeys: [...], count, index: [{offset, text}], extra: {...}}` for a library browser. |
| `sync` | `{state: idle|syncing|error, token?, at?, error?}` |
| `markers` | `[{objectType, objectId, profileId, marker}]` from `/sync` (`library`, `favorite`, `banned`, ...). |
| `profileSettings` | The `/sync` `profileSettings` list, as the Core sends it. |
| `player` | `{state, index, count, shuffle, repeat, quality, qualityAuto, wifiQuality, cellularQuality, replayGain, volumeLeveling, sink, canNext, canPrevious}`. `quality` is what the next track asks for (auto: Original Format, Balanced on a metered network); `replayGain` is MUSE's Volume leveling of the current preset (`off`, `auto`, `track`, `album`); `volumeLeveling` is Settings' Volume leveling, ARC's device preference (`TransportPreferences.volumeLevelType`), persisted, `auto` until changed. `state`: `stopped`, `buffering`, `playing`, `paused`. `index` is the position in play order (the `queue` model's order). `repeat`: `off`, `all`, `one`. `quality`: `original`, `cd`, `lossyHigh`, `lossy`. The queue is kept across restarts as ARC keeps it (`RoonQueue.toJSON`): its tracks, play order (shuffled or not), current track, position and context, for the Core it was made on; arcd starts `stopped` on it, asks the Core nothing, and `resume` plays on from that position. Shuffle and repeat are kept too. |
| `nowPlaying` | `{trackId, title, artist, album, albumId, imageUri, lengthSeconds, artPath, info, signalPath, loudness, pipeline, quality, downloaded, hls, gain, hasLyrics, hasLRC, credits, artists, composition, fromRadio}` or `{}`. `pipeline` is the whole signal path, one row per stage `{type, title, detail, quality}` (the Core's source, the stream or "Downloaded", MUSE's steps, the output; docs/arc-protocol.md 19.7); `loudness` the gains and peaks the Core sent (`trackGainDb`, `trackPeakDb`, `albumGainDb`, `albumPeakDb`, each only when known); `quality` the pill `{tier, label}` (the worst stage); `gain` the volume leveling gain in dB (0 when off); `downloaded`: it plays from a download. `credits` is the TrackLite's list, `artists` the main performers `[{artistId, name}]`; a track queued as a bare id gets its TrackLite from the Core (`POST /tracks`) once, so a frontend needs no extra fetch. `info` comes from the decoder: `{duration, rate, channels, codec, container, bits?, hls, mediaFormat?}`. `signalPath` is the Core's `sourceSignalPath`. `artPath` is a cached file once fetched. A queue restored at start and not played yet shows its current track here with `position` (seconds) and no `info`. |
| `continueListening` | The session from the last `continueListening` call (Core shape, images expanded, `image`: its cover as a key for `artBase`, the album's when the session names none), or null (also after `dismissContinueListening`). |
| `radio` | Roon Radio: `{autoRadio, limitToLibrary, filterExplicitContent, state, auto, sessionId, seed, description, buffered, next, error}`. `autoRadio` is the queue's "Roon Radio" switch (on by default, like ARC). `state`: `off`, `starting`, `active`. `auto`: the session started because the queue ran out. `seed`: `{type, objectId}` (`radioSeed` of Continue Listening). `buffered`: tracks the session sent that are not in the queue yet; `next` the one that plays next (`{trackId, title, artist, album, imageUri, lengthSeconds}`). Persisted: the three settings. |
| `environment` | `{metered, connectivity, network, onBattery, batteryPercent, charging}` from NetworkManager and UPower on the system bus (null = unknown). `network`: `wifi`, `cellular` (metered), `none`, `unknown`. |
| `offline` | `{forced, active, reason}`: Offline mode (the switch, persisted) and whether arcd is offline now (`reason` `forced` or `unreachable`). Offline nothing goes to the Core or the cloud. |
| `downloads` | `{state, paused, wifiOnly, quality, storage {totalBytes, freeBytes, roonBytes, usedBytes, bufferBytes}, active {objectType, objectId, trackId, received, expected} or null, counts {completed, queued, failed}, smart {enabled, maxTotalContentSize, minBytes, maxBytes, usedBytes, availableBytes, enoughSpace, requiredFreeBytes, state, blocked, lastResult, lastUpdate, bytesPerSecond}}`. `state`: `operational`, `active`, `paused`, `outOfStorage`, `noConnectivity`, `noWifiConnectivity` (ARC's manager states). |
| `muse` | `{output {id, name, icon}, presetId, preset, settings, presets [{dspPresetId, name, icon, order, isVirtual, createdForDeviceId, equalizerPreset}], eqPresets [{equalizerPresetId, name, equalizerSettings}], device {max_pcm_sample_rate, max_dsd_sample_rate, mqa, dsd_playback_strategy}, cloud {state, pending, error, at}}`. `settings` is the current preset's DSP settings with every value filled (docs/arc-protocol.md 19.1). |
| `outputs` | `{selected, id, available, volume {type, value, muted}, device {rate, format, bits, channels, softVolume} or null, rows [{id, name, icon, kind, isDefault, available, bitPerfect, exclusive}]}`: PipeWire's sinks and the sound cards' ALSA devices, as they come and go, also while nothing plays. `selected`: `default` (follow the system's output) or a row's id (`pipewire:<node.name>`, `alsa:hw:CARD=<card id>,DEV=<n>`); `id`: the device that means now. `available: false`: the picked output is unplugged; it stays in `rows`, playback pauses with a `message` and never moves to another output by itself. `volume`: the stream's, 0 to 100 on the cubic scale desktop mixers use, kept per output; a change made in a mixer comes back here. `type`: `stream`; `hardware` for an ALSA device whose card has a volume control (0 to 100 as `alsamixer` shows it); or `none` when it is fixed (a bit-perfect PipeWire output, a card without a control, the test sinks). `device`: how the device really runs while a stream is open, from what it reports; `softVolume` is a volume below 100 % the sink applies to the samples. `bitPerfect`: the output's switch (`setOutputOptions`), off by default; on PipeWire that is an `exclusive` stream: it asks for the sink alone (`node.exclusive`), makes the graph run at the track's rate (`node.force-rate`), stays at 100 % and skips MUSE and volume leveling. The requests end with the stream, on stop or 5 s after a pause. If another app is on the sink, playback pauses and a `message` names it. The graph is 32-bit float, so up to 24 bits arrive exactly. ALSA devices: see "ALSA devices". The last element of `nowPlaying.pipeline` then has `bitPerfect`, and `why` when it is false. |
| `browseSettings` | ARC's BROWSING preferences: the eight keys every Core request carries as `browseSettings` (docs/arc-protocol.md 5.1, 13.4), `uiLanguage` included (Settings' app language: also sent with `/sync`), plus `folderBrowserDisplaysCoverArt` (frontends only) and the choices `availableLanguages`, `availableContentSources`, `availableUiLanguages`. Persisted in `state.json`. |

## Models

All rows are JSON objects. Each model has an `id` role used to match rows between updates.

| Model | Rows |
|---|---|
| `queue` | Play order. `{id (queue entry uid), index, trackId, title, artist, album, imageUri, lengthSeconds, current}` |
| `playlists` | `/sync` playlists, Core shape plus `id` = `playlistId` (`name`, `type`, `imageUris`, `itemCount`, `parentId`, `canEdit`, ...). |
| `playlistFolders` | `/sync` playlist folders, Core shape plus `id` = `playlistFolderId` (`name`, `folderType` (`tidal` for the TIDAL folder, `custom`), `parentId`, `childrenIds`, `canEdit`, ...). |
| `tags` | `/sync` tags plus `id` = `tagId`. |
| `recents` | Recent Activity "Played": the `/sync` recents of the current profile with type `play` or `radio` (album, track, playlist, artist or composition), newest first, plus `id` = `recentId`, each entry once (ARC's `Recent.dedupeKeys`: a play of an album that names its track stands for both, so a later recent of that album or that track is left out), 50 at most (docs/arc-ux.md 37). Nothing else ever lands here. |
| `recentlyAdded` | Recent Activity "Added": the Core's `add_to_library` recents (its newest imported albums, `album: {albumId}`), newest first. |
| `searchRecents` | Search's RECENT list: recents of type `search` (`text`, or the tapped object as `album`/`artist`/`track`/... `{<kind>Id}`) as ARC's `RecentManager._getRecents(["search"], 10)` walks them (docs/arc-ux.md 35, 38, 42): newest first, tag recents left out, the same search (same text, or same object) once, a recent whose object the Core cannot read skipped, at most 10. Each row also carries what it shows: `objectType` (`text`, `album`, `artist`, `track`, `composition`, `playlist`, `genre`), `objectId`, `title`, `subtitle` (an album's artist, else "") and `imageUri` (artist photo, album cover, a track's album cover; "" for a text). arcd reads the objects with `/metadata`; until one arrives its row has `title` "" (frontends wait for it). The Search tab shows the first 3 above Services, the focused empty field all of them, each with an x, no MORE. A search not yet taken by the Core shows at once with `recentId` `pending:<timestamp>` and `pending: true`. |
| `listenLater` | The current profile's Listen Later items `{id, objectType, objectId, profileId, timestamp, status}` (`status`: `listenLater` or `played`), newest first; `id` is ARC's key `<objectType> :: <objectId> :: <profileId>`. Adds and removes not yet synced show at once. |
| `downloads` | One row per downloaded or queued album / playlist: `{id ("<objectType>:<objectId>"), objectType, objectId, format (ARC's "OPUS 48 kHz, 256kbps" / "FLAC 44.1 kHz 16bit" of the first downloaded track, else ""), mode (manual, smart), status, quality, requestedAt, completedAt, sizeBytes, tracksTotal, tracksDone, progress, title, subtitle, imageUri, image (the cover as a key for `artBase`), error}`, completed first (newest download first), then the queue in order. `status`: `completed`, `queued`, `inProgress`, `paused`, `waitingToConvert`, `failed`. |
| `browser:<kind>` | `{id, title, subtitle}` in the chosen sort. `title`/`subtitle` come from the Core's text filter keys (`subtitle` is the artist without its native-script alternative). Fetch full objects for visible rows with `fetchObjects`. |

## Images

Every `api:...` string in what arcd publishes (pages, objects, sync rows, now playing) is expanded to a full Core URL
with the size token left in place: `https://<endpoint>/mobile/1/api/image/<key>.__ROON_IMAGE_SIZE__.jpg` (or
`__ROON_IMAGE_SIZE_ASPECT__`). The Core's certificate is pinned, so frontends should not fetch these themselves:

- `call image {uri, scale}` -> `{path}`. `uri` is such a URL (or `api:...`); `scale` replaces the token
  (`300sq` by default; grammar `original`, `<n>`, `<n>w|h|sq`, `<a>by<b>_<n>[w|h|sq]` for the aspect token). The file
  lives under `$XDG_CACHE_HOME/arc/images/` and is reused on the next call.

## Pages

`call openPage {page, ...fields}` streams `POST /pages/<page>` with `profileId` and `browseSettings` added; every other
argument goes into the request body as is. Pages: `home` (adds `localTime` and `whatYouveBeenListeningToPeriod: "week"`
unless given), `album {albumId}`, `artist {artistId}`, `composition {compositionId}`, `playlist {playlistId}`,
`mix {mixId}`, `genre {genre}`, `station {stationId}`, `show {albumId}`, `search {q}`, `instantsearch {q}` (adds
`cancelKey`), `searchlanding`, `liveradio`, `genrebrowser`, `stationbrowser`, `folderbrowser`, `folderdetails
{contentLocation: {locationId, relativePath}}`, `tidallanding` (`/pages/landing-page/tidal`, adds `localTime`), `tidalgenre
{genrePath, genreName}`, `tidalmood {moodPath, moodName}` (docs/arc-protocol.md 13.9) (`relativePath` `""` = the location's root; its tracks come as
`page.folderdetails.tracks.sorted.<key>` for the Core's eleven keys, docs/arc-protocol.md 13.3). A new request of a
kind cancels the one still streaming: that call is answered with the error `"cancelled"`, gets a `pageDone` with
`ok: false, cancelled: true`, and its `page:<kind>` value ends with `loading: false, cancelled: true` (a newer request
then takes the prop over). Signing out cancels every page the same way.

- While it streams: a `pageFragment` event per part, in arrival order. `type` is the Core's
  `X-Roonlabs-Fragment-Type`, `id` its fragment id (or null), `value` the opened JSON (null for empty parts such as
  `Empty` and `page.not_found`).
- `artist` and `album`: the objects the page names but does not carry (an artist's `library_albums`, recommended albums,
  `new_releases_for_fans_of`, `member_of`, `similar_artists`, `top_performers`, `top_conductors_of`,
  `similar_composers`; an album's `similar_artists` and `credits.creditedOn`) are read with `/metadata` once the stream
  ended and join `objects` (each also as a `pageFragment` `object.<kind>`, and in the page cache) before the page is
  `complete` (docs/arc-ux.md 41, 43). A newer request of the kind meanwhile ends this one as cancelled without touching
  the prop.
- At the start and the end: prop `page:<page>` =
  `{seq, request, loading, complete, error?, notFound?, fragments: {<type>: value}, fragmentIds: {<type>: id},
  objects: {<objectId>: object}, order: [<type>...]}`. `object.*` parts go into `objects` (de-duplicated by id);
  everything else into `fragments`. Fragment payloads are the Core's (docs/arc-protocol.md 5.6): data fragments refer
  to objects by id.
- The `result` is `{seq, fragments, objects}` (counts) once the closing boundary arrived.

`call openBrowser {kind, sort?, descending?, focus?}`: `kind` is `albums`, `artists`, `tracks`, `composers` or
`compositions` (`POST /pages/<x>browser`, `version: 3`). Opening the same browser again cancels the first request
(answered `"cancelled"`). Default sorts (ARC's `*BrowserPreferences`): albums `album_artist`, artists and composers
`name`, tracks `album_artist`, compositions `composer_name`. The sort, its direction and "Classical only" are kept per
browser in `state.json` (ARC's browser preferences); `sort`/`descending` given to `openBrowser` are kept too. `focus` is merged into the default `focusCriteria` (all
`*Mode` 0, every list empty). Every sort list the Core sends is kept, so `call setBrowserSort {kind, sort?, descending?, classicalOnly?}`
switches without a new request. Albums also offer `random` (ARC's Random: every album in a seeded shuffle; choosing it
again, "New random sort", reshuffles; the order stays until then). `classicalOnly` (composers, compositions; on by
default like ARC's `requireIsClassical`) keeps only the ids of `page.<x>browser.items.is_classical`. The prop
`browser:<kind>` adds `classicalOnly` (composers, compositions) and `downloadable` (albums: how many the Core marks
download-supported, for "Download N albums"). Sort keys: albums `date_added, most_played, most_played_ascending, date, album_artist,
album_title`; tracks `album_artist, album_title, track_title, most_played`; artists and composers `name, most_played,
most_played_ascending, album_count[_ascending]` / `composition_count[_ascending]`; compositions `composer_name, date,
composition_title`. The playlists browser is the `playlists` model.

Other library calls:

| Call | Args | Result |
|---|---|---|
| `fetchObjects` | `{ids: [...]}` | `{objects: {<id>: object or null}}` (`POST /metadata`) |
| `fetchTracks` | `{ids: [...]}` | `{tracks: [TrackLite]}` in request order (`POST /tracks`) |
| `lyrics` | `{trackId, lrc?: bool}` | `{text, author, publisher}` / `{lrcText, ...}`, or null when there are none |
| `setBrowseSettings` | any of `orderAlbumsByDate` (`originalReleaseDate`\|`releaseDate`), `orderArtistsByLastFirstName`, `orderComposersByLastFirstName`, `orderVariousArtistsAlbumsByAlbumTitle`, `includeHiddenItems`, `folderBrowserDisplaysCoverArt` (bools), `localizationLanguages` (non-empty, from `availableLanguages`, in priority order), `localizationContentSources` (from `availableContentSources`) | the new `browseSettings`. Unknown keys or values are refused. Every later request carries them; frontends open their browsers again. |
| `setListenLater` | `{objectType: album\|track\|artist, objectId, on}` | `{}`: queues `addListenLaterItem` / `removeListenLaterItem` and syncs at once |
| `addSearchRecent` | `{text}` (a submitted search) or `{objectType, objectId}` (a tapped instant result) | `{}`: the `recent` mutation with `type: "search"` |
| `deleteRecent` | `{recentId}` | `{}`: the `deleteRecent` mutation (a `pending:` id is dropped before it reaches the Core) |

Every page that loaded online is kept in `$XDG_CACHE_HOME/arc/pages/` (one file per kind, Core, profile, browse
settings and request). Offline (prop `offline.active`): `openPage` answers from a download's stored page (albums,
playlists), else from that cache (the page prop then carries `cached: true` and `unavailable: [trackId...]`, the tracks
that only stream: ARC's "Unavailable" rows), or fails with `offline` (a page still waiting for the Core when the session goes offline fails the same way); `openBrowser
{kind: "albums"}` lists the downloaded albums by title (`extra.offline: true`); `fetchObjects` answers from what is known.

| Call | Args | Result |
|---|---|---|
| `focus` | `{browser: albumbrowser\|trackbrowser\|artistbrowser\|composerbrowser\|compositionbrowser, focusCriteria?, list?, textFilter?, category?}` | The Core's QueryInfo (`totalCount` and histograms) for the criteria, or with `list` (`artists`, `labels`, `countries`, ...) the bare histogram list for `textFilter`. Values in the criteria's lists are the histograms' own items ([protocol 5.1](arc-protocol.md)). |
| `contentLocation` | `{objectType: track\|album, objectId}` | `{locationId, relativePath}`, or null (not a library file): Go to folder. |
| `listenLaterBulk` | `{action: markAllUnplayed\|clearAll}` | `{count}`: the mutations for every played item / every item. |
| `addToPlaylist` | `{trackIds, playlistId? \| newName?, addDuplicates?, skipDuplicates?}` | `createPlaylist` (`"40:1:<uuid>"`) or `editPlaylist` with the old items (from `/sync`, else the playlist's page) and the new ones (docs/arc-protocol.md 13.6). Tracks already in it: `{duplicates, total, name}` first, unless a flag says what to do. Result `{playlistId, name, added}`. |
| `addToTag` | `{objectType, objectId, tagId? \| newName?}` | `createTag` (`"53:1:<uuid>"`) or `editTag` with the old and new items. Result `{tagId, name}`. |
| `createTag` | `{name, items?: [{objectType, objectId}]}` | `createTag`. Result `{tagId, name}`. |
| `editTag` | `{tagId, name?, add?: [{objectType, objectId}], remove?: [...]}` | Rename a tag, add to it or take from it: one `editTag`. It starts from what the edits still waiting leave behind, since the Core takes the new items as the tag's whole contents. |
| `deleteTag` | `{tagId}` | |
| `editPlaylistFolder` | `{playlistFolderId, name?, parentId?}` | Rename or move a playlist folder (`parentId: ""`: the top level). |
| `movePlaylistItem` | `{playlistId, playlistItemId, onItemId}` | The entry takes the other one's place: `editPlaylist` with both orders. |
| `addMutations` | `{mutations: [{mutationType, ...}]}` | Many `/sync` mutations as one save and one sync. |
| `shareLink` | `{objectId}` (album or track) | `{url}` (`POST /link/<id>`). |
| `browse` | `{list: composition/recordings \| composition/albums \| artist/albums \| artist/compositions \| artist/recordings \| artist/shows, compositionId \| artistId, ordering?, ascending?, requireIsComplete?, discographyVersion?, objects?}` | `POST /browse/<list>` (docs/arc-protocol.md 13.8): the Core's `{filterInfo?, groups:[{type, items}]}` plus `objects` (the listed tracks, albums or compositions from `/metadata`; `objects: false` leaves them out). Orderings (the Core throws on others, so arcd refuses them): recordings `popularity, date, releaseDate, originalReleaseDate, albumTitle, title`; albums `popularity, releaseDate, originalReleaseDate, title`; compositions `popularity, compositionDate, title, catalogNumber`. `artist/shows` (nugs) has no orders; its groups are `{year, items}`. `requireIsComplete` ("Only complete performances") on recordings only. Offline: `offline`. |
| `tidalList` | `{service: tidal (default) \| qobuz \| kkbox, list: playlists \| albums \| tracks \| mixes \| artists, category \| genrePath, filterGenreIds?}` (with `genrePath`: a TIDAL genre's list, `/tidal/genre/<list>/<path>`; `filterGenreIds`: Qobuz) | A streaming section's MORE: `POST /<service>/<list>/<category>` (categories in `Library.cpp`; others refused), the Core's answer plus `objects`. The Core always sends the first hundred: it reads neither `offset` nor `count`. |
| `nugsList` | `{venue}`, `{song}` or `{year}` | `{shows: [{albumId}]}` (`GET /shows/venue/<id>`, `/shows/song/<title>`) or `{artists}` (`/shows/artists/by_year/<year>`), plus `objects`. |
| `createPlaylist` | `{name, trackIds?, parentId?}` | New playlist... / Save as a playlist...: `createPlaylist` (`"40:1:<uuid>"`). Result `{playlistId, name}`. |
| `createPlaylistFolder` | `{name, parentId?}` | New folder...: `createPlaylistFolder` (`"10:1:<uuid>"`, ARC's). |
| `renamePlaylist` | `{playlistId, name}` | `editPlaylist` with `name: {oldName, newName}` (the other parts null). |
| `movePlaylist` | `{playlistId, parentId?}` | Move playlist...: `editPlaylist` with `parentId: {oldParentId, newParentId}` (no `parentId`: the top level). |
| `copyPlaylist` | `{playlistId, name?}` | Copy playlist: a new playlist "<name> Copy" (ARC's) with the same tracks in the same folder. |
| `deletePlaylist`, `deletePlaylistFolder` | `{playlistId}` / `{playlistFolderId}` | |
| `removeFromPlaylist` | `{playlistId, playlistItemIds \| trackId}` | Remove from playlist: `editPlaylist` with the old items and the items without those entries (or every entry of `trackId`). Result `{removed}`. |

## Downloads and Smart Downloads

| Call | Args | Result |
|---|---|---|
| `download` | `{objectType: album\|playlist, objectId, force?}` | `{queued: true}`; or on a metered network with Wi-Fi only on `{queued: false, needsConfirmation: "cellular", estimatedBytes}` (ask, then again with `force`). Also "Keep in downloads" for a smart item (it becomes manual) and a retry for a failed one. |
| `removeDownload` | `{objectType, objectId}` | Deletes its files (shared tracks stay) and page; `downloadRemoved` (`manual`). |
| `removeAllDownloads`, `removeQueuedDownloads`, `removeFailedDownloads`, `retryFailedDownloads` | | |
| `setDownloadsPaused` | `{on}` | |
| `setDownloadSettings` | `{wifiOnly?, quality?}` | A new quality fetches every download again. |
| `downloadStatus` | `{trackIds}` | `{<trackId>: status}` for the tracks the store knows. |
| `playDownload` | `{objectType, objectId}` | `{tracks}`: the item's downloaded TrackLites (works offline; `play` them). |
| `setSmartDownloads` | `{enabled?, maxTotalContentSize?}` | Enabling needs free space of the buffer plus 5 GB (the error says how much); off removes every smart item. |
| `smartDownloadsEstimate` | | The Core's bytes per second per quality (`/download/library/estimatedsize`), also in `downloads.smart.bytesPerSecond`. |
| `smartDownloadsUpdate` | | Ask the Core now (otherwise after `/sync`, at most every 15 min). |

## Offline mode

| Call | Args | Notes |
|---|---|---|
| `setOfflineMode` | `{on}` | Settings, PROFILE, Offline mode. |

## MUSE

| Call | Args | Notes |
|---|---|---|
| `setDspSettings` | `{settings: <partial dspSettings>}` | Merged into the current preset (objects key by key, `bands` whole); enum values checked, numbers clamped to ARC's bounds. Applies at once. Result: the new settings. |
| `selectDspPreset` | `{dspPresetId}` | Remembered for the profile and the output. |
| `newDspPreset` | `{name?, icon?, copyCurrent?}` | `{dspPresetId}`; selected. |
| `updateDspPreset` | `{dspPresetId, name?, icon?}` | Icons: `headphones, earbuds, speaker, smartSpeaker, car1, car2, usbDAC, genericBluetooth, usbDrive, phone, tablet, chromecast, airplay, hdmi, custom`. |
| `deleteDspPreset` | `{dspPresetId}` | |
| `reorderDspPresets` | `{ids}` | The new order of the profile's presets. |
| `saveEqPreset` | `{name}` | The current parametric EQ as an EQ preset, linked to the preset. |
| `applyEqPreset`, `deleteEqPreset` | `{equalizerPresetId}` | |
| `setDeviceSettings` | `{max_pcm_sample_rate?, dsd_playback_strategy?}` | For the current output. `dop` works on ALSA devices; everything else, and every other output, gets PCM. |
| `opra` | `{op: vendors\|search\|products\|eqs\|check, q?, vendorId?, productId?}` | `{vendors, products, eqs}` (logo and picture URLs for `image`); `check` = `{updated}` (the database has a newer version of the chosen EQ). Fails offline ("Go online to browse the Roon Open Headphone Database"). |
| `selectHeadphoneEq` | `{eqId}` | Headphone EQ on with that EQ (its vendor, product and bands stored in the preset). |
| `clearHeadphoneEq` | | |
| `museSync` | | `POST /2/arc/sync` now (otherwise 5 s after the last change). |

Every preset change is queued (persisted) and sent with `POST /2/arc/sync` 5 s after the last one, one mutation per preset;
the reply's presets replace the local ones (docs/arc-protocol.md 19.6).

## Session calls

| Call | Args | Notes |
|---|---|---|
| `login` | | Starts an SSO login: result `{url, opensBrowser}`, prop `loginUrl`, and `xdg-open` unless `openBrowser=false` (`opensBrowser` says which). The browser ends at `roonarc://login?code=...`, which the desktop entry hands back with `arcd --callback <url>`. |
| `loginCallback` | `{url}` | What `arcd --callback` sends. Token exchange, account login, ARC grant, then discovery. |
| `logout` | | Best-effort `accounts/3/logout`, then forgets tokens, keys and the Core. Keeps `mobileId` and the ARC zone id. |
| `discover` | | Discovery again. With one Core (or the remembered one) it is selected by itself. |
| `selectCore` | `{coreId}` | Fetches (or reuses) the keypair and races `/hello` over every endpoint. |
| `disconnectCore` | | ARC's "Disconnect from <Core>": the Core is let go (`coreId` "", profiles cleared, connection `idle`); the sign-in and the `cores` list stay. |
| `reconnect` | | Races the endpoints again. |
| `sync` | | `POST /sync` now (with the pending mutations). |
| `fetchConstants` | | Download the APK's constant candidates again (stops after the end record when its ETag is the cached one). Refused with `constants=`. |
| `cancelConstants` | | Stop a download; result `{cancelled: bool}`. |
| `importConstants` | `{path}` | The fallback when the download fails: a constants JSON the user has; kept in `state.json`. |
| `jumpToRow` | `{id}` | Plays from the queue row with that id. |
| `removeQueueRows` | `{ids}` | Removes rows by id; the playing one stays. |
| `moveQueueRows` | `{ids, relativeTo, where: before\|after}` | Moves rows before or after another; `relativeTo: ""` = to the end. The playing row stays. |
| `endRadio` | | Ends the running Roon Radio session (the switch stays as it is). |
| `radioFeedback` | `{op: thumbsup\|thumbsdown\|feedback\|pickanother, trackIds, value?, feedbackType?}` | The Core's `/radio/session/<id>/<op>`; `pickanother` also drops the picks from what comes next. |
| `radioTake` | `{trackId}` | Puts one of `radio.upcoming` in the queue now (`notifypicked`). |
| `addMutation` | a mutation object | Queues any `/sync` mutation (`mutationType` required, `timestamp` added). |

App constants: without `constants=`, arcd reads them from Roon's public ARC APK at its first start (Range requests
for the ZIP end record, the central directory and `lib/<abi>/libapp.so`, inflated and CRC-checked as it streams, then
scanned for standalone lowercase hex runs of 32 and 64 chars) and identifies them by use at the first sign-in: the
arcv2 grant answers 403 to a wrong (signKey, keyId) pair, the entitlement opens only with the entitlementKey, and the
keypair fields open with the last two (docs/arc-protocol.md 14). Candidates (with the APK `ETag` and the libapp CRC)
and the identified constants live in `state.json` (0600) and are reused on restart. When constants that worked get
arcv2 403, the candidates are tried again (the stored constants stay until another pair is accepted); when none is
accepted, the candidates are marked refused and only the APK's end record is read again: a new `ETag` (a new ARC
release) is downloaded, the same one leaves `constants.state` at `error` until `fetchConstants`. Never on a timer.

Automatic: the grant is renewed before `refreshTime` or the entitlement end; the keypair before `receiveKey.validTo`
and when the Core answers 500 (unknown keypair); the endpoint race reruns when a call fails at the transport level and
on network address changes. `/sync` runs when the Core becomes ready, two seconds after a mutation is queued, and on
`sync`. Mutations stay queued (in `state.json`) until a `/sync` that carried them succeeded.

## Player calls

| Call | Args |
|---|---|
| `play` | `{tracks: [TrackLite or {trackId}] or trackIds: [...], index?, start? (s), context? {type: "album" \| "playlist" \| "artist" \| "composition" \| "mix" \| "track", id}}`. Replaces the queue. Known objects fill in missing metadata. A context of type album, playlist, artist or composition goes to Recent Activity as ARC sends it (a `recent` mutation of type `play` on that object, synced 2 s later); a radio session sends type `radio` on its seed; a track, a mix or no context record nothing (docs/arc-ux.md 37). |
| `playAlbum` / `playPlaylist` / `playMix` | `{albumId}` / `{playlistId}` / `{mixId}`, `index?`, `shuffle?` (a random first track, shuffle on) (`POST /albums/{id}/tracks` ...) |
| `playList` | `{kind: albums \| tracks \| downloads, shuffle?}`: a list header's Play now / Shuffle. Tracks: the open browser's rows in order. Albums: the open browser's albums (shuffled order with `shuffle`), the first plays at once and the rest follow album by album until something else replaces the queue. Downloads: every downloaded item's tracks. |
| `queueContainer` | `{type: album \| playlist \| mix, id, mode: next \| end}`: Add next / Add to queue of a whole one (its tracks from the Core, or offline from its download). |
| `fetchContainerTracks` | `{type, id}` -> `{tracks}` (Add to playlist... of a whole playlist or mix). |
| `queueTracks` | `{tracks or trackIds, mode: "next" \| "end"}` |
| `pause`, `resume`, `playpause`, `stop`, `next`, `previous` | `previous` restarts the track after 3 s. |
| `seek` | `{sec}` |
| `jump` | `{index}` (play order) |
| `removeFromQueue` | `{index}` (not the playing entry) |
| `clearUpcoming` | none: removes every entry after the playing one, in one step (ARC's "Clear upcoming") |
| `clearQueue` | |
| `setShuffle` | `{on}`: the playing entry stays, the rest is shuffled. |
| `setRepeat` | `{mode: off \| all \| one}` |
| `setQuality` | `{quality: original \| cd \| lossyHigh \| lossy}`: one quality for every network (auto off), from the next track on |
| `setStreamingQuality` | `{auto?, wifi?, cellular?}`: Settings, PLAYBACK ("Automatically pick best quality", WiFi, Cellular) |
| `setOutput` | `{id}`: `default` or an id of `outputs.rows` that is connected; kept across restarts. What plays goes on there. |
| `setOutputOptions` | `{id? (the output in use), bitPerfect}`: applies at once, from where the track is. |
| `setVolume` | `{value? (0 to 100), step? (added to it), muted?}`: the picked output's; a new volume unmutes. |
| `setReplayGain` | `{mode: off \| auto \| track \| album}`: Settings' Volume leveling (`player.volumeLeveling`, persisted); also sets MUSE's Volume leveling of the current preset (target, peak limit: docs/arc-protocol.md 19.3.5). |
| `continueListening` | `POST /continue_listening/select` with arcd's own zone; result `{session}`, prop `continueListening`. Read-only on the Core. |
| `continueFrom` | Copies that session (tracks, index, position, loop) into arcd's queue and plays it. The source zone is not touched. |
| `dismissContinueListening` | ARC's Dismiss on the tile: `POST /continue_listening/dismiss {profileId, zoneId, startedAt}` with the offered session's own `zoneId` and `startedAt`; then the prop is null. Plays nothing anywhere. |
| `playStation` | `{stationId, streamId?}`: a Live Radio station, from its own server (`GET /stations/<id>`). Without `streamId`: the stream chosen with `setStationStream`, the station's default, or any that is available. It is one queue row without a `trackId`; `nowPlaying` has `stationId` and `liveTitle` (what the station says it plays). No seeking, no play history; after a pause it goes on live. |
| `setStationStream` | `{stationId, streamId}`: which stream a station plays here (prop `stationStreams`, kept in `arcd`). |
| `playFolder` | `{contentLocation, sortBy? (name), order? (asc\|desc), shuffle?, index?, mode? (next \| end: queued instead)}`: `POST /folder/tracks` (the folder and its subfolders, depth first) and plays them. `sortBy` is one of the eleven folder keys. |
| `startRadio` | `{type: trackRadio\|albumRadio\|artistRadio\|genreRadio\|playArtist, objectId}`: ARC's "Start radio", and `playArtist` its Play now of an artist (the Core keeps that session to the artist). `POST /radio/session/new` on arcd's own ARC zone (no argument can change the zone), `preplayTrackFromSeed: true`; the first track replaces the queue, the rest follow one at a time. Result `{sessionId, status}`. |
| `setRoonRadio` | `{on?, limitToLibrary?, filterExplicitContent?}`: the queue's "Roon Radio" switch and the two ROON RADIO settings. |

ALAC is decoded with Apple's reference decoder (`third_party/alac`), never FFmpeg's, which rejects real files Apple's
plays (docs/arc-protocol.md 15); FFmpeg only demuxes it.

How a track plays: a downloaded track plays from its file with the playback info stored with it (no Core or cloud
call); offline anything else is skipped. Otherwise `GET /playback/info/<trackId>?quality=<q>` and the cloud's `playbackuri` run in parallel. The URI
on the endpoint in use is preferred (Core URLs are pinned, CDN URLs use normal TLS). With an `hlsPlaylist` the
segments are fetched in order with the media URI in place of `__PLAYBACK_URI__`; each Ogg Opus segment is a
standalone stream decoded with its own pre-skip and end trim, and the results are concatenated (a segment whose
granules continue the previous one would share the decoder); other formats go one segment at a time. Direct files
stream with Range requests (seeking restarts the transfer at the new offset). The next track is resolved and decoded
as soon as the current one starts, so the join has no gap. Output follows the source's rate and channel count, unless MUSE's chain changes them (sample rate conversion, mono):
the decoder runs the chain per track in 64-bit float and nothing at all when every block is off (bit-perfect).

Roon Radio (docs/arc-protocol.md 13.1): a session's tracks wait in a buffer and join the queue one at a time, when
they start (decoded ahead like any next track, so they follow gaplessly). arcd keeps up to 100 and asks `next` for
`min(20, 100 - buffered)` while 80 or fewer are left; an empty answer or a 404 ends the supply. With the switch on and
repeat off, a session seeded from the last queue track (`trackRadio`, `preplayTrackFromSeed: false`) starts when that
track starts (event driven). `notifypicked` goes out when a radio track starts. The session `end`s when the queue is
replaced or stopped, when other tracks are added, when the switch goes off (for a session it started itself), and when
the stream ends. **The zone is always arcd's own `arc:<uuid>`** (checked against `arc:[0-9A-Za-z-]{1,64}` before
anything is sent); a Roon zone id would make the Core drive that zone.

Reported to the Core:
- `continue_listening/report` on play, pause, track change, shuffle/repeat change and stop (`zoneName: "Loom ARC"`, what Roon shows as the source,
  `standsFor: "queue"`, `kind: "tracks"`, or `kind: "radio"` with `radioSeed` while a radio track plays).
- `playHistory` per finished or skipped track once it counts as a play (over 30 s, or over a third of the length),
  with `ranges` (seeks split them) and `playedSeconds` their sum (docs/arc-protocol.md 11.4); `playedHow: "radio"`
  for tracks from Roon Radio, else `"manual"`.
- `recent` (`type: "play"`, the album) when `play` starts something with a known album.

## MPRIS

`org.mpris.MediaPlayer2.Arc` at `/org/mpris/MediaPlayer2` on the session bus: Play, Pause, PlayPause, Stop, Next,
Previous, Seek, SetPosition; PlaybackStatus, LoopStatus (writable), Shuffle (writable), Metadata (`mpris:trackid`,
`mpris:length`, `xesam:title`, `xesam:artist`, `xesam:album`, `mpris:artUrl` as a `file://` URL into the cache),
Position, Can*; the Seeked signal. Volume and Rate are fixed at 1.0.
