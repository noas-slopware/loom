import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Auto standby" popup: the device, a slider over SupportedAutoSleepSecondsValues with "Never" as the last
// stop, and "Set auto standby" (saves). loomd's setup transaction: zoneSetupBegin {kind: "autoStandby"},
// zoneSetupAutoStandby {seconds | null}, zoneSetupSave; closing without saving is zoneSetupCancel.
SheetDialog {
    id: root
    property var endpoint: ({})
    readonly property var setup: (Roon.zoneSetup && Roon.zoneSetup.setup) || ({})
    readonly property bool mine: !!setup.active && setup.kind === "autoStandby"
    readonly property var stby: setup.autoStandby || ({})
    readonly property var stops: (stby.values || []).concat([null])
    readonly property int stopIndex: Math.max(0, stops.findIndex(v => v === (stby.seconds === undefined ? null : stby.seconds)))
    property bool committed: false

    function openFor(ep) {
        endpoint = ep || ({});
        committed = false;
        Roon.muse("zoneSetupBegin", { endpoint: endpoint.oid, kind: "autoStandby" });
        open();
    }
    function secondsText(s) {
        if (s === null || s === undefined) return "Never";
        if (s < 3600) return Math.round(s / 60) + (Math.round(s / 60) === 1 ? " minute" : " minutes");
        const h = Math.round(s / 360) / 10;
        return h + (h === 1 ? " hour" : " hours");
    }

    title: "Auto standby"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Set auto standby"
            icon.name: "system-suspend"
            enabled: root.mine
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
            text: "Roon will automatically set your device to standby if you haven't played anything recently."
        }
        RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Icon { source: "audio-speakers"; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
            Controls.Label { Layout.fillWidth: true; text: root.endpoint.name || "Unnamed"; font.weight: Font.DemiBold; elide: Text.ElideRight }
        }
        Kirigami.Heading { level: 2; text: root.secondsText(root.stops[root.stopIndex]); Layout.alignment: Qt.AlignHCenter }
        Controls.Slider {
            Layout.fillWidth: true
            enabled: root.mine && root.stops.length > 1
            from: 0
            to: Math.max(1, root.stops.length - 1)
            stepSize: 1
            snapMode: Controls.Slider.SnapAlways
            value: root.stopIndex
            onMoved: Roon.muse("zoneSetupAutoStandby", { seconds: root.stops[Math.round(value)] })
        }
        // Each stop's label; a tap sets that stop.
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.stops
                delegate: Controls.Button {
                    required property var modelData
                    required property int index
                    flat: true
                    checkable: true
                    checked: index === root.stopIndex
                    enabled: root.mine
                    text: root.secondsText(modelData)
                    onClicked: Roon.muse("zoneSetupAutoStandby", { seconds: modelData })
                }
            }
        }
    }
}
