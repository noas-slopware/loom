import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ServiceGenrePage {
    spec: win.pageEntry.args.spec || {}
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onOpenMore: spec => win.navigate("servicemore", { spec: spec })
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
}
