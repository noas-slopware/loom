import QtQuick
import QtQuick.Controls.Basic
import Loom

// Now-playing toolbar (M3E toolbar pattern as a DMS card): what plays on the left,
// transport with the wavy seek bar in the middle, zone + volume + queue on the right.
// Same controls as Roon's footer (docs/roon-app-reference.md), arranged for DMS/M3E.
Rectangle {
    id: root
    property bool queueOpen: false
    property bool lyricsOpen: false
    signal toggleQueue
    signal toggleLyrics
    signal openNowPlaying
    signal openZoneSettings
    signal openAlbum(string key)
    signal openArtist(string key)

    readonly property var zone: Roon.currentZone
    readonly property var npRaw: Roon.nowPlaying
    // Roon's footer modes: a live radio channel shows the station, an audio input its own lines.
    readonly property string mode: zone.mode || "Track"
    readonly property var channel: zone.channel || ({})
    readonly property var audioInput: zone.audioInput || ({})
    readonly property var np: mode === "Channel" && channel.name ? Object.assign({}, npRaw, { title: channel.name, artist: channel.subtitle || channel.title || "", image: channel.image || npRaw.image })
                            : mode.indexOf("AudioInput") === 0 && (audioInput.twoLine1 || audioInput.oneLine1) ? Object.assign({}, npRaw, { title: audioInput.twoLine1 || audioInput.oneLine1, artist: audioInput.twoLine2 || "", image: audioInput.image || npRaw.image })
                            : npRaw
    readonly property bool trackMode: mode === "Track" || mode === ""
    readonly property var output: zone.outputs && zone.outputs.length ? zone.outputs[0] : null
    readonly property bool playing: zone.state === "playing"
    // Loom ARC streams from far away: while a track is still loading, the play button shows it.
    readonly property bool loading: Roon.arcMode && zone.state === "loading"
    // Roon's transport (brooexposure Zone): Pause shows while playing or loading, enabled by IsPauseAllowed; otherwise
    // Play, enabled whenever there is something to play (play_sensitivity), not by IsPlayAllowed, which lands after the
    // state and greyed Play out for a moment on every pause.
    readonly property bool pauses: zone.state === "playing" || zone.state === "loading"
    readonly property bool playable: mode === "Channel" ? !!zone.channel : mode === "AudioInputTrack" ? !!zone.audioInput
                                   : mode === "AudioInputChannel" ? false : !!npRaw.title
    readonly property bool signalShown: !!np.title && ((Roon.signalPath || ({})).tone || "off") !== "off"
    readonly property bool noZones: (Roon.zones || []).length === 0 && Roon.internalLink === "connected"
    signal openAudioSettings

    function openVolume() { volumePopup.open(); }
    // Loom ARC plays on this machine: its outputs are what there is to choose.
    function openZones() { if (Roon.arcMode) outputPicker.open(); else zonePicker.open(); }
    function openZoneDialog(m) { zoneDialog.mode = m; zoneDialog.open(); }
    // Screenshot hooks (group B): the zone dialogs and the bar's popups.
    function hookB(which) {
        if (which === "group") zonePicker.openIn("group");
        else if (which === "transfer") zonePicker.openIn("transfer");
        else if (which === "zonemenu") root.openZoneMenu(zoneButton.width / 2, 0);
        else if (which === "osd") osd.show("volume");
        else if (which === "toast") snackbar.show("Playing 12 tracks", "Undo", () => Roon.muse("undo", { zone: Roon.currentZoneId }), false, 6000);
        else if (which === "nag") zoneDialog.openNag();
    }
    function zoneHook(which) { if (which !== "advanced") { zoneDialog.mode = "settings"; zoneDialog.open(); } zoneDialog.hook(which); }
    function groupHook(which) { if (which === "why") groupDlg.showWhy(); else groupDlg.showInfo(); }
    function openDisplays() { displaysDialog.open(); }
    function displaysShot(what) { if (what === "menu") displaysDialog.shotMenu(); else displaysDialog.shotRename(); }
    function openDsp() { if (Roon.arcMode) Window.window.navigate("muse", {}); else dspDialog.open(); }
    // Screenshot hook: open MUSE on the first filter of this kind.
    function selectDspKind(k) { const it = (Roon.zoneDsp.items || []).find(i => i.kind === k); if (it) dspDialog.pick(it.oid); }
    function dspShot(kind, openAll, y) { dspDialog.peqOpenAll = openAll; selectDspKind(kind); Qt.callLater(() => dspDialog.scrollEditor(y)); }
    function openSignalPath() { signalPopup.openFrom(root.compact ? signalCompact : signalWide); }
    // Ctrl+Up / Ctrl+Down: Roon's + / - (volumeStep, the comfort limit first) on every endpoint, then the OSD.
    function nudgeVolume(dir) {
        for (const o of (zone.outputs || []))
            if (o.hasVolume || o.controlType === "Incremental")
                Roon.muse("volumeStep", { output: o.id, dir: dir > 0 ? "up" : "down", limit: o.softLimit !== undefined && o.softLimit < o.max && (dir < 0 || (o.volume || 0) < o.softLimit) ? "softlimit" : "hardlimit" });
        osd.show(dir > 0 ? "up" : "down");
    }
    function toggleMute() { if (output) { Roon.toggleMute(output.id); osd.show(output.muted ? "unmuted" : "muted"); } }

    // Compact windows stack the bar: what plays and the zone / volume / queue buttons on top,
    // then the transport, then the seek bar.
    readonly property bool compact: Ui.compact
    height: compact ? 156 : 96
    radius: Theme.radius("xl")
    color: Theme.surfaceContainerHigh

    // --- left: art + title/artist (click opens Now Playing) ---------------------------
    Item {
        id: left
        anchors.left: parent.left
        anchors.leftMargin: Ui.spacingM
        y: root.compact ? Ui.spacingM : (parent.height - height) / 2
        // Up to the transport, never under it.
        width: root.compact ? Math.max(0, root.width - right.width - Ui.spacingM * 3) : Math.min(360, root.rightRoom)
        height: root.compact ? 48 : 72

        CoverArt {
            id: art
            width: root.compact ? 48 : 72
            height: width
            imageKey: root.np.image || ""
            radius: Theme.radius("l")
            visible: !!root.np.title
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.openNowPlaying()
            }
        }
        Column {
            anchors.left: art.visible ? art.right : parent.left
            anchors.leftMargin: art.visible ? Ui.spacingM : Ui.spacingS
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            // Title opens its album; each artist opens their page (Roon's links).
            LinkText {
                width: Math.min(implicitWidth, parent.width)
                text: root.np.title || (Roon.publicLink === "pairing" ? "Enable Loom in Roon" : Roon.publicLink === "connected" || ArcApi.offline.active ? "Nothing playing" : "Connecting...")
                font.pixelSize: Ui.fontSizeLarge
                font.weight: Ui.fontWeightMedium
                linkEnabled: !!Roon.nowPlayingInfo.albumKey
                color: !root.np.title ? Theme.onSurfaceVariant : hovered ? Theme.primary : Theme.onSurface
                readonly property bool hovered: font.underline
                onActivated: root.openAlbum(Roon.nowPlayingInfo.albumKey)
            }
            // The artist lines belong to the title: none while connecting or with nothing playing
            // (the cached track's artist under "Nothing playing" read as a mismatch).
            CreditLine {
                id: people
                width: parent.width
                visible: !!root.np.title && (Roon.nowPlayingInfo.performedBy || []).length > 0
                people: root.np.title ? Roon.nowPlayingInfo.performedBy || [] : []
                fontSize: Ui.fontSizeMedium
                nameColor: Theme.onSurfaceVariant
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                maximumLineCount: 1
                onOpenArtist: key => root.openArtist(key)
            }
            StyledText {
                width: parent.width
                visible: !people.visible && text !== ""
                text: root.np.title ? root.np.artist || "" : Roon.publicLink === "pairing" ? "Settings › Extensions › Loom › Enable" : ""
                color: Theme.onSurfaceVariant
            }
            // Roon's signal path light with its quality label, beside what plays (grey and dead
            // with nothing playing; otherwise a click opens the stage chain).
            SignalChip {
                id: signalWide
                visible: !root.compact && root.signalShown
                sp: Roon.signalPath || ({})
                onClicked: signalPopup.openFrom(signalWide)
            }
        }
    }

    // --- centre: transport + seek --------------------------------------------------------
    Column {
        id: centre
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.compact ? Ui.spacingM + 48 + Ui.spacingS : (parent.height - height) / 2
        width: root.compact ? parent.width - Ui.spacingM * 2 : Math.max(transport.implicitWidth, Math.min(parent.width * 0.38, 560))
        spacing: Ui.spacingXS

        // Play sits exactly in the middle of the bar (and of the seek bar under it); Previous on its left, Stop and
        // Next on its right. Loop is in the queue pane's header, as in Roon (shell/QueuePane.qml).
        Item {
            id: transport
            width: parent.width
            height: 48
            implicitWidth: play.width + 2 * (Ui.spacingS + Math.max(before.width, after.width))
            Row {
                id: before
                anchors.right: play.left
                anchors.rightMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingS
                // Each button follows the zone's flags (canPrevious, canPause, canNext, canSkip; Play: something to play).
                DIconButton { icon: "skip_previous"; iconFilled: true; variant: "tonal"; tooltip: "Previous	Ctrl+J"; enabled: root.zone.canPrevious !== false; onClicked: Roon.previous() }
            }
            // M3E: the key action is bigger and wider, and squares off while playing. A long press on
            // Pause stops the zone (Roon's footer).
            Rectangle {
                id: play
                readonly property bool can: root.pauses ? root.zone.canPause !== false : root.playable
                width: 72
                height: 48
                anchors.centerIn: parent
                radius: playMouse.pressed ? Theme.radius("s") : root.pauses ? Theme.radius("l") : height / 2
                color: can ? Theme.primary : Theme.withAlpha(Theme.onSurface, 0.12)
                Behavior on radius { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
                BusyIndicator { anchors.centerIn: parent; width: 32; height: 32; running: root.loading; visible: running; palette.dark: Theme.onPrimary }
                DIcon { visible: !root.loading; anchors.centerIn: parent; name: root.pauses ? "pause" : "play_arrow"; filled: true; size: 28; color: play.can ? Theme.onPrimary : Theme.withAlpha(Theme.onSurface, 0.38) }
                StateLayer { stateColor: Theme.onPrimary; hovered: playMouse.containsMouse; pressed: playMouse.pressed }
                MouseArea {
                    id: playMouse
                    property bool held: false
                    anchors.fill: parent
                    enabled: play.can
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    pressAndHoldInterval: 700
                    onPressed: held = false
                    onPressAndHold: if (root.pauses) { held = true; Roon.stop(); }
                    onClicked: if (!held) Roon.playPause()
                }
                Loader { active: playMouse.containsMouse && !playMouse.pressed; sourceComponent: Item { DTooltip { target: play; text: (root.pauses ? "Pause" : "Play") + "	Spacebar" } } }
                Accessible.role: Accessible.Button
                Accessible.name: root.pauses ? "Pause" : "Play"
            }
            Row {
                id: after
                anchors.left: play.right
                anchors.leftMargin: Ui.spacingS
                anchors.verticalCenter: parent.verticalCenter
                spacing: Ui.spacingS
                // Roon's Stop: live streams and radio channels (no pause), and audio inputs.
                DIconButton {
                    visible: root.mode === "Channel" || root.mode.indexOf("AudioInput") === 0 || (root.playing && root.zone.canPause === false)
                    icon: "stop"; iconFilled: true; variant: "tonal"; tooltip: "Stop"
                    onClicked: Roon.stop()
                }
                // Next; a skip-only stream has Skip instead; with neither, a dead placeholder keeps the layout.
                DIconButton {
                    readonly property bool skipOnly: root.zone.canNext === false && !!root.zone.canSkip
                    icon: skipOnly ? "fast_forward" : "skip_next"; iconFilled: true; variant: "tonal"
                    tooltip: skipOnly ? "Skip" : "Next	Ctrl+K"
                    enabled: root.zone.canNext !== false || !!root.zone.canSkip
                    onClicked: skipOnly ? Roon.muse("skip", { zone: Roon.currentZoneId }) : Roon.next()
                }
            }
        }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            // Roon's small loop / shuffle status icons beside the times (Track mode).
            StyledText {
                id: elapsed
                width: 40
                horizontalAlignment: Text.AlignRight
                text: root.np.title ? Ui.formatTime(Roon.position) : ""
                font.pixelSize: Ui.fontSizeSmall
                color: Theme.onSurfaceVariant
                anchors.verticalCenter: parent.verticalCenter
                DIcon {
                    visible: root.trackMode && !!root.zone.loop && root.zone.loop !== "disabled"
                    x: elapsed.width - elapsed.contentWidth - width - 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: root.zone.loop === "loop_one" ? "repeat_one" : "repeat"
                    size: 14
                    color: Theme.onSurfaceVariant
                }
            }
            DSeekbar {
                width: parent.width - 2 * (40 + Ui.spacingS)
                length: root.np.length || 0
                position: Roon.position
                playing: root.playing
                waveform: Roon.waveform
                anchors.verticalCenter: parent.verticalCenter
                onSeekRequested: s => Roon.seek(s)
            }
            StyledText {
                id: duration
                width: 40
                text: root.np.length ? Ui.formatTime(root.np.length) : ""
                font.pixelSize: Ui.fontSizeSmall
                color: Theme.onSurfaceVariant
                anchors.verticalCenter: parent.verticalCenter
                DIcon {
                    visible: root.trackMode && !!root.zone.shuffle
                    x: duration.contentWidth + 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: "shuffle"
                    size: 14
                    color: Theme.onSurfaceVariant
                }
            }
        }
    }

    // --- right: zone, volume, lyrics, queue ------------------------------------------------
    // Every slot keeps its place: the lyrics and volume buttons are reserved (invisible and
    // off) when they don't apply, and the volume label has a fixed width, so the zone button
    // never moves on a track change or a volume step. The cluster gets what the centred
    // transport leaves it; when that is tight the volume and then the zone lose their labels
    // (the zone name elides first).
    readonly property real rightRoom: Math.max(0, (width - centre.width) / 2 - Ui.spacingM - Ui.spacingL)
    readonly property real fixedRight: 40 + 40 + right.spacing * 3
    readonly property bool volumeLabel: !compact && fixedRight + volumeFull.implicitWidth + zoneFull.implicitWidth <= rightRoom
    readonly property real zoneRoom: rightRoom - fixedRight - (volumeLabel ? volumeFull.implicitWidth : 40)
    readonly property bool zoneLabel: !compact && zoneRoom >= 112
    TextMetrics { id: volumeMetrics; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium; font.weight: Ui.fontWeightMedium
                  text: root.output && root.output.volumeType === "db" ? "−88.5 dB" : "Fixed" }
    // Unplaced copies, only to measure the labelled widths.
    DButton { id: volumeFull; visible: false; variant: "text"; iconName: "volume_up"; text: "x"; labelWidth: Math.ceil(volumeMetrics.advanceWidth) + 2 }
    DButton { id: zoneFull; visible: false; variant: "tonal"; iconName: "speaker"; text: zoneButton.text }

    Row {
        id: right
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingM
        y: root.compact ? Ui.spacingM + (48 - height) / 2 : (parent.height - height) / 2
        spacing: root.compact ? 0 : Ui.spacingS

        SignalChip {
            id: signalCompact
            visible: root.compact && root.signalShown
            dotOnly: true
            sp: Roon.signalPath || ({})
            anchors.verticalCenter: parent.verticalCenter
            onClicked: signalPopup.openFrom(signalCompact)
        }
        DButton {
            id: zoneButton
            variant: "tonal"
            iconName: root.zone.device === "computer" ? "computer" : "speaker"
            text: root.zone.name || "No zone"
            showLabel: root.zoneLabel
            maximumWidth: root.zoneLabel ? root.zoneRoom : -1
            tooltip: root.zoneLabel && width >= implicitWidth ? "" : text
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.openZones()
            ContextTap { onRequested: (x, y) => root.openZoneMenu(x, y) }
        }
        DButton {
            id: volumeButton
            readonly property bool applies: !!root.output
            opacity: applies ? 1 : 0
            enabled: applies
            variant: "text"
            iconName: !root.output || !root.output.hasVolume ? "volume_up" : root.output.muted ? "volume_off"
                    : (root.output.volume - root.output.min) / Math.max(1, root.output.max - root.output.min) < 0.34 ? "volume_mute"
                    : (root.output.volume - root.output.min) / Math.max(1, root.output.max - root.output.min) < 0.67 ? "volume_down" : "volume_up"
            text: Ui.volumeText(root.output)
            labelWidth: volumeFull.labelWidth
            showLabel: root.volumeLabel
            tooltip: root.volumeLabel ? "Volume" : "Volume " + text
            anchors.verticalCenter: parent.verticalCenter
            onClicked: volumePopup.open()
            // Roon's sleep_badge: the timer will stop playback at the end of this track.
            Rectangle {
                visible: !!root.zone.sleepPendingAtTrackEnd
                width: 16; height: 16; radius: 8
                x: 22; y: 2
                color: root.color
                Rectangle {
                    anchors.centerIn: parent
                    width: 12; height: 12; radius: 6
                    color: Theme.tertiary
                    DIcon { anchors.centerIn: parent; name: "bedtime"; size: 10; filled: true; color: Theme.onTertiary }
                }
            }
        }
        // Roon shows a lyrics button when the track has lyrics, with a clock badge
        // for real-time (synced) lyrics.
        Item {
            id: lyricsSlot
            readonly property bool applies: !!root.np.title && Roon.lyrics.available
            width: 40
            height: 40
            anchors.verticalCenter: parent.verticalCenter
            opacity: applies ? 1 : 0
            enabled: applies
            DIconButton {
                anchors.fill: parent
                icon: "lyrics"
                variant: root.lyricsOpen ? "filled" : "standard"
                iconFilled: root.lyricsOpen
                tooltip: Roon.lyrics.synced ? "Lyrics (real-time)" : "Lyrics"
                onClicked: root.toggleLyrics()
            }
            // M3 badge in the button's top-right corner, ringed in the bar's colour so it
            // reads apart from the glyph it touches; it stays inside the 40 px button.
            Rectangle {
                visible: Roon.lyrics.synced
                width: 16
                height: 16
                radius: 8
                x: parent.width - width
                y: 0
                color: root.color   // a cut-out ring
                Rectangle {
                    anchors.centerIn: parent
                    width: 12
                    height: 12
                    radius: 6
                    color: Theme.tertiary
                    DIcon { anchors.centerIn: parent; name: "schedule"; size: 10; filled: true; color: Theme.onTertiary }
                }
            }
        }
        DIconButton {
            icon: "queue_music"
            variant: root.queueOpen ? "filled" : "standard"
            iconFilled: root.queueOpen
            tooltip: "Queue	Ctrl+E"
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.toggleQueue()
        }
    }

    // Popups place themselves when they open (the bar's layout is final by then),
    // right-aligned to their button, above the bar; `margins` keeps them inside the window.
    GroupZonesDialog { id: groupDlg }
    TransferZoneDialog { id: transferDlg }
    ZonePicker {
        onOpenAudioSettings: root.openAudioSettings()
        onGroupRequested: z => groupDlg.begin(z)
        onTransferRequested: z => transferDlg.begin(z)
        id: zonePicker
        margins: sheet ? 0 : Ui.spacingS   // the phone sheet is full width
        onAboutToShow: {
            const p = zoneButton.mapToItem(root, zoneButton.width, 0);
            x = p.x - width;
            y = -height - Ui.spacingS;
        }
    }
    ArcOutputPicker {
        id: outputPicker
        margins: sheet ? 0 : Ui.spacingS
        onAboutToShow: {
            const p = zoneButton.mapToItem(root, zoneButton.width, 0);
            x = p.x - width;
            bottomY = -Ui.spacingS;
            y = bottomY - height;
        }
    }
    VolumePopup {
        id: volumePopup
        margins: sheet ? 0 : Ui.spacingS   // the phone sheet is full width
        onAboutToShow: {
            const p = volumeButton.mapToItem(root, volumeButton.width, 0);
            x = p.x - width;
            y = -height - Ui.spacingS;
        }
        onOpenZones: { close(); root.openZones(); }
        onTransferZone: { close(); zonePicker.openIn("transfer"); }
        onZoneSettings: { close(); zoneDialog.mode = "settings"; zoneDialog.open(); }
        onSleepTimer: { close(); zoneDialog.mode = "sleep"; zoneDialog.open(); }
        onSetLimits: { close(); zoneDialog.openNag(); }
        onOpenDisplays: { close(); displaysDialog.open(); }
        onOpenDsp: { close(); root.openDsp(); }
    }
    SignalPathPopup { id: signalPopup }

    // Roon's zone menu (popup_zone_menu) on the zone button's right-click / long-press: Transfer zone,
    // Zone settings, Device setup (one endpoint: its setup; several: "Choose a zone"), MUSE.
    function openZoneMenu(x, y) {
        const p = zoneButton.mapToItem(root, x, y);
        zoneMenu.x = Math.min(p.x, root.width - zoneMenu.width);
        zoneMenu.y = p.y - zoneMenu.implicitHeight - Ui.spacingXS;
        zoneMenu.open();
    }
    DMenu {
        id: zoneMenu
        items: Roon.arcMode ? [{ text: "Outputs", icon: "speaker", action: "outputs" }, { text: "MUSE", icon: "graphic_eq", action: "muse" }] : [
            { text: "Transfer zone", icon: "swap_horiz", action: "transfer", enabled: (Roon.zones || []).length > 1 && root.mode.indexOf("AudioInput") !== 0 },
            { text: "Zone settings", icon: "settings", action: "settings" },
            { text: "Device setup", icon: "tune", action: "device", enabled: (Roon.zoneSetup.endpoints || []).length > 0 },
            { text: "MUSE", icon: "graphic_eq", action: "muse" }
        ]
        onTriggered: a => {
            if (a === "transfer") zonePicker.openIn("transfer");
            else if (a === "settings") root.openZoneDialog("settings");
            else if (a === "device") zoneDialog.deviceSetup();
            else if (a === "outputs") root.openZones();
            else if (a === "muse") root.openDsp();
        }
    }

    // No zone at all (Roon's footer): "No audio devices found" and the Audio button.
    Rectangle {
        visible: root.noZones
        anchors.fill: parent
        radius: root.radius
        color: root.color
        MouseArea { anchors.fill: parent }
        Row {
            anchors.centerIn: parent
            spacing: Ui.spacingL
            StyledText { text: "No audio devices found"; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            DButton { variant: "tonal"; iconName: "speaker"; text: "Audio"; anchors.verticalCenter: parent.verticalCenter; onClicked: root.openZones() }
        }
    }

    // Roon's volume OSD (volume_feedback_panel) after a volume key or mute.
    VolumeOsd { id: osd; zone: root.zone }
    // The app's one snackbar (Main.qml): Roon's play toast and every other message show there (shell/ShellA.qml),
    // one at a time. The radio bar below moves up while it shows.
    property Item snackbar: null
    // Roon Radio's "Coming up in <n> seconds" bar and its popups, above the bar (not over a phone's queue).
    signal openQueuePane
    RadioAlerts {
        id: barAlerts
        comingUp: true
        suppressBar: Ui.compact && root.queueOpen
        width: Math.min(420, root.width)
        anchors.right: parent.right
        y: -height - Ui.spacingM - (root.snackbar && root.snackbar.visible ? root.snackbar.height + Ui.spacingS : 0)
        onOpenQueue: root.openQueuePane()
    }
    ZoneSettingsDialog { id: zoneDialog; parent: Overlay.overlay }
    DisplaysDialog { id: displaysDialog; parent: Overlay.overlay }
    DspDialog { id: dspDialog; parent: Overlay.overlay; onOpenSignalPath: anchor => signalPopup.openFrom(anchor) }
}
