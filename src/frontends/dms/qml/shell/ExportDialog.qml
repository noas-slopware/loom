import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom
import qs.DCommon.Common

// Roon's dialog_export (sync.broo): three cards. "Folder" (local media; "Save to..." opens dialog_export_to_folder:
// the count, "Streaming content will not be exported", "Choose folder", "Clean up duplicates", Export -> exportRun,
// then dialog_exports with the run's state), "Soundiiz" and "Excel" ("Save to desktop" -> spreadsheetExport). What
// the folder export takes comes from exportInfo (queueExport / itemExport); loomd copies and re-tags the files.
LoomDialog {
    id: root
    property string scope: "all"
    property string kind: "track"
    property string oid: ""
    property var oids: []
    readonly property var info: Roon.exportInfo || ({})
    readonly property var support: Roon.shareSupport || ({})
    readonly property var csv: Roon.spreadsheetExport || ({})
    readonly property var run: Roon.exportRun || ({})
    signal toast(string text)
    dialogWidth: 640
    heading: "Export"
    bodySpacing: Style.spacingM
    onClosed: if (!toFolder.shown && !exports.shown) Roon.clearExportInfo()
    property string itemTitle: ""
    // Roon's plural words for the cards and the count.
    readonly property var words: ({ artist: "artists", composer: "composers", album: "albums", track: "tracks", work: "compositions", playlist: "playlists", queue: "tracks", history: "tracks", mix: "tracks" })
    function word(k) { return words[k] || "items"; }
    function openFor(s) {
        scope = s; kind = "queue"; oid = ""; oids = []; itemTitle = "";
        Roon.exportQueue(s);
        open();
    }
    function openForCall(k, title, call) {
        scope = k; kind = k; itemTitle = title || "";
        oid = call && call.args && call.args.oid ? String(call.args.oid) : "";
        oids = call && call.args && call.args.oids ? call.args.oids : [];
        if (call) Roon.muse(call.method, call.args || {});
        open();
    }
    function openForItem(k, o, title) {
        scope = k; kind = k; oid = String(o || ""); oids = []; itemTitle = title || "";
        Roon.muse("itemExport", { kind: k, oid: oid });
        open();
    }
    function sheetArgs(format) {
        const a = { format: format, kind: kind === "queue" ? "queue" : kind };
        if (oids.length) a.oids = oids; else if (oid !== "") a.oid = oid;
        return a;
    }

    component Card: ListRow {
        id: card
        property string title
        property string text
        property string linkText
        property string link
        property string action
        signal act
        width: parent ? parent.width : 0
        height: cardCol.implicitHeight + Style.spacingL * 2
        first: true; last: true
        interactive: false
        Column {
            id: cardCol
            anchors.left: parent.left; anchors.right: cardBtn.left; anchors.rightMargin: Style.spacingL; anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            LineText { width: parent.width; text: card.title; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; text: card.text; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LinkText { visible: card.linkText !== ""; text: card.linkText; color: Style.primary; font.pixelSize: Style.fontSizeSmall; onActivated: Ui.openWebLink(card.link) }
        }
        LoomButton { id: cardBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: card.action; buttonHeight: Style.buttonHeightXS; onClicked: card.act() }
    }

    LineText { visible: root.itemTitle !== ""; width: parent.width; text: root.itemTitle; font.weight: Style.fontWeightMedium; font.pixelSize: Style.fontSizeLarge }
    Card {
        // Local media only: the folder export copies files.
        visible: root.info.loading || (root.info.count || 0) > 0
        title: "Folder"
        text: root.kind === "playlist" ? "Exports local media and generates an M3U file" : "Exports local media"
        action: "Save to..."
        onAct: { toFolder.get().dest = ""; toFolder.get().cleanUp = false; root.close(); toFolder.get().open(); }
    }
    Card {
        visible: root.support.soundiiz !== false && root.kind !== "work"
        title: "Soundiiz"
        text: ["artist", "album", "track", "composer"].indexOf(root.kind) >= 0 ? "Generate a CSV list of " + root.word(root.kind) + " for importing to Soundiiz" : "Generate a CSV for importing to Soundiiz"
        linkText: "soundiiz.com"
        link: "https://soundiiz.com/"
        action: "Save to desktop"
        onAct: Roon.muse("spreadsheetExport", root.sheetArgs("soundiiz"))
    }
    Card {
        visible: !!root.support.excel
        title: "Excel"
        text: "Detailed information about these " + root.word(root.kind)
        action: "Save to desktop"
        onAct: Roon.muse("spreadsheetExport", root.sheetArgs("excel"))
    }
    LineText {
        visible: !!root.csv.format && (root.csv.loading || !!root.csv.path || !!root.csv.failed)
        width: parent.width
        wrapMode: Text.WrapAnywhere; elide: Text.ElideNone
        color: root.csv.failed ? Style.error : Style.onSurfaceVariant
        text: root.csv.loading ? "Saving" : root.csv.failed ? (root.csv.status || "Export failed to complete.") : root.csv.path || ""
    }
    buttons: [ LoomButton { variant: "text"; text: "Done"; onClicked: root.close() } ]

    // --- dialog_export_to_folder -----------------------------------------------------------------
    Lazy {
        id: toFolder
        LoomDialog {
            id: toFolder
            property string dest: ""
            property bool cleanUp: false
            readonly property int n: root.info.count || 0
            heading: "Export to folder"
            onClosed: if (!exports.shown) Roon.clearExportInfo()
            LineText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
                text: root.info.loading ? "Loading" : toFolder.n + " " + (toFolder.n === 1 ? root.word(root.kind).replace(/s$/, "") : root.word(root.kind)) + " will be exported" }
            LineText { width: parent.width; text: "Streaming content will not be exported"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            Row {
                width: parent.width
                spacing: Style.spacingS
                LineText { width: parent.width - chooseBtn.width - Style.spacingS; anchors.verticalCenter: parent.verticalCenter; text: toFolder.dest || ""; elide: Text.ElideMiddle }
                LoomButton { id: chooseBtn; variant: "tonal"; iconName: "folder_open"; text: "Choose folder"; buttonHeight: Style.buttonHeightXS; onClicked: folderPick.open() }
            }
            DCheck { width: parent.width; text: "Clean up duplicates"; checked: toFolder.cleanUp; onToggled: on => toFolder.cleanUp = on }
            buttons: [
                LoomButton { variant: "text"; text: "Cancel"; onClicked: toFolder.close() },
                LoomButton { variant: "filled"; text: "Export"; enabled: toFolder.dest !== "" && toFolder.n > 0
                    onClicked: { Roon.muse("exportRun", { dest: toFolder.dest, cleanUp: toFolder.cleanUp }); toFolder.close(); exports.get().open(); } }
            ]
            FolderDialog {
                id: folderPick
                title: "Select destination folder for export"
                onAccepted: { let p = selectedFolder.toString(); if (p.startsWith("file://")) p = decodeURIComponent(p.substring(7)); toFolder.dest = p; }
            }
        }
    }
    // --- dialog_exports: the running export ---------------------------------------------------------
    Lazy {
        id: exports
        LoomDialog {
            id: exports
            heading: "Exports"
            dialogWidth: 560
            readonly property var r: root.run
            // Roon's client queue (prop exports): failed groups first, then active, then completed. Without it (an older loomd)
            // the one running group `r` is the only row.
            readonly property var ex: Roon.exports
            readonly property bool queue: ex.active !== undefined
            readonly property var failedRows: queue ? ex.failed || [] : []
            readonly property var activeRows: queue ? ex.active || [] : []
            readonly property var doneRows: queue ? ex.completed || [] : []
            readonly property var rows: failedRows.concat(activeRows, doneRows)
            readonly property bool canClean: queue ? doneRows.length > 0 : !!r.status && !r.running
            readonly property bool canPause: queue ? !!ex.isActive : !!r.running
            readonly property bool canResume: queue ? failedRows.length > 0 || (activeRows.length > 0 && !ex.isActive) : !!r.status && !r.running && r.status !== "Success"
            function startedText(ms) { return ms > 0 ? Qt.formatDateTime(new Date(ms), "MMM d, hh:mm") : ""; }
            readonly property string stateText: r.status === "InProgress" ? "Exporting" : r.status === "Queued" ? "Queued" : r.status === "Paused" ? "Paused"
                : r.status === "NotAvailable" ? "Failed, destination not available" : r.status === "OutOfSpace" ? "Failed, out of space" : r.status === "Unauthorized" ? "Failed, not authorized"
                : r.status === "Failed" ? "Failed" : r.status === "Success" ? "Export completed" : (r.title || "")
            LineText { visible: exports.queue ? exports.rows.length === 0 : !exports.r.status && !exports.r.running; text: "No current exports."; color: Style.onSurfaceVariant }
            Repeater {
                model: exports.queue ? exports.rows : []
                delegate: ListRow {
                    id: xr
                    required property var modelData
                    required property int index
                    width: exports.availableWidth
                    height: xrCol.implicitHeight + Style.spacingM * 2
                    interactive: false
                    first: index === 0
                    last: index === exports.rows.length - 1
                    Column {
                        id: xrCol
                        anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: xr.modelData.location || ""; elide: Text.ElideMiddle; font.weight: Style.fontWeightMedium }
                        LineText { visible: !!xr.modelData.statusText; width: parent.width; text: xr.modelData.statusText || ""; color: String(xr.modelData.statusText).indexOf("Failed") === 0 ? Style.error : Style.onSurfaceVariant }
                        LineText { visible: !!xr.modelData.progressText; width: parent.width; text: xr.modelData.progressText || ""; color: Style.onSurfaceVariant }
                        LineText { visible: !!xr.modelData.failedText; width: parent.width; text: xr.modelData.failedText || ""; color: Style.error }
                        LineText { visible: !!xr.modelData.started; width: parent.width; text: exports.startedText(xr.modelData.started); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    }
                }
            }
            ListRow {
                visible: !exports.queue && (!!exports.r.status || !!exports.r.running)
                width: parent.width
                height: exCol.implicitHeight + Style.spacingM * 2
                interactive: false
                first: true; last: true
                Column {
                    id: exCol
                    anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    LineText { width: parent.width; text: exports.r.dest || ""; elide: Text.ElideMiddle; font.weight: Style.fontWeightMedium }
                    LineText { width: parent.width; text: exports.stateText; color: String(exports.r.status).indexOf("Fail") >= 0 || exports.r.status === "NotAvailable" ? Style.error : Style.onSurfaceVariant }
                    LineText { width: parent.width; color: Style.onSurfaceVariant
                        text: (exports.r.completedTrackCount || 0) + " of " + ((exports.r.trackCount || 0) === 1 ? "1 track" : (exports.r.trackCount || 0) + " tracks") }
                    LineText { visible: (exports.r.failedTrackCount || 0) > 0; width: parent.width; color: Style.error
                        text: exports.r.failedTrackCount === 1 ? "1 track failed" : exports.r.failedTrackCount + " tracks failed" }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Clean up"; visible: exports.canClean; onClicked: Roon.muse("exportCleanUp") },
                LoomButton { variant: "text"; text: "Pause all"; visible: exports.canPause; onClicked: Roon.muse("exportPauseAll") },
                LoomButton { variant: "text"; text: "Resume all"; visible: exports.canResume; onClicked: Roon.muse("exportResumeAll") },
                LoomButton { visible: !!exports.r.running; variant: "text"; text: "Cancel"; onClicked: Roon.muse("exportCancel") },
                LoomButton { variant: "filled"; text: "Done"; onClicked: exports.close() }
            ]
            onClosed: Roon.clearExportInfo()
        }
    }
    // Screenshot hooks.
    function hook(h) { if (h === "folder") { toFolder.get().dest = "/home/music/Export"; toFolder.get().open(); } else if (h === "exports") exports.get().open(); }
}
