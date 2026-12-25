import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Signing in to a service (settings.broo dialog_setup_tidal / _kkbox / _nugs, win_editaccountinfo, win_listenbrainz_account_info,
// dialog_dropbox_auth_code), over prop `signIn`: the browser for TIDAL, KKBOX and nugs, a name and password for Qobuz, a user token
// for ListenBrainz, a code from Dropbox.
SheetDialog {
    id: root
    property string sid: ""
    property bool asked: false       // the browser opens once per press
    readonly property var row: (Roon.serviceLogins || []).find(s => s.id === sid) || ({})
    readonly property string name: row.name || ""
    readonly property string how: row.signInHow || ""
    readonly property var now: Roon.signIn && Roon.signIn.id === sid ? Roon.signIn : ({})
    readonly property string state_: now.state || ""
    readonly property bool working: state_ === "starting" || state_ === "checking"
    readonly property bool done: state_ === "done"
    readonly property bool typing: !done && (how === "password" || how === "token" || (how === "code" && state_ !== "" && state_ !== "starting"))
    readonly property string url: now.url || ""
    onUrlChanged: if (url !== "" && asked) { asked = false; browse(); }
    function browse() { if (!Roon.mock) Qt.openUrlExternally(url); }
    function openFor(id) {
        sid = id;
        user.text = row.username || "";
        secret.text = "";
        Roon.muse("serviceSignInClear", {});
        open();
    }
    function begin() { asked = true; Roon.muse("serviceSignIn", { id: sid }); }
    function send() {
        const args = { id: sid };
        if (how === "password") { args.username = user.text.trim(); args.password = secret.text; }
        else if (how === "token") args.token = secret.text.trim();
        else args.code = secret.text.trim();
        Roon.muse("serviceLogin", args);
        secret.text = "";
    }
    title: name
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    onClosed: { secret.text = ""; if (state_ === "starting" || state_ === "waiting") Roon.muse("serviceSignInCancel", {}); else Roon.muse("serviceSignInClear", {}); }

    footerActions: done ? [doneAction] : [cancelAction, codeAction, loginAction]
    readonly property Kirigami.Action cancelAction: Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    readonly property Kirigami.Action codeAction: Kirigami.Action { visible: root.how === "code" && root.state_ !== "" && !root.working; text: "I need a code"; onTriggered: root.begin() }
    readonly property Kirigami.Action loginAction: Kirigami.Action {
        visible: root.typing || root.state_ !== "waiting"
        enabled: !root.working && (!root.typing || (secret.text !== "" && (root.how !== "password" || user.text.trim() !== "")))
        text: root.typing ? (root.how === "code" ? "Submit" : "Log in") : root.state_ === "failed" ? "Retry" : "Log in"
        icon.name: "go-next"
        onTriggered: root.typing ? root.send() : root.begin()
    }
    readonly property Kirigami.Action doneAction: Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            visible: !root.done
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            text: root.state_ === "waiting" ? (root.how === "code" ? "Dropbox is open in your browser. Paste its code here." : "Waiting for " + root.name + " login")
                : root.how === "browser" ? "If you already have a " + root.name + " account, log in now."
                : root.how === "password" ? "Enter your " + root.name + " email and password:"
                : root.how === "token" ? "Get your user token from ListenBrainz.org > Settings > User Token."
                : "Loom opens Dropbox in your browser. Allow Roon to use your account, then paste the code Dropbox gives you here."
        }
        Kirigami.LinkButton { visible: root.state_ === "waiting"; text: "Click here if you weren't redirected"; onClicked: root.browse() }
        Controls.BusyIndicator { visible: root.working || (root.state_ === "waiting" && root.how === "browser"); running: visible && root.opened; Layout.alignment: Qt.AlignHCenter }
        Controls.TextField { id: user; visible: root.how === "password" && !root.done; enabled: !root.working; Layout.fillWidth: true; placeholderText: "Email"; Accessible.name: "Email"; inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase; onAccepted: secret.forceActiveFocus() }
        Controls.TextField {
            id: secret
            visible: root.typing
            enabled: !root.working
            Layout.fillWidth: true
            echoMode: root.how === "code" ? TextInput.Normal : TextInput.Password
            placeholderText: root.how === "password" ? "Password" : root.how === "token" ? "User Token" : "Authentication code"
            Accessible.name: placeholderText
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
            onAccepted: if (root.loginAction.enabled) root.send()
        }
        Kirigami.InlineMessage { Layout.fillWidth: true; type: Kirigami.MessageType.Error; text: root.now.error || ""; visible: text !== "" }
        Kirigami.InlineMessage { Layout.fillWidth: true; type: Kirigami.MessageType.Positive; text: "Successfully signed in."; visible: root.done }
    }
}
