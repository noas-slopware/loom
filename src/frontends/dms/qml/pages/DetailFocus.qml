import QtQuick
import Loom

// The Focus panel of the artist and composition pages (Roon's discography / recordings / compositions /
// performances Focus): one button per column of the loomd focus prop, each a menu of its values with their
// counts (picked ones checked); the picked values show as removable chips. `focus` is the view's current
// [{column, id, text, exclude}] (picks); changed(picks) sends the new one with the page's view call.
Flow {
    id: root
    property var columns: []
    property var picks: []
    signal changed(var picks)
    spacing: Ui.spacingS
    readonly property var cols: Array.prototype.slice.call(columns || []).filter(c => Array.prototype.slice.call(c.all || c.values || []).length > 0)
    readonly property var picked: Array.prototype.slice.call(picks || [])
    function has(col, id) { return picked.some(f => f.column === col && String(f.id) === String(id)); }
    function toggle(col, v) {
        const out = picked.filter(f => !(f.column === col && String(f.id) === String(v.id)));
        if (out.length === picked.length) out.push({ column: col, id: String(v.id), text: v.text, exclude: false });
        root.changed(out);
    }
    Repeater {
        model: root.cols
        delegate: DChip {
            id: colChip
            required property var modelData
            iconName: "filter_alt"
            text: modelData.title
            selected: root.picked.some(f => f.column === modelData.id)
            onClicked: colMenu.open()
            DMenu {
                id: colMenu
                y: colChip.height
                items: Array.prototype.slice.call(colChip.modelData.all || colChip.modelData.values || []).map(v => ({ text: v.text + " (" + v.count + ")", action: String(v.id), checked: root.has(colChip.modelData.id, v.id) }))
                onTriggered: a => { const v = Array.prototype.slice.call(colChip.modelData.all || colChip.modelData.values || []).find(x => String(x.id) === a); if (v) root.toggle(colChip.modelData.id, v); }
            }
        }
    }
    Repeater {
        model: root.picked
        delegate: DChip {
            required property var modelData
            text: (modelData.exclude ? "Not " : "") + (modelData.text || modelData.id)
            selected: true
            removable: true
            onRemoved: root.changed(root.picked.filter(f => !(f.column === modelData.column && String(f.id) === String(modelData.id))))
            onClicked: root.changed(root.picked.filter(f => !(f.column === modelData.column && String(f.id) === String(modelData.id))))
        }
    }
}
