import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's volume popup (survey "Volume popup", DMS VolumePopup): a tool row (Sleep timer, Displays,
// MUSE, Transfer, Zone settings; checked while a sleep timer / display / MUSE is on), then one
// slider per output (name shown when the zone has several), its value as Roon writes it
// ("-12.5 dB", "34") and mute. Fixed outputs say so. Outputs are flat maps
// { id, name, hasVolume, volumeType, volume, min, max, step, muted }.
Controls.Popup {
    id: root
    property Item anchorItem: null
    property bool compact: false
    property real barsHeight: 0       // without an anchor: sit above the window's bottom bars
    signal sleepTimer
    signal openDisplays
    signal openDsp
    signal transferZone
    signal zoneSettings

    readonly property var zone: Roon.currentZone
    readonly property var outputs: zone.outputs || []
    readonly property bool allMuted: outputs.length > 0 && outputs.every(o => !!o.muted)
    // Roon's nudge: the zone's device can take volume limits and none are set yet.
    readonly property var zsu: Roon.zoneSetup || ({})
    readonly property var setupEndpoint: (zsu.endpoints || [])[0] || null
    readonly property bool limitsHint: !!setupEndpoint && !!setupEndpoint.supportsVolumeLimits
        && (setupEndpoint.volumeSoftLimit === null || setupEndpoint.volumeSoftLimit === undefined)
        && (setupEndpoint.volumeHardLimitMax === null || setupEndpoint.volumeHardLimitMax === undefined)
    readonly property bool anyDisplayActive: (Roon.displays || []).some(d => !!(d.active || d.activeOnCurrent))
    readonly property Item overlay: Controls.Overlay.overlay

    width: compact && overlay ? overlay.width : Kirigami.Units.gridUnit * 22
    x: {
        if (!overlay) return 0;
        if (compact) return 0;   // a bottom sheet on a phone
        if (!anchorItem) return (overlay.width - width) / 2;
        const p = anchorItem.mapToItem(overlay, anchorItem.width, 0);
        return Math.max(Kirigami.Units.smallSpacing, Math.min(overlay.width - width - Kirigami.Units.smallSpacing, p.x - width));
    }
    y: {
        if (!overlay) return 0;
        if (compact) return overlay.height - height;
        const p = anchorItem ? anchorItem.mapToItem(overlay, 0, 0) : Qt.point(0, overlay.height - barsHeight);
        return Math.max(Kirigami.Units.smallSpacing, p.y - height - Kirigami.Units.smallSpacing);
    }
    padding: Kirigami.Units.largeSpacing
    modal: compact
    focus: true

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 4
                text: root.zone.name || ""
                elide: Text.ElideRight
            }
            Tool { icon.name: "chronometer"; text: "Sleep timer"; checked: !!Roon.zoneSettings.sleepOn; onClicked: { root.close(); root.sleepTimer(); } }
            Tool { icon.name: "video-display"; text: "Displays"; checked: root.anyDisplayActive; onClicked: { root.close(); root.openDisplays(); } }
            Tool { icon.name: "view-media-equalizer"; text: "MUSE"; Controls.ToolTip.text: "MUSE (Ctrl+/)"; checked: !!(Roon.zoneDsp.config && !Roon.zoneDsp.config.isBypass); onClicked: { root.close(); root.openDsp(); } }
            Tool { icon.name: "exchange-positions"; text: "Transfer zone"; enabled: (Roon.zones || []).length > 1; onClicked: { root.close(); root.transferZone(); } }
            Tool { icon.name: "configure"; text: "Zone settings"; onClicked: { root.close(); root.zoneSettings(); } }
        }
        Controls.Label {
            visible: root.outputs.length > 1
            text: "Grouped volume"
            font.weight: Font.DemiBold
        }
        Repeater {
            model: root.outputs
            delegate: ColumnLayout {
                id: out
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                Controls.Label {
                    visible: root.outputs.length > 1
                    Layout.fillWidth: true
                    text: out.modelData.name || ""
                    elide: Text.ElideRight
                    color: Kirigami.Theme.disabledTextColor
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.ToolButton {
                        Layout.preferredWidth: root.compact ? Kirigami.Units.gridUnit * 2.5 : -1
                        Layout.preferredHeight: root.compact ? Kirigami.Units.gridUnit * 2.5 : -1
                        enabled: !!out.modelData.hasVolume
                        icon.name: Ui.volumeIcon(out.modelData)
                        text: out.modelData.muted ? "Unmute" : "Mute"
                        display: Controls.AbstractButton.IconOnly
                        checked: !!out.modelData.muted
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: text + " (Ctrl+M)"
                        onClicked: Roon.toggleMute(out.modelData.id)
                    }
                    Controls.Label {
                        visible: !out.modelData.hasVolume
                        Layout.fillWidth: true
                        text: "Volume control is fixed"
                        color: Kirigami.Theme.disabledTextColor
                        wrapMode: Text.Wrap
                    }
                    Controls.Slider {
                        visible: !!out.modelData.hasVolume
                        Layout.fillWidth: true
                        from: out.modelData.min || 0
                        to: out.modelData.max || 100
                        stepSize: out.modelData.step || 1
                        value: out.modelData.volume || 0
                        onMoved: Roon.setVolume(out.modelData.id, Math.round(value))
                    }
                    Controls.Label {
                        visible: !!out.modelData.hasVolume
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 3.5
                        horizontalAlignment: Text.AlignRight
                        text: Ui.volumeText(out.modelData)
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }
        Controls.Button {
            visible: root.outputs.length > 1
            Layout.alignment: Qt.AlignLeft
            icon.name: root.allMuted ? "audio-volume-high" : "audio-volume-muted"
            text: root.allMuted ? "UnMute all" : "Mute all"
            onClicked: Roon.muse("muteAll", { on: !root.allMuted })
        }
        RowLayout {
            visible: root.limitsHint
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: "Volume limits ensure your music doesn't get too loud."
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                font: Ui.smallFont
            }
            Controls.Button { text: "Set limits now"; onClicked: { root.close(); root.zoneSettings(); } }
        }
    }

    component Tool: Controls.ToolButton {
        Layout.preferredWidth: root.compact ? Kirigami.Units.gridUnit * 2.5 : -1
        Layout.preferredHeight: root.compact ? Kirigami.Units.gridUnit * 2.5 : -1
        display: Controls.AbstractButton.IconOnly
        checkable: false
        Controls.ToolTip.visible: hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
}
