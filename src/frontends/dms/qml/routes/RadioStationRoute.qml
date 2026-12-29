import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

RadioStationPage {
    key: win.pageEntry.args.key || ""
    onOpenCategory: row => shellA.openCategory(row)
    onToast: text => snackbar.show(text)
}
