import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's volume popup (popup_zone_volume): the standby button(s) and the tool row (Sleep timer, Display zone, MUSE,
// Transfer zone, Zone settings), then the endpoints, the ones with a level first. Per endpoint: in a grouped zone its
// name as an editable field ("Unnamed", outputRename); mute; by control type a slider (Other, Meridian,
// DigitalAttenuationDb, HiddenNumber: the value text, "dB" for DigitalAttenuationDb, none for HiddenNumber, the hard
// limits under its ends, a drag stops at the comfort limit until released), Incremental (+ and - only, with a short
// "Volume up" / "Volume down" / "Toggle mute" hint), or a line for Fixed / unavailable controls. + and - are
// volumeStep {output, dir, limit} and repeat while held. Outputs are the zone's output maps (docs "Zones and outputs").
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
    signal limitsNag

    readonly property var zone: Roon.currentZone
    readonly property var rawOutputs: zone.outputs || []
    readonly property var sliderTypes: ["Other", "Meridian", "DigitalAttenuationDb", "HiddenNumber"]
    function hasSlider(o) { return o.available !== false && (sliderTypes.indexOf(o.controlType) >= 0 || (!o.controlType && !!o.hasVolume)); }
    // Roon: the endpoints with a slider first, then the rest.
    readonly property var outputs: rawOutputs.filter(o => hasSlider(o)).concat(rawOutputs.filter(o => !hasSlider(o)))
    readonly property bool grouped: rawOutputs.length > 1
    readonly property bool allMuted: outputs.length > 0 && outputs.every(o => !!o.muted)
    readonly property var standbyOutputs: rawOutputs.filter(o => !!o.supportsStandby)
    readonly property bool audioInput: String(zone.mode || "").indexOf("AudioInput") === 0
    // Roon's nudge: the zone's device can take volume limits and none are set yet.
    readonly property var zsu: Roon.zoneSetup || ({})
    readonly property var setupEndpoint: (zsu.endpoints || [])[0] || null
    readonly property bool limitsHint: !!setupEndpoint && !!setupEndpoint.supportsVolumeLimits
        && (setupEndpoint.volumeSoftLimit === null || setupEndpoint.volumeSoftLimit === undefined)
        && (setupEndpoint.volumeHardLimitMax === null || setupEndpoint.volumeHardLimitMax === undefined)
    property bool nagClosed: false
    property bool showTip: false
    readonly property bool anyDisplayActive: (Roon.displays || []).some(d => !!(d.active || d.activeOnCurrent))
    readonly property Item overlay: Controls.Overlay.overlay
    onClosed: showTip = false

    function step(o, dir) {
        const soft = o.softLimit !== undefined && o.softLimit !== null && o.softLimit < (o.hardMax !== undefined ? o.hardMax : o.max);
        const limit = soft && (dir === "down" || Number(o.volume) < Number(o.softLimit)) ? "softlimit" : "hardlimit";
        Roon.muse("volumeStep", { output: o.id, dir: dir, limit: limit });
    }
    function valueText(o) {
        if (o.controlType === "HiddenNumber") return "";
        const v = Math.round(Number(o.volume) * 10) / 10;
        return o.controlType === "DigitalAttenuationDb" || o.volumeType === "db" ? v + " dB" : String(v);
    }

    width: compact && overlay ? overlay.width : Kirigami.Units.gridUnit * 24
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
            // Standby: one power button; with several endpoints it opens their list.
            Tool {
                id: powerBtn
                visible: root.standbyOutputs.length > 0
                readonly property var one: root.standbyOutputs.length === 1 ? root.standbyOutputs[0] : null
                icon.name: one && one.type === "HQPlayer" ? "network-disconnect" : "system-shutdown"
                icon.color: one && !one.isStandby ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.disabledTextColor
                text: one ? (one.isStandby ? "Wake " : "Standby ") + (one.name || "") : "Standby"
                onClicked: {
                    if (one) Roon.muse("standby", { output: one.id });
                    else standbyMenu.popup(powerBtn, 0, powerBtn.height);
                }
                SheetMenu {
                    id: standbyMenu
                    Instantiator {
                        model: root.standbyOutputs
                        delegate: Controls.MenuItem {
                            required property var modelData
                            icon.name: modelData.type === "HQPlayer" ? "network-disconnect" : "system-shutdown"
                            text: modelData.name || "Unnamed"
                            checkable: true
                            checked: !modelData.isStandby
                            onTriggered: Roon.muse("standby", { output: modelData.id })
                        }
                        onObjectAdded: (i, o) => standbyMenu.insertItem(i, o)
                        onObjectRemoved: (i, o) => standbyMenu.removeItem(o)
                    }
                }
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.smallSpacing
                level: 4
                text: root.zone.name || ""
                elide: Text.ElideRight
            }
            Tool { visible: Roon.features.zones; icon.name: "chronometer"; text: "Sleep timer"; checked: !!Roon.zoneSettings.sleepOn; onClicked: { root.close(); root.sleepTimer(); } }
            Tool { visible: Roon.features.audioDevices; icon.name: "video-display"; text: "Display zone"; checked: root.anyDisplayActive; onClicked: { root.close(); root.openDisplays(); } }
            Tool { icon.name: "view-media-equalizer"; text: "MUSE (Ctrl+/)"; checked: Roon.arcMode ? ArcApi.museOn : !!(Roon.zoneDsp.config && !Roon.zoneDsp.config.isBypass); onClicked: { root.close(); root.openDsp(); } }
            Tool { icon.name: "exchange-positions"; text: "Transfer zone"; visible: !root.audioInput && Roon.features.zones; enabled: (Roon.zones || []).length > 1; onClicked: { root.close(); root.transferZone(); } }
            Tool {
                id: settingsTool
                visible: Roon.features.zones
                icon.name: "configure"
                text: "Zone settings"
                onClicked: { root.close(); root.zoneSettings(); }
                // popup_zone_volume_limits_tip: after the nag is closed, point at Zone settings.
                Controls.ToolTip {
                    visible: root.showTip && root.opened
                    text: "Set volume limits here"
                    timeout: 5000
                    font.weight: Font.Bold
                    onVisibleChanged: if (!visible) root.showTip = false
                }
            }
        }
        Repeater {
            model: root.outputs
            delegate: ColumnLayout {
                id: out
                required property var modelData
                readonly property string ct: modelData.controlType || (modelData.hasVolume ? "Other" : "Fixed")
                readonly property bool slider: root.hasSlider(modelData)
                readonly property bool incremental: ct === "Incremental" && modelData.available !== false
                readonly property real hMin: modelData.hardMin !== undefined && modelData.hardMax > modelData.hardMin ? Number(modelData.hardMin) : Number(modelData.min || 0)
                readonly property real hMax: modelData.hardMax !== undefined && modelData.hardMax > modelData.hardMin ? Number(modelData.hardMax) : Number(modelData.max || 100)
                readonly property bool hasSoft: modelData.softLimit !== undefined && modelData.softLimit !== null && Number(modelData.softLimit) > hMin && Number(modelData.softLimit) < hMax
                property string hint: ""
                Layout.fillWidth: true
                spacing: 0
                Timer { id: hintTimer; interval: 1500; onTriggered: out.hint = "" }
                function flash(t) { hint = t; hintTimer.restart(); }
                // A grouped zone names each endpoint, and the name can be edited.
                Controls.TextField {
                    visible: root.grouped
                    Layout.fillWidth: true
                    text: out.modelData.endpointName !== undefined ? out.modelData.endpointName : (out.modelData.name || "")
                    placeholderText: "Unnamed"
                    background: null
                    font.weight: Font.DemiBold
                    onEditingFinished: if (text.trim() !== (out.modelData.endpointName || "")) Roon.muse("outputRename", { output: out.modelData.id, name: text.trim() })
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Tool {
                        enabled: out.slider || out.incremental
                        icon.name: out.slider || out.incremental ? Ui.volumeIcon(out.modelData) : "audio-volume-high"
                        text: out.incremental ? "Toggle mute" : out.modelData.muted ? "Unmute" : "Mute"
                        checked: !!out.modelData.muted
                        Controls.ToolTip.text: text + " (Ctrl+M)"
                        onClicked: { Roon.toggleMute(out.modelData.id); if (out.incremental) out.flash("Toggle mute"); }
                    }
                    Controls.Label {
                        visible: !out.slider && !out.incremental
                        Layout.fillWidth: true
                        text: out.modelData.available === false ? "Audio device is unavailable"
                            : out.ct === "TemporarilyUnavailable" ? "Volume control is unavailable" : "Volume control is fixed"
                        color: Kirigami.Theme.disabledTextColor
                        wrapMode: Text.Wrap
                    }
                    Controls.Label {
                        visible: out.incremental
                        Layout.fillWidth: true
                        text: out.hint
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Tool {
                        visible: out.slider || out.incremental
                        display: Controls.AbstractButton.TextOnly
                        text: "−"
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                        Accessible.name: "Volume down"
                        autoRepeat: true
                        Controls.ToolTip.text: "Volume down (Ctrl+Down)"
                        onClicked: { root.step(out.modelData, "down"); if (out.incremental) out.flash("Volume down"); }
                    }
                    ColumnLayout {
                        visible: out.slider
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Slider {
                            id: sl
                            Layout.fillWidth: true
                            from: out.hMin
                            to: out.hMax
                            stepSize: out.modelData.step || 1
                            value: Number(out.modelData.volume) || 0
                            opacity: out.modelData.muted ? 0.5 : 1   // Roon draws the slider grey while muted
                            property bool startedBelowSoft: true
                            onPressedChanged: if (pressed) startedBelowSoft = !out.hasSoft || value <= Number(out.modelData.softLimit)
                            onMoved: {
                                let v = value;
                                // A drag stops at the comfort limit; only + goes past it.
                                if (out.hasSoft && startedBelowSoft && v > Number(out.modelData.softLimit)) {
                                    v = Number(out.modelData.softLimit);
                                    value = v;
                                }
                                Roon.muse("volume", { output: out.modelData.id, value: v });
                            }
                        }
                        // The range above the comfort limit, then the hard limits under the slider's ends.
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: 3
                            visible: out.hasSoft
                            Rectangle {
                                x: sl.leftPadding + (Number(out.modelData.softLimit) - sl.from) / Math.max(0.001, sl.to - sl.from) * sl.availableWidth
                                width: Math.max(0, sl.leftPadding + sl.availableWidth - x)
                                height: parent.height
                                radius: height / 2
                                color: Kirigami.Theme.negativeTextColor
                                opacity: 0.6
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: out.ct !== "HiddenNumber"
                            Controls.Label { text: root.valueText(Object.assign({}, out.modelData, { volume: out.hMin })); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                            Item { Layout.fillWidth: true }
                            Controls.Label { text: root.valueText(Object.assign({}, out.modelData, { volume: out.hMax })); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                        }
                    }
                    Item { visible: out.incremental; Layout.fillWidth: true }
                    Tool {
                        visible: out.slider || out.incremental
                        display: Controls.AbstractButton.TextOnly
                        text: "+"
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                        Accessible.name: "Volume up"
                        autoRepeat: true
                        Controls.ToolTip.text: "Volume up (Ctrl+Up)"
                        onClicked: { root.step(out.modelData, "up"); if (out.incremental) out.flash("Volume up"); }
                    }
                    Controls.Label {
                        visible: out.slider && out.ct !== "HiddenNumber"
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 3.5
                        horizontalAlignment: Text.AlignRight
                        text: root.valueText(out.modelData)
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }
        Controls.Button {
            visible: root.grouped && root.outputs.filter(o => root.hasSlider(o) || o.controlType === "Incremental").length > 1
            Layout.alignment: Qt.AlignRight
            flat: true
            icon.name: root.allMuted ? "audio-volume-high" : "audio-volume-muted"
            text: root.allMuted ? "UnMute all" : "Mute all"
            onClicked: Roon.muse("muteAll", { on: !root.allMuted })
        }
        // popup_zone_volume_limits_nag
        Kirigami.InlineMessage {
            visible: root.limitsHint && !root.nagClosed
            Layout.fillWidth: true
            type: Kirigami.MessageType.Information
            text: "Volume limits ensure your music doesn't get too loud."
            showCloseButton: true
            onVisibleChanged: if (!visible && root.limitsHint && root.opened) { root.nagClosed = true; root.showTip = true; }
            actions: [
                Kirigami.Action { text: "Set limits now"; onTriggered: { root.close(); root.limitsNag(); } }
            ]
        }
    }

    component Tool: Controls.ToolButton {
        Layout.preferredWidth: root.compact ? Kirigami.Units.gridUnit * 2.5 : -1
        Layout.preferredHeight: root.compact ? Kirigami.Units.gridUnit * 2.5 : -1
        display: Controls.AbstractButton.IconOnly
        checkable: false
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
}
