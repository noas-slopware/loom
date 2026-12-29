import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

WorkPage {
    onOpenAlbum: key => win.openAlbum(key)
    onOpenArtist: key => win.openArtist(key)
    onOpenWork: key => win.openWork(key)
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
    onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
}
