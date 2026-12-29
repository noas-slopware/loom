import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Zone settings (dialog_zone_settings) and Sleep timer (dialog_zone_timer), as one M3 basic
// dialog: surfaceContainerHigh, corner XL, headline + sections, text buttons at the end.
LoomDialog {
    id: root
    property string mode: "settings"   // "settings" | "sleep"
    readonly property var zs: Roon.zoneSettings
    readonly property var zone: Roon.currentZone
    readonly property var endpoints: Roon.zoneSetup.endpoints || []
    readonly property string zoneIconKey: (Roon.zoneSetup.zone || {}).iconKey || "default"
    // Opened from the volume popup's "Set limits now": Roon points at the first Volume Limits button.
    property bool limitsNag: false
    ZoneIconMap { id: icons }
    // Screenshot hooks: the sub-dialogs.
    function hook(which) {
        const e = endpoints.length ? endpoints[0].oid : "";
        if (which === "icons") iconDialog.get().open();
        else if (which === "standby") devSetup.get().begin("autoStandby", e);
        else if (which === "limits") devSetup.get().begin("volumeLimits", e);
        else if (which === "device") devSetup.get().begin("device", e);
        else if (which === "picker") { devSetup.get().begin("device", e); devSetup.get().openPicker(false); }
        else if (which === "choose") chooser.get().open();
        else if (which === "info") deviceInfo.get().openFor(root.audioDevice(e));
        else if (which === "advanced") devSetup.get().advanced = true;
    }
    function limitText(v) { return String(Math.round((v || 0) * 10) / 10); }
    // The zone output and the Settings > Audio device behind a zoneSetup endpoint.
    function outputOf(ep) { return (zone.outputs || []).find(o => o.endpointOid === ep.oid) || ({}); }
    function audioDevice(epOid) {
        const ep = endpoints.find(e => e.oid === epOid) || ({});
        for (const g of (Roon.audioDevices || []))
            for (const d of (g.devices || []))
                if (d.oid === ep.deviceOid || (d.endpointOid && d.endpointOid === epOid)) return d;
        return ({});
    }
    // Roon's $zone_plus_count_name: the first endpoint's name + the count of the others.
    function defaultName() {
        const o = zone.outputs || [];
        const n = o.length ? (o[0].endpointName || o[0].name || "") : (zs.name || "");
        return o.length > 1 ? n + " + " + (o.length - 1) : n;
    }
    // Roon's zone menu "Device setup": one endpoint opens Device setup, several ask which first.
    function deviceSetup() {
        if (endpoints.length === 1) devSetup.get().begin("device", endpoints[0].oid);
        else if (endpoints.length > 1) chooser.get().open();
    }
    function openNag() { mode = "settings"; limitsNag = true; open(); }
    // The sleep timer slider's five stops (Roon: round(1 + pct * 4) -> 15, 30, 45, 60, 120 minutes).
    readonly property var sleepStops: [15, 30, 45, 60, 120]
    readonly property var sleepLabels: ["15 min", "30 min", "45 min", "1 hr", "2 hrs"]
    property int sleepStop: 0
    readonly property bool sleepRunning: !!zs.sleepOn || !!zs.sleepPendingAtTrackEnd
    property real now: Date.now()
    Timer { interval: 15000; repeat: true; running: root.visible && root.mode === "sleep"; onTriggered: root.now = Date.now() }
    function sleepStatus() {
        if (zs.sleepPendingAtTrackEnd) return "Playback will stop at the end of this track";
        if (!zs.sleepUntil) return "";
        const n = Math.max(0, Math.round((new Date(zs.sleepUntil).getTime() - now) / 60000));
        return n === 1 ? "Playback stops in 1 minute" : "Playback stops in " + n + " minutes";
    }

    component DeviceRow: Item {
        id: dr
        property string title
        property string detail
        property string value
        property string button
        property alias buttonItem: drBtn
        signal activated
        width: parent ? parent.width : 0
        height: Math.max(drBtn.implicitHeight, drCol.implicitHeight + Style.spacingXS)
        Column {
            id: drCol
            anchors.left: parent.left
            anchors.right: drBtn.left
            anchors.rightMargin: Style.spacingM
            anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: dr.title }
            LineText { width: parent.width; visible: text !== ""; text: dr.detail; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LineText { width: parent.width; visible: text !== ""; text: dr.value; color: Style.primary; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        LoomButton { id: drBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: dr.button; onClicked: dr.activated() }
    }
    component Label: LineText { color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
    dialogWidth: 520
    // Only a name that was edited is sent (a zone update while open changes nothing).
    property bool nameEdited: false
    onAboutToShow: {
        nameField.text = zs.name && zs.name !== defaultName() ? zs.name : "";
        nameEdited = false;
        const i = sleepStops.indexOf(zs.sleepMinutes || 15);
        sleepStop = i >= 0 ? i : 0;
    }
    onOpened: {
        if (mode === "settings" && !limitsNag) nameField.forceActiveFocus();
        if (limitsNag) Qt.callLater(root.scrollTo, devHeader);
    }
    onClosed: limitsNag = false
    // The name is kept however the dialog closes (Done, Enter, Escape, a click outside), like the
    // crossfade and leveling choices that apply at once. Enter trims; an emptied field goes back to
    // the default name.
    function commitName() {
        if (mode === "settings" && nameEdited && nameField.text.trim() !== (zs.name || ""))
            Roon.zoneSetting("name", nameField.text.trim());
        nameEdited = false;
    }
    onAboutToHide: commitName()

    heading: root.mode === "sleep" ? "Sleep timer" : "Zone settings"
    bodySpacing: Style.spacingL
    // --- settings -------------------------------------------------------------------------
    Column {
        id: settingsSection
        visible: root.mode === "settings"
        width: parent.width
        spacing: Style.spacingM
        Label { text: (root.zone.outputs || []).length > 1 ? "Grouped zone name" : "Zone name" }
        LoomTextField {
            id: nameField
            width: parent.width
            placeholderText: root.defaultName()
            onEdited: root.nameEdited = true
            onAccepted: root.commitName()
        }
        // Zone icon (Roon: "Zone icon" / "Edit zone icon").
        Row {
            width: parent.width
            spacing: Style.spacingM
            Rectangle {
                width: 48; height: 48; radius: 24
                color: Style.secondaryContainer
                anchors.verticalCenter: parent.verticalCenter
                DIcon { size: Style.iconSize; anchors.centerIn: parent; name: icons.symbol(zoneIconKey); color: Style.onSecondaryContainer }
            }
            Column {
                width: parent.width - 48 - Style.spacingM - iconBtn.width - Style.spacingM
                anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: "Zone icon" }
                LineText { width: parent.width; text: zoneIconKey === "default" || zoneIconKey === "" ? "Default icon" : zoneIconKey; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            }
            LoomButton { id: iconBtn; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "Edit zone icon"; onClicked: iconDialog.get().open() }
        }
        LineText { text: "Zone options"; color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS }
        // Roon's rows: Crossfade time (when the Core can analyse), Volume leveling, then the leveling target and default.
        Row {
            visible: !!root.zs.analysisSupported
            width: parent.width
            spacing: Style.spacingM
            Label { width: parent.width - xfade.width - Style.spacingM; text: "Crossfade time"; font.pixelSize: Style.fontSizeMedium; color: Style.onSurface; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
            ChoiceField {
                id: xfade
                fieldWidth: 160
                value: root.zs.crossfade || 0
                options: [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10].map(s => ({ value: s, label: s === 1 ? "1 second" : s + " seconds" }))
                onChoose: v => Roon.zoneSetting("crossfade", v)
            }
        }
        Label { text: "Volume leveling" }
        ConnectedButtonGroup {
            buttonHeight: Style.buttonHeightS
            value: String(root.zs.leveling || 0)
            options: [{ text: "Off", value: "0" }, { text: "Track", value: "1" }, { text: "Album", value: "2" }, { text: "Auto", value: "3" }]
            onSelected: v => Roon.zoneSetting("leveling", Number(v))
        }
        Row {
            visible: !!root.zs.supportsLevelingTarget || !!root.zone.supportsLevelingTarget
            width: parent.width
            spacing: Style.spacingM
            Label { width: parent.width - target.width - Style.spacingM; text: "Target volume level"; font.pixelSize: Style.fontSizeMedium; color: Style.onSurface; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
            ChoiceField {
                id: target
                fieldWidth: 180
                value: root.zs.levelingTarget !== undefined ? root.zs.levelingTarget : root.zone.levelingTarget
                options: [-14, -15, -16, -17, -18, -19, -20, -21, -22, -23, -24, -25].map(v => ({ value: v, label: v === -14 ? "-14LUFS (Default)" : v + "LUFS" }))
                onChoose: v => Roon.zoneSetting("levelingTarget", v)
            }
        }
        Row {
            visible: !!root.zs.supportsLevelingDefault || !!root.zone.supportsLevelingDefault
            width: parent.width
            spacing: Style.spacingM
            Label { width: parent.width - fallback.width - Style.spacingM; text: "Volume adjustment when loudness is unknown"; font.pixelSize: Style.fontSizeMedium; color: Style.onSurface; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
            ChoiceField {
                id: fallback
                fieldWidth: 160
                value: root.zs.levelingDefault !== undefined ? root.zs.levelingDefault : root.zone.levelingDefault
                options: Array.from({ length: 25 }, (_, i) => -i).map(v => ({ value: v, label: v === 0 ? "No Adjustment" : v + "dB" }))
                onChoose: v => Roon.zoneSetting("levelingDefault", v)
            }
        }
        // Each audio device of the zone (Roon's ep_item cards): type, name, device line, address, and
        // its auto standby, volume limits and Device setup through one setup transaction (DeviceSetupDialog).
        LineText {
            id: devHeader
            visible: root.endpoints.length > 0
            text: root.endpoints.length > 1 ? "Audio devices in group" : "Audio device"
            color: Style.primary; font.weight: Style.fontWeightMedium; topPadding: Style.spacingS
        }
        Repeater {
            id: devRep
            model: root.endpoints
            delegate: Rectangle {
                id: devCard
                required property var modelData
                required property int index
                readonly property var out: root.outputOf(modelData)
                readonly property var dev: root.audioDevice(modelData.oid)
                readonly property bool limitsOk: !!modelData.supportsVolumeLimits && out.controlType !== "Fixed" && out.controlType !== "None"
                width: settingsSection.width
                height: devCol.implicitHeight + Style.spacingL * 2
                radius: Style.cornerRadiusL
                color: Style.chipSurfaceNested
                Column {
                    id: devCol
                    anchors.fill: parent
                    anchors.margins: Style.spacingL
                    spacing: Style.spacingS
                    Row {
                        width: parent.width
                        spacing: Style.spacingM
                        Rectangle {
                            width: 40; height: 40; radius: Style.cornerRadiusM
                            color: Style.secondaryContainer
                            DIcon { size: Style.iconSize; anchors.centerIn: parent; name: "speaker"; color: Style.onSecondaryContainer }
                        }
                        Column {
                            width: parent.width - 40 - Style.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; visible: text !== ""; text: devCard.out.typeText || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                            LineText { width: parent.width; text: devCard.modelData.name || "Unnamed"; font.weight: Style.fontWeightMedium }
                            LineText { width: parent.width; visible: text !== ""; text: devCard.modelData.product && devCard.modelData.product.name ? devCard.modelData.product.name : (devCard.out.device || ""); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                            LineText { width: parent.width; visible: text !== ""; text: devCard.out.deviceInfo || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        }
                    }
                    // "DEVICE INFO": RAAT devices that report a version (menu_audiodevice_info).
                    LinkText {
                        visible: !!devCard.dev.hasDeviceInfo
                        text: "DEVICE INFO"
                        color: Style.primary
                        font.pixelSize: Style.fontSizeSmall
                        font.weight: Style.fontWeightMedium
                        onActivated: deviceInfo.get().openFor(devCard.dev)
                    }
                    DeviceRow {
                        visible: !!devCard.modelData.supportsAutoSleep
                        title: "Auto standby"
                        detail: "Roon will automatically set your device to standby if you haven't played anything recently."
                        value: devCard.modelData.autoSleepEnabled ? "On" : "Never"
                        button: "Set auto standby"
                        onActivated: devSetup.get().begin("autoStandby", devCard.modelData.oid)
                    }
                    DeviceRow {
                        id: limitsRow
                        visible: !!devCard.modelData.supportsVolumeLimits
                        enabled: devCard.limitsOk
                        title: "Volume limits"
                        detail: "Set volume limits for safe and comfortable listening."
                        value: "Comfort " + root.limitText(devCard.modelData.volumeSoftLimit) + " · Safety " + root.limitText(devCard.modelData.volumeHardLimitMin) + " to " + root.limitText(devCard.modelData.volumeHardLimitMax)
                        button: "Volume Limits"
                        onActivated: { root.limitsNag = false; devSetup.get().begin("volumeLimits", devCard.modelData.oid); }
                        // popup_zone_volume_limits_tip: the blue pointer at the first endpoint's button after the nag.
                        Rectangle {
                            visible: root.limitsNag && devCard.limitsOk && root.endpoints.findIndex(e => !!e.supportsVolumeLimits) === devCard.index
                            z: 10
                            width: tipText.implicitWidth + Style.spacingL * 2
                            height: 32
                            radius: Style.cornerRadiusS
                            color: Style.primary
                            anchors.right: parent.right
                            anchors.bottom: parent.top
                            anchors.bottomMargin: Style.spacingXS
                            LineText { id: tipText; anchors.centerIn: parent; text: "Set volume limits here"; color: Style.onPrimary; font.weight: Style.fontWeightBold }
                            Rectangle { width: 10; height: 10; rotation: 45; color: Style.primary; anchors.horizontalCenter: parent.right; anchors.horizontalCenterOffset: -40; y: parent.height - 5 }
                        }
                    }
                    DeviceRow {
                        title: "Device setup"
                        detail: devCard.modelData.product && devCard.modelData.product.name ? "" : "Unidentified device"
                        button: "Device setup"
                        onActivated: devSetup.get().begin("device", devCard.modelData.oid)
                    }
                }
            }
        }
    }

    // --- sleep timer (dialog_zone_timer) -----------------------------------------------------
    Column {
        id: sleepSection
        visible: root.mode === "sleep"
        width: parent.width
        spacing: Style.spacingM
        LineText { width: parent.width; text: root.zone.name || ""; font.weight: Style.fontWeightMedium }
        // A grouped zone lists its endpoints, an unnamed one as a field.
        Repeater {
            model: (root.zone.outputs || []).length > 1 ? root.zone.outputs : []
            delegate: EndpointLines { required property var modelData; width: sleepSection.width; output: modelData; renamable: true }
        }
        LoomSlider {
            id: sleepSlider
            width: parent.width
            from: 0
            to: 4
            value: root.sleepStop
            showStops: true
            enabled: !root.sleepRunning
            opacity: enabled ? 1 : 0.5
            onMoved: v => root.sleepStop = Math.round(v)
            onReleased: v => root.sleepStop = Math.round(v)
        }
        Item {
            width: parent.width
            height: 24
            opacity: sleepSlider.enabled ? 1 : 0.5
            Repeater {
                model: root.sleepLabels
                delegate: LineText {
                    required property var modelData
                    required property int index
                    x: Math.max(0, Math.min(parent.width - width, index / 4 * parent.width - width / 2))
                    text: modelData
                    color: root.sleepStop === index ? Style.primary : Style.onSurfaceVariant
                    font.weight: root.sleepStop === index ? Style.fontWeightMedium : Style.fontWeight
                    MouseArea { anchors.fill: parent; anchors.margins: -6; enabled: sleepSlider.enabled; cursorShape: Qt.PointingHandCursor; onClicked: root.sleepStop = index }
                }
            }
        }
        LineText {
            visible: root.sleepRunning
            width: parent.width
            text: root.sleepStatus()
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeSmall
            font.weight: Style.fontWeightMedium
        }
    }

    // Parented to the overlay the dialog itself sits in, so they open while it is closed too (the zone menu).
    Lazy { id: devSetup; DeviceSetupDialog { parent: root.parent; anchors.centerIn: root.parent } }
    Lazy { id: deviceInfo; DeviceInfoDialog { parent: root.parent; anchors.centerIn: root.parent } }
    // Roon's "Choose a zone" (dialog_audio_device_picker): which endpoint to set up.
    Lazy {
        id: chooser
        LoomDialog {
            id: chooser
            parent: root.parent
            anchors.centerIn: root.parent
            heading: "Choose a zone"
            dialogWidth: 400
            DSearchField { id: chooseFilter; width: parent.width; placeholderText: "Filter" }
            Repeater {
                model: root.endpoints.filter(e => chooseFilter.text === "" || (e.name || "").toLowerCase().indexOf(chooseFilter.text.toLowerCase()) >= 0)
                delegate: ListRow {
                    required property var modelData
                    width: parent.width
                    height: 60
                    onClicked: { chooser.close(); devSetup.get().begin("device", modelData.oid); }
                    Row {
                        anchors.fill: parent
                        spacing: Style.spacingM
                        DIcon { size: Style.iconSize; name: "speaker"; anchors.verticalCenter: parent.verticalCenter; color: Style.onSurfaceVariant }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            LineText { text: modelData.name || "Unnamed" }
                            LineText { text: root.audioDevice(modelData.oid).name || root.outputOf(modelData).device || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        }
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: chooser.close() } ]
        }
    }
    // Roon's "Zone icons" picker.
    Lazy {
        id: iconDialog
        LoomDialog {
            id: iconDialog
            heading: "Zone icons"
            dialogWidth: 460
            Grid {
                id: iconGrid
                width: parent.width
                readonly property int cols: Math.max(4, Math.floor((width + Style.spacingS) / (64 + Style.spacingS)))
                columns: cols
                columnSpacing: Style.spacingS
                rowSpacing: Style.spacingS
                Repeater {
                    model: icons.icons
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool current: modelData[0] === root.zoneIconKey || (modelData[0] === "default" && root.zoneIconKey === "")
                        width: (iconGrid.width - (iconGrid.cols - 1) * Style.spacingS) / iconGrid.cols
                        height: 64; radius: Style.cornerRadiusL
                        color: current ? Style.secondaryContainer : Style.chipSurfaceNested
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - Style.spacingXS * 2
                            spacing: 2
                            DIcon { size: Style.iconSize; anchors.horizontalCenter: parent.horizontalCenter; name: modelData[1]; color: current ? Style.onSecondaryContainer : Style.onSurfaceVariant }
                            LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData[0] === "default" ? "Default icon" : modelData[0]; font.pixelSize: 10; color: current ? Style.onSecondaryContainer : Style.onSurfaceVariant }
                        }
                        StateLayer { id: im; anchors.fill: parent; onClicked: { Roon.muse("zoneIcon", { key: modelData[0] }); iconDialog.close(); } }
                    }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: iconDialog.close() } ]
        }
    }
    buttons: [
        LoomButton {
                visible: root.mode === "sleep" && root.sleepRunning
                variant: "tonal"; text: "Cancel sleep timer"
                onClicked: Roon.zoneSetting("sleep", 0)
            },
        LoomButton {
                visible: root.mode === "sleep" && !root.sleepRunning
                variant: "filled"; text: "Set sleep timer"
                onClicked: { Roon.zoneSetting("sleep", root.sleepStops[root.sleepStop]); root.close(); }
            },
        LoomButton {
                variant: "text"; text: root.mode === "sleep" ? "Close" : "Done"
                onClicked: root.close()   // aboutToHide commits the name
            }
    ]

}
