import QtQuick
import QtQuick.Controls.Basic
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common
import qs.DCommon.Widgets

// Loom ARC plays on this machine, so where a zone picker would be it lists the outputs: the system's default, PipeWire's
// sinks and the sound cards themselves (arc:outputs). The chosen one's bit-perfect switch is under the list.
LoomPopup {
    id: root
    // Compact windows (under 600 dp): a bottom sheet over a scrim instead of a popover at its button.
    function placeSheet() {
        if (!sheet || !parent) return;
        const o = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = o.x;
        y = o.y;
    }
    property real bottomY: 0          // the popover's lower edge: it grows upward
    onHeightChanged: if (visible) { if (sheet) placeSheet(); else y = bottomY - height; }

    readonly property var out: ArcApi.outputs
    readonly property var rows: out.rows || []
    readonly property var used: rows.find(r => r.id === out.id) || null
    width: 400
    padding: Style.spacingL

    contentItem: Column {
        spacing: Style.spacingM
        LineText { text: "Outputs"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
        DFlickable {
            width: parent.width
            height: Math.min(list.height, (Overlay.overlay ? Overlay.overlay.height : 800) * 0.5)
            contentHeight: list.height
            clip: true
            Column {
                id: list
                width: parent.width
                spacing: 2
                SettingRow {
                    first: true
                    last: root.rows.length === 0
                    interactive: true
                    selected: root.out.selected === "default"
                    iconName: "volume_up"
                    title: "System default"
                    detail: (root.rows.find(r => r.isDefault) || {}).name || ""
                    onClicked: ArcApi.call("setOutput", { id: "default" })
                }
                Repeater {
                    model: root.rows
                    delegate: SettingRow {
                        required property var modelData
                        required property int index
                        last: index === root.rows.length - 1
                        readonly property bool here: modelData.available !== false
                        interactive: here
                        opacity: here ? 1 : 0.5
                        selected: root.out.selected === modelData.id
                        iconName: Fmt.presetSymbol(modelData.icon)
                        title: modelData.name || ""
                        detail: [here ? "" : "Not connected", modelData.kind === "alsa" ? "Sound card, no other app can play" : "", modelData.bitPerfect ? "Bit-perfect" : ""].filter(t => t !== "").join(" · ")
                        onClicked: ArcApi.call("setOutput", { id: modelData.id })
                    }
                }
            }
        }
        ToggleRow {
            visible: !!root.used
            first: true
            last: true
            title: "Bit-perfect"
            detail: !root.used ? "" : root.used.kind === "alsa"
                    ? "Tracks go to the sound card unchanged. MUSE and volume leveling are skipped."
                    : "Tracks go out unchanged at 100 % volume, so turn your amplifier down first. MUSE and volume leveling are skipped, and other apps can't use this output while music plays."
            checked: !!root.used && !!root.used.bitPerfect
            onToggled: on => ArcApi.call("setOutputOptions", { id: root.out.id, bitPerfect: on })
        }
    }
}
