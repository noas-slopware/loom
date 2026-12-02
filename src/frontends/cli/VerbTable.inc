// The verb table (included by Verbs.cpp). One verb per line starting with {"noun", "verb", so
// the tracking file can point at its line. Fields: noun, verb, arg spec, call(s), prop (readers),
// columns, load call (readers), parity rows, confirmation text, description.
// Arg spec types are in Verbs.cpp (s i n b j z o e r l O m Z q k).

const Noun kNouns[] = {
    {"bookmark", "List, add, rename, move, delete and open bookmarks (shared with the Roon Core)."},
    {"profile", "List the Roon profiles, switch, create, edit and delete one."},
    {"messages", "Show the Core's messages (the notifications bell)."},
    {"alerts", "Show the running background work and alerts."},
    {"edit", "Change library items: hide, rescan, re-identify, rating, pick, metadata fields."},
    {"playlist", "List, create, rename and delete playlists and playlist folders."},
    {"tag", "List, create, rename and delete tags."},
    {"storage", "Show and change the Core's music folders, browse its disks, add a network share."},
    {"extension", "List the Roon extensions, enable, pair, disable and revoke them."},
    {"backup", "Show backup schedules and status, back up now, find, restore and delete backups."},
    {"audio", "List the audio devices and enable, disable, retry or remove one."},
    {"display", "List the displays (cast devices) and rename, enable or set lyrics on one."},
    {"album", "Show an album page: its facts, tracks and documents."},
    {"artist", "Show an artist page: facts, top tracks, discography, related artists."},
    {"genre", "List the genres and show a genre page."},
    {"work", "Show a composition page."},
    {"mix", "Show a Daily Mix."},
    {"now", "Show who made the playing track."},
    {"home", "Show Home's cards: recents, picks, mixes, stats, recommendations."},
    {"discover", "Show and reload Discover's shelves."},
    {"autocomplete", "What Search suggests while you type."},
    {"share", "Make a share link or open one."},
    {"export", "Export items or the queue and show the running export."},
    {"track", "Show the credits and file info of a track."},
    {"folder", "List the library's folder browser."},
    {"shelf", "List a streaming shelf (TIDAL, Qobuz, KKBOX, nugs)."},
};

const Verb kVerbs[] = {
    // ---- zones, grouping, transfer, zone settings -------------------------------------------------
    {"zone", "pause-all", "", "pauseAllZones", nullptr, nullptr, nullptr, "ZN-10", nullptr, "Pause every zone that is playing."},
    {"zone", "outputs", "", nullptr, "currentZone.outputs", "name,typeText:Type,device,deviceInfo:Info,available:Available,isPrivate:Private,isStandby:Standby,controlType:Volume control", nullptr, "ZN-02 ZN-03 ZN-04 ZN-05 ZN-26 ZN-40 ZN-41 ZN-94", nullptr, "List the outputs of the selected zone with their device lines."},
    {"zone", "group", "zone:Z outputs:O", "group", nullptr, nullptr, nullptr, "ZN-27", nullptr, "Group these outputs into the zone (the zone ends up with exactly these)."},
    {"zone", "ungroup", "zone:Z", "ungroup", nullptr, nullptr, nullptr, "ZN-21", nullptr, "Ungroup the zone."},
    {"zone", "transfer", "zone:Z to:z", "transfer", nullptr, nullptr, nullptr, "ZN-29 ZN-30", nullptr, "Transfer what plays in the zone to another zone."},
    {"zone", "rename", "zone:Z name:r", R"J([["zoneSetting",{"zone":"$zone","key":"name","value":"$name"}]])J", nullptr, nullptr, nullptr, "ZN-32", nullptr, "Rename the zone (an empty name goes back to the default)."},
    {"zone", "rename-output", "output:o name:r", "outputRename", nullptr, nullptr, nullptr, "ZN-06 NP-85", nullptr, "Rename an output (an empty name shows as Unnamed)."},
    {"zone", "icon", "key:s", "zoneIcon", nullptr, nullptr, nullptr, "ZN-33 ZN-34", nullptr, "Set the zone icon (default, bed2, dog, ...)."},
    {"zone", "crossfade", "zone:Z value:i", R"J([["zoneSetting",{"zone":"$zone","key":"crossfade","value":"$value"}]])J", nullptr, nullptr, nullptr, "ZN-36", nullptr, "Crossfade time in seconds (0 to 10)."},
    {"zone", "leveling", "zone:Z value:k(off=0|auto=3|track=1|album=2)", R"J([["zoneSetting",{"zone":"$zone","key":"leveling","value":"$value"}]])J", nullptr, nullptr, nullptr, "ZN-37", nullptr, "Volume leveling mode."},
    {"zone", "leveling-target", "zone:Z lufs:i", R"J([["zoneSetting",{"zone":"$zone","key":"levelingTarget","value":"$lufs"}]])J", nullptr, nullptr, nullptr, "ZN-38", nullptr, "Target volume level, -14 to -25 LUFS."},
    {"zone", "leveling-default", "zone:Z db:i", R"J([["zoneSetting",{"zone":"$zone","key":"levelingDefault","value":"$db"}]])J", nullptr, nullptr, nullptr, "ZN-39", nullptr, "Volume adjustment when loudness is unknown, 0 to -24 dB."},
    {"zone", "settings", "", nullptr, "zoneSettings", "name,crossfade:Crossfade,leveling:Leveling,levelingTarget:Target,levelingDefault:Unknown loudness,sleepOn:Sleep timer,sleepMinutes:Sleep minutes,sleepPendingAtTrackEnd:Stops at track end", nullptr, "ZN-35 ZN-102", nullptr, "Show the settings of the selected zone."},
    {"zone", "standby", "output:o", "standby", nullptr, nullptr, nullptr, "NP-92", nullptr, "Toggle standby of an output."},
    {"zone", "sleep", "zone:Z minutes:i", R"J([["zoneSetting",{"zone":"$zone","key":"sleep","value":"$minutes"}]])J", nullptr, nullptr, nullptr, "NP-101", nullptr, "Set the sleep timer in minutes (0 cancels it)."},
    {"zone", "sleep-status", "", nullptr, "zoneSettings", "sleepOn:Sleep timer,sleepMinutes:Minutes,sleepPendingAtTrackEnd:Playback will stop at the end of this track", nullptr, "NP-102", nullptr, "Show the sleep timer of the selected zone."},
    {"zone", "auto-standby", "endpoint:e seconds:q", R"J([["zoneSetupBegin",{"endpoint":"$endpoint","kind":"autoStandby"}],["@wait",{"prop":"zoneSetup","when":{"setup.loaded":true,"setup.kind":"autoStandby","setup.endpoint":"$endpoint"}}],["zoneSetupAutoStandby",{"seconds":"$seconds"}],["zoneSetupSave",{}]])J", nullptr, nullptr, nullptr, "ZN-42 ZN-46 ZN-47", nullptr, "Auto standby delay of an output in seconds, or never."},
    {"zone", "volume-limits", "endpoint:e hardMin:q hardMax:q soft:q", R"J([["zoneSetupBegin",{"endpoint":"$endpoint","kind":"volumeLimits"}],["@wait",{"prop":"zoneSetup","when":{"setup.loaded":true,"setup.kind":"volumeLimits","setup.endpoint":"$endpoint"}}],["zoneSetupVolumeLimits",{"hardMin":"$hardMin","hardMax":"$hardMax","soft":"$soft"}],["zoneSetupSave",{}]])J", nullptr, nullptr, nullptr, "ZN-43 ZN-48 ZN-49 ZN-50", nullptr, "Safety limits (min, max) and the comfort limit of an output; never keeps the device's own."},
    {"zone", "volume-limits-reset", "endpoint:e", R"J([["zoneSetupBegin",{"endpoint":"$endpoint","kind":"volumeLimits"}],["@wait",{"prop":"zoneSetup","when":{"setup.loaded":true,"setup.kind":"volumeLimits","setup.endpoint":"$endpoint"}}],["zoneSetupVolumeLimitsReset",{}],["zoneSetupSave",{}]])J", nullptr, nullptr, nullptr, "ZN-52", nullptr, "Reset the volume limits of an output to the device's own."},
    {"zone", "setup", "", nullptr, "zoneSetup.endpoints", "name,product:Product,isStandby:Standby,autoSleepEnabled:Auto standby,volumeHardLimitMin:Min,volumeHardLimitMax:Max,volumeSoftLimit:Comfort,minVolume:Device min,maxVolume:Device max", nullptr, "ZN-51 ZN-54", nullptr, "Show the zone's outputs with their limits and products."},

    // ---- volume, queue, radio ---------------------------------------------------------------------
    {"volume", "mute-all", "", R"J([["muteAll",{"on":true}]])J", nullptr, nullptr, nullptr, "NP-90 ZN-132", nullptr, "Mute every output of the zone."},
    {"volume", "unmute-all", "", R"J([["muteAll",{"on":false}]])J", nullptr, nullptr, nullptr, "NP-90 ZN-132", nullptr, "UnMute every output of the zone."},
    {"volume", "outputs", "", nullptr, "currentZone.outputs", "name,volume:Volume,muted:Muted,min:Min,max:Max,softLimit:Comfort,controlType:Control", nullptr, "NP-85 NP-89 NP-91", nullptr, "List the outputs of the zone with their volume."},
    {"queue", "loop", "zone:Z mode:k(off=disabled|all=loop|one=loop_one)", "loop", nullptr, nullptr, nullptr, "NP-59", nullptr, "Loop mode: off, all or one."},
    {"queue", "shuffle", "zone:Z on:b", "shuffle", nullptr, nullptr, nullptr, "NP-60", nullptr, "Shuffle on or off."},
    {"queue", "undo", "zone:Z", "undo", nullptr, nullptr, nullptr, "NP-73 SH-61", nullptr, "Undo the last play (the toast's Undo)."},
    {"queue", "skip", "zone:Z", "skip", nullptr, nullptr, nullptr, "NP-08", nullptr, "Skip, for streams that only skip."},
    {"radio", "library-only", "on:b", "setRadioLibraryOnly", nullptr, nullptr, nullptr, "NP-76", nullptr, "Limit Roon Radio to the library."},
    {"radio", "explicit-filter", "on:b", "setRadioExplicitFilter", nullptr, nullptr, nullptr, "NP-78", nullptr, "Filter explicit content in Roon Radio."},
    {"radio", "thumb", "id:s up:b", "radioThumb", nullptr, nullptr, nullptr, "NP-79 NP-32", nullptr, "Thumbs up (on) or down (off) for a radio recommendation."},
    {"radio", "feedback", "id:s key:s", "radioFeedback", nullptr, nullptr, nullptr, "NP-80", nullptr, "Send a thumbs-down reason for a recommendation."},

    // ---- bookmarks, profiles, messages, alerts ------------------------------------------------------
    {"bookmark", "list", "", nullptr, "bookmarks.items", "id,name,type", nullptr, "SH-41 SH-43 SH-45", nullptr, "List the bookmarks."},
    {"bookmark", "add", "name:s ?page:s ?data:j", R"J([["bookmarkAdd",{"name":"$name","type":"$page","data":"$data"}]])J", nullptr, nullptr, nullptr, "SH-42", nullptr, "Add a bookmark (PAGE is a type like loom:albums)."},
    {"bookmark", "rename", "id:s name:r", "bookmarkRename", nullptr, nullptr, nullptr, "SH-44", nullptr, "Rename a bookmark."},
    {"bookmark", "delete", "ids:l", "bookmarkDelete", nullptr, nullptr, nullptr, "SH-43", nullptr, "Delete bookmarks."},
    {"bookmark", "move", "ids:l", "bookmarkMove", nullptr, nullptr, nullptr, "SH-43", nullptr, "Put the bookmarks in this order."},
    {"bookmark", "open", "id:s", "bookmarkOpen", nullptr, nullptr, nullptr, "SH-41", nullptr, "Open a bookmark in the running Loom window."},
    {"profile", "list", "", nullptr, "profiles", "id,name", nullptr, "SH-46 ST-110", nullptr, "List the profiles."},
    {"profile", "use", "id:s", "profile", nullptr, nullptr, nullptr, "SH-46 ST-110", nullptr, "Switch to a profile."},
    {"profile", "new", "name:s ?birthDate:s", "createProfile", nullptr, nullptr, nullptr, "ST-111", nullptr, "Create a profile (BIRTHDATE as YYYYMMDD)."},
    {"profile", "edit", "oid:s ?opts:m", "editProfile", nullptr, nullptr, nullptr, "ST-112", nullptr, "Edit a profile: JSON with name, birthDate, imagePath, removeImage."},
    {"profile", "delete", "oid:s", "deleteProfile", nullptr, nullptr, nullptr, "ST-113", "This deletes the profile and its history, ratings and tags.", "Delete a profile."},
    {"messages", "list", "", nullptr, "coreMessages.items", "oid,status,isNew:New,notification.title:Title,notification.body:Text,notification.actionLabel:Action", nullptr, "SH-40 SH-69 SH-70", nullptr, "Show the Core's messages."},
    {"alerts", "list", "", nullptr, "alerts.items", "kind,severity,title,text,complete", nullptr, "SH-39 SH-59 SH-64 SH-66", nullptr, "Show the running background work and alerts."},

    // ---- history and Listen Later ----------------------------------------------------------------------
    {"history", "delete", "plays:l", "historyDelete", nullptr, nullptr, nullptr, "HM-77 HM-78", "This removes the plays from your history.", "Delete plays (the playOid of `history --json` rows)."},
    {"history", "move", "profile:s plays:l", "historyMove", nullptr, nullptr, nullptr, "HM-77 HM-79", nullptr, "Move plays to another profile (its oid)."},
    {"listen-later", "mark-unplayed", "", "listenLaterMarkAllUnplayed", nullptr, nullptr, nullptr, "HM-61", nullptr, "Mark all as unplayed."},
    {"listen-later", "clear-played", "", "listenLaterClearPlayed", nullptr, nullptr, nullptr, "HM-62", nullptr, "Clear all played."},
    {"listen-later", "remove", "itemOid:s ?kind:s ?oid:s ?title:r", "removeListenLater", nullptr, nullptr, nullptr, "HM-68", nullptr, "Take an item out of Listen Later (its listenLaterOid)."},
    {"listen-later", "threshold", "key:k(duration|percent) value:n", "listenLaterThreshold", nullptr, nullptr, nullptr, "HM-66 ST-31", nullptr, "When an item counts as played: after duration seconds or percent (0 to 1)."},
    {"listen-later", "prefs", "", nullptr, "listenLaterPrefs", "duration:Seconds,percent:Percent", nullptr, "HM-66 HM-67", nullptr, "Show when Listen Later items are marked as played."},
#include "VerbTable2.inc"
#include "VerbTable3.inc"
#include "VerbTable4.inc"
#include "VerbTable5.inc"
};
