import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The three windows Roon puts over a running backup job, driven by the `backups` prop:
//  - win_backup_in_progress: "Snapshotting databases for backup..." while an immediate backup starts (state Preparing),
//  - dialog_delete_backup: "Locating Selected backup Files" / "Deleting selected backup files" / "Stalled due to network issues"
//    with Hide, Cancel and Retry (backupDeleteClose / backupDeleteCancel / backupDeleteRetry),
//  - win_backup_restore: "Restoring backup" with the progress text and the result sentence, "Go back" ends it (backupRestoreClear).
Item {
    id: root
    readonly property var bk: Roon.backups
    readonly property var immediate: bk.immediate || ({})
    readonly property var del: bk.deleting || ({})
    readonly property var restore: bk.restore || ({})
    // Set by the page when it started a backup of a schedule (their status object is the schedule's).
    property bool forced: false
    property bool deleteHidden: false
    readonly property bool preparing: immediate.state === "Preparing" || (forced && (bk.schedules || []).some(s => s.status && s.status.state === "Preparing"))
    readonly property bool deleteActive: !!del.state && !del.done && !deleteHidden
    readonly property bool deleteFailed: !!del.done && !!del.result && ["Completed", "Success", "None"].indexOf(del.result) < 0
    readonly property bool restoreActive: !!restore.resultText || ["Preparing", "Copying", "Restoring", "Cleaning", "Completed"].indexOf(restore.state || "") >= 0

    function sync() {
        if (preparing && !inProgress.opened) inProgress.open();
        else if (!preparing && inProgress.opened) inProgress.close();
        if (!del.state) deleteHidden = false;
        if (deleteActive && !deleteDialog.opened) deleteDialog.open();
        else if (!deleteActive && !deleteFailed && deleteDialog.opened) deleteDialog.close();
        if (deleteFailed && !failDialog.opened) failDialog.open();
        if (restoreActive && !restoreDialog.opened) restoreDialog.open();
        else if (!restoreActive && restoreDialog.opened) restoreDialog.close();
    }
    Connections { target: Roon; function onBackupsChanged() { root.sync(); } }
    Component.onCompleted: sync()
    // Screenshot hooks.
    function shotInProgress() { inProgress.open(); }
    function shotDelete() { deleteDialog.open(); }
    function shotRestore() { restoreDialog.open(); }

    SheetDialog {
        id: inProgress
        title: "Backup"
        preferredWidth: Kirigami.Units.gridUnit * 26
        padding: Kirigami.Units.largeSpacing * 2
        standardButtons: Kirigami.Dialog.NoButton
        closePolicy: Controls.Popup.NoAutoClose
        showCloseButton: false
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; running: inProgress.opened }
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 22; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; font.weight: Font.DemiBold; text: "Snapshotting databases for backup..." }
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 22; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor; text: "This can take a few minutes or an hour, depending on the size of your Roon Library." }
        }
    }

    SheetDialog {
        id: deleteDialog
        title: "Delete backup"
        preferredWidth: Kirigami.Units.gridUnit * 26
        padding: Kirigami.Units.largeSpacing * 2
        standardButtons: Kirigami.Dialog.NoButton
        closePolicy: Controls.Popup.NoAutoClose
        showCloseButton: false
        customFooterActions: [
            Kirigami.Action { text: "Hide"; icon.name: "view-hidden"; onTriggered: { Roon.muse("backupDeleteClose"); root.deleteHidden = true; deleteDialog.close(); } },
            Kirigami.Action { visible: !!root.del.state; text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: Roon.muse("backupDeleteCancel") },
            Kirigami.Action { visible: !!root.del.stalled; text: "Retry"; icon.name: "view-refresh"; onTriggered: Roon.muse("backupDeleteRetry") }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; running: deleteDialog.opened }
            Controls.Label { Layout.fillWidth: true; Layout.maximumWidth: Kirigami.Units.gridUnit * 22; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; font.weight: Font.DemiBold; text: root.del.text || "Locating Selected backup Files" }
        }
    }
    Kirigami.PromptDialog {
        id: failDialog
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Delete failed"
        subtitle: "Please check your backup location and try again."
        standardButtons: Kirigami.Dialog.Close
        onClosed: Roon.muse("backupDeleteClose")
    }

    SheetDialog {
        id: restoreDialog
        title: "Restoring backup"
        preferredWidth: Kirigami.Units.gridUnit * 26
        padding: Kirigami.Units.largeSpacing * 2
        standardButtons: Kirigami.Dialog.NoButton
        closePolicy: Controls.Popup.NoAutoClose
        showCloseButton: false
        customFooterActions: [
            Kirigami.Action { visible: !!root.restore.resultText; text: "Go back"; icon.name: "go-previous"; onTriggered: { Roon.muse("backupRestoreClear"); restoreDialog.close(); } }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; running: !root.restore.resultText; visible: running }
            Controls.Label {
                Layout.fillWidth: true
                Layout.maximumWidth: Kirigami.Units.gridUnit * 22
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font.weight: Font.DemiBold
                text: root.restore.resultText || root.restore.text || "Preparing"
                color: root.restore.resultText && root.restore.result !== "Success" && root.restore.result !== "Canceled" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
            }
        }
    }
}
