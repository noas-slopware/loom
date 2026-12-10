import QtQuick
import Loom

// M3 chip. Roon's Focus chips are "input" chips (filled, with ×); its heart and
// tag toggles are icon-only filter chips.
Rectangle {
    id: root
    property string text
    property string iconName
    property bool selected: false
    property bool removable: false
    property string trailingIconName   // a dropdown chip's arrow_drop_down
    signal clicked
    signal removed

    implicitHeight: 32
    implicitWidth: row.implicitWidth + (text ? Ui.spacingM * 2 : Ui.spacingS * 2)
    radius: Theme.radius("s")
    color: selected ? Theme.secondaryContainer : "transparent"
    border.width: selected ? 0 : 1
    border.color: Theme.outlineVariant
    // Keyboard: Tab reaches it, Enter and Space press it, a ring shows where it is.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (enabled && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.clicked(); ev.accepted = true; } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Ui.spacingS
        DIcon {
            visible: root.iconName !== ""
            name: root.iconName
            size: 18
            filled: root.selected
            color: root.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
            anchors.verticalCenter: parent.verticalCenter
        }
        StyledText {
            visible: root.text !== ""
            text: root.text
            font.weight: Ui.fontWeightMedium
            color: root.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
            anchors.verticalCenter: parent.verticalCenter
        }
        DIcon {
            visible: root.trailingIconName !== ""
            name: root.trailingIconName
            size: 18
            color: root.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
            anchors.verticalCenter: parent.verticalCenter
        }
        DIcon {
            visible: root.removable
            name: "close"
            size: 18
            color: Theme.onSecondaryContainer
            anchors.verticalCenter: parent.verticalCenter
            MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: root.removed() }
        }
    }
    StateLayer { stateColor: Theme.onSurfaceVariant; hovered: mouse.containsMouse; pressed: mouse.pressed; focused: root.activeFocus }
    Rectangle {
        visible: root.activeFocus
        anchors.fill: parent
        anchors.margins: -3
        radius: root.radius + 3
        color: "transparent"
        border.width: 2
        border.color: Theme.primary
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        z: -1
        // Touch: on compact windows the hit area grows to 44 px each way, the look stays.
        anchors.topMargin: Ui.compact ? Math.min(0, (44 - root.height) / 2) : 0
        anchors.bottomMargin: anchors.topMargin
        anchors.leftMargin: Ui.compact ? Math.min(0, (44 - root.width) / 2) : 0
        anchors.rightMargin: anchors.leftMargin
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
