import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

AlbumGridPage {
    readonly property string genreName: win.pageEntry.args.name || ""
    property bool shown: false
    onGenreNameChanged: if (shown) Roon.loadGenreAlbums(genreName)
    Component.onCompleted: { shown = true; Roon.loadGenreAlbums(genreName); }
    readonly property bool linked: Roon.internalLink === "connected"
    onLinkedChanged: if (shown && linked) Roon.loadGenreAlbums(genreName)
    albums: Roon.library("genreAlbums"); title: genreName
    emptyText: genreName !== "" ? "The genre \"" + genreName + "\" was not found in your library." : ""
    onOpenAlbum: key => win.openAlbum(key)
}
