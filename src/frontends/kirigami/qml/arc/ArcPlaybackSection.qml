import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami
import "ArcFmt.js" as Fmt

// Settings > Playback and downloads in Loom ARC: streaming quality per kind of network, volume leveling, and the downloads' quality,
// network and storage.
ColumnLayout {
    id: root
    spacing: 0
    function openDialog(which) { if (which === "removeall") removeAll.open(); }
    readonly property var player: ArcApi.player
    readonly property var dl: ArcApi.downloads
    readonly property var storage: dl.storage || ({})
    readonly property bool metered: ((ArcApi.props.environment || {}).network) === "cellular"

    component Quality: FormCard.FormComboBoxDelegate {
        id: quality
        property string value
        signal chosen(string v)
        model: Fmt.QUALITY.map(q => q.text)
        currentIndex: Fmt.QUALITY.findIndex(q => q.value === quality.value)
        onActivated: index => quality.chosen(Fmt.QUALITY[index].value)
    }

    FormCard.FormHeader { title: "Streaming" }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: "Automatically pick best quality"
            description: checked && root.player.quality ? "Now: " + Fmt.qualityName(root.player.quality) + "." : ""
            checked: root.player.qualityAuto !== false
            onToggled: { ArcApi.call("setStreamingQuality", { auto: checked }); checked = Qt.binding(() => root.player.qualityAuto !== false); }
        }
        FormCard.FormDelegateSeparator { visible: root.player.qualityAuto === false }
        Quality {
            visible: root.player.qualityAuto === false
            text: "Wi-Fi and cable"
            value: root.player.wifiQuality || ""
            onChosen: v => ArcApi.call("setStreamingQuality", { wifi: v })
        }
        FormCard.FormDelegateSeparator { visible: root.player.qualityAuto === false }
        Quality {
            visible: root.player.qualityAuto === false
            text: "Metered connections"
            description: root.metered ? "This connection is metered." : ""
            value: root.player.cellularQuality || ""
            onChosen: v => ArcApi.call("setStreamingQuality", { cellular: v })
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormComboBoxDelegate {
            text: "Volume leveling"
            model: Fmt.LEVELING.map(q => q.text)
            currentIndex: Fmt.LEVELING.findIndex(q => q.value === (root.player.volumeLeveling || "auto"))
            onActivated: index => ArcApi.call("setReplayGain", { mode: Fmt.LEVELING[index].value })
        }
    }

    FormCard.FormHeader { title: "Downloads" }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: "Don't download on metered connections"
            description: root.metered ? "This connection is metered." : ""
            checked: root.dl.wifiOnly !== false
            onToggled: { ArcApi.call("setDownloadSettings", { wifiOnly: checked }); checked = Qt.binding(() => root.dl.wifiOnly !== false); }
        }
        FormCard.FormDelegateSeparator {}
        Quality {
            text: "Download quality"
            value: root.dl.quality || ""
            onChosen: v => ArcApi.call("setDownloadSettings", { quality: v })
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Smart Downloads"
            description: ArcApi.smart.enabled ? "On, up to " + Fmt.bytes(ArcApi.smart.maxTotalContentSize) + "." : "Off"
            icon.name: "folder-sync"
            onClicked: Router.window.showPage("smartdownloads")
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            icon.name: "drive-harddisk-symbolic"
            text: "Storage"
            description: Fmt.bytes(root.storage.roonBytes) + " of downloads, " + Fmt.bytes(root.storage.freeBytes) + " free."
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: "edit-delete"
            text: "Remove all downloads"
            enabled: (ArcApi.counts.completed || 0) + (ArcApi.counts.queued || 0) + (ArcApi.counts.failed || 0) > 0
            onClicked: removeAll.open()
        }
    }

    Kirigami.PromptDialog {
        id: removeAll
        title: "Remove all downloads?"
        subtitle: "Everything you downloaded is deleted from this device, Smart Downloads too."
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: [
            Kirigami.Action { text: "Remove"; icon.name: "edit-delete"; onTriggered: { removeAll.close(); ArcApi.call("removeAllDownloads"); } }
        ]
    }
}
