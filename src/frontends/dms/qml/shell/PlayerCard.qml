import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The player as a card under the page (Settings > Appearance > Player): what plays on the left, transport with the seek
// bar in the middle, zone, volume, lyrics and queue on the right, like Roon's footer. `bar` is the PlayerBar it fills.
Item {
    id: root
    property var bar
    property bool covered: false
    readonly property bool compact: Ui.compact
    readonly property color color: bar.color
    readonly property Item art: art
    readonly property Item zoneAnchor: zoneButton
    readonly property Item volumeAnchor: volumeButton
    readonly property Item signalAnchor: compact ? signalCompact : signalWide

    // --- left: art + title/artist (click opens Now Playing) ---------------------------
    Item {
        id: left
        anchors.left: parent.left
        anchors.leftMargin: Style.spacingM
        y: root.compact ? Style.spacingM : (parent.height - height) / 2
        // Up to the transport, never under it.
        width: root.compact ? Math.max(0, root.width - right.width - Style.spacingM * 3) : Math.min(360, root.rightRoom)
        height: root.compact ? 48 : 72

        CoverArt {
            id: art
            width: root.compact ? 48 : 72
            height: width
            imageKey: root.bar.np.image || ""
            radius: Style.cornerRadiusL
            visible: !!root.bar.np.title
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.bar.openNowPlaying()
            }
        }
        Column {
            anchors.left: art.visible ? art.right : parent.left
            anchors.leftMargin: art.visible ? Style.spacingM : Style.spacingS
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            // Title opens its album; each artist opens their page (Roon's links).
            LinkText {
                width: Math.min(implicitWidth, parent.width)
                text: root.bar.np.title || (Roon.internalLink === "connected" || ArcApi.offline.active ? "Nothing playing" : "Connecting...")
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
                linkEnabled: !!Roon.nowPlayingInfo.albumKey
                color: !root.bar.np.title ? Style.onSurfaceVariant : hovered ? Style.primary : Style.onSurface
                readonly property bool hovered: font.underline
                onActivated: root.bar.openAlbum(Roon.nowPlayingInfo.albumKey)
            }
            // The artist lines belong to the title: none while connecting or with nothing playing
            // (the cached track's artist under "Nothing playing" read as a mismatch).
            CreditLine {
                id: people
                width: parent.width
                visible: !!root.bar.np.title && (Roon.nowPlayingInfo.performedBy || []).length > 0
                people: root.bar.np.title ? Roon.nowPlayingInfo.performedBy || [] : []
                fontSize: Style.fontSizeMedium
                nameColor: Style.onSurfaceVariant
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                maximumLineCount: 1
                onOpenArtist: key => root.bar.openArtist(key)
            }
            LineText {
                width: parent.width
                visible: !people.visible && text !== ""
                text: root.bar.np.title ? root.bar.np.artist || "" : ""
                color: Style.onSurfaceVariant
            }
            // Roon's signal path light with its quality label, beside what plays (grey and dead
            // with nothing playing; otherwise a click opens the stage chain).
            SignalChip {
                id: signalWide
                visible: !root.compact && root.bar.signalShown
                sp: Roon.signalPath || ({})
                onClicked: root.bar.openSignalPath()
            }
        }
    }

    // --- centre: transport + seek --------------------------------------------------------
    Column {
        id: centre
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.compact ? Style.spacingM + 48 + Style.spacingS : (parent.height - height) / 2
        width: root.compact ? parent.width - Style.spacingM * 2 : Math.max(transport.implicitWidth, Math.min(parent.width * 0.38, 560))
        spacing: Style.spacingXS

        // Play sits exactly in the middle of the bar (and of the seek bar under it); Previous on its left, Stop and
        // Next on its right. Loop is in the queue pane's header, as in Roon (shell/QueuePane.qml).
        Item {
            id: transport
            width: parent.width
            height: 48
            implicitWidth: play.width + 2 * (Style.spacingS + Math.max(before.width, after.width))
            Row {
                id: before
                anchors.right: play.left
                anchors.rightMargin: Style.spacingS
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingS
                // Each button follows the zone's flags (canPrevious, canPause, canNext, canSkip; Play: something to play).
                LoomIconButton { iconName: "skip_previous"; iconFilled: true; variant: "tonal"; tooltipText: "Previous (Ctrl+J)"; enabled: root.bar.zone.canPrevious !== false; onClicked: root.bar.previous() }
            }
            PlayButton {
                id: play
                bar: root.bar
                width: 72
                height: 48
                anchors.centerIn: parent
            }
            Row {
                id: after
                anchors.left: play.right
                anchors.leftMargin: Style.spacingS
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingS
                // Roon's Stop: live streams and radio channels (no pause), and audio inputs.
                LoomIconButton {
                    visible: root.bar.stopShown
                    iconName: "stop"; iconFilled: true; variant: "tonal"; tooltipText: "Stop"
                    onClicked: Roon.stop()
                }
                // Next; a skip-only stream has Skip instead; with neither, a dead placeholder keeps the layout.
                LoomIconButton {
                    iconName: root.bar.skipOnly ? "fast_forward" : "skip_next"; iconFilled: true; variant: "tonal"
                    tooltipText: root.bar.skipOnly ? "Skip" : "Next (Ctrl+K)"
                    enabled: root.bar.zone.canNext !== false || !!root.bar.zone.canSkip
                    onClicked: root.bar.skipOnly ? Roon.muse("skip", { zone: Roon.currentZoneId }) : Roon.next()
                }
            }
        }
        Row {
            width: parent.width
            spacing: Style.spacingS
            // Roon's small loop / shuffle status icons beside the times (Track mode).
            LineText {
                id: elapsed
                width: 40
                horizontalAlignment: Text.AlignRight
                text: root.bar.np.title ? Ui.formatTime(Roon.position) : ""
                font.pixelSize: Style.fontSizeSmall
                color: Style.onSurfaceVariant
                anchors.verticalCenter: parent.verticalCenter
                DIcon {
                    visible: root.bar.trackMode && !!root.bar.zone.loop && root.bar.zone.loop !== "disabled"
                    x: elapsed.width - elapsed.contentWidth - width - 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: root.bar.zone.loop === "loop_one" ? "repeat_one" : "repeat"
                    size: 14
                    color: Style.onSurfaceVariant
                }
            }
            DSeekbar {
                width: parent.width - 2 * (40 + Style.spacingS)
                length: root.bar.np.length || 0
                position: Roon.position
                playing: root.bar.playing
                shown: !root.covered
                waveform: Roon.waveform
                anchors.verticalCenter: parent.verticalCenter
                onSeekRequested: s => Roon.seek(s)
            }
            LineText {
                id: duration
                width: 40
                text: root.bar.np.length ? Ui.formatTime(root.bar.np.length) : ""
                font.pixelSize: Style.fontSizeSmall
                color: Style.onSurfaceVariant
                anchors.verticalCenter: parent.verticalCenter
                DIcon {
                    visible: root.bar.trackMode && !!root.bar.zone.shuffle
                    x: duration.contentWidth + 2
                    anchors.verticalCenter: parent.verticalCenter
                    name: "shuffle"
                    size: 14
                    color: Style.onSurfaceVariant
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
    readonly property real rightRoom: Math.max(0, (width - centre.width) / 2 - Style.spacingM - Style.spacingL)
    readonly property real fixedRight: 40 + 40 + right.spacing * 3
    readonly property bool volumeLabel: !compact && fixedRight + volumeFull.implicitWidth + zoneFull.implicitWidth <= rightRoom
    readonly property real zoneRoom: rightRoom - fixedRight - (volumeLabel ? volumeFull.implicitWidth : 40)
    readonly property bool zoneLabel: !compact && zoneRoom >= 112
    readonly property string widestVolume: root.bar.output && root.bar.output.volumeType === "db" ? "−88.5 dB" : "Fixed"
    // Unplaced copies, only to measure the labelled widths.
    LoomButton { id: volumeFull; visible: false; variant: "text"; iconName: "volume_up"; text: root.widestVolume }
    LoomButton { id: zoneFull; visible: false; variant: "tonal"; iconName: "speaker"; text: root.bar.zone.name || "No zone" }

    Row {
        id: right
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingM
        y: root.compact ? Style.spacingM + (48 - height) / 2 : (parent.height - height) / 2
        spacing: root.compact ? 0 : Style.spacingS

        SignalChip {
            id: signalCompact
            visible: root.compact && root.bar.signalShown
            dotOnly: true
            sp: Roon.signalPath || ({})
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.bar.openSignalPath()
        }
        LoomButton {
            id: zoneButton
            Accessible.name: root.bar.zone.name || "No zone"
            variant: "tonal"
            iconName: root.bar.zone.device === "computer" ? "computer" : "speaker"
            text: root.zoneLabel ? (root.bar.zone.name || "No zone") : ""
            maximumWidth: root.zoneLabel ? root.zoneRoom : buttonHeight
            tooltipText: root.zoneLabel && zoneFull.implicitWidth <= root.zoneRoom ? "" : (root.bar.zone.name || "No zone")
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.bar.openZones()
            ContextTap { onRequested: (x, y) => root.bar.openZoneMenu(x, y) }
        }
        LoomButton {
            id: volumeButton
            Accessible.name: Ui.volumeText(root.bar.output)
            readonly property bool applies: !!root.bar.output
            opacity: applies ? 1 : 0
            enabled: applies
            variant: "text"
            iconName: root.bar.volumeIcon
            text: root.volumeLabel ? Ui.volumeText(root.bar.output) : ""
            reserveText: root.volumeLabel ? root.widestVolume : ""
            tooltipText: root.volumeLabel ? "Volume" : "Volume " + (Ui.volumeText(root.bar.output))
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.bar.openVolume()
            // Roon's sleep_badge: the timer will stop playback at the end of this track.
            Rectangle {
                visible: !!root.bar.zone.sleepPendingAtTrackEnd
                width: 16; height: 16; radius: 8
                x: 22; y: 2
                color: root.color
                Rectangle {
                    anchors.centerIn: parent
                    width: 12; height: 12; radius: 6
                    color: Style.tertiary
                    DIcon { anchors.centerIn: parent; name: "bedtime"; size: 10; filled: true; color: Theme.onTertiary }
                }
            }
        }
        // Roon shows a lyrics button when the track has lyrics, with a clock badge
        // for real-time (synced) lyrics.
        Item {
            id: lyricsSlot
            readonly property bool applies: !!root.bar.np.title && Roon.lyrics.available
            width: 40
            height: 40
            anchors.verticalCenter: parent.verticalCenter
            opacity: applies ? 1 : 0
            enabled: applies
            LoomIconButton {
                anchors.fill: parent
                iconName: "lyrics"
                variant: root.bar.lyricsOpen ? "filled" : "standard"
                iconFilled: root.bar.lyricsOpen
                tooltipText: Roon.lyrics.synced ? "Lyrics (real-time)" : "Lyrics"
                onClicked: root.bar.toggleLyrics()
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
                    color: Style.tertiary
                    DIcon { anchors.centerIn: parent; name: "schedule"; size: 10; filled: true; color: Theme.onTertiary }
                }
            }
        }
        LoomIconButton {
            iconName: "queue_music"
            variant: root.bar.queueOpen ? "filled" : "standard"
            iconFilled: root.bar.queueOpen
            tooltipText: "Queue (Ctrl+E)"
            anchors.verticalCenter: parent.verticalCenter
            onClicked: root.bar.toggleQueue()
        }
    }
}
