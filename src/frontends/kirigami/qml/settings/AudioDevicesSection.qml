import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Audio's device list, as Roon's settings_audio: one group per RAAT server ("This PC", "Connected to Roon
// Server" or the machine's name, with "Scan for devices" and the older-software warning), then Roon's sections of the
// networked devices ("Roon Ready", "Roon Tested", "Other network devices", "Squeezebox", "HQPlayer"). A device tile has
// the name (the zone's when enabled, editable), the IP, the HDMI display state, the output, the connection and the
// status; Enable (identify first for a guessed product, AirPlay asks for its code or password, an uncertified Roon
// Ready device explains itself) or the settings menu: Device setup, Retry, Remove, Force Exit, Disable.
ColumnLayout {
    id: root
    spacing: 0
    readonly property var groups: Roon.audioDevices || []
    readonly property var servers: groups.filter(g => !!g.oid)
    readonly property var others: groups.filter(g => !g.oid).reduce((a, g) => a.concat(g.devices || []), [])
    readonly property var setup: (Roon.serverSettings && Roon.serverSettings.setup) || ({})
    readonly property var sb: setup.squeezebox || ({})
    readonly property var sections: [
        { id: "roonReady", title: "Roon Ready", icon: "audio-card" },
        { id: "roonTested", title: "Roon Tested", icon: "audio-card" },
        { id: "other", title: "Other network devices", icon: "network-wireless" }
    ]
    function inSection(id) { return others.filter(d => (d.listSection || "other") === id); }
    function enable(d) {
        if (d.notCertified) { uncertified.device = d; uncertified.open(); return; }
        if (d.productState === "candidate_match") {
            picker.deviceOid = String(d.oid);
            picker.openFor({ device: d.oid, deviceName: d.name, enableFlow: true });
            return;
        }
        if (d.deviceType === "AirPlayAudioDevice" && (d.requiresPassword || d.requiresVerification)) {
            if (!d.requiresPassword) Roon.muse("airplayStartPin", { oid: d.oid });
            airplay.device = d;
            airplay.open();
            return;
        }
        Roon.enableAudioDevice(d.oid, d.deviceType);
    }
    // Screenshot hooks.
    function shotDialog(which) {
        const all = groups.reduce((a, g) => a.concat(g.devices || []), []);
        if (which === "uncertified") enable(all.find(d => d.notCertified) || {});
        else if (which === "airplay") enable(all.find(d => d.deviceType === "AirPlayAudioDevice") || {});
        else if (which === "enable") enable(all.find(d => d.productState === "candidate_match" && !d.notCertified) || all.find(d => d.productState === "candidate_match") || {});
        else if (which === "hqplayer") hqAdd.open();
        else if (which === "hqadded") hqAdded.open();
        else if (which === "info") info.openFor(all.find(d => d.hasDeviceInfo) || {});
    }

    FormCard.FormHeader { title: "Audio outputs" }
    FormCard.FormCard {
        visible: root.groups.length === 0
        FormCard.FormTextDelegate {
            text: Roon.internalLink === "connected" ? "No audio devices reported by Roon Core." : "Audio devices appear once Loom is connected to your Roon Core."
        }
    }

    // RAAT servers.
    Repeater {
        model: root.servers
        delegate: ColumnLayout {
            id: srv
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            // Roon's "Show all" / "Show <n> more" / "Hide <n>" (settings_audio.raat_show_all_devices): the devices loomd marks
            // `shown` first; the rest only while this is on.
            property bool showAllDevices: false
            readonly property var allDevices: modelData.devices || []
            readonly property var commonDevices: allDevices.filter(d => d.shown !== false)
            readonly property int hiddenCount: modelData.hiddenCount !== undefined ? Number(modelData.hiddenCount) : allDevices.length - commonDevices.length
            readonly property string toggleText: showAllDevices ? "Hide " + hiddenCount : (commonDevices.length === 0 ? "Show all" : "Show " + hiddenCount + " more")
            FormCard.FormHeader {
                title: srv.modelData.isThisMachine ? "This PC" : srv.modelData.isCore ? "Connected to Roon Server"
                     : srv.modelData.host + (srv.modelData.ip ? " · " + srv.modelData.ip : "")
            }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    visible: !!srv.modelData.isCore
                    text: "These devices are connected to your Roon Server directly."
                }
                FormCard.FormTextDelegate {
                    visible: !!srv.modelData.softwareOlder
                    text: "Warning: The software running on this PC is older than the software managing your Audio devices."
                    textItem.color: Kirigami.Theme.negativeTextColor
                    textItem.wrapMode: Text.Wrap
                }
                FormCard.FormButtonDelegate {
                    icon.name: "view-refresh"
                    text: srv.modelData.refreshing ? "Refreshing..." : "Scan for devices"
                    enabled: !srv.modelData.refreshing
                    onClicked: Roon.muse("audioDeviceRefresh", { server: srv.modelData.oid })
                }
                FormCard.FormTextDelegate {
                    visible: srv.commonDevices.length === 0 && srv.hiddenCount > 0 && !srv.showAllDevices
                    text: "No commonly used devices found. Click to see all available Audio devices."
                    textItem.wrapMode: Text.Wrap
                }
                FormCard.FormButtonDelegate {
                    visible: srv.hiddenCount > 0
                    icon.name: srv.showAllDevices ? "go-up" : "go-down"
                    text: srv.toggleText
                    onClicked: srv.showAllDevices = !srv.showAllDevices
                }
                Repeater {
                    model: srv.showAllDevices ? srv.allDevices : srv.commonDevices
                    delegate: DeviceTile {}
                }
                // The same link again under a long list (the `_footer` copy).
                FormCard.FormButtonDelegate {
                    visible: srv.hiddenCount > 0 && srv.showAllDevices && srv.allDevices.length > 6
                    icon.name: "go-up"
                    text: srv.toggleText
                    onClicked: srv.showAllDevices = false
                }
            }
        }
    }

    // Networked devices by Roon's sections.
    Repeater {
        model: root.sections.filter(s => root.inSection(s.id).length > 0)
        delegate: ColumnLayout {
            id: sec
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            FormCard.FormHeader { title: sec.modelData.title }
            FormCard.FormCard {
                Repeater { model: root.inSection(sec.modelData.id); delegate: DeviceTile {} }
            }
        }
    }

    // Squeezebox.
    FormCard.FormHeader { visible: !!root.sb.supported || root.inSection("squeezebox").length > 0; title: "Squeezebox" }
    FormCard.FormCard {
        visible: !!root.sb.supported || root.inSection("squeezebox").length > 0
        Repeater { model: root.inSection("squeezebox"); delegate: DeviceTile {} }
        FormCard.FormTextDelegate {
            visible: root.inSection("squeezebox").length === 0 && !!root.sb.activity && !root.sb.enabled
            text: "Roon's Squeezebox support conflicts with LMS. Make sure that LMS is turned off before turning on Squeezebox Support."
            textItem.wrapMode: Text.Wrap
        }
        FormCard.FormButtonDelegate {
            visible: root.inSection("squeezebox").length === 0 && !!root.sb.activity && !root.sb.enabled
            icon.name: "audio-card"
            text: "Enable Squeezebox support"
            onClicked: Roon.muse("coreSetEnableSqueezebox", { on: true })
        }
        FormCard.FormTextDelegate {
            visible: root.inSection("squeezebox").length === 0 && !!root.sb.enabled
            text: "Searching for Squeezebox devices"
            description: "If you don't see your Squeezebox devices here, make sure that LMS is turned off."
        }
    }

    // HQPlayer.
    FormCard.FormHeader { visible: !!(root.setup.hqplayer && root.setup.hqplayer.supported) || root.inSection("hqplayer").length > 0; title: "HQPlayer" }
    FormCard.FormCard {
        visible: !!(root.setup.hqplayer && root.setup.hqplayer.supported) || root.inSection("hqplayer").length > 0
        Repeater { model: root.inSection("hqplayer"); delegate: DeviceTile {} }
        FormCard.FormButtonDelegate {
            visible: !!(root.setup.hqplayer && root.setup.hqplayer.supported)
            icon.name: "list-add"
            text: "Add HQPlayer output"
            onClicked: { hqHost.text = "localhost"; hqAdd.open(); }
        }
    }

    // ---------------------------------------------------------------- a device tile
    component DeviceTile: FormCard.FormCard {
        id: tile
        required property var modelData
        readonly property var d: modelData
        readonly property bool on: !!d.enabled
        property bool renaming: false
        Layout.fillWidth: true
        Kirigami.Theme.inherit: true
        FormCard.FormDelegateSeparator {}
        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        Controls.Label {
                            visible: !tile.renaming
                            Layout.fillWidth: true
                            text: tile.on && tile.d.zoneName ? tile.d.zoneName : (tile.d.name || "")
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Controls.TextField {
                            id: nameField
                            visible: tile.renaming
                            Layout.fillWidth: true
                            placeholderText: "Unnamed"
                            onAccepted: { Roon.renameAudioZone(String(tile.d.zoneOid), text.trim()); tile.renaming = false; }
                            Keys.onEscapePressed: tile.renaming = false
                        }
                        Controls.ToolButton {
                            visible: tile.on && !!tile.d.zoneOid && !tile.renaming
                            icon.name: "document-edit"
                            text: "Rename zone"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: { nameField.text = tile.d.zoneName || ""; tile.renaming = true; nameField.forceActiveFocus(); }
                        }
                    }
                    Small { text: tile.d.ip || "" }
                    RowLayout {
                        visible: !!tile.d.isHdmiPort
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            source: tile.d.sinkConnected ? "emblem-checked" : "dialog-cancel"
                            isMask: !tile.d.sinkConnected
                            color: tile.d.sinkConnected ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        }
                        Small { text: tile.d.hdmiText || (tile.d.sinkConnected ? "Display connected" : "No display connected") }
                    }
                    Small { text: tile.d.outputName || "" }
                    Small { text: tile.d.isSystemOutput ? "Audio will play out the default device." : (tile.d.outputText || "") }
                    Small { text: tile.d.connectionText || "" }
                    Small {
                        text: (tile.d.statusText || tile.d.status || "") + (tile.d.statusFailed && tile.d.errorMessage ? ": " + tile.d.errorMessage : "")
                        color: tile.d.statusFailed ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                    }
                    RowLayout {
                        spacing: 0
                        Controls.Button {
                            visible: !!tile.d.notCertified
                            flat: true
                            icon.name: "dialog-warning"
                            icon.color: Kirigami.Theme.negativeTextColor
                            text: "Uncertified"
                            onClicked: uncertMenu.popup(this, 0, height)
                            SheetMenu {
                                id: uncertMenu
                                Controls.MenuItem { enabled: false; text: "This device has not been certified by Roon Labs and may not function properly." }
                            }
                        }
                        Controls.Button {
                            visible: tile.on && !!tile.d.hasDeviceInfo
                            flat: true
                            text: "Device info"
                            onClicked: info.openFor(tile.d)
                        }
                    }
                }
                Controls.Button {
                    visible: !tile.on
                    text: tile.d.status === "Enabling..." || tile.d.status === "Enabling…" ? "Enabling..." : "Enable"
                    highlighted: true
                    enabled: tile.d.status !== "Enabling..." && tile.d.status !== "Enabling…"
                    onClicked: root.enable(tile.d)
                }
                Controls.ToolButton {
                    id: menuBtn
                    visible: tile.on
                    icon.name: "configure"
                    text: "Device settings"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: devMenu.popup(menuBtn, 0, menuBtn.height)
                    SheetMenu {
                        id: devMenu
                        Controls.MenuItem {
                            visible: !!tile.d.supportsDeviceSetup
                            height: visible ? implicitHeight : 0
                            icon.name: "configure"
                            text: "Device setup"
                            onTriggered: setupDialog.openForDevice(tile.d.oid)
                        }
                        Controls.MenuItem {
                            visible: !!tile.d.canRetry
                            height: visible ? implicitHeight : 0
                            icon.name: "view-refresh"
                            text: "Retry"
                            onTriggered: Roon.muse("retryAudioDevice", { oid: tile.d.oid })
                        }
                        Controls.MenuItem {
                            visible: !!tile.d.canRemove
                            height: visible ? implicitHeight : 0
                            icon.name: "list-remove"
                            text: "Remove"
                            onTriggered: Roon.muse("removeAudioDevice", { oid: tile.d.oid })
                        }
                        Controls.MenuItem {
                            visible: !!tile.d.supportsForceExit
                            height: visible ? implicitHeight : 0
                            icon.name: "process-stop"
                            text: "Force Exit"
                            onTriggered: Roon.muse("forceExitAudioDevice", { oid: tile.d.oid })
                        }
                        Controls.MenuItem {
                            visible: tile.d.deviceType !== "HQPlayerAudioDevice"
                            height: visible ? implicitHeight : 0
                            icon.name: "media-playback-stop"
                            text: "Disable"
                            onTriggered: Roon.disableAudioDevice(tile.d.oid, tile.d.deviceType)
                        }
                    }
                }
            }
        }
    }
    component Small: Controls.Label {
        Layout.fillWidth: true
        visible: text !== ""
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
        wrapMode: Text.Wrap
    }

    // ---------------------------------------------------------------- dialogs
    DeviceSetupDialog { id: setupDialog; parent: Controls.Overlay.overlay }
    AudioDeviceInfoDialog { id: info; parent: Controls.Overlay.overlay }
    // The enable flow of a device Roon could only guess: pick the product, then enable (enableAudioDeviceAs).
    DevicePickerDialog {
        id: picker
        parent: Controls.Overlay.overlay
        onPicked: product => Roon.muse("enableAudioDeviceAs", { oid: picker.deviceOid, product: product })
    }
    // dialog_airplay_password
    SheetDialog {
        id: airplay
        property var device: ({})
        parent: Controls.Overlay.overlay
        title: "AirPlay"
        preferredWidth: Kirigami.Units.gridUnit * 20
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        onAboutToShow: code.text = ""
        function ok() { Roon.muse("enableAudioDevice", { oid: device.oid, password: code.text }); close(); }
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: airplay.close() },
            Kirigami.Action { text: "Ok"; icon.name: "dialog-ok"; enabled: code.text !== ""; onTriggered: airplay.ok() }
        ]
        ColumnLayout {
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 18
                wrapMode: Text.Wrap
                text: airplay.device.requiresPassword ? "Please enter your AirPlay device's password" : "Enter the code shown on " + (airplay.device.name || "")
            }
            Controls.TextField { id: code; Layout.fillWidth: true; echoMode: airplay.device.requiresPassword ? TextInput.Password : TextInput.Normal; onAccepted: if (text !== "") airplay.ok() }
        }
    }
    // dialog_uncertified_roonready
    SheetDialog {
        id: uncertified
        property var device: ({})
        parent: Controls.Overlay.overlay
        title: "There's a problem with this device."
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { Layout.fillWidth: true; text: (uncertified.device.name || "") + (uncertified.device.ip ? " · " + uncertified.device.ip : ""); font.weight: Font.DemiBold }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: Kirigami.Units.gridUnit * 20; wrapMode: Text.Wrap; text: "Unfortunately, the manufacturer has not yet completed certification for this device." }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: Kirigami.Units.gridUnit * 20; wrapMode: Text.Wrap; text: "Contact your device's manufacturer to find out when they expect this device to be certified for use with Roon." }
            Controls.Button {
                flat: true
                icon.name: "internet-services"
                text: "Learn more about Roon Ready certification"
                onClicked: Qt.openUrlExternally("http://go.roonlabs.com/Roon/uncertifiedroonreadylearnmore")
            }
        }
    }
    // dialog_add_hqplayer
    SheetDialog {
        id: hqAdd
        parent: Controls.Overlay.overlay
        title: "Add HQPlayer output"
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: hqAdd.close() },
            Kirigami.Action {
                text: "Add"
                icon.name: "list-add"
                enabled: hqHost.text.trim() !== ""
                onTriggered: { Roon.muse("coreAddHqPlayer", { host: hqHost.text.trim() }); hqAdd.close(); }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 20
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: "Type the IP address of the device running HQPlayer below. If HQPlayer is running on the same device as your Roon Server, just leave \"localhost\". <a href=\"http://go.roonlabs.com/Roon/kbhqplayer\">Knowledge Base</a>"
                onLinkActivated: link => Qt.openUrlExternally(link)
            }
            Controls.Label { text: "Host name or IP address"; color: Kirigami.Theme.disabledTextColor }
            Controls.TextField { id: hqHost; Layout.fillWidth: true; text: "localhost"; placeholderText: "Enter a network address" }
            Kirigami.InlineMessage { Layout.fillWidth: true; visible: hqHost.text.trim() === ""; type: Kirigami.MessageType.Error; text: "Enter a network address" }
            Controls.Label { Layout.fillWidth: true; Layout.preferredWidth: Kirigami.Units.gridUnit * 20; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor; text: "Requires HQPlayer Desktop 4.16.2+ or HQPlayer Embedded 4.29.3+" }
        }
    }
    // dialog_added_hqplayer: loomd says "HQPlayer added!" when the Core took it.
    SheetDialog {
        id: hqAdded
        parent: Controls.Overlay.overlay
        title: "HQPlayer added!"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [ Kirigami.Action { text: "Ok"; icon.name: "dialog-ok"; onTriggered: hqAdded.close() } ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            RowLayout {
                Kirigami.Icon { source: "audio-card"; Layout.preferredWidth: Kirigami.Units.iconSizes.large; Layout.preferredHeight: Kirigami.Units.iconSizes.large }
                Controls.Label { text: (root.inSection("hqplayer").slice(-1)[0] || {}).name || "HQPlayer"; font.weight: Font.DemiBold }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 20
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: "To configure your HQPlayer zone, visit <a href=\"audio\">Audio Settings</a>."
                onLinkActivated: hqAdded.close()   // this page is Settings > Audio
            }
        }
    }
    Connections {
        target: Roon
        function onMessage(text) { if (text === "HQPlayer added!") hqAdded.open(); }
    }
}
