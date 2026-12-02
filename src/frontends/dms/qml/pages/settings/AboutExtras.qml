import QtQuick
import Loom

// Roon's About tab beyond the server card: the "Device info" popup (popup_version_device_info), one card per Roon
// Bridge (roonBridges, with its update status). Roon's link tiles to its sites and its legal footer are Roon identity: not shown.
Column {
    id: root
    readonly property var srv: Roon.serverSettings.server || ({})
    readonly property var bridges: Roon.roonBridges.items || []
    spacing: 2
    Component.onCompleted: Roon.muse("roonBridgesRefresh")
    function statusText(u) {
        switch (u ? u.status : "") {
        case "upToDate": return "You have the latest version installed.";
        case "checking": return "Checking for an update...";
        case "available": return "An update is ready to be downloaded.";
        case "downloading": return "Downloading..." + (u.progress ? " " + Math.round(u.progress) + "%" : "");
        case "installing": return "Installing...";
        case "pending": return "An update is awaiting relaunch.";
        case "error": return "There was an error checking for an update.";
        default: return "";
        }
    }
    function showInfo(rows) { info.rows = rows; info.open(); }

    ListRow {
        width: parent.width
        height: 56
        first: true; last: true
        onClicked: root.showInfo(root.coreRows())
        StyledText { anchors.left: parent.left; anchors.verticalCenter: parent.verticalCenter; text: "Device info"; font.pixelSize: Ui.fontSizeLarge }
        DIcon { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: "info"; color: Theme.onSurfaceVariant }
    }
    function coreRows() {
        const r = [["Roon Server version", Roon.updates.current || Roon.coreVersion || ""]];
        if (srv.vendorVersion) r.push(["Vendor version", srv.vendorVersion]);
        if (srv.roonOsVersion) r.push(["RoonOS version", srv.roonOsVersion]);
        if (srv.serialNumber) r.push(["Hardware Serial number", srv.serialNumber]);
        if (srv.hardwareVendor) r.push(["Hardware Vendor", srv.hardwareVendor]);
        if (srv.hardwareModel) r.push(["Hardware model", srv.hardwareModel]);
        if (srv.ipAddress) r.push(["IP address", srv.ipAddress]);
        if (srv.osVersion) r.push(["OS version", srv.osVersion]);
        return r;
    }

    // Roon Bridge cards.
    Repeater {
        model: root.bridges
        delegate: ListRow {
            id: br
            required property var modelData
            required property int index
            readonly property var up: modelData.updates || ({})
            width: root.width
            height: brCol.implicitHeight + Ui.spacingM * 2
            interactive: false
            first: index === 0
            last: index === root.bridges.length - 1
            Column {
                id: brCol
                anchors.left: parent.left; anchors.right: brInfo.left; anchors.rightMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: "Roon Bridge"; font.pixelSize: Ui.fontSizeLarge }
                StyledText { width: parent.width; text: (br.modelData.machineName || "") + (br.modelData.ipAddress ? " (" + br.modelData.ipAddress + ")" : ""); color: Theme.onSurfaceVariant }
                StyledText { width: parent.width; text: "Version " + ((br.up.currentVersion || ({})).displayValue || ""); color: Theme.onSurfaceVariant }
                StyledText { width: parent.width; visible: text !== ""; text: root.statusText(br.up); color: br.up.status === "error" ? Theme.error : Theme.onSurfaceVariant }
                LinkText { visible: !!br.up.installVisible; text: "Click here to install"; color: Theme.primary; onActivated: Roon.muse("roonBridgeUpdate", { uniqueId: br.modelData.uniqueId, action: "install" }) }
                LinkText { visible: !!br.up.relaunchVisible; text: "Click here to relaunch"; color: Theme.primary; onActivated: Roon.muse("roonBridgeUpdate", { uniqueId: br.modelData.uniqueId, action: "relaunch" }) }
            }
            DIconButton {
                id: brInfo
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                icon: "info"; tooltip: "Device info"
                onClicked: root.showInfo([["Unique ID", br.modelData.uniqueId || ""], ["IP address", br.modelData.ipAddress || ""], ["OS version", br.modelData.osVersion || ""], ["Machine name", br.modelData.machineName || ""]])
            }
        }
    }

    // popup_version_device_info: "<label>  -  <value>" rows.
    DDialog {
        id: info
        property var rows: []
        heading: "Device info"
        bodySpacing: Ui.spacingXS
        Repeater {
            model: info.rows
            delegate: StyledText { required property var modelData; width: parent.width; text: modelData[0] + "  -  " + modelData[1]; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: info.close() } ]
    }
}
