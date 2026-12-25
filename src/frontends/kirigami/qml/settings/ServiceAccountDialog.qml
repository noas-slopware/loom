import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// What Roon's account dialog of a service shows once it has an account: the
// last library sync and "Sync library now" (TIDAL, Qobuz, KKBOX), the "Streaming quality" dropdown
// (TIDAL, Qobuz, KKBOX, nugs) and, for Last.fm and ListenBrainz, "Scrobble tracks from Live Radio".
// Then Enable, Retry, "Log in" again after a failed login, and "Log out". serviceLogins rows carry streamingQuality, librarySync and scrobbleRadio;
// the calls are serviceSetStreamQuality {id, value}, serviceSyncLibrary {id} and profileScrobbleRadio {service, on}.
SheetDialog {
    id: root
    property string serviceId: ""
    signal signIn(string id)
    readonly property bool onProfile: svc.connectedTo === "profile"
    readonly property var svc: (Roon.serviceLogins || []).find(s => s.id === root.serviceId) || ({})
    readonly property var quality: svc.streamingQuality || ({})
    readonly property var sync: svc.librarySync || ({})
    readonly property bool scrobbler: svc.id === "lastfm" || svc.id === "listenbrainz"
    readonly property bool streamer: !scrobbler && !!svc.id
    readonly property var options: quality.options || []

    function openFor(id) {
        serviceId = id;
        open();
    }
    function syncText() {
        if (root.sync.syncing)
            return "Syncing library now";
        if (root.sync.lastSyncMs > 0)
            return new Date(root.sync.lastSyncMs).toLocaleString(Qt.locale(), Locale.ShortFormat);
        return root.sync.text || "";
    }

    title: svc.name || "Account"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    formContent: true
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: 0
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormTextDelegate {
                text: root.svc.statusText || "Signed in"
                description: root.svc.username || ""
            }
            FormCard.FormDelegateSeparator { visible: !!root.sync.supported }
            FormCard.FormTextDelegate {
                visible: !!root.sync.supported
                text: "Last library sync"
                description: root.syncText()
            }
            FormCard.FormButtonDelegate {
                visible: !!root.sync.supported
                enabled: !root.sync.syncing
                text: "Sync library now"
                icon.name: "view-refresh"
                onClicked: Roon.muse("serviceSyncLibrary", { id: root.svc.id })
            }
            FormCard.FormDelegateSeparator { visible: root.streamer && root.svc.id !== "" && (root.options.length > 0 || !!root.quality.emptyText) }
            FormCard.FormComboBoxDelegate {
                id: qualityBox
                visible: root.streamer && root.options.length > 0
                text: "Streaming quality"
                model: root.options
                textRole: "label"
                currentIndex: Math.max(0, root.options.findIndex(o => o.value === root.quality.value))
                onActivated: index => Roon.muse("serviceSetStreamQuality", { id: root.svc.id, value: root.options[index].value })
            }
            FormCard.FormTextDelegate {
                visible: root.streamer && root.options.length === 0 && !!root.quality.emptyText
                text: "Streaming quality"
                description: root.quality.emptyText || ""
            }
            FormCard.FormSwitchDelegate {
                visible: root.scrobbler
                text: "Scrobble tracks from Live Radio"
                checked: !!root.svc.scrobbleRadio
                onToggled: Roon.muse("profileScrobbleRadio", { service: root.svc.id, on: checked })
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                visible: !!root.svc.canDisable
                text: "Enable " + (root.svc.name || "")
                checked: root.svc.status !== "Disabled"
                onToggled: Roon.muse("serviceEnable", { id: root.svc.id, on: checked })
            }
            FormCard.FormButtonDelegate {
                visible: !!root.svc.canRetry
                text: "Retry"
                icon.name: "view-refresh"
                onClicked: Roon.muse("serviceRetry", { id: root.svc.id })
            }
            FormCard.FormButtonDelegate {
                visible: !!root.svc.canSignIn
                text: "Log in"
                icon.name: "go-next"
                onClicked: { const id = root.svc.id; root.close(); root.signIn(id); }
            }
            FormCard.FormButtonDelegate {
                visible: !!root.svc.canSignOut
                text: root.onProfile ? "Disconnect" : "Log out"
                icon.name: "system-log-out"
                onClicked: signOut.open()
            }
        }
    }
    Kirigami.PromptDialog {
        id: signOut
        parent: Controls.Overlay.overlay
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: root.onProfile ? "Are you sure you want to disconnect " + (root.svc.name || "") + "?" : "Log out of " + (root.svc.name || "") + "?"
        subtitle: root.onProfile ? "What you play in this profile isn't scrobbled any more." : "This logs your Roon Server out, for every app that uses it."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: signOut.close() },
            Kirigami.Action { text: root.onProfile ? "Disconnect" : "Log out"; icon.name: "system-log-out"; onTriggered: { Roon.muse("serviceSignOut", { id: root.svc.id }); signOut.close(); root.close(); } }
        ]
    }
}
