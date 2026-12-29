import QtQuick
import Loom
import qs.DCommon.Common

// Roon's dialog_revert_*_edits: "Revert edits", "Select all" and a checkbox per field (the editor's `revert` rows, in
// Roon's order), "Revert" asks Roon's confirm, then reverted(keys).
LoomDialog {
    id: root
    property var rows: []          // [{key, label}]
    property var picked: []
    property string warning: ""
    signal reverted(var keys)
    heading: "Revert edits"
    bodySpacing: 2
    function begin(r) { rows = r || []; picked = []; open(); }
    DCheck {
        width: parent.width
        text: "Select all"
        checked: root.rows.length > 0 && root.picked.length === root.rows.length
        onToggled: on => root.picked = on ? root.rows.map(r => r.key) : []
    }
    Repeater {
        model: root.rows
        delegate: DCheck {
            required property var modelData
            width: parent.width
            text: modelData.label
            checked: root.picked.indexOf(modelData.key) >= 0
            onToggled: on => root.picked = on ? root.picked.concat([modelData.key]) : root.picked.filter(k => k !== modelData.key)
        }
    }
    LineText { visible: root.warning !== ""; width: parent.width; text: root.warning; color: Style.error; wrapMode: Text.WordWrap; elide: Text.ElideNone; topPadding: Style.spacingS }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: "Revert"; enabled: root.picked.length > 0; onClicked: confirm.get().open() }
    ]
    Lazy {
        id: confirm
        ConfirmDialog {
            heading: "Revert edits"
            message: "Are you sure you want to revert this metadata back to its original state? Be careful -- this can permanently undo the edits you've made in Loom."
            confirmText: "Yes"; cancelText: "No"
            onConfirmed: { root.close(); root.reverted(root.picked); }
        }
    }
}
