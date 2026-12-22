# ARC mode: how `arcd` serves Loom's frontends

`arcd` speaks `loomd`'s IPC v1 (docs/ipc-protocol.md), so Loom's own frontends run on it. This file is the map: every `loomd`
command, call, list, prop and model, and what `arcd` does with it. `tools/arc/check-ipc-map.py` compares it with `loomd`'s
sources and fails when something is missing here, so a new `loomd` call needs a line in this file.

States:

- **same**: same name, arguments and shape, with the same meaning.
- **translated**: same name, arguments and shape; `arcd` builds it from what ARC has. Fields ARC doesn't send are left out,
  as `loomd` leaves out fields an older Core doesn't send.
- **absent**: ARC has no such thing. The prop is not in the snapshot, the call answers `ok: false` with the error
  `"notInArc"`, and the frontend hides the control by its feature (below).

## Rules

**Names.** A plain name always means what it means in `loomd`. Everything only ARC has starts with `arc:`, for props, calls
and models alike (`arc:session`, `arc:login`, `arc:downloads`). The two can't collide, whatever `loomd` gains later.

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

**Never.** `arcd` never calls the Core's `/coreupdate` or `/link/resolve` (docs/arc-protocol.md 5.7).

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
| `liveRadio` | Live Radio pages and stations (ARC 1.88 has none) |
| `discover` | the Discover page |
| `essentials` | Drops and concerts on artist pages |
| `waveform` | the waveform in the seek bar (a plain bar instead) |
| `queueParts` | "View parts..." |
| `shareCards` | share cards (the share link stays) |
| `coreMessages` | Core messages and the alert bar |
| `playUndo` | "Undo" on the play toast |

| ARC feature | Shows |
|---|---|
| `arcAccount` | sign-in, Core choice, app key download (`arc:session`, `arc:constants`, `arc:cores`) |
| `arcOffline` | downloads, Smart Downloads, offline mode |
| `arcStreaming` | streaming quality per network, Continue Listening |
| `arcMuse` | ARC's MUSE: presets per output, synced with the account |
| `arcOutputs` | output picker with the exclusive switch |

## Starting and stopping

| | `loomd` | `arcd` |
|---|---|---|
| Socket | `/tmp/codes.noa.Loomd-<uid>`, `$LOOM_DAEMON_SOCKET` | `/tmp/codes.noa.Arcd-<uid>`, `$ARC_DAEMON_SOCKET` |
| Config, state, cache | `loom/` | `arc/` |
| MPRIS | `org.mpris.MediaPlayer2.loom` | `org.mpris.MediaPlayer2.Arc` |
| Single instance | its own lock and socket | its own lock and socket |

A frontend is in ARC mode when it is started with `--arc` (the "Loom ARC" launcher). It then uses `arcd`'s socket, starts
`arcd` when nothing listens there, and replaces it only when the listening program is an `arcd` whose file on disk is newer.
Each mode checks `backend` in `hello` before anything else and disconnects from the wrong daemon with a message; it never
stops, replaces or starts the other one. Both can run at the same time.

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
| `loop` | same | `loop`, `loop_one`, `disabled` to ARC's `all`, `one`, `off` |
| `mute` `volume` `volumeStep` | translated | the output's volume; none on an output without one (`hasVolume: false`) and in exclusive mode without a hardware control |
| `muteAll` `pauseAllZones` | translated | the one zone |
| `playAlbum` `playPlaylist` `playArtist` `playGenre` `playWork` `playRecording` `playTag` `playFolder` `playHome` | translated | tracks from the Core, or from a download offline; `how` as in `loomd` (`now`, `next`, `queue`, `shuffle`, `radio` and the `...FromHere` ones) |
| `playAlbumTrack` `playAlbumDisc` `playSelection` `activateRow` | translated | the open page's tracks, or the given ids |
| `playAlbumsView` `playBrowserView` | translated | the ids of the open browser in its order, album by album |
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
| `albumsView` `browserView` `composersView` `watchFocus` `focusMore` | translated | text filter from the Core's filter keys, heart from the markers, Focus through `/focus/<browser>` |
| `browserSections` `browserAlphaNav` `browserAlphaNavJump` `browserJump` | translated | from the sort's index and the filter keys, without a request |
| `genreAlbums` `genreArtists` `genreTree` | translated | the browsers with that genre as Focus; `subGenres` of the genre page |
| `folderView` | translated | the eleven folder orders |
| `artistDiscographyView` `artistRecordingsView` `artistWorksView` | translated | `/browse/artist/{albums,recordings,compositions}`; orders the route knows, no Focus panels |
| `artistRecordingsMore` `artistWorksMore` `workMore` | translated | the route sends everything, so this shows the next rows |
| `artistShowsMore` | translated | `/browse/artist/shows` (nugs) |
| `artistLibrarySort` | translated | by the page's own sort keys |
| `workView` | translated | `/browse/composition/{albums,recordings}` |
| `discVersions` `discVersionsClear` | translated | the disc's `openAlbumId` |
| `goToFolder` | translated | `/contentlocation` |
| `search` | translated | `/pages/search` |
| `searchSuggest` `searchSuggestClear` | translated | `/pages/instantsearch`, no query suggestions |
| `addRecentSearch` `removeRecentSearch` `clearRecentSearches` `loadRecentSearches` | translated | recents of type `search` |
| `nowPlayingDetails` `nowPlayingFile` `nowPlayingBioIndex` | translated | album, artist and composition pages of the playing track |
| `languagesChanged` `prefsChanged` | same | |
| `discoverLoad` `discoverClear` | absent | `discover` |
| `artistExtrasLoad` `essentialsDeckLoad` `essentialsDeckClear` `essentialsHiddenCount` `essentialsHide` `essentialsListenLater` `essentialsShowAll` | absent | `essentials` |
| `listeningDetails` `listeningDetailsClear` | absent | `listeningDetails` |
| `historyDelete` `historyMove` | absent | `history` |
| `dismissRecommendations` | absent | `metadataEdit` |

## Calls: menus and edits (call)

| Call | State | Notes |
|---|---|---|
| `itemMenu` | translated | `trackMenu`, built from what ARC allows for that object; entries of absent features are left out |
| `itemAction` | translated | play actions, `favorite`, `unfavorite`, `ban`, `unban`, `listenLater`, `removeListenLater`, `addLibrary`, `playlist`, `newPlaylist`, `removeFromPlaylist`, `copy`, `delete`, `rename`, `credits`, `lyrics`, queue actions |
| `trackAction` `albumAction` | translated | the same actions |
| `selectionBar` `selectionBarClear` | translated | |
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
| `skippedFilesLoad` `skippedFilesExport` | absent | `files` |
| `albumImages` `albumImagesClear` `albumSetMainImage` `albumPick` `reportJunk` `libHide` `libReAnalyze` `libReIdentify` `libReScan` | absent | `metadataEdit` |
| `albumizerAddTracks` `albumizerClear` `albumizerFindMissing` `albumizerMergeDiscs` `albumizerMoveDisc` `albumizerMoveTrack` `albumizerMoveTracks` `albumizerOrganize` `albumizerRemoveDiscs` `albumizerRemoveTracks` `albumizerRenumberDiscs` `albumizerRenumberTracks` `albumizerRevert` `albumizerSave` `albumizerSelectDisc` `albumizerSetDisc` `albumizerSetTrack` `albumizerSortAll` `albumizerSortDiscs` `albumizerSortTracks` `albumizerStart` | absent | `metadataEdit` |
| `identifyAddRow` `identifyBack` `identifyChoose` `identifyClear` `identifyEditRow` `identifyEdition` `identifyMoveFile` `identifyRevertToTags` `identifySave` `identifySearch` `identifyStart` `identifyUseFileTags` `discIdentifyBack` `discIdentifySearch` `discIdentifyStart` `discIdentifyUseFileTags` | absent | `metadataEdit` |
| `editClear` `editLoad` `editPicker` `editPickerClear` `editRevert` `editSave` `artistPicker` `artistPickerClear` `loadGenreEdit` `saveGenreEdit` | absent | `metadataEdit` |
| `mergeClear` `mergeCommit` `mergeLoad` `unmerge` `versionsGroup` `versionsMakePrimary` `versionsRemove` | absent | `metadataEdit` |

## Calls: Cores, profiles and settings (call)

| Call | State | Notes |
|---|---|---|
| `chooseCore` `disconnectCore` `reconnect` | same | `chooseCore` takes a `cores` row's `id` |
| `profile` | same | |
| `setPref` `setSetting` | same | kept in `arcd.conf`; `nameLanguages` and `editorialList` also set ARC's `browseSettings` |
| `setMprisEnabled` | same | |
| `connectManualCore` `forgetPairing` `pairExtension` | absent | `coreAdmin` |
| `createProfile` `deleteProfile` `editProfile` `renameProfile` `profileScrobbleRadio` | absent | `profileEdit` |
| `coreLoad` `corePref` `corePreferredStreamingService` `coreAddHqPlayer` `coreSetEnableServer` `coreSetEnableSqueezebox` `coreSetMachineName` `coreSetSongcastSubnet` `coreSetUpdateMode` `coreVersionCheck` `coreVersionUpdate` `arcSetPort` `arcTestConnectivity` | absent | `coreAdmin` |
| `maintenanceLoad` `libraryCleanUp` `libraryMappingsLoad` `libraryMappingsClear` `genreMappingHide` `genreMappingReset` `genreMappingSet` `analysisSet` `rescan` `listenLaterThreshold` `serviceSetStreamQuality` `serviceSyncLibrary` | absent | `coreAdmin` |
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

| Call | State | Notes |
|---|---|---|
| `addRadioStation` `stationLibrary` `liveRadioAddErrorClear` `liveRadioLanguages` `liveRadioStationAdd` `liveRadioStationClose` `liveRadioStationEdit` `liveRadioStationSave` | absent | `liveRadio` |
| `radioCategoryOpen` `radioCategoryClose` `radioStationOpen` `radioStationClose` `radioStreamDefault` `radioStreamPlay` | absent | `liveRadio` |

## Names for `loadList` (list)

| List | State | Notes |
|---|---|---|
| `genres` | translated | `/pages/genrebrowser` |
| `tags` | translated | `/sync` |
| `listenlater` | translated | `/sync` |
| `folders` | translated | `/pages/folderbrowser` |
| `liveradio` `myliveradio` `localradio` `recentradio` `radiocategories` `radiocategorychildren` `radiocategorylocal` `radiocategorystations` | absent | `liveRadio` |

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
| `album` `artist` `work` `genre` `mix` | translated | see "Where page fields come from" |
| `home` `homeStatsMore` | translated | no `stats` counts before the browsers are loaded |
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
| `liveRadio` `radioCategory` `radioStation` | absent | `liveRadio` |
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
| `internalLink` `publicLink` | translated | both follow the ARC connection: `searching`, `connecting`, `connected` |
| `profileId` `profiles` | translated | |
| `prefs` `sorts` `sortOptionsAll` `browserViews` `albumsView` `tagsView` `folderView` `subgenreOrder` `playlistsSort` `railPlaylistsSort` | same | `sortOptionsAll` has only the orders ARC has |
| `playActions` | same | |
| `nameLanguages` `editorialList` | same | |
| `composerCredits` `composersClassicalOnly` `showTrackNumbers` `showPlaylistLinks` `showTagLinks` `homeStatsPeriod` `listenLaterOnHome` | same | |
| `nowPlayingPages` `nowPlayingLyrics` `nowPlayingFormat` `lyricsFromDms` `lyricsRoonFallback` `playlistsInRail` `railStartsExpanded` `radioPopups` | same | |
| `mprisStatus` | same | `arcd`'s own service name |
| `coreVersionMismatch` `corePrefs` `serverSettings` `storage` `storageBrowse` `backups` `libraryMaintenance` `libraryMappings` `listenLaterPrefs` `serviceLogins` `roonOs` `extensions` `extensionAuthorizations` `autoApproveExtensions` `selfExtensionId` `manualCoreHost` `webDisplayUrl` | absent | `coreAdmin` |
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
| `recent` | translated | `/sync` recents |
| `dailyPicks` | translated | Home's daily picks |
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
| `artist` | `discography` `recordings` `works` | `/browse/artist/*` when the tab opens |
| `work` | header, `texts` `parts` `topConductors` `topEnsembles` | `page.composition.*` |
| `genre` | all | `page.genre.*` |
| `home` | `recentPlayed` `recentAdded` | `/sync` recents |
| `home` | the rest | `page.home.*` fragments of the same meaning |

## ARC only

Named as in docs/arcd-ipc.md with the prefix, same arguments and results.

- **Account** (`arcAccount`): props `arc:session`, `arc:loginUrl`, `arc:constants`, `arc:connection`, `arc:cores` (with the
  account, machine and update status `cores` has no room for). Calls `arc:login`, `arc:loginCallback`, `arc:logout`,
  `arc:discover`, `arc:fetchConstants`, `arc:cancelConstants`, `arc:importConstants`.
- **Offline** (`arcOffline`): props `arc:offline`, `arc:downloadState`, `arc:environment`; model `arc:downloads`. Calls
  `arc:setOfflineMode`, `arc:download`, `arc:removeDownload`, `arc:removeAllDownloads`, `arc:removeQueuedDownloads`,
  `arc:removeFailedDownloads`, `arc:retryFailedDownloads`, `arc:setDownloadsPaused`, `arc:setDownloadSettings`,
  `arc:downloadStatus`, `arc:playDownload`, `arc:setSmartDownloads`, `arc:smartDownloadsEstimate`, `arc:smartDownloadsUpdate`.
- **Playback** (`arcStreaming`): props `arc:player` (quality per network, volume leveling), `arc:continueListening`. Calls
  `arc:setQuality`, `arc:setStreamingQuality`, `arc:setReplayGain`, `arc:continueListening`, `arc:continueFrom`,
  `arc:dismissContinueListening`.
- **MUSE** (`arcMuse`): prop `arc:muse`. Calls `arc:setDspSettings`, `arc:selectDspPreset`, `arc:newDspPreset`,
  `arc:updateDspPreset`, `arc:deleteDspPreset`, `arc:reorderDspPresets`, `arc:saveEqPreset`, `arc:applyEqPreset`,
  `arc:deleteEqPreset`, `arc:setDeviceSettings`, `arc:opra`, `arc:selectHeadphoneEq`, `arc:clearHeadphoneEq`, `arc:museSync`.
- **Outputs** (`arcOutputs`): prop `arc:outputs`, call `arc:setOutput`. Their shapes are in the audio output section of
  docs/arcd-ipc.md.
- **Raw ARC data**, for `arcd`'s own tests and tools: the other props, models and calls of docs/arcd-ipc.md, and the
  `pageFragment` / `pageDone` events. Only a client that says `"raw": true` in `hello` gets those props, models and events.

Qt frontends get every `arc:` prop through one map, `Roon.arc` (`Roon.arc.session`); C++ and terminal frontends read the prop
store as usual.
