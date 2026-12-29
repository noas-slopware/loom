import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// Roon's "Play now ▾": the library's DSplitButton with its menu.
Item {
    id: root
    property string text
    property string iconName
    property var menuItems: []      // [{ text, icon, action }]
    // A bar with no room for the label (a phone's selection bar) shows the icon alone; a menu that would run off the
    // bottom (a bar at the foot of a page) opens above; `hasMenu: false` is a plain button (one play action only).
    property bool showLabel: true
    property bool menuAbove: false
    property bool hasMenu: true
    function openMenu() { menu.open(); }
    signal clicked
    signal menuTriggered(string action)

    implicitWidth: hasMenu ? split.implicitWidth : plain.implicitWidth
    implicitHeight: Style.buttonHeightS

    DSplitButton {
        id: split
        visible: root.hasMenu
        width: implicitWidth
        height: root.height
        wrapText: false
        text: root.showLabel ? root.text : ""
        tooltipText: root.showLabel ? "" : root.text
        menuTooltipText: "More ways to play"
        iconName: root.iconName
        expanded: menu.visible
        onClicked: root.clicked()
        onMenuClicked: menu.visible ? menu.close() : menu.open()
    }
    LoomButton {
        id: plain
        visible: !root.hasMenu
        text: root.showLabel ? root.text : ""
        tooltipText: root.showLabel ? "" : root.text
        iconName: root.iconName
        onClicked: root.clicked()
    }
    ActionMenu {
        id: menu
        y: root.menuAbove ? -height - Style.spacingXS : root.height + Style.spacingXS
        items: root.menuItems
        onTriggered: action => root.menuTriggered(action)
    }
}
