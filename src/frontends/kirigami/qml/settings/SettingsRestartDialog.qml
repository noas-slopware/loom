import QtQuick
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "<what> changed" / "You must restart <Roon> for ..." prompt: Restart now, Restart later.
// `restartNow` and `restartLater` fire after the choice; Restart now then relaunches Loom.
Kirigami.PromptDialog {
    id: root
    signal restartNow
    signal restartLater
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Restart later"; icon.name: "dialog-cancel"; onTriggered: { root.close(); root.restartLater(); } },
        Kirigami.Action { text: "Restart now"; icon.name: "system-reboot"; onTriggered: { root.close(); root.restartNow(); ClientOptions.restart(); } }
    ]
}
