import QtQuick
import Loom

// Roon's selection bar: "N selected" (or `text`), the actions of the page (children go in `actions`) and a close
// button. A floating pill at the bottom of the page; put it last in the page's Item so it sits over the list.
Rectangle {
    id: root
    objectName: "selectionBar"
    property string text
    readonly property bool compact: parent ? parent.width < 480 : false
    // Roon's "select all" / "select none". A page that can do them wires selectAll / selectNone; on a phone one button toggles
    // (the count is hidden there, and the close button clears the selection).
    property bool selectable: false
    property bool allSelected: false
    signal selectAll
    signal selectNone
    // The shell's "Back to top" button gives the bottom edge to a selection bar that is up (Ui.selectionBars counts them).
    property bool counted: false
    function sync() { if (visible !== counted) { Ui.selectionBars += visible ? 1 : -1; counted = visible; } }
    onVisibleChanged: sync()
    Component.onCompleted: sync()
    Component.onDestruction: if (counted) Ui.selectionBars -= 1
    default property alias actions: actionRow.data
    signal closed
    height: 56
    width: Math.min(parent ? parent.width - Ui.spacingXL * 2 : 600, content.implicitWidth + Ui.spacingL * 2)
    radius: height / 2
    color: Theme.secondaryContainer
    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    anchors.bottomMargin: Ui.spacingXL
    z: 20
    Rectangle { anchors.fill: parent; radius: parent.radius; color: "transparent"; border.width: 1; border.color: Theme.withAlpha(Theme.outlineVariant, 0.5) }
    Row {
        id: content
        anchors.centerIn: parent
        spacing: Ui.spacingM
        StyledText {
            anchors.verticalCenter: parent.verticalCenter
            visible: !root.compact
            text: root.text
            font.weight: Ui.fontWeightMedium
            color: Theme.onSecondaryContainer
        }
        DIconButton {
            visible: root.selectable && !root.compact
            anchors.verticalCenter: parent.verticalCenter
            icon: "select_all"; tooltip: "Select all"
            onClicked: root.selectAll()
        }
        DIconButton {
            visible: root.selectable && !root.compact
            anchors.verticalCenter: parent.verticalCenter
            icon: "deselect"; tooltip: "Select none"
            onClicked: root.selectNone()
        }
        DIconButton {
            visible: root.selectable && root.compact
            anchors.verticalCenter: parent.verticalCenter
            icon: root.allSelected ? "deselect" : "select_all"; tooltip: root.allSelected ? "Select none" : "Select all"
            onClicked: root.allSelected ? root.selectNone() : root.selectAll()
        }
        Row { id: actionRow; anchors.verticalCenter: parent.verticalCenter; spacing: Ui.spacingXS }
        DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "close"; tooltip: "Close"; onClicked: root.closed() }
    }
}
