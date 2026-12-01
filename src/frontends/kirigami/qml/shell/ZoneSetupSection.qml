import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The rest of Roon's Zone settings: zone icon, then per endpoint Auto standby, Volume limits and
// the Device setup card with "Identify this device". The last three go through loomd's setup
// transaction: zoneSetupBegin {endpoint, kind}, the controls change it, then zoneSetupSave or
// zoneSetupCancel. A transaction left open is cancelled when the dialog closes.
ColumnLayout {
    id: root
    readonly property var zs: Roon.zoneSetup || ({})
    readonly property var endpoints: zs.endpoints || []
    readonly property var setup: zs.setup || ({})
    property int epIndex: 0
    readonly property var ep: endpoints[Math.min(epIndex, Math.max(0, endpoints.length - 1))] || ({})
    readonly property bool active: !!setup.active
    readonly property string kind: setup.kind || ""
    readonly property bool mine: active && String(setup.endpoint || "") === String(ep.oid || "")
    readonly property var iconKeys: ["default", "bed2", "dog"]

    function begin(k) { Roon.muse("zoneSetupBegin", { endpoint: ep.oid, kind: k }); }
    function save() { Roon.muse("zoneSetupSave"); }
    function cancel() { if (root.active) Roon.muse("zoneSetupCancel"); }
    function secondsText(s) {
        if (s === null || s === undefined) return "Never";
        return s < 3600 ? Math.round(s / 60) + " minutes" : (s / 3600) + (s === 3600 ? " hour" : " hours");
    }
    Component.onDestruction: cancel()

    spacing: Kirigami.Units.largeSpacing

    component Section: ColumnLayout {
        property string heading
        property string blurb
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Separator { Layout.fillWidth: true }
        Kirigami.Heading { level: 4; text: parent.heading; Layout.fillWidth: true }
        Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: parent.blurb; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
    }
    component SaveRow: RowLayout {
        Layout.fillWidth: true
        Item { Layout.fillWidth: true }
        Controls.Button { text: "Cancel"; icon.name: "dialog-cancel"; onClicked: root.cancel() }
        Controls.Button {
            text: "Save"
            icon.name: "document-save"
            highlighted: true
            enabled: !!root.setup.hasUnsavedChanges
            onClicked: root.save()
        }
    }

    // Zone icon.
    Section {
        heading: "Zone options"
        Controls.Label { text: "Zone icon"; font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.iconKeys
                delegate: Controls.Button {
                    required property string modelData
                    text: modelData === "default" ? "Default icon" : modelData
                    checkable: true
                    checked: (root.zs.zone && root.zs.zone.iconKey || "default") === modelData
                    onClicked: Roon.muse("zoneIcon", { key: modelData })
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Controls.TextField { id: iconKey; Layout.fillWidth: true; placeholderText: "Icon name"; text: root.zs.zone && root.zs.zone.iconKey || "" }
            Controls.Button { text: "Edit zone icon"; enabled: iconKey.text.trim() !== ""; onClicked: Roon.muse("zoneIcon", { key: iconKey.text.trim() }) }
        }
    }

    // More than one endpoint in the zone: pick which one the device settings are for.
    Controls.ComboBox {
        Layout.fillWidth: true
        visible: root.endpoints.length > 1
        model: root.endpoints.map(e => e.name)
        currentIndex: root.epIndex
        onActivated: index => { root.cancel(); root.epIndex = index; }
        Controls.ToolTip.text: "Audio devices in group"
    }

    // Auto standby.
    Section {
        visible: !!root.ep.supportsAutoSleep || !!(root.setup.autoStandby && root.setup.autoStandby.supported)
        heading: "Auto standby"
        blurb: "Roon will automatically set your device to standby if you haven't played anything recently."
        Controls.Label {
            visible: !(root.mine && root.kind === "autoStandby")
            text: root.ep.autoSleepEnabled ? "Currently: " + root.secondsText(root.setup.autoStandby && root.setup.autoStandby.seconds) : "Currently: Never"
        }
        Controls.Button {
            visible: !(root.mine && root.kind === "autoStandby")
            text: "Set auto standby"
            icon.name: "chronometer"
            enabled: !!root.ep.available
            onClicked: root.begin("autoStandby")
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: root.mine && root.kind === "autoStandby"
            Controls.ComboBox {
                id: stand
                Layout.fillWidth: true
                readonly property var vals: [null].concat((root.setup.autoStandby && root.setup.autoStandby.values) || [])
                model: vals.map(v => root.secondsText(v))
                currentIndex: Math.max(0, vals.findIndex(v => v === (root.setup.autoStandby ? root.setup.autoStandby.seconds : null)))
                onActivated: index => Roon.muse("zoneSetupAutoStandby", { seconds: vals[index] })
            }
            SaveRow {}
        }
    }

    // Volume limits.
    Section {
        visible: !!root.ep.supportsVolumeLimits || !!(root.setup.volumeLimits && root.setup.volumeLimits.supported)
        heading: "Volume limits"
        blurb: "Set volume limits for safe and comfortable listening."
        readonly property var vl: root.setup.volumeLimits || ({})
        Controls.Label {
            visible: !(root.mine && root.kind === "volumeLimits")
            text: "Comfort limit: " + (root.ep.volumeSoftLimit !== null && root.ep.volumeSoftLimit !== undefined ? root.ep.volumeSoftLimit : "none")
                  + "\nSafety limits: " + (root.ep.volumeHardLimitMin !== null && root.ep.volumeHardLimitMin !== undefined ? root.ep.volumeHardLimitMin : "none")
                  + " to " + (root.ep.volumeHardLimitMax !== null && root.ep.volumeHardLimitMax !== undefined ? root.ep.volumeHardLimitMax : "none")
        }
        Controls.Button {
            visible: !(root.mine && root.kind === "volumeLimits")
            text: "Set limits now"
            icon.name: "audio-volume-high"
            enabled: !!root.ep.available
            onClicked: root.begin("volumeLimits")
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: root.mine && root.kind === "volumeLimits"
            spacing: Kirigami.Units.smallSpacing
            component LimitRow: RowLayout {
                property string label
                property string blurb
                property var value
                property real lo: 0
                property real hi: 100
                signal picked(var v)
                Layout.fillWidth: true
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { text: parent.parent.label; font.weight: Font.DemiBold }
                    Controls.Label { Layout.fillWidth: true; text: parent.parent.blurb; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                }
                Controls.CheckBox {
                    id: lim
                    text: "On"
                    checked: parent.value !== null && parent.value !== undefined
                    onToggled: parent.picked(checked ? Math.round(parent.value !== null && parent.value !== undefined ? parent.value : parent.hi) : null)
                }
                Controls.SpinBox {
                    enabled: lim.checked
                    from: Math.round(parent.lo)
                    to: Math.round(parent.hi)
                    value: parent.value !== null && parent.value !== undefined ? Math.round(parent.value) : to
                    editable: true
                    onValueModified: parent.picked(value)
                }
            }
            LimitRow {
                label: "Comfort limit"
                blurb: "Set a limit here to ensure the volume slider can't be raised above a comfortable level. Only the + and - buttons can be used above this limit."
                value: root.setup.volumeLimits ? root.setup.volumeLimits.soft : null
                lo: root.setup.volumeLimits && root.setup.volumeLimits.hardMin !== null ? root.setup.volumeLimits.hardMin : (root.ep.minVolume || 0)
                hi: root.setup.volumeLimits && root.setup.volumeLimits.hardMax !== null ? root.setup.volumeLimits.hardMax : (root.ep.maxVolume || 100)
                onPicked: v => Roon.muse("zoneSetupVolumeLimits", { hardMin: root.setup.volumeLimits.hardMin, hardMax: root.setup.volumeLimits.hardMax, soft: v })
            }
            LimitRow {
                label: "Safety limit, minimum"
                blurb: "Set limits for minimum and maximum volume that reflect the usable volume range for this device."
                value: root.setup.volumeLimits ? root.setup.volumeLimits.hardMin : null
                lo: root.ep.minVolume || 0
                hi: root.ep.maxVolume || 100
                onPicked: v => Roon.muse("zoneSetupVolumeLimits", { hardMin: v, hardMax: root.setup.volumeLimits.hardMax, soft: root.setup.volumeLimits.soft })
            }
            LimitRow {
                label: "Safety limit, maximum"
                value: root.setup.volumeLimits ? root.setup.volumeLimits.hardMax : null
                lo: root.ep.minVolume || 0
                hi: root.ep.maxVolume || 100
                onPicked: v => Roon.muse("zoneSetupVolumeLimits", { hardMin: root.setup.volumeLimits.hardMin, hardMax: v, soft: root.setup.volumeLimits.soft })
            }
            Controls.Label {
                Layout.fillWidth: true
                text: "Device limits: " + (root.ep.minVolume !== undefined ? root.ep.minVolume : "?") + " to " + (root.ep.maxVolume !== undefined ? root.ep.maxVolume : "?")
                      + ". These are the minimum and maximum volume limits as reported by your device."
                wrapMode: Text.Wrap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            SaveRow {}
        }
    }

    // Device setup.
    Section {
        visible: !!(root.setup.device && (root.setup.device.supportsProduct || root.setup.device.supportsBridgedProduct)) || !!root.ep.product
        heading: "Device Setup"
        Controls.Label { text: "DEVICE INFO"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.Label {
            Layout.fillWidth: true
            text: root.ep.product ? root.ep.product : "Unidentified device"
            font.weight: Font.DemiBold
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!root.ep.bridgeProduct
            text: "Bridge device: " + root.ep.bridgeProduct
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Button {
            visible: !(root.mine && root.kind === "device")
            text: root.ep.product ? "Not your device?" : "Identify this device"
            icon.name: "dialog-question"
            onClicked: { root.begin("device"); Roon.muse("zoneSetupProducts", { filter: "" }); }
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: root.mine && root.kind === "device"
            spacing: Kirigami.Units.smallSpacing
            Kirigami.SearchField {
                Layout.fillWidth: true
                placeholderText: "Search for your device"
                onTextEdited: Roon.muse("zoneSetupProducts", { filter: text })
            }
            Controls.ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 10
                ListView {
                    clip: true
                    model: root.zs.products || []
                    delegate: Controls.ItemDelegate {
                        required property var modelData
                        width: ListView.view.width
                        text: modelData.name + (modelData.vendor ? " · " + modelData.vendor : "")
                        highlighted: root.setup.device && root.setup.device.product === modelData.oid
                        onClicked: Roon.muse("zoneSetupIdentify", { product: modelData.oid })
                    }
                }
            }
            SaveRow {}
        }
    }
}
