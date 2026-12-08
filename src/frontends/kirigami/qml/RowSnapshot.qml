import QtQuick
import LoomKirigami

// A plain JS array of a (small) row model's rows, filtered by text, for pages that sort or
// filter on the client (Listen Later, stations, genres). `items` follows the model: it is rebuilt
// when rows come or go. `fields` are the roles the filter looks at.
QtObject {
    id: root
    property var rows: null
    property string filter: ""
    property var fields: ["title", "subtitle", "detail"]
    property int rev: 0
    readonly property int total: rows ? rows.count : 0
    readonly property var items: {
        root.rev;
        const out = [];
        const n = root.rows ? root.rows.count : 0;
        const q = root.filter.trim().toLowerCase();
        for (let i = 0; i < n; i++) {
            const r = root.rows.get(i);
            if (q !== "" && !root.fields.some(f => String(r[f] || "").toLowerCase().indexOf(q) >= 0))
                continue;
            out.push(r);
        }
        return out;
    }
    readonly property var conn: Connections {
        target: root.rows
        function onCountChanged() { root.rev++; }
        function onModelReset() { root.rev++; }
        function onRowsInserted() { root.rev++; }
        function onRowsRemoved() { root.rev++; }
        function onDataChanged() { root.rev++; }
    }
}
