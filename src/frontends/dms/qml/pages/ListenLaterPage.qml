import QtQuick
import Loom

// Listen Later with Roon's played section: the list ends with "N played items" (the rows' `section`); "Mark all as
// unplayed" puts them back on the waiting list, "Clear all played" removes them, "Jump to played items" scrolls there.
LibraryListPage {
    id: root
    signal openRow(var row)
    rows: Roon.list("listenlater")
    title: "Listen Later"; noun: "items"; placeholderIcon: "schedule"
    sectionRole: "section"
    showRemove: true
    showMore: true
    emptyTitle: "You're all caught up"; emptyText: "Go find more stuff to add to Listen Later"
    emptyActionText: "Browse your albums"
    Component.onCompleted: Roon.loadList("listenlater")
    onActivated: row => root.openRow(row)
    onRemoveRequested: row => Roon.removeListenLater(row.listenLaterOid || "", row.kind || "", row.oid || "", row.title || "")

    // Per item: mark it played or unplayed (listenLaterSetState takes the rows' listenLaterOid; Roon's own UI has no per-item
    // mark, the Core accepts it) or take it off the list.
    onMoreRequested: (row, anchor) => {
        rowMenu.row = row;
        const p = anchor.mapToItem(root, anchor.objectName === "pointer" ? 0 : anchor.width, anchor.objectName === "pointer" ? 0 : anchor.height);
        rowMenu.x = Math.max(Ui.spacingS, Math.min(anchor.objectName === "pointer" ? p.x : p.x - rowMenu.implicitWidth, root.width - rowMenu.implicitWidth - Ui.spacingS));
        rowMenu.y = Math.min(p.y, root.height - rowMenu.implicitHeight - Ui.spacingS);
        rowMenu.open();
    }
    function shotMenu() { if (rows.count > 0) { const r = rows.get(0); rowMenu.row = r; rowMenu.x = root.width - 320; rowMenu.y = 220; rowMenu.open(); } }
    DMenu {
        id: rowMenu
        property var row: ({})
        items: [{ text: rowMenu.row.played ? "Mark as unplayed" : "Mark as played", icon: rowMenu.row.played ? "undo" : "check_circle", action: "toggle" },
                { text: "Remove from Listen Later", icon: "close", action: "remove" }]
        onTriggered: a => {
            if (a === "toggle") Roon.muse("listenLaterSetState", { items: [rowMenu.row.listenLaterOid], state: rowMenu.row.played ? "unplayed" : "played" });
            else if (a === "remove") Roon.removeListenLater(rowMenu.row.listenLaterOid || "", rowMenu.row.kind || "", rowMenu.row.oid || "", rowMenu.row.title || "");
        }
    }

    property int rev: 0
    Connections {
        target: root.rows
        function onCountChanged() { root.rev++; }
        function onDataChanged() { root.rev++; }
        function onModelReset() { root.rev++; }
        function onRowsInserted() { root.rev++; }
        function onRowsRemoved() { root.rev++; }
    }
    // First played row (the played items come last) and how many there are.
    readonly property var played: {
        rev;
        const out = [];
        for (let i = 0; i < (rows ? rows.count : 0); i++)
            if (rows.get(i).played) out.push(i);
        return out;
    }
    subtitleText: played.length > 0 ? (rows.count - played.length) + " waiting · " + (played.length === 1 ? "1 played item" : played.length + " played items") : ""
    headerExtra: Component {
        Row {
            spacing: Ui.spacingS
            visible: root.played.length > 0
            DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "undo"; text: "Mark all as unplayed"; onClicked: Roon.muse("listenLaterMarkAllUnplayed", {}) }
            DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightS; iconName: "delete_sweep"; text: "Clear all played"; onClicked: Roon.muse("listenLaterClearPlayed", {}) }
            DButton { variant: "text"; buttonHeight: Ui.buttonHeightS; iconName: "arrow_downward"; text: "Jump to played items"; onClicked: root.jumpTo(root.played[0]) }
        }
    }
}
