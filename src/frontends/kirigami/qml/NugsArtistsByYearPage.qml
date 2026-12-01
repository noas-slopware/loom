import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The nugs artists that played in one year (Roon's component_nugs_view_artists_by_year, SV-43). Opened from the years grid
// of the Browse tab: Router.window.go("nugsyear", {year}). Each artist label carries the year's show count in
// parentheses; a click opens the artist. loomd: shelf nugs/GetArtistsByYear {year} (not paged).
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    readonly property int year: Number((navArgs || ({})).year) || 0
    readonly property var model: { pg.stamp; return Roon.shelf("nugs", "GetArtistsByYear", { year: year, path: String(year) }); }
    property int stamp: 0
    readonly property real gap: Kirigami.Units.largeSpacing
    readonly property var status: Roon.modelStatus["shelf:nugs/GetArtistsByYear/" + year]
    title: year > 0 ? String(year) : "Artists"

    function shotYear() { navArgs = { year: 1995 }; }
    function reload() { Roon.refreshShelves(); stamp++; }

    GridView {
        id: view
        readonly property int columns: Math.max(2, Math.floor((width - pg.gap) / (Kirigami.Units.gridUnit * (root.compact ? 8 : 10) + pg.gap)))
        cellWidth: Math.floor((width - pg.gap) / columns)
        readonly property real inner: cellWidth - pg.gap
        cellHeight: inner + Kirigami.Units.gridUnit * 2 + pg.gap
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: pg.model
        header: Kirigami.Heading {
            width: view.width
            leftPadding: pg.gap
            topPadding: pg.gap
            bottomPadding: pg.gap
            level: 1
            text: pg.year > 0 ? String(pg.year) : ""
        }
        delegate: Item {
            id: cell
            required property var model
            required property int index
            readonly property var row: { cell.model.title; return pg.model.get(cell.index); }
            width: view.cellWidth
            height: view.cellHeight
            AlbumCell {
                x: pg.gap
                width: view.inner
                imageKey: cell.model.image
                title: cell.model.title + (cell.row.shows !== undefined ? " (" + cell.row.shows + ")" : "")
                circle: true
                menuKind: "artist"
                menuOid: cell.model.oid || ""
                onClicked: root.openArtist(cell.model.key)
            }
        }
        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: !!pg.model && pg.model.loading && pg.model.count === 0
            running: visible
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: !!pg.model && !pg.model.loading && pg.model.count === 0
            icon.name: pg.status ? "dialog-warning" : "view-media-artist"
            text: pg.status ? (pg.status.text || "Error loading content") : "No artists available"
        }
    }
}
