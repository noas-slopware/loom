import QtQuick
import Loom

// Text that is a link: primary color + underline on hover, pointing hand.
StyledText {
    id: root
    property bool linkEnabled: true
    signal activated
    color: area.containsMouse && linkEnabled ? Theme.primary : Theme.onSurface
    font.underline: area.containsMouse && linkEnabled
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.linkEnabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.activated()
    }
}
