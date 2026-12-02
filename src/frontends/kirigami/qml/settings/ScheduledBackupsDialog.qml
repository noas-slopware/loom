import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's "Scheduled backups" dialog (dialog_automatic_backups): what a Roon backup is, the schedules with their destination and
// status ("Backing up every <period> at <time>, maximum <N> backups."), each with the menu of menu_backup_options ("Force backup
// now" behind "Confirm backup", "Edit", "Clean/restore"), and "Add" and "Cancel". The host opens the editor and the backup manager.
SheetDialog {
    id: root
    readonly property var schedules: Roon.backups.schedules || []
    property var target: null
    signal addRequested
    signal editRequested(var schedule)
    signal restoreRequested(string location)
    signal forced(string oid)

    function hourText(sec) {
        if (sec === 0) return "Midnight";
        const h = Math.floor(sec / 3600) % 24, m = Math.floor((sec % 3600) / 60);
        return (h % 12 === 0 ? 12 : h % 12) + (m > 0 ? ":" + (m < 10 ? "0" : "") + m : "") + (h < 12 ? " AM" : " PM");
    }
    function summary(s) {
        const d = Math.max(1, Math.round(s.secondsBetweenBackups / 86400));
        return "Backing up every " + (d === 1 ? "day" : d + " days") + " at " + hourText(s.secondsAfterMidnightLocal) + ", maximum " + s.backupsKept + " backups.";
    }
    // Screenshot hook: the menu of the first row.
    function shotConfirm() { root.target = schedules[0]; confirmNow.open(); }

    title: "Scheduled backups"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: 0
    formContent: true
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Add"; icon.name: "list-add"; onTriggered: { root.close(); root.addRequested(); } }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 30
            Layout.margins: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Roon backups contain a copy of your entire Roon database. This includes your account information, settings, edits, and all your profile information, including playlists, favorites, and play history. Backup regularly to ensure your Roon library is safe. If possible, we recommend backing up to multiple locations."
        }
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 30
            maximumWidth: Kirigami.Units.gridUnit * 80
            FormCard.FormTextDelegate {
                visible: root.schedules.length === 0
                text: "You do not have any scheduled backups configured."
                textItem.wrapMode: Text.Wrap
            }
            Repeater {
                model: root.schedules
                delegate: ColumnLayout {
                    id: sched
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 0
                    FormCard.FormDelegateSeparator { visible: sched.index > 0 }
                    FormCard.AbstractFormDelegate {
                        hoverEnabled: false
                        background: null
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing
                                Controls.Label { Layout.fillWidth: true; text: sched.modelData.location ? (sched.modelData.location.path || sched.modelData.location.name) : ""; font.weight: Font.DemiBold; elide: Text.ElideMiddle }
                                Controls.Label { Layout.fillWidth: true; text: root.summary(sched.modelData); wrapMode: Text.Wrap; color: Kirigami.Theme.disabledTextColor }
                                BackupStatus { Layout.fillWidth: true; status: sched.modelData.status }
                            }
                            Controls.ToolButton {
                                id: rowMore
                                Layout.alignment: Qt.AlignTop
                                icon.name: "overflow-menu"
                                text: "Backup options"
                                display: Controls.AbstractButton.IconOnly
                                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                Controls.ToolTip.text: text
                                onClicked: { root.target = sched.modelData; rowMenu.popup(rowMore, rowMore.width - rowMenu.width, rowMore.height); }
                            }
                        }
                    }
                }
            }
        }
    }

    SheetMenu {
        id: rowMenu
        Controls.MenuItem { text: "Force backup now"; icon.name: "media-playback-start"; onTriggered: confirmNow.open() }
        Controls.MenuItem { text: "Edit"; icon.name: "document-edit"; onTriggered: { root.close(); root.editRequested(root.target); } }
        Controls.MenuItem { text: "Clean/restore"; icon.name: "document-revert"; onTriggered: { root.close(); root.restoreRequested(root.target.location.oid); } }
    }
    Kirigami.PromptDialog {
        id: confirmNow
        preferredWidth: Kirigami.Units.gridUnit * 26
        maximumWidth: Kirigami.Units.gridUnit * 26
        title: "Confirm backup"
        subtitle: "Are you sure you want to start a backup? This process can take a while to complete, and Roon will not be accessible during the initial part of the backup procedure. Any music playing will also stop. Are you sure you want to proceed?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "No"; icon.name: "dialog-cancel"; onTriggered: confirmNow.close() },
            Kirigami.Action { text: "Yes"; icon.name: "dialog-ok"; onTriggered: { Roon.muse("backupNowAutomatic", { oid: root.target.oid }); root.forced(root.target.oid); confirmNow.close(); } }
        ]
    }
}
