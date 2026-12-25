import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's onboarding wizards (login.broo:2068-2349, 3582-3948) as one dialog with three steps. loomd says when
// they are due (prop `onboarding`: `guided`, the step follows it); opened by hand (Add Music) the dialog steps by itself:
//   folders  win_wizard_folders: "Add your music" ("Where do you keep your music?" on phones), the storage locations
//            with "Watch for music" (storageEnable / storageDisable), remove for added ones (storageRemove), "Add folder"
//            (the add-folder dialog of Settings > Folders), "You can add a storage location at any time."
//   services win_wizard_streaming: "Add a music service" / "Connect more services", a row per streaming service with "Log in".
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
    property bool guided: false
    signal signIn(string id)
    readonly property string due: { const s = (Roon.onboarding || {}).step || ""; return s === "folders" || s === "services" || s === "audio" ? s : ""; }
    onDueChanged: follow()
    Component.onCompleted: follow()
    function follow() {
        if (Roon.arcMode) return;
        if (due !== "") { guided = true; step = due; Roon.muse("coreLoad", {}); open(); }
        else if (guided) { guided = false; close(); }
    }
    function go(where) {   // "next" | "back"
        if (guided) { Roon.muse(where === "next" ? "onboardingNext" : "onboardingBack", {}); return; }
        const steps = ["folders", "services", "audio"], i = steps.indexOf(step) + (where === "next" ? 1 : -1);
        if (i >= steps.length) close(); else step = steps[Math.max(0, i)];
    }
    closePolicy: guided ? Controls.Popup.NoAutoClose : Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
    showCloseButton: !guided
    readonly property var services: (Roon.serviceLogins || []).filter(s => ["tidal", "qobuz", "kkbox", "nugs"].indexOf(s.id) >= 0 && s.status !== "NotSupported")
    readonly property bool anyService: services.some(s => s.signedIn)
    function openAt(s) { guided = false; step = s || "folders"; Roon.muse("coreLoad", {}); open(); }

    title: step === "folders" ? (window && window.compact ? "Where do you keep your music?" : "Add your music")
         : step === "services" ? (anyService ? "Connect more services" : "Add a music service") : "Set up your Audio devices"
    preferredWidth: Kirigami.Units.gridUnit * 30
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [skipAction, backAction, continueAction]
    readonly property Kirigami.Action skipAction: Kirigami.Action { visible: wiz.guided; text: "Skip setup"; onTriggered: Roon.muse("onboardingSkip", {}) }
    readonly property Kirigami.Action continueAction: Kirigami.Action {
        text: wiz.step === "audio" ? "Finish" : wiz.step === "services" && !wiz.anyService ? "Skip For Now" : "Continue"
        icon.name: wiz.step === "audio" ? "dialog-ok" : "go-next"
        onTriggered: wiz.go("next")
    }
    readonly property Kirigami.Action backAction: Kirigami.Action { visible: wiz.step !== "folders"; text: "Go back"; icon.name: "go-previous"; onTriggered: wiz.go("back") }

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
                    onClicked: { if (!wiz.guided) wiz.close(); wiz.window.openAddFolder(); }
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

        // ---- streaming services
        ColumnLayout {
            visible: wiz.step === "services"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            Controls.Label {
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 24
                wrapMode: Text.Wrap
                text: "Expand your library with millions of lossless albums from the artists you love. Discover new favorites, and add them to your library with a single click."
            }
            Repeater {
                model: wiz.step === "services" ? wiz.services : []
                delegate: RowLayout {
                    id: svc
                    required property var modelData
                    readonly property string about: modelData.signedIn ? modelData.username || "" : modelData.status === "NoAccountConfigured" ? "" : modelData.statusText || ""
                    Layout.fillWidth: true
                    Layout.minimumHeight: Kirigami.Units.gridUnit * 2
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: svc.modelData.name || ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; visible: svc.about !== ""; text: svc.about; elide: Text.ElideRight; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    }
                    Kirigami.Icon { visible: !!svc.modelData.signedIn; source: "emblem-ok-symbolic"; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium }
                    Controls.Button { visible: !!svc.modelData.canSignIn; text: "Log in"; onClicked: wiz.signIn(svc.modelData.id) }
                }
            }
            Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: "You can always add a music service later."; color: Kirigami.Theme.disabledTextColor }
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
