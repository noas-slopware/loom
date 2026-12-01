import QtQuick
import Loom

// What a page has selected, in the form Roon's selection bar and loomd's calls need (docs/ipc-protocol.md "Selection bar").
// Rows are named by `key` (a row role the page picks: oid, playOid, the PlaylistItem key...). Select all on a paged browser
// is a state, not a list: `all` plus the rows deselected afterwards (`except`); every call then sends
// {page, all: true, except: [...]} and the count comes from loomd. The other lists (playlists, tags, a playlist's items)
// have no query to select from: their Select all picks the loaded rows.
QtObject {
    id: root
    // The bar's surface (albums, tracks, album, artists, composers, works, history, playlists, playlist, tags) and the rows' kind.
    property string surface
    property string kind
    // The kind the play button, the ⋯ and the other calls name when it differs from `kind` (a playlist's rows are PlaylistItems,
    // their calls take the tracks), and the ⋯'s hint.context.
    property string callKind: kind
    property string context: "grid"
    // The browser's query page for Select all ("" = no query: select the loaded rows).
    property string page: ""
    // Selection mode (the page's Select toggle, Ctrl+click, long-press).
    property bool active: false
    property var picked: ({})        // key -> row
    property bool all: false
    property var except: ({})        // key -> true
    // Bumped on every change; the bar re-sends `selectionBar` when it moves.
    property int revision: 0
    // The loaded rows as [{key, row}], for the lists without a query. Wired by the page.
    property var loadedRows: null
    // The row that the calls name (default: the key itself).
    property var callOidOf: null

    readonly property var keys: Object.keys(picked)
    readonly property var exceptKeys: Object.keys(except)
    // What the page can count without asking loomd.
    readonly property int localCount: all ? -1 : keys.length
    function bump() { revision = revision + 1; }

    function ticked(key) {
        const k = String(key || "");
        if (k === "") return false;
        return all ? !except[k] : !!picked[k];
    }
    function toggle(key, row) {
        const k = String(key || "");
        if (k === "") return;
        if (all) {
            const e = Object.assign({}, except);
            if (e[k]) delete e[k]; else e[k] = true;
            except = e;
        } else {
            const p = Object.assign({}, picked);
            if (p[k]) delete p[k]; else p[k] = row || ({ key: k });
            picked = p;
        }
        bump();
    }
    function selectAll() {
        if (page !== "") {
            all = true; picked = ({}); except = ({});
        } else if (loadedRows) {
            const p = {};
            for (const r of loadedRows()) if (r.key) p[String(r.key)] = r.row;
            all = false; except = ({}); picked = p;
        }
        bump();
    }
    function selectNone() { all = false; picked = ({}); except = ({}); bump(); }
    function begin() { selectNone(); active = true; }
    function close() { selectNone(); active = false; }
    function toggleMode() { if (active) close(); else begin(); }

    // The rows' own ids for the calls (the key, or what the page maps it to).
    function oidOf(key) {
        const row = picked[key];
        return callOidOf ? String(callOidOf(row, key) || "") : String(key);
    }
    // The selection as every call takes it: oids (in the order picked rows were added is not the view order; the daemon
    // reads them back in view order itself), or Roon's Select all.
    function args() {
        if (all) return { page: page, all: true, except: exceptKeys };
        return { oids: keys.map(k => oidOf(k)).filter(o => o !== "") };
    }
    // The selectionBar call's own args (surface, kind, selection, hint). Playlist items go by their PlaylistItem key.
    function barArgs(small) {
        const a = all ? { page: page, all: true, except: exceptKeys } : { oids: keys };
        return Object.assign({ surface: surface, kind: kind, hint: { smallscreen: small } }, a);
    }
    // callKind + the selection: what playSelection, itemMenu, itemAction, editLoad and the others take.
    function callArgs(extra) { return Object.assign({ kind: callKind }, args(), extra || {}); }
}
