import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

DiscoverPage {
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenWork: key => win.openWork(key)
    onAddMusic: shellA.openAddMusic()
    onOpenGenre: name => win.navigate("genre", { name: name })
    onOpenViewAll: (header, title, albums) => win.navigate("exploregenre", { header: header, title: title, albums: albums })
}
