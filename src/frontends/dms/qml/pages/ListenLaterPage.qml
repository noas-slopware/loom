import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's Listen Later (component_view_all_listen_later, listenlaterviewall.broo:255): a header with up to four covers
// and the serif title, the count ("No items", "1 item", "N items"; "N of M items" while filtering), the Filter ("/",
// title and artist, on the client) and the ⋯ menu (listen_later_menu: Mark all as unplayed, Clear all played). Rows:
// cover, title, subtitle, a play button (play now), a ✕ that takes the item off the list, the item's ⋯ menu; the played
// items come last under "N played item(s)". "Jump to played items" and "Back to my list" float over the list.
LibraryListPage {
    id: root
    signal openRow(var row)
    readonly property var source: Roon.list("listenlater")
    FilteredRows { id: filtered; source: root.source; text: root.filterText; fields: ["title", "subtitle"] }
    property string filterText: ""
    rows: filtered.model
    title: "Listen Later"; noun: "items"; placeholderIcon: "schedule"
    sectionRole: "section"
    showRemove: true
    // Roon's selection (HM-68): the covers toggle, the shared bar acts on the chosen items (surface listenLater: one kind, no Ctrl+A / Ctrl+D).
    selectRole: "oid"; selSurface: "listenLater"; selContext: "listenLater"
    selKind: rows && rows.count > 0 ? (rows.get(0).kind || "album") : "album"
    showMore: true
    // Empty: "Your musical to do list" (nothing at all) or "You're all caught up" (everything played).
    emptyTitle: root.filterText !== "" ? "" : root.source.count === 0 ? "Your musical to do list" : "You're all caught up"
    emptyText: root.filterText !== "" ? "No matches for \"" + root.filterText + "\"" : root.source.count === 0
               ? "Click the Listen Later button on any album, artist, tracks, or track to add it to your Listen Later" : "Go find more stuff to add to Listen Later"
    Component.onCompleted: Roon.loadList("listenlater")
    onActivated: row => root.openRow(row)
    onRemoveRequested: row => Roon.removeListenLater(row.listenLaterOid || "", row.kind || "", row.oid || "", row.title || "")
    playableOf: row => !row.played && (row.kind === "album" || (row.kind === "track" && !!row.oid))
    onPlayRequested: row => row.kind === "album" ? Roon.playAlbum(row.key, "now") : Roon.trackAction(row.oid, "now")
    function focusFilter() { if (bar) bar.openFilter(); }

    function menuFor(row, anchor) {
        const kind = row.kind === "artist" ? "artist" : row.kind === "track" ? "track" : "album";
        Ui.itemMenu(kind, row.oid || "", anchor, { context: "listenLater", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "",
                                                   albumKey: row.albumKey || row.key || "", round: kind === "artist" });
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
    readonly property var played: {
        rev;
        const out = [];
        for (let i = 0; i < (rows ? rows.count : 0); i++)
            if (rows.get(i).played) out.push(i);
        return out;
    }
    headerImages: {
        rev;
        const out = [];
        for (let i = 0; i < source.count && out.length < 4; i++)
            if (!source.get(i).played && source.get(i).image) out.push(source.get(i).image);
        return out;
    }
    // Roon's count line.
    subtitleText: {
        const n = root.rows.count, all = root.source.count;
        if (root.filterText !== "") return n + " of " + (all === 1 ? "1 item" : all + " items");
        return all === 0 ? "No items" : all === 1 ? "1 item" : all + " items";
    }
    property var bar: null
    headerExtra: Component {
        Row {
            id: llBar
            spacing: Style.spacingS
            Component.onCompleted: root.bar = llBar
            function openFilter() { ff.open = true; }
            FilterField { id: ff; anchors.verticalCenter: parent.verticalCenter; text: root.filterText; onChanged: t => root.filterText = t }
            LoomButton { anchors.verticalCenter: parent.verticalCenter; variant: root.selecting ? "filled" : "tonal"; iconName: "checklist"; text: "Select"; buttonHeight: Style.buttonHeightXS; onClicked: root.sel.toggleMode() }
            LoomIconButton {
                id: llMore
                iconName: "more_horiz"
                buttonSize: Style.buttonHeightXS
                anchors.verticalCenter: parent.verticalCenter
                tooltipText: "More"
                onClicked: llMenu.open()
                ActionMenu {
                    id: llMenu
                    y: llMore.height
                    items: [{ text: "Mark all as unplayed", icon: "undo", action: "unplayed", enabled: root.played.length > 0 },
                            { text: "Clear all played", icon: "delete_sweep", action: "clear", enabled: root.played.length > 0 }]
                    onTriggered: a => Roon.muse(a === "unplayed" ? "listenLaterMarkAllUnplayed" : "listenLaterClearPlayed", {})
                }
            }
        }
    }
    // Roon's floating jumps: down to the played items, and back up once you are among them.
    readonly property var lv: {
        for (let i = 0; i < children.length; i++)
            if (children[i].contentY !== undefined && children[i].indexAt !== undefined) return children[i];
        return null;
    }
    readonly property int firstPlayed: played.length ? played[0] : -1
    readonly property bool inPlayed: {
        if (!lv || firstPlayed < 0) return false;
        const at = lv.indexAt(10, lv.contentY + lv.height / 2);
        return at >= firstPlayed;
    }
    LoomButton {
        visible: root.firstPlayed >= 0 && !root.inPlayed
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Style.spacingXL + Ui.pageEndInset
        z: 5
        variant: "tonal"
        iconName: "arrow_downward"
        text: "Jump to played items"
        onClicked: root.jumpTo(root.firstPlayed)
    }
    LoomButton {
        visible: root.firstPlayed >= 0 && root.inPlayed
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: Style.spacingL
        z: 5
        variant: "tonal"
        iconName: "arrow_upward"
        text: "Back to my list"
        onClicked: root.jumpTo(0)
    }
}
