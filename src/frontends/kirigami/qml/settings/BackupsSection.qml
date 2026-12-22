import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Backups, as Roon's pane: the warning "You do not have any scheduled backups configured." while there is no schedule,
// "Scheduled backups" (the dialog with the schedules, their menu, Add and the editor), "Manual backup" (a folder on the Core's file
// system, then Start behind "Confirm backup") and "Find backups" (the backup manager: Restore and Delete). The progress windows
// of a running backup, delete or restore are BackupProgressDialogs'. Prop `backups`; calls in the dialogs.
ColumnLayout {
    id: root
    readonly property var bk: Roon.backups
    readonly property var schedules: bk.schedules || []
    readonly property var immediate: bk.immediate || ({})
    property string manualEntry: ""
    property string manualPath: ""
    spacing: 0

    // Screenshot and deep-link hook: the dialogs and windows of this tab.
    function openDialog(which) {
        if (which === "backupschedules") scheduled.open();
        else if (which === "backupadd") edit.openAdd();
        else if (which === "backupedit" && schedules.length > 0) edit.openEdit(schedules[schedules.length - 1]);
        else if (which === "backupmanager" && schedules.length > 0) manager.openFor(schedules[0].location.oid);
        // Call checks: Save on a new schedule, Save on the edited one, "Yes" on Remove, then Restore / Delete of a found backup.
        else if (which === "backupaddsave") { edit.openAdd(); edit.pickedEntry = "133"; edit.save(); }
        else if (which === "backupeditsave" && schedules.length > 0) { edit.openEdit(schedules[0]); edit.kept = 12; edit.save(); }
        else if (which === "backupremoveyes" && schedules.length > 0) { edit.openEdit(schedules[0]); edit.shotRemove(); }
        else if (which === "backuprestoreyes" || which === "backupdeleteyes") { manager.openFor(schedules.length > 0 ? schedules[0].location.oid : "133"); Qt.callLater(() => manager.shotAct(which === "backupdeleteyes" ? "delete" : "restore")); }
        else if (which === "backupconfirm") scheduled.shotConfirm();
        else if (which === "backupprogress") progress.shotInProgress();
        else if (which === "backupdelete") progress.shotDelete();
        else if (which === "backuprestore") progress.shotRestore();
    }

    FormCard.FormHeader { title: "Scheduled backups" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: root.schedules.length === 0
            text: "You do not have any scheduled backups configured."
            textItem.wrapMode: Text.Wrap
            textItem.color: Kirigami.Theme.neutralTextColor
            icon.name: "dialog-warning"
        }
        FormCard.FormButtonDelegate {
            text: "Scheduled backups"
            description: root.schedules.length === 0 ? "" : Ui.plural(root.schedules.length, "backup schedule")
            icon.name: "chronometer"
            onClicked: scheduled.open()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Find backups"
            description: "Look for backups in a folder, to restore or delete them."
            icon.name: "folder-sync"
            onClicked: findPicker.open()
        }
    }

    FormCard.FormHeader { title: "Manual backup" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: "Manual backup"
            description: "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts."
            descriptionItem.wrapMode: Text.Wrap
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Choose folder to backup to"
            description: root.manualPath !== "" ? root.manualPath : "Choose a folder on the Core's file system."
            icon.name: "folder"
            onClicked: picker.open()
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Start"
            icon.name: "media-playback-start"
            enabled: root.manualEntry !== ""
            onClicked: confirmManual.open()
        }
        FormCard.AbstractFormDelegate {
            visible: root.immediate.state !== undefined && (root.immediate.state !== "" || root.immediate.lastSuccessMs > 0 || root.immediate.lastFailedMs > 0)
            hoverEnabled: false
            background: null
            contentItem: BackupStatus { status: root.immediate }
        }
    }

    ScheduledBackupsDialog {
        id: scheduled
        onAddRequested: edit.openAdd()
        onEditRequested: s => edit.openEdit(s)
        onRestoreRequested: loc => manager.openFor(loc)
        onForced: progress.forced = true
    }
    EditBackupDialog { id: edit }
    RestoreItemsDialog { id: manager }
    BackupProgressDialogs { id: progress }

    StorageFolderPicker {
        id: picker
        dropbox: true
        onChosen: (entry, path) => { root.manualEntry = entry; root.manualPath = path; }
    }
    StorageFolderPicker {
        id: findPicker
        dropbox: true
        title: "Choose folder that contains your backup"
        onChosen: (entry, path) => manager.openFor(entry)
    }
    Kirigami.PromptDialog {
        id: confirmManual
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Confirm backup"
        subtitle: "Are you sure you want to start a backup? This process can take a while to complete, and Roon will not be accessible during the initial part of the backup procedure. Any music playing will also stop. Are you sure you want to proceed?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: confirmManual.close() },
            Kirigami.Action { text: "Yes"; icon.name: "dialog-ok"; onTriggered: { Roon.muse("backupNowManual", { entry: root.manualEntry }); confirmManual.close(); } }
        ]
    }
}
