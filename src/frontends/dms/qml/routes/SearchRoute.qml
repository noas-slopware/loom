import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

SearchPage {
    fieldSlot: win.searchSlot
    terms: win.pageEntry.args.terms || ""
    section: win.pageEntry.args.section || ""
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenWork: key => win.openWork(key)
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onOpenGenre: name => win.navigate("genre", { name: name })
    onOpenTag: id => win.openTag(id)
    onOpenTags: win.navigate("tags", {})
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
    onShowSection: (terms, section) => win.navigate("search", { terms: terms, section: section })
    onOpenPage: (page, args) => win.go(page, args)
    fromRadio: win.historyIndex > 0 && ["liveradio", "myliveradio", "radiocategory", "radiostation"].indexOf(win.history[win.historyIndex - 1].page) >= 0
    onRemember: (terms, section) => win.setArgs({ terms: terms, section: section })
}
