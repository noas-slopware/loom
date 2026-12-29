import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's volume feedback panel (volume_feedback_panel, browser.broo:387-415), shown after Ctrl+Up /
// Ctrl+Down / Ctrl+M and the volume keys: the speaker (or muted) icon and the volume, "+" / "-" for
// incremental controls, "Grouped volume" for several outputs, "Volume control is fixed", or
// "Mute" -> "Muted" / "Unmuted". An M3 inverse chip at the top of the window.
Rectangle {
    id: root
    property string text: ""
    property bool muted: false
    function show(t, m) {
        text = t;
        muted = !!m;
        opacity = 1;
        hideTimer.restart();
    }
    width: row.width + Style.spacingXL * 2
    height: 56
    radius: Style.fullRadius(width, height)
    color: Style.inverseSurface
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: Style.spacingM
        DIcon { size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: root.muted ? "volume_off" : "volume_up"; color: Style.inverseOnSurface }
        LineText { anchors.verticalCenter: parent.verticalCenter; text: root.text; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium; color: Style.inverseOnSurface }
    }
    Timer { id: hideTimer; interval: 1500; onTriggered: root.opacity = 0 }
}
