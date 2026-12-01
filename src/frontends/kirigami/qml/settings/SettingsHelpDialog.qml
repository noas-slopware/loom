import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's help dialog (dialog_settings_help): "How can we help?", a search field that opens Roon's support search for what was typed,
// and the links "Roon help center" and "Roon community". Put it in the window and call open() from the app menu.
SheetDialog {
    id: root
    function search() {
        const q = field.text.trim();
        if (q !== "")
            Qt.openUrlExternally("https://go.roonlabs.com/Roon/searchsupport/" + encodeURIComponent(q));
    }
    // Screenshot hook.
    function shot() { open(); }

    title: "How can we help?"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.Close
    onAboutToShow: field.text = ""
    onOpened: field.forceActiveFocus()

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
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.SearchField { id: field; Layout.fillWidth: true; placeholderText: "Search"; onAccepted: root.search() }
                    Controls.Button { text: "Search"; icon.name: "system-search"; enabled: field.text.trim() !== ""; onClicked: root.search() }
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormLinkDelegate {
                text: "Roon help center"
                description: "Find help and learn more about Roon"
                url: "https://go.roonlabs.com/Roon/HelpCenter"
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormLinkDelegate {
                text: "Roon community"
                description: "Get help from our support team and community of experts"
                url: "https://go.roonlabs.com/Roon/CommunitySupport"
            }
        }
    }
}
