import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// A thin progress bar drawn from Kirigami.Theme colours (the Breeze mobile ProgressBar logs a TypeError
// per instance, so nothing uses Controls.ProgressBar). `indeterminate` slides a chunk while visible, and
// nothing runs when the bar is hidden or determinate.
Item {
    id: root
    property real from: 0
    property real to: 1
    property real value: 0
    property bool indeterminate: false
    readonly property real fraction: to > from ? Math.max(0, Math.min(1, (value - from) / (to - from))) : 0

    implicitWidth: Kirigami.Units.gridUnit * 8
    implicitHeight: Kirigami.Units.smallSpacing * 1.5
    Accessible.role: Accessible.ProgressBar
    Accessible.name: indeterminate ? "In progress" : Math.round(fraction * 100) + " percent"

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: Qt.alpha(Kirigami.Theme.textColor, 0.15)
        clip: true
        Rectangle {
            visible: !root.indeterminate
            width: track.width * root.fraction
            height: track.height
            radius: track.radius
            color: Kirigami.Theme.highlightColor
        }
        Rectangle {
            id: chunk
            visible: root.indeterminate && root.visible
            width: track.width * 0.3
            height: track.height
            radius: track.radius
            color: Kirigami.Theme.highlightColor
            SequentialAnimation on x {
                running: chunk.visible
                loops: Animation.Infinite
                NumberAnimation { from: -chunk.width; to: track.width; duration: 1400; easing.type: Easing.InOutQuad }
            }
        }
    }
}
