import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Zone settings (dialog_zone_settings) and Sleep timer (dialog_zone_timer), as one M3 basic
// dialog: surfaceContainerHigh, corner XL, headline + sections, text buttons at the end.
Popup {
    id: root
    focus: true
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
        if (which === "icons") iconDialog.open();
        else if (which === "standby") devSetup.begin("autoStandby", e);
        else if (which === "limits") devSetup.begin("volumeLimits", e);
        else if (which === "device") devSetup.begin("device", e);
        else if (which === "picker") { devSetup.begin("device", e); devSetup.openPicker(false); }
        else if (which === "choose") chooser.open();
        else if (which === "info") deviceInfo.openFor(root.audioDevice(e));
        else if (which === "advanced") devSetup.advanced = true;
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
        if (endpoints.length === 1) devSetup.begin("device", endpoints[0].oid);
        else if (endpoints.length > 1) chooser.open();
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
        height: Math.max(drBtn.implicitHeight, drCol.implicitHeight + Ui.spacingXS)
        Column {
            id: drCol
            anchors.left: parent.left
            anchors.right: drBtn.left
            anchors.rightMargin: Ui.spacingM
            anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: dr.title }
            StyledText { width: parent.width; visible: text !== ""; text: dr.detail; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            StyledText { width: parent.width; visible: text !== ""; text: dr.value; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        DButton { id: drBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: dr.button; onClicked: dr.activated() }
    }
    component Label: StyledText { color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
    modal: true
    width: Math.min(520, parent ? parent.width - 48 : 520)
    // Centred as the (taller) settings dialog would be, in both modes: the title stays put
    // when the same dialog opens as Sleep timer.
    readonly property real bodyMax: parent ? parent.height - Ui.spacingXL * 2 - topPadding - bottomPadding - title.implicitHeight - buttons.implicitHeight - Ui.spacingL * 3 : 600
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.max(Ui.spacingXL, Math.round((parent.height - (topPadding + bottomPadding + title.implicitHeight + Math.min(mode === "sleep" ? sleepSection.implicitHeight : settingsSection.implicitHeight, bodyMax) + buttons.implicitHeight + Ui.spacingL * 3)) / 2)) : 0
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    // Only a name she actually edited is sent (a zone update while open changes nothing).
    property bool nameEdited: false
    onAboutToShow: {
        nameField.text = zs.name && zs.name !== defaultName() ? zs.name : "";
        nameEdited = false;
        const i = sleepStops.indexOf(zs.sleepMinutes || 15);
        sleepStop = i >= 0 ? i : 0;
    }
    onOpened: {
        if (mode === "settings" && !limitsNag) nameField.forceActiveFocus();
        if (limitsNag) Qt.callLater(() => { settingsFlick.contentY = Math.max(0, Math.min(settingsFlick.contentHeight - settingsFlick.height, devHeader.y - Ui.spacingS)); });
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

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { id: title; text: root.mode === "sleep" ? "Sleep timer" : "Zone settings"; font.pixelSize: Ui.fontSizeXXLarge }

        // --- settings -------------------------------------------------------------------------
        Flickable {
            id: settingsFlick
            visible: root.mode === "settings"
            width: parent.width
            height: Math.min(settingsSection.implicitHeight, root.bodyMax)
            contentHeight: settingsSection.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollBar.vertical: ScrollBar { policy: settingsFlick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            SmoothWheel {}
        Column {
            id: settingsSection
            width: settingsFlick.width - (settingsFlick.interactive ? Ui.spacingM : 0)
            spacing: Ui.spacingM
            Label { text: (root.zone.outputs || []).length > 1 ? "Grouped zone name" : "Zone name" }
            Rectangle {
                width: parent.width; height: 48
                radius: Theme.radius("xs")
                color: Theme.surfaceContainerHighest
                border.width: nameField.activeFocus ? 2 : 0
                border.color: Theme.primary
                // The whole field takes the click, not only the text.
                MouseArea { anchors.fill: parent; cursorShape: Qt.IBeamCursor; onClicked: nameField.forceActiveFocus() }
                TextInput {
                    id: nameField
                    anchors.fill: parent
                    anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true   // a long name scrolls inside the field
                    font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge
                    color: Theme.onSurface
                    selectionColor: Theme.withAlpha(Theme.primary, 0.3)
                    selectedTextColor: Theme.onSurface
                    onTextEdited: root.nameEdited = true
                    onAccepted: root.commitName()
                    // Roon's placeholder: the name made from the zone's endpoints.
                    StyledText { visible: nameField.text === ""; anchors.verticalCenter: parent.verticalCenter; text: root.defaultName(); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeLarge }
                }
            }
            // Zone icon (Roon: "Zone icon" / "Edit zone icon").
            Row {
                width: parent.width
                spacing: Ui.spacingM
                Rectangle {
                    width: 48; height: 48; radius: 24
                    color: Theme.secondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                    DIcon { anchors.centerIn: parent; name: icons.symbol(zoneIconKey); color: Theme.onSecondaryContainer }
                }
                Column {
                    width: parent.width - 48 - Ui.spacingM - iconBtn.width - Ui.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: "Zone icon" }
                    StyledText { width: parent.width; text: zoneIconKey === "default" || zoneIconKey === "" ? "Default icon" : zoneIconKey; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
                DButton { id: iconBtn; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: "Edit zone icon"; onClicked: iconDialog.open() }
            }
            StyledText { text: "Zone options"; color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS }
            // Roon's rows: Crossfade time (when the Core can analyse), Volume leveling, then the leveling target and default.
            Row {
                visible: !!root.zs.analysisSupported
                width: parent.width
                spacing: Ui.spacingM
                Label { width: parent.width - xfade.width - Ui.spacingM; text: "Crossfade time"; font.pixelSize: Ui.fontSizeMedium; color: Theme.onSurface; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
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
                buttonHeight: Ui.buttonHeightS
                value: String(root.zs.leveling || 0)
                options: [{ text: "Off", value: "0" }, { text: "Track", value: "1" }, { text: "Album", value: "2" }, { text: "Auto", value: "3" }]
                onSelected: v => Roon.zoneSetting("leveling", Number(v))
            }
            Row {
                visible: !!root.zs.supportsLevelingTarget || !!root.zone.supportsLevelingTarget
                width: parent.width
                spacing: Ui.spacingM
                Label { width: parent.width - target.width - Ui.spacingM; text: "Target volume level"; font.pixelSize: Ui.fontSizeMedium; color: Theme.onSurface; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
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
                spacing: Ui.spacingM
                Label { width: parent.width - fallback.width - Ui.spacingM; text: "Volume adjustment when loudness is unknown"; font.pixelSize: Ui.fontSizeMedium; color: Theme.onSurface; wrapMode: Text.WordWrap; elide: Text.ElideNone; anchors.verticalCenter: parent.verticalCenter }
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
            StyledText {
                id: devHeader
                visible: root.endpoints.length > 0
                text: root.endpoints.length > 1 ? "Audio devices in group" : "Audio device"
                color: Theme.primary; font.weight: Ui.fontWeightMedium; topPadding: Ui.spacingS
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
                    height: devCol.implicitHeight + Ui.spacingL * 2
                    radius: Theme.radius("l")
                    color: Theme.surfaceContainerHighest
                    Column {
                        id: devCol
                        anchors.fill: parent
                        anchors.margins: Ui.spacingL
                        spacing: Ui.spacingS
                        Row {
                            width: parent.width
                            spacing: Ui.spacingM
                            Rectangle {
                                width: 40; height: 40; radius: Theme.radius("m")
                                color: Theme.secondaryContainer
                                DIcon { anchors.centerIn: parent; name: "speaker"; color: Theme.onSecondaryContainer }
                            }
                            Column {
                                width: parent.width - 40 - Ui.spacingM
                                anchors.verticalCenter: parent.verticalCenter
                                StyledText { width: parent.width; visible: text !== ""; text: devCard.out.typeText || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                StyledText { width: parent.width; text: devCard.modelData.name || "Unnamed"; font.weight: Ui.fontWeightMedium }
                                StyledText { width: parent.width; visible: text !== ""; text: devCard.modelData.product && devCard.modelData.product.name ? devCard.modelData.product.name : (devCard.out.device || ""); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                                StyledText { width: parent.width; visible: text !== ""; text: devCard.out.deviceInfo || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                            }
                        }
                        // "DEVICE INFO": RAAT devices that report a version (menu_audiodevice_info).
                        LinkText {
                            visible: !!devCard.dev.hasDeviceInfo
                            text: "DEVICE INFO"
                            color: Theme.primary
                            font.pixelSize: Ui.fontSizeSmall
                            font.weight: Ui.fontWeightMedium
                            onActivated: deviceInfo.openFor(devCard.dev)
                        }
                        DeviceRow {
                            visible: !!devCard.modelData.supportsAutoSleep
                            title: "Auto standby"
                            detail: "Roon will automatically set your device to standby if you haven't played anything recently."
                            value: devCard.modelData.autoSleepEnabled ? "On" : "Never"
                            button: "Set auto standby"
                            onActivated: devSetup.begin("autoStandby", devCard.modelData.oid)
                        }
                        DeviceRow {
                            id: limitsRow
                            visible: !!devCard.modelData.supportsVolumeLimits
                            enabled: devCard.limitsOk
                            title: "Volume limits"
                            detail: "Set volume limits for safe and comfortable listening."
                            value: "Comfort " + root.limitText(devCard.modelData.volumeSoftLimit) + " · Safety " + root.limitText(devCard.modelData.volumeHardLimitMin) + " to " + root.limitText(devCard.modelData.volumeHardLimitMax)
                            button: "Volume Limits"
                            onActivated: { root.limitsNag = false; devSetup.begin("volumeLimits", devCard.modelData.oid); }
                            // popup_zone_volume_limits_tip: the blue pointer at the first endpoint's button after the nag.
                            Rectangle {
                                visible: root.limitsNag && devCard.limitsOk && root.endpoints.findIndex(e => !!e.supportsVolumeLimits) === devCard.index
                                z: 10
                                width: tipText.implicitWidth + Ui.spacingL * 2
                                height: 32
                                radius: Theme.radius("s")
                                color: Theme.primary
                                anchors.right: parent.right
                                anchors.bottom: parent.top
                                anchors.bottomMargin: Ui.spacingXS
                                StyledText { id: tipText; anchors.centerIn: parent; text: "Set volume limits here"; color: Theme.onPrimary; font.weight: Ui.fontWeightBold }
                                Rectangle { width: 10; height: 10; rotation: 45; color: Theme.primary; anchors.horizontalCenter: parent.right; anchors.horizontalCenterOffset: -40; y: parent.height - 5 }
                            }
                        }
                        DeviceRow {
                            title: "Device setup"
                            detail: devCard.modelData.product && devCard.modelData.product.name ? "" : "Unidentified device"
                            button: "Device setup"
                            onActivated: devSetup.begin("device", devCard.modelData.oid)
                        }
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
            spacing: Ui.spacingM
            StyledText { width: parent.width; text: root.zone.name || ""; font.weight: Ui.fontWeightMedium }
            // A grouped zone lists its endpoints, an unnamed one as a field.
            Repeater {
                model: (root.zone.outputs || []).length > 1 ? root.zone.outputs : []
                delegate: EndpointLines { required property var modelData; width: sleepSection.width; output: modelData; renamable: true }
            }
            DSlider {
                id: sleepSlider
                width: parent.width
                from: 0
                to: 4
                value: root.sleepStop
                showStop: true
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
                    delegate: StyledText {
                        required property var modelData
                        required property int index
                        x: Math.max(0, Math.min(parent.width - width, index / 4 * parent.width - width / 2))
                        text: modelData
                        color: root.sleepStop === index ? Theme.primary : Theme.onSurfaceVariant
                        font.weight: root.sleepStop === index ? Ui.fontWeightMedium : Theme.fontWeight
                        MouseArea { anchors.fill: parent; anchors.margins: -6; enabled: sleepSlider.enabled; cursorShape: Qt.PointingHandCursor; onClicked: root.sleepStop = index }
                    }
                }
            }
            StyledText {
                visible: root.sleepRunning
                width: parent.width
                text: root.sleepStatus()
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeSmall
                font.weight: Ui.fontWeightMedium
            }
        }

        // Parented to the overlay the dialog itself sits in, so they open while it is closed too (the zone menu).
        DeviceSetupDialog { id: devSetup; parent: root.parent; anchors.centerIn: root.parent }
        DeviceInfoDialog { id: deviceInfo; parent: root.parent; anchors.centerIn: root.parent }
        // Roon's "Choose a zone" (dialog_audio_device_picker): which endpoint to set up.
        DDialog {
            id: chooser
            parent: root.parent
            anchors.centerIn: root.parent
            heading: "Choose a zone"
            dialogWidth: 400
            DTextField { id: chooseFilter; width: parent.width; placeholder: "Filter" }
            Repeater {
                model: root.endpoints.filter(e => chooseFilter.text === "" || (e.name || "").toLowerCase().indexOf(chooseFilter.text.toLowerCase()) >= 0)
                delegate: ListRow {
                    required property var modelData
                    width: parent.width
                    height: 60
                    onClicked: { chooser.close(); devSetup.begin("device", modelData.oid); }
                    Row {
                        anchors.fill: parent
                        spacing: Ui.spacingM
                        DIcon { name: "speaker"; anchors.verticalCenter: parent.verticalCenter; color: Theme.onSurfaceVariant }
                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { text: modelData.name || "Unnamed" }
                            StyledText { text: root.audioDevice(modelData.oid).name || root.outputOf(modelData).device || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                    }
                }
            }
            buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: chooser.close() } ]
        }
        // Roon's "Zone icons" picker.
        DDialog {
            id: iconDialog
            heading: "Zone icons"
            dialogWidth: 460
            Grid {
                id: iconGrid
                width: parent.width
                readonly property int cols: Math.max(4, Math.floor((width + Ui.spacingS) / (64 + Ui.spacingS)))
                columns: cols
                columnSpacing: Ui.spacingS
                rowSpacing: Ui.spacingS
                Repeater {
                    model: icons.icons
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool current: modelData[0] === root.zoneIconKey || (modelData[0] === "default" && root.zoneIconKey === "")
                        width: (iconGrid.width - (iconGrid.cols - 1) * Ui.spacingS) / iconGrid.cols
                        height: 64; radius: Theme.radius("l")
                        color: current ? Theme.secondaryContainer : Theme.surfaceContainerHighest
                        StateLayer { hovered: im.containsMouse; pressed: im.pressed }
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - Ui.spacingXS * 2
                            spacing: 2
                            DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: modelData[1]; color: current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                            StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: modelData[0] === "default" ? "Default icon" : modelData[0]; font.pixelSize: 10; color: current ? Theme.onSecondaryContainer : Theme.onSurfaceVariant }
                        }
                        MouseArea { id: im; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { Roon.muse("zoneIcon", { key: modelData[0] }); iconDialog.close(); } }
                    }
                }
            }
            buttons: [ DButton { variant: "text"; text: "Cancel"; onClicked: iconDialog.close() } ]
        }

        Row {
            id: buttons
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton {
                visible: root.mode === "sleep" && root.sleepRunning
                variant: "tonal"; text: "Cancel sleep timer"
                onClicked: Roon.zoneSetting("sleep", 0)
            }
            DButton {
                visible: root.mode === "sleep" && !root.sleepRunning
                variant: "filled"; text: "Set sleep timer"
                onClicked: { Roon.zoneSetting("sleep", root.sleepStops[root.sleepStop]); root.close(); }
            }
            DButton {
                variant: "text"; text: root.mode === "sleep" ? "Close" : "Done"
                onClicked: root.close()   // aboutToHide commits the name
            }
        }
    }

}
