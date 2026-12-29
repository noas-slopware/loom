import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The player's key action, M3E: bigger and wider than the buttons beside it, squared off while playing. A long press on
// Pause stops the zone (Roon's footer). `bar` is the PlayerBar.
Rectangle {
    id: play
    readonly property bool can: bar.pauses ? bar.zone.canPause !== false : bar.playable
    property var bar
    implicitWidth: 72
    implicitHeight: 48
    radius: playMouse.pressed ? Style.cornerRadiusS : bar.pauses ? Style.cornerRadiusL : height / 2
    color: can ? Style.primary : Style.withAlpha(Style.onSurface, 0.12)
    Behavior on radius { NumberAnimation { duration: Style.expressiveDurations.expressiveFastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveFastSpatial } }
    DLoadingIndicator { anchors.centerIn: parent; size: 32; running: bar.loading; visible: running; color: Style.onPrimary }
    DIcon { visible: !bar.loading; anchors.centerIn: parent; name: bar.pauses ? "pause" : "play_arrow"; filled: true; size: 28; color: play.can ? Style.onPrimary : Style.withAlpha(Style.onSurface, 0.38) }
    StateLayer {
        id: playMouse
        stateColor: Style.onPrimary
        property bool held: false
        anchors.fill: parent
        enabled: play.can
        pressAndHoldInterval: 700
        onPressed: held = false
        onPressAndHold: if (bar.pauses) { held = true; Roon.stop(); }
        onClicked: if (!held) Roon.playPause()
    }
    Loader { active: playMouse.containsMouse && !playMouse.pressed; sourceComponent: Item { LoomTooltip { target: play; text: (bar.pauses ? "Pause" : "Play") + " (Space)" } } }
    Accessible.role: Accessible.Button
    Accessible.name: bar.pauses ? "Pause" : "Play"
}
