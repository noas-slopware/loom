import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Revert edits dialogs (dialog_revert_album_edits / _track_ / _performer_ / _work_): "Select all" and a checkbox per field
// (the rows come from editInfo.revert, in Roon's order); "Revert" asks "Revert edits" (Yes / No) and sends editRevert
// {kind, oid, fields: [key...]} (ClearEdits on each chosen field; loomd reloads the open editor).
SheetDialog {
    id: root
    property string kind: "album"
    property string oid: ""
    property var rows: []                 // [{key, label}]
    property var picked: ({})
    property bool asking: false
    signal reverted()
    readonly property var chosen: root.rows.filter(r => !!root.picked[r.key]).map(r => r.key)

    function openFor(k, o, list) {
        kind = k;
        oid = String(o);
        rows = list || [];
        picked = ({});
        asking = false;
        open();
    }
    function setAll(on) {
        const p = {};
        if (on)
            for (const r of rows)
                p[r.key] = true;
        picked = p;
    }
    function toggle(key, on) {
        const p = Object.assign({}, picked);
        if (on) p[key] = true; else delete p[key];
        picked = p;
    }
    function go() {
        const keys = [];
        for (const r of rows)
            if (picked[r.key])
                keys.push(r.key);
        Roon.muse("editRevert", { kind: kind, oid: oid, fields: keys });
        reverted();
        close();
    }

    title: "Revert edits"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Revert"; icon.name: "edit-undo"; enabled: root.chosen.length > 0; onTriggered: root.asking = true }
    ]

    ColumnLayout {
        spacing: 0
        Controls.CheckBox {
            text: "Select all"
            tristate: false
            checked: root.rows.length > 0 && root.chosen.length === root.rows.length
            onClicked: root.setAll(checked)
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Repeater {
            model: root.rows
            delegate: Controls.CheckBox {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.label
                checked: !!root.picked[modelData.key]
                // A click breaks the binding; put it back so the box always shows what will be reverted.
                onClicked: { root.toggle(modelData.key, checked); checked = Qt.binding(() => !!root.picked[modelData.key]); }
            }
        }
    }

    Kirigami.PromptDialog {
        title: "Revert edits"
        subtitle: "Are you sure you want to revert this metadata back to its original state? Be careful -- this can permanently undo the edits you've made in Roon."
        visible: root.asking
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { root.asking = false; root.go(); }
        onClosed: root.asking = false
    }
}
