# ARC mode: how `arcd` serves Loom's frontends

`arcd` speaks `loomd`'s IPC v1 (docs/ipc-protocol.md), so Loom's own frontends run on it. This file is the map: every `loomd`
command, call, list, prop and model, and what `arcd` does with it. `tools/arc/check-ipc-map.py` compares it with `loomd`'s
sources and fails when something is missing here, so a new `loomd` call needs a line in this file.

States:

- **same**: same name, arguments and shape, with the same meaning.
- **translated**: same name, arguments and shape; `arcd` builds it from what ARC has. Fields ARC doesn't send are left out,
  as `loomd` leaves out fields an older Core doesn't send.
- **absent**: ARC has no such thing. The prop keeps its empty default, the call answers `ok: false` with the error
  `"notInArc"`, and the frontend hides the control by its feature (the first word of the note).

## Rules

**Names.** A plain name always means what it means in `loomd`. Everything only ARC has starts with `arc:`, for props, calls
and models alike (`arc:session`, `arc:login`, `arc:downloads`). The two can't collide, whatever `loomd` gains later. Every
name in docs/arcd-ipc.md goes over the socket with that prefix; "`arcd`'s own names" below lists them all.

**Ids.** `key` and `oid` are opaque strings to every frontend. In ARC mode both are the ARC id of the object
(`"47:9:154535"`). Things ARC has no id for get one from `arcd`: a genre is its name, a folder `<locationId>:<relativePath>`, a
queue row its entry number. Credits without an artist page (`isNameOnly`) have an empty `key` and `oid`: text, not a link.

**Images.** Rows carry plain image keys, as `loomd`'s do. `artBase` is `http://127.0.0.1:<port>/<token>`: a small image server
in `arcd` that listens on loopback only, with a random token per start in the path. It answers the forms the frontends already
ask for (`/image/<key>.jpg`, `/image/<key>.<aspect>_<size>.jpg`, `/api/image/<key>?scale=fit&width=&height=`), and only those,
from the disk cache or the certificate-pinned connection to the Core. Any other path, method or token is a 404. The
certificate check therefore stays in one place, and covers of downloads work offline.

**The zone.** ARC plays on this machine and has no other zones. `zones` always holds exactly one, id `"arc"`, named after the
machine, and `currentZoneId` is `"arc"`. A `zone` or `output` argument naming another one is refused. Its one output is the
chosen output device; which devices there are is `arc:outputs`. No call can name a Roon zone, so nothing here can reach one.

**Pages.** The Core streams a page in parts and lists as bare ids. `arcd` collects the parts and publishes the whole prop when
the header part is in, with `loading: true` until the last one, then again when it is complete. List rows are filled when
`fetchRows` asks for them, 100 ids per `/metadata` request, and `modelRows` follows when they are there.

**Edits** (favorites, Listen Later, playlists, tags, library, ratings, recents) go to ARC's saved `/sync` queue and into the
props at once, so they work offline. If the Core refuses one, the props go back to its state and a `message` says so.

**Offline.** Pages and lists come from downloads and the page cache. A row that can't play carries `available: false`.

**Never.** `arcd` never calls the Core's `/coreupdate` or `/link/resolve` (docs/arc-protocol.md 5.7). It never removes the
`library` marker of a local file: the Core would delete the file (13.5). Only streaming albums and tracks can leave the library.

## Hello and features

`hello` answers `{event, version, protocol: 1, apiLevel, backend: "arc", features: [...]}`. `apiLevel` is the `kApiLevel` of the
Loom it was built with, so the frontends' version warning works as with `loomd`. A daemon that sends no `backend` is `loomd`.

`features` lists what the daemon has. The rule in a frontend: without a `features` list, everything in the first table is there
and nothing in the second; with one, only what is listed.

| `loomd` feature | Hides, when not listed |
|---|---|
| `zones` | zone list, grouping, transfer, standby, zone settings, sleep timer, crossfade, per-zone names and icons |
| `audioDevices` | audio device list and setup, AirPlay pairing, Loom as a RAAT endpoint, Roon Bridges, displays |
| `zoneDsp` | `loomd`'s MUSE editor (ARC mode has `arcMuse`) |
| `coreAdmin` | Core settings, storage, backups, maintenance, analysis, extensions, Core updates, Roon OS, service logins |
| `loomUpdates` | "Check for updates" of Loom through the daemon |
| `profileEdit` | making, renaming and deleting profiles, scrobbling |
| `metadataEdit` | editors, Identify, disc editing, merging, grouping versions, cover choice, genre editing, hiding |
| `files` | import, export, spreadsheets, file info, skipped files |
| `smartPlaylists` | making and editing Smart Playlists (existing ones open and play) |
| `playlistTools` | playlist improver, cover upload, playlist owner |
| `bookmarks` | bookmarks |
| `history` | the History page and its edits (Home's recents stay) |
| `listeningDetails` | the calendar's detail dialog |
| `liveRadioEdit` | adding, editing and removing stations (Live Radio itself is there) |
| `discover` | the Discover page |
| `essentials` | Drops and concerts on artist pages |
| `waveform` | the waveform in the seek bar (a plain bar instead) |
| `queueParts` | "View parts..." |
| `shareCards` | share cards (the share link stays) |
| `yearOnRecord` | Year On Record |
| `coreMessages` | Core messages and the alert bar |
| `playUndo` | "Undo" on the play toast |

| ARC feature | Shows |
|---|---|
| `arcAccount` | sign-in, Core choice, app key download (`arc:session`, `arc:constants`, `arc:cores`) |
| `arcOffline` | downloads, Smart Downloads, offline mode |
| `arcStreaming` | streaming quality per network, Continue Listening |
| `arcMuse` | ARC's MUSE: presets per output, synced with the account |
| `arcOutputs` | output picker (`arc:outputs`, `arc:setOutput`) with the bit-perfect switch (`arc:setOutputOptions`) |

## Starting and stopping

| | `loomd` | `arcd` |
|---|---|---|
| Socket | `/tmp/codes.noa.Loomd-<uid>`, `$LOOM_DAEMON_SOCKET` | `/tmp/codes.noa.Arcd-<uid>`, `$ARC_DAEMON_SOCKET` |
| Config, state, cache | `loomd`'s | `arc/` |
| UI settings (`prefs`, sorts, play actions, ...) | `noa.codes/Loom.conf` | `noa.codes/LoomArc.conf` |
| MPRIS | `org.mpris.MediaPlayer2.loom` | `org.mpris.MediaPlayer2.Arc` |
| Single instance | its own lock and socket | its own lock and socket |

A frontend is in ARC mode when it is started with `--arc` (the "Loom ARC" launcher). The Qt frontends read and write a few
settings themselves, so `--arc` also switches their application name to `LoomArc` before anything reads a setting: frontend and
daemon then share one file, as they do with `loomd`, and neither touches `Loom.conf`. The frontend uses `arcd`'s socket, starts
`arcd` when nothing listens there, and replaces it only when the listening program is an `arcd` whose file on disk is newer.
Each mode checks `backend` in `hello` before anything else and disconnects from the wrong daemon with a message; it never
stops, replaces or starts the other one. Both can run at the same time. When `arcd` opens a frontend itself (`open`), it starts
the last one that was in ARC mode, with `--arc`.

## Commands (command)

| Command | State | Notes |
|---|---|---|
| `hello` `call` `fetchRows` `quit` | same | `hello` as above; `fetchRows` counts are capped at 250 as in `loomd` |
| `setProp` | same | `currentZoneId` accepts only `"arc"`; `tagsView`, `albumsView`, `folderView` as in `loomd`; ARC-only props are set by calls |
| `subscribe` | same | the DMS bridge's mini state |
| `setZone` | same | accepts only `"arc"` |
| `toggleFavorite` `addListenLater` | same | the playing track |
| `search` | same | |
| `open` | translated | `album`, `artist`, `playlist`, `work`, `search` pages; starts the frontend with `--arc`; `shareLink` opens the browser (the Core's resolve route never answers) |
| `loadDsp` `loadDspPreset` `setDspEnabled` | absent | `zoneDsp` |

## Calls: playback and queue (call)

| Call | State | Notes |
|---|---|---|
| `playpause` `next` `previous` `stop` `seek` `shuffle` | same | |
| `loop` | same | `{mode}`: `loop`, `loop_one`, `disabled` are ARC's `all`, `one`, `off` |
| `mute` `volume` `volumeStep` | translated | the output's volume: the stream's on PipeWire, the card's own on ALSA; none (`hasVolume: false`) on a bit-perfect PipeWire output and a card without a control |
| `muteAll` `pauseAllZones` | translated | the one zone |
| `playAlbum` `playPlaylist` `playArtist` `playGenre` `playWork` `playRecording` `playTag` `playFolder` `playHome` | translated | tracks from the Core, or from a download offline; `how` as in `loomd` (`now`, `next`, `queue`, `shuffle`, `radio` and the `...FromHere` ones) |
| `playAlbumTrack` `playAlbumDisc` `playSelection` `activateRow` | translated | the open page's tracks, or the given ids |
| `playAlbumsView` `playBrowserView` | translated | the ids of the open browser in its order, album by album; compositions up to 100; a single artist or composer as ARC plays one |
| `queueFrom` | translated | jump in the queue |
| `queueMoveTo` `queueMoveItems` `moveQueueItem` `removeQueueItem` | translated | by the queue row's `id`; the playing row stays |
| `clearQueue` `clearQueueAuto` | translated | "Clear upcoming" while something plays, else all |
| `skip` `undo` | absent | `playUndo` |
| `queueParts` `queuePartsClear` | absent | `queueParts` |
| `queueExport` `queueExportClear` | absent | `files` |

## Calls: Roon Radio (call)

| Call | State | Notes |
|---|---|---|
| `radio` | translated | the Roon Radio switch (`arcd`'s own session, ARC zone only) |
| `endRadio` | translated | `/radio/session/<id>/end` |
| `setRadioLibraryOnly` `setRadioExplicitFilter` | translated | kept in `arcd` and sent with each new session |
| `radioThumb` `radioThumbDown` `radioFeedback` `radioPickAnother` | translated | the session routes `thumbsup`, `thumbsdown`, `feedback`, `pickanother`; only while `radioInfo.supportsFeedback` |
| `radioRecommendation` | translated | fills `radioRecommendation` from the session's next track |
| `radioAddToQueue` | translated | the recommended track becomes a normal queue entry |

## Calls: library pages (call)

| Call | State | Notes |
|---|---|---|
| `openAlbum` `openArtist` `openWork` `openGenre` `openPlaylist` `openTag` `openFolder` | translated | `/pages/<x>`; a tag's contents come from the `/sync` tag items |
| `openMix` `mixClear` | translated | `/pages/mix` |
| `openStreamingAlbum` | translated | the streaming version's own ARC id |
| `loadHome` `homeStatsPeriod` `homeStatsMore` `homeStatsMoreClear` | translated | `/pages/home`; periods are the Core's `validPeriods` |
| `loadList` | translated | names below |
| `shelf` | translated | TIDAL, Qobuz, KKBOX and nugs landing pages and their MORE routes; a method without an ARC category is a load failure in `modelStatus` |
| `refreshShelves` | same | |
| `sort` `chooseSort` | translated | the Core sends every order it has; other `loomd` sort keys are not in `sortOptionsAll` |
| `albumsView` `browserView` `composersView` `watchFocus` `focusMore` | translated | text filter from the Core's filter keys, heart from the markers, Focus through `/focus/<browser>`. The tag column is the synced tags; leaving a tag out is done in `arcd`. No import dates ("Added in the last" has its spans only) |
| `browserSections` `browserAlphaNav` `browserAlphaNavJump` `browserJump` | translated | from the sort's index and the filter keys, without a request |
| `genreAlbums` `genreArtists` `genreTree` | translated | the browsers with that genre as Focus; the tree from the QueryInfo's genres and their parents |
| `folderView` | translated | the eleven folder orders |
| `artistDiscographyView` `artistRecordingsView` `artistWorksView` | translated | `/browse/artist/{albums,recordings,compositions}`; orders the route knows, no Focus panels |
| `artistDiscographyMore` | translated | the route sends everything and so does the page: nothing is left to load |
| `artistRecordingsMore` `artistWorksMore` `workMore` | translated | the route sends everything, so this shows the next rows |
| `artistShowsMore` | translated | `/browse/artist/shows`, read for an artist whose page has nugs shows; 30 at a time |
| `artistLibrarySort` | translated | by the page's own sort keys, without a request; kept in `LoomArc.conf` |
| `workView` | translated | `/browse/composition/{albums,recordings}` |
| `discVersions` `discVersionsClear` | translated | the disc's `openAlbumId` |
| `goToFolder` | translated | `/contentlocation` |
| `search` | translated | `/pages/search`: 20 of each kind, no labels, `isClassical` always false. `lib` is the Core's own library half of each list. Offline: a search seen before, else the downloads with these words |
| `searchSuggest` `searchSuggestClear` | translated | `/pages/instantsearch`, no query suggestions |
| `addRecentSearch` `removeRecentSearch` `clearRecentSearches` `loadRecentSearches` | translated | recents of type `search`: a text, album, artist, track, composition or playlist. The list holds ten |
| `nowPlayingDetails` `nowPlayingFile` `nowPlayingBioIndex` | translated | album, composition and artist pages of the playing track, read while a frontend shows them. No file path, dates or file tags |
| `languagesChanged` `editorialChanged` `prefsChanged` | same | the first two set ARC's `browseSettings`; open pages, lists, Now Playing and the queue are read again |
| `discoverLoad` `discoverClear` | absent | `discover` |
| `loomReleaseCheck` | translated | GitHub's newest release; fills `loomRelease` |
| `continueListeningPlay` `continueListeningDismiss` `continueListeningSet` | absent | `zones`; ARC has its own, `arc:continueFrom` and `arc:dismissContinueListening` |
| `yearOnRecordOpen` `yearOnRecordClose` `yearOnRecordSavePlaylist` `yearOnRecordPlay` `yearOnRecordListenLater` `yearOnRecordSoundtrack` | absent | `yearOnRecord`; Roon doesn't offer it in ARC |
| `artistExtrasLoad` `essentialsDeckLoad` `essentialsDeckClear` `essentialsHiddenCount` `essentialsHide` `essentialsListenLater` `essentialsShowAll` | absent | `essentials` |
| `listeningDetails` `listeningDetailsClear` | absent | `listeningDetails` |
| `historyDelete` `historyMove` | absent | `history` |
| `dismissRecommendations` | absent | `metadataEdit`; ARC has no route for it |

## Calls: menus and edits (call)

| Call | State | Notes |
|---|---|---|
| `itemMenu` | translated | `trackMenu`, built from what ARC allows for that object; entries of absent features are left out. An album or playlist the Core lets an app download gets one more: `arcDownload` ("Download", "Keep in downloads" for a Smart Download) or `arcRemoveDownload`. `album` and `playlistInfo` say the same with `downloadable`. Shuffle is not offered for an artist |
| `itemAction` | translated | play actions, `favorite`, `unfavorite`, `ban`, `unban`, `listenLater`, `removeListenLater`, `addLibrary`, `playlist`, `newPlaylist`, `removeFromPlaylist`, `copy`, `delete`, `rename`, `credits`, `lyrics`, queue actions |
| `trackAction` `albumAction` | translated | the same actions |
| `selectionBar` `selectionBarClear` | translated | the same, for a selection or select-all with exceptions |
| `albumRating` | translated | the `albumRating` mutation |
| `clearTrackSheet` | same | |
| `removeListenLater` `listenLaterMarkAllUnplayed` `listenLaterClearPlayed` `listenLaterSetState` | translated | mutations; `state: "played"` is refused |
| `createPlaylist` `renamePlaylist` `deletePlaylist` `deletePlaylists` `movePlaylist` `copyPlaylistToFolder` `clonePlaylistToLocal` | translated | `createPlaylist`, `editPlaylist`, `deletePlaylist` mutations |
| `createPlaylistFolder` `renamePlaylistFolder` `deletePlaylistFolder` `playlistFolderMove` | translated | folder mutations |
| `playlistRemoveItems` `movePlaylistItem` | translated | `editPlaylist` with the old and new items |
| `checkPlaylistDuplicates` `clearPlaylistDuplicates` | translated | compared in `arcd` by track id |
| `playlistExtras` | translated | no `supportsCover`, `supportsImprover` |
| `saveMix` `saveDailyMix` | translated | `createPlaylist` with the mix's tracks |
| `createTag` `renameTag` `deleteTag` `deleteTags` `tagItem` `tagAlbum` `tagTarget` `loadTags` `loadTagsFor` | translated | tag mutations |
| `folderHeart` `favoriteFolder` | translated | `favoriteFolder`, `banFolder` mutations |
| `previewDelete` `setDeleteSelection` `clearDeletePreview` `confirmDelete` | translated | only streaming items: the `library` marker goes. Local files are listed as `blocked`, ARC can't delete them |
| `shareLink` | translated | `/link/<id>`; albums and tracks |
| `openShareLink` | absent | `shareCards` |
| `shareCardOpen` `shareCardClose` `shareCardGenerate` `shareCardLyrics` `shareCardShared` | absent | `shareCards` |
| `createSmartPlaylist` `createTrackSmartPlaylist` `smartPlaylistEdit` `smartPlaylistFocus` `updateSmartPlaylist` | absent | `smartPlaylists` |
| `playlistCover` `setPlaylistOwner` `setTagOwner` `loadPlaylistImprover` `releasePlaylistImprover` `playlistImproverItems` `commitImprovements` | absent | `playlistTools` |
| `bookmarkAdd` `bookmarkAddPage` `bookmarkDelete` `bookmarkMove` `bookmarkOpen` `bookmarkRename` | absent | `bookmarks` |
| `itemExport` `exportRun` `exportCancel` `exportRunClear` `exportCleanUp` `exportPauseAll` `exportResumeAll` `spreadsheetExport` | absent | `files` |
| `importFiles` `importDuplicates` `importDuplicatesDismiss` `importLocationSet` `importSettingsLoad` `importSettingsSet` `importStatusClear` | absent | `files` |
| `skippedFilesLoad` `skippedFilesExport` `documentOpened` | absent | `files` |
| `albumImages` `albumImagesClear` `albumSetMainImage` `albumPick` `reportJunk` `libHide` `libReAnalyze` `libReIdentify` `libReScan` | absent | `metadataEdit` |
| `albumizerAddTracks` `albumizerClear` `albumizerFindMissing` `albumizerMergeDiscs` `albumizerMoveDisc` `albumizerMoveTrack` `albumizerMoveTracks` `albumizerOrganize` `albumizerRemoveDiscs` `albumizerRemoveTracks` `albumizerRenumberDiscs` `albumizerRenumberTracks` `albumizerRevert` `albumizerSave` `albumizerSelectDisc` `albumizerSetDisc` `albumizerSetTrack` `albumizerSortAll` `albumizerSortDiscs` `albumizerSortTracks` `albumizerStart` | absent | `metadataEdit` |
| `identifyAddRow` `identifyBack` `identifyChoose` `identifyClear` `identifyEditRow` `identifyEdition` `identifyMoveFile` `identifyRevertToTags` `identifySave` `identifySearch` `identifyStart` `identifyUseFileTags` `discIdentifyBack` `discIdentifySearch` `discIdentifyStart` `discIdentifyUseFileTags` | absent | `metadataEdit` |
| `editClear` `editLoad` `editPicker` `editPickerClear` `editRevert` `editSave` `artistPicker` `artistPickerClear` `loadGenreEdit` `saveGenreEdit` | absent | `metadataEdit` |
| `mergeClear` `mergeCommit` `mergeLoad` `unmerge` `versionsGroup` `versionsMakePrimary` `versionsRemove` `albumCopyEdits` `trackPlayCount` | absent | `metadataEdit` |

## Calls: Cores, profiles and settings (call)

| Call | State | Notes |
|---|---|---|
| `chooseCore` `disconnectCore` `reconnect` | same | `chooseCore {id}`: a `cores` row's `id` |
| `profile` | same | |
| `setPref` `setSetting` | same | kept in `LoomArc.conf`; `nameLanguages` and `editorialList` also set ARC's `browseSettings` |
| `setMprisEnabled` | same | |
| `connectManualCore` `pairExtension` | absent | `coreAdmin` |
| `createProfile` `deleteProfile` `editProfile` `renameProfile` `profileScrobbleRadio` | absent | `profileEdit` |
| `accountSignIn` `accountSignInCode` `accountSignInCancel` `accountSignOut` `accountRetry` `accountRefresh` `accountUseMachine` `accountLater` `onboardingNext` `onboardingBack` `onboardingSkip` `serviceSignIn` `serviceSignInCancel` `serviceSignInClear` `serviceLogin` `serviceSignOut` `serviceRetry` `serviceEnable` | absent | `coreAdmin`; ARC signs in to its own account (`arc:login`) and the services belong to the server |
| `coreLoad` `corePref` `corePreferredStreamingService` `coreAddHqPlayer` `coreSetEnableServer` `coreSetEnableSqueezebox` `coreSetMachineName` `coreSetSongcastSubnet` `coreSetUpdateMode` `coreVersionCheck` `coreVersionUpdate` `arcSetPort` `arcTestConnectivity` | absent | `coreAdmin` |
| `maintenanceLoad` `maintenanceExport` `storageIssueSnooze` `libraryCleanUp` `libraryMappingsLoad` `libraryMappingsClear` `genreMappingHide` `genreMappingReset` `genreMappingSet` `analysisSet` `rescan` `listenLaterThreshold` `serviceSetStreamQuality` `serviceSyncLibrary` | absent | `coreAdmin` |
| `storageAdd` `storageAddShare` `storageCloseBrowse` `storageDisable` `storageDrives` `storageEdit` `storageEnable` `storageEntries` `storageNewFolder` `storageRefresh` `storageRemove` `storageRemoveShare` `storageRescan` `storageSetImportLocation` | absent | `coreAdmin` |
| `backupDelete` `backupDeleteCancel` `backupDeleteClose` `backupDeleteRetry` `backupNowAutomatic` `backupNowManual` `backupRestore` `backupRestoreClear` `backupScheduleAdd` `backupScheduleEdit` `backupScheduleRemove` `backupsFind` | absent | `coreAdmin` |
| `authorizeExtension` `deauthorizeExtension` `revokeAuthorization` `autoApproveChanged` `extensionSettingsButton` `extensionSettingsClose` `extensionSettingsOpen` `extensionSettingsSave` `roonOsScan` `shellRefresh` | absent | `coreAdmin` |
| `updatesCheck` `updatesInstall` `updatesChangeLog` `updatesRelaunch` | absent | `loomUpdates` |
| `alertsSnooze` `messageDismiss` `messageEngaged` `messageSeen` `messagesSeen` | absent | `coreMessages` |

## Calls: zones, devices and MUSE (call)

| Call | State | Notes |
|---|---|---|
| `group` `ungroup` `transfer` `standby` `convenienceSwitch` `outputRename` `zoneIcon` `zoneSetting` `renameAudioZone` | absent | `zones` |
| `audioDeviceRefresh` `enableAudioDevice` `enableAudioDeviceAs` `disableAudioDevice` `removeAudioDevice` `resetAudioDevice` `retryAudioDevice` `forceExitAudioDevice` `airplayStartPin` `setRaatEndpoint` `roonBridgeUpdate` `roonBridgesRefresh` | absent | `audioDevices` |
| `renameDisplay` `setDisplayActive` `setDisplayEnabled` `setDisplayLyrics` `setDisplayMode` | absent | `audioDevices` |
| `zoneSetupAutoStandby` `zoneSetupBegin` `zoneSetupBeginDevice` `zoneSetupCancel` `zoneSetupIdentify` `zoneSetupIdentifyBridged` `zoneSetupLoad` `zoneSetupProducts` `zoneSetupRestoreDefaults` `zoneSetupSave` `zoneSetupSet` `zoneSetupVendors` `zoneSetupVolumeLimits` `zoneSetupVolumeLimitsReset` | absent | `audioDevices` |
| `loadZoneDsp` `loadDspPreset` `setDspEnabled` `setDspItemEnabled` `museDump` `dspAddItem` `dspApply` `dspBypass` `dspConvolutionClear` `dspConvolutionUpload` `dspDeletePreset` `dspEqDeletePreset` `dspEqLoadPreset` `dspEqRenamePreset` `dspEqReset` `dspEqSavePreset` | absent | `zoneDsp` |
| `dspHeadphoneBrowse` `dspHeadphoneExport` `dspHeadphoneLoad` `dspHeadphoneSetCustomUrl` `dspHeadphoneSetPreset` `dspMoveItem` `dspPeqAddFilter` `dspPeqMoveFilter` `dspPeqRemoveFilter` `dspRemixAddRule` `dspRemixRemoveRule` `dspRemoveItem` `dspRenameEndpoint` `dspRenamePreset` `dspReset` `dspRestore` `dspRevert` `dspSaveActive` `dspSavePreset` `dspSelectEndpoint` `dspSet` `dspSetAutoApply` `dspSetSpec` | absent | `zoneDsp` |

## Calls: Live Radio (call)

ARC plays a station's stream itself: `GET /stations/<id>`, then the URL of the stream the user chose for it, else the Core's
default. No next, previous or seek while one plays.

| Call | State | Notes |
|---|---|---|
| `radioStationOpen` `radioStationClose` | translated | `/pages/station` |
| `radioCategoryOpen` `radioCategoryClose` `liveRadioLanguages` | translated | `/pages/liveradio` |
| `radioStreamPlay` | translated | |
| `radioStreamDefault` | translated | kept in `arcd` (ARC keeps it in the app) |
| `addRadioStation` `stationLibrary` `liveRadioAddErrorClear` `liveRadioStationAdd` `liveRadioStationClose` `liveRadioStationEdit` `liveRadioStationSave` | absent | `liveRadioEdit` |

## Names for `loadList` (list)

| List | State | Notes |
|---|---|---|
| `genres` | translated | `/pages/genrebrowser` |
| `tags` | translated | `/sync` |
| `listenlater` | translated | `/sync` |
| `folders` | translated | `/pages/folderbrowser` |
| `liveradio` `localradio` `recentradio` `radiocategories` `radiocategorychildren` `radiocategorylocal` `radiocategorystations` | translated | `/pages/liveradio` |
| `myliveradio` | translated | `/pages/stationbrowser` |

## Props: playback (prop)

| Prop | State | Notes |
|---|---|---|
| `zones` `currentZoneId` | translated | the one zone |
| `nowPlayingInfo` `nowPlayingArtist` `nowPlayingBio` `nowPlayingFile` | translated | from the playing track's pages; `nowPlayingFile.file` is what the decoder reports |
| `lyricsCredit` | translated | with the track's lyrics |
| `signalPath` | translated | one endpoint: source, stream or download, MUSE's steps, the output at the rate the device runs at |
| `queueInfo` | translated | |
| `radioInfo` `radioRecommendation` | translated | |
| `playFeedback` | translated | without `undo` |
| `waveform` | absent | `waveform` |
| `queueParts` | absent | `queueParts` |
| `zoneOp` `zoneSettings` | absent | `zones` |
| `zoneDsp` `dspHeadphoneDb` `dspUploadResult` | absent | `zoneDsp` |
| `zoneSetup` `audioDevices` `displays` `raatEndpoint` `roonBridges` | absent | `audioDevices` |

## Props: pages (prop)

| Prop | State | Notes |
|---|---|---|
| `continueListening` | absent | `zones`; ARC has its own, `arc:continueListening` |
| `album` `artist` `work` `genre` `mix` | translated | see "Where page fields come from" |
| `home` `homeStatsMore` | translated | no `stats` counts before the browsers are loaded |
| `loomRelease` | same | the answer to `loomReleaseCheck` |
| `yearOnRecord`, `yearOnRecordSound` | absent | `yearOnRecord` |
| `playlistInfo` `playlistExtras` | translated | |
| `tagInfo` `folderInfo` | translated | |
| `searchView` `searchSuggest` `recentSearches` | translated | |
| `trackMenu` `trackSheet` `selectionBar` | translated | |
| `browserSections` `browserAlphaNav` `browserJump` `genreTree` | translated | |
| `focusPage` `focusColumns` `focusMore` | translated | the columns the Core's QueryInfo has |
| `composerCounts` | translated | |
| `artistLibrarySort` | same | |
| `shows` | translated | nugs |
| `services` | translated | `page.searchlanding.services` |
| `modelStatus` `foldersStatus` `playlistsError` | translated | load failures |
| `libraryStatus` | translated | connecting, unreachable, offline |
| `playlistRows` `playlistFolders` `playlistDuplicates` | translated | |
| `tags` | translated | |
| `deletePreview` `deleteResult` | translated | |
| `shareLink` | translated | |
| `callResult` | same | |
| `discover` | absent | `discover` |
| `artistExtras` `essentialsDeck` `dropsCreate` | absent | `essentials` |
| `listeningDetails` | absent | `listeningDetails` |
| `liveRadio` `radioCategory` `radioStation` | translated | no `stationEdit` |
| `shareCard` `shareLinkOpen` `shareSupport` | absent | `shareCards` |
| `smartPlaylistFocus` | absent | `smartPlaylists` |
| `playlistImprover` `playlistImproverItems` | absent | `playlistTools` |
| `bookmarks` `bookmarkOpen` | absent | `bookmarks` |
| `albumImages` `albumizer` `artistPicker` `editInfo` `editPicker` `genreEdit` `identify` `mergeInfo` | absent | `metadataEdit` |
| `exportInfo` `exportRun` `exports` `importLocations` `importStatus` `spreadsheetExport` | absent | `files` |

## Props: Core, settings and state (prop)

| Prop | State | Notes |
|---|---|---|
| `artBase` | translated | the loopback image server |
| `coreId` `coreName` `coreVersion` `cores` | translated | from ARC's discovery; `host` is empty |
| `internalLink` | translated | follows the ARC connection: `searching`, `connecting`, `connected` |
| `profileId` `profiles` | translated | |
| `prefs` `sorts` `sortOptionsAll` `browserViews` `albumsView` `tagsView` `folderView` `subgenreOrder` `playlistsSort` `railPlaylistsSort` | same | `sortOptionsAll` has only the orders ARC has |
| `playActions` | same | |
| `nameLanguages` `editorialList` | same | |
| `composerCredits` `composersClassicalOnly` `showTrackNumbers` `showPlaylistLinks` `showTagLinks` `homeStatsPeriod` `listenLaterOnHome` | same | |
| `nowPlayingPages` `nowPlayingLyrics` `nowPlayingFormat` `lyricsFromDms` `lyricsRoonFallback` `playlistsInRail` `railStartsExpanded` `radioPopups` | same | |
| `mprisStatus` | translated | from `arcd`'s own MPRIS service |
| `coreFeatures` `coreVersionMismatch` `corePrefs` `serverSettings` `storage` `storageBrowse` `backups` `libraryMaintenance` `libraryMappings` `listenLaterPrefs` `serviceLogins` `signIn` `onboarding` `roonOs` `extensions` `extensionAuthorizations` `autoApproveExtensions` `manualCoreHost` `webDisplayUrl` | absent | `coreAdmin` |
| `updates` | absent | `loomUpdates` |
| `alerts` `coreMessages` | absent | `coreMessages` |

## Models (model)

Row roles are `loomd`'s. "ids" in the notes means the order comes at once and the rows on `fetchRows`.

| Model | State | Notes |
|---|---|---|
| `queue` | translated | |
| `albums` `artists` `library:composers` `library:tracks` `library:works` | translated | the `version: 3` browsers, ids |
| `library:genreAlbums` `library:genreArtists` | translated | ids |
| `library:folderItems` `list:folderRoots` `list:folderFavorites` | translated | |
| `playlists` `railPlaylists` `list:playlist` | translated | |
| `list:mixItems` `list:tagItems` | translated | |
| `recent` `dailyPicks` | same | empty, as in `loomd`: frontends show `home.recents` and `home.dailyPicksBoxes` |
| `list:<name>` `shelf:<key>` | translated | |
| `library:history` | absent | `history` |
| `library:editPickerArtists` | absent | `metadataEdit` |

## Where page fields come from

ARC names in the right column are fragments and object fields of docs/arc-protocol.md 5.6.

| `loomd` prop | Fields | ARC |
|---|---|---|
| album row | `key` `oid` `title` `artist` `version` `image` `date` `format` `formatString` `explicit` `isLive` `isBootleg` `isCompilation` `isPick` `source` `dynamicRange` | `AlbumLite` |
| any row | `favorite` `banned` `inLibrary` | `/sync` markers |
| any row | `listenLater` | `/sync` Listen Later items |
| album row | `rating` | `albumRatings` of `/sync`, `page.album.info` |
| track row | `artist` `composedBy` `performedBy` `mainPerformers` | `TrackLite.credits` by `type` and `role` |
| people | `nameOnly` | `isNameOnly`: a person without a page (`key` and `oid` are empty). Parts without an id and without this are text between names, such as " feat. " |
| `album` | header | `object.album`, `page.album.info`; the artist line and its links are `albumArtistWithLinks`, never put together from names |
| `album` | `tracks` `discs` `discHeaders` | `page.album.tracks`, `page.album.discs`, `page.show.tracks` |
| `album` | `credited` | `page.album.credits` |
| `album` | `reviews` | `page.album.reviewv2.*`, else `page.album.review` |
| `album` | `versions` | `page.album.versions` |
| `album` | `moreFromArtist` `recommended` `similar` `similarPerformers` `moreFromCollaborators` `moreFromGenre` | `selected_discography`, `recommended_for_you`, `similar_albums`, `similar_artists`, `more_from_collaborators`, `explore_albums` |
| `artist` | header, `bio` `bioSources` `links` | `page.artist.info`, `biographyv2.*`, `around_the_web` |
| `artist` | `libraryGroups` `libraryTracks` `popularTracks` `libraryWorks` | `library_albums`, `popular_tracks_in_library`, `popular_tracks`, `library_compositions` |
| `artist` | `latest` `appearsOn` `recommended` `newReleases` | `recommended_albums`, `new_releases_for_fans_of` |
| `artist` | `memberOf` `members` `relatives` `related` `similar` `similarComposers` `topConductors` `topPerformers` `aka` | the lists of the same names, `relationships` |
| `artist` | `heyday` `alsoFrom` `featuredCollaboration` `coveredPerformer` `worksByForm` | `in_their_prime`, `artists_born_in`, `collaborators`, `performing_the_music_of`, `notable_compositions` |
| `artist` | `discography` `recordings` `works` | `/browse/artist/*`: discography and works with the page, recordings when that tab opens |
| `work` | header, `texts` `parts` `topConductors` `topEnsembles` | `page.composition.*` |
| `genre` | all | `page.genre.*` |
| `home` | `recentPlayed` `recentAdded` | `/sync` recents |
| `home` | the rest | `page.home.*` fragments of the same meaning |

## `arcd`'s own names

Arguments, results and shapes are in docs/arcd-ipc.md; on the socket each name has the prefix `arc:`. **public** names are the
ARC-only API every frontend uses. **raw** names are what the translation above is built from; they stay for `arcd`'s tests and
tools. A client that says `"raw": true` in `hello` also gets the raw props and models and the `pageFragment` and `pageDone`
events. Others get only the public ones.

### Calls (arc call)

| Call | State | Feature or `loomd` name |
|---|---|---|
| `login` `loginCallback` `logout` `discover` `fetchConstants` `cancelConstants` `importConstants` | public | `arcAccount` |
| `setOfflineMode` `download` `removeDownload` `removeAllDownloads` `removeQueuedDownloads` `removeFailedDownloads` `retryFailedDownloads` `setDownloadsPaused` `setDownloadSettings` `downloadStatus` `playDownload` `setSmartDownloads` `smartDownloadsEstimate` `smartDownloadsUpdate` | public | `arcOffline` |
| `setQuality` `setStreamingQuality` `setReplayGain` `continueListening` `continueFrom` `dismissContinueListening` | public | `arcStreaming` |
| `setDspSettings` `selectDspPreset` `newDspPreset` `updateDspPreset` `deleteDspPreset` `reorderDspPresets` `saveEqPreset` `applyEqPreset` `deleteEqPreset` `setDeviceSettings` `opra` `selectHeadphoneEq` `clearHeadphoneEq` `museSync` | public | `arcMuse` |
| `setOutput` `setOutputOptions` | public | `arcOutputs` |
| `setVolume` | raw | `volume`, `volumeStep`, `mute`, `muteAll` |
| `setBrowseSettings` | public | `arcAccount`; the BROWSING settings `loomd` has no setting for. Languages and text sources come from `nameLanguages` and `editorialList` |
| `sync` | public | `arcAccount`; "Sync now" |
| `image` | raw | `artBase` |
| `selectCore` `disconnectCore` `reconnect` | raw | `chooseCore`, `disconnectCore`, `reconnect` |
| `play` `playAlbum` `playPlaylist` `playMix` `playList` `playFolder` `playStation` `queueContainer` `queueTracks` `fetchContainerTracks` | raw | the `play...` calls and `itemAction` |
| `pause` `resume` `playpause` `stop` `next` `previous` `seek` `setShuffle` `setRepeat` | raw | the calls of the same meaning |
| `jump` `jumpToRow` `removeFromQueue` `removeQueueRows` `moveQueueRows` `clearUpcoming` `clearQueue` | raw | `queueFrom`, `removeQueueItem`, `queueMoveItems` and the other moves, `clearQueueAuto`, `clearQueue` |
| `startRadio` `setRoonRadio` `endRadio` `radioFeedback` `radioTake` | raw | `radio`, `how: "radio"`, `setRadioLibraryOnly`, `setRadioExplicitFilter`, `endRadio`, `radioThumb` and the other feedback, `radioAddToQueue` |
| `openPage` `openBrowser` `setBrowserSort` `browse` `focus` `tidalList` `nugsList` | raw | the `open...` calls, `chooseSort`, `browserView`, `shelf` |
| `setStationStream` | raw | `radioStreamDefault` |
| `fetchObjects` `fetchTracks` `lyrics` `contentLocation` | raw | `fetchRows`, `trackSheet`, `goToFolder` |
| `setListenLater` `listenLaterBulk` | raw | `itemAction`, `listenLaterMarkAllUnplayed`; `clearAll` is not offered, `loomd` clears only the played ones |
| `addSearchRecent` `deleteRecent` | raw | `addRecentSearch`, `removeRecentSearch` |
| `addToPlaylist` `createPlaylist` `renamePlaylist` `movePlaylist` `copyPlaylist` `deletePlaylist` `removeFromPlaylist` `createPlaylistFolder` `deletePlaylistFolder` `editPlaylistFolder` `movePlaylistItem` `addToTag` `createTag` `editTag` `deleteTag` | raw | the playlist and tag calls |
| `shareLink` | raw | `shareLink` |
| `addMutation` `addMutations` | raw | hearts, bans, ratings, Listen Later and the library, for one item or a selection |

### Props (arc prop)

| Prop | State | Feature or `loomd` name |
|---|---|---|
| `session` `loginUrl` `constants` `connection` `cores` `sync` `browseSettings` | public | `arcAccount`; `arc:cores` has the account, machine and update status `cores` has no room for |
| `offline` `downloads` `environment` | public | `arcOffline` |
| `player` `continueListening` | public | `arcStreaming` |
| `muse` | public | `arcMuse` |
| `outputs` | public | `arcOutputs`; the volume is also on the zone's output |
| `daemon` | raw | |
| `coreId` `profileId` `profiles` | raw | the same names |
| `stationStreams` | raw | `radioStation.streams` |
| `nowPlaying` `radio` | raw | `zones`, `nowPlayingInfo`, `signalPath`, `radioInfo` |
| `markers` `albumRatings` `profileSettings` | raw | row fields |
| `page:` `browser:` | raw | page props, sorts, Focus |

### Models (arc model)

| Model | State | Feature or `loomd` name |
|---|---|---|
| `downloads` | public | `arcOffline` |
| `queue` `playlists` | raw | the same names |
| `playlistFolders` `tags` | raw | `playlistFolders`, `tags` |
| `recents` `recentlyAdded` `searchRecents` | raw | `recent`, `home.recentPlayed`, `home.recentAdded`, `recentSearches` |
| `listenLater` | raw | `list:listenlater` |
| `browser:` | raw | `albums`, `artists`, `library:...` |

Qt frontends get every `arc:` prop through one map, `Roon.arc` (`Roon.arc.session`); C++ and terminal frontends read the prop
store as usual.
