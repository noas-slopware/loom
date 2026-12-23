import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Desktop player bar (Elisa-like footer; Roon's transport bar): what plays on the left (cover
// opens Now Playing, title opens the album, every performer a link), transport in the middle
// (previous, play/pause, next, loop, shuffle, mirroring the zone) over a seek slider
// that seeks when released, with times; the signal path light and zone button, volume button (level or "Fixed"), lyrics
// (only when the track has lyrics) and queue on the right. Roon's footer rules: a live radio channel or an audio input
// shows its own title lines, transport buttons follow the zone's flags (Stop for live streams, Skip for skip-only
// streams, a long press on Pause stops), loop and shuffle show as status icons by the times, and with no zones at all
// the bar is only "No audio devices found" and "Audio".
Controls.ToolBar {
    id: bar
    position: Controls.ToolBar.Footer
    property bool queueOpen: false
    property bool lyricsOpen: false
    property alias zoneButton: zoneBtn
    property alias volumeButton: volBtn
    property alias signalButton: spBtn
    signal openNowPlaying
    signal toggleQueue
    signal toggleLyrics
    signal openZones
    signal openVolume
    signal openSignalPath
    signal openZoneMenu

    readonly property var zone: Roon.currentZone
    readonly property var np: Roon.nowPlaying
    readonly property var output: zone.outputs && zone.outputs.length ? zone.outputs[0] : null
    readonly property bool hasTrack: !!np.title
    readonly property real trackLen: Number(np.length) || 0
    readonly property string loopMode: zone.loop || "disabled"
    readonly property string mode: zone.mode || "Track"
    readonly property var channel: mode === "Channel" ? (zone.channel || null) : null
    readonly property var audioInput: mode.indexOf("AudioInput") === 0 ? (zone.audioInput || null) : null
    readonly property bool live: !!channel || !!audioInput
    readonly property bool noZones: (Roon.zones || []).length === 0 && Roon.publicLink === "connected"
    // Title lines per mode (Roon: channel name + subtitle, the audio input's two lines, else the track).
    readonly property string titleText: channel ? (channel.name || "") : audioInput ? (audioInput.twoLine1 || audioInput.oneLine1 || audioInput.displayName || "") : (np.title || "")
    readonly property string subtitleText: channel ? (channel.subtitle || channel.title || "") : audioInput ? (mode === "AudioInputTrack" ? (audioInput.twoLine2 || "") : "") : ""
    // Side columns get what the centre leaves them, equally, so the transport stays centred.
    readonly property real sideWidth: Math.max(Kirigami.Units.gridUnit * 8, (width - leftPadding - rightPadding - centre.implicitWidth) / 2 - Kirigami.Units.largeSpacing)

    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.largeSpacing
    topPadding: Kirigami.Units.smallSpacing
    bottomPadding: Kirigami.Units.smallSpacing

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        // --- left: cover + title / artists ---
        RowLayout {
            Layout.preferredWidth: bar.sideWidth
            Layout.maximumWidth: bar.sideWidth
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                visible: bar.hasTrack || bar.live
                imageKey: bar.channel ? (bar.channel.image || bar.channel.trackImage || "") : bar.audioInput ? (bar.audioInput.image || "") : (bar.np.image || "")
                requestSize: 160
                Kirigami.Icon {
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.smallSpacing
                    visible: bar.live && parent.imageKey === ""
                    source: bar.channel ? "radio" : "audio-input-line"
                    color: Kirigami.Theme.disabledTextColor
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bar.openNowPlaying()
                }
                Controls.ToolTip.visible: ClientOptions.tooltips && coverHover.hovered
                Controls.ToolTip.text: "Now Playing (Ctrl+S)"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                HoverHandler { id: coverHover }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                LinkText {
                    Layout.fillWidth: true
                    text: bar.titleText || (Roon.publicLink === "pairing" ? "Enable Loom in Roon" : Roon.publicLink === "connected" || ArcApi.offline.active ? "Nothing playing" : "Connecting to Roon…")
                    href: !bar.live && bar.hasTrack && Roon.nowPlayingInfo.albumKey ? Router.href("album", Roon.nowPlayingInfo.albumKey) : ""
                    font.weight: Font.DemiBold
                    baseColor: bar.hasTrack ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                }
                CreditLine {
                    id: people
                    Layout.fillWidth: true
                    visible: !bar.live && bar.hasTrack && (Roon.nowPlayingInfo.performedBy || []).length > 0
                    people: bar.hasTrack ? Roon.nowPlayingInfo.performedBy || [] : []
                    secondary: true
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !people.visible && text !== ""
                    text: bar.live ? bar.subtitleText : bar.hasTrack ? bar.np.artist || "" : Roon.publicLink === "pairing" ? "Settings › Extensions › Loom › Enable" : ""
                    color: Kirigami.Theme.disabledTextColor
                    elide: Text.ElideRight
                }
            }
        }

        // --- centre: transport + seek ---
        ColumnLayout {
            id: centre
            Layout.fillWidth: true
            Layout.minimumWidth: transport.implicitWidth
            spacing: 0
            RowLayout {
                id: transport
                Layout.alignment: Qt.AlignHCenter
                spacing: Kirigami.Units.smallSpacing
                Tool {
                    icon.name: "media-skip-backward"
                    text: "Previous (Ctrl+J)"
                    enabled: bar.zone.canPrevious !== false
                    onClicked: Roon.previous()
                }
                Controls.RoundButton {
                    id: playBtn
                    readonly property bool pauses: Ui.zonePauses(bar.zone)
                    icon.name: Ui.zoneLoading(bar.zone) ? "" : pauses ? "media-playback-pause" : "media-playback-start"
                    icon.width: Kirigami.Units.iconSizes.medium
                    icon.height: Kirigami.Units.iconSizes.medium
                    text: pauses ? "Pause" : "Play"
                    display: Controls.AbstractButton.IconOnly
                    highlighted: true
                    flat: false
                    // Roon: Pause follows the zone's pause flag, Play whether there is something to play.
                    enabled: pauses ? bar.zone.canPause !== false : Ui.zonePlayable(bar.zone, Roon.nowPlaying)
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text + " (Space)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    property bool held: false
                    onPressAndHold: if (pauses) { held = true; Roon.stop(); }   // long press on Pause stops
                    onClicked: { if (held) { held = false; return; } Roon.playPause(); }
                    Controls.BusyIndicator {
                        anchors.centerIn: parent
                        width: Math.min(parent.width, parent.height) - Kirigami.Units.smallSpacing
                        height: width
                        visible: Ui.zoneLoading(bar.zone)
                        running: visible
                    }
                }
                // Stop: live streams (a radio channel, an audio input).
                Tool {
                    visible: bar.live
                    icon.name: "media-playback-stop"
                    text: "Stop"
                    onClicked: Roon.stop()
                }
                // A skip-only stream has Skip instead of Next.
                Tool {
                    visible: !!bar.zone.canSkip && bar.zone.canNext === false
                    icon.name: "media-seek-forward"
                    text: "Skip"
                    onClicked: Roon.muse("skip", { zone: Roon.currentZoneId })
                }
                Tool {
                    visible: !(!!bar.zone.canSkip && bar.zone.canNext === false)
                    icon.name: "media-skip-forward"
                    text: "Next (Ctrl+K)"
                    enabled: bar.zone.canNext !== false
                    onClicked: Roon.next()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 34
                Layout.alignment: Qt.AlignHCenter
                spacing: Kirigami.Units.smallSpacing
                // Roon's loop status icon before the elapsed time (Track mode).
                StatusIcon {
                    visible: bar.mode === "Track" && bar.loopMode !== "disabled"
                    source: bar.loopMode === "loop_one" ? "media-repeat-single" : "media-repeat-all"
                    tip: bar.loopMode === "loop_one" ? "Loop one" : "Loop"
                }
                Controls.Label {
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 2.5
                    horizontalAlignment: Text.AlignRight
                    text: bar.hasTrack ? Ui.formatTime(seek.pressed ? seek.value : Roon.position) : ""
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                SeekSlider {
                    id: seek
                    Layout.fillWidth: true
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 14   // the centre column is as wide as its content: a slider without a width collapses
                    from: 0
                    to: Math.max(1, bar.trackLen)
                    enabled: bar.hasTrack && bar.trackLen > 0 && bar.zone.canSeek !== false
                    Binding on value { when: !seek.pressed; value: Roon.position; restoreMode: Binding.RestoreNone }
                    onPressedChanged: if (!pressed && bar.trackLen > 0) Roon.seekMs(Math.round(value * 1000))
                }
                Controls.Label {
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 2.5
                    text: bar.hasTrack && bar.trackLen ? Ui.formatTime(bar.trackLen) : ""
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                // and the shuffle status icon after the duration.
                StatusIcon {
                    visible: bar.mode === "Track" && !!bar.zone.shuffle
                    source: "media-playlist-shuffle"
                    tip: "Shuffle"
                }
            }
        }

        // --- right: zone, volume, lyrics, queue ---
        RowLayout {
            Layout.preferredWidth: bar.sideWidth
            Layout.maximumWidth: bar.sideWidth
            spacing: Kirigami.Units.smallSpacing
            Item { Layout.fillWidth: true }
            // The signal path light with its quality, in front of the zone it describes (nothing while no path is lit).
            SignalDotButton {
                id: spBtn
                visible: clickable || (sp.tone || "off") !== "off"
                showLabel: bar.sideWidth > Kirigami.Units.gridUnit * 20
                onOpenPopup: bar.openSignalPath()
            }
            Controls.ToolButton {
                id: zoneBtn
                readonly property real room: bar.sideWidth - spBtn.width - volBtn.width - lyricsBtn.width - queueBtn.width - Kirigami.Units.smallSpacing * 5
                Layout.maximumWidth: Math.max(Kirigami.Units.gridUnit * 2.5, room)
                icon.name: bar.zone.device === "computer" ? "computer-symbolic" : "loom-speaker-symbolic"
                text: bar.zone.name || "No zone"
                display: room > Kirigami.Units.gridUnit * 6 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                down: pressed
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Zones: " + text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: bar.openZones()
                // Roon's zone menu: right click, or a long press on touch.
                onPressAndHold: bar.openZoneMenu()
                TapHandler { acceptedButtons: Qt.RightButton; onTapped: bar.openZoneMenu() }
            }
            Controls.ToolButton {
                id: volBtn
                visible: !!bar.output
                // Roon's sleep_badge: the sleep timer stops playback at the end of this track.
                Kirigami.Icon {
                    visible: !!bar.zone.sleepPendingAtTrackEnd
                    anchors.top: parent.top
                    anchors.right: parent.right
                    width: Kirigami.Units.iconSizes.small
                    height: width
                    source: "chronometer"
                    color: Kirigami.Theme.highlightColor
                }
                icon.name: Ui.volumeIcon(bar.output)
                text: Ui.volumeText(bar.output)
                display: bar.sideWidth > Kirigami.Units.gridUnit * 16 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Volume " + text + " (Ctrl+Up / Ctrl+Down)"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: bar.openVolume()
            }
            Tool {
                id: lyricsBtn
                visible: bar.hasTrack && Roon.lyrics.available
                icon.name: "view-media-lyrics"
                text: Roon.lyrics.synced ? "Lyrics (real-time)" : "Lyrics"
                checked: bar.lyricsOpen
                onClicked: bar.toggleLyrics()
            }
            Tool {
                id: queueBtn
                icon.name: "view-media-playlist"
                text: "Queue (Ctrl+E)"
                checked: bar.queueOpen
                onClicked: bar.toggleQueue()
            }
        }
    }

    // No zones at all: Roon's footer shows only this (footer.broo:28-43); "Audio" opens the zone picker, which sends
    // you on to Settings > Audio.
    Rectangle {
        parent: bar
        anchors.fill: parent
        visible: bar.noZones
        z: 3
        color: Kirigami.Theme.backgroundColor
        RowLayout {
            anchors.centerIn: parent
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { text: "No audio devices found"; color: Kirigami.Theme.disabledTextColor }
            Controls.Button { icon.name: "loom-speaker-symbolic"; text: "Audio"; onClicked: bar.openZones() }
        }
    }

    component StatusIcon: Kirigami.Icon {
        property string tip
        Layout.preferredWidth: Kirigami.Units.iconSizes.small
        Layout.preferredHeight: Kirigami.Units.iconSizes.small
        color: Kirigami.Theme.disabledTextColor
        HoverHandler { id: sh }
        Controls.ToolTip.visible: ClientOptions.tooltips && sh.hovered
        Controls.ToolTip.text: tip
    }
    component Tool: Controls.ToolButton {
        display: Controls.AbstractButton.IconOnly
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
}
