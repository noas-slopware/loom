import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// A small M3 basic dialog for the ⋯ menus: name something (Rename…, Copy…) or confirm a delete.
LoomDialog {
    id: root
    property string kind
    property string oid
    property string action          // "rename" | "copy" | "delete"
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

    dialogWidth: 440

    bodySpacing: Style.spacingL
    LineText {
        visible: !root.asksName
        width: parent.width
        text: root.message
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Style.onSurfaceVariant
    }
    LoomTextField {
        id: field
        visible: root.asksName
        width: parent.width
        onAccepted: root.accept()
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton {
                variant: "filled"
                text: root.confirmText
                enabled: !root.asksName || field.text.trim() !== ""
                onClicked: root.accept()
            }
    ]
}
