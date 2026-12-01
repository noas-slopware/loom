import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Need help finding your Roon Server?" (ui.broox, win_need_help_finding_core): its check-list, a field
// for an IP address or hostname to scan, and "Scan". The text is Roon's, with Loom where Roon names its app.
// Scan -> Roon.connectManualCore(host); an empty field says what Roon says.
SheetDialog {
    id: root
    property bool invalid: false
    title: "Need help finding your Roon Server?"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    function submit() {
        const h = field.text.trim();
        root.invalid = h === "";
        if (root.invalid)
            return;
        Roon.connectManualCore(h);
        close();
    }
    customFooterActions: [
        Kirigami.Action { text: "Clear"; icon.name: "edit-clear"; visible: Roon.manualCoreHost !== ""; onTriggered: { Roon.connectManualCore(""); root.close(); } },
        Kirigami.Action { text: "Scan"; icon.name: "edit-find"; onTriggered: root.submit() }
    ]
    onAboutToShow: { field.text = Roon.manualCoreHost; root.invalid = false; }
    onOpened: { field.forceActiveFocus(); field.selectAll(); }

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: Kirigami.Units.gridUnit * 26; wrapMode: Text.Wrap; text: "To connect to a Roon Server on another device, please check that:" }
        component Item1: Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.leftMargin: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            textFormat: Text.RichText
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
        Item1 { text: "\u2022 This Loom is connected to your network." }
        Item1 { text: "\u2022 The other device is powered on and connected to your network." }
        Item1 { text: "\u2022 Roon Server is running on the other device." }
        Item1 { text: "\u2022 Roon Server on the other device is configured to accept <a href=\"http://go.roonlabs.com/Roon/configureserver\">Remote connections</a>." }
        Controls.Label {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            wrapMode: Text.Wrap
            text: "If you're sure everything else is working properly, you can also suggest an IP address or hostname for us to scan."
        }
        Controls.TextField {
            id: field
            Layout.fillWidth: true
            placeholderText: "IP address or hostname   (ex. 1.2.3.4)"
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
            onAccepted: root.submit()
            onTextEdited: root.invalid = false
        }
        Controls.Label {
            visible: root.invalid
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: "Please enter a valid IP address or hostname to scan"
        }
    }
}
