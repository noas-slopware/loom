import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// The playing track's marker in every track list (Roon marks it the same way everywhere): three
// bars in the highlight colour, bouncing only while the zone plays and visible; still otherwise.
Item {
    id: root
    property color color: Kirigami.Theme.highlightColor
    readonly property bool running: visible && Roon.playing
    implicitWidth: Kirigami.Units.iconSizes.small + 2
    implicitHeight: Kirigami.Units.iconSizes.small
    Row {
        anchors.centerIn: parent
        spacing: Ui.textGap
        Repeater {
            model: 3
            delegate: Rectangle {
                id: bar
                required property int index
                width: 4
                radius: 1
                anchors.bottom: parent.bottom
                color: root.color
                height: root.implicitHeight * (index === 1 ? 0.9 : 0.55)
                SequentialAnimation on height {
                    running: root.running
                    loops: Animation.Infinite
                    alwaysRunToEnd: false
                    NumberAnimation { to: root.implicitHeight * (bar.index === 1 ? 0.35 : 1.0); duration: 320 + bar.index * 90; easing.type: Easing.InOutSine }
                    NumberAnimation { to: root.implicitHeight * (bar.index === 1 ? 1.0 : 0.3); duration: 300 + bar.index * 70; easing.type: Easing.InOutSine }
                }
            }
        }
    }
}
