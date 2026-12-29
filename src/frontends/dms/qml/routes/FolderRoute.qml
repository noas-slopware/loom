import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

FolderPage {
    args: win.pageEntry.args
    onOpenFolder: (location, path) => win.openFolder(location, path)
    onOpenFolders: win.navigate("folders", {})
    onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
}
