import QtQuick
import qs.DCommon.Widgets
import Loom

// The library's tooltip for an item that is no button: create it while the pointer rests there (a Loader does), and it shows
DTooltipHost {
    side: "top"
    enabled: Ui.tooltips
    Component.onCompleted: schedule()
}
