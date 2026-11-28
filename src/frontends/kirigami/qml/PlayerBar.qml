import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Desktop player bar (Elisa-like footer; Roon's transport bar): what plays on the left (cover
// opens Now Playing, title opens the album, every performer a link), transport in the middle
// (Roon Radio, previous, play/pause, next, loop, shuffle, mirroring the zone) over a seek slider
// that seeks when released, with times; zone button, volume button (level or "Fixed"), lyrics
// (only when the track has lyrics) and queue on the right.
Controls.ToolBar {
    id: bar
    position: Controls.ToolBar.Footer
    property bool queueOpen: false
    property bool lyricsOpen: false
    property alias zoneButton: zoneBtn
    property alias volumeButton: volBtn
    signal openNowPlaying
    signal toggleQueue
    signal toggleLyrics
    signal openZones
    signal openVolume

    readonly property var zone: Roon.currentZone
    readonly property var np: Roon.nowPlaying
    readonly property var output: zone.outputs && zone.outputs.length ? zone.outputs[0] : null
    readonly property bool hasTrack: !!np.title
    readonly property real trackLen: Number(np.length) || 0
    readonly property string loopMode: zone.loop || "disabled"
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
                visible: bar.hasTrack
                imageKey: bar.np.image || ""
                requestSize: 160
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: bar.openNowPlaying()
                }
                Controls.ToolTip.visible: coverHover.hovered
                Controls.ToolTip.text: "Now Playing (Ctrl+S)"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                HoverHandler { id: coverHover }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                LinkText {
                    Layout.fillWidth: true
                    text: bar.np.title || (Roon.publicLink === "pairing" ? "Enable Loom in Roon" : Roon.publicLink === "connected" ? "Nothing playing" : "Connecting to Roon…")
                    href: bar.hasTrack && Roon.nowPlayingInfo.albumKey ? Router.href("album", Roon.nowPlayingInfo.albumKey) : ""
                    font.weight: Font.DemiBold
                    baseColor: bar.hasTrack ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                }
                CreditLine {
                    id: people
                    Layout.fillWidth: true
                    visible: bar.hasTrack && (Roon.nowPlayingInfo.performedBy || []).length > 0
                    people: bar.hasTrack ? Roon.nowPlayingInfo.performedBy || [] : []
                    secondary: true
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !people.visible && text !== ""
                    text: bar.hasTrack ? bar.np.artist || "" : Roon.publicLink === "pairing" ? "Settings › Extensions › Loom › Enable" : ""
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
                    icon.name: "radio"
                    text: "Roon Radio"
                    checked: !!bar.zone.radio
                    onClicked: Roon.setRadio(!bar.zone.radio)
                }
                Tool {
                    icon.name: "media-skip-backward"
                    text: "Previous (Ctrl+J)"
                    enabled: bar.zone.canPrevious !== false
                    onClicked: Roon.previous()
                }
                Controls.RoundButton {
                    icon.name: Roon.playing ? "media-playback-pause" : "media-playback-start"
                    icon.width: Kirigami.Units.iconSizes.medium
                    icon.height: Kirigami.Units.iconSizes.medium
                    text: Roon.playing ? "Pause" : "Play"
                    display: Controls.AbstractButton.IconOnly
                    highlighted: true
                    flat: false
                    Controls.ToolTip.visible: hovered
                    Controls.ToolTip.text: text + " (Space)"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Roon.playPause()
                }
                Tool {
                    icon.name: "media-skip-forward"
                    text: "Next (Ctrl+K)"
                    enabled: bar.zone.canNext !== false
                    onClicked: Roon.next()
                }
                Tool {
                    icon.name: bar.loopMode === "loop_one" ? "media-repeat-single" : "media-repeat-all"
                    text: bar.loopMode === "loop_one" ? "Loop one" : bar.loopMode === "loop" ? "Loop" : "Loop off"
                    checked: bar.loopMode !== "disabled"
                    onClicked: Roon.setLoop(bar.loopMode === "disabled" ? "loop" : bar.loopMode === "loop" ? "loop_one" : "disabled")
                }
                Tool {
                    icon.name: "media-playlist-shuffle"
                    text: "Shuffle"
                    checked: !!bar.zone.shuffle
                    onClicked: Roon.setShuffle(!bar.zone.shuffle)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 34
                Layout.alignment: Qt.AlignHCenter
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.minimumWidth: Kirigami.Units.gridUnit * 2.5
                    horizontalAlignment: Text.AlignRight
                    text: bar.hasTrack ? Ui.formatTime(seek.pressed ? seek.value : Roon.position) : ""
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Slider {
                    id: seek
                    Layout.fillWidth: true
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
            }
        }

        // --- right: zone, volume, lyrics, queue ---
        RowLayout {
            Layout.preferredWidth: bar.sideWidth
            Layout.maximumWidth: bar.sideWidth
            spacing: Kirigami.Units.smallSpacing
            Item { Layout.fillWidth: true }
            Controls.ToolButton {
                id: zoneBtn
                readonly property real room: bar.sideWidth - volBtn.width - lyricsBtn.width - queueBtn.width - Kirigami.Units.smallSpacing * 4
                Layout.maximumWidth: Math.max(Kirigami.Units.gridUnit * 2.5, room)
                icon.name: bar.zone.device === "computer" ? "computer" : "audio-speakers"
                text: bar.zone.name || "No zone"
                display: room > Kirigami.Units.gridUnit * 6 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                down: pressed
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: "Zones: " + text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: bar.openZones()
            }
            Controls.ToolButton {
                id: volBtn
                visible: !!bar.output
                icon.name: Ui.volumeIcon(bar.output)
                text: Ui.volumeText(bar.output)
                display: bar.sideWidth > Kirigami.Units.gridUnit * 16 ? Controls.AbstractButton.TextBesideIcon : Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: hovered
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

    component Tool: Controls.ToolButton {
        display: Controls.AbstractButton.IconOnly
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
}
