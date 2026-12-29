import QtQuick
import QtQuick.Templates as T
import Loom

// Compact windows: takes the touches just outside a small button, so it answers 44 px each way with its look unchanged.
// It lies under the button, which gets every press inside its own shape first. (A containmentMask does not do: Qt 6.12
// sends an item no press outside its box.)
MouseArea {
    id: root
    required property T.AbstractButton button
    z: -1
    enabled: Ui.compact && button.enabled && (button.width < 44 || button.height < 44)
    anchors.fill: parent
    anchors.topMargin: Math.min(0, (button.height - 44) / 2)
    anchors.bottomMargin: anchors.topMargin
    anchors.leftMargin: Math.min(0, (button.width - 44) / 2)
    anchors.rightMargin: anchors.leftMargin
    onClicked: button.click()
    Binding { root.button.down: true; when: root.pressed }
}
