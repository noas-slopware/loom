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

    // Per item: its own item menu (track, album or artist); Listen Later's rows add Mark as played / unplayed there too (the
    // Core accepts it, Roon's own UI has no per-item mark).
    function menuFor(row, anchor) {
        const kind = row.kind === "artist" ? "artist" : row.kind === "track" ? "track" : "album";
        Ui.itemMenu(kind, row.oid || "", anchor, { context: "listenLater", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "",
                                                   albumKey: row.albumKey || "", llOid: row.listenLaterOid || "", llPlayed: !!row.played, round: kind === "artist" });
    }
    onMoreRequested: (row, anchor) => root.menuFor(row, anchor)
    function shotMenu() { if (rows.count > 0) root.menuFor(rows.get(0), root); }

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
