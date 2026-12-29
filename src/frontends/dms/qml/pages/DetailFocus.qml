import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The Focus panel of the artist and composition pages (Roon's discography / recordings / performances Focus):
// one button per column of the loomd focus prop; each opens Roon's value picker (dialog_minifocus_list): a
// "Filter" input, the values with their counts (picked ones ticked) and And / Or for the columns that take
// several values. The picked values show as removable chips. `picks` is the view's [{column, id, text, exclude}]
// and `modes` its {column: "all" | "any"}; changed(picks, modes) sends them with the page's view call.
Flow {
    id: root
    property var columns: []
    property var picks: []
    property var modes: ({})
    signal changed(var picks, var modes)
    spacing: Style.spacingS
    readonly property var cols: Array.prototype.slice.call(columns || []).filter(c => Array.prototype.slice.call(c.all || c.values || []).length > 0)
    readonly property var picked: Array.prototype.slice.call(picks || [])
    readonly property var modeList: modes || ({})
    function has(col, id) { return picked.some(f => f.column === col && String(f.id) === String(id)); }
    function modeOf(c) { return modeList[c.id] || c.mode || "any"; }
    function toggle(col, v) {
        const out = picked.filter(f => !(f.column === col && String(f.id) === String(v.id)));
        if (out.length === picked.length) out.push({ column: col, id: String(v.id), text: v.text, exclude: false });
        root.changed(out, modeList);
    }
    function openFirst() { if (cols.length) { picker.get().column = cols[0]; picker.get().query = ""; picker.get().open(); } }
    function setMode(col, mode) { const m = Object.assign({}, modeList); m[col] = mode; root.changed(picked, m); }
    Repeater {
        model: root.cols
        delegate: LoomChip {
            required property var modelData
            iconName: "filter_alt"
            text: modelData.title
            selected: root.picked.some(f => f.column === modelData.id)
            onClicked: { picker.get().column = modelData; picker.get().query = ""; picker.get().open(); }
        }
    }
    Repeater {
        model: root.picked
        delegate: LoomChip {
            required property var modelData
            text: (modelData.exclude ? "Not " : "") + (modelData.text || modelData.id)
            selected: true
            removable: true
            onRemoved: root.changed(root.picked.filter(f => !(f.column === modelData.column && String(f.id) === String(modelData.id))), root.modeList)
            onClicked: root.changed(root.picked.filter(f => !(f.column === modelData.column && String(f.id) === String(modelData.id))), root.modeList)
        }
    }
    Lazy {
        id: picker
        LoomDialog {
            id: picker
            property var column: ({})
            property string query: ""
            readonly property var values: Array.prototype.slice.call(column.all || column.values || [])
                                           .filter(v => query === "" || String(v.text || "").toLowerCase().indexOf(query) >= 0)
            heading: column.title || ""
            dialogWidth: 420
            DSearchField { width: parent.width; placeholderText: "Filter"; text: picker.query; onTextEdited: picker.query = text.trim().toLowerCase() }
            ConnectedButtonGroup {
                visible: !!picker.column.multi
                buttonHeight: Style.buttonHeightXS
                value: root.modeOf(picker.column) === "all" ? "all" : "any"
                options: [{ text: "And", value: "all" }, { text: "Or", value: "any" }]
                onSelected: v => root.setMode(picker.column.id, v)
            }
            Repeater {
                model: picker.values
                delegate: ListRow {
                    required property var modelData
                    width: parent.width
                    height: 48
                    onClicked: root.toggle(picker.column.id, modelData)
                    Row {
                        anchors.fill: parent
                        spacing: Style.spacingM
                        DIcon { size: Style.iconSize; name: root.has(picker.column.id, modelData.id) ? "check_box" : "check_box_outline_blank"; filled: root.has(picker.column.id, modelData.id); color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
                        LineText { text: modelData.text + " (" + modelData.count + ")"; anchors.verticalCenter: parent.verticalCenter }
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Done"; onClicked: picker.close() } ]
        }
    }
}
