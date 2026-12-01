import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Volume limits" popup (device_setup volume limits): a slider whose handle is the comfort limit between the
// safety limits, then "Comfort limit" (Limit), "Safety limits" (Min, Max) and the read-only "Device limits". It runs
// in loomd's setup transaction: zoneSetupBegin {kind: "volumeLimits"}, zoneSetupVolumeLimits {hardMin, hardMax, soft},
// "Reset" = zoneSetupVolumeLimitsReset, Save = zoneSetupSave, Cancel or closing = zoneSetupCancel.
SheetDialog {
    id: root
    property var endpoint: ({})            // zoneSetup.endpoints[] row
    property var output: ({})              // the matching Roon.currentZone output (controlType)
    readonly property var setup: (Roon.zoneSetup && Roon.zoneSetup.setup) || ({})
    readonly property bool mine: !!setup.active && setup.kind === "volumeLimits"
    readonly property var vl: setup.volumeLimits || ({})
    readonly property bool db: output.controlType === "DigitalAttenuationDb"
    readonly property real devMin: Number(endpoint.minVolume !== undefined ? endpoint.minVolume : (output.min || 0))
    readonly property real devMax: Number(endpoint.maxVolume !== undefined ? endpoint.maxVolume : (output.max || 100))
    readonly property real hardMin: vl.hardMin !== null && vl.hardMin !== undefined ? Number(vl.hardMin) : devMin
    readonly property real hardMax: vl.hardMax !== null && vl.hardMax !== undefined ? Number(vl.hardMax) : devMax
    readonly property real soft: vl.soft !== null && vl.soft !== undefined ? Number(vl.soft) : hardMax
    property bool committed: false

    function openFor(ep, out) {
        endpoint = ep || ({});
        output = out || ({});
        committed = false;
        Roon.muse("zoneSetupBegin", { endpoint: endpoint.oid, kind: "volumeLimits" });
        open();
    }
    function num(v) { return (Math.round(v * 10) / 10) + (db ? " dB" : ""); }
    function send(hMin, hMax, s) {
        Roon.muse("zoneSetupVolumeLimits", { hardMin: hMin, hardMax: hMax, soft: Math.max(hMin, Math.min(hMax, s)) });
    }

    title: "Volume limits"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Reset"
            icon.name: "edit-reset"
            enabled: root.mine && !!root.vl.canReset
            onTriggered: Roon.muse("zoneSetupVolumeLimitsReset")
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: root.mine && !!root.setup.hasUnsavedChanges
            onTriggered: { root.committed = true; Roon.muse("zoneSetupSave"); root.close(); }
        }
    ]
    onClosed: if (!committed && root.mine) Roon.muse("zoneSetupCancel")

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            Layout.preferredWidth: Kirigami.Units.gridUnit * 20
            textFormat: Text.StyledText
            text: "Set volume limits for safe and comfortable listening. <a href=\"https://go.roonlabs.com/Roon/Volume_Limits\">Learn more.</a>"
            onLinkActivated: link => Qt.openUrlExternally(link)
            HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon { source: "audio-speakers"; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
            Controls.Label { Layout.fillWidth: true; text: root.endpoint.name || "Unnamed"; font.weight: Font.DemiBold; elide: Text.ElideRight }
        }
        // The comfort limit's handle between the safety limits; the part past it is drawn in the negative colour.
        Controls.Slider {
            id: slider
            Layout.fillWidth: true
            enabled: root.mine
            from: root.hardMin
            to: root.hardMax
            stepSize: root.output.step || 1
            value: root.soft
            onMoved: root.send(root.hardMin, root.hardMax, value)
        }
        // Above the comfort limit: only the + and - buttons go there.
        Item {
            Layout.fillWidth: true
            Layout.topMargin: -Kirigami.Units.smallSpacing
            implicitHeight: 3
            Rectangle {
                x: slider.leftPadding + slider.visualPosition * slider.availableWidth
                width: Math.max(0, slider.leftPadding + slider.availableWidth - x)
                height: parent.height
                radius: height / 2
                color: Kirigami.Theme.negativeTextColor
                opacity: 0.6
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Controls.Label { text: root.num(root.hardMin); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            Item { Layout.fillWidth: true }
            Controls.Label { text: root.num(root.hardMax); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        }

        Block {
            heading: "Comfort limit"
            blurb: "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit."
            NumberBox { label: "Limit"; value: root.soft; lo: root.hardMin; hi: root.hardMax; onPicked: v => root.send(root.hardMin, root.hardMax, v) }
        }
        Block {
            heading: "Safety limits"
            blurb: "Set limits for minimum and maximum volume that reflect the usable volume range for this device."
            RowLayout {
                spacing: Kirigami.Units.largeSpacing
                NumberBox { label: "Min"; value: root.hardMin; lo: root.devMin; hi: root.hardMax; onPicked: v => root.send(v, root.hardMax, root.soft) }
                NumberBox { label: "Max"; value: root.hardMax; lo: root.hardMin; hi: root.devMax; onPicked: v => root.send(root.hardMin, v, root.soft) }
            }
        }
        Block {
            heading: "Device limits"
            blurb: "These are the minimum and maximum Volume limits as reported by your device."
            RowLayout {
                spacing: Kirigami.Units.gridUnit * 2
                ColumnLayout {
                    spacing: 0
                    Controls.Label { text: "Min"; color: Kirigami.Theme.disabledTextColor }
                    Kirigami.Heading { level: 2; text: root.num(root.devMin) }
                }
                ColumnLayout {
                    spacing: 0
                    Controls.Label { text: "Max"; color: Kirigami.Theme.disabledTextColor }
                    Kirigami.Heading { level: 2; text: root.num(root.devMax) }
                }
            }
        }
    }

    component Block: ColumnLayout {
        property string heading
        property string blurb
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading { level: 4; text: parent.heading; Layout.fillWidth: true }
        Controls.Label { Layout.fillWidth: true; text: parent.blurb; wrapMode: Text.Wrap; Layout.preferredWidth: Kirigami.Units.gridUnit * 20; color: Kirigami.Theme.disabledTextColor }
    }
    component NumberBox: ColumnLayout {
        id: nb
        property string label
        property real value
        property real lo
        property real hi
        signal picked(real v)
        spacing: 0
        Controls.Label { text: nb.label; color: Kirigami.Theme.disabledTextColor }
        Controls.SpinBox {
            enabled: root.mine
            from: Math.round(nb.lo * 10)
            to: Math.round(nb.hi * 10)
            stepSize: 10
            value: Math.round(nb.value * 10)
            editable: true
            textFromValue: (v, locale) => String(v / 10)
            valueFromText: (t, locale) => Math.round(Number(t) * 10)
            onValueModified: nb.picked(value / 10)
            Accessible.name: nb.label
        }
    }
}
