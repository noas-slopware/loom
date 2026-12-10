import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A genre's MORE page (Roon's genre_browser "Albums in your library" / "Artists in your library"):
// every album or artist of the library in that genre as a grid of Roon's cells.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string genreName: ""
    property string kind: "albums"
    readonly property string name: genreName !== "" ? genreName : (navArgs && navArgs.name ? String(navArgs.name) : "")
    readonly property string what: kind !== "" ? kind : (navArgs && navArgs.kind ? String(navArgs.kind) : "albums")
    readonly property bool albums: what !== "artists"
    readonly property var model: Roon.library(albums ? "genreAlbums" : "genreArtists")

    title: (albums ? "Albums in " : "Artists in ") + name

    function reload() { load(); }
    function load() {
        if (name === "")
            return;
        if (albums)
            Roon.loadGenreAlbums(name);
        else
            Roon.loadGenreArtists(name);
    }
    property string asked: ""
    function sync() { if (name !== "" && name + what !== asked) { asked = name + what; load(); } }
    Component.onCompleted: sync()
    onGenreNameChanged: sync()
    onNavArgsChanged: sync()

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        // The page gutter is largeSpacing (as on Albums): the cells keep gap / 2 each, the grid's margins make up the rest,
        // and the header sits on the same edge. The heading was on the window's edge, the covers 4 px in.
        readonly property real inset: Math.max(0, Kirigami.Units.largeSpacing - gap / 2)
        leftMargin: inset
        rightMargin: inset
        readonly property int columns: Math.max(2, Math.floor((width - inset * 2) / (Kirigami.Units.gridUnit * 10.5)))
        cellWidth: Math.floor((width - inset * 2) / columns)
        cellHeight: (page.albums ? albumProbe.implicitHeight : artistProbe.implicitHeight) + Ui.gridRowGap
        // Row heights from real cells plus Ui.gridRowGap, as the album and artist grids.
        AlbumCell { id: albumProbe; visible: false; width: grid.cellWidth - grid.gap; title: "X"; subtitle: "X"; detail: "X" }
        AlbumCell { id: artistProbe; visible: false; width: grid.cellWidth - grid.gap; circle: true; title: "X" }
        clip: true
        model: page.model
        boundsBehavior: Flickable.StopAtBounds

        header: ColumnLayout {
            width: grid.width - grid.inset * 2
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing - grid.inset
                Layout.rightMargin: Kirigami.Units.largeSpacing - grid.inset
                level: 1
                text: page.name
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing - grid.inset
                Layout.rightMargin: Kirigami.Units.largeSpacing - grid.inset
                Layout.bottomMargin: Kirigami.Units.largeSpacing
                color: Kirigami.Theme.disabledTextColor
                text: !page.model ? "" : page.model.count > 0
                      ? Ui.plural(page.model.count, page.albums ? "album" : "artist")
                      : page.model.loading ? "Loading…" : (page.albums ? "0 albums" : "0 artists")
            }
            // Roon lists every top-level genre, even ones with nothing in the library right now.
            EmptyState {
                Layout.fillWidth: true
                visible: !!page.model && page.model.count === 0 && !page.model.loading
                iconName: "view-list-details"
                text: page.albums ? "There are no albums here." : "There are no artists here."
            }
        }

        delegate: page.albums ? albumCell : artistCell
    }

    // The two models have different roles, so each kind gets its own cell.
    Component {
        id: albumCell
        Item {
            id: cell
            required property string key
            required property string title
            required property string artist
            required property string image
            required property string format
            required property string oid
            required property var rating
            required property var model   // optional roles (ratingMine) through the model: an older loomd lacks them
            required property var isPick
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                x: grid.gap / 2
                width: parent.width - grid.gap
                height: parent.height
                imageKey: cell.image
                title: cell.title
                subtitle: cell.artist
                detail: cell.format
                rating: typeof cell.rating === "number" ? cell.rating : -1   // a paged model gives "" for a role the row lacks (or a row not fetched yet)
                ratingMine: cell.model.ratingMine !== false
                isPick: !!cell.isPick
                playable: true
                menuKind: "album"
                menuOid: cell.oid
                menuKey: cell.key
                onClicked: Router.go("album", cell.key)
                onPlayClicked: Roon.playAlbum(cell.key, "now")
            }
        }
    }
    Component {
        id: artistCell
        Item {
            id: cell
            required property string key
            required property string name
            required property string image
            required property string oid
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                x: grid.gap / 2
                width: parent.width - grid.gap
                height: parent.height
                circle: true
                menuKind: "artist"
                menuOid: cell.oid
                imageKey: cell.image
                title: cell.name
                onClicked: Router.go("artist", cell.key)
            }
        }
    }
}
