import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// M3 checkbox with its label: 18 px box with a 40 px state layer, corner 2. `checked` is the
// caller's state; toggled(on) asks for the change.
Item {
    id: root
    property bool checked: false
    property string text
    property string detail
    property bool tristate: false
    signal toggled(bool on)
    implicitHeight: Math.max(40, labels.implicitHeight + Style.spacingS)
    implicitWidth: 40 + labels.implicitWidth + Style.spacingS
    opacity: enabled ? 1 : 0.38
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    Accessible.name: text

    Rectangle {
        id: layer
        width: 40; height: 40; radius: 20
        anchors.verticalCenter: parent.verticalCenter
        color: root.checked ? Style.primary : Style.onSurface
        opacity: mouse.pressed ? Style.stateLayerPressed : mouse.containsMouse ? Style.stateLayerHover : 0
    }
    Rectangle {
        anchors.centerIn: layer
        width: 18; height: 18; radius: 2
        color: root.checked ? Style.primary : "transparent"
        border.width: root.checked ? 0 : 2
        border.color: Style.onSurfaceVariant
        DIcon { anchors.centerIn: parent; visible: root.checked; name: "check"; size: 16; weight: 600; color: Style.onPrimary }
    }
    Column {
        id: labels
        anchors.left: layer.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        LineText { width: parent.width; text: root.text; visible: text !== "" }
        LineText { width: parent.width; text: root.detail; visible: text !== ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled(!root.checked)
    }
}
