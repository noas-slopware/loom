import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

LiveRadioPage {
    onActivated: row => win.activate(row)
    onOpenStation: row => shellA.openStation(row)
    onOpenCategory: row => shellA.openCategory(row)
    onOpenAll: (list, title, args) => win.navigate("radioall", { list: list, title: title, args: args })
}
