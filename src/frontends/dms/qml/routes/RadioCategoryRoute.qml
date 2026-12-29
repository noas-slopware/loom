import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

RadioCategoryPage {
    key: win.pageEntry.args.key || ""
    onOpenStation: row => shellA.openStation(row)
    onOpenCategory: row => shellA.openCategory(row)
    onOpenAll: (list, title, args) => win.navigate("radioall", { list: list, title: title, args: args })
}
