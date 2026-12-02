import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Loom

// Roon's dialog_export (sync.broo): three cards. "Folder" (local media; "Save to..." opens dialog_export_to_folder:
// the count, "Streaming content will not be exported", "Choose folder", "Clean up duplicates", Export -> exportRun,
// then dialog_exports with the run's state), "Soundiiz" and "Excel" ("Save to desktop" -> spreadsheetExport). What
// the folder export takes comes from exportInfo (queueExport / itemExport); loomd copies and re-tags the files.
DDialog {
    id: root
    property string scope: "all"
    property string kind: "track"
    property string oid: ""
    property var oids: []
    readonly property var info: Roon.exportInfo || ({})
    readonly property var support: Roon.shareSupport || ({})
    readonly property var sheet: Roon.spreadsheetExport || ({})
    readonly property var run: Roon.exportRun || ({})
    signal toast(string text)
    dialogWidth: 640
    heading: "Export"
    bodySpacing: Ui.spacingM
    onClosed: if (!toFolder.visible && !exports.visible) Roon.clearExportInfo()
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
        height: cardCol.implicitHeight + Ui.spacingL * 2
        first: true; last: true
        interactive: false
        Column {
            id: cardCol
            anchors.left: parent.left; anchors.right: cardBtn.left; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            StyledText { width: parent.width; text: card.title; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width; text: card.text; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            LinkText { visible: card.linkText !== ""; text: card.linkText; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink(card.link) }
        }
        DButton { id: cardBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: card.action; buttonHeight: Ui.buttonHeightXS; onClicked: card.act() }
    }

    StyledText { visible: root.itemTitle !== ""; width: parent.width; text: root.itemTitle; font.weight: Ui.fontWeightMedium; font.pixelSize: Ui.fontSizeLarge }
    Card {
        // Local media only: the folder export copies files.
        visible: root.info.loading || (root.info.count || 0) > 0
        title: "Folder"
        text: root.kind === "playlist" ? "Exports local media and generates an M3U file" : "Exports local media"
        action: "Save to..."
        onAct: { toFolder.dest = ""; toFolder.cleanUp = false; root.close(); toFolder.open(); }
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
    StyledText {
        visible: !!root.sheet.format && (root.sheet.loading || !!root.sheet.path || !!root.sheet.failed)
        width: parent.width
        wrapMode: Text.WrapAnywhere; elide: Text.ElideNone
        color: root.sheet.failed ? Theme.error : Theme.onSurfaceVariant
        text: root.sheet.loading ? "Saving" : root.sheet.failed ? (root.sheet.status || "Export failed to complete.") : root.sheet.path || ""
    }
    buttons: [ DButton { variant: "text"; text: "Done"; onClicked: root.close() } ]

    // --- dialog_export_to_folder -----------------------------------------------------------------
    DDialog {
        id: toFolder
        property string dest: ""
        property bool cleanUp: false
        readonly property int n: root.info.count || 0
        heading: "Export to folder"
        onClosed: if (!exports.visible) Roon.clearExportInfo()
        StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
            text: root.info.loading ? "Loading" : toFolder.n + " " + (toFolder.n === 1 ? root.word(root.kind).replace(/s$/, "") : root.word(root.kind)) + " will be exported" }
        StyledText { width: parent.width; text: "Streaming content will not be exported"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        Row {
            width: parent.width
            spacing: Ui.spacingS
            StyledText { width: parent.width - chooseBtn.width - Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; text: toFolder.dest || ""; elide: Text.ElideMiddle }
            DButton { id: chooseBtn; variant: "tonal"; iconName: "folder_open"; text: "Choose folder"; buttonHeight: Ui.buttonHeightXS; onClicked: folderPick.open() }
        }
        DCheck { width: parent.width; text: "Clean up duplicates"; checked: toFolder.cleanUp; onToggled: on => toFolder.cleanUp = on }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: toFolder.close() },
            DButton { variant: "filled"; text: "Export"; enabled: toFolder.dest !== "" && toFolder.n > 0
                onClicked: { Roon.muse("exportRun", { dest: toFolder.dest, cleanUp: toFolder.cleanUp }); toFolder.close(); exports.open(); } }
        ]
        FolderDialog {
            id: folderPick
            title: "Select destination folder for export"
            onAccepted: { let p = selectedFolder.toString(); if (p.startsWith("file://")) p = decodeURIComponent(p.substring(7)); toFolder.dest = p; }
        }
    }
    // --- dialog_exports: the running export ---------------------------------------------------------
    DDialog {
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
        StyledText { visible: exports.queue ? exports.rows.length === 0 : !exports.r.status && !exports.r.running; text: "No current exports."; color: Theme.onSurfaceVariant }
        Repeater {
            model: exports.queue ? exports.rows : []
            delegate: ListRow {
                id: xr
                required property var modelData
                required property int index
                width: exports.availableWidth
                height: xrCol.implicitHeight + Ui.spacingM * 2
                interactive: false
                first: index === 0
                last: index === exports.rows.length - 1
                Column {
                    id: xrCol
                    anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: xr.modelData.location || ""; elide: Text.ElideMiddle; font.weight: Ui.fontWeightMedium }
                    StyledText { visible: !!xr.modelData.statusText; width: parent.width; text: xr.modelData.statusText || ""; color: String(xr.modelData.statusText).indexOf("Failed") === 0 ? Theme.error : Theme.onSurfaceVariant }
                    StyledText { visible: !!xr.modelData.progressText; width: parent.width; text: xr.modelData.progressText || ""; color: Theme.onSurfaceVariant }
                    StyledText { visible: !!xr.modelData.failedText; width: parent.width; text: xr.modelData.failedText || ""; color: Theme.error }
                    StyledText { visible: !!xr.modelData.started; width: parent.width; text: exports.startedText(xr.modelData.started); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
            }
        }
        ListRow {
            visible: !exports.queue && (!!exports.r.status || !!exports.r.running)
            width: parent.width
            height: exCol.implicitHeight + Ui.spacingM * 2
            interactive: false
            first: true; last: true
            Column {
                id: exCol
                anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: exports.r.dest || ""; elide: Text.ElideMiddle; font.weight: Ui.fontWeightMedium }
                StyledText { width: parent.width; text: exports.stateText; color: String(exports.r.status).indexOf("Fail") >= 0 || exports.r.status === "NotAvailable" ? Theme.error : Theme.onSurfaceVariant }
                StyledText { width: parent.width; color: Theme.onSurfaceVariant
                    text: (exports.r.completedTrackCount || 0) + " of " + ((exports.r.trackCount || 0) === 1 ? "1 track" : (exports.r.trackCount || 0) + " tracks") }
                StyledText { visible: (exports.r.failedTrackCount || 0) > 0; width: parent.width; color: Theme.error
                    text: exports.r.failedTrackCount === 1 ? "1 track failed" : exports.r.failedTrackCount + " tracks failed" }
            }
        }
        buttons: [
            DButton { variant: "text"; text: "Clean up"; visible: exports.canClean; onClicked: Roon.muse("exportCleanUp") },
            DButton { variant: "text"; text: "Pause all"; visible: exports.canPause; onClicked: Roon.muse("exportPauseAll") },
            DButton { variant: "text"; text: "Resume all"; visible: exports.canResume; onClicked: Roon.muse("exportResumeAll") },
            DButton { visible: !!exports.r.running; variant: "text"; text: "Cancel"; onClicked: Roon.muse("exportCancel") },
            DButton { variant: "filled"; text: "Done"; onClicked: exports.close() }
        ]
        onClosed: Roon.clearExportInfo()
    }
    // Screenshot hooks.
    function hook(h) { if (h === "folder") { toFolder.dest = "/home/music/Export"; toFolder.open(); } else if (h === "exports") exports.open(); }
}
