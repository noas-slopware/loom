import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A shelf of albums (rows: [{ key, title, artist, image, format, compilation }]): cover cells
// with the title, the artist and Roon's format line, play on hover, a click opens the album.
Shelf {
    id: shelf
    property var rows: []
    model: rows
    itemHeight: itemWidth + Kirigami.Units.gridUnit * 4.5
    delegate: AlbumCell {
        required property var modelData
        width: shelf.itemWidth
        height: shelf.itemHeight
        imageKey: modelData.image || ""
        title: modelData.title || ""
        subtitle: modelData.artist || ""
        detail: modelData.format || ""
        compilation: !!modelData.compilation
        rating: modelData.rating === undefined ? -1 : modelData.rating
        ratingMine: modelData.ratingMine !== false
        isPick: !!modelData.isPick
        explicitContent: !!modelData.explicit
        inLibrary: !!modelData.inLibrary
        playable: true
        menuKind: "album"
        menuOid: modelData.oid || ""
        menuKey: modelData.key
        onClicked: Router.go("album", modelData.key, modelData.openFrom)
        onPlayClicked: Roon.playAlbum(modelData.key, "now")
    }
}
