import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

HistoryPage {
    onPlayTrack: oid => Roon.trackAction(oid, "now")
    onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint)
    onOpenArtist: key => win.openArtist(key)
    onOpenAlbum: key => win.openAlbum(key)
    onToast: text => snackbar.show(text)
}
