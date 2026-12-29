import QtQuick
import Loom

// Screenshot hooks for the MUSE, Settings and item-menu/editor surfaces: --screenshot c-<surface>[:<png>].
// "c-mu-<kind>[+<hook>]" opens MUSE on that filter kind and then runs the dialog's hook (Ui.cHook);
// "c-st-<tab>[+<dialog>]" opens Settings on a tab and then one of its dialogs; "c-ed-<what>" the editors.
QtObject {
    id: root
    property var win
    property var player
    property var pageLoader
    property string pending
    property var _t: Timer {
        id: later
        interval: 600
        onTriggered: {
            const pg = root.pageLoader ? root.pageLoader.item : null;
            if (pg && pg.openDialog) pg.openDialog(root.pending);
        }
    }
    function run(name) {
        const plus = name.indexOf("+");
        const head = plus > 0 ? name.slice(0, plus) : name, hook = plus > 0 ? name.slice(plus + 1) : "";
        if (head.startsWith("mu-")) {
            Ui.cHook = hook;
            player.openDsp();
            const kind = head.slice(3);
            if (kind !== "open") player.selectDspKind(kind);
            return;
        }
        if (head.startsWith("st-")) {
            win.navigate("settings", {});
            pending = "tab:" + head.slice(3);
            later.start();
            if (hook !== "") Qt.callLater(() => { const t = Qt.createQmlObject('import QtQuick; Timer { interval: 1200 }', root); t.triggered.connect(() => { const pg = root.pageLoader.item; if (pg && pg.openDialog) pg.openDialog(hook); }); t.start(); });
            return;
        }
        // Item-menu dialogs: export cards (+folder, +exports), the share link.
        if (head === "ed-export") { exportDlg.get().openForItem("album", "14671", "Order the songs"); if (hook !== "") Qt.callLater(() => exportDlg.get().hook(hook)); return; }
        if (head === "ed-share") { shareDlg.get().openFor("album", "14671", "Order the songs", { subtitle: "Kessoku Band", image: "" }); return; }
        // Editors: c-ed-editor-<kind>[+<hook>] opens the single editor on the snapshot's editInfo (album oid 14129).
        if (head.startsWith("ed-editor-")) {
            const k = head.slice(10), o = String(Roon.editInfo.oid || "14129");
            editorDlg.get().openFor(k, o);
            if (hook !== "") { const t = Qt.createQmlObject('import QtQuick; Timer { interval: 900 }', root); t.triggered.connect(() => editorDlg.get().hook(hook)); t.start(); }
            return;
        }
        if (head === "ed-multi") { multiEditDlg.get().openFor(hook === "tracks" ? "track" : "album", ["1", "2", "3"]); if (hook === "options") Qt.callLater(() => multiEditDlg.get().tab = "options"); return; }
        if (head === "ed-sharecard") { shareCardDlg.get().begin(hook || "album", "14129", hook === "artist" ? Roon.artist : Roon.album); if (hook === "preview") shareCardDlg.get().page = 2; return; }
        if (head === "ed-import") { importDlgs.hook(hook || "drop"); return; }
        Ui.cHook = name;
    }
    property var exportDlg
    property var shareDlg
    property var shareCardDlg
    property var importDlgs
    property var editorDlg
    property var multiEditDlg
}
