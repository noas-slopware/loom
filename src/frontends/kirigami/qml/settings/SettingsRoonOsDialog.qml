import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Find Roon OS" (dialog_configure_roonos): Nucleus and Roon OS servers that answered the SOOD query
// (call roonOsScan; prop roonOs {searching, items: [{ip, webPort, url, version, vendor, model, serial}]}). A row
// opens that device's web page. Roon's internet discovery of devices on other subnets is not offered.
SheetDialog {
    id: root
    readonly property var os: Roon.roonOs || ({})
    readonly property var items: os.items || []

    title: "Roon OS Devices"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: 0
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.AbstractFormDelegate {
                hoverEnabled: false
                background: null
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.BusyIndicator {
                        running: root.os.searching === true
                        visible: running
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: root.os.searching === true
                            text: "Searching for Roon OS Server..."
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: "Make sure your Nucleus or Roon OS Server is turned on and connected to your network."
                            color: Kirigami.Theme.disabledTextColor
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
            FormCard.FormLinkDelegate {
                text: "More about Roon OS"
                url: "https://go.roonlabs.com/Roon/RoonOSInfo"
            }
            Repeater {
                model: root.items
                delegate: ColumnLayout {
                    id: dev
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    FormCard.FormDelegateSeparator {}
                    FormCard.FormButtonDelegate {
                        text: [dev.modelData.vendor, dev.modelData.model].filter(x => !!x).join(" ") || "Roon OS Server"
                        description: [dev.modelData.ip, dev.modelData.version ? "Version: " + dev.modelData.version : "", dev.modelData.serial ? "Serial: " + dev.modelData.serial : ""].filter(x => !!x).join("\n")
                        descriptionItem.maximumLineCount: 4
                        icon.name: "network-server"
                        onClicked: Qt.openUrlExternally(dev.modelData.url)
                    }
                }
            }
        }
    }
}
