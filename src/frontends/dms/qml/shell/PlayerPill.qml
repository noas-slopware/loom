import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// dux-music's floating player: the pill is its own progress bar, filled from the circle round the cover to its full
// width. A click outside its buttons opens Now Playing, where the seek bar is. Beside dux-music's buttons it has Roon's
// zone, volume, lyrics and queue. When the title runs short of room they move into the ⋮ menu one by one (`order`); play,
// the zone and ⋮ always stay. Roon's signal path light stands beside the artist and never leaves: only its label does, on
// a short line. `bar` is the PlayerBar it fills.
Item {
    id: root
    property var bar
    readonly property bool hasTrack: !!bar.np.title
    readonly property real length: bar.np.length || 0
    readonly property real ratio: length > 0 ? Math.max(0, Math.min(1, clock.position / length)) : 0
    PlayClock { id: clock; active: root.visible && root.bar.opacity > 0 && (root.Window.window?.visible ?? false); playing: root.bar.playing; length: root.length; travel: (root.width - root.height) * Screen.devicePixelRatio }
    readonly property real coverSize: Style.buttonHeightM - Style.spacingS
    readonly property real inset: (height - coverSize) / 2
    readonly property real corner: Style.fullRadius(width, height)
    readonly property color ink: Style.surfaceText

    readonly property Item art: cover
    readonly property Item zoneAnchor: zoneButton
    readonly property Item volumeAnchor: volumeButton.visible ? volumeButton : menuButton
    readonly property Item signalAnchor: signalLight

    // ---- what fits ------------------------------------------------------------------------------------------------
    readonly property var applies: ({
        shuffle: bar.trackMode && hasTrack, heart: !!Roon.nowPlayingInfo.oid && bar.trackMode, lyrics: hasTrack && !!Roon.lyrics.available,
        volume: !!bar.output, queue: true, previous: !bar.stopShown || bar.zone.canPrevious === true, stop: bar.stopShown, next: true
    })
    readonly property var order: ["shuffle", "heart", "lyrics", "volume", "queue", "previous", "next"]
    readonly property var shown: {
        const step = Style.buttonHeightS + Style.spacingXS;
        const out = Object.assign({}, applies);
        const least = Ui.compact ? 88 : 160;
        const fixed = inset * 2 + coverSize + Style.spacingM * 2 + play.width + step * 2 + Style.spacingM;
        let room = width - fixed - least - Object.keys(out).filter(k => out[k]).length * step;
        for (const k of order) {
            if (room >= 0) break;
            if (out[k]) { out[k] = false; room += step; }
        }
        return out;
    }
    function hidden(k) { return !!applies[k] && !shown[k]; }

    // ---- the fill ---------------------------------------------------------------------------------------------------
    Rectangle {
        visible: root.hasTrack && root.length > 0
        width: height + root.ratio * Math.max(0, root.width - height)
        height: parent.height
        radius: root.corner
        color: Style.blend(root.bar.color, Style.primary, Style.lightSurfaces ? 0.34 : 0.29)
    }
    StyledButton {
        id: open
        anchors.fill: parent
        enabled: root.hasTrack
        radius: root.corner
        Accessible.name: "Open Now Playing"
        onClicked: root.bar.openNowPlaying()
        StateLayer {
            control: open
            cornerRadius: root.corner
            stateColor: root.ink
            tooltipText: Ui.tooltips && title.truncated ? title.text : null
            tooltipSide: "top"
        }
        ContextTap { enabled: !!Roon.nowPlayingInfo.oid; onRequested: (x, y) => Ui.contextMenu("track", Roon.nowPlayingInfo.oid, open, x, y, {}) }
    }
    FocusRing { visible: open.visualFocus; radius: root.corner + Style.focusRingOffset }

    CoverArt {
        id: cover
        x: root.inset
        anchors.verticalCenter: parent.verticalCenter
        width: root.coverSize
        height: width
        circle: true
        opacity: root.bar.artHeld ? 0 : 1
        imageKey: root.bar.np.image || ""
        visible: root.hasTrack
    }
    Column {
        id: lines
        anchors.left: root.hasTrack ? cover.right : parent.left
        anchors.leftMargin: root.hasTrack ? Style.spacingM : Style.spacingXL
        anchors.right: buttons.left
        anchors.rightMargin: Style.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingXXS
        TextSlide {
            id: title
            width: parent.width
            direction: root.bar.slide
            text: root.bar.np.title || (Roon.internalLink === "connected" || ArcApi.offline.active ? "Nothing playing" : "Connecting...")
            font.weight: Style.fontWeightMedium
            color: root.ink
        }
        Row {
            width: parent.width
            visible: people.text !== "" || signalLight.visible
            spacing: Style.spacingS
            TextSlide {
                id: people
                width: Math.min(implicitWidth, parent.width - (signalLight.visible ? signalLight.width + parent.spacing : 0))
                anchors.verticalCenter: parent.verticalCenter
                direction: root.bar.slide
                visible: text !== ""
                readonly property var names: Roon.nowPlayingInfo.performedBy || []
                text: !root.hasTrack ? "" : root.bar.trackMode && names.length ? names.map(p => p.name).join(", ") : root.bar.np.artist || ""
                font.pixelSize: Style.fontSizeSmall
                color: root.ink
            }
            SignalChip {
                id: signalLight
                anchors.verticalCenter: parent.verticalCenter
                visible: root.bar.signalShown
                line: true
                dotOnly: lines.width < 144
                ink: root.ink
                sp: Roon.signalPath || ({})
                onClicked: root.bar.openSignalPath()
            }
        }
    }

    // ---- the buttons ------------------------------------------------------------------------------------------------
    // A disabled button must not let the click through to the pill.
    MouseArea { anchors.fill: buttons; hoverEnabled: false }
    component PillButton: LoomIconButton {
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        buttonSize: Style.buttonHeightS
        iconColor: root.ink
    }
    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: root.inset
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingXS

        TrackHeart { id: heart; visible: root.shown.heart; anchors.verticalCenter: parent.verticalCenter; buttonSize: Style.buttonHeightS; restColor: root.ink }
        PillButton { visible: root.shown.shuffle; iconName: "shuffle"; iconFilled: !!root.bar.zone.shuffle; iconColor: iconFilled ? Style.primary : root.ink; tooltipText: "Shuffle"; onClicked: Roon.setShuffle(!root.bar.zone.shuffle) }
        Item { width: Style.spacingXS; height: 1; visible: !Ui.compact }
        PillButton { visible: root.shown.previous; iconName: "skip_previous"; iconFilled: true; tooltipText: "Previous (Ctrl+J)"; enabled: root.bar.zone.canPrevious !== false; onClicked: root.bar.previous() }
        PlayButton { id: play; bar: root.bar; width: Ui.compact ? 56 : 72; height: 48; anchors.verticalCenter: parent.verticalCenter }
        PillButton { visible: root.shown.stop; iconName: "stop"; iconFilled: true; tooltipText: "Stop"; onClicked: Roon.stop() }
        PillButton {
            visible: root.shown.next
            iconName: root.bar.skipOnly ? "fast_forward" : "skip_next"; iconFilled: true
            tooltipText: root.bar.skipOnly ? "Skip" : "Next (Ctrl+K)"
            enabled: root.bar.zone.canNext !== false || !!root.bar.zone.canSkip
            onClicked: root.bar.next()
        }
        Item { width: Style.spacingXS; height: 1; visible: !Ui.compact }
        PillButton {
            id: zoneButton
            iconName: root.bar.zone.device === "computer" ? "computer" : "speaker"
            tooltipText: root.bar.zone.name || "No zone"
            onClicked: root.bar.openZones()
            ContextTap { onRequested: (x, y) => root.bar.openZoneMenu(x, y) }
        }
        PillButton {
            id: volumeButton
            visible: root.shown.volume
            iconName: root.bar.volumeIcon
            tooltipText: "Volume " + Ui.volumeText(root.bar.output)
            onClicked: root.bar.openVolume()
            // Roon's sleep_badge: the timer will stop playback at the end of this track.
            DIcon { visible: !!root.bar.zone.sleepPendingAtTrackEnd; x: parent.width - width; name: "bedtime"; size: 14; filled: true; color: Style.tertiary }
        }
        PillButton {
            visible: root.shown.lyrics
            iconName: "lyrics"
            iconFilled: root.bar.lyricsOpen
            iconColor: iconFilled ? Style.primary : root.ink
            tooltipText: Roon.lyrics.synced ? "Lyrics (real-time)" : "Lyrics"
            onClicked: root.bar.toggleLyrics()
        }
        PillButton { visible: root.shown.queue; iconName: "queue_music"; iconFilled: root.bar.queueOpen; iconColor: iconFilled ? Style.primary : root.ink; tooltipText: "Queue (Ctrl+E)"; onClicked: root.bar.toggleQueue() }
        PillButton { id: menuButton; iconName: "more_vert"; tooltipText: "More"; onClicked: root.openMenu() }
    }

    function openMenu() {
        const p = menuButton.mapToItem(root, menuButton.width, 0);
        menu.x = p.x - menu.width;
        menu.y = -menu.implicitHeight - Style.spacingS;
        menu.open();
    }
    ActionMenu {
        id: menu
        readonly property var artist: (Roon.nowPlayingInfo.performedBy || []).find(p => !!p.key)
        items: [
            root.hidden("next") ? { text: "Next", icon: "skip_next", action: "next", enabled: root.bar.zone.canNext !== false || !!root.bar.zone.canSkip } : null,
            root.hidden("previous") ? { text: "Previous", icon: "skip_previous", action: "previous", enabled: root.bar.zone.canPrevious !== false } : null,
            root.hidden("queue") ? { text: "Queue", icon: "queue_music", action: "queue" } : null,
            root.hidden("lyrics") ? { text: "Lyrics", icon: "lyrics", action: "lyrics" } : null,
            root.hidden("volume") ? { text: "Volume", icon: root.bar.volumeIcon, action: "volume" } : null,
            signalLight.visible && signalLight.dotOnly ? { text: "Signal path", icon: "graphic_eq", action: "signal", enabled: !!(Roon.signalPath || {}).clickable } : null,
            root.hidden("heart") ? { text: heart.tooltipText, icon: heart.iconName, action: "heart" } : null,
            root.hidden("shuffle") ? { text: "Shuffle", icon: "shuffle", action: "shuffle", toggle: true, checked: !!root.bar.zone.shuffle } : null,
            root.applies.shuffle ? { text: root.bar.zone.loop === "loop_one" ? "Loop one" : root.bar.zone.loop === "loop" ? "Loop" : "Loop off", icon: root.bar.zone.loop === "loop_one" ? "repeat_one" : "repeat", action: "loop", toggle: true, checked: !!root.bar.zone.loop && root.bar.zone.loop !== "disabled" } : null,
            { separator: true },
            Roon.nowPlayingInfo.albumKey ? { text: "Go to album", icon: "album", action: "album" } : null,
            artist ? { text: "Go to artist", icon: "person", action: "artist" } : null,
            Roon.arcMode ? null : { text: "Sleep timer", icon: "bedtime", action: "sleep" },
            Roon.arcMode ? null : { text: "Zone settings", icon: "settings", action: "settings" },
            { text: "MUSE", icon: "tune", action: "muse" }
        ].filter(i => !!i)
        onTriggered: a => {
            const z = root.bar.zone;
            switch (a) {
            case "next": root.bar.next(); break;
            case "previous": root.bar.previous(); break;
            case "queue": root.bar.toggleQueue(); break;
            case "lyrics": root.bar.toggleLyrics(); break;
            case "volume": root.bar.openVolume(); break;
            case "signal": root.bar.openSignalPath(); break;
            case "heart": heart.toggle(); break;
            case "shuffle": Roon.setShuffle(!z.shuffle); break;
            case "loop": root.bar.cycleLoop(); break;
            case "album": root.bar.openAlbum(Roon.nowPlayingInfo.albumKey); break;
            case "artist": root.bar.openArtist(artist.key); break;
            case "sleep": case "settings": root.bar.openZoneDialog(a); break;
            case "muse": root.bar.openDsp(); break;
            }
        }
    }
}
