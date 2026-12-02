import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Backup manager" (dialog_backups_restore_items): the backups found in a folder, each with machine name, machine
// id, date, description and the links "Restore" and "Delete", both behind Roon's confirmations. `backupsFind {location}` fills
// backups.items; backupRestore / backupDelete {location, machineId, backupName} start the job, whose windows are
// BackupProgressDialogs'. loomd gives no "loading" or error state for the listing: "Loading" shows until the list arrives
// (or a few seconds pass), "No backups found." after that.
SheetDialog {
    id: root
    readonly property var bk: Roon.backups
    readonly property var items: bk.items || []
    property string location: ""
    property bool loading: false
    property var pending: null
    readonly property bool mine: String(bk.itemsFor) === location

    // `location` is a schedule's folder oid or a folder picked on the Core's file system.
    function openFor(loc) {
        location = String(loc);
        loading = !(mine && items.length > 0);
        Roon.muse("backupsFind", { location: location });
        wait.restart();
        open();
    }
    // Call-check hook: "Restore" / "Delete" on the first backup, then "Yes" on Roon's confirm.
    function shotAct(which) {
        if (items.length === 0)
            return;
        pending = items[0];
        const c = which === "delete" ? deleteConfirm : restoreConfirm;
        c.open();
        c.customFooterActions[1].trigger();
    }
    function when(ms) { return ms > 0 ? Qt.formatDateTime(new Date(ms), "yyyy-MM-dd hh:mm") : ""; }
    Connections {
        target: Roon
        function onBackupsChanged() { if (root.loading && root.mine && root.items.length > 0) { root.loading = false; wait.stop(); } }
    }
    Timer { id: wait; interval: 6000; onTriggered: root.loading = false }

    title: "Backup manager"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: 0
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: 0
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 30
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.AbstractFormDelegate {
                visible: root.loading
                hoverEnabled: false
                background: null
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.BusyIndicator { running: root.loading }
                    Controls.Label { text: "Loading" }
                }
            }
            FormCard.FormTextDelegate {
                visible: !root.loading && (!root.mine || root.items.length === 0)
                text: "No backups found.\n\nPlease check the backup folder and try again."
                textItem.wrapMode: Text.Wrap
            }
            FormCard.FormTextDelegate { visible: !root.loading && root.mine && root.items.length > 0; text: "Backups found"; textItem.font.weight: Font.DemiBold }
            Repeater {
                model: root.mine ? root.items : []
                delegate: ColumnLayout {
                    id: it
                    required property var modelData
                    Layout.fillWidth: true
                    visible: !root.loading
                    spacing: 0
                    FormCard.FormDelegateSeparator {}
                    FormCard.AbstractFormDelegate {
                        hoverEnabled: false
                        background: null
                        contentItem: ColumnLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Label { Layout.fillWidth: true; text: it.modelData.machineName; font.weight: Font.DemiBold; elide: Text.ElideRight }
                            Controls.Label { Layout.fillWidth: true; text: it.modelData.machineId; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor; elide: Text.ElideRight }
                            Controls.Label { Layout.fillWidth: true; text: root.when(it.modelData.dateMs); font.features: { "tnum": 1 } }
                            Controls.Label { Layout.fillWidth: true; visible: !!it.modelData.description; text: it.modelData.description || ""; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                            RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Controls.Button {
                                    visible: !!root.bk.restoreSupported
                                    flat: true
                                    text: "Restore"
                                    icon.name: "document-revert"
                                    onClicked: { root.pending = it.modelData; restoreConfirm.open(); }
                                }
                                Controls.Button {
                                    flat: true
                                    text: "Delete"
                                    icon.name: "edit-delete"
                                    onClicked: { root.pending = it.modelData; deleteConfirm.open(); }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Kirigami.PromptDialog {
        id: restoreConfirm
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Confirm restore"
        subtitle: "Are you sure you want to restore this backup? This process can take a while to complete, and it cannot be undone. Restoring a backup will permanently overwrite any changes made since your last backup. Are you sure you want to proceed?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: restoreConfirm.close() },
            Kirigami.Action {
                text: "Yes"
                icon.name: "dialog-ok"
                onTriggered: {
                    Roon.muse("backupRestore", { location: root.location, machineId: root.pending.machineId, backupName: root.pending.backupName });
                    restoreConfirm.close();
                    root.close();
                }
            }
        ]
    }
    Kirigami.PromptDialog {
        id: deleteConfirm
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Confirm delete"
        subtitle: "Are you sure you want to delete this backup? This process can take a while to complete, and it cannot be undone. Deleting a backup will not impact any other backups you may have saved. Are you sure you want to proceed?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: deleteConfirm.close() },
            Kirigami.Action {
                text: "Yes"
                icon.name: "dialog-ok"
                onTriggered: {
                    Roon.muse("backupDelete", { location: root.location, machineId: root.pending.machineId, backupName: root.pending.backupName });
                    deleteConfirm.close();
                }
            }
        ]
    }
}
