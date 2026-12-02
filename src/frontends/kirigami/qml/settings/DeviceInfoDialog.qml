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
    readonly property var shown: entries.filter(e => !!e.value)

    title: "Device info"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    // Static rows (up to ten, Roon's longest list has nine): rows made by a Repeater left the sheet at its empty height.
    component InfoRow: Controls.Label {
        property int n: 0
        readonly property var entry: n < root.shown.length ? root.shown[n] : null
        Layout.fillWidth: true
        Layout.maximumWidth: Kirigami.Units.gridUnit * 24
        visible: !!entry
        wrapMode: Text.Wrap
        text: entry ? entry.label + "  -  " + entry.value : ""
    }
    Kirigami.FormLayout {
        InfoRow { n: 0 }
        InfoRow { n: 1 }
        InfoRow { n: 2 }
        InfoRow { n: 3 }
        InfoRow { n: 4 }
        InfoRow { n: 5 }
        InfoRow { n: 6 }
        InfoRow { n: 7 }
        InfoRow { n: 8 }
        InfoRow { n: 9 }
    }
}
