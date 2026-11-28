import QtQuick
import Loom

// Roon's "Play now ▾" as an M3 Expressive split button, sized like DMS's
// DSplitButton (S): height 40, leading padding 16/12, 2 px gap, trailing
// 13 + 22 + 13, outer corners full, inner corners 4 at rest, 12 on hover,
// press or while the menu is open (DMS activeInnerRadius M).
Item {
    id: root
    property string text
    property string iconName
    property var menuItems: []      // [{ text, icon, action }]
    signal clicked
    signal menuTriggered(string action)

    implicitHeight: Ui.buttonHeightS
    implicitWidth: lead.width + 2 + trail.width

    component Morph: NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial }

    Rectangle {
        id: lead
        height: parent.height
        width: leadRow.implicitWidth + 16 + 12
        color: Theme.primary
        topLeftRadius: height / 2
        bottomLeftRadius: height / 2
        topRightRadius: leadMouse.pressed ? Theme.radius("m") : Theme.radius("xs")   // press only: hover doesn't reshape
        bottomRightRadius: topRightRadius
        Behavior on topRightRadius { Morph {} }
        Row {
            id: leadRow
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: Ui.spacingS
            DIcon { name: root.iconName; size: Ui.iconSizeMedium; filled: true; color: Theme.onPrimary; anchors.verticalCenter: parent.verticalCenter }
            StyledText { text: root.text; color: Theme.onPrimary; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
        }
        StateLayer { stateColor: Theme.onPrimary; hovered: leadMouse.containsMouse; pressed: leadMouse.pressed }
        MouseArea { id: leadMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.clicked() }
    }
    Rectangle {
        id: trail
        x: lead.width + 2
        width: 13 + 22 + 13
        height: parent.height
        color: Theme.primary
        topRightRadius: height / 2
        bottomRightRadius: height / 2
        // While the menu is open the trailing segment becomes a full pill (M3E: 50% selected).
        topLeftRadius: menu.visible ? height / 2 : trailMouse.pressed ? Theme.radius("m") : Theme.radius("xs")
        bottomLeftRadius: topLeftRadius
        Behavior on topLeftRadius { Morph {} }
        DIcon {
            anchors.centerIn: parent
            name: "keyboard_arrow_down"
            color: Theme.onPrimary
            size: 22
            rotation: menu.visible ? 180 : 0
            Behavior on rotation { Morph {} }
        }
        StateLayer { stateColor: Theme.onPrimary; hovered: trailMouse.containsMouse; pressed: trailMouse.pressed }
        MouseArea { id: trailMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: menu.visible ? menu.close() : menu.open() }
    }
    DMenu {
        id: menu
        y: root.height + Ui.spacingXS
        items: root.menuItems
        onTriggered: action => root.menuTriggered(action)
    }
}
