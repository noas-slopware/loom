import QtQuick
import QtQuick.Controls.Basic
import Loom

// A small M3 basic dialog for the ⋯ menus: name something (Rename…, Copy…) or confirm a delete.
Popup {
    id: root
    focus: true
    property string kind
    property string oid
    property string action          // "rename" | "copy" | "delete"
    property string heading
    property string message         // the delete question
    property string confirmText: "Save"
    readonly property bool asksName: action !== "delete" && action !== "confirm"
    // Set by askCall / confirmCall: what to do instead of an itemAction (a tag's rename, a station's removal, ...).
    property var acceptFn: null
    function ask(kind, oid, action, heading, name) {
        root.acceptFn = null;
        root.kind = kind;
        root.oid = oid;
        root.action = action;
        root.heading = heading;
        root.message = "";
        root.confirmText = action === "copy" ? "Copy" : "Save";
        field.text = name;
        open();
        field.selectAll();
        field.forceActiveFocus();
    }
    function confirmDelete(kind, oid, name) {
        root.acceptFn = null;
        root.kind = kind;
        root.oid = oid;
        root.action = "delete";
        root.heading = "Delete 1 playlist";
        root.message = "Are you sure you want to delete the playlist \"" + name + "\"?\n\nDeleting playlists cannot be undone.";
        root.confirmText = "Delete";
        open();
    }
    // A name to type, then fn(name).
    function askCall(heading, name, confirmText, fn) {
        root.acceptFn = fn;
        root.kind = "";
        root.oid = "";
        root.action = "name";
        root.heading = heading;
        root.message = "";
        root.confirmText = confirmText;
        field.text = name;
        open();
        field.selectAll();
        field.forceActiveFocus();
    }
    // A question to answer, then fn().
    function confirmCall(heading, message, confirmText, fn) {
        root.acceptFn = fn;
        root.kind = "";
        root.oid = "";
        root.action = "confirm";
        root.heading = heading;
        root.message = message;
        root.confirmText = confirmText;
        open();
    }
    function accept() {
        if (root.asksName && field.text.trim() === "")
            return;
        close();
        if (root.acceptFn) {
            const fn = root.acceptFn;
            root.acceptFn = null;
            fn(root.asksName ? field.text.trim() : undefined);
            return;
        }
        Roon.itemAction(root.kind, root.oid, root.action, root.asksName ? { name: field.text.trim() } : {});
    }

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(440, parent ? parent.width - 48 : 440)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { text: root.heading; font.pixelSize: Ui.fontSizeXXLarge }
        StyledText {
            visible: !root.asksName
            width: parent.width
            text: root.message
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: Theme.onSurfaceVariant
        }
        Rectangle {
            visible: root.asksName
            width: parent.width
            height: 48
            radius: Theme.radius("xs")
            color: Theme.surfaceContainerHighest
            border.width: field.activeFocus ? 2 : 0
            border.color: Theme.primary
            TextInput {
                id: field
                anchors.fill: parent
                anchors.leftMargin: Ui.spacingL
                anchors.rightMargin: Ui.spacingL
                verticalAlignment: TextInput.AlignVCenter
                font.family: Theme.fontFamily
                font.pixelSize: Ui.fontSizeLarge
                color: Theme.onSurface
                clip: true
                selectByMouse: true
                selectionColor: Theme.withAlpha(Theme.primary, 0.3)
                selectedTextColor: Theme.onSurface
                onAccepted: root.accept()
            }
        }
        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
            DButton {
                variant: "filled"
                text: root.confirmText
                enabled: !root.asksName || field.text.trim() !== ""
                onClicked: root.accept()
            }
        }
    }
}
