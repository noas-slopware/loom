import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's volume popup: per-output sliders, plus the zone switcher, transfer and
// zone settings buttons (help: zone).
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
    // Roon nudges the user to set limits while none are set (the comfort limit is at the top, or the safety range is the whole device range).
    readonly property var limitEp: (Roon.zoneSetup.endpoints || []).find(e => !!e.supportsVolumeLimits)
    readonly property bool suggestLimits: !!limitEp && (limitEp.volumeSoftLimit >= limitEp.volumeHardLimitMax || limitEp.volumeSoftLimit <= limitEp.volumeHardLimitMin)
    readonly property bool anyDisplayActive: (Roon.displays || []).some(d => !!d.activeOnCurrent)

    width: sheet ? Overlay.overlay.width : 360
    padding: Ui.spacingL
    background: PopupSurface {}
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.mediumDuration }
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Ui.longDuration; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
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
                DIconButton { icon: Roon.zoneSettings.sleepOn ? "bedtime" : "bedtime_off"; tooltip: "Sleep timer"; onClicked: root.sleepTimer() }
                DIconButton { icon: "swap_horiz"; tooltip: "Transfer zone"; enabled: (Roon.zones || []).length > 1; onClicked: root.transferZone() }
                DIconButton { icon: "speaker_group"; tooltip: "Switch zone"; onClicked: root.openZones() }
                DIconButton { icon: "settings"; tooltip: "Zone settings"; onClicked: root.zoneSettings() }
            }
        }
        Repeater {
            model: root.zone.outputs || []
            delegate: Column {
                id: out
                required property var modelData
                width: parent.width
                spacing: Ui.spacingXS
                StyledText {
                    visible: (root.zone.outputs || []).length > 1
                    text: out.modelData.name
                    color: Theme.onSurfaceVariant
                }
                Row {
                    width: parent.width
                    spacing: Ui.spacingS
                    DIconButton {
                        icon: out.modelData.muted ? "volume_off" : "volume_up"
                        anchors.verticalCenter: parent.verticalCenter
                        enabled: !!out.modelData.hasVolume
                        onClicked: Roon.toggleMute(out.modelData.id)
                    }
                    StyledText {
                        visible: !out.modelData.hasVolume
                        width: parent.width - 40 - Ui.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Fixed volume: set it on the device."
                        color: Theme.onSurfaceVariant
                    }
                    DSlider {
                        visible: !!out.modelData.hasVolume
                        width: parent.width - 40 - 56 - Ui.spacingS * 2
                        from: out.modelData.min
                        to: out.modelData.max
                        value: out.modelData.volume || 0
                        anchors.verticalCenter: parent.verticalCenter
                        onMoved: v => Roon.setVolume(out.modelData.id, Math.round(v))
                    }
                    StyledText {
                        visible: !!out.modelData.hasVolume
                        width: 56
                        text: Ui.volumeText(out.modelData)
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
        // Roon's volume popup entries: Displays (cast / Web display) and MUSE (DSP / Signal path).
        Row {
            width: parent.width
            spacing: Ui.spacingS
            DButton {
                width: (parent.width - parent.spacing) / 2
                variant: root.anyDisplayActive ? "filled" : "tonal"
                iconName: "tv"
                text: "Displays"
                buttonHeight: Ui.buttonHeightXS
                onClicked: root.openDisplays()
            }
            DButton {
                width: (parent.width - parent.spacing) / 2
                variant: !!Roon.zoneDsp.config && !Roon.zoneDsp.config.isBypass ? "filled" : "tonal"
                iconName: "tune"
                text: "MUSE"
                buttonHeight: Ui.buttonHeightXS
                onClicked: root.openDsp()
            }
        }
    }
}
