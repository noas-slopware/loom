import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Settings > Audio (settings_audio.broo): the RAAT servers ("This PC", "Connected to Roon
// Server", other machines) with "Scan for devices", then the networked devices by Roon's sections
// ("Roon Ready", "Roon Tested", "Other network devices", "Squeezebox", "HQPlayer"). Each device is a
// tile with its status lines, Enable, and while enabled the settings menu (Device setup, Retry,
// Remove, Force Exit, Device info, Disable). Data: audioDevices (docs: Audio devices).
Column {
    id: root
    spacing: 2
    objectName: "audioSettings"
    function showAll() { const m = {}; for (const s of servers) m[s.oid] = true; shownAll = m; }
    readonly property var groups: Roon.audioDevices || []
    readonly property var servers: groups.filter(g => !!g.oid)
    readonly property var networked: groups.filter(g => !g.oid).reduce((all, g) => all.concat(g.devices || []), [])
    readonly property var serverSetup: Roon.serverSettings.setup || ({})
    readonly property var squeeze: serverSetup.squeezebox || ({})
    readonly property var hq: serverSetup.hqplayer || ({})
    property var shownAll: ({})        // server oid -> the hidden devices are shown
    property string pendingHq: ""
    // Device tiles share the row: as many as fit at 340 px, widened so the last column ends on the page gutter.
    readonly property int tileColumns: Ui.compact ? 1 : Math.max(1, Math.floor((width + Ui.spacingS) / (340 + Ui.spacingS)))
    readonly property real tileWidth: Math.floor((width - (tileColumns - 1) * Ui.spacingS) / tileColumns)
    signal zoneRenameRequested(string zoneOid, string zoneName)

    component Section: StyledText {
        topPadding: Ui.spacingL
        bottomPadding: Ui.spacingS
        leftPadding: Ui.spacingS
        font.pixelSize: Ui.fontSizeLarge
        font.weight: Ui.fontWeightMedium
        color: Theme.primary
    }
    component Note: StyledText {
        width: parent ? parent.width : 0
        leftPadding: Ui.spacingS
        rightPadding: Ui.spacingS
        bottomPadding: Ui.spacingS
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    // Enabling: a candidate_match asks which product it is first, AirPlay asks for its code or
    // password, an uncertified Roon Ready device shows Roon's warning.
    function enable(d) {
        if (d.notCertified) uncertified.openFor(d);
        if (d.productState === "candidate_match") { picker.begin({ enableFlow: true, device: d.oid, deviceName: d.name }); return; }
        if (d.deviceType === "AirPlayAudioDevice" || d.kind === "AirPlay") {
            airplay.device = d;
            if (d.requiresPassword) { airplay.verify = false; airplay.ask(""); return; }
            airplay.verify = true;
            airplay.waiting = true;
            Roon.muse("airplayStartPin", { oid: d.oid });
            return;
        }
        Roon.muse("enableAudioDevice", { oid: d.oid });
    }
    // The AirPlay code dialog opens once the device shows its code.
    Connections {
        target: Roon
        function onAudioDevicesChanged() {
            if (!airplay.waiting || !airplay.device) return;
            for (const g of (Roon.audioDevices || []))
                for (const d of (g.devices || []))
                    if (d.oid === airplay.device.oid && d.pinStarted) { airplay.waiting = false; airplay.device = d; airplay.ask(""); }
        }
        function onMessage(text) {
            if (text === "HQPlayer added!" && root.pendingHq !== "") { hqAdded.host = root.pendingHq; root.pendingHq = ""; hqAdded.open(); }
        }
    }

    // ---- RAAT servers ---------------------------------------------------------------------------
    Note {
        visible: root.groups.length === 0
        text: Roon.internalLink === "connected" ? "No audio devices reported by Roon Core." : "Audio devices appear once Loom is connected to your Roon Core."
    }
    Repeater {
        model: root.servers
        delegate: Column {
            id: srv
            required property var modelData
            readonly property var devices: modelData.devices || []
            // Roon keeps the uncommon devices folded away (is_shown_device: loomd sends `shown` per device).
            readonly property var shown: devices.filter(d => d.shown !== undefined ? !!d.shown : !!d.enabled)
            readonly property var hidden: devices.filter(d => d.shown !== undefined ? !d.shown : !d.enabled)
            readonly property bool all: !!root.shownAll[modelData.oid]
            width: root.width
            spacing: Ui.spacingS
            Row {
                width: parent.width
                spacing: Ui.spacingM
                topPadding: Ui.spacingL
                Rectangle {
                    width: 48; height: 48; radius: Theme.radius("l")
                    color: Theme.secondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                    DIcon { anchors.centerIn: parent; name: srv.modelData.isCore ? "dns" : "computer"; color: Theme.onSecondaryContainer }
                }
                Column {
                    width: parent.width - 48 - scan.width - Ui.spacingM * 2
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText {
                        width: parent.width
                        text: srv.modelData.isThisMachine ? "This PC" : srv.modelData.isCore ? "Connected to Roon Server" : srv.modelData.host
                        font.pixelSize: Ui.fontSizeLarge
                        font.weight: Ui.fontWeightMedium
                    }
                    StyledText {
                        width: parent.width
                        visible: text !== ""
                        text: srv.modelData.isCore ? "These devices are connected to your Roon Server directly." : [srv.modelData.ip, srv.modelData.version ? "RAAT " + srv.modelData.version : ""].filter(x => !!x).join(" · ")
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeSmall
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                }
                Row {
                    id: scan
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingXS
                    BusyIndicator { visible: !!srv.modelData.refreshing; running: visible; width: 28; height: 28; anchors.verticalCenter: parent.verticalCenter }
                    DButton {
                        variant: "text"
                        buttonHeight: Ui.buttonHeightXS
                        iconName: "refresh"
                        text: srv.modelData.refreshing ? "Refreshing..." : "Scan for devices"
                        enabled: !srv.modelData.refreshing
                        onClicked: Roon.muse("audioDeviceRefresh", { server: srv.modelData.oid })
                    }
                }
            }
            StyledText {
                visible: !!srv.modelData.softwareOlder
                width: parent.width
                leftPadding: Ui.spacingS
                text: "Warning: The software running on this PC is older than the software managing your Audio devices."
                color: Theme.error
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            // No common device: Roon's tile that opens the whole list.
            Rectangle {
                visible: srv.shown.length === 0 && srv.hidden.length > 0 && !srv.all
                width: parent.width
                height: 64
                radius: Theme.radius("l")
                color: Theme.surfaceContainerLow
                StateLayer { hovered: nm.containsMouse; pressed: nm.pressed }
                StyledText { anchors.fill: parent; anchors.margins: Ui.spacingL; verticalAlignment: Text.AlignVCenter; text: "No commonly used devices found. Click to see all available Audio devices."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                MouseArea { id: nm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.toggleAll(srv.modelData.oid) }
            }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: srv.all ? srv.shown.concat(srv.hidden) : srv.shown
                    delegate: DeviceTile { required property var modelData; device: modelData }
                }
            }
            DButton {
                visible: srv.hidden.length > 0 && (srv.shown.length > 0 || srv.all)
                variant: "text"
                buttonHeight: Ui.buttonHeightXS
                iconName: srv.all ? "expand_less" : "expand_more"
                text: srv.all ? "Hide " + srv.hidden.length : srv.shown.length === 0 ? "Show all" : "Show " + srv.hidden.length + " more"
                onClicked: root.toggleAll(srv.modelData.oid)
            }
        }
    }
    function toggleAll(oid) { const m = Object.assign({}, shownAll); m[oid] = !m[oid]; shownAll = m; }

    // ---- networked devices, by Roon's sections --------------------------------------------------
    Repeater {
        model: [
            { id: "roonReady", text: "Roon Ready", icon: "verified" },
            { id: "roonTested", text: "Roon Tested", icon: "task_alt" },
            { id: "other", text: "Other network devices", icon: "lan" }
        ]
        delegate: Column {
            id: sec
            required property var modelData
            readonly property var devices: root.networked.filter(d => (d.listSection || "other") === modelData.id)
            visible: devices.length > 0
            width: root.width
            spacing: Ui.spacingS
            Row { spacing: Ui.spacingS; DIcon { name: sec.modelData.icon; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter } Section { text: sec.modelData.text; leftPadding: 0 } }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater { model: sec.devices; delegate: DeviceTile { required property var modelData; device: modelData } }
            }
        }
    }
    // Squeezebox: its devices, or Roon's LMS notes.
    Column {
        readonly property var devices: root.networked.filter(d => d.listSection === "squeezebox")
        visible: devices.length > 0 || !!root.squeeze.supported
        width: root.width
        spacing: Ui.spacingS
        Row { spacing: Ui.spacingS; DIcon { name: "speaker"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter } Section { text: "Squeezebox"; leftPadding: 0 } }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater { model: parent.parent.devices; delegate: DeviceTile { required property var modelData; device: modelData } }
        }
        Note {
            visible: parent.devices.length === 0 && !root.squeeze.enabled && !!root.squeeze.activity
            text: "Roon's Squeezebox support conflicts with LMS. Make sure that LMS is turned off before turning on Squeezebox Support."
        }
        DButton {
            visible: parent.devices.length === 0 && !root.squeeze.enabled
            variant: "tonal"
            text: "Enable Squeezebox support"
            onClicked: Roon.muse("coreSetEnableSqueezebox", { on: true })
        }
        Note {
            visible: parent.devices.length === 0 && !!root.squeeze.enabled
            text: "Searching for Squeezebox devices\n\nIf you don't see your Squeezebox devices here, make sure that LMS is turned off."
        }
    }
    // HQPlayer: its devices and Roon's Add.
    Column {
        readonly property var devices: root.networked.filter(d => d.listSection === "hqplayer")
        visible: devices.length > 0 || !!root.hq.supported
        width: root.width
        spacing: Ui.spacingS
        Row { spacing: Ui.spacingS; DIcon { name: "graphic_eq"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter } Section { text: "HQPlayer"; leftPadding: 0 } }
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            Repeater { model: parent.parent.devices; delegate: DeviceTile { required property var modelData; device: modelData } }
        }
        DButton { visible: !!root.hq.supported; variant: "tonal"; iconName: "add"; text: "Add HQPlayer"; onClicked: hqAdd.begin() }
    }

    // ---- one device tile ------------------------------------------------------------------------
    component DeviceTile: Rectangle {
        id: tile
        property var device: ({})
        readonly property bool on: !!device.enabled
        width: root.tileWidth
        height: tileCol.implicitHeight + Ui.spacingL * 2
        radius: Theme.radius("l")
        color: on ? Theme.surfaceContainerHigh : Theme.surfaceContainerLow
        ContextTap { onRequested: (x, y) => { if (tile.on) { tileMenu.x = x; tileMenu.y = y; tileMenu.open(); } } }
        Column {
            id: tileCol
            x: Ui.spacingL
            y: Ui.spacingL
            width: parent.width - Ui.spacingL * 2 - (tile.on ? 40 : 0)
            spacing: 2
            StyledText { width: parent.width; text: tile.on && tile.device.zoneName ? tile.device.zoneName : tile.device.name; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width; visible: tile.on && !!tile.device.zoneName && tile.device.zoneName !== tile.device.name; text: tile.device.name || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: parent.width; visible: !!tile.device.ip && !tile.device.connectionText; text: tile.device.ip || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            Row {
                visible: !!tile.device.isHdmiPort
                spacing: Ui.spacingXS
                DIcon { name: tile.device.sinkConnected ? "check_circle" : "do_not_disturb_on"; size: Ui.iconSizeSmall; filled: true; color: tile.device.sinkConnected ? Theme.primary : Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                StyledText { text: tile.device.hdmiText || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
            StyledText { width: parent.width; visible: text !== ""; text: tile.device.outputName || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: parent.width; visible: text !== ""; text: tile.device.outputText || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            StyledText { width: parent.width; visible: text !== ""; text: tile.device.connectionText || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText {
                width: parent.width
                visible: text !== ""
                text: tile.device.statusText || (tile.on ? "Enabled" : "Disabled")
                color: tile.device.statusFailed ? Theme.error : Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeSmall
                font.weight: Ui.fontWeightMedium
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LinkText {
                visible: !!tile.device.notCertified
                text: "Uncertified"
                color: Theme.error
                font.pixelSize: Ui.fontSizeSmall
                onActivated: uncertifiedTip.open()
                DDialog {
                    id: uncertifiedTip
                    dialogWidth: 360
                    StyledText { width: parent.width; text: "This device has not been certified by Roon Labs and may not function properly."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    buttons: [ DButton { variant: "text"; text: "Close"; onClicked: uncertifiedTip.close() } ]
                }
            }
            LinkText {
                visible: tile.on && !!tile.device.hasDeviceInfo
                text: "Device info"
                color: Theme.primary
                font.pixelSize: Ui.fontSizeSmall
                onActivated: deviceInfo.openFor(tile.device)
            }
            Row {
                spacing: Ui.spacingS
                topPadding: Ui.spacingS
                DButton {
                    visible: !tile.on
                    variant: "tonal"
                    buttonHeight: Ui.buttonHeightXS
                    text: "Enable"
                    onClicked: root.enable(tile.device)
                }
                DButton {
                    visible: tile.on && !!tile.device.zoneId && tile.device.zoneId !== Roon.currentZoneId
                    variant: "text"
                    buttonHeight: Ui.buttonHeightXS
                    text: "Use"
                    onClicked: Roon.currentZoneId = tile.device.zoneId
                }
            }
        }
        // Roon's settings button on an enabled tile (menu_endpoint).
        DIconButton {
            id: gear
            visible: tile.on
            x: parent.width - width - Ui.spacingS
            y: Ui.spacingS
            icon: "settings"
            tooltip: "Settings"
            onClicked: { tileMenu.x = gear.x; tileMenu.y = gear.y + gear.height; tileMenu.open(); }
        }
        DMenu {
            id: tileMenu
            items: [
                tile.device.supportsDeviceSetup ? { text: "Device setup", icon: "tune", action: "setup" } : null,
                tile.device.canRetry ? { text: "Retry", icon: "refresh", action: "retry" } : null,
                tile.device.canRemove ? { text: "Remove", icon: "delete", action: "remove" } : null,
                tile.device.supportsForceExit ? { text: "Force Exit", icon: "logout", action: "forceExit" } : null,
                tile.device.hasDeviceInfo ? { text: "Device info", icon: "info", action: "info" } : null,
                tile.device.zoneOid ? { text: "Rename zone", icon: "edit", action: "rename" } : null,
                { separator: true },
                { text: "Disable", icon: "block", action: "disable" }
            ].filter(i => !!i)
            onTriggered: a => {
                if (a === "setup") devSetup.beginDevice(tile.device.oid);
                else if (a === "retry") Roon.muse("retryAudioDevice", { oid: tile.device.oid });
                else if (a === "remove") Roon.muse("removeAudioDevice", { oid: tile.device.oid });
                else if (a === "forceExit") Roon.muse("forceExitAudioDevice", { oid: tile.device.oid });
                else if (a === "info") deviceInfo.openFor(tile.device);
                else if (a === "rename") root.zoneRenameRequested(tile.device.zoneOid, tile.device.zoneName || tile.device.name);
                else if (a === "disable") Roon.disableAudioDevice(tile.device.oid, tile.device.deviceType);
            }
        }
    }

    DeviceSetupDialog { id: devSetup }
    DeviceInfoDialog { id: deviceInfo }
    DevicePickerDialog { id: picker }
    // dialog_airplay_password: the code the device shows, or its password.
    TextPrompt {
        id: airplay
        property var device: null
        property bool verify: true
        property bool waiting: false
        heading: "AirPlay"
        label: verify ? "Enter the code shown on " + (device ? device.name : "") : "Please enter your AirPlay device's password"
        confirmText: "Ok"
        emptyError: verify ? "Enter the code shown on " + (device ? device.name : "") : "Please enter your AirPlay device's password"
        onAccepted: text => { if (airplay.device) Roon.muse("enableAudioDevice", { oid: airplay.device.oid, password: text }); }
    }
    // dialog_uncertified_roonready.
    DDialog {
        id: uncertified
        property var device: ({})
        function openFor(d) { device = d; open(); }
        heading: "There's a problem with this device."
        dialogWidth: 420
        StyledText { width: parent.width; text: (uncertified.device.name || "") + (uncertified.device.ip ? " (" + uncertified.device.ip + ")" : ""); font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: "Unfortunately, the manufacturer has not yet completed certification for this device."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { width: parent.width; text: "Contact your device's manufacturer to find out when they expect this device to be certified for use with Roon."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: uncertified.close() } ]
    }
    // dialog_add_hqplayer.
    DDialog {
        id: hqAdd
        heading: "Add HQPlayer output"
        dialogWidth: 440
        property bool tried: false
        function begin() { hqHost.text = "localhost"; tried = false; open(); }
        function submit() {
            tried = true;
            if (hqHost.text.trim() === "") return;
            root.pendingHq = hqHost.text.trim();
            Roon.muse("coreAddHqPlayer", { host: hqHost.text.trim() });
            close();
        }
        StyledText {
            width: parent.width
            textFormat: Text.StyledText
            text: "Type the IP address of the device running HQPlayer below. If HQPlayer is running on the same device as your Roon Server, just leave \"localhost\"."
            linkColor: Theme.primary
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            onLinkActivated: link => Ui.openWeb(link)
            MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton; cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        DTextField { id: hqHost; width: parent.width; label: "Host name or IP address"; placeholder: "Enter a network address"; error: hqAdd.tried && text.trim() === ""; onAccepted: hqAdd.submit() }
        StyledText { visible: hqAdd.tried && hqHost.text.trim() === ""; text: "Enter a network address"; color: Theme.error }
        StyledText { width: parent.width; text: "Requires HQPlayer Desktop 4.16.2+ or HQPlayer Embedded 4.29.3+"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: hqAdd.close() },
            DButton { variant: "filled"; text: "Add"; enabled: hqHost.text.trim() !== ""; onClicked: hqAdd.submit() }
        ]
    }
    // dialog_added_hqplayer.
    DDialog {
        id: hqAdded
        property string host: ""
        heading: "HQPlayer added!"
        dialogWidth: 400
        Row { spacing: Ui.spacingM; DIcon { name: "graphic_eq"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter } StyledText { text: hqAdded.host; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter } }
        StyledText { width: parent.width; text: "To configure your HQPlayer zone, visit Audio Settings."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "filled"; text: "Ok"; onClicked: hqAdded.close() } ]
    }
}
