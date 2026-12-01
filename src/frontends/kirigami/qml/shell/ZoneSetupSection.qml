import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The audio devices of Roon's Zone settings: "Audio devices in group" (several endpoints) or "Audio device", one card
// per endpoint with the product's line art, the type, the name and device line, and the buttons "DEVICE INFO",
// "Auto Standby", "Volume Limits" and "Device Setup". Each button opens its own dialog (ZoneControlDialogs).
ColumnLayout {
    id: root
    property var dialogs: null                 // ZoneControlDialogs: openDeviceInfo / openAutoStandby / openVolumeLimits / openDeviceSetup
    property bool limitsTip: false          // opened from the volume limits nag: point at the first Volume Limits button
    readonly property var zs: Roon.zoneSetup || ({})
    readonly property var endpoints: zs.endpoints || []
    readonly property var outputs: Roon.currentZone.outputs || []
    readonly property int firstLimits: endpoints.findIndex(e => !!e.supportsVolumeLimits)

    function outputFor(ep) {
        return outputs.find(o => String(o.endpointOid || "") === String(ep.oid)) || outputs.find(o => o.name === ep.name) || ({});
    }
    function deviceFor(ep) {
        for (const g of (Roon.audioDevices || []))
            for (const d of (g.devices || []))
                if (String(d.oid) === String(ep.deviceOid || ""))
                    return d;
        return null;
    }

    spacing: Kirigami.Units.largeSpacing

    Kirigami.Heading {
        visible: root.endpoints.length > 0
        level: 4
        text: root.endpoints.length > 1 ? "Audio devices in group" : "Audio device"
    }
    Repeater {
        model: root.endpoints
        delegate: Kirigami.AbstractCard {
            id: card
            required property var modelData
            required property int index
            readonly property var out: root.outputFor(modelData)
            readonly property var device: root.deviceFor(modelData)
            readonly property var product: modelData.product || ({})
            readonly property bool limitsUsable: !!modelData.supportsVolumeLimits && card.out.controlType !== "Fixed" && card.out.controlType !== "None"
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 3
                        Image {
                            id: art
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectFit
                            source: card.product.lineArt ? Roon.artUrl(card.product.lineArt, 120) : ""
                            asynchronous: true
                            visible: status === Image.Ready
                        }
                        Kirigami.Icon { anchors.fill: parent; visible: !art.visible; source: "audio-speakers"; color: Kirigami.Theme.disabledTextColor }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: card.out.typeText || ""
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: card.modelData.name || "Unnamed"
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            opacity: card.modelData.available === false ? 0.6 : 1
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: card.out.device || card.product.name || ""
                            font: Ui.smallFont
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: card.out.deviceInfo || ""
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                        }
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Button {
                        visible: !!card.device && !!card.device.hasDeviceInfo
                        flat: true
                        text: "DEVICE INFO"
                        font: Ui.smallFont
                        onClicked: if (root.dialogs) root.dialogs.openDeviceInfo(card.device)
                    }
                    Controls.Button {
                        visible: !!card.modelData.supportsAutoSleep
                        icon.name: "system-suspend"
                        text: "Auto Standby"
                        enabled: card.modelData.available !== false
                        onClicked: if (root.dialogs) root.dialogs.openAutoStandby(card.modelData)
                    }
                    Controls.Button {
                        id: limitsButton
                        visible: !!card.modelData.supportsVolumeLimits
                        icon.name: "audio-volume-high"
                        text: "Volume Limits"
                        enabled: card.limitsUsable && card.modelData.available !== false
                        onClicked: if (root.dialogs) root.dialogs.openVolumeLimits(card.modelData, card.out)
                        // Opened from the volume limits nag: Roon's "Set volume limits here" tip on the first one.
                        Controls.ToolTip {
                            visible: root.limitsTip && card.index === root.firstLimits && limitsButton.visible
                            text: "Set volume limits here"
                            timeout: 6000
                            onVisibleChanged: if (!visible) root.limitsTip = false
                        }
                    }
                    Controls.Button {
                        icon.name: "configure"
                        text: "Device Setup"
                        enabled: card.modelData.available !== false
                        onClicked: if (root.dialogs) root.dialogs.openDeviceSetup(card.modelData.oid)
                    }
                }
            }
        }
    }
}
