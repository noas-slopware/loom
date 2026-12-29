import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A TIDAL genre or mood (Roon's tidal_genre_button): an accent tile with the name in the
// display face. Click opens its page.
Rectangle {
    id: root
    property string text
    signal clicked
    // Keyboard: Tab reaches it, Enter or Space opens it.
    activeFocusOnTab: true
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.clicked(); ev.accepted = true; } }
    Rectangle { visible: root.activeFocus; z: 5; anchors.fill: parent; anchors.margins: -3; radius: 12; color: "transparent"; border.width: 2; border.color: Style.primary }
    radius: Style.cornerRadiusL
    color: Style.primary
    LineText {
        anchors.fill: parent
        anchors.margins: Style.spacingS
        horizontalAlignment: Text.AlignHCenter
        text: root.text
        color: Style.onPrimary
        font.family: Ui.displayFamily(text)
        font.weight: Ui.displayWeight(text)
        font.pixelSize: Style.fontSizeXLarge
        renderType: Text.QtRendering
    }
    StateLayer { id: area; stateColor: Style.onPrimary; cornerRadius: root.radius; anchors.fill: parent; onClicked: root.clicked() }
}
