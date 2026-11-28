import QtQuick
import Loom

// A TIDAL genre or mood (Roon's tidal_genre_button): an accent tile with the name in the
// display face. Click opens its page.
Rectangle {
    id: root
    property string text
    signal clicked
    radius: Theme.radius("l")
    color: Theme.primary
    StateLayer { radius: root.radius; stateColor: Theme.onPrimary; hovered: area.containsMouse; pressed: area.pressed }
    StyledText {
        anchors.fill: parent
        anchors.margins: Ui.spacingS
        horizontalAlignment: Text.AlignHCenter
        text: root.text
        color: Theme.onPrimary
        font.family: Ui.displayFamily(text)
        font.weight: Ui.displayWeight(text)
        font.pixelSize: Ui.fontSizeXLarge
        renderType: Text.QtRendering
    }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.clicked() }
}
