import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Server: the Roon Server card (name, hardware, the account it is signed in with,
// read-only) and Roon's Setup tab (server name, Squeezebox support, remotes, updates, the subnet
// for Linn streaming, Add HQPlayer). All of it lives on the Core; loomd follows it (serverSettings).
ColumnLayout {
    id: root

    // A field's hint line: FormTextFieldDelegate.description (Kirigami Addons 1.12+); older Addons (Debian 13, the AppImage
    // base) have no description there, so the hint goes into its statusMessage line instead.
    function fieldHint(field) {
        if ("description" in field)
            field.description = Qt.binding(() => field.hint);
        else
            field.statusMessage = Qt.binding(() => field.hint);
    }
    readonly property var ss: Roon.serverSettings || ({})
    readonly property var server: ss.server || ({})
    readonly property var account: ss.account || ({})
    readonly property var setup: ss.setup || ({})
    readonly property bool loaded: !!ss.server
    spacing: 0

    Component.onCompleted: Roon.muse("coreLoad")

    function accountText() {
        if (account.status === "LoggedIn")
            return [account.firstName, account.lastName].filter(x => !!x).join(" ") + (account.email ? " (" + account.email + ")" : "");
        return account.status === "NoAccountConfigured" ? "No account configured" : (account.status || "Unknown");
    }
    function updateName(m) { return m === "AutoCompatible" ? "Automatically install bugfix and other minor updates" : m === "AutoAlways" ? "Automatically install all updates" : "Ask before downloading any updates"; }
    // Roon's "Server name" entry: trimmed, and an empty entry puts the default (MachineNameBase) back.
    function submitName(value) {
        let n = value.trim();
        if (n === "")
            n = root.server.nameDefault || "";
        if (n !== "" && n !== root.setup.name)
            Roon.muse("coreSetMachineName", { name: n });
    }
    // Screenshot and deep-link hook: "roonos" is the Find Roon OS dialog, "hqplayer" the Add HQPlayer one.
    function openDialog(which) {
        if (which === "roonos") { Roon.muse("roonOsScan"); roonOs.open(); }
        else if (which === "hqplayer") { hqDialog.value1 = ""; hqDialog.open(); }
    }

    FormCard.FormHeader { title: root.server.coreName ? root.server.coreName + " Server" : "Server" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: root.server.name || root.server.coreName || "Roon Server"
            description: [root.server.hardwareVendor, root.server.hardwareModel, root.server.platform,
                          root.server.roonOsVersion || root.server.firmwareVersion].filter(x => !!x).join(" · ")
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextFieldDelegate {
            id: nameField
            label: "Roon Server name"
            text: root.setup.name !== undefined ? root.setup.name : (root.server.name || "")
            readonly property string hint: root.server.nameDefault ? "Default: " + root.server.nameDefault : ""
            Component.onCompleted: root.fieldHint(nameField)
            onAccepted: root.submitName(text)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: "Signed in as"
            description: root.accountText()
        }
        FormCard.FormButtonDelegate {
            visible: root.account.status === "LoggedIn"
            text: "Log out"
            icon.name: "system-log-out"
            onClicked: logOut.open()
        }
        Kirigami.PromptDialog {
            id: logOut
            parent: Controls.Overlay.overlay
            preferredWidth: Kirigami.Units.gridUnit * 26
            maximumWidth: Kirigami.Units.gridUnit * 26
            title: "Log out of Roon?"
            subtitle: "This signs your Roon Server out of its account, for every app that uses it. Nothing plays until someone logs in again."
            standardButtons: Kirigami.Dialog.NoButton
            customFooterActions: [
                Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: logOut.close() },
                Kirigami.Action { text: "Log out"; icon.name: "system-log-out"; onTriggered: { Roon.muse("accountSignOut", {}); logOut.close(); } }
            ]
        }
        FormCard.FormTextDelegate {
            visible: !!root.account.country
            text: "Account"
            description: (root.account.machineStatus ? root.account.machineStatus + " · " : "") + (root.account.country || "")
        }
    }

    FormCard.FormHeader { title: "Setup"; visible: root.loaded }
    FormCard.FormCard {
        visible: root.loaded
        FormCard.FormSwitchDelegate {
            visible: !!(root.setup.squeezebox && root.setup.squeezebox.supported)
            text: "Enable Squeezebox support"
            description: root.setup.squeezebox && root.setup.squeezebox.activity ? "Activity: " + root.setup.squeezebox.activity : ""
            checked: !!(root.setup.squeezebox && root.setup.squeezebox.enabled)
            onToggled: Roon.muse("coreSetEnableSqueezebox", { on: checked })
        }
        FormCard.FormDelegateSeparator { visible: !!(root.setup.squeezebox && root.setup.squeezebox.supported) }
        FormCard.FormSwitchDelegate {
            visible: !!(root.setup.remotes && root.setup.remotes.supported)
            text: "Accept connections from remotes"
            description: "Turning this off can cut a remote like Loom off from your server."
            checked: !!(root.setup.remotes && root.setup.remotes.enabled)
            onToggled: {
                if (checked)
                    Roon.muse("coreSetEnableServer", { on: true });
                else {
                    checked = true;
                    offConfirm.open();
                }
            }
        }
        FormCard.FormDelegateSeparator { visible: !!(root.setup.remotes && root.setup.remotes.supported) }
        FormCard.FormComboBoxDelegate {
            visible: !!(root.setup.update && root.setup.update.supported)
            text: "Software updates"
            readonly property var modes: ["AutoCompatible", "AutoAlways", "AskAlways"]
            model: modes.map(m => root.updateName(m))
            currentIndex: Math.max(0, modes.indexOf(root.setup.update ? root.setup.update.mode : ""))
            onActivated: index => Roon.muse("coreSetUpdateMode", { mode: modes[index] })
        }
        FormCard.FormDelegateSeparator { visible: !!(root.setup.update && root.setup.update.supported) }
        FormCard.FormTextFieldDelegate {
            id: subnetField
            visible: !!(root.setup.songcast && root.setup.songcast.supported)
            label: "Subnet for Linn streaming"
            text: root.setup.songcast ? (root.setup.songcast.subnet || "") : ""
            readonly property string hint: root.setup.songcast && (root.setup.songcast.subnets || []).length > 0 ? "Available: " + root.setup.songcast.subnets.join(", ") : ""
            Component.onCompleted: root.fieldHint(subnetField)
            onAccepted: Roon.muse("coreSetSongcastSubnet", { subnet: text.trim() })
        }
        FormCard.FormDelegateSeparator { visible: !!(root.setup.songcast && root.setup.songcast.supported) }
        FormCard.FormButtonDelegate {
            text: "Find Roon OS"
            description: "Look for Nucleus and Roon OS servers on your network."
            icon.name: "edit-find"
            onClicked: { Roon.muse("roonOsScan"); roonOs.open(); }
        }
    }

    FormCard.FormHeader { title: "HQPlayer"; visible: root.loaded && !!(root.setup.hqplayer && root.setup.hqplayer.supported) }
    FormCard.FormCard {
        visible: root.loaded && !!(root.setup.hqplayer && root.setup.hqplayer.supported)
        FormCard.FormSectionText { text: "HQPlayer is an upsampling multichannel audio player for Windows, Linux, and macOS" }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Add HQPlayer"
            description: "Type the IP address of the device running HQPlayer."
            icon.name: "audio-card-symbolic"
            onClicked: { hqDialog.value1 = ""; hqDialog.open(); }
        }
    }
    SettingsRoonOsDialog { id: roonOs }

    SettingsFieldsDialog {
        id: hqDialog
        title: "Add HQPlayer"
        message: "Type the IP address of the device running HQPlayer below."
        label1: "IP address"
        acceptText: "Add"
        onSubmitted: first => Roon.muse("coreAddHqPlayer", { host: first })
    }
    Kirigami.PromptDialog {
        id: offConfirm
        title: "Stop accepting remotes?"
        subtitle: "Remotes that connect over the network, like Loom, may lose their connection to your server and not be able to reconnect from here."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: offConfirm.close() },
            Kirigami.Action { text: "Turn off"; icon.name: "dialog-ok"; onTriggered: { Roon.muse("coreSetEnableServer", { on: false }); offConfirm.close(); } }
        ]
    }
}
