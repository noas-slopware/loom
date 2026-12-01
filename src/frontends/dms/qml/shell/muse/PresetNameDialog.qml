import QtQuick
import Loom

// Roon's dialog_save_dsp_preset and dialog_edit_dsp_preset: a name field, Save / Cancel, and on the
// edit dialog a Delete button on the left. An empty name says "Enter a name for your preset"; a name
// another preset already has (any case) asks "Overwrite existing preset?" first.
DDialog {
    id: root
    property string label: "Preset name"
    property string placeholder: ""
    property var names: []          // the names already taken
    property string ownName: ""     // a rename may keep its own name
    property bool canDelete: false
    property string errorText: ""
    property string pending: ""
    signal saved(string name)
    signal deleted

    function ask(initial) {
        errorText = "";
        ownName = canDelete ? (initial || "") : "";
        field.text = initial || "";
        open();
        field.focusAndSelect();
    }
    function submit() {
        const t = field.text.trim();
        if (t === "") { errorText = "Enter a name for your preset"; return; }
        const taken = (names || []).some(n => String(n).toLowerCase() === t.toLowerCase() && String(n).toLowerCase() !== ownName.toLowerCase());
        if (taken) { pending = t; overwrite.open(); return; }
        close();
        saved(t);
    }
    onOpened: field.focusAndSelect()

    DTextField {
        id: field
        width: parent.width
        label: root.label
        placeholder: root.placeholder
        error: root.errorText !== ""
        onAccepted: root.submit()
        onEdited: root.errorText = ""
    }
    StyledText {
        visible: root.errorText !== ""
        width: parent.width
        text: root.errorText
        color: Theme.error
        font.pixelSize: Ui.fontSizeSmall
    }
    buttons: [
        DButton { id: delBtn; visible: root.canDelete; variant: "text"; text: "Delete"; onClicked: delConfirm.open() },
        Item { width: delBtn.visible ? Math.max(0, root.availableWidth - delBtn.width - cancelBtn.width - saveBtn.width - Ui.spacingS * 3) : 0; height: 1 },
        DButton { id: cancelBtn; variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { id: saveBtn; variant: "filled"; text: "Save"; onClicked: root.submit() }
    ]
    ConfirmDialog {
        id: overwrite
        heading: "Overwrite existing preset?"
        message: "There is already a preset with this name. Are you sure you want to replace it?"
        confirmText: "Yes"
        cancelText: "No"
        onConfirmed: { root.close(); root.saved(root.pending); }
    }
    ConfirmDialog {
        id: delConfirm
        heading: "Delete preset?"
        message: "Are you sure you want to delete this preset? This can't be undone"
        confirmText: "Yes"
        cancelText: "No"
        onConfirmed: { root.close(); root.deleted(); }
    }
}
