import QtQuick
import Loom

// A small, fully loaded list model as a JS array: filtered by `text` (every word in the title, subtitle or
// detail), optionally sorted by title, optionally reversed. For pages whose sections Roon filters and sorts
// on the client (Live Radio's sections and their "Sort by" dropdowns).
QtObject {
    id: root
    property var source: null
    property string text: ""
    property bool byName: false
    property bool reversed: false
    property var rows: []
    function refresh() {
        const words = root.text.toLowerCase().split(/\s+/).filter(w => w !== "");
        const out = [];
        for (let i = 0; root.source && i < root.source.count; i++) {
            const r = root.source.get(i);
            const hay = ((r.title || "") + " " + (r.subtitle || "") + " " + (r.detail || "")).toLowerCase();
            if (words.every(w => hay.indexOf(w) >= 0))
                out.push(r);
        }
        if (root.byName)
            out.sort((a, b) => String(a.title || "").localeCompare(String(b.title || "")));
        if (root.reversed)
            out.reverse();
        root.rows = out;
    }
    onSourceChanged: refresh()
    onTextChanged: refresh()
    onByNameChanged: refresh()
    onReversedChanged: refresh()
    property Connections _watch: Connections {
        target: root.source
        ignoreUnknownSignals: true
        function onModelReset() { Qt.callLater(root.refresh); }
        function onRowsInserted() { Qt.callLater(root.refresh); }
        function onRowsRemoved() { Qt.callLater(root.refresh); }
        function onDataChanged() { Qt.callLater(root.refresh); }
        function onCountChanged() { Qt.callLater(root.refresh); }
    }
}
