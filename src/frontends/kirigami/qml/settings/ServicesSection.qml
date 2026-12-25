import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Services: Roon's two lists, "Connected to your server" (TIDAL, Qobuz, KKBOX, nugs) and "Connected to
// your profile" (Last.fm, ListenBrainz, headed by the profile's name), each row with Roon's status text. A row with
// an account opens its account dialog (last library sync, streaming quality, scrobbling from Live Radio, on / off, log
// out); one without opens the sign-in (ServiceSignInDialog).
ColumnLayout {
    id: root
    readonly property var logins: Roon.serviceLogins || []
    readonly property var serverRows: logins.filter(l => l.connectedTo !== "profile")
    readonly property var profileRows: logins.filter(l => l.connectedTo === "profile")
    readonly property string profileName: profileRows.length > 0 ? (profileRows[0].profileName || "") : ""
    spacing: 0
    Component.onCompleted: Roon.muse("coreLoad")

    // Screenshot and deep-link hook: "service" opens the first signed-in service that has an account dialog.
    function openDialog(which) {
        if (which === "service") {
            const s = logins.find(l => l.signedIn && l.id === "qobuz") || logins.find(l => l.signedIn);
            if (s) account.openFor(s.id);
        } else if (which === "servicescrobble") {
            const s = logins.find(l => l.signedIn && l.id === "lastfm") || logins.find(l => l.id === "lastfm");
            if (s) account.openFor(s.id);
        }
    }

    function icon(s) {
        if (s.signedIn) return "emblem-ok-symbolic";
        if (s.status === "LoginFailed" || s.status === "Suspended" || s.status === "InvalidSubscription" || s.status === "AttemptExpired") return "dialog-warning-symbolic";
        return "";
    }
    function line(s) {
        return [s.statusText || (s.signedIn ? "Signed in" : ""), s.username, s.upgradeText, s.signInNote].filter(x => !!x).join(" · ");
    }

    Component {
        id: serviceRow
        ColumnLayout {
            id: svc
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 0
            readonly property bool hasAccount: !!modelData.canSignOut || !!modelData.signedIn
            readonly property bool can: hasAccount || !!modelData.canSignIn
            FormCard.FormDelegateSeparator { visible: svc.index > 0 }
            FormCard.FormButtonDelegate {
                visible: svc.can
                text: svc.modelData.name || svc.modelData.id
                description: root.line(svc.modelData)
                icon.name: root.icon(svc.modelData)
                onClicked: svc.hasAccount ? account.openFor(svc.modelData.id) : signIn.openFor(svc.modelData.id)
            }
            FormCard.FormTextDelegate {
                visible: !svc.can
                text: svc.modelData.name || svc.modelData.id
                description: root.line(svc.modelData)
                trailing: Kirigami.Icon {
                    visible: source !== ""
                    implicitWidth: Kirigami.Units.iconSizes.smallMedium
                    implicitHeight: implicitWidth
                    source: root.icon(svc.modelData)
                    color: Kirigami.Theme.negativeTextColor
                }
            }
        }
    }

    FormCard.FormHeader { title: "Connected to your server" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: root.logins.length === 0
            text: "No services reported yet."
            description: "They appear once Loom is connected to your Roon Core."
        }
        Repeater { model: root.serverRows; delegate: serviceRow }
    }

    FormCard.FormHeader { title: "Connected to your profile"; visible: root.profileRows.length > 0 }
    FormCard.FormCard {
        visible: root.profileRows.length > 0
        FormCard.FormTextDelegate {
            visible: root.profileName !== ""
            text: root.profileName
            description: "Last.fm and ListenBrainz belong to this profile."
        }
        FormCard.FormDelegateSeparator { visible: root.profileName !== "" }
        Repeater { model: root.profileRows; delegate: serviceRow }
    }

    ServiceAccountDialog { id: account; onSignIn: id => signIn.openFor(id) }
    ServiceSignInDialog { id: signIn }
}
