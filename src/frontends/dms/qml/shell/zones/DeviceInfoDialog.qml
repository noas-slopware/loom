import QtQuick
import Loom
import qs.DCommon.Common

// Roon's device info popup (menu_audiodevice_info), from Settings > Audio's "Device info" and Zone
// settings' "DEVICE INFO": the device name, "Serial number" (Songcast Direct), "Version", "RAAT SDK
// version", the Songcast Direct facts, Devialet's firmware note and network line, and "Configure
// device" when the device has a web page (audioDevices[].deviceInfo).
LoomDialog {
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
            LineText { text: modelData[0]; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { width: parent.width; text: String(modelData[1]) }
        }
    }
    LineText {
        visible: !!root.info.firmwareUpdateRecommended
        width: parent.width
        text: root.info.firmwareText || "Please update your Expert to the latest firmware version available from Devialet."
        color: Style.error
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Column {
        visible: !!root.info.networkText
        width: parent.width
        LineText { text: "Network info"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
        LineText { width: parent.width; text: root.info.networkText || "" }
        LineText { width: parent.width; visible: text !== ""; text: root.info.signalText || ""; color: Style.onSurfaceVariant }
    }
    LineText { visible: root.facts.length === 0 && !root.info.networkText; text: "No info"; color: Style.onSurfaceVariant }
    buttons: [
        LoomButton { visible: !!root.info.configUrl; variant: "tonal"; iconName: "open_in_new"; text: "Configure device"; onClicked: Ui.openWeb(root.info.configUrl) },
        LoomButton { variant: "text"; text: "Close"; onClicked: root.close() }
    ]
}
