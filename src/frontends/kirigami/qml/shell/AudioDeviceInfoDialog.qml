import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's device info popup (menu_audiodevice_info): opened from a Settings > Audio tile's "Device info" and from Zone
// settings' "DEVICE INFO". The device's name, then what loomd sends in deviceInfo: "Serial number" (Songcast Direct),
// "Version" (not Devialet / Songcast Direct), "RAAT SDK version", Songcast Direct's "Vendor", "Model", "Software
// version", "Room name", the "Configure device" link, Devialet's firmware note and "Network info".
SheetDialog {
    id: root
    property var device: ({})
    readonly property var info: device.deviceInfo || ({})
    readonly property string kind: device.deviceType || ""
    readonly property bool songcast: kind.indexOf("Songcast") >= 0 || device.kind === "Linn"
    readonly property bool devialet: kind.indexOf("Devialet") >= 0
    function openFor(d) { device = d || ({}); open(); }

    title: device.zoneName || device.name || ""
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.FormLayout {
            Layout.fillWidth: true
            Controls.Label { visible: root.songcast && !!root.info.serial; Kirigami.FormData.label: "Serial number:"; text: root.info.serial || "" }
            Controls.Label { visible: !root.songcast && !root.devialet && !!root.info.version; Kirigami.FormData.label: "Version:"; text: root.info.version || "" }
            Controls.Label { visible: !!root.info.raatVersion; Kirigami.FormData.label: "RAAT SDK version:"; text: root.info.raatVersion || "" }
            Controls.Label { visible: root.songcast && !!root.info.vendor; Kirigami.FormData.label: "Vendor:"; text: root.info.vendor || "" }
            Controls.Label { visible: root.songcast && !!root.info.model; Kirigami.FormData.label: "Model:"; text: root.info.model || "" }
            Controls.Label { visible: root.songcast && !!root.info.softwareVersion; Kirigami.FormData.label: "Software version:"; text: root.info.softwareVersion || "" }
            Controls.Label { visible: root.songcast && !!root.info.roomName; Kirigami.FormData.label: "Room name:"; text: root.info.roomName || "" }
            Controls.Label {
                visible: root.devialet && (!!root.info.networkText || !!root.info.signalText)
                Kirigami.FormData.label: "Network info:"
                text: [root.info.networkText || "", root.info.signalText || ""].filter(s => s !== "").join("\n")
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.devialet && !!root.info.firmwareUpdateRecommended
            wrapMode: Text.Wrap
            color: Kirigami.Theme.neutralTextColor
            text: root.info.firmwareText || "Please update your Expert to the latest firmware version available from Devialet."
        }
        Controls.Button {
            visible: !!root.info.configUrl
            icon.name: "internet-services"
            text: "Configure device"
            onClicked: Qt.openUrlExternally(root.info.configUrl)
        }
    }
}
