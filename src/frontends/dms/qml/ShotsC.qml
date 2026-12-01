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
        if (head === "ed-export") { exportDlg.openForItem("album", "14671", "Order the songs"); if (hook !== "") Qt.callLater(() => exportDlg.hook(hook)); return; }
        if (head === "ed-share") { shareDlg.openFor("album", "14671", "Order the songs", { subtitle: "Kessoku Band", image: "" }); return; }
        Ui.cHook = name;
    }
    property var exportDlg
    property var shareDlg
}
