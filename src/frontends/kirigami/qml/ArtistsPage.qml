import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// My Artists, and Roon's composer browser: classical composers only by default ("4 of 879
// composers · Show all composers", remembered), round portraits with Roon's initials when a person
// has no photo, Roon's sort menu.
Kirigami.ScrollablePage {
    id: pg
    property bool composersMode: false
    property var navArgs: ({})
    function reload() {}
    // The page's own scroll bar is off: the grid carries the section scroll bar (SectionScrollBar), which takes barW of its right edge.
    verticalScrollBarPolicy: Controls.ScrollBar.AlwaysOff

    readonly property string sortPageKey: composersMode ? "composers" : "artists"
    property var bar: null
    function openFocus() { if (bar) bar.focusOpen = true; }
    // Page keys (Main.qml): "/" opens the filter, Ctrl+A / Ctrl+D select all and none.
    function activateFilter() { if (bar) bar.activateFilter(); }
    function selectAll() { selState.selectAll(); }
    function selectNone() { selState.end(); }
    readonly property bool selectionActive: selState.active
    function shotJump() { jump.shotType("KA"); }
    // Screenshot hooks (Main passes the page's key as navArgs.shot): see BrowserBar.shot.
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: if (pg.bar) pg.bar.shot(String(pg.navArgs.shot))
    }
    // Roon's selection bar: Select (or Ctrl+click) ticks people; the bar has Play (Shuffle), ⋯ and Merge (2 to 30, not on phones).
    SelectionState { id: selState; page: pg.sortPageKey }
    property var headerBar: null
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) selState.toggle(listModel.get(i + 1).oid, i + 1); }
    function shotMenu() { shotBar(3); Qt.callLater(() => pg.headerBar.openMenu(null)); }
    function shotMerge() { shotBar(3); Qt.callLater(() => Router.window.openMerge(composersMode ? "composer" : "artist", selState.args())); }
    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            id: artistsBar
            sel: selState
            surface: pg.sortPageKey
            kind: pg.composersMode ? "composer" : "artist"
            menuContext: "grid"
            Component.onCompleted: pg.headerBar = artistsBar
        }
    }
    readonly property var listModel: composersMode ? Roon.library("composers") : Roon.artists
    readonly property bool classical: Roon.composersClassicalOnly
    readonly property int shown: listModel ? listModel.total : 0
    readonly property int composerAll: Roon.composerCounts.all !== undefined ? Roon.composerCounts.all : -1
    function num(n) { return Number(n).toLocaleString(Qt.locale(), "f", 0); }

    title: !composersMode ? "My Artists" : classical ? "My Classical Composers" : "My Composers"
    readonly property string countText: composersMode
        ? (classical && composerAll >= 0 ? num(shown) + " of " + num(composerAll) + " composers" : num(shown) + " composers")
        : narrowedNow && artistAll > 0 ? num(shown) + " of " + num(artistAll) + " artists" : num(shown) + " artists"
    readonly property bool narrowedNow: !!bar && bar.narrowed
    // Roon: the library's artist count (main_performer_count); the Home stats carry it.
    // libraryStatus.mainPerformerCount / mainPerformerCountIncludingHidden (Show hidden picks the second); Home's stats before they arrive.
    readonly property var lib: Roon.libraryStatus || ({})
    readonly property int artistAll: (Roon.prefs.showHidden ? lib.mainPerformerCountIncludingHidden : lib.mainPerformerCount) || (Roon.home && Roon.home.stats && Roon.home.stats.artists) || 0

    GridView {
        id: grid
        currentIndex: -1   // no current cell: new rows would make cell 0 current and take the focus from the filter in the header
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
        readonly property real gap: Kirigami.Units.largeSpacing
        // The page gutter is largeSpacing: the cells keep gap / 2 each, the grid's margins make up the rest.
        readonly property real inset: Math.max(0, Kirigami.Units.largeSpacing - gap / 2)
        leftMargin: inset
        rightMargin: inset
        readonly property real barW: Kirigami.Settings.isMobile ? 0 : sectionBar.implicitWidth
        readonly property int columns: Math.max(2, Math.floor((width - barW - inset * 2) / (Kirigami.Units.gridUnit * 9.5)))
        clip: true
        cellWidth: Math.floor((width - barW - inset * 2) / columns)
        cellHeight: probe.implicitHeight + Ui.gridRowGap
        // Row height from a real cell (round picture, name) plus Ui.gridRowGap, as the album grid.
        AlbumCell { id: probe; visible: false; width: grid.cellWidth - grid.gap; circle: true; title: "X" }
        model: pg.listModel
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Component.onCompleted: forceActiveFocus()
        Keys.onPressed: ev => ev.accepted = jump.handleKey(ev)
        onContentYChanged: if (bar) bar.dismissTip()
        Controls.ScrollBar.vertical: SectionScrollBar { id: sectionBar; page: pg.sortPageKey; view: grid }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: grid.forceActiveFocus() }
        JumpPanel { id: jump; page: pg.sortPageKey; view: grid }

        header: Item {
            width: grid.width - grid.barW - grid.inset * 2
            height: headCol.implicitHeight + Kirigami.Units.largeSpacing
            ColumnLayout {
                id: headCol
                x: Kirigami.Units.largeSpacing - grid.inset
                width: parent.width - (Kirigami.Units.largeSpacing - grid.inset) * 2
                spacing: Kirigami.Units.smallSpacing
                // Roon: "4 of 879 composers · Show all composers" on one line.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: pg.countText
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Controls.Label {
                        visible: pg.composersMode
                        text: "·"
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Kirigami.LinkButton {
                        visible: pg.composersMode
                        text: pg.classical ? "Show all composers" : "Show only classical composers"
                        onClicked: Roon.composersClassicalOnly = !pg.classical
                    }
                    Item { Layout.fillWidth: true }
                    Controls.ToolButton {
                        icon.name: "edit-select-all"
                        text: "Select"
                        display: pg.width < Kirigami.Units.gridUnit * 30 ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                        onClicked: selState.active = true
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: "Select " + (pg.composersMode ? "composers" : "artists") + " (or Ctrl+click)"
                    }
                }
                BrowserBar {
                    id: browserBar
                    Layout.fillWidth: true
                    page: pg.sortPageKey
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
                circle: true
                imageKey: cell.model.image || ""
                title: cell.model.name || cell.model.title || ""
                menuKind: pg.composersMode ? "composer" : "artist"
                menuOid: cell.model.oid || ""
                selectMode: selState.active
                picked: selState.isPicked(cell.model.oid || "")
                onClicked: selState.active ? selState.toggle(cell.model.oid || "", cell.index) : root.openArtist(cell.model.key)
                onCtrlClicked: selState.toggle(cell.model.oid || "", cell.index)
            }
        }

        // Roon's empty card: "You don't have any classical composers" + Show all composers; narrowed: No artists match "text".
        LibraryEmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: grid.count === 0 && !!pg.listModel && !pg.listModel.loading
            noun: pg.composersMode ? "composers" : "artists"
            iconName: "view-media-artist"
            narrowed: pg.narrowedNow
            narrowedTitle: pg.bar ? pg.bar.emptyTitle(pg.composersMode ? "composers" : "artists") : ""
            narrowedHint: pg.bar ? pg.bar.emptyHint : ""
            actionText: pg.composersMode && pg.classical ? "Show all composers" : ""
            onAction: Roon.composersClassicalOnly = false
            emptyText: pg.composersMode ? (pg.classical ? "You don't have any classical composers" : "You don't have any composers in your library") : ""
        }
    }
}
