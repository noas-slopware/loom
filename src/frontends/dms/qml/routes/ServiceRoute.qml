import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ServicePage {
    service: win.pageEntry.page.slice(8)
    section: win.pageEntry.args.section || "new"
    serviceName: (Roon.services.find(s => s.id === service) || { name: service }).name
    onSectionSelected: s => win.setArgs({ section: s })
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onOpenMore: spec => win.navigate("servicemore", { spec: spec })
    onOpenGenre: spec => win.navigate("servicegenre", { spec: spec })
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
    onOpenPage: (page, args) => win.go(page, args)
}
