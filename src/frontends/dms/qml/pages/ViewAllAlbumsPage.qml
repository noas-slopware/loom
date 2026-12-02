import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's view-all album pages that take their list from the page that opened them: "Your Daily Picks"
// (component_view_all_daily_picks: title, the box's date, Filter, the box's albums) and Discover's genre
// view-all (component_view_all_explore_genre: an all-caps header over the title, the albums by release with
// the year as a big label over the first album of each year). "/" opens the Filter; a filter that matches
// nothing says so the way Roon's empty block does.
Item {
    id: root
    property string header: ""
    property string title: ""
    property string subtitle: ""
    property var albums: []
    property bool byYear: false
    signal openAlbum(string key)
    property string filter: ""
    readonly property real margin: Ui.spacingXL
    function focusFilter() { filterField.open = true; }
    // Roon's selection on these pages: a long-press / right-click / Ctrl+click selects a cell, Ctrl+A selects every album, Ctrl+D none
    // (viewall_daily_picks, viewall_explore_genre). The shared bar acts on the chosen albums (one-kind selection, oids).
    readonly property alias sel: albumSel
    readonly property bool selecting: albumSel.active
    SelectionState { id: albumSel; surface: "albums"; kind: "album"; context: "grid"; loadedRows: () => root.shown.map(a => ({ key: String(a.oid || ""), row: { oid: String(a.oid || ""), key: a.key } })) }
    function closeSelection() { albumSel.close(); }
    function pickAlbum(a) { const o = String(a.oid || ""); if (o !== "") albumSel.toggle(o, { oid: o, key: a.key }); }
    Keys.onEscapePressed: if (selecting) closeSelection()
    Shortcut { sequence: "Ctrl+A"; enabled: root.visible; onActivated: { if (!albumSel.active) albumSel.begin(); albumSel.selectAll(); } }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: albumSel.selectNone() }
    readonly property var shown: {
        const words = filter.toLowerCase().split(/\s+/).filter(w => w !== "");
        const list = (albums || []).filter(a => words.every(w => ((a.title || "") + " " + (a.artist || "")).toLowerCase().indexOf(w) >= 0));
        if (!byYear) return list;
        const yearOf = a => { const m = /(\d{4})/.exec(a.date || a.year || ""); return m ? Number(m[1]) : 0; };
        return list.slice().sort((a, b) => yearOf(a) - yearOf(b)).map((a, i, all) => Object.assign({}, a, { yearLabel: i === 0 || yearOf(all[i - 1]) !== yearOf(a) ? String(yearOf(a) || "") : "" }));
    }

    GridView {
        id: grid
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Ui.spacingXL
        readonly property int columns: Math.max(2, Math.floor(width / (Ui.coverCell + gap)))
        readonly property real yearRow: root.byYear ? 48 : 0
        cellWidth: width / columns
        cellHeight: cellWidth - gap + 72 + yearRow
        clip: true
        model: root.shown
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Ui.spacingXL
            spacing: Ui.spacingM
            StyledText { visible: root.header !== ""; text: root.header.toUpperCase(); font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.primary; font.letterSpacing: 1 }
            PageHeader { title: root.title; subtitle: root.subtitle }
            FilterField {
                id: filterField
                text: root.filter
                onChanged: t => root.filter = t
            }
            StyledText {
                visible: root.filter !== "" && root.shown.length === 0
                text: "No albums match \"" + root.filter + "\""
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeLarge
            }
        }
        delegate: Item {
            id: cell
            required property var modelData
            width: grid.cellWidth
            height: grid.cellHeight
            StyledText {
                visible: root.byYear
                x: grid.gap / 2
                height: grid.yearRow
                verticalAlignment: Text.AlignBottom
                text: cell.modelData.yearLabel || ""
                font.family: Theme.displayFontFamily
                font.pixelSize: Ui.fontSizeXXLarge
                renderType: Text.QtRendering
            }
            AlbumCell {
                y: grid.yearRow + (root.byYear ? Ui.spacingS : 0)
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.modelData.image || ""
                rating: cell.modelData.rating !== undefined ? cell.modelData.rating : -1
                row: cell.modelData
                isPick: !!cell.modelData.isPick
                title: cell.modelData.title || ""
                subtitle: cell.modelData.artist || ""
                detail: cell.modelData.format || ""
                onClicked: root.selecting ? root.pickAlbum(cell.modelData) : root.openAlbum(cell.modelData.key)
                selecting: root.selecting
                ticked: root.selecting && albumSel.ticked(String(cell.modelData.oid || ""))
                selectable: !!cell.modelData.oid
                onSelectRequested: { if (!albumSel.active) albumSel.begin(); root.pickAlbum(cell.modelData); }
                menuKind: "album"
                menuOid: cell.modelData.oid || ""
                menuHint: ({ title: cell.modelData.title || "", subtitle: cell.modelData.artist || "", image: cell.modelData.image || "", albumKey: cell.modelData.key || "" })
                playable: !!cell.modelData.key
                onPlayClicked: Roon.playAlbum(cell.modelData.key, "now")
            }
        }
    }
    SelectionBar { sel: albumSel; visible: albumSel.active }
}
