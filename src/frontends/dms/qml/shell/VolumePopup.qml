import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's volume popup (popup_zone_volume): the zone's buttons (standby, sleep timer, transfer,
// switch zone, zone settings), then every endpoint by its volume control type: a level slider with
// its hard-limit labels and the comfort limit, the - and + buttons (volumeStep, repeating while
// held), Incremental controls with their hint text, and the fixed / unavailable lines.
LoomPopup {
    id: root

    // Compact windows (under 600 dp): a bottom sheet over a scrim instead of a popover at its button.
    function placeSheet() {
        if (!sheet || !parent) return;
        const o = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = parent.mapFromItem(Overlay.overlay, 0, 0).x;
        y = o.y;
    }
    signal openZones
    signal transferZone
    signal zoneSettings
    signal sleepTimer
    signal openDisplays
    signal openDsp
    signal setLimits
    readonly property var zone: Roon.currentZone
    readonly property var outputs: zone.outputs || []
    readonly property bool grouped: outputs.length > 1
    readonly property bool allMuted: outputs.length > 0 && outputs.every(o => !!o.muted)
    // Roon's level types draw a slider; the rest (Incremental, Fixed, None, unavailable) don't.
    function hasSlider(o) { return o.available !== false && ["Other", "Meridian", "DigitalAttenuationDb", "HiddenNumber"].indexOf(o.controlType || (o.hasVolume ? "Other" : "Fixed")) >= 0; }
    readonly property var sortedOutputs: outputs.filter(o => hasSlider(o)).concat(outputs.filter(o => !hasSlider(o)))
    readonly property var standbyOutputs: outputs.filter(o => !!o.supportsStandby)
    // Roon nudges the user to set limits while none are set (the comfort limit is at the top, or the safety range is the whole device range).
    readonly property var limitEp: (Roon.zoneSetup.endpoints || []).find(e => !!e.supportsVolumeLimits)
    readonly property bool suggestLimits: !!limitEp && (limitEp.volumeSoftLimit >= limitEp.volumeHardLimitMax || limitEp.volumeSoftLimit <= limitEp.volumeHardLimitMin)
    readonly property bool anyDisplayActive: (Roon.displays || []).some(d => !!d.activeOnCurrent)
    readonly property bool audioInput: (zone.mode || "").indexOf("AudioInput") === 0
    function levelText(o, v) {
        if (o.controlType === "HiddenNumber") return "";
        const n = Math.round(v * 10) / 10;
        return o.controlType === "DigitalAttenuationDb" || o.volumeType === "db" ? n + " dB" : String(n);
    }
    function step(o, dir) {
        const soft = o.softLimit !== undefined && o.softLimit < o.max && (dir === "up" ? (o.volume || 0) < o.softLimit : true);
        Roon.muse("volumeStep", { output: o.id, dir: dir, limit: soft ? "softlimit" : "hardlimit" });
    }

    width: 380
    padding: Style.spacingL

    // A - or + button: one step on press, then repeating while held (Roon's add_timer_repeating).
    component StepButton: LoomIconButton {
        id: sb
        property var output: ({})
        property string dir: "up"
        iconName: dir === "up" ? "add_circle" : "do_not_disturb_on"
        tooltipText: (dir === "up" ? "Volume up" : "Volume down") + (dir === "up" ? " (Ctrl+Up)" : " (Ctrl+Down)")
        signal stepped
        onClicked: {}
        Timer { id: rep; interval: 400; repeat: true; onTriggered: { interval = 120; root.step(sb.output, sb.dir); sb.stepped(); } }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onPressed: { root.step(sb.output, sb.dir); sb.stepped(); rep.interval = 400; rep.start(); }
            onReleased: rep.stop()
            onCanceled: rep.stop()
        }
    }

    contentItem: Column {
        spacing: Style.spacingM
        Row {
            width: parent.width
            LineText {
                width: parent.width - buttons.width
                text: root.zone.name || ""
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
                anchors.verticalCenter: parent.verticalCenter
            }
            Row {
                id: buttons
                // Standby: one power button, or one behind a menu when several endpoints have one.
                LoomIconButton {
                    id: power
                    visible: root.standbyOutputs.length > 0
                    iconName: "power_settings_new"
                    iconColor: root.standbyOutputs.some(o => !!o.isStandby) ? Style.error : Style.onSurfaceVariant
                    tooltipText: "Standby"
                    onClicked: {
                        if (root.standbyOutputs.length === 1) Roon.muse("standby", { output: root.standbyOutputs[0].id });
                        else powerMenu.open();
                    }
                    ActionMenu {
                        id: powerMenu
                        y: power.height
                        items: root.standbyOutputs.map(o => ({ text: (o.endpointName || o.name || "Unnamed") + (o.isStandby ? " (standby)" : ""), icon: "power_settings_new", action: o.id }))
                        onTriggered: a => Roon.muse("standby", { output: a })
                    }
                }
                LoomIconButton { visible: Roon.features.zones; iconName: Roon.zoneSettings.sleepOn ? "bedtime" : "bedtime_off"; tooltipText: "Sleep timer"; onClicked: root.sleepTimer() }
                LoomIconButton { iconName: "swap_horiz"; tooltipText: "Transfer zone"; visible: !root.audioInput && Roon.features.zones; enabled: (Roon.zones || []).length > 1; onClicked: root.transferZone() }
                LoomIconButton { iconName: Roon.arcMode ? "speaker" : "speaker_group"; tooltipText: Roon.arcMode ? "Outputs" : "Switch zone"; onClicked: root.openZones() }
                LoomIconButton { visible: Roon.features.zones; iconName: "settings"; tooltipText: "Zone settings"; onClicked: root.zoneSettings() }
            }
        }
        Repeater {
            model: root.sortedOutputs
            delegate: Column {
                id: out
                required property var modelData
                readonly property var o: modelData
                readonly property string type: o.controlType || (o.hasVolume ? "Other" : "Fixed")
                readonly property bool slider: root.hasSlider(o)
                readonly property bool incremental: o.available !== false && type === "Incremental"
                readonly property real soft: o.softLimit !== undefined && o.softLimit > o.min && o.softLimit < o.max ? o.softLimit : o.max
                property string hint: ""
                width: parent.width
                spacing: Style.spacingXS
                Timer { id: hintTimer; interval: 1200; onTriggered: out.hint = "" }
                function flash(t) { hint = t; hintTimer.restart(); }
                // A grouped zone names each endpoint (an editable field, placeholder "Unnamed").
                LoomTextField {
                    visible: root.grouped
                    width: Math.min(parent.width, 260)
                    fieldHeight: Style.buttonHeightXS
                    topPadding: 0
                    bottomPadding: 0
                    placeholderText: "Unnamed"
                    Component.onCompleted: text = out.o.endpointName !== undefined ? out.o.endpointName : (out.o.name || "")
                    onAccepted: { Roon.muse("outputRename", { output: out.o.id, name: text.trim() }); setFocus(false); }
                }
                // Fixed, none, unavailable.
                Row {
                    visible: !out.slider && !out.incremental
                    spacing: Style.spacingS
                    DIcon { size: Style.iconSize; name: "volume_up"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    LineText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: out.o.available === false ? "Audio device is unavailable" : out.type === "TemporarilyUnavailable" ? "Volume control is unavailable" : "Volume control is fixed"
                        color: Style.onSurfaceVariant
                    }
                }
                // Incremental: mute, the hint, - and +.
                Row {
                    visible: out.incremental
                    width: parent.width
                    spacing: Style.spacingS
                    LoomIconButton { iconName: out.o.muted ? "volume_off" : "volume_up"; tooltipText: "Mute"; anchors.verticalCenter: parent.verticalCenter; onClicked: { Roon.toggleMute(out.o.id); out.flash("Toggle mute"); } }
                    LineText { width: parent.width - 40 * 3 - Style.spacingS * 3; text: out.hint; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    StepButton { output: out.o; dir: "down"; anchors.verticalCenter: parent.verticalCenter; onStepped: out.flash("Volume down") }
                    StepButton { output: out.o; dir: "up"; anchors.verticalCenter: parent.verticalCenter; onStepped: out.flash("Volume up") }
                }
                // A level: mute, -, the slider, +, the value; the hard limits under the slider's ends.
                Row {
                    visible: out.slider
                    width: parent.width
                    spacing: Style.spacingXS
                    LoomIconButton { iconName: out.o.muted ? "volume_off" : "volume_up"; tooltipText: out.o.muted ? "Unmute" : "Mute"; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.toggleMute(out.o.id) }
                    StepButton { output: out.o; dir: "down"; anchors.verticalCenter: parent.verticalCenter }
                    Item {
                        id: sliderBox
                        width: parent.width - 40 * 3 - 56 - Style.spacingXS * 4
                        height: 54
                        anchors.verticalCenter: parent.verticalCenter
                        // Past the comfort limit only the buttons go: a drag stops there until released.
                        Rectangle {
                            visible: out.soft < out.o.max
                            x: sl.width * (out.soft - out.o.min) / Math.max(1e-9, out.o.max - out.o.min)
                            width: sl.width - x
                            height: 4
                            radius: 2
                            y: sl.y + sl.height + 2
                            color: Style.error
                            opacity: 0.6
                        }
                        LoomSlider {
                            id: sl
                            width: parent.width
                            y: 4
                            from: out.o.min
                            to: out.o.max
                            value: out.o.volume || 0
                            opacity: out.o.muted ? 0.45 : 1
                            onMoved: v => Roon.muse("volume", { output: out.o.id, value: Math.min(v > out.soft && (out.o.volume || 0) <= out.soft ? out.soft : v, out.o.max) })
                        }
                        LineText { anchors.left: parent.left; anchors.bottom: parent.bottom; text: root.levelText(out.o, out.o.min); font.pixelSize: 10; color: Style.onSurfaceVariant }
                        LineText { anchors.right: parent.right; anchors.bottom: parent.bottom; text: root.levelText(out.o, out.o.max); font.pixelSize: 10; color: Style.onSurfaceVariant }
                    }
                    StepButton { output: out.o; dir: "up"; anchors.verticalCenter: parent.verticalCenter }
                    LineText {
                        width: 56
                        text: root.levelText(out.o, out.o.volume || 0)
                        horizontalAlignment: Text.AlignRight
                        font.weight: Style.fontWeightMedium
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }
        }
        // Grouped zones: one button mutes or unmutes every output (the daemon loops over them).
        LoomButton {
            visible: root.grouped
            width: parent.width
            variant: "tonal"
            iconName: root.allMuted ? "volume_up" : "volume_off"
            text: root.allMuted ? "UnMute all" : "Mute all"
            buttonHeight: Style.buttonHeightXS
            onClicked: Roon.muse("muteAll", { on: !root.allMuted })
        }
        Row {
            visible: root.suggestLimits
            width: parent.width
            spacing: Style.spacingM
            LineText {
                width: parent.width - limitsBtn.width - Style.spacingM
                anchors.verticalCenter: parent.verticalCenter
                text: "Volume limits ensure your music doesn't get too loud."
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LoomButton { id: limitsBtn; anchors.verticalCenter: parent.verticalCenter; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Set limits now"; onClicked: root.setLimits() }
        }
        Rectangle { width: parent.width; height: 1; color: Style.outlineVariant; opacity: 0.6 }
        // Roon's volume popup entries: Display zone (cast / Web display) and MUSE (DSP / Signal path).
        Row {
            width: parent.width
            spacing: Style.spacingS
            LoomButton {
                visible: Roon.features.audioDevices
                width: (parent.width - parent.spacing) / 2
                variant: root.anyDisplayActive ? "filled" : "tonal"
                iconName: "tv"
                text: "Displays"
                tooltipText: "Display zone"
                buttonHeight: Style.buttonHeightXS
                onClicked: root.openDisplays()
            }
            LoomButton {
                width: Roon.features.audioDevices ? (parent.width - parent.spacing) / 2 : parent.width
                variant: (Roon.arcMode ? ArcApi.museOn : !!Roon.zoneDsp.config && !Roon.zoneDsp.config.isBypass) ? "filled" : "tonal"
                iconName: "tune"
                text: "MUSE"
                tooltipText: "MUSE (Ctrl+/)"
                buttonHeight: Style.buttonHeightXS
                onClicked: root.openDsp()
            }
        }
    }
}
