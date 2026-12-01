import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's album browser: count line ("25 of 777 albums" when narrowed), Play now, then one toolbar
// (Focus, the favourites heart, the applied Focus values as chips, Create Smart Playlist | sort,
// Filter), the Focus panel under it when open, and the cover grid.
Kirigami.ScrollablePage {
    id: pg
    title: "My Albums"

    property var navArgs: ({})
    function reload() {}

    // The toolbar (play, Focus, heart, chips, sort, filter, the Focus panel) is BrowserBar, inside the grid's header.
    property var bar: null
    readonly property var view: Roon.albumsView || ({})
    readonly property bool narrowed: !!bar && bar.narrowed
    readonly property bool focusOpen: !!bar && bar.focusOpen
    function openFocus() { if (bar) bar.focusOpen = true; }

    // "25 of 777 albums": the whole library's count (Home's stats, or the last unnarrowed total).
    property int libraryTotal: 0
    readonly property int albumsTotal: libraryTotal > 0 ? libraryTotal : ((Roon.home && Roon.home.stats) ? Roon.home.stats.albums : 0) || 0
    Connections {
        target: Roon.albums
        function onTotalChanged() { if (!pg.narrowed && Roon.albums.total > 0) pg.libraryTotal = Roon.albums.total; }
    }
    Component.onCompleted: if (!narrowed) libraryTotal = Roon.albums.total

    // Roon's selection bar: the Select button (or Ctrl+click on a cover) ticks covers; the bar plays, opens the menu of, edits
    // or deletes the one ticked album. Right click and long press keep opening the album's menu.
    property bool selectMode: false
    property var selected: ({})
    readonly property int selCount: Object.keys(selected).length
    function toggleSel(oid) {
        if (!oid)
            return;
        const s = Object.assign({}, selected);
        if (s[oid]) delete s[oid]; else s[oid] = true;
        selected = s;
    }
    function selectAll() {
        const s = {};
        for (let i = 0; i < Roon.albums.count; i++) { const o = Roon.albums.get(i).oid; if (o) s[o] = true; }
        selected = s;
    }
    function endSelect() { selected = ({}); selectMode = false; }
    function selectedRow() {
        for (let i = 0; i < Roon.albums.count; i++) { const r = Roon.albums.get(i); if (r.oid && selected[r.oid]) return r; }
        return null;
    }
    // Screenshot hook ("albums@shotBar@1"): the selection bar with n covers ticked.
    function shotBar(n) { selectMode = true; for (let i = 0; i < (Number(n) || 1); i++) toggleSel(Roon.albums.get(i + 1).oid); }
    Shortcut { sequence: "Ctrl+A"; enabled: pg.selectMode && pg.visible; onActivated: pg.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: pg.selectMode && pg.visible; onActivated: pg.selected = ({}) }
    header: Controls.ToolBar {
        visible: pg.selectMode
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            count: pg.selCount
            onCleared: pg.endSelect()
            onSelectAll: pg.selectAll()
            onPlayClicked: root.selectionAct("play", "album", pg.selectedRow())
            onMoreClicked: anchor => root.selectionAct("more", "album", pg.selectedRow(), anchor, "grid")
            onEditClicked: root.selectionAct("edit", "album", pg.selectedRow())
            onDeleteClicked: root.selectionAct("delete", "album", pg.selectedRow())
        }
    }

    // Screenshot hooks (Main passes the page's key as navArgs.shot): see BrowserBar.shot.
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: if (pg.bar) pg.bar.shot(String(pg.navArgs.shot))
    }

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property real target: Roon.prefs.allowMoreCovers ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 11
        readonly property int columns: Math.max(2, Math.floor(width / target))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth - gap + Kirigami.Units.gridUnit * 4.3
        model: Roon.albums
        boundsBehavior: Flickable.StopAtBounds

        // The header changes height (Focus panel, chips); GridView would hold the first cover still
        // and push the header up. Keep the top in view unless the user scrolled away.
        property bool atTop: true
        onMovementEnded: atTop = atYBeginning
        Connections {
            target: grid.headerItem
            function onHeightChanged() { if (grid.atTop) Qt.callLater(() => grid.positionViewAtBeginning()); }
        }
        Connections {
            target: pg
            function onFocusOpenChanged() { grid.atTop = true; Qt.callLater(() => grid.positionViewAtBeginning()); }
        }

        header: Item {
            width: grid.width
            height: headCol.implicitHeight + Kirigami.Units.largeSpacing
            ColumnLayout {
                id: headCol
                x: Kirigami.Units.smallSpacing
                width: parent.width - Kirigami.Units.smallSpacing * 2
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label {
                        Layout.fillWidth: true
                        text: pg.narrowed && pg.albumsTotal > 0
                              ? Roon.albums.total.toLocaleString(Qt.locale(), "f", 0) + " of " + pg.albumsTotal.toLocaleString(Qt.locale(), "f", 0) + " albums"
                              : Roon.albums.total.toLocaleString(Qt.locale(), "f", 0) + " albums"
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.ToolButton {
                        icon.name: "edit-select-all"
                        text: "Select"
                        display: pg.width < Kirigami.Units.gridUnit * 30 ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                        onClicked: pg.selectMode = true
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: "Select albums (or Ctrl+click)"
                    }
                }
                BrowserBar {
                    id: browserBar
                    Layout.fillWidth: true
                    page: "albums"
                    Component.onCompleted: pg.bar = browserBar
                }
            }
        }

        delegate: Item {
            id: cell
            required property var model
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.model.image || ""
                title: cell.model.title || ""
                subtitle: cell.model.artist || ""
                detail: cell.model.format || ""
                compilation: !!cell.model.compilation
                rating: cell.model.rating === undefined ? -1 : cell.model.rating
                isPick: !!cell.model.isPick
                playable: true
                menuKind: "album"
                menuOid: cell.model.oid || ""
                menuKey: cell.model.key
                selectMode: pg.selectMode
                picked: !!pg.selected[cell.model.oid || ""]
                onClicked: pg.selectMode ? pg.toggleSel(cell.model.oid || "") : root.openAlbum(cell.model.key)
                onCtrlClicked: { pg.selectMode = true; pg.toggleSel(cell.model.oid || ""); }
                onPlayClicked: Roon.playAlbum(cell.model.key, "now")
            }
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: grid.count === 0 && !Roon.albums.loading && pg.narrowed
            text: "No albums match"
            explanation: pg.bar && pg.bar.emptyHint ? pg.bar.emptyHint : "Take a Focus value off, or change the filter."
            icon.name: "view-filter"
        }
    }
}
