import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's onboarding wizards (login.broo:2068-2349, 3582-3948) as one M3 dialog with three steps. loomd says when they are due
// (prop `onboarding`: `guided`, the step follows it); opened by hand (Add Music > Setup wizard) the dialog steps by itself:
//   folders  win_wizard_folders: "Add your music" ("Where do you keep your music?" on phones), the storage locations
//            with "Watch for music" (storageEnable / storageDisable), remove for added ones (storageRemove), "Add folder"
//            (Settings > Storage's add dialog), "You can add a storage location at any time."
//   services win_wizard_streaming: "Add a music service" / "Connect more services", a row per streaming service with "Log in".
//   audio    win_wizard_audio_devices: "Set up your Audio devices", the devices per section ("This <device>",
//            "Connected to Roon Server", each other Roon Bridge, "Other network devices") with their enable switch,
//            "Show N more" / "Hide N", the Squeezebox switch, "Don't worry, you can add audio devices at any time.",
//            "Go back".
DDialog {
    id: root
    property string step: "folders"
    property bool guided: false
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
    closePolicy: guided ? Popup.NoAutoClose : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    readonly property var services: (Roon.serviceLogins || []).filter(s => ["tidal", "qobuz", "kkbox", "nugs"].indexOf(s.id) >= 0 && s.status !== "NotSupported")
    readonly property bool anyService: services.some(s => s.signedIn)
    signal addFolder
    signal signIn(string id)
    readonly property string device: Ui.compact ? "Phone" : "PC"
    readonly property var locations: Roon.storage.locations || []
    readonly property var groups: Roon.audioDevices || []
    readonly property var setup: Roon.serverSettings.setup || ({})
    property var expanded: ({})
    function openAt(s) { guided = false; step = s || "folders"; Roon.muse("coreLoad", {}); open(); }

    heading: step === "folders" ? (Ui.compact ? "Where do you keep your music?" : "Add your music")
           : step === "services" ? (anyService ? "Connect more services" : "Add a music service") : "Set up your Audio devices"
    dialogWidth: 560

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

    // ---- folders
    Column {
        visible: root.step === "folders"
        width: parent.width
        spacing: Ui.spacingM
        StyledText {
            width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: "If you keep your music on a USB drive or NAS, click \"Add folder\" below to import your collection."
        }
        Repeater {
            model: root.locations
            delegate: ListRow {
                id: lr
                required property var modelData
                required property int index
                readonly property bool builtIn: modelData.type === "DefaultMusicFolder" || modelData.type === "ITunes" || modelData.type === "iTunes"
                width: parent.width
                height: Math.max(56, lrCol.implicitHeight + Ui.spacingM * 2)
                first: index === 0
                last: index === root.locations.length - 1
                restColor: Theme.surfaceContainerLow
                interactive: false
                DIcon { id: lrIcon; anchors.verticalCenter: parent.verticalCenter; name: lr.modelData.type === "CIFSShare" ? "lan" : "folder"; color: Theme.primary }
                Column {
                    id: lrCol
                    anchors.left: lrIcon.right; anchors.leftMargin: Ui.spacingM
                    anchors.right: lrAction.left; anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: root.locName(lr.modelData); font.weight: Ui.fontWeightMedium }
                    StyledText { width: parent.width; visible: !!lr.modelData.path; text: lr.modelData.path || ""; elide: Text.ElideMiddle; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
                Item {
                    id: lrAction
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    width: lrCheck.visible ? lrCheck.width : lrRemove.visible ? lrRemove.width : 0
                    height: 40
                    DCheck {
                        id: lrCheck
                        // the label's own width (a fixed 190 left the folder name a few pixels on a phone); measured apart,
                        // since the checkbox sizes its label from its own width
                        width: 40 + Ui.spacingS + Math.ceil(watchTm.advanceWidth) + 2
                        TextMetrics { id: watchTm; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium; text: lrCheck.text }
                        visible: lr.builtIn && lr.modelData.canEnableDisable !== false
                        text: "Watch for music"
                        checked: !!lr.modelData.isEnabled
                        onToggled: on => Roon.muse(on ? "storageEnable" : "storageDisable", { oid: lr.modelData.oid })
                    }
                    DIconButton {
                        id: lrRemove
                        visible: !lr.builtIn && !!lr.modelData.canRemove
                        icon: "close"; tooltip: "Remove"
                        onClicked: Roon.muse("storageRemove", { oid: lr.modelData.oid })
                    }
                }
            }
        }
        Row {
            spacing: Ui.spacingL
            DButton { id: addBtn; variant: "tonal"; iconName: "create_new_folder"; text: "Add folder"; onClicked: root.addFolder() }
            StyledText {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(120, root.width - addBtn.width - Ui.spacingXL * 2 - Ui.spacingL)
                wrapMode: Text.WordWrap; elide: Text.ElideNone
                text: "Your files won't be moved or modified in any way"
                color: Theme.onSurfaceVariant
            }
        }
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "You can add a storage location at any time."; color: Theme.onSurfaceVariant }
    }

    // ---- streaming services
    Column {
        visible: root.step === "services"
        width: parent.width
        spacing: Ui.spacingM
        StyledText {
            width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: "Expand your library with millions of lossless albums from the artists you love. Discover new favorites, and add them to your library with a single click."
        }
        Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: root.step === "services" ? root.services : []
                delegate: SettingRow {
                    id: svc
                    required property var modelData
                    required property int index
                    first: index === 0
                    last: index === root.services.length - 1
                    restColor: Theme.surfaceContainerLow
                    title: modelData.name || ""
                    detail: modelData.signedIn ? modelData.username || "" : modelData.status === "NoAccountConfigured" ? "" : modelData.statusText || ""
                    trailing: [
                        DIcon { visible: !!svc.modelData.signedIn; anchors.verticalCenter: parent.verticalCenter; name: "check_circle"; color: Theme.primary },
                        DButton { visible: !!svc.modelData.canSignIn; anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "Log in"; onClicked: root.signIn(svc.modelData.id) }
                    ]
                }
            }
        }
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "You can always add a music service later."; color: Theme.onSurfaceVariant }
    }

    // ---- audio devices
    Column {
        visible: root.step === "audio"
        width: parent.width
        spacing: Ui.spacingS
        StyledText {
            width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: "Connect any supported Audio device to your local network or your Roon Server and they’ll automatically appear below."
        }
        Repeater {
            model: root.groups
            delegate: Column {
                id: grp
                required property var modelData
                required property int index
                readonly property var devs: modelData.devices || []
                readonly property bool open: !!root.expanded[index]
                readonly property int cap: 3
                width: parent.width
                spacing: 2
                StyledText { width: parent.width; topPadding: Ui.spacingM; text: root.sectionTitle(grp.modelData); font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                StyledText {
                    visible: !!grp.modelData.isCore
                    width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
                    text: "These devices are connected to your Roon Server directly."
                    color: Theme.onSurfaceVariant
                }
                Repeater {
                    model: grp.open ? grp.devs : grp.devs.slice(0, grp.cap)
                    delegate: ListRow {
                        id: dr
                        required property var modelData
                        required property int index
                        width: grp.width
                        height: 56
                        first: index === 0
                        last: index === (grp.open ? grp.devs.length : Math.min(grp.cap, grp.devs.length)) - 1
                        restColor: Theme.surfaceContainerLow
                        interactive: false
                        StyledText {
                            anchors.left: parent.left; anchors.right: sw.left; anchors.rightMargin: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            text: dr.modelData.zoneName || dr.modelData.name || ""
                        }
                        DToggle {
                            id: sw
                            anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            checked: !!dr.modelData.enabled
                            onToggled: on => on ? Roon.muse("enableAudioDevice", { oid: dr.modelData.oid }) : Roon.disableAudioDevice(dr.modelData.oid, dr.modelData.deviceType)
                        }
                    }
                }
                LinkText {
                    visible: grp.devs.length > grp.cap
                    text: grp.open ? "Hide " + (grp.devs.length - grp.cap) : "Show " + (grp.devs.length - grp.cap) + " more"
                    onActivated: { const e = Object.assign({}, root.expanded); e[grp.index] = !grp.open; root.expanded = e; }
                }
            }
        }
        StyledText {
            visible: !!(root.setup.squeezebox && root.setup.squeezebox.supported)
            width: parent.width; topPadding: Ui.spacingM; text: "Squeezebox"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium
        }
        ListRow {
            visible: !!(root.setup.squeezebox && root.setup.squeezebox.supported)
            width: parent.width; height: 56; first: true; last: true; restColor: Theme.surfaceContainerLow; interactive: false
            StyledText { anchors.left: parent.left; anchors.right: sqSwitch.left; anchors.verticalCenter: parent.verticalCenter; text: "Searching for Squeezebox devices" }
            DToggle {
                id: sqSwitch
                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                checked: !!(root.setup.squeezebox && root.setup.squeezebox.enabled)
                onToggled: on => Roon.muse("coreSetEnableSqueezebox", { on: on })
            }
        }
        StyledText {
            width: parent.width; topPadding: Ui.spacingM; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: "Don't worry, you can add audio devices at any time."
            color: Theme.onSurfaceVariant
        }
    }

    buttons: [
        DButton { visible: root.guided; variant: "text"; text: "Skip setup"; onClicked: Roon.muse("onboardingSkip", {}) },
        DButton { visible: root.step !== "folders"; variant: "text"; text: "Go back"; onClicked: root.go("back") },
        DButton { variant: "filled"; text: root.step === "audio" ? "Finish" : root.step === "services" && !root.anyService ? "Skip For Now" : "Continue"; onClicked: root.go("next") }
    ]
}
