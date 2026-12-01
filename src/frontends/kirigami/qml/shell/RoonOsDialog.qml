import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Configure Roon OS devices" (dialog_configure_roonos): roonOsScan asks the network for Roon OS devices for
// 10 s; prop roonOs {searching, items: [{ip, url, version, vendor, model, serial}]}; a row opens the device's web page.
SheetDialog {
    id: dlg
    readonly property var os: Roon.roonOs || ({})
    readonly property var items: os.items || []
    function openScan() { Roon.muse("roonOsScan"); open(); }
    title: "Roon OS Devices"
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        ColumnLayout {
            visible: dlg.items.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            RowLayout {
                visible: !!dlg.os.searching
                Controls.BusyIndicator { running: parent.visible }
                Controls.Label { text: "Searching for Roon OS Server..." }
            }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Make sure your Nucleus or Roon OS Server is turned on and connected to your network."
            }
        }
        Repeater {
            model: dlg.items
            delegate: Controls.ItemDelegate {
                id: dev
                required property var modelData
                Layout.fillWidth: true
                onClicked: Qt.openUrlExternally(modelData.url)
                contentItem: ColumnLayout {
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; font.weight: Font.DemiBold; text: [dev.modelData.vendor, dev.modelData.model].filter(x => !!x).join(" ") || dev.modelData.ip }
                    Controls.Label { Layout.fillWidth: true; visible: !!dev.modelData.version; text: "Version: " + dev.modelData.version }
                    Controls.Label { Layout.fillWidth: true; visible: !!dev.modelData.serial; text: "Serial: " + dev.modelData.serial; color: Kirigami.Theme.disabledTextColor }
                }
            }
        }
        Kirigami.LinkButton {
            Layout.margins: Kirigami.Units.largeSpacing
            text: "More about Roon OS"
            onClicked: Qt.openUrlExternally("https://go.roonlabs.com/Roon/RoonOSInfo")
        }
    }
}
