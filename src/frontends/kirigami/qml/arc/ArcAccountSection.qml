import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami
import "ArcFmt.js" as Fmt

// Settings > Account in Loom ARC: the Roon Server and the account it comes from, who listens, Offline mode, and the ways out.
ColumnLayout {
    id: root
    spacing: 0
    function openDialog(which) {
        if (which === "signout") signOut.open();
        else if (which === "disconnect") disconnectDialog.open();
    }
    readonly property var core: ArcApi.cores.find(c => c.coreId === Roon.coreId) || ({})
    readonly property var conn: ArcApi.connection
    readonly property var profiles: Roon.profiles || []

    FormCard.FormHeader { title: "Roon Server" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            icon.name: "computer-symbolic"
            text: Roon.coreName || root.core.name || "No Roon Server"
            description: [Roon.coreVersion || root.core.displayVersion || "",
                          ArcApi.offline.forced ? "Offline mode is on" : ({ connected: "Connected", connecting: "Connecting…", unreachable: "Can't be reached, trying again", error: "Error", idle: "Not connected" })[root.conn.state] || ""]
                         .filter(t => t !== "").join(" · ") + (root.conn.error ? "\n" + root.conn.error : "")
        }
        FormCard.FormDelegateSeparator { visible: reconnect.visible }
        FormCard.FormButtonDelegate {
            id: reconnect
            visible: root.conn.state !== "connected" && !ArcApi.offline.forced
            icon.name: "view-refresh"
            text: "Reconnect"
            onClicked: Roon.reconnect()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            id: offlineSwitch
            text: "Offline mode"
            description: "Only your downloads play, and nothing is sent to your Roon Server."
            checked: !!ArcApi.offline.forced
            onToggled: { ArcApi.call("setOfflineMode", { on: checked }); checked = Qt.binding(() => !!ArcApi.offline.forced); }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: "folder-sync"
            text: "Sync now"
            description: "Get your library's changes from the Roon Server."
            enabled: root.conn.state === "connected"
            onClicked: ArcApi.request("sync", {}, (ok, r) => ArcApi.say(ok ? "Your library is syncing." : String(r)))
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: "network-disconnect"
            text: "Disconnect"
            description: "Choose a different Roon Server."
            enabled: (Roon.coreId || "") !== ""
            onClicked: disconnectDialog.open()
        }
    }

    FormCard.FormHeader { title: "Profile"; visible: root.profiles.length > 0 }
    FormCard.FormCard {
        visible: root.profiles.length > 0
        FormCard.FormComboBoxDelegate {
            text: "Who's listening"
            description: "Library, history and picks are this profile's."
            model: root.profiles.map(p => p.name)
            currentIndex: root.profiles.findIndex(p => p.id === Roon.profileId)
            enabled: root.profiles.length > 1
            onActivated: index => Roon.chooseProfile(root.profiles[index].id)
        }
    }

    FormCard.FormHeader { title: "Roon account" }
    FormCard.FormCard {
        FormCard.FormTextDelegate { icon.name: "im-user"; text: "Signed in as"; description: ArcApi.session.email || "" }
        FormCard.FormDelegateSeparator {}
        FormCard.FormComboBoxDelegate {
            text: "Language of Roon's texts"
            description: "Genres, roles and other names your Roon Server sends."
            readonly property var codes: ArcApi.browse.availableUiLanguages || ["en"]
            model: codes.map(Fmt.uiLanguageName)
            currentIndex: Math.max(0, codes.indexOf(ArcApi.browse.uiLanguage || "en"))
            onActivated: index => ArcApi.call("setBrowseSettings", { uiLanguage: codes[index] })
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate { icon.name: "system-log-out"; text: "Sign out"; onClicked: signOut.open() }
    }

    Kirigami.PromptDialog {
        id: disconnectDialog
        title: "Disconnect?"
        subtitle: "Playback stops, and you choose a Roon Server again. Your downloads stay on this device."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Disconnect"; icon.name: "network-disconnect"; onTriggered: { disconnectDialog.close(); Roon.muse("disconnectCore", {}); } }
        ]
    }
    Kirigami.PromptDialog {
        id: signOut
        title: "Sign out?"
        subtitle: "Loom ARC forgets your Roon account on this device."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Sign out"; icon.name: "system-log-out"; onTriggered: { signOut.close(); ArcApi.call("logout"); } }
        ]
    }
}
