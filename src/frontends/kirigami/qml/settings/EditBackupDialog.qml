import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Add scheduled backup" / "Edit scheduled backup" (dialog_edit_backup): "Backup period" in days, "Time to start backups"
// (hour, AM / PM), "Number of backups to keep" (2 - 99), "Backup location" (a folder on the Core's file system) with
// Save, Cancel and, when editing, Delete (which asks "Are you sure you want to remove this backup destination?").
// Calls: backupScheduleAdd {secondsAfterMidnightLocal, secondsBetween, kept, location}, backupScheduleEdit {oid, ..., location?},
// backupScheduleRemove {oid}. loomd answers a refused save with a message.
SheetDialog {
    id: root
    // The schedule being edited (backups.schedules row) or null to add one.
    property var schedule: null
    readonly property bool editing: !!schedule
    property string pickedEntry: ""
    property string pickedPath: ""
    property int days: 1
    property int hour: 6
    property bool pm: true
    property int kept: 10
    property bool hourOk: true
    readonly property bool running: !!schedule && !!schedule.status && ["Preparing", "Copying", "Transferring", "Cancelling", "Restarting", "Cleaning", "Removing", "NetworkDelayed", "Installing"].indexOf(schedule.status.state || "") >= 0
    readonly property bool valid: hourOk && days >= 1 && kept >= 2 && kept <= 99 && (editing || pickedEntry !== "")
    readonly property int startSec: ((hour % 12) + (pm ? 12 : 0)) * 3600

    function openAdd() {
        schedule = null; pickedEntry = ""; pickedPath = ""; days = 1; hour = 6; pm = true; kept = 10; hourOk = true;
        hourField.text = "6";
        open();
    }
    function openEdit(s) {
        schedule = s; pickedEntry = ""; pickedPath = s.location ? (s.location.path || s.location.name || "") : "";
        days = Math.max(1, Math.round(s.secondsBetweenBackups / 86400));
        const h = Math.floor(s.secondsAfterMidnightLocal / 3600) % 24;
        hour = h % 12 === 0 ? 12 : h % 12; pm = h >= 12; kept = s.backupsKept; hourOk = true;
        hourField.text = String(hour);
        open();
    }
    // Call-check hook: Delete, then "Yes" on Roon's confirm.
    function shotRemove() { removeConfirm.open(); removeConfirm.customFooterActions[1].trigger(); }
    function save() {
        const args = { secondsAfterMidnightLocal: startSec, secondsBetween: days * 86400, kept: kept };
        if (editing) {
            args.oid = schedule.oid;
            if (pickedEntry !== "") args.location = pickedEntry;
            Roon.muse("backupScheduleEdit", args);
        } else {
            args.location = pickedEntry;
            Roon.muse("backupScheduleAdd", args);
        }
        close();
    }

    title: editing ? "Edit scheduled backup" : "Add scheduled backup"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    formContent: true
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [
        Kirigami.Action { visible: root.editing; text: "Delete"; icon.name: "edit-delete"; onTriggered: removeConfirm.open() },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: root.valid && !root.running; onTriggered: root.save() }
    ]

    ColumnLayout {
        spacing: 0
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 28
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormTextDelegate {
                visible: root.running
                text: "Backup in progress. Please save after backup is complete."
                textItem.color: Kirigami.Theme.neutralTextColor
                textItem.wrapMode: Text.Wrap
                icon.name: "dialog-warning"
            }
            FormCard.AbstractFormDelegate {
                hoverEnabled: false
                background: null
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Backup period" }
                    Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor
                        text: "How often to conduct the backup. If the backup fails, Roon will try again the next day. If the backup succeeds, Roon will try again after this period." }
                    RowLayout {
                        Controls.SpinBox { from: 1; to: 365; value: root.days; editable: true; onValueModified: root.days = value }
                        Controls.Label { text: root.days === 1 ? "Day" : "Days" }
                    }
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.AbstractFormDelegate {
                hoverEnabled: false
                background: null
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Time to start backups" }
                    Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor; text: "Backups will always start at this time." }
                    RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.TextField {
                            id: hourField
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                            inputMethodHints: Qt.ImhDigitsOnly
                            validator: IntValidator { bottom: 1; top: 12 }
                            onTextEdited: { const v = parseInt(text); root.hourOk = acceptableInput && !isNaN(v); if (root.hourOk) root.hour = v; }
                        }
                        Controls.ComboBox { model: ["AM", "PM"]; currentIndex: root.pm ? 1 : 0; onActivated: index => root.pm = index === 1 }
                    }
                    Controls.Label { visible: !root.hourOk; text: "Please enter a valid time."; color: Kirigami.Theme.negativeTextColor }
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.AbstractFormDelegate {
                hoverEnabled: false
                background: null
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Number of backups to keep" }
                    Controls.Label { Layout.fillWidth: true; wrapMode: Text.Wrap; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor
                        text: "These backups are incremental, so they shouldn't consume a lot of disk storage. Valid values are 2 - 99" }
                    Controls.SpinBox { from: 2; to: 99; value: root.kept; editable: true; onValueModified: root.kept = value }
                }
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormButtonDelegate {
                text: "Choose folder to backup to"
                description: root.pickedPath !== "" ? root.pickedPath : "This is where you want your database to be backed up to. We will create a folder called \"RoonBackups\" in the folder you choose, and that folder can support backing up multiple Roon Servers."
                descriptionItem.maximumLineCount: 6
                icon.name: "folder"
                onClicked: picker.open()
            }
        }
    }

    StorageFolderPicker {
        id: picker
        dropbox: true
        onChosen: (entry, path) => { root.pickedEntry = entry; root.pickedPath = path; }
    }
    Kirigami.PromptDialog {
        id: removeConfirm
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Remove backup destination"
        subtitle: "Are you sure you want to remove this backup destination?\nThis will not remove any backup files."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: removeConfirm.close() },
            Kirigami.Action { text: "Yes"; icon.name: "dialog-ok"; onTriggered: { Roon.muse("backupScheduleRemove", { oid: root.schedule.oid }); removeConfirm.close(); root.close(); } }
        ]
    }
}
