import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's dialog_exports: the export queue. Roon.exports {active, completed, failed, isActive} lists the groups with Roon's
// row texts ({id, statusText, location, started, progressText, failedText}): failed first, then active, then completed.
// Without it (an older loomd) Roon.exportRun, the one running group ({running, status, title, dest, trackCount,
// completedTrackCount, failedTrackCount, current, items:[{outputPath, status}]}), is the only row.
// "Clean up" is exportCleanUp (the completed list goes), "Pause all" exportPauseAll, "Resume all" exportResumeAll
// (failed groups run again; the destination's journal skips what is already copied).
SheetDialog {
    id: dlg
    readonly property var er: Roon.exportRun || ({})
    readonly property var ex: Roon.exports
    readonly property bool queue: ex.active !== undefined
    readonly property var failedRows: queue ? ex.failed || [] : []
    readonly property var activeRows: queue ? ex.active || [] : []
    readonly property var doneRows: queue ? ex.completed || [] : []
    readonly property var rows: failedRows.concat(activeRows, doneRows)
    readonly property bool has: queue ? rows.length > 0 : !!er.status
    readonly property bool canClean: queue ? doneRows.length > 0 : has && !er.running
    readonly property bool canPause: queue ? !!ex.isActive : !!er.running
    readonly property bool canResume: queue ? failedRows.length > 0 || (activeRows.length > 0 && !ex.isActive) : has && !er.running && er.status !== "Success"
    function startedText(ms) { return ms > 0 ? Qt.formatDateTime(new Date(ms), "MMM d, hh:mm") : ""; }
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
        Kirigami.Action { text: "Clean up"; icon.name: "edit-clear-all"; enabled: dlg.canClean; onTriggered: dlg.cleanUpList() },
        Kirigami.Action { text: "Pause all"; icon.name: "media-playback-pause"; enabled: dlg.canPause; onTriggered: dlg.pauseAll() },
        Kirigami.Action { text: "Resume all"; icon.name: "media-playback-start"; enabled: dlg.canResume; onTriggered: dlg.resumeAll() }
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
        Repeater {
            model: dlg.queue ? dlg.rows : []
            delegate: ColumnLayout {
                id: xr
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: Kirigami.Units.gridUnit * 26
                Layout.margins: Kirigami.Units.largeSpacing
                spacing: 0
                RowLayout {
                    Layout.fillWidth: true
                    Controls.Label { Layout.fillWidth: true; text: xr.modelData.location || ""; elide: Text.ElideMiddle; font.bold: true }
                    Controls.Label { text: dlg.startedText(xr.modelData.started); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                }
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !!xr.modelData.statusText
                    text: xr.modelData.statusText || ""
                    color: String(xr.modelData.statusText).indexOf("Failed") === 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                }
                Controls.Label { Layout.fillWidth: true; visible: !!xr.modelData.progressText; text: xr.modelData.progressText || ""; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.fillWidth: true; visible: !!xr.modelData.failedText; text: xr.modelData.failedText || ""; color: Kirigami.Theme.negativeTextColor }
                Kirigami.Separator { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.smallSpacing; visible: xr.modelData !== dlg.rows[dlg.rows.length - 1] }
            }
        }
        ColumnLayout {
            visible: dlg.has && !dlg.queue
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
