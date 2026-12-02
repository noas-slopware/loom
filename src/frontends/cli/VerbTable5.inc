// Pass 2 verbs (same format as VerbTable.inc). Every line starts with {"noun", "verb", so the tracking file can point at it.

    // ---- Settings > Audio and Displays ------------------------------------------------------------------------------
    {"audio", "rename-zone", "zoneOid:s name:r", "renameAudioZone", nullptr, nullptr, nullptr, "ZN-100", nullptr, "Rename the zone of an audio device (zoneOid is the device row's `zoneOid` in `loom audio list --json`)."},
    {"display", "mode", "oid:s mode:k(now|stop|start|manual)", "setDisplayMode", nullptr, nullptr, nullptr, "ZN-123 ZN-124", nullptr, "Display now / Stop display / Start on playback / Don't start on playback (for the selected zone)."},
    {"display", "active", "oid:s active:b", "setDisplayActive", nullptr, nullptr, nullptr, "ZN-123", nullptr, "Show the selected zone on a display, or stop it."},
