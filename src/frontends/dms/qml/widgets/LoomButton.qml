import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// The library's DButton with what Loom adds: the icon after the label (a button that opens a menu), a round
// shape when there is no label, and on compact windows a touch area of 44 px each way around the same look.
DButton {
    id: root
    property bool iconTrailing: false

    maximumWidth: text === "" ? buttonHeight : Infinity
    LayoutMirroring.enabled: iconTrailing !== I18n.isRtl
    TouchArea { button: root }
    TooltipOnce { button: root }
}
