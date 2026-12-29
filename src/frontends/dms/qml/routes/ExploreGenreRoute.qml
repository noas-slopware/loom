import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Discover's genre / decade view all (HM-57).
ViewAllAlbumsPage {
    header: win.pageEntry.args.header || ""
    title: win.pageEntry.args.title || ""
    albums: win.pageEntry.args.albums || []
    byYear: true
    onOpenAlbum: key => win.openAlbum(key)
}
