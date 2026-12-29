import QtQuick
import Loom
import qs.DCommon.Common

// Text that is a link: primary color + underline on hover, pointing hand.
LineText {
    id: root
    property bool linkEnabled: true
    signal activated
    color: area.containsMouse && linkEnabled ? Style.primary : Style.onSurface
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
