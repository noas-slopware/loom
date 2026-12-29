import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

ListenLaterPage {
    onEmptyAction: win.navigate("albums", {})
    onOpenRow: row => win.activate(row)
}
