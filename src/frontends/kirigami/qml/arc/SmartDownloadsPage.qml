import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami
import "ArcFmt.js" as Fmt

// ARC's Smart Downloads: the switch, how much storage they may take (with how long that music lasts) and the quality.
FormCard.FormCardPage {
    id: page
    title: "Smart Downloads"
    property var navArgs: ({})
    function reload() { ArcApi.call("smartDownloadsEstimate"); }
    Component.onCompleted: reload()

    readonly property var dl: ArcApi.downloads
    readonly property var sd: ArcApi.smart
    readonly property real minBytes: sd.minBytes || 5368709120
    readonly property real maxBytes: Math.max(minBytes + 1, sd.maxBytes || minBytes)
    property real budget: sd.maxTotalContentSize || minBytes
    onSdChanged: if (!slider.pressed) budget = sd.maxTotalContentSize || minBytes
    readonly property real perSecond: (sd.bytesPerSecond || ({}))[dl.quality] || 0
    readonly property real seconds: perSecond > 0 ? budget / perSecond : 0
    readonly property int funPick: Math.floor(Math.random() * 2)

    // ARC's slider isn't linear: position^(20/7) of the range, in whole gigabytes.
    function toBytes(p) { return Math.max(minBytes, Math.round((minBytes + (maxBytes - minBytes) * Math.pow(p, 20 / 7)) / 1e9) * 1e9); }
    function toPos(v) { return Math.pow(Math.max(0, Math.min(1, (v - minBytes) / (maxBytes - minBytes))), 7 / 20); }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormSwitchDelegate {
            id: onSwitch
            text: "Smart Downloads"
            description: "Your favorite music, downloaded automatically."
            enabled: !!page.sd.enabled || !!page.sd.enoughSpace
            checked: !!page.sd.enabled
            onToggled: ArcApi.request("setSmartDownloads", { enabled: checked }, (ok, r) => {
                if (!ok) {
                    ArcApi.say(String(r));
                    onSwitch.checked = Qt.binding(() => !!page.sd.enabled);
                }
            })
        }
        FormCard.FormDelegateSeparator { visible: status.visible || space.visible }
        FormCard.FormTextDelegate {
            id: space
            visible: page.sd.enoughSpace === false
            icon.name: "dialog-warning"
            text: "Not enough free space"
            description: "Smart Downloads need at least " + Math.round((page.sd.requiredFreeBytes || 10e9) / 1e9) + " GB of free space."
        }
        FormCard.FormTextDelegate {
            id: status
            visible: !!page.sd.enabled && !space.visible
            icon.name: page.sd.blocked ? "media-playback-pause" : "checkmark"
            text: page.sd.blocked ? "Waiting" : "Up to date"
            description: page.sd.blocked ? "They run on Wi-Fi with enough battery, when nothing else is downloading."
                       : page.sd.lastUpdate ? "Last update: " + new Date(page.sd.lastUpdate).toLocaleString(Qt.locale(), Locale.ShortFormat) + "." : ""
        }
    }

    FormCard.FormHeader { title: "Storage" }
    FormCard.FormCard {
        FormCard.AbstractFormDelegate {
            background: null
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    Kirigami.Heading { Layout.fillWidth: true; level: 3; text: page.seconds > 0 ? Fmt.durationOfMusic(page.seconds) : Fmt.bytes(page.budget); elide: Text.ElideRight }
                    Controls.Label { text: Fmt.bytes((page.dl.storage || ({})).freeBytes) + " free"; color: Kirigami.Theme.disabledTextColor }
                }
                Controls.Slider {
                    id: slider
                    Layout.fillWidth: true
                    from: 0
                    to: 1
                    value: page.toPos(page.budget)
                    enabled: page.maxBytes > page.minBytes + 1e9
                    Accessible.name: "Storage for Smart Downloads"
                    onMoved: page.budget = page.toBytes(value)
                    onPressedChanged: if (!pressed) ArcApi.call("setSmartDownloads", { maxTotalContentSize: page.budget })
                }
                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label { Layout.fillWidth: true; text: Fmt.bytes(page.budget) }
                    Controls.Label { text: "up to " + Fmt.bytes(page.maxBytes); color: Kirigami.Theme.disabledTextColor }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: page.seconds > 0
                    text: Fmt.funLine(page.seconds, page.funPick) + "."
                    wrapMode: Text.Wrap
                }
            }
        }
    }

    FormCard.FormHeader { title: "Quality" }
    FormCard.FormCard {
        FormCard.FormComboBoxDelegate {
            text: "Download quality"
            description: "The same setting as in Settings, for every download."
            model: Fmt.QUALITY.map(q => q.text)
            currentIndex: Fmt.QUALITY.findIndex(q => q.value === page.dl.quality)
            onActivated: index => ArcApi.call("setDownloadSettings", { quality: Fmt.QUALITY[index].value })
        }
    }
}
