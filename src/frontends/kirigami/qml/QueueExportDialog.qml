import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's export dialog (dialog_export), for the item menus' and the queue's "Export...". Roon.exportInfo fills it (what
// itemExport / queueExport asked the Core for) and it offers up to three cards: Folder (loomd copies, re-tags and names the
// files: "Export to folder" and the "Exports" list follow), Soundiiz and Excel (a spreadsheet the Core builds, saved to the
// desktop by loomd: spreadsheetExport). An Item so the three dialogs can outlive one another; open() opens the first.
Item {
    id: host
    readonly property var info: Roon.exportInfo || ({})
    readonly property var tracks: info.tracks || []
    readonly property var support: Roon.shareSupport || ({})
    readonly property var sheet: Roon.spreadsheetExport || ({})
    readonly property string scope: String(info.scope || "")
    // Roon's plural for what the cards say they export.
    readonly property string noun: ({ artist: "artists", album: "albums", track: "tracks", queue: "tracks", previous: "tracks", upcoming: "tracks",
                                      all: "tracks", work: "compositions", performance: "compositions", composer: "composers" })[scope] || "items"
    readonly property bool soundizKind: ["artist", "album", "track", "queue", "previous", "upcoming", "all", "composer", "playlist", "mix"].indexOf(scope) >= 0
    property bool wasRunning: false

    function open() { exportDlg.open(); }
    function openExports() { exportsDlg.open(); }
    function showFolder() { folderDlg.open(); }

    // The call's arguments for a spreadsheet: the item the menu was opened for when its header names this export,
    // else the tracks of the export (a selection or a queue part).
    function sheetArgs() {
        const m = Roon.trackMenu || ({});
        const entries = (m.menu && m.menu.entries) || [];
        const e = entries.find(x => x.id === "export");
        const a = e && e.call && e.call.args ? e.call.args : null;
        const named = !!(m.menu && m.menu.header && info.title && m.menu.header.title === info.title);
        if (a && a.oid && named && String(a.kind) === scope && ["album", "artist", "composer", "work", "playlist", "track"].indexOf(scope) >= 0)
            return { kind: String(a.kind), oid: String(a.oid) };
        return { kind: "track", oids: tracks.map(t => String(t.oid)) };
    }
    function saveSheet(format) { Roon.muse("spreadsheetExport", Object.assign({ format: format }, sheetArgs())); }
    function sheetText(format) {
        if (sheet.format !== format)
            return "";
        if (sheet.loading)
            return "Exporting";
        if (sheet.failed)
            return "Export failed to complete";
        return sheet.path ? "Saved to " + sheet.path : "";
    }

    // Roon's passive messages when a folder export ends: "Export completed" / "Export failed to complete" with "View exports".
    readonly property var run: Roon.exportRun || ({})
    onRunChanged: {
        if (run.running) {
            wasRunning = true;
            return;
        }
        if (!wasRunning || !run.status)
            return;
        wasRunning = false;
        if (Router.window && run.status !== "Paused")
            Router.window.showPassiveNotification(run.title || "Export completed", 6000, "View exports", () => host.openExports());
    }

    SheetDialog {
        id: exportDlg
        title: "Export"
        preferredWidth: Kirigami.Units.gridUnit * 30
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "View exports"; icon.name: "view-list-details"; onTriggered: host.openExports() },
            Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: exportDlg.close() }
        ]
        // A paused export is resumed from this info, so it stays until that run is cleaned up.
        onClosed: if (host.run.status !== "Paused") Roon.clearExportInfo()

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { visible: !!host.info.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
            Controls.Label {
                Layout.fillWidth: true
                visible: !host.info.loading && (!!host.info.failed || (Number(host.info.count) || 0) === 0)
                wrapMode: Text.Wrap
                color: host.info.failed ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                text: host.info.failed ? "Export failed to complete" : "Nothing to export."
            }
            ExportCard {
                visible: !host.info.loading && !host.info.failed && host.tracks.length > 0
                heading: "Folder"
                description: host.scope === "playlist" || host.scope === "mix" ? "Exports local media and generates an M3U file" : "Exports local media"
                actionText: "Save to..."
                actionIcon: "folder-open"
                onTriggered: host.showFolder()
            }
            ExportCard {
                visible: !host.info.loading && !host.info.failed && host.tracks.length > 0 && !!host.support.soundiiz && host.soundizKind
                heading: "Soundiiz"
                description: (["artist", "album", "track", "composer"].indexOf(host.scope) >= 0
                              ? "Generate a CSV list of " + host.noun + " for importing to <a href=\"https://soundiiz.com/\">Soundiiz</a>"
                              : "Generate a CSV for importing to <a href=\"https://soundiiz.com/\">Soundiiz</a>")
                actionText: "Save to desktop"
                busy: !!host.sheet.loading && host.sheet.format === "soundiiz"
                resultText: host.sheetText("soundiiz")
                resultIsError: !!host.sheet.failed
                onTriggered: host.saveSheet("soundiiz")
                onLinkClicked: link => Qt.openUrlExternally(link)
            }
            ExportCard {
                visible: !host.info.loading && !host.info.failed && host.tracks.length > 0 && !!host.support.excel
                heading: "Excel"
                description: "Detailed information about these " + host.noun
                actionText: "Save to desktop"
                busy: !!host.sheet.loading && host.sheet.format === "excel"
                resultText: host.sheetText("excel")
                resultIsError: !!host.sheet.failed
                onTriggered: host.saveSheet("excel")
            }
        }
    }

    ExportToFolderDialog {
        id: folderDlg
        onStarted: (dest, cleanUp) => {
            exportsDlg.cleanUp = cleanUp;
            exportDlg.close();
            exportsDlg.open();
        }
    }
    ExportsDialog { id: exportsDlg }

    // Screenshot hooks (the Kirigami shell test pages call these through the item menu host).
    function shotFolder(dest) { folderDlg.setDest(dest || ""); folderDlg.open(); }
    function shotExports() { exportsDlg.open(); }
    function shotExportCalls() { exportsDlg.open(); exportsDlg.shotAll(); }
}
