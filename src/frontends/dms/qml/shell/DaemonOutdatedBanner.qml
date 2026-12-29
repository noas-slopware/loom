import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// loomd is older than this app (Roon.daemonOutdated from the hello reply, base/ApiLevel.h): a strip under the top bar,
// drawn like the connection strip.
Rectangle {
    id: root
    function infoOf(m) { return m ? m : ({}); }
    readonly property var info: infoOf(Roon.daemonOutdated)
    visible: info.outdated === true
    height: visible ? text.implicitHeight + Style.spacingM * 2 : 0
    radius: Style.cornerRadiusL
    color: Style.hostChipSurface

    DIcon {
        id: icon
        size: Style.iconSize
        x: Style.spacingL
        y: Style.spacingM + 2
        name: "warning"
        color: Style.error
    }
    LineText {
        id: text
        x: icon.x + icon.width + Style.spacingM
        y: Style.spacingM
        width: root.width - x - Style.spacingL
        text: (root.info.text || "") + " (loomd API level " + root.info.daemonLevel + ", this app needs " + root.info.appLevel + ")"
        font.weight: Style.fontWeightMedium
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
}
