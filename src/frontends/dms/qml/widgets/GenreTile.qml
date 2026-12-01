import QtQuick
import Loom

// A TIDAL genre or mood (Roon's tidal_genre_button): an accent tile with the name in the
// display face. Click opens its page.
Rectangle {
    id: root
    property string text
    signal clicked
    // Keyboard: Tab reaches it, Enter or Space opens it.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.clicked(); ev.accepted = true; } }
    Rectangle { visible: root.activeFocus; z: 5; anchors.fill: parent; anchors.margins: -3; radius: 12; color: "transparent"; border.width: 2; border.color: Theme.primary }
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
