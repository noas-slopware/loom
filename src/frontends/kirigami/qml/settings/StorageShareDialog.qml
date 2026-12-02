import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_add_share`: the share's location and, when it needs one, the account. Add -> storageAddShare
// {path, username, password, workgroup}. loomd answers with a `message` when the share can't be reached and re-sends
// storageBrowse (the drive list) either way: the dialog shows Roon's error line under the fields and stays open on an
// error, and closes when the drive list comes back without one. Help opens Roon's page on adding paths.
SheetDialog {
    id: root
    // Roon's phone layout calls the dialog just "Add".
    title: sheet ? "Add" : "Add network share"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    property string error: ""
    property bool pending: false
    property int waitSeq: 0
    // loomd's wording of the share errors -> Roon's.
    readonly property var errorTexts: ({
        "The username or password is wrong.": "Could not connect to share: Unauthorized",
        "This account does not have access to it.": "Could not connect to share: This account does not have access to it",
        "This share doesn't allow guest access.": "Could not connect to share: Windows does not allow guest access. Enter the user name and password of an account on the server",
        "Invalid network path specified.": "Invalid network path specified",
        "Host not found.": "Could not connect to share: Host not found",
        "Invalid path specified.": "Invalid network path specified",
        "Network error: please check your connection.": "Network error: Please check your connection",
        "Network time out: please check your connection.": "Network time out: Please check your connection"
    })
    function submit() {
        if (pathField.text.trim() === "")
            return;
        error = "";
        waitSeq = Number((Roon.callResult || {}).seq) || 0;
        pending = true;
        Roon.muse("storageAddShare", { path: pathField.text.trim(), username: userField.text.trim(), password: passField.text, workgroup: groupField.text.trim() });
    }
    customFooterActions: [
        Kirigami.Action { text: "Help"; icon.name: "help-contextual"; onTriggered: Qt.openUrlExternally("http://go.roonlabs.com/Roon/kbaddingpaths") },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Add"; icon.name: "list-add"; enabled: pathField.text.trim() !== "" && !root.pending; onTriggered: root.submit() }
    ]
    onAboutToShow: { pathField.text = ""; userField.text = ""; passField.text = ""; groupField.text = ""; error = ""; pending = false; }
    onOpened: pathField.forceActiveFocus()

    Connections {
        target: Roon
        // Roon's per-reason banner: callResult {call: storageAddShare, seq, ok, text}; ok closes the dialog.
        function onCallResultChanged() {
            const r = Roon.callResult || ({});
            if (!root.pending || r.call !== "storageAddShare" || (Number(r.seq) || 0) <= root.waitSeq)
                return;
            root.pending = false;
            if (r.ok)
                root.close();
            else
                root.error = r.text || "There was an Unexpected error: " + (r.status || "");
        }
        function onMessage(text) {
            if (!root.pending)
                return;
            root.error = root.errorTexts[text] || ("There was an Unexpected error: " + text);
        }
        function onStorageBrowseChanged() {
            if (!root.pending)
                return;
            root.pending = false;
            if (root.error === "")
                root.close();
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            text: "Please enter the location of network share."
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            text: "You can specify a directory in the share location as well, but it will be ignored."
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label { text: "Network share location"; Layout.topMargin: Kirigami.Units.smallSpacing; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: pathField; Layout.fillWidth: true; placeholderText: "ex: \\\\host\\share or smb://host/share"; inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly; onAccepted: root.submit() }
        Controls.Label { text: "Username"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: userField; Layout.fillWidth: true; placeholderText: "only if required"; inputMethodHints: Qt.ImhNoAutoUppercase }
        Controls.Label { text: "Password"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: passField; Layout.fillWidth: true; echoMode: TextInput.Password }
        Controls.Label { text: "Workgroup"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: groupField; Layout.fillWidth: true; placeholderText: "only if required"; inputMethodHints: Qt.ImhNoAutoUppercase; onAccepted: root.submit() }
        Controls.Label {
            visible: root.error !== ""
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 24
            wrapMode: Text.Wrap
            color: Kirigami.Theme.negativeTextColor
            text: root.error
        }
    }
}
