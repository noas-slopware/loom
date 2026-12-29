import QtQuick
import Loom

// A plain ListModel that mirrors a small, fully loaded list model through a text filter (title,
// subtitle and detail). For pages whose lists the daemon loads whole and has no filter call for
// (Live Radio, Genres): `model` is what the page shows, `text` the filter.
Item {
    id: root
    property var source: null
    property string text: ""
    property var fields: ["title", "subtitle", "detail", "name"]
    readonly property alias model: shown
    visible: false
    // A page's `/` shortcut: its FilterField opens (a Connections there listens for this).
    signal focusRequested

    function matches(row) {
        const q = root.text.trim().toLowerCase();
        if (q === "")
            return true;
        return root.fields.some(f => String(row[f] || "").toLowerCase().indexOf(q) >= 0);
    }
    function refilter() {
        shown.clear();
        const src = root.source;
        for (let i = 0; src && i < src.count; i++) {
            const r = src.get(i);
            if (root.matches(r))
                shown.append(r);
        }
    }
    onSourceChanged: refilter()
    onTextChanged: refilter()
    ListModel { id: shown }
    Connections {
        target: root.source
        ignoreUnknownSignals: true
        function onModelReset() { Qt.callLater(root.refilter); }
        function onRowsInserted() { Qt.callLater(root.refilter); }
        function onRowsRemoved() { Qt.callLater(root.refilter); }
        function onDataChanged() { Qt.callLater(root.refilter); }
    }
}
