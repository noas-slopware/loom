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

                Controls.Label {
                    Layout.fillWidth: true
                    text: pg.narrowed && pg.albumsTotal > 0
                          ? Roon.albums.total.toLocaleString(Qt.locale(), "f", 0) + " of " + pg.albumsTotal.toLocaleString(Qt.locale(), "f", 0) + " albums"
                          : Roon.albums.total.toLocaleString(Qt.locale(), "f", 0) + " albums"
                    color: Kirigami.Theme.disabledTextColor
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
                onClicked: root.openAlbum(cell.model.key)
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
