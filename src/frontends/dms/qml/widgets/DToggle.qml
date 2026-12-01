import QtQuick
import Loom

// M3 switch as DMS draws it: 52 x 32 track, handle 16 off / 24 on / 28 pressed,
// moving on the fast-spatial curve; 40 px state layer around the handle, 48 px target.
// toggled(on) asks for the change; `checked` follows only the caller's binding.
Item {
    id: root
    property bool checked: false
    signal toggled(bool on)

    implicitWidth: 52
    implicitHeight: 48
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (enabled && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.toggled(!root.checked); ev.accepted = true; } }
    Rectangle {
        visible: root.activeFocus
        anchors.verticalCenter: parent.verticalCenter
        width: 52 + 6
        height: 32 + 6
        x: -3
        radius: height / 2
        color: "transparent"
        border.width: 2
        border.color: Theme.primary
    }

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: 52
        height: 32
        radius: height / 2
        color: root.checked ? Theme.primary : Theme.surfaceContainerHighest
        border.width: root.checked ? 0 : 2
        border.color: Theme.outline
        Behavior on color { ColorAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }

        Item {
            id: handleSlot
            width: 28
            height: 28
            anchors.verticalCenter: parent.verticalCenter
            x: root.checked ? parent.width - width - 2 : 2
            Behavior on x { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }

            Rectangle {
                // state layer
                anchors.centerIn: parent
                width: 40
                height: 40
                radius: 20
                color: root.checked ? Theme.primary : Theme.onSurface
                opacity: mouse.pressed ? Ui.pressOpacity : mouse.containsMouse ? Ui.hoverOpacity : 0
                Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
            }
            Rectangle {
                anchors.centerIn: parent
                width: mouse.pressed ? 28 : root.checked ? 24 : 16
                height: width
                radius: width / 2
                color: root.checked ? Theme.onPrimary : Theme.outline
                Behavior on width { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
                DIcon {
                    anchors.centerIn: parent
                    visible: root.checked
                    name: "check"
                    size: 16
                    // M3's token is on-primary-container, which only reads on the on-primary
                    // handle in tonal palettes. In DMS's palettes primary_container can sit next to
                    // on_primary (dark: #534053 on #3c2b3d), so the check vanished. primary is the
                    // track, and on_primary is defined as its content colour: a guaranteed pair.
                    color: Theme.primary
                }
            }
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        // Controlled: ask for the change and let the owner's state (a pref, the Core's Library
        // object, the zone) move the switch. Assigning checked here would break that binding,
        // and the switch would stop following the real value.
        onClicked: root.toggled(!root.checked)
    }
}
