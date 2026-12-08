import QtQuick
import LoomKirigami

// Turns loomd's focusColumns into the columns Roon draws (shared by the Focus panel and the mini-focus dialog):
//  - pinned columns first, in the order they were pinned;
//  - columns that carry the same `group` ("Inspector": the album count / recording count range and the flags) or are
//    Roon's two inspector columns (inspector, inspector2) are drawn under one header;
//  - on the dialogs `dialogOrder` puts the columns in the order of Roon's mini-focus dialog.
// display: [{ id, title, parts: [column...], rows: [{ column, value }], multi, more, first }]
QtObject {
    id: root
    property var columns: []
    property var pinned: []
    property var order: []              // optional: column ids in Roon's dialog order (the rest follow)

    readonly property var ordered: {
        const cols = root.columns || [];
        if (root.order.length > 0) {
            const rank = id => { const i = root.order.indexOf(id); return i < 0 ? 999 : i; };
            return cols.map((c, i) => ({ c: c, i: i })).sort((a, b) => (rank(a.c.id) - rank(b.c.id)) || (a.i - b.i)).map(x => x.c);
        }
        const head = root.pinned.map(id => cols.find(c => c.id === id)).filter(c => !!c);
        return head.concat(cols.filter(c => root.pinned.indexOf(c.id) < 0));
    }
    function sameHeader(a, b) {
        if (!a || !b)
            return false;
        if (a.group && a.group === b.group)
            return true;
        return String(a.id).indexOf("inspector") === 0 && String(b.id).indexOf("inspector") === 0;
    }
    readonly property var display: {
        const out = [];
        let last = null;
        for (const c of root.ordered) {
            if (last && sameHeader(last.first, c)) {
                last.parts.push(c);
                continue;
            }
            last = { id: c.id, title: c.group || c.title || "", parts: [c], first: c };
            out.push(last);
        }
        for (const d of out) {
            d.rows = d.parts.reduce((acc, p) => acc.concat((p.values || []).map(v => ({ column: p, value: v }))), []);
            d.multi = d.parts.length === 1 && !!d.first.multi;
            // Roon's "View more" is on a column that has more values than the first six, or a dialog of its own.
            d.moreColumn = d.parts.find(p => !!p.more || (p.years && p.years.length > 0) || (p.days && p.days.length > 0)
                                          || (p.bitrate && p.bitrate.max > 0)) || null;
            d.empty = d.first.empty || "";
        }
        return out;
    }
}
