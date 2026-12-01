import QtQuick
import Loom

// Roon's selection bar: "N selected" (or `text`), the actions of the page (children go in `actions`) and a close
// button. A floating pill at the bottom of the page; put it last in the page's Item so it sits over the list.
Rectangle {
    id: root
    property string text
    readonly property bool compact: parent ? parent.width < 480 : false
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
        Row { id: actionRow; anchors.verticalCenter: parent.verticalCenter; spacing: Ui.spacingXS }
        DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "close"; tooltip: "Close"; onClicked: root.closed() }
    }
}
