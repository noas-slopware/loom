import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ServiceMorePage {
    spec: win.pageEntry.args.spec || {}
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
}
