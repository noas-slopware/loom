import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's dialog_exports: the export queue. Roon.exportRun is one group ({running, status, title, dest, trackCount,
// completedTrackCount, failedTrackCount, current, items:[{outputPath, status}]}), so the list has one row at most.
// "Clean up" is exportCleanUp (only a finished group goes), "Pause all" exportPauseAll, "Resume all" exportResumeAll
// (the last paused or failed group runs again; the destination's journal skips what is already copied).
SheetDialog {
    id: dlg
    readonly property var er: Roon.exportRun || ({})
    readonly property bool has: !!er.status
    property bool cleanUp: false
    readonly property bool paused: er.status === "Paused"

    function stateText(r) {
        if (r.running)
            return "Exporting";
        switch (String(r.status || "")) {
        case "Success": return "Export completed";
        case "Pending": return "Queued";
        case "Paused": return "Queued";
        case "NotAvailable": return "Failed, destination not available";
        case "Unauthorized": return "Failed, not authorized";
        case "OutOfSpace": return "Failed, out of space";
        default: return "Failed";
        }
    }
    function progressText(r) {
        const total = Number(r.trackCount) || 0;
        return (Number(r.completedTrackCount) || 0) + " of " + (total === 1 ? "1 track" : total + " tracks");
    }
    function failedText(r) {
        const n = Number(r.failedTrackCount) || 0;
        return n === 1 ? "1 track failed" : n + " tracks failed";
    }
    function cleanUpList() {
        Roon.muse("exportCleanUp");
        Roon.clearExportInfo();
    }
    function pauseAll() { Roon.muse("exportPauseAll"); }
    function resumeAll() { Roon.muse("exportResumeAll"); }
    // Call-check hook: every link of the dialog once.
    function shotAll() { cleanUpList(); pauseAll(); resumeAll(); }

    title: "Exports"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Clean up"; icon.name: "edit-clear-all"; enabled: dlg.has && !dlg.er.running; onTriggered: dlg.cleanUpList() },
        Kirigami.Action { text: "Pause all"; icon.name: "media-playback-pause"; enabled: !!dlg.er.running; onTriggered: dlg.pauseAll() },
        Kirigami.Action { text: "Resume all"; icon.name: "media-playback-start"; enabled: dlg.has && !dlg.er.running && dlg.er.status !== "Success"; onTriggered: dlg.resumeAll() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            visible: !dlg.has
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.margins: Kirigami.Units.largeSpacing * 2
            horizontalAlignment: Text.AlignHCenter
            color: Kirigami.Theme.disabledTextColor
            text: "No current exports."
        }
        ColumnLayout {
            visible: dlg.has
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    source: dlg.er.running ? "folder-download" : (dlg.er.status === "Success" ? "emblem-ok-symbolic" : "dialog-warning")
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: dlg.er.dest || ""; elide: Text.ElideMiddle; font.bold: true }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: dlg.stateText(dlg.er)
                        color: (!dlg.er.running && dlg.er.status !== "Success" && dlg.er.status !== "Pending" && dlg.er.status !== "Paused") ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    }
                    Controls.Label { Layout.fillWidth: true; text: dlg.progressText(dlg.er); color: Kirigami.Theme.disabledTextColor }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: (Number(dlg.er.failedTrackCount) || 0) > 0
                        text: dlg.failedText(dlg.er)
                        color: Kirigami.Theme.negativeTextColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: !!dlg.er.running && !!dlg.er.current
                        text: dlg.er.current || ""
                        elide: Text.ElideMiddle
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
            Controls.ProgressBar {
                Layout.fillWidth: true
                visible: !!dlg.er.running
                from: 0
                to: Math.max(1, Number(dlg.er.trackCount) || 1)
                value: Number(dlg.er.completedTrackCount) || 0
            }
        }
    }
}
