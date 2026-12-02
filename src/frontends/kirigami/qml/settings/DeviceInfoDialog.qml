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

    // One label with a line per row, on the dialog's left edge (a FormLayout without labels centred the rows with a wide
    // indent). It is never empty-high, unlike rows hidden until `entries` arrive: content that starts 0 px high leaves
    // Kirigami.Dialog's scroll area at that height (rows made by a Repeater or shown later never appeared).
    Controls.Label {
        id: lbl
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        // Whole-pixel lines, a smallSpacing apart like separate rows (a proportional 1.2 left the content a fraction of a
        // pixel taller than the dialog, which then showed a scroll bar).
        lineHeightMode: Text.FixedHeight
        lineHeight: Math.ceil(fm.height) + Kirigami.Units.smallSpacing
        FontMetrics { id: fm; font: lbl.font }
        text: root.shown.map(e => e.label + "  -  " + e.value).join("\n")
    }
}
