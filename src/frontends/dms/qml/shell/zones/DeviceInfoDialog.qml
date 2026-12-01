import QtQuick
import Loom

// Roon's device info popup (menu_audiodevice_info), from Settings > Audio's "Device info" and Zone
// settings' "DEVICE INFO": the device name, "Serial number" (Songcast Direct), "Version", "RAAT SDK
// version", the Songcast Direct facts, Devialet's firmware note and network line, and "Configure
// device" when the device has a web page (audioDevices[].deviceInfo).
DDialog {
    id: root
    property var device: ({})
    readonly property var info: device.deviceInfo || ({})
    heading: device.name || ""
    dialogWidth: 380
    function openFor(d) { device = d || ({}); open(); }
    readonly property var facts: [
        ["Serial number", info.serial], ["Version", info.version], ["RAAT SDK version", info.raatVersion],
        ["Vendor", info.vendor], ["Model", info.model], ["Product Id", info.productId],
        ["Software version", info.softwareVersion], ["Room name", info.roomName]
    ].filter(f => !!f[1])
    Repeater {
        model: root.facts
        delegate: Column {
            required property var modelData
            width: parent.width
            StyledText { text: modelData[0]; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: parent.width; text: String(modelData[1]) }
        }
    }
    StyledText {
        visible: !!root.info.firmwareUpdateRecommended
        width: parent.width
        text: root.info.firmwareText || "Please update your Expert to the latest firmware version available from Devialet."
        color: Theme.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Column {
        visible: !!root.info.networkText
        width: parent.width
        StyledText { text: "Network info"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        StyledText { width: parent.width; text: root.info.networkText || "" }
        StyledText { width: parent.width; visible: text !== ""; text: root.info.signalText || ""; color: Theme.onSurfaceVariant }
    }
    StyledText { visible: root.facts.length === 0 && !root.info.networkText; text: "No info"; color: Theme.onSurfaceVariant }
    buttons: [
        DButton { visible: !!root.info.configUrl; variant: "tonal"; iconName: "open_in_new"; text: "Configure device"; onClicked: Ui.openWeb(root.info.configUrl) },
        DButton { variant: "text"; text: "Close"; onClicked: root.close() }
    ]
}
