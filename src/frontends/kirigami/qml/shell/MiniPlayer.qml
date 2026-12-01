import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Phone mini player above the bottom tab bar (Elisa mobile): a thin progress line, cover,
// title / artist, play/pause and next. Tapping it opens the full-screen Now Playing.
Controls.ToolBar {
    id: bar
    position: Controls.ToolBar.Footer
    signal openNowPlaying
    readonly property var np: Roon.nowPlaying
    readonly property bool hasTrack: !!np.title
    readonly property real trackLen: Number(np.length) || 0

    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.smallSpacing
    topPadding: Kirigami.Units.smallSpacing
    bottomPadding: Kirigami.Units.smallSpacing

    Rectangle {
        parent: bar
        anchors.top: parent.top
        anchors.left: parent.left
        height: 2
        width: bar.trackLen > 0 ? parent.width * Math.min(1, Math.max(0, Roon.position / bar.trackLen)) : 0
        color: Kirigami.Theme.highlightColor
        z: 2
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing
        // The tap area has no implicit height of its own: without a preferred one the bar is only as
        // tall as its two buttons, which on some styles (Plasma Mobile) is less than the cover and
        // cuts the artist line off under the tab bar.
        MouseArea {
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
                    imageKey: bar.np.image || ""
                    requestSize: 120
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: bar.np.title || (Roon.publicLink === "connected" ? "Nothing playing" : "Connecting to Roon…")
                        elide: Text.ElideRight
                        font.weight: Font.DemiBold
                        color: bar.hasTrack ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: bar.hasTrack ? bar.np.artist || "" : ""
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
        Controls.ToolButton {
            icon.name: Roon.playing ? "media-playback-pause" : "media-playback-start"
            text: Roon.playing ? "Pause" : "Play"
            display: Controls.AbstractButton.IconOnly
            onClicked: Roon.playPause()
        }
        Controls.ToolButton {
            icon.name: "media-skip-forward"
            text: "Next"
            display: Controls.AbstractButton.IconOnly
            enabled: Roon.currentZone.canNext !== false
            onClicked: Roon.next()
        }
    }
}
