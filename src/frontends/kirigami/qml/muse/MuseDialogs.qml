import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Small dialogs MUSE needs from several places: askName(title, label, text, okText, fn),
// askPreset({...}) (Roon's preset name dialogs) and confirm(title, text, okText, fn).
// One instance per MUSE page; editors get it as `dlg`.
Item {
    id: host
    property var _nameFn: null
    property var _confirmFn: null
    property var _extraFn: null
    property var _names: []           // askPreset: the names taken (lower case), for Roon's overwrite question
    property string _self: ""         // askPreset: the preset's own name, which never counts as taken

    function askName(title, label, text, okText, fn, extraText, extraFn) {
        host._names = [];
        host._self = "";
        nameDialog.emptyError = "Enter a name.";
        nameField.placeholderText = "";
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
    // Roon's preset name dialogs (dialog_save_dsp_preset, dialog_edit_dsp_preset, dialog_ohd_export_to_parametric):
    // o {title, label, text, placeholder, okText, presets [{name}], self, onSave(name), deleteText, onDelete, emptyError}.
    // An empty name says "Enter a name for your preset" (Roon's export dialog just does nothing: emptyError "");
    // a name another preset has (any case) asks "Overwrite existing preset?" first.
    function askPreset(o) {
        askName(o.title, o.label, o.text || "", o.okText || "Save", o.onSave, o.deleteText || "", o.onDelete || null);
        host._names = (o.presets || []).map(p => String(p.name || "").toLowerCase());
        host._self = String(o.self || "").toLowerCase();
        nameDialog.emptyError = o.emptyError === undefined ? "Enter a name for your preset" : o.emptyError;
        nameField.placeholderText = o.placeholder || "";
    }
    function confirm(title, text, okText, fn, cancelText) {
        confirmDialog.title = title;
        confirmDialog.subtitle = text;
        confirmDialog.okText = okText || "OK";
        confirmDialog.cancelText = cancelText || "Cancel";
        host._confirmFn = fn;
        confirmDialog.open();
    }

    SheetDialog {
        id: nameDialog
        property string label
        property string okText: "Save"
        property string extraText
        property string error
        property string emptyError: "Enter a name."
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        function submit() {
            const v = nameField.text.trim();
            if (v === "") { if (emptyError !== "") error = emptyError; return; }
            nameDialog.close();
            const fn = host._nameFn;
            if (host._names.indexOf(v.toLowerCase()) >= 0 && v.toLowerCase() !== host._self) {
                host.confirm("Overwrite existing preset?", "There is already a preset with this name. Are you sure you want to replace it?", "Yes",
                             () => { if (fn) fn(v); }, "No");
                return;
            }
            if (fn) fn(v);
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
        property string cancelText: "Cancel"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: confirmDialog.cancelText; icon.name: "dialog-cancel"; onTriggered: confirmDialog.close() },
            Kirigami.Action { text: confirmDialog.okText; icon.name: "dialog-ok"; onTriggered: { confirmDialog.close(); if (host._confirmFn) host._confirmFn(); } }
        ]
    }
}
