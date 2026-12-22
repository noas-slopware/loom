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
    // The page's own scroll bar is off: the grid carries the section scroll bar (SectionScrollBar), which takes barW of its right edge.
    verticalScrollBarPolicy: Controls.ScrollBar.AlwaysOff

    // The toolbar (play, Focus, heart, chips, sort, filter, the Focus panel) is BrowserBar, inside the grid's header.
    property var bar: null
    readonly property var view: Roon.albumsView || ({})
    readonly property bool narrowed: !!bar && bar.narrowed
    readonly property bool focusOpen: !!bar && bar.focusOpen
    function openFocus() { if (bar) bar.focusOpen = true; }
    // Page keys (Main.qml): "/" opens the filter, Ctrl+A / Ctrl+D select all and none.
    function activateFilter() { if (bar) bar.activateFilter(); }
    function selectAll() { selState.selectAll(); }
    function selectNone() { selState.end(); }
    readonly property bool selectionActive: selState.active
    // Screenshot hooks: the type-to-jump panel ("albums@shotJump").
    function shotJump() { jump.shotType("KA"); }

    // "25 of 777 albums": the whole library's count (Home's stats, or the last unnarrowed total).
    property int libraryTotal: 0
    readonly property int albumsTotal: libraryTotal > 0 ? libraryTotal : ((Roon.home && Roon.home.stats) ? Roon.home.stats.albums : 0) || 0
    Connections {
        target: Roon.albums
        function onTotalChanged() { if (!pg.narrowed && Roon.albums.total > 0) pg.libraryTotal = Roon.albums.total; }
    }
    Component.onCompleted: if (!narrowed) libraryTotal = Roon.albums.total

    // Roon's selection bar: the Select button (or Ctrl+click on a cover) ticks covers and the top bar turns into the bar
    // loomd describes (count, Play, ⋯ for the whole selection). Right click and long press keep opening the album's menu.
    SelectionState { id: selState; page: "albums" }
    // Screenshot hook ("albums@shotBar@1"): the selection bar with n covers ticked.
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) selState.toggle(Roon.albums.get(i + 1).oid, i + 1); }
    function shotAll() { selState.active = true; selState.selectAll(); selState.toggle(Roon.albums.get(1).oid, 1); }
    function shotMenu() { selState.active = true; for (let i = 0; i < 2; i++) selState.toggle(Roon.albums.get(i + 1).oid, i + 1); Qt.callLater(() => pg.shotMore()); }
    function shotMore() { if (headerBar) headerBar.openMenu(null); }
    property var headerBar: null
    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            id: albumsBar
            sel: selState
            surface: "albums"
            kind: "album"
            menuContext: "grid"
            Component.onCompleted: pg.headerBar = albumsBar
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
        currentIndex: -1   // no current cell: new rows would make cell 0 current and take the focus from the filter in the header
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property real target: Roon.prefs.allowMoreCovers ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 11
        // The page gutter is largeSpacing: the cells keep gap / 2 each, the grid's margins make up the rest.
        readonly property real inset: Math.max(0, Kirigami.Units.largeSpacing - gap / 2)
        leftMargin: inset
        rightMargin: inset
        readonly property real barW: Kirigami.Settings.isMobile ? 0 : sectionBar.implicitWidth
        readonly property int columns: Math.max(2, Math.floor((width - barW - inset * 2) / target))
        clip: true
        cellWidth: Math.floor((width - barW - inset * 2) / columns)
        cellHeight: probe.implicitHeight + Ui.gridRowGap
        // Row height from a real cell (cover, title, artist, format line) plus Ui.gridRowGap: a guessed gridUnit multiple left
        // 20.4 px under the format line, off the scale (gridUnit now: its glyphs ink 2 px into it, 16 px of air).
        AlbumCell { id: probe; visible: false; width: grid.cellWidth - grid.gap; title: "X"; subtitle: "X"; detail: "X" }
        model: Roon.albums
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Component.onCompleted: forceActiveFocus()
        Keys.onPressed: ev => ev.accepted = jump.handleKey(ev)
        onContentYChanged: if (bar) bar.dismissTip()
        Controls.ScrollBar.vertical: SectionScrollBar { id: sectionBar; page: "albums"; view: grid }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: grid.forceActiveFocus() }
        JumpPanel { id: jump; page: "albums"; view: grid }

        // The header changes height (Focus panel, chips); GridView would hold the first cover still
        // and push the header up. Keep the top in view unless the user scrolled away. (By contentY: Qt 6.8's
        // positionViewAtBeginning can leave the header above the top.)
        property bool atTop: true
        onMovementEnded: atTop = atYBeginning
        Connections {
            target: grid.headerItem
            function onHeightChanged() { if (grid.atTop) Qt.callLater(() => { grid.contentY = grid.originY; }); }
        }
        Connections {
            target: pg
            function onFocusOpenChanged() { grid.atTop = true; Qt.callLater(() => { grid.contentY = grid.originY; }); }
        }

        header: Item {
            width: grid.width - grid.barW - grid.inset * 2
            height: headCol.implicitHeight + Kirigami.Units.largeSpacing
            ColumnLayout {
                id: headCol
                x: Kirigami.Units.largeSpacing - grid.inset
                width: parent.width - (Kirigami.Units.largeSpacing - grid.inset) * 2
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
                        onClicked: selState.active = true
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: "Select albums (or Ctrl+click)"
                    }
                }
                BrowserBar {
                    id: browserBar
                    Layout.fillWidth: true
                    page: "albums"
                    pageCurrent: pg.isCurrentPage
                    editSmart: pg.navArgs && pg.navArgs.editSmart ? pg.navArgs.editSmart : ({})
                    Component.onCompleted: pg.bar = browserBar
                }
            }
        }

        delegate: Item {
            id: cell
            required property int index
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
                rating: typeof cell.model.rating === "number" ? cell.model.rating : -1   // a paged model gives "" for a role the row lacks (or a row not fetched yet)
                ratingMine: cell.model.ratingMine !== false
                isPick: !!cell.model.isPick
                playable: true
                menuKind: "album"
                menuOid: cell.model.oid || ""
                menuKey: cell.model.key
                selectMode: selState.active
                picked: selState.isPicked(cell.model.oid || "")
                onClicked: selState.active ? selState.toggle(cell.model.oid || "", cell.index, "", cell.model.key) : root.openAlbum(cell.model.key)
                onCtrlClicked: selState.toggle(cell.model.oid || "", cell.index, "", cell.model.key)
                onPlayClicked: Roon.playAlbum(cell.model.key, "now")
            }
        }

        LibraryEmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: grid.count === 0 && !Roon.albums.loading
            noun: "albums"
            narrowed: pg.narrowed
            narrowedTitle: pg.bar ? pg.bar.emptyTitle("albums") : "No albums match"
            narrowedHint: pg.bar ? pg.bar.emptyHint : ""
            iconName: "media-optical-audio"
        }
    }
}
