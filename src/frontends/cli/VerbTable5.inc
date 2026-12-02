// Pass 2 verbs (same format as VerbTable.inc). Every line starts with {"noun", "verb", so the tracking file can point at it.

    // ---- Settings > Audio and Displays ------------------------------------------------------------------------------
    {"audio", "rename-zone", "zoneOid:s name:r", "renameAudioZone", nullptr, nullptr, nullptr, "ZN-100", nullptr, "Rename the zone of an audio device (zoneOid is the device row's `zoneOid` in `loom audio list --json`)."},
    {"display", "mode", "oid:s mode:k(now|stop|start|manual)", "setDisplayMode", nullptr, nullptr, nullptr, "ZN-123 ZN-124", nullptr, "Display now / Stop display / Start on playback / Don't start on playback (for the selected zone)."},
    {"display", "active", "oid:s active:b", "setDisplayActive", nullptr, nullptr, nullptr, "ZN-123", nullptr, "Show the selected zone on a display, or stop it."},

    // ---- item menus, playlists -------------------------------------------------------------------------------------------
    {"item", "action", "kind:s oid:s action:s ?args:j", "itemAction", nullptr, nullptr, nullptr, "ED-003 ED-009", nullptr, "Do what an item menu entry does: ACTION is addLibrary, favorite, unfavorite, ban, unban, listenLater, removeListenLater, fileInfo, removeFromPlaylist (ARGS {\"item\": playlist item oid}), ... (`item menu` shows the entries and their calls)."},
    {"item", "report-junk", "oid:s", "reportJunk", nullptr, nullptr, nullptr, "ED-029", nullptr, "Report Junk Content (an album)."},
    {"playlist", "move", "oid:s folder:u", R"J([["movePlaylist",{"oid":"$oid","folderId":"$folder"}]])J", nullptr, nullptr, nullptr, "ED-030 LB-102", nullptr, "Move a playlist into a folder (FOLDER is a folder id, or root)."},
    {"playlist", "copy", "oid:s folder:u ?name:r", R"J([["copyPlaylistToFolder",{"oid":"$oid","folder":"$folder","name":"$name"}]])J", nullptr, nullptr, nullptr, "ED-031 LB-102", nullptr, "Copy a playlist into a folder (Copy here), optionally under another name."},

    {"playlist", "folder-rename", "folderId:s name:r", R"J([["renamePlaylistFolder",{"folderId":"$folderId","name":"$name"}],["@result",{"prop":"callResult","match":{"call":"renamePlaylistFolder"},"ok":"ok","text":"text","say":"Renamed the folder."}]])J", nullptr, nullptr, nullptr, "LB-98", nullptr, "Rename a playlist folder (the id column of `playlist folders`)."},

    {"artist", "show-all-essentials", "", "essentialsShowAll", nullptr, nullptr, nullptr, "ST-20", nullptr, "Settings: Show Essentials for all artists (the ones you hid come back)."},
    {"artist", "hidden-essentials", "", nullptr, "artistExtras.essentialsHiddenCount", "", "essentialsHiddenCount", "ST-20", nullptr, "How many artists have Essentials hidden."},

    // ---- Core connection, alerts -------------------------------------------------------------------------------------------
    {"alerts", "toasts", "", nullptr, "alerts.toasts", "text,textKey,sender,type,sticky", nullptr, "SH-63", nullptr, "The toasts of the last minutes (streaming playlist sync problems, service limits, playback errors)."},
    {"alerts", "snooze", "", "alertsSnooze", nullptr, nullptr, nullptr, "SH-67", nullptr, "Remind me later: snooze the stale background work alert."},
    {"core", "mismatch", "", nullptr, "coreVersionMismatch", "active,coreName,reason,serverBranchLabel:Core is running,localBranchLabel:This client,screen,updateNowVisible:Update now,retryNowVisible:Retry now", nullptr, "SH-74 SH-75", nullptr, "Why the Core refuses this client (incompatible versions, legacy, time for an upgrade), and whether Update now / Retry now are offered."},
    {"core", "version-check", "", "coreVersionCheck", nullptr, nullptr, nullptr, "SH-75", nullptr, "Retry now: check the Core's update state again."},
    {"core", "version-update", "", "coreVersionUpdate", nullptr, nullptr, nullptr, "SH-75", nullptr, "Update now: download and install the Core's update (or relaunch it when it is ready)."},

    // ---- Live Radio pages ---------------------------------------------------------------------------------------------------
    {"radio", "recent", "", nullptr, "model:list:recentradio", "title,subtitle,key", R"J([["loadList",{"name":"recentradio"}]])J", "SV-50 SV-60", nullptr, "Recently played stations."},
    {"radio", "local", "radius:i ?languages:l", nullptr, "model:list:localradio", "title,subtitle,key", R"J([["loadList",{"name":"localradio","radius":"$radius","languages":"$languages"}]])J", "SV-51 SV-57 SV-56", nullptr, "Local stations within RADIUS miles or kilometers (25, 50, 100, 250, 500), optionally in these languages."},
    {"radio", "popular", "?languages:l", nullptr, "model:list:liveradio", "title,subtitle,key", R"J([["loadList",{"name":"liveradio","ordering":"popular","languages":"$languages"}]])J", "SV-53 SV-55 SV-56", nullptr, "Popular stations, optionally in these languages."},
    {"radio", "library", "", nullptr, "model:list:myliveradio", "title,subtitle,key", R"J([["loadList",{"name":"myliveradio"}]])J", "SV-61", nullptr, "My Live Radio (the stations in your library)."},
    {"radio", "languages", "?radius:i", nullptr, "liveRadio.languages", "", R"J([["liveRadioLanguages",{"radius":"$radius"}]])J", "SV-56", nullptr, "The languages and regions the pickers of Live Radio offer."},
    {"radio", "category", "key:s", nullptr, "radioCategory", "name,description,locations,stationsTitle", "radioCategoryOpen", "SV-65", nullptr, "Show a Live Radio category page.", "radioCategoryClose"},
    {"radio", "category-stations", "key:s ?ordering:k(popular|location)", nullptr, "model:list:radiocategorystations", "title,subtitle,key", R"J([["loadList",{"name":"radiocategorystations","category":"$key","ordering":"$ordering"}]])J", "SV-65 SV-55", nullptr, "The stations of a category, by popularity or location."},
    {"radio", "stream-play", "oid:s", "radioStreamPlay", nullptr, nullptr, nullptr, "SV-68", nullptr, "Play one stream of a station (the oid column of `radio station --json`)."},
    {"radio", "stream-default", "oid:s", "radioStreamDefault", nullptr, nullptr, nullptr, "SV-68", nullptr, "Make a stream the station's default."},

    // ---- volume ---------------------------------------------------------------------------------------------------------
    {"volume", "step", "output:o dir:k(up|down) ?limit:k(soft=softlimit|hard=hardlimit)", "volumeStep", nullptr, nullptr, nullptr, "NP-88", nullptr, "One press of the + or - button of an output (stops at the comfort limit with soft, at the device maximum with hard)."},

    // ---- Settings: storage, scrobbling ------------------------------------------------------------------------------------
    {"storage", "new-folder", "drive:s entry:s name:r", "storageNewFolder", nullptr, nullptr, nullptr, "ST-60", nullptr, "Make a folder on the Core's disk (DRIVE and ENTRY are the oids of `storage drives` / `storage ls`)."},
    {"profile", "scrobble-radio", "service:k(lastfm|listenbrainz) on:b", "profileScrobbleRadio", nullptr, nullptr, nullptr, "ST-73", nullptr, "Scrobble tracks from Live Radio (the selected profile's Last.fm or ListenBrainz)."},
