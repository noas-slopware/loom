import QtQuick
import QtQuick.Controls.Basic
import Loom

// Create Smart Playlist from the current Focus: name it, and Roon keeps it filled with the
// albums (or tracks) those values match (Playlists::CreatePlaylistFromParameters with the view's criteria).
Popup {
    id: root
    focus: true
    property var applied: []
    property string page: "albums"
    property string noun: "albums"
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(480, parent ? parent.width - 48 : 480)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    property string problem: ""
    onAboutToShow: { nameField.text = ""; problem = ""; watch.disarm(); nameField.forceActiveFocus(); }
    function create() {
        if (nameField.text.trim() === "")
            return;
        problem = "";
        // Roon keeps the box open on an error ("Enter a valid name", "There was an Unexpected error: <status>").
        if (Roon.mock) {
            Roon.createSmartPlaylist(nameField.text.trim(), root.page);
            root.close();
            return;
        }
        watch.arm();
        Roon.createSmartPlaylist(nameField.text.trim(), root.page);
    }
    CallResultWatcher {
        id: watch
        call: "createSmartPlaylist"
        onGot: (ok, text) => { if (ok) root.close(); else root.problem = text; }
    }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { text: "Create Smart Playlist"; font.pixelSize: Ui.fontSizeXXLarge }
        StyledText {
            width: parent.width
            wrapMode: Text.Wrap
            color: Theme.onSurfaceVariant
            text: root.noun.charAt(0).toUpperCase() + root.noun.slice(1) + " matching " + root.applied.map(f => (f.exclude ? "not " : "") + f.text).join(", ") + "."
        }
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
                clip: true
                selectByMouse: true
                onAccepted: root.create()
                StyledText {
                    visible: nameField.text === ""
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Playlist name"
                    color: Theme.onSurfaceVariant
                    font.pixelSize: Ui.fontSizeLarge
                }
            }
        }
        StyledText { visible: root.problem !== ""; width: parent.width; text: root.problem; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton { variant: "tonal"; text: "Cancel"; onClicked: root.close() }
            DButton { text: "Create"; enabled: nameField.text.trim() !== ""; opacity: enabled ? 1 : 0.38; onClicked: root.create() }
        }
    }
}
