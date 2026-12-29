import QtQuick
import qs.DCommon.Widgets
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common
import qs.DCommon.Settings

// Settings > Playback and downloads in Loom ARC: streaming quality per kind of network, volume leveling, and the downloads' quality,
// network and storage.
Column {
    id: root
    spacing: 2
    function openDialog(which) { if (which === "removeall") removeAll.get().open(); }
    readonly property var player: ArcApi.player
    readonly property var dl: ArcApi.downloads
    readonly property var storage: dl.storage || ({})
    readonly property bool metered: ((ArcApi.props.environment || {}).network) === "cellular"
    readonly property bool byHand: player.qualityAuto === false

    component Quality: SettingRow {
        id: quality
        property string value
        signal chosen(string v)
        trailing: ChoiceField { options: Fmt.options(Fmt.QUALITY); value: quality.value; onChoose: v => quality.chosen(v) }
    }

    SettingsSectionLabel { text: "Streaming" }
    ToggleRow {
        first: true
        title: "Automatically pick best quality"
        detail: !root.byHand && root.player.quality ? "Now: " + Fmt.qualityName(root.player.quality) + "." : ""
        checked: !root.byHand
        onToggled: on => ArcApi.call("setStreamingQuality", { auto: on })
    }
    Quality {
        visible: root.byHand
        title: "Wi-Fi and cable"
        value: root.player.wifiQuality || ""
        onChosen: v => ArcApi.call("setStreamingQuality", { wifi: v })
    }
    Quality {
        visible: root.byHand
        title: "Metered connections"
        detail: root.metered ? "This connection is metered." : ""
        value: root.player.cellularQuality || ""
        onChosen: v => ArcApi.call("setStreamingQuality", { cellular: v })
    }
    ChoiceRow {
        last: true
        title: "Volume leveling"
        options: Fmt.LEVELING
        value: root.player.volumeLeveling || "auto"
        onChosen: v => ArcApi.call("setReplayGain", { mode: v })
    }

    SettingsSectionLabel { text: "Downloads" }
    ToggleRow {
        first: true
        title: "Don't download on metered connections"
        detail: root.metered ? "This connection is metered." : ""
        checked: root.dl.wifiOnly !== false
        onToggled: on => ArcApi.call("setDownloadSettings", { wifiOnly: on })
    }
    Quality {
        title: "Download quality"
        value: root.dl.quality || ""
        onChosen: v => ArcApi.call("setDownloadSettings", { quality: v })
    }
    SettingRow {
        interactive: true
        title: "Smart Downloads"
        detail: ArcApi.smart.enabled ? "On, up to " + Fmt.bytes(ArcApi.smart.maxTotalContentSize) + "." : "Off"
        onClicked: Window.window.navigate("smartdownloads", {})
        trailing: DIcon { size: Style.iconSize; name: "chevron_right"; color: Style.onSurfaceVariant }
    }
    SettingRow { title: "Storage"; detail: Fmt.bytes(root.storage.roonBytes) + " of downloads, " + Fmt.bytes(root.storage.freeBytes) + " free." }
    SettingRow {
        last: true
        title: "Remove all downloads"
        trailing: LoomButton {
            buttonHeight: Style.buttonHeightXS; variant: "outlined"; iconName: "delete"; text: "Remove"
            enabled: (ArcApi.counts.completed || 0) + (ArcApi.counts.queued || 0) + (ArcApi.counts.failed || 0) > 0
            onClicked: removeAll.get().open()
        }
    }
    Lazy {
        id: removeAll
        ConfirmDialog {
            heading: "Remove all downloads?"
            message: "Everything you downloaded is deleted from this device, Smart Downloads too."
            confirmText: "Remove"
            onConfirmed: ArcApi.call("removeAllDownloads")
        }
    }
}
