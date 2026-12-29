import QtQuick
import Loom
import "ArcFmt.js" as Fmt
import qs.DCommon.Common
import qs.DCommon.Settings

// ARC's Smart Downloads: the switch, how much storage they may take (with how long that music lasts) and the quality.
ArcPage {
    id: page
    title: "Smart Downloads"
    Component.onCompleted: ArcApi.call("smartDownloadsEstimate")

    readonly property var dl: ArcApi.downloads
    readonly property var sd: ArcApi.smart
    readonly property real minBytes: sd.minBytes || 5368709120
    readonly property real maxBytes: Math.max(minBytes + 1, sd.maxBytes || minBytes)
    readonly property real budget: slider.dragging ? toBytes(slider.shownValue) : sd.maxTotalContentSize || minBytes
    readonly property real perSecond: (sd.bytesPerSecond || ({}))[dl.quality] || 0
    readonly property real seconds: perSecond > 0 ? budget / perSecond : 0
    readonly property int funPick: Math.floor(Math.random() * 2)
    readonly property bool noSpace: sd.enoughSpace === false

    // ARC's slider isn't linear: position^(20/7) of the range, in whole gigabytes.
    function toBytes(p) { return Math.max(minBytes, Math.round((minBytes + (maxBytes - minBytes) * Math.pow(p, 20 / 7)) / 1e9) * 1e9); }
    function toPos(v) { return Math.pow(Math.max(0, Math.min(1, (v - minBytes) / (maxBytes - minBytes))), 7 / 20); }

    ToggleRow {
        first: true
        last: !status.visible
        title: "Smart Downloads"
        detail: "Your favorite music, downloaded automatically."
        enabled: !!page.sd.enabled || !!page.sd.enoughSpace
        opacity: enabled ? 1 : 0.5
        checked: !!page.sd.enabled
        onToggled: on => ArcApi.call("setSmartDownloads", { enabled: on })
    }
    SettingRow {
        id: status
        visible: !!page.sd.enabled || page.noSpace
        last: true
        iconName: page.noSpace ? "warning" : page.sd.blocked ? "pause_circle" : "check_circle"
        title: page.noSpace ? "Not enough free space" : page.sd.blocked ? "Waiting" : "Up to date"
        detail: page.noSpace ? "Smart Downloads need at least " + Math.round((page.sd.requiredFreeBytes || 10e9) / 1e9) + " GB of free space."
              : page.sd.blocked ? "They run on Wi-Fi with enough battery, when nothing else is downloading."
              : page.sd.lastUpdate ? "Last update: " + new Date(page.sd.lastUpdate).toLocaleString(Qt.locale(), Locale.ShortFormat) + "." : ""
    }

    SettingsSectionLabel { text: "Storage" }
    ListRow {
        interactive: false
        first: true
        last: true
        width: parent.width
        height: storage.implicitHeight + Style.spacingL * 2
        Column {
            id: storage
            width: parent.width
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.spacingS
            Row {
                width: parent.width
                LineText { width: parent.width - free.width; text: page.seconds > 0 ? Fmt.durationOfMusic(page.seconds) : Fmt.bytes(page.budget); font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
                LineText { id: free; anchors.verticalCenter: parent.verticalCenter; text: Fmt.bytes((page.dl.storage || ({})).freeBytes) + " free"; color: Style.onSurfaceVariant }
            }
            LoomSlider {
                id: slider
                width: parent.width
                from: 0
                to: 1
                value: page.toPos(page.sd.maxTotalContentSize || page.minBytes)
                live: false
                enabled: page.maxBytes > page.minBytes + 1e9
                Accessible.name: "Storage for Smart Downloads"
                onReleased: v => ArcApi.call("setSmartDownloads", { maxTotalContentSize: page.toBytes(v) })
            }
            Row {
                width: parent.width
                LineText { width: parent.width - most.width; text: Fmt.bytes(page.budget) }
                LineText { id: most; text: "up to " + Fmt.bytes(page.maxBytes); color: Style.onSurfaceVariant }
            }
            LineText { visible: page.seconds > 0; width: parent.width; text: Fmt.funLine(page.seconds, page.funPick) + "."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
    }

    SettingsSectionLabel { text: "Quality" }
    SettingRow {
        first: true
        last: true
        title: "Download quality"
        detail: "The same setting as in Settings, for every download."
        trailing: ChoiceField { options: Fmt.options(Fmt.QUALITY); value: page.dl.quality; onChoose: v => ArcApi.call("setDownloadSettings", { quality: v }) }
    }
}
