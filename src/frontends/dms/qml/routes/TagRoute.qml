import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

TagPage {
    tagId: win.pageEntry.args.id || ""
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenPlaylist: oid => win.openPlaylist(oid)
    onOpenGenre: name => { Roon.openGenre(name); win.navigate("genre", { name: name }); }
    onOpenTag: id => win.openTag(id)
    onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint)
    onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
}
