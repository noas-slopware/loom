import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Genre pages load from their own args, so back / forward between genres shows the right one.
GenrePage {
    name: win.pageEntry.args.name || ""
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenGenre: name => win.navigate("genre", { name: name })
    onShowAlbums: name => win.navigate("genrealbums", { name: name })
    onShowArtists: name => win.navigate("genreartists", { name: name })
    onOpenWork: key => win.openWork(key)
    onOpenMore: (title, rows) => win.navigate("homemore", { title: title, rows: rows })
}
