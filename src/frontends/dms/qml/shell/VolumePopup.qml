import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's volume popup (popup_zone_volume): the zone's buttons (standby, sleep timer, transfer,
// switch zone, zone settings), then every endpoint by its volume control type: a level slider with
// its hard-limit labels and the comfort limit, the - and + buttons (volumeStep, repeating while
// held), Incremental controls with their hint text, and the fixed / unavailable lines.
Popup {
    id: root
    focus: true

    // Compact windows (under 600 dp): a bottom sheet over a scrim instead of a popover at its button.
    readonly property bool sheet: Ui.compact && !!Overlay.overlay
    function placeSheet() {
        if (!sheet || !parent) return;
        const o = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = parent.mapFromItem(Overlay.overlay, 0, 0).x;
        y = o.y;
    }
    modal: sheet
    dim: sheet
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onAboutToShow: Qt.callLater(placeSheet)
    onHeightChanged: if (visible) placeSheet()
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

    width: sheet ? Overlay.overlay.width : 380
    padding: Ui.spacingL
    background: PopupSurface {}
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.mediumDuration }
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Ui.longDuration; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }

    // A - or + button: one step on press, then repeating while held (Roon's add_timer_repeating).
    component StepButton: DIconButton {
        id: sb
        property var output: ({})
        property string dir: "up"
        icon: dir === "up" ? "add_circle" : "do_not_disturb_on"
        tooltip: (dir === "up" ? "Volume up" : "Volume down") + (dir === "up" ? "	Ctrl+Up" : "	Ctrl+Down")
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
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingM
        Row {
            width: parent.width
            StyledText {
                width: parent.width - buttons.width
                text: root.zone.name || ""
                font.pixelSize: Ui.fontSizeLarge
                font.weight: Ui.fontWeightMedium
                anchors.verticalCenter: parent.verticalCenter
            }
            Row {
                id: buttons
                // Standby: one power button, or one behind a menu when several endpoints have one.
                DIconButton {
                    id: power
                    visible: root.standbyOutputs.length > 0
                    icon: "power_settings_new"
                    iconColor: root.standbyOutputs.some(o => !!o.isStandby) ? Theme.error : Theme.onSurfaceVariant
                    tooltip: "Standby"
                    onClicked: {
                        if (root.standbyOutputs.length === 1) Roon.muse("standby", { output: root.standbyOutputs[0].id });
                        else powerMenu.open();
                    }
                    DMenu {
                        id: powerMenu
                        y: power.height
                        items: root.standbyOutputs.map(o => ({ text: (o.endpointName || o.name || "Unnamed") + (o.isStandby ? " (standby)" : ""), icon: "power_settings_new", action: o.id }))
                        onTriggered: a => Roon.muse("standby", { output: a })
                    }
                }
                DIconButton { visible: Roon.features.zones; icon: Roon.zoneSettings.sleepOn ? "bedtime" : "bedtime_off"; tooltip: "Sleep timer"; onClicked: root.sleepTimer() }
                DIconButton { icon: "swap_horiz"; tooltip: "Transfer zone"; visible: !root.audioInput && Roon.features.zones; enabled: (Roon.zones || []).length > 1; onClicked: root.transferZone() }
                DIconButton { icon: Roon.arcMode ? "speaker" : "speaker_group"; tooltip: Roon.arcMode ? "Outputs" : "Switch zone"; onClicked: root.openZones() }
                DIconButton { visible: Roon.features.zones; icon: "settings"; tooltip: "Zone settings"; onClicked: root.zoneSettings() }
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
                spacing: Ui.spacingXS
                Timer { id: hintTimer; interval: 1200; onTriggered: out.hint = "" }
                function flash(t) { hint = t; hintTimer.restart(); }
                // A grouped zone names each endpoint (an editable field, placeholder "Unnamed").
                Rectangle {
                    visible: root.grouped
                    width: Math.min(parent.width, 260)
                    height: 30
                    radius: Theme.radius("xs")
                    color: nameIn.activeFocus ? Theme.surfaceContainerHighest : "transparent"
                    border.width: nameIn.activeFocus ? 2 : 0
                    border.color: Theme.primary
                    TextInput {
                        id: nameIn
                        anchors.fill: parent
                        anchors.leftMargin: Ui.spacingXS
                        verticalAlignment: TextInput.AlignVCenter
                        clip: true
                        font.family: Theme.fontFamily
                        font.pixelSize: Ui.fontSizeMedium
                        color: Theme.onSurfaceVariant
                        Component.onCompleted: text = out.o.endpointName !== undefined ? out.o.endpointName : (out.o.name || "")
                        onAccepted: { Roon.muse("outputRename", { output: out.o.id, name: text.trim() }); focus = false; }
                        StyledText { visible: nameIn.text === ""; anchors.verticalCenter: parent.verticalCenter; text: "Unnamed"; color: Theme.onSurfaceVariant }
                    }
                }
                // Fixed, none, unavailable.
                Row {
                    visible: !out.slider && !out.incremental
                    spacing: Ui.spacingS
                    DIcon { name: "volume_up"; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    StyledText {
                        anchors.verticalCenter: parent.verticalCenter
                        text: out.o.available === false ? "Audio device is unavailable" : out.type === "TemporarilyUnavailable" ? "Volume control is unavailable" : "Volume control is fixed"
                        color: Theme.onSurfaceVariant
                    }
                }
                // Incremental: mute, the hint, - and +.
                Row {
                    visible: out.incremental
                    width: parent.width
                    spacing: Ui.spacingS
                    DIconButton { icon: out.o.muted ? "volume_off" : "volume_up"; tooltip: "Mute"; anchors.verticalCenter: parent.verticalCenter; onClicked: { Roon.toggleMute(out.o.id); out.flash("Toggle mute"); } }
                    StyledText { width: parent.width - 40 * 3 - Ui.spacingS * 3; text: out.hint; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                    StepButton { output: out.o; dir: "down"; anchors.verticalCenter: parent.verticalCenter; onStepped: out.flash("Volume down") }
                    StepButton { output: out.o; dir: "up"; anchors.verticalCenter: parent.verticalCenter; onStepped: out.flash("Volume up") }
                }
                // A level: mute, -, the slider, +, the value; the hard limits under the slider's ends.
                Row {
                    visible: out.slider
                    width: parent.width
                    spacing: Ui.spacingXS
                    DIconButton { icon: out.o.muted ? "volume_off" : "volume_up"; tooltip: out.o.muted ? "Unmute" : "Mute"; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.toggleMute(out.o.id) }
                    StepButton { output: out.o; dir: "down"; anchors.verticalCenter: parent.verticalCenter }
                    Item {
                        id: sliderBox
                        width: parent.width - 40 * 3 - 56 - Ui.spacingXS * 4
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
                            color: Theme.error
                            opacity: 0.6
                        }
                        DSlider {
                            id: sl
                            width: parent.width
                            y: 4
                            from: out.o.min
                            to: out.o.max
                            value: out.o.volume || 0
                            opacity: out.o.muted ? 0.45 : 1
                            onMoved: v => Roon.muse("volume", { output: out.o.id, value: Math.min(v > out.soft && (out.o.volume || 0) <= out.soft ? out.soft : v, out.o.max) })
                        }
                        StyledText { anchors.left: parent.left; anchors.bottom: parent.bottom; text: root.levelText(out.o, out.o.min); font.pixelSize: 10; color: Theme.onSurfaceVariant }
                        StyledText { anchors.right: parent.right; anchors.bottom: parent.bottom; text: root.levelText(out.o, out.o.max); font.pixelSize: 10; color: Theme.onSurfaceVariant }
                    }
                    StepButton { output: out.o; dir: "up"; anchors.verticalCenter: parent.verticalCenter }
                    StyledText {
                        width: 56
                        text: root.levelText(out.o, out.o.volume || 0)
                        horizontalAlignment: Text.AlignRight
                        font.weight: Ui.fontWeightMedium
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }
        }
        // Grouped zones: one button mutes or unmutes every output (the daemon loops over them).
        DButton {
            visible: root.grouped
            width: parent.width
            variant: "tonal"
            iconName: root.allMuted ? "volume_up" : "volume_off"
            text: root.allMuted ? "UnMute all" : "Mute all"
            buttonHeight: Ui.buttonHeightXS
            onClicked: Roon.muse("muteAll", { on: !root.allMuted })
        }
        Row {
            visible: root.suggestLimits
            width: parent.width
            spacing: Ui.spacingM
            StyledText {
                width: parent.width - limitsBtn.width - Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                text: "Volume limits ensure your music doesn't get too loud."
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeSmall
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            DButton { id: limitsBtn; anchors.verticalCenter: parent.verticalCenter; variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Set limits now"; onClicked: root.setLimits() }
        }
        Rectangle { width: parent.width; height: 1; color: Theme.outlineVariant; opacity: 0.6 }
        // Roon's volume popup entries: Display zone (cast / Web display) and MUSE (DSP / Signal path).
        Row {
            width: parent.width
            spacing: Ui.spacingS
            DButton {
                visible: Roon.features.audioDevices
                width: (parent.width - parent.spacing) / 2
                variant: root.anyDisplayActive ? "filled" : "tonal"
                iconName: "tv"
                text: "Displays"
                tooltip: "Display zone"
                buttonHeight: Ui.buttonHeightXS
                onClicked: root.openDisplays()
            }
            DButton {
                width: Roon.features.audioDevices ? (parent.width - parent.spacing) / 2 : parent.width
                variant: (Roon.arcMode ? ArcApi.museOn : !!Roon.zoneDsp.config && !Roon.zoneDsp.config.isBypass) ? "filled" : "tonal"
                iconName: "tune"
                text: "MUSE"
                tooltip: "MUSE	Ctrl+/"
                buttonHeight: Ui.buttonHeightXS
                onClicked: root.openDsp()
            }
        }
    }
}
