import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's "Create tag" popup: a Name field, Create and Cancel. M3 basic dialog, like Add bookmark.
Popup {
    id: root
    focus: true
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(440, parent ? parent.width - 48 : 440)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onAboutToShow: { nameField.text = ""; nameField.forceActiveFocus(); }

    function create() {
        if (nameField.text.trim() === "")
            return;
        Roon.createTag(nameField.text.trim());
        root.close();
    }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { text: "Create tag"; font.pixelSize: Ui.fontSizeXXLarge }
        Column {
            width: parent.width
            spacing: Ui.spacingXS
            StyledText { text: "Name"; color: nameField.activeFocus ? Theme.primary : Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            Rectangle {
                width: parent.width; height: 48
                radius: Theme.radius("xs")
                color: Theme.surfaceContainerHighest
                border.width: nameField.activeFocus ? 2 : 0
                border.color: Theme.primary
                TextInput {
                    id: nameField
                    anchors.fill: parent
                    anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                    verticalAlignment: TextInput.AlignVCenter
                    font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge
                    color: Theme.onSurface
                    selectByMouse: true
                    clip: true
                    onAccepted: root.create()
                    Keys.onEscapePressed: root.close()
                }
            }
        }
        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
            DButton { variant: "filled"; text: "Create"; enabled: nameField.text.trim() !== ""; onClicked: root.create() }
        }
    }
}
