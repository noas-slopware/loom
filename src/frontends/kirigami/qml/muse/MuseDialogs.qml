import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Small dialogs MUSE needs from several places: askName(title, label, text, okText, fn) and
// confirm(title, text, okText, fn). One instance per MUSE page; editors get it as `dlg`.
Item {
    id: host
    property var _nameFn: null
    property var _confirmFn: null
    property var _extraFn: null

    function askName(title, label, text, okText, fn, extraText, extraFn) {
        nameDialog.title = title;
        nameDialog.label = label;
        nameField.text = text || "";
        nameDialog.okText = okText || "Save";
        nameDialog.extraText = extraText || "";
        host._nameFn = fn;
        host._extraFn = extraFn || null;
        nameDialog.error = "";
        nameDialog.open();
    }
    function confirm(title, text, okText, fn) {
        confirmDialog.title = title;
        confirmDialog.subtitle = text;
        confirmDialog.okText = okText || "OK";
        host._confirmFn = fn;
        confirmDialog.open();
    }

    Kirigami.Dialog {
        id: nameDialog
        property string label
        property string okText: "Save"
        property string extraText
        property string error
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        function submit() {
            const v = nameField.text.trim();
            if (v === "") { error = "Enter a name."; return; }
            nameDialog.close();
            if (host._nameFn) host._nameFn(v);
        }
        customFooterActions: [
            Kirigami.Action { visible: nameDialog.extraText !== ""; text: nameDialog.extraText; icon.name: "edit-delete"; onTriggered: { nameDialog.close(); if (host._extraFn) host._extraFn(); } },
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: nameDialog.close() },
            Kirigami.Action { text: nameDialog.okText; icon.name: "dialog-ok"; onTriggered: nameDialog.submit() }
        ]
        onOpened: { nameField.forceActiveFocus(); nameField.selectAll(); }
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: nameDialog.label }
            Controls.TextField {
                id: nameField
                Layout.fillWidth: true
                onAccepted: nameDialog.submit()
                onTextChanged: nameDialog.error = ""
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: nameDialog.error !== ""
                text: nameDialog.error
                color: Kirigami.Theme.negativeTextColor
            }
        }
    }
    Kirigami.PromptDialog {
        id: confirmDialog
        property string okText: "OK"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: confirmDialog.close() },
            Kirigami.Action { text: confirmDialog.okText; icon.name: "dialog-ok"; onTriggered: { confirmDialog.close(); if (host._confirmFn) host._confirmFn(); } }
        ]
    }
}
