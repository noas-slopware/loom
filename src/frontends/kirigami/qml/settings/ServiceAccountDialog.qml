import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// What Roon's account dialog of a service shows once the login succeeded, without the sign-in part: the
// last library sync and "Sync library now" (TIDAL, Qobuz, KKBOX), the "Streaming quality" dropdown
// (TIDAL, Qobuz, KKBOX, nugs) and, for Last.fm and ListenBrainz, "Scrobble tracks from Live Radio".
// Signing in and out stays in Roon. serviceLogins rows carry streamingQuality, librarySync and scrobbleRadio;
// the calls are serviceSetStreamQuality {id, value}, serviceSyncLibrary {id} and profileScrobbleRadio {service, on}.
SheetDialog {
    id: root
    property string serviceId: ""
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
        }
    }
}
