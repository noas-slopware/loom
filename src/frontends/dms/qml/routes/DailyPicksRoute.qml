import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Daily Picks view all (HM-12): the box's whole album list.
ViewAllAlbumsPage {
    readonly property var box: (Roon.home.dailyPicksBoxes || []).find(b => b.id === win.pageEntry.args.id) || ({})
    title: box.viewAllTitle || "Your Daily Picks"
    subtitle: box.date ? Qt.formatDate(new Date(box.date), "MMMM d, yyyy") : Qt.formatDate(new Date(), "MMMM d, yyyy")
    albums: box.albums || []
    onOpenAlbum: key => win.openAlbum(key)
}
