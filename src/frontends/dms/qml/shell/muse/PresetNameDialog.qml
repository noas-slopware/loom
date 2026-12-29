import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's dialog_save_dsp_preset and dialog_edit_dsp_preset: a name field, Save / Cancel, and on the
// edit dialog a Delete button on the left. An empty name says "Enter a name for your preset"; a name
// another preset already has (any case) asks "Overwrite existing preset?" first.
LoomDialog {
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
        if (taken) { pending = t; overwrite.get().open(); return; }
        close();
        saved(t);
    }
    onOpened: field.focusAndSelect()

    LoomTextField {
        id: field
        width: parent.width
        labelText: root.label
        placeholderText: root.placeholder
        isError: root.errorText !== ""
        onAccepted: root.submit()
        onEdited: root.errorText = ""
    }
    LineText {
        visible: root.errorText !== ""
        width: parent.width
        text: root.errorText
        color: Style.error
        font.pixelSize: Style.fontSizeSmall
    }
    buttons: [
        LoomButton { id: delBtn; visible: root.canDelete; variant: "text"; text: "Delete"; onClicked: delConfirm.get().open() },
        Item { width: delBtn.visible ? Math.max(0, root.availableWidth - delBtn.width - cancelBtn.width - saveBtn.width - Style.spacingS * 3) : 0; height: 1 },
        LoomButton { id: cancelBtn; variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { id: saveBtn; variant: "filled"; text: "Save"; onClicked: root.submit() }
    ]
    Lazy {
        id: overwrite
        ConfirmDialog {
            heading: "Overwrite existing preset?"
            message: "There is already a preset with this name. Are you sure you want to replace it?"
            confirmText: "Yes"
            cancelText: "No"
            onConfirmed: { root.close(); root.saved(root.pending); }
        }
    }
    Lazy {
        id: delConfirm
        ConfirmDialog {
            heading: "Delete preset?"
            message: "Are you sure you want to delete this preset? This can't be undone"
            confirmText: "Yes"
            cancelText: "No"
            onConfirmed: { root.close(); root.deleted(); }
        }
    }
}
