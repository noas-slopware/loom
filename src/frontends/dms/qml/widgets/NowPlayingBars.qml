import QtQuick
import Loom
import qs.DCommon.Common

// The playing track's marker in track lists (Roon marks it the same way everywhere):
// three rounded bars in the accent colour. They bounce while the zone plays and rest
// still when paused; no animation runs otherwise.
Item {
    id: root
    property color color: Style.primary
    readonly property bool running: visible && Roon.playing
    implicitWidth: 18
    implicitHeight: 16
    Row {
        anchors.centerIn: parent
        spacing: 2
        Repeater {
            model: 3
            delegate: Rectangle {
                id: bar
                required property int index
                width: 4
                radius: 2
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
