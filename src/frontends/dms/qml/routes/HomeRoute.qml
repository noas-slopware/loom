import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

HomePage {
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onNavigateTo: page => win.navigate(page, {})
    onOpenGenre: name => win.navigate("genre", { name: name })
    onOpenMore: (title, rows) => win.navigate("homemore", { title: title, rows: rows })
    onOpenPage: (page, args) => win.go(page, args)
}
