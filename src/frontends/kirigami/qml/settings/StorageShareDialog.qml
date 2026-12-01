import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Add network share": the share's location, and the account when it needs one.
// Add -> storageAddShare {path, username, password, workgroup}; the folder picker then lists the share.
Kirigami.Dialog {
    id: root
    title: "Add network share"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    function submit() {
        if (pathField.text.trim() === "")
            return;
        Roon.muse("storageAddShare", { path: pathField.text.trim(), username: userField.text.trim(), password: passField.text, workgroup: groupField.text.trim() });
        close();
        Roon.muse("storageDrives");
    }
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Add"; icon.name: "list-add"; enabled: pathField.text.trim() !== ""; onTriggered: root.submit() }
    ]
    onAboutToShow: { pathField.text = ""; userField.text = ""; passField.text = ""; groupField.text = ""; }
    onOpened: pathField.forceActiveFocus()

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            text: "Please enter the location of network share. You can specify a directory in the share location as well, but it will be ignored."
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label { text: "Network share location"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: pathField; Layout.fillWidth: true; placeholderText: "ex: \\\\host\\share or smb://host/share"; inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly; onAccepted: root.submit() }
        Controls.Label { text: "Username (only if required)"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: userField; Layout.fillWidth: true; inputMethodHints: Qt.ImhNoAutoUppercase }
        Controls.Label { text: "Password"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: passField; Layout.fillWidth: true; echoMode: TextInput.Password }
        Controls.Label { text: "Workgroup"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: groupField; Layout.fillWidth: true; inputMethodHints: Qt.ImhNoAutoUppercase; onAccepted: root.submit() }
    }
}
