import QtQuick
import Loom

// loomd is older than this app (Roon.daemonOutdated from the hello reply, base/ApiLevel.h): a strip under the top bar,
// drawn like the connection strip.
Rectangle {
    id: root
    function infoOf(m) { return m ? m : ({}); }
    readonly property var info: infoOf(Roon.daemonOutdated)
    visible: info.outdated === true
    height: visible ? text.implicitHeight + Ui.spacingM * 2 : 0
    radius: Theme.radius("l")
    color: Theme.surfaceContainerHigh

    DIcon {
        id: icon
        x: Ui.spacingL
        y: Ui.spacingM + 2
        name: "warning"
        color: Theme.error
    }
    StyledText {
        id: text
        x: icon.x + icon.width + Ui.spacingM
        y: Ui.spacingM
        width: root.width - x - Ui.spacingL
        text: (root.info.text || "") + " (loomd API level " + root.info.daemonLevel + ", this app needs " + root.info.appLevel + ")"
        font.weight: Ui.fontWeightMedium
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
}
