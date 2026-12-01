import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's support dialog (dialog_settings_help, settings.broo:4420-4460): "How can we help?", a search field that opens
// Roon's support search with the query, then "Roon help center" and "Roon community" with their lines.
SheetDialog {
    id: dlg
    title: "Support"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    onOpened: search.forceActiveFocus()

    function go(url) {
        Qt.openUrlExternally(url);
        dlg.close();
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.bottomMargin: 0
            level: 2
            text: "How can we help?"
        }
        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            autoAccept: false
            onAccepted: if (text.trim() !== "") dlg.go("http://go.roonlabs.com/Roon/searchsupport/" + encodeURIComponent(text.trim()))
        }
        Repeater {
            model: [
                { title: "Roon help center", text: "Find help and learn more about Roon", url: "https://go.roonlabs.com/Roon/HelpCenter", icon: "help-contents" },
                { title: "Roon community", text: "Get help from our support team and community of experts", url: "https://go.roonlabs.com/Roon/CommunitySupport", icon: "system-users" }
            ]
            delegate: Controls.ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                onClicked: dlg.go(modelData.url)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        source: modelData.icon
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: modelData.title; font.weight: Font.DemiBold }
                        Controls.Label { Layout.fillWidth: true; text: modelData.text; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
                    }
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: "internet-services"
                    }
                }
            }
        }
    }
}
