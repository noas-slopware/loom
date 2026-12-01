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
    readonly property var np: Roon.nowPlaying
    readonly property var output: zone.outputs && zone.outputs.length ? zone.outputs[0] : null
    readonly property bool playing: zone.state === "playing"

    function openVolume() { volumePopup.open(); }
    function openZones() { zonePicker.open(); }
    function openZoneDialog(m) { zoneDialog.mode = m; zoneDialog.open(); }
    function zoneHook(which) { zoneDialog.mode = "settings"; zoneDialog.open(); zoneDialog.hook(which); }
    function openDisplays() { displaysDialog.open(); }
    function displaysShot(what) { if (what === "menu") displaysDialog.shotMenu(); else displaysDialog.shotRename(); }
    function openDsp() { dspDialog.open(); }
    // Screenshot hook: open MUSE on the first filter of this kind.
    function selectDspKind(k) { const it = (Roon.zoneDsp.items || []).find(i => i.kind === k); if (it) dspDialog.pick(it.oid); }
    function dspShot(kind, openAll, y) { dspDialog.peqOpenAll = openAll; selectDspKind(kind); Qt.callLater(() => dspDialog.scrollEditor(y)); }
    function openSignalPath() { signalPopup.openFrom(signalButton); }
    function nudgeVolume(dir) {
        if (output && output.hasVolume) Roon.setVolume(output.id, Math.max(output.min, Math.min(output.max, output.volume + dir * 2)));
    }
    function toggleMute() { if (output) Roon.toggleMute(output.id); }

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
                text: root.np.title || (Roon.publicLink === "pairing" ? "Enable Loom in Roon" : Roon.publicLink === "connected" ? "Nothing playing" : "Connecting to Roon…")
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
        }
    }

    // --- centre: transport + seek --------------------------------------------------------
    Column {
        id: centre
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.compact ? Ui.spacingM + 48 + Ui.spacingS : (parent.height - height) / 2
        width: root.compact ? parent.width - Ui.spacingM * 2 : Math.max(transport.implicitWidth, Math.min(parent.width * 0.38, 560))
        spacing: Ui.spacingXS

        Row {
            id: transport
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Ui.spacingS
            // Roon's signal path dot, where Roon draws it: left of Previous. Grey and dead when
            // nothing plays; otherwise a click opens the stage chain.
            Item {
                id: signalButton
                readonly property var sp: Roon.signalPath || ({})
                readonly property bool live: !!sp.clickable
                width: 40
                height: 40
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.Button
                Accessible.name: "Signal path" + (sp.label ? ": " + sp.label : "")
                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    StateLayer { hovered: signalMouse.containsMouse && signalButton.live; pressed: signalMouse.pressed && signalButton.live }
                }
                SignalDot { anchors.centerIn: parent; tone: signalButton.sp.tone || "off"; size: 24 }
                MouseArea {
                    id: signalMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: signalButton.live ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: if (signalButton.live) signalPopup.openFrom(signalButton)
                }
                Loader {
                    active: !!signalButton.sp.tooltip && signalMouse.containsMouse && !signalMouse.pressed
                    sourceComponent: Item { DTooltip { target: signalButton; text: signalButton.sp.tooltip } }
                }
            }
            DIconButton { icon: "skip_previous"; iconFilled: true; variant: "tonal"; tooltip: "Previous (Ctrl+J)"; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.previous() }
            // M3E: the key action is bigger and wider, and squares off while playing.
            Rectangle {
                id: play
                width: 72
                height: 48
                anchors.verticalCenter: parent.verticalCenter
                radius: playMouse.pressed ? Theme.radius("s") : root.playing ? Theme.radius("l") : height / 2
                color: Theme.primary
                Behavior on radius { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
                DIcon { anchors.centerIn: parent; name: root.playing ? "pause" : "play_arrow"; filled: true; size: 28; color: Theme.onPrimary }
                StateLayer { stateColor: Theme.onPrimary; hovered: playMouse.containsMouse; pressed: playMouse.pressed }
                MouseArea { id: playMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Roon.playPause() }
                Accessible.role: Accessible.Button
                Accessible.name: root.playing ? "Pause" : "Play"
            }
            DIconButton { icon: "skip_next"; iconFilled: true; variant: "tonal"; tooltip: "Next (Ctrl+K)"; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.next() }
            DIconButton {
                id: loopButton
                icon: root.zone.loop === "loop_one" ? "repeat_one" : "repeat"
                iconSize: Ui.iconSizeMedium
                checkable: true
                checked: !!root.zone.loop && root.zone.loop !== "disabled"
                tooltip: root.zone.loop === "loop_one" ? "Loop one" : root.zone.loop === "loop" ? "Loop" : "Loop off"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: Roon.setLoop(root.zone.loop === "disabled" || !root.zone.loop ? "loop" : root.zone.loop === "loop" ? "loop_one" : "disabled")
            }
        }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            StyledText {
                width: 40
                horizontalAlignment: Text.AlignRight
                text: root.np.title ? Ui.formatTime(Roon.position) : ""
                font.pixelSize: Ui.fontSizeSmall
                color: Theme.onSurfaceVariant
                anchors.verticalCenter: parent.verticalCenter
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
                width: 40
                text: root.np.length ? Ui.formatTime(root.np.length) : ""
                font.pixelSize: Ui.fontSizeSmall
                color: Theme.onSurfaceVariant
                anchors.verticalCenter: parent.verticalCenter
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

        DButton {
            id: zoneButton
            variant: "tonal"
            iconName: root.zone.device === "computer" ? "computer" : "speaker"
            text: root.zone.name || "No zone"
            showLabel: root.zoneLabel
            maximumWidth: root.zoneLabel ? root.zoneRoom : -1
            tooltip: root.zoneLabel && width >= implicitWidth ? "" : text
            anchors.verticalCenter: parent.verticalCenter
            onClicked: zonePicker.open()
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
            tooltip: "Queue (Ctrl+E)"
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.toggleQueue()
        }
    }

    // Popups place themselves when they open (the bar's layout is final by then),
    // right-aligned to their button, above the bar; `margins` keeps them inside the window.
    ZonePicker {
        id: zonePicker
        margins: Ui.spacingS
        onAboutToShow: {
            const p = zoneButton.mapToItem(root, zoneButton.width, 0);
            x = p.x - width;
            y = -height - Ui.spacingS;
        }
    }
    VolumePopup {
        id: volumePopup
        margins: Ui.spacingS
        onAboutToShow: {
            const p = volumeButton.mapToItem(root, volumeButton.width, 0);
            x = p.x - width;
            y = -height - Ui.spacingS;
        }
        onOpenZones: { close(); zonePicker.open(); }
        onTransferZone: { close(); zonePicker.openIn("transfer"); }
        onZoneSettings: { close(); zoneDialog.mode = "settings"; zoneDialog.open(); }
        onSleepTimer: { close(); zoneDialog.mode = "sleep"; zoneDialog.open(); }
        onSetLimits: { close(); zoneHook("limits"); }
        onOpenDisplays: { close(); displaysDialog.open(); }
        onOpenDsp: { close(); dspDialog.open(); }
    }
    SignalPathPopup { id: signalPopup }
    ZoneSettingsDialog { id: zoneDialog; parent: Overlay.overlay }
    DisplaysDialog { id: displaysDialog; parent: Overlay.overlay }
    DspDialog { id: dspDialog; parent: Overlay.overlay; onOpenSignalPath: anchor => signalPopup.openFrom(anchor) }
}
