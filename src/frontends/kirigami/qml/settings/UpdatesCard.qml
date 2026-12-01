import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > About > Roon Server: the update card of Roon's About tab. Version, the status in Roon's words, the gear with the
// update mode popup (coreSetUpdateMode), the info button with "Device info", "Click here to install" / "Click here to relaunch",
// "Check for updates" and "Read change log". Prop `updates`; commands updatesCheck, updatesInstall, updatesRelaunch,
// updatesChangeLog. Roon has no confirm on the install link, so there is none here either.
ColumnLayout {
    id: root
    readonly property var up: Roon.updates
    readonly property var ss: Roon.serverSettings
    readonly property var server: ss.server || ({})
    readonly property bool online: Roon.internalLink === "connected"
    readonly property bool shown: !!up.supported || !online
    visible: shown
    spacing: 0

    function deviceRows() {
        const s = root.server, model = s.hardwareModel || "";
        const rows = [{ label: "Roon Server version", value: root.up.current || "" }];
        if (model) {
            rows.push({ label: model + " extension version", value: s.firmwareVersion || "" });
            rows.push({ label: "RoonOS version", value: s.roonOsVersion || "" });
            rows.push({ label: "Vendor version", value: s.vendorVersion || "" });
            rows.push({ label: "Hardware Serial number", value: s.serialNumber || "" });
            rows.push({ label: "Hardware Vendor", value: s.hardwareVendor || "" });
            rows.push({ label: "Hardware model", value: model });
        }
        rows.push({ label: "IP address", value: s.ipAddress || "" });
        rows.push({ label: "OS version", value: s.osVersion || "" });
        return rows;
    }
    // Screenshot and deep-link hook: "updatemode" and "deviceinfo".
    function openDialog(which) {
        if (which === "updatemode") { modeDialog.mode = ss.setup && ss.setup.update ? ss.setup.update.mode : ""; modeDialog.open(); }
        else if (which === "deviceinfo") { const r = deviceRows(); info.entries = r; info.open(); }
    }

    FormCard.FormHeader { title: "Roon Server" }
    FormCard.FormCard {
        UpdateCardBody {
            title: root.server.name || root.server.coreName || "Roon Server"
            version: root.up.current || ""
            status: root.up.status || ""
            progress: root.up.progress
            disabled: !!root.up.disabled
            waiting: !root.online
            showGear: !!(root.ss.setup && root.ss.setup.update && root.ss.setup.update.supported)
            hasChangeLog: !!root.up.hasChangeLog
            onInstallClicked: Roon.muse("updatesInstall")
            onRelaunchClicked: Roon.muse("updatesRelaunch")
            onCheckClicked: Roon.muse("updatesCheck")
            onChangeLogClicked: { Roon.muse("updatesChangeLog"); changeLog.open(); }
            onGearClicked: root.openDialog("updatemode")
            onInfoClicked: root.openDialog("deviceinfo")
        }
    }

    UpdateModeDialog {
        id: modeDialog
        onPicked: mode => Roon.muse("coreSetUpdateMode", { mode: mode })
    }
    DeviceInfoDialog { id: info }
    SheetDialog {
        id: changeLog
        title: root.up.available || root.up.current || "Roon Server"
        preferredWidth: Kirigami.Units.gridUnit * 30
        preferredHeight: Kirigami.Units.gridUnit * 28
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        Controls.ScrollView {
            implicitHeight: Kirigami.Units.gridUnit * 20
            Controls.Label {
                width: changeLog.availableWidth - Kirigami.Units.gridUnit * 2
                visible: !!root.up.changeLog
                wrapMode: Text.Wrap
                text: root.up.changeLog || ""
            }
            Controls.BusyIndicator {
                anchors.centerIn: parent
                running: visible
                visible: !root.up.changeLog
            }
        }
    }
}
