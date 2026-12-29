import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's volume OSD (volume_feedback_panel): shown for a moment after a volume key or a mute, a
// large volume icon and beside it the level of a one-endpoint zone, "+" or "-" for an Incremental
// control, "Muted" / "Unmuted" after a mute toggle, "Grouped volume" for several endpoints, and
// "Volume control is fixed" for a fixed zone. It floats in the middle of the window.
Rectangle {
    id: root
    property var zone: ({})
    property string what: ""            // up | down | muted | unmuted | volume
    readonly property var outs: zone.outputs || []
    readonly property var out: outs.length ? outs[0] : ({})
    readonly property bool muted: what === "muted" || (what !== "unmuted" && !!out.muted)
    function show(w) { what = w; opacity = 1; hide.restart(); }
    function text() {
        if (what === "muted") return "Muted";
        if (what === "unmuted") return "Unmuted";
        if (outs.length > 1) return "Grouped volume";
        if (out.controlType === "Fixed" || out.controlType === "None" || (!out.hasVolume && out.controlType !== "Incremental")) return "Volume control is fixed";
        if (out.controlType === "Incremental") return what === "down" ? "-" : "+";
        return Ui.volumeText(out);
    }
    parent: Overlay.overlay
    anchors.centerIn: parent
    z: 1000
    width: row.implicitWidth + Style.spacingXL * 2
    height: 88
    radius: Style.cornerRadiusXL
    color: Style.withAlpha(Style.inverseSurface, 0.88)
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects } }
    Timer { id: hide; interval: 1400; onTriggered: root.opacity = 0 }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: Style.spacingL
        DIcon { name: root.muted ? "volume_off" : "volume_up"; size: 48; filled: true; color: Style.inverseOnSurface; anchors.verticalCenter: parent.verticalCenter }
        LineText { text: root.visible ? root.text() : ""; font.pixelSize: Style.fontSizeXXLarge; color: Style.inverseOnSurface; anchors.verticalCenter: parent.verticalCenter }
    }
}
