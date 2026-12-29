import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Signing in to a service (settings.broo dialog_setup_tidal / _kkbox / _nugs, win_editaccountinfo, win_listenbrainz_account_info,
// dialog_dropbox_auth_code), over prop `signIn`: the browser for TIDAL, KKBOX and nugs, a name and password for Qobuz, a user token
// for ListenBrainz, a code from Dropbox.
LoomDialog {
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
    readonly property string url: now.url || ""
    onUrlChanged: if (url !== "" && asked) { asked = false; Ui.openExternal(url); }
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
    heading: name
    onClosed: { secret.text = ""; if (state_ === "starting" || state_ === "waiting") Roon.muse("serviceSignInCancel", {}); else Roon.muse("serviceSignInClear", {}); }

    component Line: LineText { width: parent ? parent.width : 0; wrapMode: Text.WordWrap; elide: Text.ElideNone }

    Line {
        visible: !root.done && root.state_ !== "waiting"
        color: Style.onSurfaceVariant
        text: root.how === "browser" ? "If you already have a " + root.name + " account, log in now."
            : root.how === "password" ? "Enter your " + root.name + " email and password:"
            : root.how === "token" ? "Get your user token from ListenBrainz.org > Settings > User Token."
            : "Loom opens Dropbox in your browser. Allow Roon to use your account, then paste the code Dropbox gives you here."
    }
    Line { visible: root.state_ === "waiting"; text: root.how === "code" ? "Dropbox is open in your browser. Paste its code here." : "Waiting for " + root.name + " login" }
    LinkText { visible: root.state_ === "waiting"; text: "Click here if you weren't redirected"; color: Style.primary; onActivated: Ui.openExternal(root.url) }
    DLoadingIndicator { visible: root.working || (root.state_ === "waiting" && root.how === "browser"); running: visible && root.opened; anchors.horizontalCenter: parent.horizontalCenter }
    LoomTextField { id: user; visible: root.how === "password" && !root.done; enabled: !root.working; width: parent.width; labelText: "Email"; inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase; onAccepted: secret.focusAndSelect() }
    LoomTextField {
        id: secret
        visible: !root.done && (root.how === "password" || root.how === "token" || (root.how === "code" && root.state_ !== "" && root.state_ !== "starting"))
        enabled: !root.working
        width: parent.width
        echoMode: (root.how !== "code") ? TextInput.Password : TextInput.Normal
        labelText: root.how === "password" ? "Password" : root.how === "token" ? "User Token" : "Authentication code"
        inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onAccepted: if (text !== "") root.send()
    }
    Rectangle {
        visible: !!root.now.error
        width: parent.width
        height: why.implicitHeight + Style.spacingM * 2
        radius: Style.cornerRadiusM
        color: Style.errorContainer
        LineText { id: why; x: Style.spacingL; width: parent.width - x * 2; anchors.verticalCenter: parent.verticalCenter; text: root.now.error || ""; color: Style.onErrorContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    }
    Row {
        visible: root.done
        spacing: Style.spacingM
        DIcon { size: Style.iconSize; name: "check_circle"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
        LineText { anchors.verticalCenter: parent.verticalCenter; text: "Successfully signed in." }
    }
    buttons: [
        LoomButton { visible: !root.done; variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { visible: root.how === "code" && !root.done && root.state_ !== "" && !root.working; variant: "text"; text: "I need a code"; onClicked: root.begin() },
        LoomButton { visible: !root.done && (root.how === "browser" || (root.how === "code" && root.state_ === "")) && root.state_ !== "waiting"; variant: "filled"; enabled: !root.working; text: root.state_ === "failed" ? "Retry" : "Log in"; onClicked: root.begin() },
        LoomButton { visible: !root.done && secret.visible; variant: "filled"; enabled: !root.working && secret.text !== "" && (root.how !== "password" || user.text.trim() !== ""); text: root.how === "code" ? "Submit" : "Log in"; onClicked: root.send() },
        LoomButton { visible: root.done; variant: "filled"; text: "Done"; onClicked: root.close() }
    ]
}
