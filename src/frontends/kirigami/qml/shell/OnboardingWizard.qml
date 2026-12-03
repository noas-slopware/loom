import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's onboarding wizards (login.broo:2068-2349, 3582-3948) as one dialog with two steps:
//   folders  win_wizard_folders: "Add your music" ("Where do you keep your music?" on phones), the storage locations
//            with "Watch for music" (storageEnable / storageDisable), remove for added ones (storageRemove), "Add folder"
//            (the add-folder dialog of Settings > Folders), "You can add a storage location at any time."
//   audio    win_wizard_audio_devices: "Set up your Audio devices", the devices per section ("This <device>",
//            "Connected to Roon Server", each other Roon Bridge, "Other network devices") with their enable switch,
//            "Show N more" / "Hide N", the Squeezebox switch, "Don't worry, you can add audio devices at any time.",
//            "Go back".
SheetDialog {
    id: wiz
    property var window: null
    property string step: "folders"
    readonly property string device: window && window.compact ? "Phone" : "PC"
    readonly property var locations: Roon.storage.locations || []
    readonly property var groups: Roon.audioDevices || []
    readonly property var setup: Roon.serverSettings.setup || ({})
    property var expanded: ({})
    function openAt(s) { step = s || "folders"; open(); }

    title: step === "folders" ? (window && window.compact ? "Where do you keep your music?" : "Add your music") : "Set up your Audio devices"
    preferredWidth: Kirigami.Units.gridUnit * 30
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: step === "folders" ? [continueAction] : [backAction, doneAction]
    readonly property Kirigami.Action continueAction: Kirigami.Action { text: "Continue"; icon.name: "go-next"; onTriggered: wiz.step = "audio" }
    readonly property Kirigami.Action backAction: Kirigami.Action { text: "Go back"; icon.name: "go-previous"; onTriggered: wiz.step = "folders" }
    readonly property Kirigami.Action doneAction: Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: wiz.close() }

    // Roon's names for the two built-in locations.
    function locName(l) {
        if (l.type === "DefaultMusicFolder") return "Music folder";
        if (l.type === "ITunes" || l.type === "iTunes") return "iTunes music library";
        return l.name || l.path || "";
    }
    function sectionTitle(g) {
        if (g.isThisMachine) return "This " + device;
        if (g.isCore) return "Connected to Roon Server";
        if (!g.ip && !g.version) return "Other network devices";
        return g.host || "";
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // ---- folders
        ColumnLayout {
            visible: wiz.step === "folders"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "If you keep your music on a USB drive or NAS, click \"Add folder\" below to import your collection."
            }
            Repeater {
                model: wiz.locations
                delegate: RowLayout {
                    id: lr
                    required property var modelData
                    readonly property bool builtIn: modelData.type === "DefaultMusicFolder" || modelData.type === "ITunes" || modelData.type === "iTunes"
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        source: lr.modelData.type === "CIFSShare" ? "folder-network" : "folder-music"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: wiz.locName(lr.modelData); font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; visible: !!lr.modelData.path; text: lr.modelData.path || ""; elide: Text.ElideMiddle; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    }
                    Controls.CheckBox {
                        visible: lr.builtIn && lr.modelData.canEnableDisable !== false
                        text: "Watch for music"
                        checked: !!lr.modelData.isEnabled
                        onToggled: Roon.muse(checked ? "storageEnable" : "storageDisable", { oid: lr.modelData.oid })
                    }
                    Controls.ToolButton {
                        visible: !lr.builtIn && !!lr.modelData.canRemove
                        icon.name: "list-remove"
                        text: "Remove"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("storageRemove", { oid: lr.modelData.oid })
                    }
                }
            }
            RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.Button {
                    text: "Add folder"
                    icon.name: "folder-new"
                    onClicked: { wiz.close(); wiz.window.openAddFolder(); }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: "Your files won't be moved or modified in any way"
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "You can add a storage location at any time."
                color: Kirigami.Theme.disabledTextColor
            }
        }

        // ---- audio devices
        ColumnLayout {
            visible: wiz.step === "audio"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: "Connect any supported Audio device to your local network or your Roon Server and they’ll automatically appear below."
            }
            Repeater {
                model: wiz.groups
                delegate: ColumnLayout {
                    id: grp
                    required property var modelData
                    required property int index
                    readonly property var devs: modelData.devices || []
                    readonly property bool open: !!wiz.expanded[index]
                    readonly property int cap: 3
                    Layout.fillWidth: true
                    spacing: 0
                    Kirigami.ListSectionHeader { Layout.fillWidth: true; leftPadding: 0; rightPadding: 0; text: wiz.sectionTitle(grp.modelData) }
                    Controls.Label {
                        visible: !!grp.modelData.isCore
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: "These devices are connected to your Roon Server directly."
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Repeater {
                        model: grp.open ? grp.devs : grp.devs.slice(0, grp.cap)
                        delegate: Controls.SwitchDelegate {
                            required property var modelData
                            Layout.fillWidth: true
                            leftPadding: 0
                            rightPadding: 0
                            text: modelData.zoneName || modelData.name || ""
                            checked: !!modelData.enabled
                            onToggled: checked ? Roon.enableAudioDevice(modelData.oid, modelData.deviceType)
                                               : Roon.disableAudioDevice(modelData.oid, modelData.deviceType)
                        }
                    }
                    Kirigami.LinkButton {
                        visible: grp.devs.length > grp.cap
                        Layout.bottomMargin: Kirigami.Units.smallSpacing
                        text: grp.open ? "Hide " + (grp.devs.length - grp.cap) : "Show " + (grp.devs.length - grp.cap) + " more"
                        onClicked: { const e = Object.assign({}, wiz.expanded); e[grp.index] = !grp.open; wiz.expanded = e; }
                    }
                }
            }
            Kirigami.ListSectionHeader {
                visible: !!(wiz.setup.squeezebox && wiz.setup.squeezebox.supported)
                Layout.fillWidth: true
                leftPadding: 0
                rightPadding: 0
                text: "Squeezebox"
            }
            Controls.SwitchDelegate {
                visible: !!(wiz.setup.squeezebox && wiz.setup.squeezebox.supported)
                Layout.fillWidth: true
                leftPadding: 0
                rightPadding: 0
                text: "Searching for Squeezebox devices"
                checked: !!(wiz.setup.squeezebox && wiz.setup.squeezebox.enabled)
                onToggled: Roon.muse("coreSetEnableSqueezebox", { on: checked })
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.largeSpacing
                wrapMode: Text.Wrap
                text: "Don't worry, you can add audio devices at any time."
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
