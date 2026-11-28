import QtQuick
import Loom

// Roon's "E" mark for explicit content.
Rectangle {
    implicitWidth: 16
    implicitHeight: 16
    radius: Theme.radius("xs")
    color: Theme.surfaceContainerHighest
    StyledText {
        anchors.centerIn: parent
        text: "E"
        font.pixelSize: 10
        font.weight: Ui.fontWeightBold
        color: Theme.onSurfaceVariant
    }
}
