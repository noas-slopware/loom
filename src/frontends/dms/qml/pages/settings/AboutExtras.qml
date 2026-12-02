import QtQuick
import Loom

// Roon's About tab beyond the server card: the "Device info" popup (popup_version_device_info), one card per Roon
// Bridge (roonBridges, with its update status and links), the link tiles to Roon's sites and the small legal links.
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
                Row {
                    spacing: Ui.spacingXS
                    StyledText { text: "Version " + ((br.up.currentVersion || ({})).displayValue || "") + " -"; color: Theme.onSurfaceVariant }
                    LinkText { visible: !!br.up.changeLogUrl; text: "Read Change Log"; color: Theme.primary; onActivated: Ui.openWebLink(br.up.changeLogUrl) }
                }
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

    // Roon's tiles and links (settings_about).
    Repeater {
        model: [
            { t: "Roon", d: "Learn more about Roon’s features and how to get the most out of your listening.", u: "http://www.roonlabs.com" },
            { t: "Roon Store", d: "Shop a curated selection of audio gear that works amazingly well with Roon.", u: "https://go.roonlabs.com/Roon/about-roonstore" },
            { t: "Nucleus", d: "The silent, high-performance, power efficient Roon Server, designed by the Roon team.", u: "https://go.roonlabs.com/Roon/about-nucleus" },
            { t: "Roon ARC", d: "Download Roon ARC to access your library from anywhere.", u: "https://go.roonlabs.com/Roon/about-arc" },
            { t: "Roon Bridge", d: "Expand your Roon system by adding audio playback to your other devices.", u: "https://go.roonlabs.com/Roon/about-roonbridge" },
            { t: "ROCK", d: "Build your own Intel-based Roon Server using our do-it-yourself Roon OS installer.", u: "https://go.roonlabs.com/Roon/about-rock" },
            { t: "Roon Ready", d: "Learn about Roon’s streaming technology and the hundreds of products that use it.", u: "https://go.roonlabs.com/Roon/about-roonready" },
            { t: "Roon Tested", d: "Find out more about compatible audio devices from over 200 audio brands.", u: "https://go.roonlabs.com/Roon/about-roontested" },
            { t: "Partners", d: "Learn about hundreds of audio manufacturers that work with Roon.", u: "https://go.roonlabs.com/Roon/about-partners" }
        ]
        delegate: ListRow {
            required property var modelData
            required property int index
            width: root.width
            height: tileCol.implicitHeight + Ui.spacingM * 2
            first: index === 0
            last: index === 8
            onClicked: Ui.openWebLink(modelData.u)
            Column {
                id: tileCol
                anchors.left: parent.left; anchors.right: parent.right; anchors.rightMargin: 32; anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: modelData.t; font.pixelSize: Ui.fontSizeLarge; color: Theme.primary }
                StyledText { width: parent.width; text: modelData.d; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
            DIcon { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: "open_in_new"; size: Ui.iconSizeMedium; color: Theme.onSurfaceVariant }
        }
    }
    Row {
        spacing: Ui.spacingL
        topPadding: Ui.spacingM
        bottomPadding: Ui.spacingM
        LinkText { text: "Privacy policy"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/privacypolicy") }
        LinkText { text: "Terms and conditions"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/termsconditions") }
    }
    // The links of Roon's about footer and copyright window: open source, the change logs and the data credits.
    Flow {
        width: root.width
        spacing: Ui.spacingL
        bottomPadding: Ui.spacingM
        LinkText { text: "Open source"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/oss") }
        LinkText { text: "Open source components"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://roonlabs.com/open-source-components/") }
        LinkText { text: "Change log"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/changelog") }
        LinkText { text: "Roon Bridge change log"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/bridgechangelog?branch=production") }
        LinkText { text: "MusicBrainz"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("https://musicbrainz.org/") }
        LinkText { text: "CC0"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("https://go.roonlabs.com/Roon/MBzCC0") }
        LinkText { text: "Xiph.Org"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; onActivated: Ui.openWebLink("http://www.xiph.org/") }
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
