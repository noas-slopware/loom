import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Backups: the scheduled backups (when, where, how many are kept, how the last one went,
// Force backup now), Backup manager (the backups found in a schedule's folder) and a Manual backup
// to a folder of the Core's file system. Schedules and restoring are not offered.
ColumnLayout {
    id: root
    readonly property var bk: Roon.backups || ({})
    readonly property var schedules: bk.schedules || []
    readonly property var items: bk.items || []
    readonly property var immediate: bk.immediate || ({})
    property string manualEntry: ""
    property string manualPath: ""
    spacing: 0

    function when(ms) { return ms > 0 ? new Date(ms).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""; }
    function clock(sec) {
        const h = Math.floor(sec / 3600) % 24, m = Math.floor((sec % 3600) / 60);
        return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m;
    }
    function every(sec) {
        const d = Math.round(sec / 86400);
        return d <= 1 ? "every day" : "every " + d + " days";
    }
    function statusLine(st) {
        if (!st) return "";
        if (st.state && st.state !== "Idle" && st.state !== "None" && st.percent > 0 && st.percent < 100)
            return "Backing up: " + Math.round(st.percent) + "%";
        const p = [];
        if (st.lastSuccessMs > 0) p.push("Last successful backup at " + root.when(st.lastSuccessMs));
        if (st.lastFailedMs > 0) p.push("Backup failed at " + root.when(st.lastFailedMs) + (st.lastFailedError ? ": " + st.lastFailedError : ""));
        if (st.retentionStalled) p.push("Old backups could not be removed.");
        return p.join(". ");
    }

    FormCard.FormHeader { title: "Scheduled backups" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: root.schedules.length === 0
            text: "You do not have any scheduled backups configured."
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
                    Layout.fillWidth: true
                    hoverEnabled: false
                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.smallSpacing
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                text: (sched.modelData.location ? (sched.modelData.location.name || sched.modelData.location.path) : "Backup") + " at " + root.clock(sched.modelData.secondsAfterMidnightLocal) + ", " + root.every(sched.modelData.secondsBetweenBackups)
                                wrapMode: Text.Wrap
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: (sched.modelData.location ? sched.modelData.location.path : "") + " · keeps " + sched.modelData.backupsKept
                                elide: Text.ElideMiddle
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: root.statusLine(sched.modelData.status)
                                wrapMode: Text.Wrap
                                font: Ui.smallFont
                                color: sched.modelData.status && sched.modelData.status.lastFailedMs > sched.modelData.status.lastSuccessMs ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                            }
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Button {
                                text: "Force backup now"
                                onClicked: { root.forceFor = sched.modelData; confirmNow.open(); }
                            }
                            Controls.Button {
                                text: "Backup manager"
                                icon.name: "folder-open"
                                onClicked: { Roon.muse("backupsFind", { location: sched.modelData.location.oid }); manager.open(); }
                            }
                        }
                    }
                }
            }
        }
    }
    property var forceFor: null

    FormCard.FormHeader { title: "Manual backup" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: "Manual backup"
            description: "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts."
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            text: "Folder"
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
        FormCard.FormTextDelegate {
            visible: !!root.immediate.state && root.immediate.state !== "Idle" || root.statusLine(root.immediate) !== ""
            text: "Status"
            description: root.statusLine(root.immediate)
        }
    }

    StorageFolderPicker {
        id: picker
        onChosen: (entry, path) => { root.manualEntry = entry; root.manualPath = path; }
    }
    Kirigami.PromptDialog {
        id: confirmNow
        title: "Confirm backup"
        subtitle: "Are you sure you want to start a backup? Any music playing will also stop."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: confirmNow.close() },
            Kirigami.Action { text: "Start"; icon.name: "dialog-ok"; onTriggered: { if (root.forceFor) Roon.muse("backupNowAutomatic", { oid: root.forceFor.oid }); confirmNow.close(); } }
        ]
    }
    Kirigami.PromptDialog {
        id: confirmManual
        title: "Confirm backup"
        subtitle: "Are you sure you want to start a backup? Playback will stop and Roon will be unavailable for a few minutes. Any music playing will also stop."
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: confirmManual.close() },
            Kirigami.Action { text: "Start"; icon.name: "dialog-ok"; onTriggered: { Roon.muse("backupNowManual", { entry: root.manualEntry }); confirmManual.close(); } }
        ]
    }
    Kirigami.Dialog {
        id: manager
        title: "Backup manager"
        preferredWidth: Kirigami.Units.gridUnit * 28
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { visible: root.items.length > 0; text: "Backups found"; font.weight: Font.DemiBold }
            Controls.Label { visible: root.items.length === 0; text: "No backups found."; color: Kirigami.Theme.disabledTextColor }
            Repeater {
                model: root.items
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: modelData.backupName || modelData.machineName; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [root.when(modelData.dateMs), modelData.machineName, modelData.description].filter(x => !!x).join(" · ")
                        elide: Text.ElideRight
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }
}
