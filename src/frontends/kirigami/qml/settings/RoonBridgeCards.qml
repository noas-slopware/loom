import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// One card per Roon Bridge on the network (roon_bridges.all): "Roon Bridge", "<machine name> (<ip>)", "Version <v> - Read Change
// Log", the update status, "Click here to install" and "Click here to relaunch". Prop `roonBridges` {items}; `roonBridgesRefresh`
// asks again (Roon does when the About tab is shown); `roonBridgeUpdate {uniqueId, action, mode?}` drives a card.
ColumnLayout {
    id: root
    readonly property var items: Roon.roonBridges.items || []
    property var current: null
    spacing: 0
    Component.onCompleted: Roon.muse("roonBridgesRefresh")

    function bridgeRows(b) {
        return [{ label: "Roon Bridge version", value: b.updates && b.updates.currentVersion ? b.updates.currentVersion.displayValue : "" },
                { label: "Unique ID", value: b.uniqueId || "" }, { label: "IP address", value: b.ipAddress || "" },
                { label: "OS version", value: b.osVersion || "" }, { label: "Machine name", value: b.machineName || "" }];
    }
    function act(b, action, extra) { Roon.muse("roonBridgeUpdate", Object.assign({ uniqueId: b.uniqueId, action: action }, extra || {})); }
    // Screenshot hook: the info popup and the mode popup of the first bridge.
    function openDialog(which) {
        if (items.length === 0) return;
        if (which === "bridgeinfo") { info.entries = bridgeRows(items[0]); info.open(); }
        else if (which === "bridgemode") { current = items[0]; modeDialog.mode = items[0].updates.updateMode || ""; modeDialog.open(); }
    }

    Repeater {
        model: root.items
        delegate: ColumnLayout {
            id: card
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            readonly property var up: modelData.updates || ({})
            FormCard.FormHeader { title: "Roon Bridge" }
            FormCard.FormCard {
                UpdateCardBody {
                    title: card.modelData.machineName + " (" + card.modelData.ipAddress + ")"
                    version: "Version " + (card.up.currentVersion ? card.up.currentVersion.displayValue : "")
                    status: card.up.status || ""
                    progress: card.up.progress
                    disabled: !card.up.supported
                    installVisible: !!card.up.installVisible
                    relaunchVisible: !!card.up.relaunchVisible
                    hasChangeLog: !!card.up.changeLogUrl
                    onInstallClicked: root.act(card.modelData, "downloadAndInstall")
                    onRelaunchClicked: root.act(card.modelData, "relaunch")
                    onCheckClicked: root.act(card.modelData, "check")
                    onChangeLogClicked: Qt.openUrlExternally(card.up.changeLogUrl)
                    onGearClicked: { root.current = card.modelData; modeDialog.mode = card.up.updateMode || ""; modeDialog.open(); }
                    onInfoClicked: { info.entries = root.bridgeRows(card.modelData); info.open(); }
                }
            }
        }
    }

    UpdateModeDialog {
        id: modeDialog
        onPicked: mode => { if (root.current) root.act(root.current, "setUpdateMode", { mode: mode }); }
    }
    DeviceInfoDialog { id: info }
}
