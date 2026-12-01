import QtQuick
import Loom

// A dropdown: an outlined button showing the current choice, a DMenu under it with the options.
// options: [{value, label}]; choose(value) when one is picked. `value` is the caller's state.
Item {
    id: root
    property var options: []
    property var value
    property string placeholder: ""
    property real fieldWidth: 220
    signal choose(var value)
    readonly property string shownLabel: {
        for (let i = 0; i < options.length; i++)
            if (options[i].value === value)
                return options[i].label !== undefined ? String(options[i].label) : String(options[i].value);
        return placeholder;
    }
    implicitWidth: fieldWidth
    implicitHeight: Ui.compact ? 44 : 40
    Rectangle {
        anchors.fill: parent
        radius: Theme.radius("xs")
        color: Theme.surfaceContainerHighest
        StateLayer { hovered: mouse.containsMouse; pressed: mouse.pressed }
        StyledText {
            anchors.left: parent.left
            anchors.leftMargin: Ui.spacingM
            anchors.right: arrow.left
            anchors.rightMargin: Ui.spacingXS
            anchors.verticalCenter: parent.verticalCenter
            text: root.shownLabel
        }
        DIcon { id: arrow; anchors.right: parent.right; anchors.rightMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; name: "arrow_drop_down" }
        MouseArea {
            id: mouse
            anchors.fill: parent
            enabled: root.enabled
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: menu.open()
        }
    }
    DMenu {
        id: menu
        parent: root
        y: root.height + 2
        items: root.options.map((o, i) => ({ text: o.label !== undefined ? String(o.label) : String(o.value), action: String(i), checked: o.value === root.value }))
        onTriggered: a => root.choose(root.options[parseInt(a)].value)
    }
    Accessible.role: Accessible.ComboBox
    Accessible.name: shownLabel
}
