import QtQuick
import QtQml.Models
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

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
    readonly property real margin: Style.spacingXL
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

    // The albums in rows of `columns` cells (a row that holds the first album of a year is taller by the year label, so
    // the other rows keep the plain cell rhythm instead of every row reserving room for a label).
    DListView {
        footer: Item { width: 1; height: Ui.pageEndInset }
        id: grid
        currentIndex: -1   // no current row: new rows would take the focus from the header's search field (see TablePage)
        HeaderFocus { view: grid }
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Style.spacingXL
        readonly property int columns: Math.max(2, Math.floor(width / (Ui.coverCell + gap)))
        readonly property real yearRow: 48
        readonly property real cellWidth: width / columns
        readonly property real cellHeight: cellWidth - gap + 72
        clip: true
        // One model object for the page's life, so a new row count comes in as rows removed and inserted: given the count
        // itself, the view takes each new one as a new model, makes row 0 current and takes the focus from the Filter.
        model: DelegateModel {
            model: Math.ceil(root.shown.length / grid.columns)
            delegate: Item {
                id: line
                required property int index
                readonly property int first: index * grid.columns
                readonly property bool hasYear: root.byYear && root.shown.slice(first, first + grid.columns).some(a => (a.yearLabel || "") !== "")
                width: grid.width
                height: grid.cellHeight + (hasYear ? grid.yearRow + Style.spacingS : 0)
                Repeater {
                    model: Math.max(0, Math.min(grid.columns, root.shown.length - line.first))
                    delegate: Item {
                        id: cell
                        required property int index
                        // ({}) while a shorter list is coming in: the rows past its end read it before they are removed.
                        readonly property var album: root.shown[line.first + index] || ({})
                        x: index * grid.cellWidth
                        width: grid.cellWidth
                        height: line.height
                        LineText {
                            visible: root.byYear && (cell.album.yearLabel || "") !== ""
                            x: grid.gap / 2
                            height: grid.yearRow
                            verticalAlignment: Text.AlignBottom
                            text: cell.album.yearLabel || ""
                            font.family: Style.displayFontFamily
                            font.pixelSize: Style.fontSizeXXLarge
                            renderType: Text.QtRendering
                        }
                        AlbumCell {
                            y: line.hasYear ? grid.yearRow + Style.spacingS : 0
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: parent.width - grid.gap
                            imageKey: cell.album.image || ""
                            rating: cell.album.rating !== undefined ? cell.album.rating : -1
                            row: cell.album
                            isPick: !!cell.album.isPick
                            title: cell.album.title || ""
                            subtitle: cell.album.artist || ""
                            detail: cell.album.format || ""
                            onClicked: root.selecting ? root.pickAlbum(cell.album) : root.openAlbum(cell.album.key)
                            selecting: root.selecting
                            ticked: root.selecting && albumSel.ticked(String(cell.album.oid || ""))
                            selectable: !!cell.album.oid
                            onSelectRequested: { if (!albumSel.active) albumSel.begin(); root.pickAlbum(cell.album); }
                            menuKind: "album"
                            menuOid: cell.album.oid || ""
                            menuHint: ({ title: cell.album.title || "", subtitle: cell.album.artist || "", image: cell.album.image || "", albumKey: cell.album.key || "" })
                            playable: !!cell.album.key
                            onPlayClicked: Roon.playAlbum(cell.album.key, "now")
                        }
                    }
                }
            }
        }
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Style.spacingXL
            spacing: Style.spacingM
            LineText { visible: root.header !== ""; text: root.header.toUpperCase(); font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.primary; font.letterSpacing: 1 }
            PageHeader { title: root.title; subtitle: root.subtitle }
            FilterField {
                id: filterField
                text: root.filter
                onChanged: t => root.filter = t
            }
            LineText {
                visible: root.filter !== "" && root.shown.length === 0
                text: "No albums match \"" + root.filter + "\""
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeLarge
            }
        }
    }
    SelectionBar { sel: albumSel; visible: albumSel.active }
}
