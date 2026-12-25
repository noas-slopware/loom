import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Phone mini player above the bottom tab bar (Roon's phone footer, Elisa mobile look): a thin progress line, cover,
// title / subtitle (a radio channel or an audio input shows its own lines), then play / pause (a long press on Pause
// stops), Stop for live streams, Next, the zone button and the volume button (with the sleep badge while the sleep
// timer ends this track). Tapping the text opens the full-screen Now Playing. With no zones it is Roon's "No audio
// devices found" with "Audio".
Controls.ToolBar {
    id: bar
    position: Controls.ToolBar.Footer
    signal openNowPlaying
    signal openZones(Item anchor)
    signal openVolume(Item anchor)
    readonly property var np: Roon.nowPlaying
    readonly property var zone: Roon.currentZone || ({})
    readonly property bool hasTrack: !!np.title
    readonly property real trackLen: Number(np.length) || 0
    readonly property string mode: zone.mode || "Track"
    readonly property var channel: mode === "Channel" ? (zone.channel || null) : null
    readonly property var audioInput: mode.indexOf("AudioInput") === 0 ? (zone.audioInput || null) : null
    readonly property bool live: !!channel || !!audioInput
    readonly property bool noZones: (Roon.zones || []).length === 0 && Roon.internalLink === "connected"
    readonly property var output: (zone.outputs || [])[0] || null

    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.smallSpacing
    topPadding: Kirigami.Units.smallSpacing
    bottomPadding: Kirigami.Units.smallSpacing

    Rectangle {
        parent: bar
        anchors.top: parent.top
        anchors.left: parent.left
        height: 2
        width: !bar.live && bar.trackLen > 0 ? parent.width * Math.min(1, Math.max(0, Roon.position / bar.trackLen)) : 0
        color: Kirigami.Theme.highlightColor
        z: 2
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing
        // No zones: only Roon's sentence and "Audio" (the zone picker, which leads on to Settings > Audio).
        Controls.Label {
            visible: bar.noZones
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
            verticalAlignment: Text.AlignVCenter
            text: "No audio devices found"
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Button {
            visible: bar.noZones
            icon.name: "loom-speaker-symbolic"
            text: "Audio"
            onClicked: bar.openZones(this)
        }
        // The tap area has no implicit height of its own: without a preferred one the bar is only as
        // tall as its two buttons, which on some styles (Plasma Mobile) is less than the cover and
        // cuts the artist line off under the tab bar.
        MouseArea {
            visible: !bar.noZones
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
            onClicked: bar.openNowPlaying()
            RowLayout {
                anchors.fill: parent
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
                    imageKey: bar.channel ? (bar.channel.image || bar.channel.trackImage || "") : bar.audioInput ? (bar.audioInput.image || "") : (bar.np.image || "")
                    requestSize: 120
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: bar.channel ? (bar.channel.name || "")
                            : bar.audioInput ? (bar.audioInput.twoLine1 || bar.audioInput.displayName || "")
                            : (bar.np.title || (Roon.internalLink === "connected" ? "Nothing playing" : "Connecting to Roon…"))
                        elide: Text.ElideRight
                        font.weight: Font.DemiBold
                        color: bar.hasTrack || bar.live ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: bar.channel ? (bar.channel.subtitle || bar.channel.title || "")
                            : bar.audioInput ? (bar.mode === "AudioInputTrack" ? (bar.audioInput.twoLine2 || "") : "")
                            : bar.hasTrack ? bar.np.artist || "" : ""
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
        Tool {
            id: playBtn
            visible: !bar.noZones
            readonly property bool pauses: Ui.zonePauses(bar.zone)
            icon.name: Ui.zoneLoading(bar.zone) ? "" : pauses ? "media-playback-pause" : "media-playback-start"
            text: pauses ? "Pause" : "Play"
            enabled: pauses ? bar.zone.canPause !== false : Ui.zonePlayable(bar.zone, Roon.nowPlaying)
            property bool held: false
            onPressAndHold: if (pauses) { held = true; Roon.stop(); }   // Roon: a long press on Pause stops
            onClicked: { if (held) { held = false; return; } Roon.playPause(); }
            Controls.BusyIndicator {
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height) - Kirigami.Units.smallSpacing
                height: width
                visible: Ui.zoneLoading(bar.zone)
                running: visible
            }
        }
        Tool {
            visible: !bar.noZones && bar.live
            icon.name: "media-playback-stop"
            text: "Stop"
            onClicked: Roon.stop()
        }
        Tool {
            visible: !bar.noZones && !bar.live
            icon.name: "media-skip-forward"
            text: "Next"
            enabled: bar.zone.canNext !== false
            onClicked: Roon.next()
        }
        Tool {
            id: zoneBtn
            visible: !bar.noZones
            icon.name: "loom-speaker-symbolic"
            text: "Zones: " + (bar.zone.name || "")
            onClicked: bar.openZones(zoneBtn)
        }
        Tool {
            id: volBtn
            visible: !bar.noZones && !!bar.output
            icon.name: Ui.volumeIcon(bar.output)
            text: "Volume " + Ui.volumeText(bar.output)
            onClicked: bar.openVolume(volBtn)
            Kirigami.Icon {
                visible: !!bar.zone.sleepPendingAtTrackEnd
                anchors.top: parent.top
                anchors.right: parent.right
                width: Kirigami.Units.iconSizes.small
                height: width
                source: "chronometer"
                color: Kirigami.Theme.highlightColor
            }
        }
    }

    component Tool: Controls.ToolButton {
        display: Controls.AbstractButton.IconOnly
        // 44 px touch targets.
        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5
        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.5
        Accessible.name: text
    }
}
