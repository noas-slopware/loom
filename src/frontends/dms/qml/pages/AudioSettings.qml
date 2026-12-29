import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    readonly property int tileColumns: Ui.compact ? 1 : Math.max(1, Math.floor((width + Style.spacingS) / (340 + Style.spacingS)))
    readonly property real tileWidth: Math.floor((width - (tileColumns - 1) * Style.spacingS) / tileColumns)
    signal zoneRenameRequested(string zoneOid, string zoneName)

    // On the cards' left edge, as Settings' own section titles and notes.
    component Section: LineText {
        topPadding: Style.spacingL
        bottomPadding: Style.spacingS
        font.pixelSize: Style.fontSizeLarge
        font.weight: Style.fontWeightMedium
        color: Style.primary
    }
    component Note: LineText {
        width: parent ? parent.width : 0
        rightPadding: Style.spacingS
        bottomPadding: Style.spacingS
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    // Enabling: a candidate_match asks which product it is first, AirPlay asks for its code or
    // password, an uncertified Roon Ready device shows Roon's warning.
    function enable(d) {
        if (d.notCertified) uncertified.get().openFor(d);
        if (d.productState === "candidate_match") { picker.get().begin({ enableFlow: true, device: d.oid, deviceName: d.name }); return; }
        if (d.deviceType === "AirPlayAudioDevice" || d.kind === "AirPlay") {
            airplay.get().device = d;
            if (d.requiresPassword) { airplay.get().verify = false; airplay.get().ask(""); return; }
            airplay.get().verify = true;
            airplay.get().waiting = true;
            Roon.muse("airplayStartPin", { oid: d.oid });
            return;
        }
        Roon.muse("enableAudioDevice", { oid: d.oid });
    }
    // The AirPlay code dialog opens once the device shows its code.
    Connections {
        target: Roon
        function onAudioDevicesChanged() {
            if (!airplay.item?.waiting || !airplay.item.device) return;
            for (const g of (Roon.audioDevices || []))
                for (const d of (g.devices || []))
                    if (d.oid === airplay.get().device.oid && d.pinStarted) { airplay.get().waiting = false; airplay.get().device = d; airplay.get().ask(""); }
        }
        function onMessage(text) {
            if (text === "HQPlayer added!" && root.pendingHq !== "") { hqAdded.get().host = root.pendingHq; root.pendingHq = ""; hqAdded.get().open(); }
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
            spacing: Style.spacingS
            Row {
                width: parent.width
                spacing: Style.spacingM
                topPadding: Style.spacingL
                Rectangle {
                    width: 48; height: 48; radius: Style.cornerRadiusL
                    color: Style.secondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                    DIcon { size: Style.iconSize; anchors.centerIn: parent; name: srv.modelData.isCore ? "dns" : "computer"; color: Style.onSecondaryContainer }
                }
                Column {
                    width: parent.width - 48 - scan.width - Style.spacingM * 2
                    anchors.verticalCenter: parent.verticalCenter
                    LineText {
                        width: parent.width
                        text: srv.modelData.isThisMachine ? "This PC" : srv.modelData.isCore ? "Connected to Roon Server" : srv.modelData.host
                        font.pixelSize: Style.fontSizeLarge
                        font.weight: Style.fontWeightMedium
                    }
                    LineText {
                        width: parent.width
                        visible: text !== ""
                        text: srv.modelData.isCore ? "These devices are connected to your Roon Server directly." : [srv.modelData.ip, srv.modelData.version ? "RAAT " + srv.modelData.version : ""].filter(x => !!x).join(" · ")
                        color: Style.onSurfaceVariant
                        font.pixelSize: Style.fontSizeSmall
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                }
                Row {
                    id: scan
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    DLoadingIndicator { visible: !!srv.modelData.refreshing; running: visible; size: 28; anchors.verticalCenter: parent.verticalCenter }
                    LoomButton {
                        variant: "text"
                        buttonHeight: Style.buttonHeightXS
                        iconName: "refresh"
                        text: srv.modelData.refreshing ? "Refreshing..." : "Scan for devices"
                        enabled: !srv.modelData.refreshing
                        onClicked: Roon.muse("audioDeviceRefresh", { server: srv.modelData.oid })
                    }
                }
            }
            LineText {
                visible: !!srv.modelData.softwareOlder
                width: parent.width
                text: "Warning: The software running on this PC is older than the software managing your Audio devices."
                color: Style.error
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            // No common device: Roon's tile that opens the whole list.
            Rectangle {
                visible: srv.shown.length === 0 && srv.hidden.length > 0 && !srv.all
                width: parent.width
                height: 64
                radius: Style.cornerRadiusL
                color: Style.hostChipSurface
                LineText { anchors.fill: parent; anchors.margins: Style.spacingL; verticalAlignment: Text.AlignVCenter; text: "No commonly used devices found. Click to see all available Audio devices."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                StateLayer { id: nm; anchors.fill: parent; onClicked: root.toggleAll(srv.modelData.oid) }
            }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: srv.all ? srv.shown.concat(srv.hidden) : srv.shown
                    delegate: DeviceTile { required property var modelData; device: modelData }
                }
            }
            LoomButton {
                visible: srv.hidden.length > 0 && (srv.shown.length > 0 || srv.all)
                variant: "text"
                buttonHeight: Style.buttonHeightXS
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
            spacing: Style.spacingS
            Row { spacing: Style.spacingS; DIcon { size: Style.iconSize; name: sec.modelData.icon; color: Style.primary; anchors.verticalCenter: parent.verticalCenter } Section { text: sec.modelData.text; leftPadding: 0 } }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater { model: sec.devices; delegate: DeviceTile { required property var modelData; device: modelData } }
            }
        }
    }
    // Squeezebox: its devices, or Roon's LMS notes.
    Column {
        readonly property var devices: root.networked.filter(d => d.listSection === "squeezebox")
        visible: devices.length > 0 || !!root.squeeze.supported
        width: root.width
        spacing: Style.spacingS
        Row { spacing: Style.spacingS; DIcon { size: Style.iconSize; name: "speaker"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter } Section { text: "Squeezebox"; leftPadding: 0 } }
        Flow {
            width: parent.width
            spacing: Style.spacingS
            Repeater { model: parent.parent.devices; delegate: DeviceTile { required property var modelData; device: modelData } }
        }
        Note {
            visible: parent.devices.length === 0 && !root.squeeze.enabled && !!root.squeeze.activity
            text: "Roon's Squeezebox support conflicts with LMS. Make sure that LMS is turned off before turning on Squeezebox Support."
        }
        LoomButton {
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
        spacing: Style.spacingS
        Row { spacing: Style.spacingS; DIcon { size: Style.iconSize; name: "graphic_eq"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter } Section { text: "HQPlayer"; leftPadding: 0 } }
        Flow {
            width: parent.width
            spacing: Style.spacingS
            Repeater { model: parent.parent.devices; delegate: DeviceTile { required property var modelData; device: modelData } }
        }
        LoomButton { visible: !!root.hq.supported; variant: "tonal"; iconName: "add"; text: "Add HQPlayer"; onClicked: hqAdd.get().begin() }
    }

    // ---- one device tile ------------------------------------------------------------------------
    component DeviceTile: Rectangle {
        id: tile
        property var device: ({})
        readonly property bool on: !!device.enabled
        width: root.tileWidth
        height: tileCol.implicitHeight + Style.spacingL * 2
        radius: Style.cornerRadiusL
        color: on ? Style.chipSurfaceNested : Style.hostChipSurface
        ContextTap { onRequested: (x, y) => { if (tile.on) { tileMenu.x = x; tileMenu.y = y; tileMenu.open(); } } }
        Column {
            id: tileCol
            x: Style.spacingL
            y: Style.spacingL
            width: parent.width - Style.spacingL * 2 - (tile.on ? 40 : 0)
            spacing: 2
            LineText { width: parent.width; text: tile.on && tile.device.zoneName ? tile.device.zoneName : tile.device.name; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; visible: tile.on && !!tile.device.zoneName && tile.device.zoneName !== tile.device.name; text: tile.device.name || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { width: parent.width; visible: !!tile.device.ip && !tile.device.connectionText; text: tile.device.ip || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            Row {
                visible: !!tile.device.isHdmiPort
                spacing: Style.spacingXS
                DIcon { name: tile.device.sinkConnected ? "check_circle" : "do_not_disturb_on"; size: Style.iconSizeSmall; filled: true; color: tile.device.sinkConnected ? Style.primary : Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                LineText { text: tile.device.hdmiText || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            }
            LineText { width: parent.width; visible: text !== ""; text: tile.device.outputName || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText { width: parent.width; visible: text !== ""; text: tile.device.outputText || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LineText { width: parent.width; visible: text !== ""; text: tile.device.connectionText || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            LineText {
                width: parent.width
                visible: text !== ""
                text: tile.device.statusText || (tile.on ? "Enabled" : "Disabled")
                color: tile.device.statusFailed ? Style.error : Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
                font.weight: Style.fontWeightMedium
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LinkText {
                visible: !!tile.device.notCertified
                text: "Uncertified"
                color: Style.error
                font.pixelSize: Style.fontSizeSmall
                onActivated: uncertifiedTip.get().open()
                Lazy {
                    id: uncertifiedTip
                    LoomDialog {
                        id: uncertifiedTip
                        dialogWidth: 360
                        LineText { width: parent.width; text: "This device has not been certified by Roon Labs and may not function properly."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                        buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: uncertifiedTip.close() } ]
                    }
                }
            }
            LinkText {
                visible: tile.on && !!tile.device.hasDeviceInfo
                text: "Device info"
                color: Style.primary
                font.pixelSize: Style.fontSizeSmall
                onActivated: deviceInfo.get().openFor(tile.device)
            }
            Row {
                spacing: Style.spacingS
                topPadding: Style.spacingS
                LoomButton {
                    visible: !tile.on
                    variant: "tonal"
                    buttonHeight: Style.buttonHeightXS
                    text: "Enable"
                    onClicked: root.enable(tile.device)
                }
                LoomButton {
                    visible: tile.on && !!tile.device.zoneId && tile.device.zoneId !== Roon.currentZoneId
                    variant: "text"
                    buttonHeight: Style.buttonHeightXS
                    text: "Use"
                    onClicked: Roon.currentZoneId = tile.device.zoneId
                }
            }
        }
        // Roon's settings button on an enabled tile (menu_endpoint).
        LoomIconButton {
            id: gear
            visible: tile.on
            x: parent.width - width - Style.spacingS
            y: Style.spacingS
            iconName: "settings"
            tooltipText: "Settings"
            onClicked: { tileMenu.x = gear.x; tileMenu.y = gear.y + gear.height; tileMenu.open(); }
        }
        ActionMenu {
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
                if (a === "setup") devSetup.get().beginDevice(tile.device.oid);
                else if (a === "retry") Roon.muse("retryAudioDevice", { oid: tile.device.oid });
                else if (a === "remove") Roon.muse("removeAudioDevice", { oid: tile.device.oid });
                else if (a === "forceExit") Roon.muse("forceExitAudioDevice", { oid: tile.device.oid });
                else if (a === "info") deviceInfo.get().openFor(tile.device);
                else if (a === "rename") root.zoneRenameRequested(tile.device.zoneOid, tile.device.zoneName || tile.device.name);
                else if (a === "disable") Roon.disableAudioDevice(tile.device.oid, tile.device.deviceType);
            }
        }
    }

    Lazy { id: devSetup; DeviceSetupDialog {} }
    Lazy { id: deviceInfo; DeviceInfoDialog {} }
    Lazy { id: picker; DevicePickerDialog {} }
    // dialog_airplay_password: the code the device shows, or its password.
    Lazy {
        id: airplay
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
    }
    // dialog_uncertified_roonready.
    Lazy {
        id: uncertified
        LoomDialog {
            id: uncertified
            property var device: ({})
            function openFor(d) { device = d; open(); }
            heading: "There's a problem with this device."
            dialogWidth: 420
            LineText { width: parent.width; text: (uncertified.device.name || "") + (uncertified.device.ip ? " (" + uncertified.device.ip + ")" : ""); font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; text: "Unfortunately, the manufacturer has not yet completed certification for this device."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LineText { width: parent.width; text: "Contact your device's manufacturer to find out when they expect this device to be certified for use with Roon."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: uncertified.close() } ]
        }
    }
    // dialog_add_hqplayer.
    Lazy {
        id: hqAdd
        LoomDialog {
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
            LineText {
                width: parent.width
                textFormat: Text.StyledText
                text: "Type the IP address of the device running HQPlayer below. If HQPlayer is running on the same device as your Roon Server, just leave \"localhost\"."
                linkColor: Style.primary
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                onLinkActivated: link => Ui.openWeb(link)
                MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton; cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            LoomTextField { id: hqHost; width: parent.width; labelText: "Host name or IP address"; placeholderText: "Enter a network address"; isError: hqAdd.tried && text.trim() === ""; onAccepted: hqAdd.submit() }
            LineText { visible: hqAdd.tried && hqHost.text.trim() === ""; text: "Enter a network address"; color: Style.error }
            LineText { width: parent.width; text: "Requires HQPlayer Desktop 4.16.2+ or HQPlayer Embedded 4.29.3+"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: hqAdd.close() },
                LoomButton { variant: "filled"; text: "Add"; enabled: hqHost.text.trim() !== ""; onClicked: hqAdd.submit() }
            ]
        }
    }
    // dialog_added_hqplayer.
    Lazy {
        id: hqAdded
        LoomDialog {
            id: hqAdded
            property string host: ""
            heading: "HQPlayer added!"
            dialogWidth: 400
            Row { spacing: Style.spacingM; DIcon { size: Style.iconSize; name: "graphic_eq"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter } LineText { text: hqAdded.host; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter } }
            LineText { width: parent.width; text: "To configure your HQPlayer zone, visit Audio Settings."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "filled"; text: "Ok"; onClicked: hqAdded.close() } ]
        }
    }
}
