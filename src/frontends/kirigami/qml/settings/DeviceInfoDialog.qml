import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Device info" popup (popup_version_device_info): rows written "<label>  -  <value>". For the Server: "Roon Server
// version", the hardware rows (extension, RoonOS and vendor versions, serial number, vendor, model) and "IP address", "OS
// version"; for a Roon Bridge: "Unique ID", "IP address", "OS version", "Machine name". Fill `entries` with [{label, value}]
// (empty values are left out) and open().
SheetDialog {
    id: root
    property var entries: []
    
    title: "Device info"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Layout.preferredWidth: Kirigami.Units.gridUnit * 24
        Repeater {
            model: root.entries
            delegate: Controls.Label {
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 24
                wrapMode: Text.Wrap
                visible: !!modelData.value
                text: modelData.label + "  -  " + modelData.value
            }
        }
    }
}
