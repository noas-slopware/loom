import QtQuick
import Loom

// Roon's multi-select on Home and Discover cells (GMS.state.selection: performer, track, showtrack, work, playlist, tag,
// channel, ll_home_album ...): one kind at a time, loomd's `selectionBar` (surface "home") draws the bar. A cell is pickable
// when it has an oid and one of those kinds; Ctrl+click or long-press starts it, a click ticks while it runs, Esc ends it.
QtObject {
    id: root
    property string selKind: ""
    readonly property var sel: state
    readonly property bool active: state.active
    readonly property var state: SelectionState { surface: "home"; kind: root.selKind || "album"; context: "grid" }
    function kindOf(r) { return !r ? "" : r.kind === "show" ? "album" : (r.kind || ""); }
    function pickable(r, kind) {
        const k = kind || kindOf(r);
        return !!r && !!r.oid && ["album", "track", "artist", "work", "playlist", "tag", "station"].indexOf(k) >= 0;
    }
    function pick(r, kind) {
        const k = kind || kindOf(r);
        if (!pickable(r, k)) return;
        if (state.active && selKind !== "" && selKind !== k) state.selectNone();
        selKind = k;
        if (!state.active) state.begin();
        state.toggle(String(r.oid), { oid: String(r.oid), key: r.key || "" });
    }
    function ticked(r, kind) { return state.active && pickable(r, kind) && selKind === (kind || kindOf(r)) && state.ticked(String(r.oid)); }
    function close() { state.close(); selKind = ""; }
}
