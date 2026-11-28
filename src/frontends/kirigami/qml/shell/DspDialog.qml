import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's MUSE (DSP) & Signal Path (DMS DspDialog). Roon.zoneDsp: { supported, loading, enabled,
// activePreset, presets [{oid, name}], items [{oid, name, enabled, canToggle}],
// signalPath { quality, processingSpeed, steps [{title, detail, quality}] } }.
Kirigami.Dialog {
    id: root
    readonly property var dsp: Roon.zoneDsp
    readonly property var sp: dsp.signalPath || ({})
    readonly property var steps: sp.steps || []
    readonly property var presets: dsp.presets || []
    readonly property var items: dsp.items || []
    function qualityColor(q) {
        return q === "Lossless" ? Kirigami.Theme.positiveTextColor : q === "Enhanced" ? Kirigami.Theme.linkColor
             : q === "HighQuality" || q === "High quality" ? Kirigami.Theme.neutralTextColor : Kirigami.Theme.disabledTextColor;
    }

    title: "MUSE · " + (Roon.currentZone.name || "Zone")
    preferredWidth: Kirigami.Units.gridUnit * 28
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() } ]
    onAboutToShow: Roon.loadZoneDsp()

    ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !!root.sp.quality || !!root.sp.processingSpeed
            Controls.Label {
                Layout.fillWidth: true
                visible: !!root.sp.processingSpeed
                text: root.sp.processingSpeed ? "Processing speed " + Number(root.sp.processingSpeed).toFixed(1) + "×" : ""
                color: Kirigami.Theme.disabledTextColor
            }
            Kirigami.Chip {
                visible: !!root.sp.quality
                text: root.sp.quality || ""
                closable: false
                checkable: false
            }
        }
        Kirigami.ListSectionHeader { Layout.fillWidth: true; visible: root.steps.length > 0; text: "Signal path" }
        Repeater {
            model: root.steps
            delegate: Controls.ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                hoverEnabled: false
                down: false
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Rectangle {
                        Layout.alignment: Qt.AlignVCenter
                        width: Kirigami.Units.smallSpacing * 2; height: width; radius: width / 2
                        color: root.qualityColor(modelData.quality)
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: modelData.title || ""; wrapMode: Text.Wrap }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!modelData.detail
                            text: modelData.detail || ""
                            wrapMode: Text.Wrap
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !!root.dsp.loading
            text: "Loading MUSE settings…"
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !root.dsp.loading && !root.dsp.supported && root.steps.length === 0
            text: "No active audio device DSP configuration for this zone."
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Kirigami.ListSectionHeader { Layout.fillWidth: true; visible: !!root.dsp.supported && !root.dsp.loading; text: "MUSE" }
        Controls.SwitchDelegate {
            Layout.fillWidth: true
            visible: !!root.dsp.supported && !root.dsp.loading
            text: "Enable MUSE" + (root.dsp.activePreset ? " · Preset: " + root.dsp.activePreset : "")
            checked: !!root.dsp.enabled
            onToggled: Roon.setDspEnabled(checked)
        }
        Flow {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !!root.dsp.supported && !root.dsp.loading && root.presets.length > 0
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.presets
                delegate: Kirigami.Chip {
                    required property var modelData
                    text: modelData.name || ""
                    closable: false
                    checkable: true
                    checked: modelData.name === root.dsp.activePreset
                    onClicked: Roon.loadDspPreset(modelData.oid)
                }
            }
        }
        Repeater {
            model: !!root.dsp.supported && !root.dsp.loading ? root.items : []
            delegate: Controls.SwitchDelegate {
                required property var modelData
                Layout.fillWidth: true
                enabled: !!modelData.canToggle
                text: modelData.name || ""
                checked: !!modelData.enabled
                onToggled: Roon.setDspItemEnabled(modelData.oid, checked)
            }
        }
    }
}
