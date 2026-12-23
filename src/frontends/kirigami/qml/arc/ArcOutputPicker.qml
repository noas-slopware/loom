import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ArcFmt.js" as Fmt

// Loom ARC plays on this machine, so where a zone picker would be it lists the outputs: the system's default, PipeWire's
// sinks and the sound cards themselves (arc:outputs). The chosen one's bit-perfect switch is under the list.
// Placed like the zone picker: over anchorItem on the desktop, along the bottom of the window on a phone.
Controls.Popup {
    id: root
    property Item anchorItem: null
    property bool compact: false
    property real barsHeight: 0
    function openIn(mode, anchor) {
        anchorItem = anchor || null;
        open();
    }

    readonly property var out: ArcApi.outputs
    readonly property var rows: out.rows || []
    readonly property var used: rows.find(r => r.id === out.id) || null
    readonly property Item overlay: Controls.Overlay.overlay
    width: compact && overlay ? overlay.width : Kirigami.Units.gridUnit * 22
    x: {
        if (!overlay || compact) return 0;
        if (!anchorItem) return (overlay.width - width) / 2;
        const p = anchorItem.mapToItem(overlay, anchorItem.width, 0);
        return Math.max(Kirigami.Units.smallSpacing, Math.min(overlay.width - width - Kirigami.Units.smallSpacing, p.x - width));
    }
    y: {
        if (!overlay) return 0;
        if (compact) return overlay.height - height;
        const p = anchorItem ? anchorItem.mapToItem(overlay, 0, 0) : Qt.point(0, overlay.height - barsHeight);
        return Math.max(Kirigami.Units.smallSpacing, p.y - height - Kirigami.Units.smallSpacing);
    }
    padding: Kirigami.Units.smallSpacing
    modal: compact
    focus: true

    component OutputRow: Controls.ItemDelegate {
        id: row
        property string name
        property string detail
        property string iconName
        property bool chosen: false
        Layout.fillWidth: true
        highlighted: chosen
        text: name
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                source: row.iconName
                color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label {
                    Layout.fillWidth: true
                    text: row.name
                    elide: Text.ElideRight
                    font.weight: row.chosen ? Font.Bold : Font.Normal
                    color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: text !== ""
                    text: row.detail
                    elide: Text.ElideRight
                    font: Ui.smallFont
                    color: row.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: 0
        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            level: 4
            text: "Outputs"
        }
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(col.implicitHeight, root.overlay ? root.overlay.height * 0.5 : 400)
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            contentWidth: availableWidth
            ColumnLayout {
                id: col
                width: parent.width
                spacing: 0
                OutputRow {
                    readonly property var def: root.rows.find(r => r.isDefault) || null
                    name: "System default"
                    detail: def ? def.name : ""
                    iconName: "audio-volume-high"
                    chosen: root.out.selected === "default"
                    onClicked: ArcApi.call("setOutput", { id: "default" })
                }
                Repeater {
                    model: root.rows
                    delegate: OutputRow {
                        required property var modelData
                        name: modelData.name || ""
                        detail: [modelData.available === false ? "Not connected" : "", modelData.kind === "alsa" ? "Sound card, no other app can play" : "",
                                 modelData.bitPerfect ? "Bit-perfect" : ""].filter(t => t !== "").join(" · ")
                        iconName: Fmt.presetIcon(modelData.icon)
                        chosen: root.out.selected === modelData.id
                        enabled: modelData.available !== false
                        onClicked: ArcApi.call("setOutput", { id: modelData.id })
                    }
                }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.smallSpacing; visible: !!root.used }
        Controls.SwitchDelegate {
            id: bitPerfect
            visible: !!root.used
            Layout.fillWidth: true
            text: "Bit-perfect"
            checked: !!root.used && !!root.used.bitPerfect
            onToggled: ArcApi.request("setOutputOptions", { id: root.out.id, bitPerfect: checked }, (ok, r) => {
                if (!ok) {
                    ArcApi.say(String(r));
                    bitPerfect.checked = Qt.binding(() => !!root.used && !!root.used.bitPerfect);
                }
            })
        }
        Controls.Label {
            visible: !!root.used
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            wrapMode: Text.Wrap
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
            text: !root.used ? "" : root.used.kind === "alsa"
                  ? "Tracks go to the sound card unchanged. MUSE and volume leveling are skipped."
                  : "Tracks go out unchanged at 100 % volume, so turn your amplifier down first. MUSE and volume leveling are skipped, and other apps can't use this output while music plays."
        }
    }
}
