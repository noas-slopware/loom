import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// An album grid over any paged album model (a genre, a tag...), header + cells.
Item {
    id: root
    property var albums: null
    property string title
    property string emptyText: ""
    signal openAlbum(string key)
    readonly property real margin: Style.spacingXL

    DGridView {
        footer: Item { width: 1; height: Ui.pageEndInset }
        id: grid
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Style.spacingXL
        readonly property int columns: Math.max(2, Math.floor(width / (Ui.coverCell + gap)))
        cellWidth: width / columns
        cellHeight: cellWidth - gap + 72
        clip: true
        model: root.albums
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Style.spacingXL
            spacing: Style.spacingXL
            PageHeader {
                title: root.title
                subtitle: !root.albums ? "" : root.albums.count > 0 ? Ui.countOf(root.albums.count, "albums")
                        : root.albums.loading ? "" : "0 albums"
            }
            // Roon lists every top-level genre, including ones with nothing in the library
            // right now; opening one says so (Roon's library.genre_not_found wording).
            LoadingState { visible: !!root.albums && root.albums.count === 0 && !!root.albums.loading; width: parent.width - grid.gap }
            EmptyState {
                visible: !!root.albums && root.albums.count === 0 && !root.albums.loading
                width: parent.width - grid.gap
                icon: "category"
                text: root.emptyText !== "" ? root.emptyText : "There are no albums here."
            }
        }
        delegate: Item {
            id: cell
            required property string key
            required property string title
            required property string artist
            required property string image
            required property string format
            required property var model
            readonly property int rating: typeof model.rating === "number" ? model.rating : -1   // a paged model gives "" for a rating the row lacks
            readonly property bool isPick: !!model.isPick
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.image
                rating: cell.rating
                row: cell.model
                isPick: cell.isPick
                title: cell.title
                subtitle: cell.artist
                detail: cell.format
                onClicked: root.openAlbum(cell.key)
                menuKind: "album"
                menuOid: cell.model.oid || ""
                menuHint: ({ title: cell.title, subtitle: cell.artist, image: cell.image, albumKey: cell.key })
                playable: true
                onPlayClicked: Roon.playAlbum(cell.key, "now")
            }
        }
    }
}
