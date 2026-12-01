import QtQuick
import Loom

// M3 checkbox with its label: 18 px box with a 40 px state layer, corner 2. `checked` is the
// caller's state; toggled(on) asks for the change.
Item {
    id: root
    property bool checked: false
    property string text
    property string detail
    property bool tristate: false
    signal toggled(bool on)
    implicitHeight: Math.max(40, labels.implicitHeight + Ui.spacingS)
    implicitWidth: 40 + labels.implicitWidth + Ui.spacingS
    opacity: enabled ? 1 : 0.38
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    Accessible.name: text

    Rectangle {
        id: layer
        width: 40; height: 40; radius: 20
        anchors.verticalCenter: parent.verticalCenter
        color: root.checked ? Theme.primary : Theme.onSurface
        opacity: mouse.pressed ? Ui.pressOpacity : mouse.containsMouse ? Ui.hoverOpacity : 0
    }
    Rectangle {
        anchors.centerIn: layer
        width: 18; height: 18; radius: 2
        color: root.checked ? Theme.primary : "transparent"
        border.width: root.checked ? 0 : 2
        border.color: Theme.onSurfaceVariant
        DIcon { anchors.centerIn: parent; visible: root.checked; name: "check"; size: 16; weight: 600; color: Theme.onPrimary }
    }
    Column {
        id: labels
        anchors.left: layer.right
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        StyledText { width: parent.width; text: root.text; visible: text !== "" }
        StyledText { width: parent.width; text: root.detail; visible: text !== ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.toggled(!root.checked)
    }
}
