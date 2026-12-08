import QtQuick
import QtQuick.Controls.Basic
import QtCore
import Loom

// DuxRoon's settings: things a remote decides (which Core, which profile, how
// it looks, where lyrics come from). The Core's own settings stay in Roon.
Flickable {
    id: root
    readonly property real margin: Ui.spacingXL
    signal showShortcuts
    // Tabs (Roon's Settings tabs): General is the page as it was; the rest come from the Core.
    property string tab: "general"
    // Where an alert's action sent us (settings/<tab>): a tab, or the Storage section of General.
    property string target: ""
    // An alert's action while Settings is already open: the page is kept, so the new target arrives as a change.
    onTargetChanged: if (target !== "") targetTimer.restart()
    Component.onCompleted: { Roon.muse("coreLoad"); Roon.loadEssentialsHiddenCount(); if (target !== "") targetTimer.start(); }
    Timer {
        id: targetTimer
        interval: 350
        onTriggered: {
            if (root.target === "storage") root.openDialog("storageSection");
            else if (root.tabs.some(t => t.id === root.target)) root.setTab(root.target);
            else root.openDialog(root.target);   // a dialog of a tab ("storage-add" from the importer)
        }
    }
    // Roon's tab list and order (settings.broo:3969); Displays only when the Core has zone displays.
    readonly property var tabs: [
        { id: "general", text: "General" }, { id: "storage", text: "Storage" }, { id: "services", text: "Services" },
        { id: "setup", text: "Setup" }, { id: "arc", text: "Roon ARC" }, { id: "profiles", text: "Profiles" },
        { id: "playactions", text: "Play actions" }, { id: "library", text: "Library" }, { id: "audio", text: "Audio" },
        { id: "displays", text: "Displays" }, { id: "backups", text: "Backups" }, { id: "extensions", text: "Extensions" },
        { id: "about", text: "About" }, { id: "shortcuts", text: "Keyboard shortcuts" }
    ]
    // docs: Core settings. The server settings, backups, library counts and logins arrive as props after coreLoad.
    readonly property var server: Roon.serverSettings || ({})
    readonly property var serverInfo: server.server || ({})
    readonly property var account: server.account || ({})
    readonly property var setup: server.setup || ({})
    readonly property var arc: server.arc || ({})
    readonly property var backups: Roon.backups || ({})
    readonly property var maint: Roon.libraryMaintenance || ({})
    readonly property var counts: maint.counts || ({})
    readonly property var analysis: maint.analysis || ({})
    // The same client setting the artist page's menu flips, and how many artists the Core has Essentials hidden for.
    Settings { id: essPrefs; category: "artist"; property bool showEssentials: true }
    readonly property var extrasMap: Roon.artistExtras
    readonly property int hiddenEssentialsCount: extrasMap.essentialsHiddenCount || 0
    // Each tab is built the first time it shows and kept after: opening Settings builds only the tab it opens on,
    // not all fourteen (that blocked the window for about 270 ms).
    property var built: ["general"]
    onTabChanged: {
        // The dialogs a tab's rows call (and bind to) exist before its rows are made.
        if (tab === "library")
            libLoader.active = true;
        if (tab === "storage" || tab === "backups")
            storageLoader.active = true;
        if (built.indexOf(tab) < 0)
            built = built.concat([tab]);
    }
    // A dialog made the first time it opens, then kept.
    function lazy(loader) {
        loader.active = true;
        return loader.item;
    }
    function setTab(t) {
        tab = t;
        contentY = 0;
        if (t === "library") { Roon.muse("maintenanceLoad"); Roon.muse("importSettingsLoad"); Roon.muse("libraryMappingsLoad"); }
        if (t === "general") Roon.loadEssentialsHiddenCount();
    }
    function findBackups() {
        const sch = (backups.schedules || [])[0];
        if (sch && sch.location) Roon.muse("backupsFind", { location: sch.location.oid });
    }
    function when(ms) { return ms > 0 ? new Date(ms).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""; }
    function clock(sec) { const h = Math.floor(sec / 3600) % 24, m = Math.floor(sec % 3600 / 60); return (h < 10 ? "0" : "") + h + ":" + (m < 10 ? "0" : "") + m; }
    function every(sec) {
        if (sec % 86400 === 0) return sec === 86400 ? "every day" : "every " + (sec / 86400) + " days";
        if (sec % 3600 === 0) return sec === 3600 ? "every hour" : "every " + (sec / 3600) + " hours";
        return "every " + Math.round(sec / 60) + " minutes";
    }
    function humanize(name) {
        const t = String(name).replace(/([a-z0-9])([A-Z])/g, "$1 $2").toLowerCase();
        return t.charAt(0).toUpperCase() + t.slice(1);
    }
    function backupLine(st) {
        if (!st) return "";
        if (st.state && st.state !== "Idle" && st.state !== "None") return st.state + (st.percent ? " (" + Math.round(st.percent) + "%)" : "");
        const lines = [];
        if (st.lastSuccessMs > 0) lines.push("Last successful backup at " + when(st.lastSuccessMs));
        if (st.lastFailedMs > 0 && st.lastFailedMs >= (st.lastSuccessMs || 0)) lines.push("Backup failed at " + when(st.lastFailedMs) + (st.lastFailedError ? ": " + st.lastFailedError : ""));
        return lines.join("\n");
    }
    function openDialog(which) {
        // Screenshot hooks: tab:<id>, and the Core-settings dialogs (skipped, import, backuplist, backupconfirm, hqplayer, cleanup, remotes).
        if (which.indexOf("tab:") === 0) { setTab(which.substring(4)); return; }
        if (which === "skipped") { setTab("library"); lazy(skippedLoader).begin(); return; }
        if (which === "import") { setTab("library"); lazy(importLoader).open(); return; }
        if (which.indexOf("backup") === 0) { setTab("backups"); backupsLoader.item.hook(which); return; }
        if (which.indexOf("lib-") === 0) { setTab("library"); libDlgs.hook(which.substring(4)); return; }
        if (which === "hqplayer") { setTab("setup"); hqDlg.ask("localhost"); return; }
        if (which === "cleanup") { setTab("library"); cleanConfirm.open(); return; }
        if (which === "remotes") { setTab("setup"); remotesConfirm.open(); return; }
        // Screenshot hooks for the Storage dialogs: storage-add | -edit | -browse | -share | -remove.
        if (which === "storageSection") { setTab("storage"); return; }
        if (which === "extsettings") { setTab("extensions"); const e = (Roon.extensions || []).find(x => x.supportsSettings); if (e) extensionsLoader.item.extSettingsDialog.openFor(e.oid); return; }
        if (which === "playactions-customize") { setTab("playactions"); playActionsLoader.item.open("albums"); return; }
        if (which === "hiddenhelp") { general2Loader.item.hiddenHelpDialog.open(); return; }
        if (which === "deleteprofile") { setTab("profiles"); dialogs.open("editProfile"); return; }
        if (which.indexOf("storage-") === 0) {
            storageLoader.active = true;
            const locs = (Roon.storage && Roon.storage.locations) || [];
            const editable = locs.find(l => l.canEditOptions || l.canEditLocation);
            if (which === "storage-edit" && editable) storageDlg.editLocation(editable);
            else if (which === "storage-remove" && locs.length) { removeFolder.target = locs[locs.length - 1]; removeFolder.open(); }
            else storageDlg.addFolder();
            if (which === "storage-browse") storageDlg.openPicker();
            if (which === "storage-share") storageDlg.openShare();
            return;
        }
        dialogs.open(which);
    }
    // Roon's state line for a storage location (docs: Settings > Storage).
    // Roon's row lines (settings_storage.broo): one state line, then the counts.
    function storageDetail(l) {
        const lines = [];
        if (l.path) lines.push(l.path);
        if (l.offlineReason === "Removing") lines.push("Removing folder...");
        else if (l.isScanning) lines.push("Scanning now...");
        else if (l.type === "CIFSShare" && l.isOnline && l.isEnabled && !l.realTime) lines.push("Connected");
        else if (l.realTime && l.isOnline) lines.push("Watching for new files in real time");
        else if (l.lastScanMs > 0) lines.push("Last scanned: " + new Date(l.lastScanMs).toLocaleString(Qt.locale(), Locale.ShortFormat));
        else lines.push("Never scanned");
        if (l.isEnabled && l.offlineReason !== "Removing") {
            const n = l.musicFileCount || 0, f = l.scannedFileCount || 0;
            lines.push(n === 1 ? "1 track imported" : n + " tracks imported");
            if (l.isScanning || f > 0) lines.push(f === 1 ? "1 file scanned" : f + " files scanned");
        }
        return lines.join("\n");
    }
    // Roon's offline lines (the alert line under a row); "edit this folder" opens the editor.
    function storageAlert(l) {
        switch (l.offlineReason) {
        case "DirectoryNotReady": return "This directory is not available. Check the directory or <a href=\"edit\">edit this folder</a> if it's been moved.";
        case "DirectoryEmpty": return "This directory appears to be empty. Add some files or <a href=\"edit\">edit this folder</a> if it's been moved.";
        case "DriveNotReady": return "This drive is not available. Check the drive or <a href=\"edit\">edit this folder</a> if it's been moved.";
        case "Disabled": return "Disabled";
        default: return "";
        }
    }

    SettingsDialogs { id: dialogs; onManageServices: root.setTab("services") }
    // Library's dialogs, made with the Library tab (onTabChanged).
    Loader { id: libLoader; active: false; sourceComponent: LibraryDialogs {} }
    readonly property var libDlgs: libLoader.item
    // Which Library rows the Core supports (libraryMappingsLoad with no `what` fills only `supported`).
    readonly property var lmSupported: Roon.libraryMappings.supported || null
    // The folder dialog (Storage, and the backups' folder picker), made with either tab or by a storage-* link.
    Loader { id: storageLoader; active: false; sourceComponent: StorageDialog {} }
    readonly property var storageDlg: storageLoader.item
    // ---- Core settings dialogs (docs: Core settings) -----------------------------------------------
    ConfirmDialog {
        id: remotesConfirm
        heading: "Stop accepting remotes?"
        message: "Remotes like Loom lose their connection to this Roon Server when this is off, and you can only turn it back on from Roon on the server itself."
        confirmText: "Turn off"
        onConfirmed: Roon.muse("coreSetEnableServer", { on: false })
    }
    TextPrompt {
        id: hqDlg
        heading: "Add HQPlayer output"
        message: "Type the IP address of the device running HQPlayer below. If HQPlayer is running on the same device as your Roon Server, just leave \"localhost\"."
        label: "Host name or IP address"
        confirmText: "Add"
        emptyError: "Enter a network address"
        onAccepted: text => Roon.muse("coreAddHqPlayer", { host: text })
    }
    ConfirmDialog {
        id: cleanConfirm
        heading: "Clean up library"
        message: "Clean up stale data in your library database."
        confirmText: "Clean up library"
        onConfirmed: Roon.muse("libraryCleanUp")
    }
    // The Core folder chooser's pick goes to whichever backup step asked for it.
    Connections {
        target: storageDlg
        function onPicked(entry, path) { if (backupsLoader.item) backupsLoader.item.picked(entry, path); }
    }
    // Roon's component_skipped_files: help, intro, filter, ⋮ (Refresh list), the sortable table (Reason, Size,
    // Created, Modified, Path), a path opens popup_skipped_path_location, a row's ⋮ "Filter from same directory".
    // Made the first time it opens, then kept (lazy(): Settings opens without building it).
    Loader {
        id: skippedLoader
        active: false
        sourceComponent: DDialog {
            id: skippedDlg
            property string filter: ""
            property string sortKey: "path"
            property bool asc: true
            function begin() { filter = ""; skipFilter.text = ""; Roon.muse("skippedFilesLoad"); open(); }
            function size(b) { if (!(b > 0)) return ""; const u = ["bytes", "KB", "MB", "GB"]; let i = 0, v = b; while (v >= 1024 && i < 3) { v /= 1024; i++; } return (i ? v.toFixed(1) : v) + " " + u[i]; }
            function day(ms) { return ms > 0 ? new Date(ms).toLocaleDateString(Qt.locale(), Locale.ShortFormat) : ""; }
            function sortBy(k) { if (sortKey === k) asc = !asc; else { sortKey = k; asc = true; } }
            // A row's ⋮ "Filter from same directory".
            function filterDir(row) { const p = String(row.path || ""); const d = p.substring(0, Math.max(p.lastIndexOf("/"), p.lastIndexOf("\\"))); skipFilter.text = d; skippedDlg.filter = d; }
            readonly property var rows: {
                const f = filter.toLowerCase();
                // Roon's sorts (SkippedFiles.cs): Path by fullPath; the rest by their value, then by path.
                const all = (root.maint.skipped || []).map((r, i) => Object.assign({ idx: i }, r));
                const l = all.filter(r => f === "" || (String(r.fullPath || r.path) + " " + String(r.reason)).toLowerCase().indexOf(f) >= 0);
                const key = { reason: r => String(r.reason || ""), size: r => r.size || 0, created: r => r.createdMs || 0, modified: r => r.modifiedMs || 0, path: r => String(r.fullPath || r.path || "") }[sortKey];
                const pk = r => String(r.fullPath || r.path || "");
                l.sort((a, b) => {
                    const x = key(a), y = key(b);
                    let c = x < y ? -1 : x > y ? 1 : 0;
                    if (c === 0 && sortKey !== "path") { const p = pk(a), q = pk(b); c = p < q ? -1 : p > q ? 1 : 0; }
                    return c * (asc ? 1 : -1);
                });
                return l;
            }
            // The page menu's "Export to Excel" (skippedFilesExport {indexes}: the rows as shown, after filter and sort).
            Connections {
                target: Roon
                function onSpreadsheetExportChanged() {
                    const s = Roon.spreadsheetExport;
                    if (s.kind !== "skippedFiles" || !skippedDlg.exporting || s.loading)
                        return;
                    skippedDlg.exporting = false;
                    Roon.message(s.failed ? (s.status || "Export failed to complete.") : (s.path ? "Saved to " + s.path : "Saved."));
                }
            }
            property bool exporting: false
            heading: "Skipped files"
            dialogWidth: 860
            bodySpacing: Ui.spacingS
            Row {
                width: parent.width
                spacing: Ui.spacingS
                StyledText {
                    width: parent.width
                    text: "When you add a folder, Roon tries to import any supported audio or image file that it finds there. Files that Roon was unable to import are listed below, along with the reason for the failure. Note that this list does not include Unsupported file formats, or files that Roon wasn’t able to read due to the name of the file or the folder it’s stored in."
                    color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
                }
            }
            Row {
                width: parent.width
                spacing: Ui.spacingS
                DTextField { id: skipFilter; width: parent.width - skipMore.width - Ui.spacingS; placeholder: "Filter tracks"; onEdited: skippedDlg.filter = text }
                DIconButton {
                    id: skipMore; icon: "more_vert"; tooltip: "More"; anchors.verticalCenter: parent.verticalCenter
                    onClicked: skipMenu.open()
                    DMenu { id: skipMenu; y: parent.height + 2; x: parent.width - width; items: [{ text: "Refresh list", icon: "refresh", action: "refresh" }, { text: "Export to Excel", icon: "table_view", action: "export" }]; onTriggered: a => { if (a === "export") { skippedDlg.exporting = true; Roon.muse("skippedFilesExport", { indexes: skippedDlg.rows.map(r => r.idx) }); } else Roon.muse("skippedFilesLoad"); } }
                }
            }
            // Desktop: Roon's table with its sortable column heads. Phone (compact): five columns don't fit a phone's width,
            // so the sort is a "Sort by" button over the same five columns and each file is an M3 list row: the path as its
            // headline, the reason under it, then size, created and modified.
            Row {
                id: skipHead
                visible: !Ui.compact
                width: parent.width
                readonly property var cols: [{ key: "reason", text: "Reason", w: 0.18 }, { key: "size", text: "Size", w: 0.1 }, { key: "created", text: "Created", w: 0.12 }, { key: "modified", text: "Modified", w: 0.12 }, { key: "path", text: "Path", w: 0.48 }]
                Repeater {
                    model: skipHead.cols
                    delegate: LinkText {
                        required property var modelData
                        width: skipHead.width * modelData.w - 4
                        text: modelData.text + (skippedDlg.sortKey === modelData.key ? (skippedDlg.asc ? " ↑" : " ↓") : "")
                        font.weight: Ui.fontWeightMedium
                        onActivated: skippedDlg.sortBy(modelData.key)
                    }
                }
            }
            Row {
                visible: Ui.compact
                spacing: Ui.spacingS
                StyledText { anchors.verticalCenter: parent.verticalCenter; text: "Sort by"; color: Theme.onSurfaceVariant }
                DButton {
                    variant: "tonal"
                    text: { const c = skipHead.cols.find(c => c.key === skippedDlg.sortKey); return c ? c.text : ""; }
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: skipSortMenu.open()
                    DMenu {
                        id: skipSortMenu
                        y: parent.height + 2
                        items: [{ header: true, text: "SORT BY" }].concat(skipHead.cols.map(c => ({ text: c.text, action: c.key, checked: c.key === skippedDlg.sortKey,
                                                                                           trailingIcon: c.key === skippedDlg.sortKey ? (skippedDlg.asc ? "arrow_upward" : "arrow_downward") : "" })))
                        onTriggered: a => skippedDlg.sortBy(a)
                    }
                }
            }
            EmptyState { compact: true; visible: skippedDlg.rows.length === 0; width: parent.width; icon: "task_alt"; text: (root.maint.skipped || []).length === 0 ? "No skipped files." : "No matches." }
            Column {
                visible: Ui.compact
                width: parent.width
                spacing: 2
                Repeater {
                    model: Ui.compact ? skippedDlg.rows : []
                    delegate: ListRow {
                        id: skr
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: skrText.implicitHeight + Ui.spacingM * 2
                        first: index === 0
                        last: index === skippedDlg.rows.length - 1
                        onClicked: { skipPath.row = skr.modelData; skipPath.open(); }
                        Column {
                            id: skrText
                            anchors.left: parent.left
                            anchors.right: skrMore.left
                            anchors.rightMargin: Ui.spacingS
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: Ui.spacingXXS
                            StyledText { width: parent.width; text: skr.modelData.fullPath || skr.modelData.path || ""; wrapMode: Text.Wrap; elide: Text.ElideNone }
                            StyledText { width: parent.width; text: skr.modelData.reason || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                            StyledText {
                                readonly property string created: skippedDlg.day(skr.modelData.createdMs)
                                readonly property string modified: skippedDlg.day(skr.modelData.modifiedMs)
                                width: parent.width
                                visible: text !== ""
                                text: [skr.modelData.sizeText || skippedDlg.size(skr.modelData.size), created ? "Created " + created : "", modified ? "Modified " + modified : ""].filter(x => x).join(" · ")
                                color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone
                            }
                        }
                        DIconButton {
                            id: skrMore
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "more_vert"; tooltip: "More"; buttonSize: 32
                            onClicked: skrMenu.open()
                            DMenu {
                                id: skrMenu
                                y: parent.height + 2; x: parent.width - width
                                items: [{ text: "Filter from same directory", icon: "filter_list", action: "dir" }]
                                onTriggered: a => skippedDlg.filterDir(skr.modelData)
                            }
                        }
                    }
                }
            }
            Repeater {
                model: Ui.compact ? [] : skippedDlg.rows
                delegate: Row {
                    id: sk
                    required property var modelData
                    width: skipHead.width
                    StyledText { width: skipHead.width * 0.18 - 4; text: sk.modelData.reason || ""; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    StyledText { width: skipHead.width * 0.1 - 4; text: sk.modelData.sizeText || skippedDlg.size(sk.modelData.size) }
                    StyledText { width: skipHead.width * 0.12 - 4; text: skippedDlg.day(sk.modelData.createdMs) }
                    StyledText { width: skipHead.width * 0.12 - 4; text: skippedDlg.day(sk.modelData.modifiedMs) }
                    LinkText {
                        width: skipHead.width * 0.48 - 40
                        text: sk.modelData.fullPath || sk.modelData.path || ""
                        wrapMode: Text.WrapAnywhere; elide: Text.ElideNone
                        onActivated: { skipPath.row = sk.modelData; skipPath.open(); }
                    }
                    DIconButton {
                        icon: "more_vert"; tooltip: "More"; buttonSize: 32
                        onClicked: skipRowMenu.open()
                        DMenu {
                            id: skipRowMenu
                            y: parent.height + 2; x: parent.width - width
                            items: [{ text: "Filter from same directory", icon: "filter_list", action: "dir" }]
                            onTriggered: a => skippedDlg.filterDir(sk.modelData)
                        }
                    }
                }
            }
            buttons: [ DButton { variant: "text"; text: "Close"; onClicked: skippedDlg.close() } ]
            // popup_skipped_path_location: the storage location and the path split into its parts.
            DDialog {
                id: skipPath
                property var row: null
                heading: "Path to file"
                StyledText { text: "Storage location"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                StyledText { width: parent.width; text: skipPath.row ? skipPath.row.storageLocation || skipPath.row.storage || "" : ""; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
                StyledText { text: "Path to file"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; topPadding: Ui.spacingS }
                Repeater {
                    model: skipPath.row ? String(skipPath.row.path || "").split(/[\/\\]/).filter(x => x !== "") : []
                    delegate: StyledText { required property string modelData; required property int index; width: parent.width; leftPadding: index * Ui.spacingM; text: modelData; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
                }
                buttons: [ DButton { variant: "text"; text: "Close"; onClicked: skipPath.close() } ]
            }
        }
    }
    Loader {
        id: importLoader
        active: false
        sourceComponent: ImportSettingsDialog {}
    }
    ConfirmDialog {
        id: removeFolder
        property var target: null
        heading: "Remove " + (target ? target.name || "folder" : "folder") + "?"
        message: "Roon will stop watching this folder and its tracks leave your library. Your files are not deleted."
        confirmText: "Remove"
        onConfirmed: if (target) Roon.muse("storageRemove", { oid: target.oid })
    }

    function albumDisplaySummary() {
        const on = [];
        if (Roon.prefs.albumFormat) on.push("Format");
        if (Roon.prefs.albumLoudness) on.push("Dynamic range");
        if (Roon.prefs.albumCompilation) on.push("Compilation");
        if (Roon.prefs.albumExplicit !== false) on.push("Explicit");
        if (Roon.prefs.albumTidal !== false) on.push("TIDAL");
        if (Roon.prefs.albumInLibrary !== false) on.push("In library");
        if (Roon.prefs.albumPick) on.push("Pick");
        if (Roon.prefs.albumRating) on.push("Rating");
        return on.length ? on.join(" · ") : "None shown";
    }
    function languagesSummary() {
        const list = Roon.nameLanguages || [], on = [];
        for (let i = 0; i < list.length; i++)
            if (list[i].enabled) on.push(list[i].native || list[i].tag);
        return on.length ? on.join(" · ") : "English";
    }
    function editorialSummary() {
        const list = Roon.editorialList || [], on = [];
        for (let i = 0; i < list.length; i++)
            if (list[i].enabled) on.push(list[i].name || list[i].source);
        return on.length > 3 ? on.slice(0, 3).join(" · ") + " (+" + (on.length - 3) + ")" : on.join(" · ");
    }
    function listenLaterSummary() {
        const p = Roon.listenLaterPrefs || {};
        const d = p.duration !== undefined ? p.duration : 1800;
        const dur = d === 0 ? "Never" : d === 900 ? "15 min" : d === 1800 ? "30 min" : d === 3600 ? "1 hr" : d === 7200 ? "2 hrs" : "30 min";
        const pct = p.percent === 0 ? "Never" : Math.round((p.percent !== undefined ? p.percent : 0.25) * 100) + "%";
        return dur + " · " + pct;
    }

    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

    // Section titles and their notes start on the cards' left edge, as every page's section titles do on the gutter.
    component Section: StyledText {
        topPadding: Ui.spacingL
        bottomPadding: Ui.spacingS
        font.pixelSize: Ui.fontSizeLarge
        font.weight: Ui.fontWeightMedium
        color: Theme.primary
    }
    // One settings row (M3 list item): title + supporting text on the left, the row's own
    // control on the right. Heights follow M3 list items: one line 56, two lines 72, taller
    // only when the text wraps. A row is clickable only when the click does something
    // (toggle rows flip their switch, choice rows pick); rows that just hold a button group
    // or a status chip show no hover and no pointing hand.
    component SettingRow: ListRow {
        property alias title: t.text
        property alias detail: d.text
        property alias detailColor: d.color
        property alias trailing: trail.data
        property string alertText: ""
        signal alertLink(string link)
        interactive: false
        width: parent ? parent.width : 0
        // Compact windows: a control that would crowd the text drops under it, left-aligned.
        readonly property bool stacked: Ui.compact && trail.width > (width - Ui.spacingL * 2) * 0.4
        // M3 list items: one line 56, two lines 72, taller only when the text wraps or a control (a text field)
        // needs the room, so a field's row is as tall as its neighbours with a supporting line.
        height: stacked ? texts.implicitHeight + trail.height + Ui.spacingM * 2 + Ui.spacingS
                        : Math.max(d.visible ? 72 : 56, texts.implicitHeight + Ui.spacingM * 2, trail.height + Ui.spacingM * 2)
        Column {
            id: texts
            x: 0
            width: stacked ? parent.width : parent.width - (trail.width > 0 ? trail.width + Ui.spacingL : 0)
            y: stacked ? Ui.spacingM : (parent.height - height) / 2
            StyledText { id: t; width: parent.width; font.pixelSize: Ui.fontSizeLarge }
            StyledText { id: d; width: parent.width; visible: text !== ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            StyledText { width: parent.width; visible: text !== ""; text: alertText; textFormat: Text.StyledText; color: Theme.error; linkColor: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone; onLinkActivated: l => alertLink(l) }
        }
        Row {
            id: trail
            x: stacked ? 0 : parent.width - width
            y: stacked ? texts.y + texts.height + Ui.spacingS : (parent.height - height) / 2
            spacing: Ui.spacingS
            // Every control sits on the row's centre line, a button as much as a field.
            function centre() {
                for (let i = 0; i < children.length; i++) {
                    const c = children[i];
                    if (c && c.anchors !== undefined && c.visible !== undefined)
                        c.anchors.verticalCenter = trail.verticalCenter;
                }
            }
            onChildrenChanged: centre()
        }
    }
    component LinkState: Rectangle {
        property string state: "offline"
        height: 28
        width: stateText.implicitWidth + Ui.spacingM * 2
        radius: Theme.radius("s")
        color: state === "connected" ? Theme.secondaryContainer : state === "pairing" ? Theme.tertiaryContainer : Theme.errorContainer
        StyledText {
            id: stateText
            anchors.centerIn: parent
            font.pixelSize: Ui.fontSizeSmall
            font.weight: Ui.fontWeightMedium
            color: parent.state === "connected" ? Theme.onSecondaryContainer : parent.state === "pairing" ? Theme.onTertiaryContainer : Theme.onErrorContainer
            text: ({ connected: "Connected", connecting: "Connecting", pairing: "Waiting for Enable", searching: "Searching", offline: "Offline" })[parent.state] || parent.state
        }
    }

    // A switch row: the whole row flips it, the same as pressing the switch.
    component ToggleRow: SettingRow {
        id: tr
        property bool checked: false
        signal toggled(bool on)
        interactive: true
        onClicked: tr.toggled(!tr.checked)
        property alias before: beforeRow.data
        trailing: [
            Row { id: beforeRow; spacing: Ui.spacingXS; anchors.verticalCenter: parent.verticalCenter },
            DToggle { id: sw; anchors.verticalCenter: parent.verticalCenter; checked: tr.checked; onToggled: on => tr.toggled(on) }
        ]
    }
    // A pref with a few short choices: an M3 Expressive connected button group.
    component ChoiceRow: SettingRow {
        id: cr
        property var options: []
        property var value
        signal chosen(var value)
        trailing: ConnectedButtonGroup {
            id: group
            anchors.verticalCenter: parent.verticalCenter
            buttonHeight: Ui.buttonHeightXS
            value: cr.value
            options: cr.options
            onSelected: v => cr.chosen(v)
        }
    }
    component Note: StyledText {
        width: parent ? parent.width : 0
        rightPadding: Ui.spacingS
        bottomPadding: Ui.spacingS
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: 2

        PageHeader { id: settingsHead; width: parent.width; title: "Settings"; bottomPadding: Ui.spacingL }
        // The tabs wrap onto more lines when the window is too narrow for one (M3 chips wrap or scroll; a
        // wrapped row never hides a tab behind its edge).
        Item {
            id: tabBar
            width: parent.width
            height: tabRow.height + Ui.spacingM
            Flow {
                id: tabRow
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: root.tabs
                    delegate: DChip {
                        required property var modelData
                        text: modelData.text
                        selected: root.tab === modelData.id
                        onClicked: root.setTab(modelData.id)
                    }
                }
            }
        }
        Column {
        id: generalCol
        visible: ["general", "storage", "profiles", "audio", "extensions", "about"].indexOf(root.tab) >= 0
        width: parent.width
        spacing: 2

        Loader {
            active: root.built.indexOf("general") >= 0
            visible: root.tab === "general"
            width: parent.width
            sourceComponent: Column { visible: root.tab === "general"; width: parent.width; spacing: 2
            // --- Roon Server (the Core's own name and the account it is signed in with) ----------------
            Section { text: "Roon Server" }
            SettingRow {
                first: true
                title: "Roon Server name"
                detail: root.setup.name ? "" : "Appears once Loom is connected to your Roon Core."
                trailing: [
                    DTextField {
                        id: srvName
                        width: 220
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.setup.name || root.serverInfo.name || ""
                        onAccepted: if (text.trim() !== "" && text.trim() !== (root.setup.name || "")) Roon.muse("coreSetMachineName", { name: text.trim() })
                    },
                    DButton {
                        buttonHeight: Ui.buttonHeightXS
                        variant: "tonal"
                        text: "Save"
                        enabled: srvName.text.trim() !== "" && srvName.text.trim() !== (root.setup.name || "")
                        onClicked: Roon.muse("coreSetMachineName", { name: srvName.text.trim() })
                    }
                ]
            }
            SettingRow {
                title: "Signed in as"
                detail: root.account.status === "LoggedIn" ? ((root.account.firstName || "") + " " + (root.account.lastName || "")).trim() : "Not signed in"
            }
            SettingRow {
                title: "Account"
                detail: [root.account.email, root.account.country].filter(x => !!x).join(" · ")
            }
            // Roon's server card button: leave this Core and go back to choosing one.
            SettingRow {
                last: true
                title: root.serverInfo.name || Roon.coreName || ""
                detail: root.serverInfo.ipAddress || ""
                trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "outlined"; iconName: "logout"; text: "Disconnect"; onClicked: Roon.forgetPairing() }
            }

            // --- Roon Core ----------------------------------------------------------------
            Section { text: "Roon Core" }
            SettingRow {
                first: true
                title: Roon.coreName || "No Core yet"
                detail: Roon.coreVersion
                trailing: DButton { variant: "tonal"; iconName: "refresh"; text: "Reconnect"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.reconnect() }
            }
            SettingRow {
                title: "Library and search"
                detail: "Roon's internal protocol, port 9332"
                trailing: LinkState { anchors.verticalCenter: parent.verticalCenter; state: Roon.internalLink }
            }
            SettingRow {
                title: "Zones and playback"
                detail: Roon.publicLink === "pairing"
                    ? (Roon.autoApproveExtensions ? "Auto-approving Loom…" : "Enable Loom below under Extensions.")
                    : "Roon's extension API, as \"Loom\""
                trailing: LinkState { anchors.verticalCenter: parent.verticalCenter; state: Roon.publicLink }
            }
            Repeater {
                model: Roon.cores
                delegate: SettingRow {
                    id: coreRow
                    required property var modelData
                    interactive: !selected
                    selected: !!modelData && modelData.id === Roon.coreId
                    onClicked: if (!selected) Roon.chooseCore(modelData.id)
                    title: modelData.name
                    detail: modelData.version + " · " + modelData.host
                    trailing: DIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: coreRow.selected ? "check_circle" : "radio_button_unchecked"
                        filled: coreRow.selected
                        color: coreRow.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                    }
                }
            }
            SettingRow {
                title: "Core address"
                detail: Roon.manualCoreHost !== "" ? Roon.manualCoreHost + " (manual unicast + auto-detect)" : "Auto-detect (multicast / broadcast)"
                interactive: true
                onClicked: dialogs.open("manualCore")
                trailing: DButton { variant: "tonal"; iconName: "lan"; text: "Set IP"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("manualCore") }
            }
            SettingRow {
                last: true
                title: "Pairing"
                detail: "Forgetting it means enabling Loom in Roon again."
                trailing: [
                    DButton { variant: "tonal"; iconName: "search"; text: "Find Cores"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.rescanCores() },
                    DButton { variant: "outlined"; iconName: "link_off"; text: "Forget"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.forgetPairing() }
                ]
            }

            }
        }
        Loader {
            active: root.built.indexOf("profiles") >= 0
            visible: root.tab === "profiles"
            width: parent.width
            sourceComponent: Column { id: profilesCol; visible: root.tab === "profiles"; width: parent.width; spacing: 2
            // --- Profile -------------------------------------------------------------------
            Section { text: "Profile" }
            Repeater {
                id: profiles
                model: Roon.profiles
                delegate: SettingRow {
                    id: profileRow
                    required property var modelData
                    required property int index
                    first: index === 0
                    last: false
                    interactive: !selected
                    selected: !!modelData && modelData.id === Roon.profileId
                    onClicked: if (!selected) Roon.chooseProfile(modelData.id)
                    title: profileRow.modelData.name
                    detail: profileRow.selected ? "Library, history and picks are this profile's." : ""
                    trailing: [
                        DIconButton {
                            icon: "edit"
                            tooltip: "Edit profile"
                            anchors.verticalCenter: parent.verticalCenter
                            onClicked: dialogs.editProfile(profileRow.modelData)
                        },
                        DIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: profileRow.selected ? "check_circle" : "radio_button_unchecked"
                            filled: profileRow.selected
                            color: profileRow.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                        }
                    ]
                }
            }
            SettingRow {
                first: profiles.count === 0
                last: true
                interactive: true
                title: "Create profile"
                detail: "Each profile keeps its own history, favourites, tags and picks."
                onClicked: dialogs.open("createProfile")
                trailing: DButton { variant: "tonal"; iconName: "person_add"; text: "New profile"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("createProfile") }
            }

            }
        }
        Loader {
            id: extensionsLoader
            active: root.built.indexOf("extensions") >= 0
            visible: root.tab === "extensions"
            width: parent.width
            sourceComponent: Column { id: extensionsCol; visible: root.tab === "extensions"; width: parent.width; spacing: 2
                readonly property var extSettingsDialog: extSettings   // openDialog("extsettings")
            // --- Extensions ----------------------------------------------------------------
            Section { text: "Extensions" }
            ToggleRow {
                first: true
                title: "Auto-approve Loom & DMS"
                detail: "Automatically enable Loom and DMS Roon extensions when detected."
                checked: Roon.autoApproveExtensions
                onToggled: on => Roon.autoApproveExtensions = on
            }
            SettingRow {
                interactive: true
                title: "Authorizations"
                detail: {
                    const n = (Roon.extensionAuthorizations || []).length;
                    return n === 0 ? "No saved authorizations." : n === 1 ? "1 authorized extension" : n + " authorized extensions";
                }
                onClicked: dialogs.open("authorizations")
                trailing: DButton { variant: "tonal"; iconName: "verified_user"; text: "View"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("authorizations") }
            }
            Section { visible: extList.count > 0; text: "Discovered Roon extensions" }
            Repeater {
                id: extList
                model: Roon.extensions
                delegate: SettingRow {
                    id: extRow
                    required property var modelData
                    required property int index
                    // Roon's own buttons (docs/ipc-protocol.md, Extensions): Enable when it needs
                    // authorization (or was turned off here), else Pair, else Disable (never Loom itself).
                    readonly property bool isSelf: extRow.modelData.extensionId === Roon.selfExtensionId
                    readonly property bool wantsEnable: !!extRow.modelData.needsAuthorization || (!!extRow.modelData.userDisabled && !extRow.isSelf)
                    readonly property bool wantsPair: !wantsEnable && !!extRow.modelData.needsPairing
                    last: index === extList.count - 1
                    title: (extRow.modelData.name || extRow.modelData.extensionId || "")
                         + (extRow.modelData.version ? " · " + extRow.modelData.version : "")
                         + (extRow.modelData.publisher ? " · " + extRow.modelData.publisher : "")
                    detail: extRow.modelData.status || (extRow.wantsPair ? "Needs pairing" : extRow.wantsEnable ? "Waiting for approval" : "Enabled")
                    detailColor: extRow.modelData.statusIsError ? Theme.error : Theme.onSurfaceVariant
                    trailing: [
                    // Roon's Settings button on an extension that supports_settings (dialog_extension_settings).
                    DButton {
                        visible: !!extRow.modelData.supportsSettings && !extRow.wantsEnable
                        buttonHeight: Ui.buttonHeightXS
                        variant: "tonal"
                        iconName: "settings"
                        text: "Settings"
                        onClicked: extSettings.openFor(extRow.modelData.oid)
                    },
                    DButton {
                        buttonHeight: Ui.buttonHeightXS
                        enabled: !extRow.isSelf || extRow.wantsEnable || extRow.wantsPair
                        variant: extRow.wantsEnable || extRow.wantsPair ? "filled" : "tonal"
                        text: extRow.wantsEnable ? "Enable" : extRow.wantsPair ? "Pair" : extRow.isSelf ? "Required" : "Disable"
                        onClicked: {
                            if (extRow.wantsEnable) Roon.authorizeExtension(extRow.modelData.oid);
                            else if (extRow.wantsPair) Roon.pairExtension(extRow.modelData.oid);
                            else if (!extRow.isSelf) Roon.deauthorizeExtension(extRow.modelData.oid);
                        }
                    }
                    ]
                }
            }
            ExtensionSettingsDialog { id: extSettings }
            SettingRow {
                visible: extList.count === 0
                last: true
                title: "No extensions discovered"
                detail: "Roon extensions running on your network appear here."
            }

            }
        }
        Loader {
            active: root.built.indexOf("storage") >= 0
            visible: root.tab === "storage"
            width: parent.width
            sourceComponent: Column { id: storageCol; visible: root.tab === "storage"; width: parent.width; spacing: 2
            // --- Storage (Roon's Settings > Storage): the folders the Core watches -----------------------
            Section { id: storageHead; text: "Folders" }
            Note { text: "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way, unless you explicitly choose to add or delete them from your library." }
            Repeater {
                id: storageList
                model: (Roon.storage && Roon.storage.locations) || []
                delegate: SettingRow {
                    id: sr
                    required property var modelData
                    required property int index
                    readonly property var l: modelData
                    first: index === 0
                    title: l.name || l.path || "Folder"
                    detail: root.storageDetail(l)
                    // The offline line in the alert colour; its "edit this folder" opens the editor.
                    alertText: root.storageAlert(sr.l)
                    onAlertLink: storageDlg.editLocation(sr.l)
                    trailing: DIconButton {
                        id: srMore
                        icon: "more_vert"
                        tooltip: "More"
                        visible: !!(sr.l.canRescan || sr.l.canEnableDisable || sr.l.canEditLocation || sr.l.canEditOptions || sr.l.canRemove)
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: srMenu.open()
                        DMenu {
                            id: srMenu
                            y: parent.height + 2
                            x: parent.width - width
                            items: {
                                const m = [];
                                if (sr.l.canRescan) m.push({ text: "Force rescan", icon: "refresh", action: "rescan" });
                                if (sr.l.canEnableDisable) m.push({ text: sr.l.isEnabled ? "Disable" : "Enable", icon: sr.l.isEnabled ? "block" : "check_circle", action: sr.l.isEnabled ? "disable" : "enable" });
                                if (sr.l.canEditLocation || sr.l.canEditOptions) m.push({ text: "Edit", icon: "edit", action: "edit" });
                                if (sr.l.canRemove) m.push({ text: "Remove", icon: "delete", action: "remove" });
                                return m;
                            }
                            onTriggered: a => {
                                if (a === "rescan") Roon.muse("storageRescan", { oid: sr.l.oid });
                                else if (a === "enable") Roon.muse("storageEnable", { oid: sr.l.oid });
                                else if (a === "disable") Roon.muse("storageDisable", { oid: sr.l.oid });
                                else if (a === "edit") storageDlg.editLocation(sr.l);
                                else if (a === "remove") Roon.muse("storageRemove", { oid: sr.l.oid });   // Roon removes at once ("Removing folder...")
                            }
                        }
                    }
                }
            }
            SettingRow {
                first: storageList.count === 0
                last: true
                interactive: true
                title: "Add folder"
                detail: "Choose a folder on the Core's computer for Roon to watch."
                onClicked: storageDlg.addFolder()
                trailing: DButton { variant: "tonal"; iconName: "create_new_folder"; text: "Add folder"; buttonHeight: Ui.buttonHeightXS; onClicked: storageDlg.addFolder() }
            }
            // Roon's legacy iTunes list (only while the Core still has such locations).
            // Where copied-in music goes (win_importlocation_picker), and Roon's "Add a folder" (dialog_add_music).
            Section { text: "Import" }
            SettingRow {
                first: true; last: true
                interactive: true
                title: "Import location"
                detail: { const l = (Roon.importLocations.items || []).find(x => x.current); return l ? l.name + " · " + (l.freeText || "") : (Roon.storage.importLocationMissingText || ""); }
                onClicked: importUi.openLocationPicker()
                trailing: [
                    DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "text"; text: "Add music"; onClicked: importUi.openAddMusic() },
                    DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "Change"; onClicked: importUi.openLocationPicker() }
                ]
            }
            ImportDialogs { id: importUi; width: 0; height: 0; storageDialog: storageDlg }
            Section { visible: itunesList.count > 0; text: "iTunes Libraries (Roon 1.2 and older)" }
            Repeater {
                id: itunesList
                model: Roon.storage && Roon.storage.itunes && Roon.storage.itunes.supported ? Roon.storage.itunes.locations || [] : []
                delegate: SettingRow {
                    required property var modelData
                    required property int index
                    first: index === 0
                    last: index === itunesList.count - 1
                    title: modelData.name || "iTunes"
                    detail: modelData.isOnline ? "" : root.storageAlert(modelData).replace(/<[^>]+>/g, "")
                    trailing: DButton { visible: !!modelData.canRemove; variant: "outlined"; text: "Remove"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: { itunesRemove.target = modelData; itunesRemove.ticked = false; itunesRemove.open(); } }
                }
            }
            // Roon's win_confirm_legacy_itunes_remove.
            DDialog {
                id: itunesRemove
                property var target: null
                property bool ticked: false
                heading: "Remove iTunes library"
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone
                    text: "Roon has a new and improved way to import your iTunes library and playlists." }
                StyledText { width: parent.width; textFormat: Text.StyledText; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
                    text: "You can continue to use Roon's previous iTunes integration for now, but this functionality is no longer available to new users and may eventually be phased out. Finally, because our older iTunes functionality has been replaced, <b>removing this iTunes library from Roon cannot be undone.</b>" }
                DCheck { width: parent.width; text: "I understand that I will not be able to undo this"; checked: itunesRemove.ticked; onToggled: on => itunesRemove.ticked = on }
                buttons: [
                    DButton { variant: "text"; text: "Cancel"; onClicked: itunesRemove.close() },
                    DButton { variant: "filled"; text: "Ok"; enabled: itunesRemove.ticked; onClicked: { itunesRemove.close(); Roon.muse("storageRemove", { oid: itunesRemove.target.oid }); } }
                ]
            }

            }
        }
        Loader {
            id: general2Loader
            active: root.built.indexOf("general") >= 0
            visible: root.tab === "general"
            width: parent.width
            sourceComponent: Column { visible: root.tab === "general"; width: parent.width; spacing: 2
                readonly property var hiddenHelpDialog: hiddenHelp   // openDialog("hiddenhelp")
            // --- Roon's Settings > General, in Roon's order ------------------------------------
            // Browsing preferences (survey [N8]): Customize album display, Show hidden,
            // Folder browser cover art, Show composer credits, Languages, Editorial sources.
            Section { text: "Browsing" }
            ToggleRow {
                first: true
                title: "Always show the sidebar (when space permits)"
                detail: "Tab switches it any time."
                checked: Roon.railStartsExpanded
                onToggled: on => Roon.railStartsExpanded = on
            }
            SettingRow {
                interactive: true
                title: "Customize album display"
                detail: root.albumDisplaySummary()
                onClicked: dialogs.open("albumDisplay")
                trailing: DButton { variant: "tonal"; text: "Edit"; iconName: "tune"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("albumDisplay") }
            }
            ToggleRow {
                title: "Allow for more covers and photos"
                detail: "Smaller grid cells so more albums and artists fit on screen."
                checked: !!Roon.prefs.allowMoreCovers
                onToggled: on => Roon.setPref("allowMoreCovers", on)
            }
            ToggleRow {
                title: "Show scroll-to-top button"
                detail: "Show a floating button to jump back to the top on scrollable pages."
                checked: Roon.prefs.showScrollToTop !== false
                onToggled: on => Roon.setPref("showScrollToTop", on)
            }
            ToggleRow {
                title: "Show hidden tracks and albums"; detail: "Library views list what you hid too."
                checked: !!Roon.prefs.showHidden; onToggled: on => Roon.setPref("showHidden", on)
                // Roon's help icon (win_show_hidden_help).
                before: DIconButton { icon: "help"; tooltip: "Help"; buttonSize: 36; anchors.verticalCenter: parent.verticalCenter; onClicked: hiddenHelp.open() }
            }
            DDialog {
                id: hiddenHelp
                heading: "Show hidden tracks and albums"
                StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant; text: "Tracks and albums may be hidden manually or because they have been automatically flagged as duplicates. By default, Loom does not display these items. Setting this option to \"Yes\" will cause hidden tracks and albums to be shown." }
                buttons: [ DButton { variant: "text"; text: "Close"; onClicked: hiddenHelp.close() } ]
            }
            ToggleRow {
                title: "Folder browser shows cover art when available"; detail: "Folders with an album cover show it instead of the folder icon."
                checked: Roon.prefs.folderArt === true; onToggled: on => Roon.setPref("folderArt", on)
            }
            ChoiceRow {
                title: "Show composer credits"; detail: "Which credit lines tracks show."
                value: Roon.composerCredits
                options: [{ text: "Less", value: "less" }, { text: "Default", value: "default" }, { text: "More", value: "more" }, { text: "Always", value: "always" }]
                onChosen: v => Roon.composerCredits = v
            }
            SettingRow {
                interactive: true
                title: "Languages for artist and album names"
                detail: root.languagesSummary()
                onClicked: dialogs.open("languages")
                trailing: DButton { variant: "tonal"; text: "Edit"; iconName: "translate"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("languages") }
            }
            SettingRow {
                last: true
                interactive: true
                title: "Editorial sources"
                detail: root.editorialSummary()
                onClicked: dialogs.open("editorial")
                trailing: DButton { variant: "tonal"; text: "Edit"; iconName: "menu_book"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("editorial") }
            }

            // Album page preferences
            Section { text: "Album page" }
            ToggleRow {
                width: parent.width; first: true
                title: "Show track numbers"; detail: "Before each track title."
                checked: Roon.showTrackNumbers; onToggled: on => Roon.showTrackNumbers = on
            }
            ToggleRow {
                width: parent.width
                title: "Show playlist links"; detail: "Under each track: the playlists it is in."
                checked: Roon.showPlaylistLinks; onToggled: on => Roon.showPlaylistLinks = on
            }
            ToggleRow {
                width: parent.width
                title: "Show track tag links"; detail: "Under each track: its tags."
                checked: Roon.showTagLinks; onToggled: on => Roon.showTagLinks = on
            }
            ToggleRow {
                width: parent.width; last: true
                title: "Show library counts for recordings"; detail: "On album tracks: count only the recordings in your library, not streaming ones."
                checked: !!Roon.prefs.libraryCounts; onToggled: on => Roon.setPref("libraryCounts", on)
            }

            // Browser sort preferences
            Section { text: "Sort" }
            ChoiceRow {
                width: parent.width; first: true
                title: "Album dates for sorting"
                value: Roon.prefs.albumDates
                options: [{ text: "Original release date", value: "original" }, { text: "Release date", value: "release" }]
                onChosen: v => Roon.setPref("albumDates", v)
            }
            ChoiceRow {
                width: parent.width
                title: "Name for artist sorting"
                value: Roon.prefs.artistSort
                options: [{ text: "First name", value: "first" }, { text: "Last name", value: "last" }]
                onChosen: v => Roon.setPref("artistSort", v)
            }
            ChoiceRow {
                width: parent.width
                title: "Name for composer sorting"
                value: Roon.prefs.composerSort
                options: [{ text: "First name", value: "first" }, { text: "Last name", value: "last" }]
                onChosen: v => Roon.setPref("composerSort", v)
            }
            ChoiceRow {
                width: parent.width; last: true
                title: "Name for compilation sorting"
                value: Roon.prefs.compilationSort
                options: [{ text: "Use album title", value: "title" }, { text: "Use \"Various Artists\"", value: "various" }]
                onChosen: v => Roon.setPref("compilationSort", v)
            }

            // Listen Later preferences
            Section { text: "Listen Later" }
            ToggleRow {
                first: true
                title: "Show Listen Later on Home"; detail: "A Listen Later card after Recent activity."
                checked: Roon.listenLaterOnHome; onToggled: on => Roon.listenLaterOnHome = on
            }
            SettingRow {
                last: true
                interactive: true
                title: "Customize when items are marked as played"
                detail: root.listenLaterSummary()
                onClicked: dialogs.open("listenLater")
                trailing: DButton { variant: "tonal"; text: "Edit"; iconName: "schedule"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("listenLater") }
            }

            // Streaming content preferences: these two live on the Core (Library object). Roon shows
            // the section only when the Core says is_streaming_content_preferences_supported_v2; while
            // disconnected it stays, disabled, with a note.
            Column {
                id: streaming
                width: parent.width
                spacing: col.spacing
                visible: !Roon.corePrefs.loaded || !!Roon.corePrefs.supported
                Section { text: "Streaming content" }
                Note {
                    text: "Choose what content your Roon Server prioritizes for radio, artist discographies, search results, and other recommendation features in Loom. "
                        + "When available, Roon will always feature the highest quality content from your library."
                        + (Roon.corePrefs.loaded ? "" : " These settings live on the Core; they show once Loom is connected.")
                }
                // Roon's "Streaming service preference" (only with a signed-in service and the Core's v2 support).
                SettingRow {
                    readonly property var st: root.server.streaming || ({})
                    visible: !!st.supported
                    width: parent.width; first: true
                    title: "Streaming service preference"
                    trailing: ChoiceField {
                        anchors.verticalCenter: parent.verticalCenter
                        fieldWidth: 200
                        options: ((root.server.streaming || ({})).options || []).map(o => ({ value: o.value, label: o.label }))
                        value: (root.server.streaming || ({})).value
                        onChoose: v => Roon.muse("corePreferredStreamingService", { value: v })
                    }
                }
                ToggleRow {
                    width: parent.width; first: !(root.server.streaming || ({})).supported; last: true
                    enabled: !!Roon.corePrefs.loaded
                    opacity: enabled ? 1 : 0.38
                    title: "Prefer edited versions (\"Clean\")"; detail: "This does not block access to explicit content."
                    checked: !!Roon.corePrefs.preferEdited; onToggled: on => Roon.setCorePref("preferEdited", on)
                }
                Note { topPadding: Ui.spacingM; text: "How would you like Roon to treat MQA encoded content?" }
                Repeater {
                    id: mqa
                    model: [{ value: "Prefer", text: "Prefer MQA over anything else" },
                            { value: "Default", text: "Treat MQA as better than CD quality, but not as good as lossless hi-res content" },
                            { value: "Avoid", text: "Treat MQA as worse than CD quality, but not as bad as lossy codecs" },
                            { value: "ReallyAvoid", text: "Prefer anything else over MQA" }]
                    delegate: SettingRow {
                        id: mqaRow
                        required property var modelData
                        required property int index
                        width: col.width
                        first: index === 0
                        last: index === mqa.count - 1
                        enabled: !!Roon.corePrefs.loaded
                        opacity: enabled ? 1 : 0.38
                        interactive: !selected
                        selected: !!Roon.corePrefs.loaded && Roon.corePrefs.mqa === modelData.value
                        onClicked: if (!selected) Roon.setCorePref("mqa", modelData.value)
                        title: mqaRow.modelData.text
                        trailing: DIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: mqaRow.selected ? "radio_button_checked" : "radio_button_unchecked"
                            filled: mqaRow.selected
                            color: mqaRow.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                        }
                    }
                }
            }

            // --- Appearance ----------------------------------------------------------------
            Section { text: "Appearance" }
            SettingRow {
                first: true
                title: "Theme"
                detail: Theme.fromShell ? "Colours come from Dux Modular Shell." : "Dux Modular Shell isn't running: built-in colours."
                trailing: ConnectedButtonGroup {
                    buttonHeight: Ui.buttonHeightXS
                    value: Theme.preference
                    options: [{ text: "Shell", value: "shell" }, { text: "Light", value: "light" }, { text: "Dark", value: "dark" }]
                    onSelected: v => Theme.preference = v
                }
            }
            ToggleRow {
                title: "Show hover tooltips"
                detail: "Hover your mouse over a control to see its label and keyboard shortcut."
                checked: Ui.tooltips
                onToggled: on => Ui.setTooltips(on)
            }
            SettingRow {
                title: "Text size"
                trailing: ChoiceField {
                    anchors.verticalCenter: parent.verticalCenter
                    fieldWidth: 160
                    options: [{ value: "default", label: "Default" }, { value: "large", label: "Large" }, { value: "verylarge", label: "Very Large" }]
                    value: Ui.textSize
                    onChoose: v => Ui.setTextSize(v)
                }
            }
            ToggleRow {
                title: "Hide mouse pointer"
                detail: "Be careful, you won't be able to see the mouse pointer after turning this on. This feature is meant for touchscreens."
                checked: Tools.pointerHidden
                onToggled: on => { if (on) hidePointerAsk.open(); else Tools.pointerHidden = false; }
            }
            ConfirmDialog {
                id: hidePointerAsk
                heading: "Do you want to hide the mouse cursor?"
                message: "This will hide the mouse cursor when using Loom. This is only recommended for touch screen devices."
                confirmText: "OK"
                onConfirmed: Tools.pointerHidden = true
            }
            SettingRow {
                title: "Clear image cache"
                detail: "Erases Loom's cache on this device. This requires a restart to take effect."
                trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "delete_sweep"; text: "Clear"; onClicked: clearCacheAsk.open() }
            }
            DDialog {
                id: clearCacheAsk
                heading: "Clear local cache"
                StyledText { width: parent.width; text: "Loom must restart in order to clear the local cache."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                buttons: [
                    DButton { variant: "text"; text: "Restart later"; onClicked: { Tools.clearImageCache(); clearCacheAsk.close(); } },
                    DButton { variant: "filled"; text: "Restart now"; onClicked: { Tools.clearImageCache(); clearCacheAsk.close(); Tools.restart(); } }
                ]
            }
            SettingRow {
                last: true
                interactive: true
                title: "Keyboard shortcuts"
                detail: "Every shortcut Loom knows, like Roon's."
                onClicked: root.showShortcuts()
                trailing: DButton { variant: "tonal"; iconName: "keyboard"; text: "View"; buttonHeight: Ui.buttonHeightXS; onClicked: root.showShortcuts() }
            }

            // --- Lyrics --------------------------------------------------------------------
            Section { text: "Lyrics" }
            ToggleRow {
                first: true
                title: "Dux Modular Shell's lyrics engine"
                detail: Roon.dmsLyricsAvailable ? "Your DMS providers, in your order: " + Roon.dmsLyricsProviders.join(", ")
                                                : "Not found: DMS isn't running."
                checked: Roon.lyricsFromDms
                onToggled: on => Roon.lyricsFromDms = on
            }
            ToggleRow {
                last: true
                title: "Roon's lyrics"
                detail: "Used when DMS has nothing for a track."
                checked: Roon.lyricsRoonFallback
                onToggled: on => Roon.lyricsRoonFallback = on
            }

            // --- Desktop Integration (MPRIS) -----------------------------------------------
            Section { text: "Desktop Integration" }
            ToggleRow {
                first: true; last: true
                title: "MPRIS media controls"
                detail: Roon.mprisStatus.autoDisabled
                    ? "Auto-disabled because DMS Roon extension (org.mpris.MediaPlayer2.roon) is active."
                    : Roon.mprisStatus.active
                    ? "Active on D-Bus (org.mpris.MediaPlayer2.loom)."
                    : "Expose playback controls and metadata to desktop media applets and lockscreens."
                checked: Roon.mprisStatus.enabled !== undefined ? !!Roon.mprisStatus.enabled : true
                onToggled: on => Roon.setMprisEnabled(on)
            }

            // --- Roon Radio (Roon's General switch; prefs.radioNotifications is hide_radio_popup inverted) ---
            Section { text: "Roon Radio" }
            ToggleRow {
                first: true; last: true
                title: "Enable Roon Radio notifications"
                detail: "30 seconds before the next track starts, Roon Radio will let you know what's coming up."
                checked: Roon.prefs.radioNotifications !== false
                onToggled: on => Roon.setPref("radioNotifications", on)
            }

            }
        }
        Loader {
            active: root.built.indexOf("audio") >= 0
            visible: root.tab === "audio"
            width: parent.width
            sourceComponent: Column { id: audioCol; visible: root.tab === "audio"; width: parent.width; spacing: 2
            // --- Built-in Audio Output (RAAT) ----------------------------------------------
            Section { text: "Built-in Audio Output (RAAT)" }
            ToggleRow {
                first: true
                last: !Roon.raatEndpoint.compiled
                title: "Native RAAT endpoint"
                detail: !Roon.raatEndpoint.compiled
                    ? "Built without libraat-endpoint.so support."
                    : Roon.raatEndpoint.error
                    ? String(Roon.raatEndpoint.error)
                    : Roon.raatEndpoint.running
                    ? "Running as \"" + (Roon.raatEndpoint.effectiveName || "Loom") + "\" on port " + Roon.raatEndpoint.managerPort + (Roon.raatEndpoint.raatflectorServer ? " · RAATflector active" : "")
                    : "Expose this device as a Roon Ready audio output using libraat-endpoint.so."
                enabled: !!Roon.raatEndpoint.compiled
                checked: !!Roon.raatEndpoint.enabled
                onToggled: on => Roon.setRaatEndpointConfig({ enabled: on })
            }
            ChoiceRow {
                visible: !!Roon.raatEndpoint.compiled
                title: "Audio backend"
                detail: Roon.raatEndpoint.backend === "alsa"
                    ? "Direct ALSA hw: (bit-perfect PCM / DSD)."
                    : "PipeWire user-process mode (follows desktop default output + sinks)."
                value: Roon.raatEndpoint.backend || "pipewire"
                options: [
                    { value: "pipewire", text: "PipeWire" },
                    { value: "alsa", text: "ALSA" }
                ]
                onChosen: v => Roon.setRaatEndpointConfig({ backend: v })
            }
            SettingRow {
                visible: !!Roon.raatEndpoint.compiled
                interactive: true
                title: "Endpoint name"
                detail: Roon.raatEndpoint.effectiveName || "Loom"
                onClicked: dialogs.open("raatName")
                trailing: DButton { variant: "tonal"; iconName: "edit"; text: "Rename"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("raatName") }
            }
            SettingRow {
                visible: !!Roon.raatEndpoint.compiled && !!Roon.raatEndpoint.hasRaatflector
                last: true
                interactive: true
                title: "RAATflector (Tailscale / VPN)"
                detail: Roon.raatEndpoint.raatflectorServer
                    ? Roon.raatEndpoint.raatflectorServer + (Roon.raatEndpoint.raatflectorToken ? " (token set)" : "")
                    : "Disabled (LAN multicast only). Set a RAATflector server for playback over Tailscale."
                onClicked: dialogs.open("raatflector")
                trailing: DButton { variant: "tonal"; iconName: "vpn_lock"; text: "Configure"; buttonHeight: Ui.buttonHeightXS; onClicked: dialogs.open("raatflector") }
            }


            }
        }
        Loader {
            active: root.built.indexOf("general") >= 0
            visible: root.tab === "general"
            width: parent.width
            sourceComponent: Column { visible: root.tab === "general"; width: parent.width; spacing: 2
            // --- Artist pages: Essentials (docs: Share link and Essentials settings) -------------
            Section { text: "Artist pages" }
            ToggleRow {
                width: parent.width; first: true
                title: "Show Essentials on artist pages"; detail: "Roon's short clips picked for the artist."
                checked: essPrefs.showEssentials; onToggled: on => essPrefs.showEssentials = on
            }
            // Roon's Drops suggestions switch, shown only while the one above is on.
            ToggleRow {
                visible: essPrefs.showEssentials
                width: parent.width
                title: "Show Drops creation suggestions"; detail: "Points out tracks in your library that do not have Drops yet."
                checked: Roon.prefs.dropsCreationSuggestions !== false; onToggled: on => Roon.setPref("dropsCreationSuggestions", on)
            }
            SettingRow {
                last: true
                title: "Show Essentials for all artists"
                detail: hiddenEssentialsCount > 0 ? (hiddenEssentialsCount === 1 ? "1 artist has Essentials hidden." : hiddenEssentialsCount + " artists have Essentials hidden.") : "No artist has Essentials hidden."
                trailing: DButton {
                    buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "visibility"; text: "Show for all"
                    enabled: root.hiddenEssentialsCount > 0
                    onClicked: { Roon.showEssentialsForAllArtists(); Roon.loadEssentialsHiddenCount(); }
                }
            }

            // --- Library -------------------------------------------------------------------
            Section { text: "Library" }
            ToggleRow {
                first: true; last: true
                title: "Show playlists in the sidebar"
                checked: Roon.playlistsInRail; onToggled: on => Roon.playlistsInRail = on
            }

            }
        }
        Loader {
            active: root.built.indexOf("about") >= 0
            visible: root.tab === "about"
            width: parent.width
            sourceComponent: Column { id: aboutCol; visible: root.tab === "about"; width: parent.width; spacing: 2
            // --- About ---------------------------------------------------------------------
            Section { text: "About" }
            // Roon's Roon Server card (docs: Updates (Roon Server)): version, status line, Check for updates,
            // Update (download, install, relaunch the Core), Relaunch, progress, change log.
            SettingRow {
                id: serverCard
                readonly property var up: Roon.updates || ({})
                readonly property string st: up.status || ""
                readonly property bool busy: st === "checking" || st === "downloading" || st === "installing"
                readonly property bool known: up.supported !== undefined
                first: true
                title: "Roon Server" + (up.current ? " " + up.current : "")
                // Roon's own status lines (settings_about.broo); a state Roon has no line for shows nothing.
                detail: {
                    if (!known || up.supported === false || up.disabled) return "";
                    switch (st) {
                    case "upToDate": return "You have the latest version installed.";
                    case "checking": return "Checking for an update...";
                    case "available": return "An update is ready to be downloaded.";
                    case "downloading": return "Downloading..." + (up.progress ? " " + Math.round(up.progress) + "%" : "");
                    case "installing": return "Installing...";
                    case "pending": return "An update is awaiting relaunch.";
                    case "error": return "There was an error checking for an update.";
                    default: return "";
                    }
                }
                detailColor: st === "error" && !up.disabled ? Theme.error : Theme.onSurfaceVariant
                trailing: [
                    DButton {
                        visible: serverCard.up.hasChangeLog === true && !Ui.compact
                        anchors.verticalCenter: parent.verticalCenter
                        buttonHeight: Ui.buttonHeightXS; variant: "text"; text: "Read change log"
                        onClicked: { Roon.muse("updatesChangeLog"); changeLogDlg.open(); }
                    },
                    DButton {
                        visible: serverCard.st === "available"
                        anchors.verticalCenter: parent.verticalCenter
                        buttonHeight: Ui.buttonHeightXS; variant: "filled"; text: "Click here to install"
                        onClicked: Roon.muse("updatesInstall")
                    },
                    DButton {
                        visible: serverCard.st === "pending"
                        anchors.verticalCenter: parent.verticalCenter
                        buttonHeight: Ui.buttonHeightXS; variant: "filled"; text: "Click here to relaunch"
                        onClicked: Roon.muse("updatesRelaunch")
                    },
                    DButton {
                        anchors.verticalCenter: parent.verticalCenter
                        buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "Check for updates"
                        enabled: serverCard.known && serverCard.up.supported !== false && !serverCard.up.disabled && !serverCard.busy
                        onClicked: Roon.muse("updatesCheck")
                    }
                ]
            }
            // Compact windows: the change log link takes its own line so the card's buttons fit.
            ListRow {
                visible: Ui.compact && serverCard.up.hasChangeLog === true
                interactive: false
                width: parent.width
                height: visible ? 48 : 0
                DButton {
                    anchors.verticalCenter: parent.verticalCenter
                    buttonHeight: Ui.buttonHeightXS; variant: "text"; text: "Read change log"
                    onClicked: { Roon.muse("updatesChangeLog"); changeLogDlg.open(); }
                }
            }
            // Download / install progress: a percentage while Roon reports one, a full bar while it does not.
            ListRow {
                readonly property bool shown: serverCard.st === "downloading" || serverCard.st === "installing"
                visible: shown
                interactive: false
                width: parent.width
                height: shown ? 24 : 0
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width; height: 4; radius: 2
                    color: Theme.surfaceContainerHighest
                    Rectangle {
                        height: parent.height; radius: 2
                        color: Theme.primary
                        width: serverCard.st === "installing" || serverCard.up.progress === null || serverCard.up.progress === undefined
                               ? parent.width : parent.width * Math.max(0, Math.min(100, serverCard.up.progress)) / 100
                        Behavior on width { NumberAnimation { duration: Ui.defaultEffects } }
                    }
                }
            }
            // Roon's About > update mode: three radio rows, no header (about_update_auto_all / auto_bugfix / ask_always).
            Repeater {
                model: (root.setup.update || ({})).supported ? [
                    { value: "AutoAlways", text: "Automatically install all updates" },
                    { value: "AutoCompatible", text: "Automatically install bugfix and other minor updates" },
                    { value: "AskAlways", text: "Ask before downloading any updates" }] : []
                delegate: ListRow {
                    required property var modelData
                    width: parent.width
                    // a label too long for a phone's row wraps onto a second line instead of losing its end
                    height: Math.max(56, updLabel.implicitHeight + Ui.spacingM * 2)
                    readonly property bool on: root.setup.update.mode === modelData.value
                    onClicked: Roon.muse("coreSetUpdateMode", { mode: modelData.value })
                    DIcon { id: radio; anchors.verticalCenter: parent.verticalCenter; name: parent.on ? "radio_button_checked" : "radio_button_unchecked"; color: parent.on ? Theme.primary : Theme.onSurfaceVariant }
                    StyledText { id: updLabel; anchors.left: radio.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: modelData.text; font.pixelSize: Ui.fontSizeLarge; wrapMode: Text.WordWrap; maximumLineCount: 2 }
                }
            }
            DDialog {
                id: changeLogDlg
                dialogWidth: 560
                readonly property string log: serverCard.up.changeLog || ""
                LoadingState { compact: true; visible: changeLogDlg.log === ""; width: parent.width }
                StyledText {
                    visible: changeLogDlg.log !== ""
                    width: parent.width
                    text: changeLogDlg.log
                    wrapMode: Text.Wrap; elide: Text.ElideNone
                }
                buttons: [ DButton { variant: "text"; text: "Close"; onClicked: changeLogDlg.close() } ]
            }
            AboutExtras { width: parent.width }
            Section { text: "Loom" }
            SettingRow {
                first: true
                last: true
                title: "Loom " + Qt.application.version
                detail: "A native Roon remote for Linux, by Noa Himesaka. Not made by or affiliated with Roon Labs.\n\n"
                      + "Protocol notes from roon-api-reverse-engineering (MIT), deep-roon-mcp (Apache-2.0) and rust-roon-api (MIT). "
                      + "Built-in audio output by raat-endpoint (GPL-3.0-or-later). "
                      + "Looks follow Dux Modular Shell (MIT) and Material 3 Expressive.\n\n"
                      + "App icon: Lucide Spool (ISC). Icons: Material Symbols (Apache-2.0). Font: DM Serif Display (OFL).\n\n"
                      + "Licensed GPL-3.0-or-later. Source: github.com/noas-slopware/loom"
            }
            }   // aboutCol
        }
        }   // generalCol
        Loader {
            id: playActionsLoader
            active: root.built.indexOf("playactions") >= 0
            visible: root.tab === "playactions"
            width: parent.width
            sourceComponent: PlayActionsPane { id: playActionsPane; visible: root.tab === "playactions"; width: parent.width }
        }
        Loader {
            active: root.built.indexOf("shortcuts") >= 0
            visible: root.tab === "shortcuts"
            width: parent.width
            sourceComponent: ShortcutsPane { visible: root.tab === "shortcuts"; width: parent.width }
        }

        // Roon's Settings > Audio (pages/AudioSettings.qml).
        Loader {
            active: root.built.indexOf("audio") >= 0
            visible: root.tab === "audio"
            width: parent.width
            sourceComponent: AudioSettings { visible: root.tab === "audio"; width: parent.width; onZoneRenameRequested: (oid, zoneName) => dialogs.renameZone(oid, zoneName) }
        }

        // ================================ Setup ================================================
        Loader {
            active: root.built.indexOf("setup") >= 0
            visible: root.tab === "setup"
            width: parent.width
            sourceComponent: Column {
                id: setupCol
                visible: root.tab === "setup"
                width: parent.width
                spacing: 2
                Note { visible: !root.setup.name && !root.serverInfo.name; text: "Roon Server settings appear once Loom is connected to your Roon Core." }
                Section { text: "Setup" }
                SettingRow {
                    first: true
                    title: "Roon Server name"
                    detail: root.serverInfo.nameDefault ? "Default: " + root.serverInfo.nameDefault : ""
                    trailing: [
                        DTextField {
                            id: setupName
                            width: 220
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.setup.name || ""
                            onAccepted: if (text.trim() !== "" && text.trim() !== (root.setup.name || "")) Roon.muse("coreSetMachineName", { name: text.trim() })
                        },
                        DButton {
                            buttonHeight: Ui.buttonHeightXS
                            variant: "tonal"
                            text: "Save"
                            enabled: setupName.text.trim() !== "" && setupName.text.trim() !== (root.setup.name || "")
                            onClicked: Roon.muse("coreSetMachineName", { name: setupName.text.trim() })
                        }
                    ]
                }
                ToggleRow {
                    readonly property var sq: root.setup.squeezebox || ({})
                    visible: !!sq.supported
                    title: "Enable Squeezebox support"
                    detail: sq.activity || ""
                    checked: !!sq.enabled
                    onToggled: on => Roon.muse("coreSetEnableSqueezebox", { on: on })
                }
                ToggleRow {
                    readonly property var rm: root.setup.remotes || ({})
                    visible: !!rm.supported
                    title: "Accept connections from remotes"
                    detail: "Remotes like Loom connect to your Roon Server this way."
                    checked: !!rm.enabled
                    onToggled: on => { if (on) Roon.muse("coreSetEnableServer", { on: true }); else remotesConfirm.open(); }
                }
                SettingRow {
                    readonly property var sc: root.setup.songcast || ({})
                    visible: !!sc.supported
                    title: "Subnet for Linn streaming"
                    trailing: ChoiceField {
                        anchors.verticalCenter: parent.verticalCenter
                        fieldWidth: 220
                        options: ((root.setup.songcast || ({})).subnets || []).map(x => ({ value: x, label: x }))
                        value: (root.setup.songcast || ({})).subnet
                        onChoose: v => Roon.muse("coreSetSongcastSubnet", { subnet: v })
                    }
                }
                SettingRow {
                    readonly property var hq: root.setup.hqplayer || ({})
                    visible: !!hq.supported
                    last: true
                    title: "HQPlayer"
                    detail: "HQPlayer is an upsampling multichannel audio player for Windows, Linux, and macOS"
                    trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "add"; text: "Add HQPlayer"; onClicked: hqDlg.ask("localhost") }
                }
                // Roon's "Find Roon OS" (dialog_configure_roonos).
                SettingRow {
                    first: true; last: true
                    interactive: true
                    title: "Roon OS"
                    detail: "Find Nucleus and Roon OS devices on your network."
                    onClicked: roonOsDlg.begin()
                    trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "search"; text: "Find Roon OS"; onClicked: roonOsDlg.begin() }
                }
                RoonOsDialog { id: roonOsDlg }
            }
        }

        // ================================ Roon ARC =============================================
        Loader {
            active: root.built.indexOf("arc") >= 0
            visible: root.tab === "arc"
            width: parent.width
            sourceComponent: Column {
                id: arcCol
                visible: root.tab === "arc"
                width: parent.width
                spacing: 2
                Note { visible: !root.arc.supported; text: "Roon ARC isn't available on this Roon Server." }
                Section { text: "Roon ARC" }
                Note { text: "Roon ARC reaches your Roon Server from outside your home." }
                // Roon's status block: Testing... / Ready / Not ready, its sub-line and the detail sentence for the state.
                SettingRow {
                    id: arcStatus
                    first: true
                    readonly property bool testing: !!root.arc.testing
                    title: testing ? "Testing..." : root.arc.ready ? "Ready" : "Not ready"
                    detail: testing ? "Checking accessibility of Roon Server"
                          : root.arc.ready ? "Roon ARC can securely access your Roon Server"
                          : "Roon ARC will not be able to access your Roon Server"
                    alertText: testing ? "" : root.arc.ready ? "" : root.arc.status === "ManualPortInUse" ? "Port " + root.arc.port + " is already in use. Either change the listening port or close any applications which may be using this port."
                          : root.arc.status === "NoInternet" ? "Unable to test Roon ARC access. Check your Internet connection"
                          : "Roon ARC was unable to securely access your Roon Server"
                    trailing: [
                        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 12; height: 12; radius: 6; color: arcStatus.testing ? Theme.tertiary : root.arc.ready ? "#3FB950" : Theme.error },
                        DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "refresh"; text: "Perform Connectivity Test"; enabled: !arcStatus.testing; onClicked: Roon.muse("arcTestConnectivity") }
                    ]
                }
                SettingRow {
                    visible: !!root.arc.ready && !arcStatus.testing
                    title: "Your Roon Server was automatically configured and has been confirmed to be securely accessible by Roon ARC."
                }
                SettingRow {
                    visible: !root.arc.ready && !arcStatus.testing && !root.arc.upnp
                    title: "Please ensure UPnP is enabled on all routers so Roon can automatically configure your network for ARC"
                }
                // Roon's four Tailscale sentences.
                SettingRow {
                    readonly property string ts: root.arc.tailscale || "Unknown"
                    visible: ts !== "Unknown" && (ts !== "Ok" || !root.arc.ready)
                    title: "Tailscale remote access"
                    detail: ts === "NeedsLogin" ? "Tailscale is not signed in, so remote access is unavailable through that method. Sign in from the Roon OS web configuration page on this device to connect to ARC using Tailscale."
                          : ts === "Down" ? "Tailscale appears to be offline, so remote access is currently unavailable."
                          : ts === "Ok" ? "Roon ARC could not confirm access through port forwarding, but Tailscale is connected and can provide remote access to this server."
                          : "Tailscale is reporting a problem, so remote access may be impaired."
                }
                SettingRow {
                    visible: !root.arc.ready && !!root.arc.reason
                    title: "Diagnostics data for Roon Support"
                    trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "text"; iconName: "content_copy"; text: "Copy"; onClicked: { clip.copy(root.arc.reason); arcCopied.open(); } }
                }
                Rectangle {
                    visible: !root.arc.ready && !!root.arc.reason
                    width: parent.width
                    height: reasonText.implicitHeight + Ui.spacingM * 2
                    radius: Theme.radius("s")
                    color: Theme.surfaceContainerHighest
                    StyledText { id: reasonText; x: Ui.spacingM; y: Ui.spacingM; width: parent.width - Ui.spacingM * 2; text: root.arc.reason || ""; font.family: "monospace"; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
                }
                // Listening port: Roon's "Port" field (error style on ManualPortInUse) and "Reset" (back to automatic).
                SettingRow {
                    title: "Listening port"
                    detail: "Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server."
                    trailing: [
                        StyledText { anchors.verticalCenter: parent.verticalCenter; text: "Port"; color: Theme.onSurfaceVariant },
                        DTextField {
                            id: portField
                            anchors.verticalCenter: parent.verticalCenter
                            width: 96
                            horizontalAlignment: TextInput.AlignHCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                            error: root.arc.status === "ManualPortInUse"
                            text: root.arc.port === null || root.arc.port === undefined ? "" : String(root.arc.port)
                            placeholder: "Auto"
                            onAccepted: { const t = text.trim(); Roon.muse("arcSetPort", { port: t === "" ? null : parseInt(t) }); }
                        },
                        DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "text"; text: "Reset"; onClicked: Roon.muse("arcSetPort", { port: null }) }
                    ]
                }
                SettingRow {
                    last: !arcAdvanced.shown
                    interactive: true
                    title: "Roon Server IP"
                    detail: root.arc.localIp || root.serverInfo.ipAddress || ""
                    onClicked: arcAdvanced.shown = !arcAdvanced.shown
                    trailing: [
                        DButton { id: arcAdvanced; property bool shown: false; anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: shown ? "Hide Advanced" : "Show Advanced"; onClicked: shown = !shown }
                    ]
                }
                Section { visible: arcAdvanced.shown; text: "Roon Server information" }
                Repeater {
                    model: arcAdvanced.shown ? [
                        { t: "Hostname", v: root.serverInfo.coreName || root.serverInfo.name },
                        { t: "MAC Address", v: root.arc.mac },
                        { t: "IPv6 Address", v: root.arc.externalIpv6 },
                        { t: "IPv4 Address", v: root.arc.localIp || root.serverInfo.ipAddress }
                    ] : []
                    delegate: SettingRow {
                        id: infoRow
                        required property var modelData
                        required property int index
                        first: index === 0
                        last: index === 3
                        title: modelData.t
                        detail: modelData.v || ""
                        trailing: DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "content_copy"; tooltip: "Copy"; enabled: !!infoRow.modelData.v; onClicked: clip.copy(infoRow.modelData.v) }
                    }
                }
                ClipboardHelper { id: clip }
                DDialog {
                    id: arcCopied
                    heading: "Diagnostics data"
                    StyledText { text: "Copied to clipboard" }
                    buttons: [ DButton { variant: "text"; text: "OK"; onClicked: arcCopied.close() } ]
                }
            }
        }

        // ================================ Backups ==============================================
        Loader {
            id: backupsLoader
            active: root.built.indexOf("backups") >= 0
            visible: root.tab === "backups"
            width: parent.width
            sourceComponent: BackupsPane {
                id: backupsPane
                visible: root.tab === "backups"
                width: parent.width
                picker: storageDlg
            }
        }

        // ================================ Library ==============================================
        Loader {
            active: root.built.indexOf("library") >= 0
            visible: root.tab === "library"
            width: parent.width
            sourceComponent: Column {
                id: libraryCol
                visible: root.tab === "library"
                width: parent.width
                spacing: 2
                Section { text: "Library maintenance" }
                SettingRow {
                    first: true
                    title: (root.counts.available || 0) + " of " + (root.counts.total || 0) + " files available"
                }
                SettingRow {
                    visible: (root.counts.deleted || 0) > 0
                    title: root.counts.deleted === 1 ? "Clean up 1 deleted file" : "Clean up " + root.counts.deleted + " deleted files"
                    detail: "These files have been deleted via Loom, from the filesystem, or removed from a streaming service."
                }
                SettingRow {
                    visible: (root.counts.unconfigured || 0) > 0
                    title: root.counts.unconfigured === 1 ? "Clean up 1 file that is not Associated with a storage location" : "Clean up " + root.counts.unconfigured + " files that are not Associated with a storage location"
                    detail: "These files are unavailable because the storage location that they were Associated with no longer exists."
                }
                SettingRow {
                    visible: (root.counts.disabled || 0) > 0
                    title: root.counts.disabled === 1 ? "Clean up 1 file that is Associated with a disabled Storage location" : "Clean up " + root.counts.disabled + " files that are Associated with disabled Storage locations"
                    detail: "These files are unavailable because the storage location or account that they were associated is disabled."
                }
                SettingRow {
                    last: true
                    title: "Clean up stale data in your library database."
                    trailing: DButton {
                        buttonHeight: Ui.buttonHeightXS
                        variant: "filled"
                        iconName: "cleaning_services"
                        text: "Clean up library"
                        enabled: (root.counts.deleted || 0) + (root.counts.unconfigured || 0) + (root.counts.disabled || 0) > 0
                        onClicked: cleanConfirm.open()
                    }
                }
                Section { text: "Skipped files" }
                SettingRow {
                    first: true
                    last: true
                    interactive: true
                    title: "Skipped files"
                    detail: "See a list of files that Roon skipped while importing."
                    onClicked: root.lazy(skippedLoader).begin()
                    trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "list"; text: "View"; onClicked: root.lazy(skippedLoader).begin() }
                }
                Section { text: "Audio analysis" }
                // Roon: with background-work scheduling the speed row becomes "Background Audio Analysis" (Scheduled /
                // Unscheduled, dialog_audio_analysis_mode); Off and Fast ask first (LibraryDialogs.qml).
                SettingRow {
                    first: true
                    // The Core schedules background work: Roon's mode row replaces the speed row.
                    visible: !!root.analysis.supported && root.analysis.scheduleStart !== undefined
                    interactive: true
                    title: "Background Audio Analysis"
                    detail: "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays."
                    onClicked: libDlgs.openMode()
                    trailing: [
                        StyledText { anchors.verticalCenter: parent.verticalCenter; text: root.analysis.speed === "Scheduled" ? "Scheduled" : "Unscheduled"; color: Theme.onSurfaceVariant },
                        DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "Change"; onClicked: libDlgs.openMode() }
                    ]
                }
                SettingRow {
                    visible: !!root.analysis.supported && root.analysis.scheduleStart === undefined
                    first: true
                    title: "Background audio analysis speed"
                    detail: "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays."
                    trailing: ChoiceField {
                        anchors.verticalCenter: parent.verticalCenter
                        fieldWidth: 170
                        options: libDlgs.speedOptions
                        value: root.analysis.speed === "Fast" ? "Fast:" + (root.analysis.parallel || 1) : root.analysis.speed
                        onChoose: v => String(v).startsWith("Fast:") ? libDlgs.chooseSpeed("Fast", parseInt(String(v).slice(5))) : libDlgs.chooseSpeed(v)
                    }
                }
                SettingRow {
                    visible: !!root.analysis.supported
                    interactive: true
                    title: "Background Work"
                    // settings_library.broo:181-189: the schedule line, the progress while it works inside the window, "Paused until"
                    // outside it, and the stale warning after 7 days without a successful run.
                    detail: "Schedule library metadata updates and system maintenance\n" + libDlgs.scheduleText() + (root.analysis.scheduleDisabled ? "" : ".")
                        + (root.analysis.working && root.analysis.speed === "Scheduled" ? (root.analysis.withinWindow ? "\n" + (root.analysis.completedItems || 0) + "/" + (root.analysis.totalItems || 0) : "\n" + (root.analysis.pausedUntilText || "")) : "")
                        + (root.analysis.stale ? "\nBackground work hasn't run in 7+ days! Consider adjusting your schedule." : "")
                    onClicked: libDlgs.openSchedule()
                    trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "schedule"; text: "Edit"; onClicked: libDlgs.openSchedule() }
                }
                SettingRow {
                    visible: !!root.analysis.supported && !!root.analysis.onDemandSupported
                    last: true
                    title: "On-demand audio analysis speed"
                    detail: "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand."
                    trailing: ChoiceField {
                        anchors.verticalCenter: parent.verticalCenter
                        fieldWidth: 140
                        options: [{ value: "Off", label: "Off" }, { value: "Normal", label: "Throttled" }, { value: "Fast", label: "Fast" }]
                        value: root.analysis.onDemand === true ? "Fast" : root.analysis.onDemand === false ? "Off" : root.analysis.onDemand
                        onChoose: v => libDlgs.chooseOnDemand(v)
                    }
                }
                // Roon's Library rows that open their own pages.
                Section { text: "Library" }
                SettingRow {
                    first: true
                    visible: !root.lmSupported || !!root.lmSupported.performers
                    interactive: true
                    title: "Un-merge artists"
                    detail: "This allows you to un-merge artists previously merged via editing."
                    onClicked: libDlgs.openUnmerge("artist")
                    trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "View"; onClicked: libDlgs.openUnmerge("artist") }
                }
                SettingRow {
                    visible: !root.lmSupported || !!root.lmSupported.works
                    interactive: true
                    title: "Un-merge compositions"
                    detail: "This allows you to un-merge works previously merged via editing."
                    onClicked: libDlgs.openUnmerge("work")
                    trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "View"; onClicked: libDlgs.openUnmerge("work") }
                }
                SettingRow {
                    visible: !root.lmSupported || !!root.lmSupported.genres
                    last: true
                    interactive: true
                    title: "Genre mappings"
                    detail: (root.maint.import && root.maint.import.UseLocalGenres === false) ? "In order to use this feature, \"Use genres from file tags\" must be enabled in import settings." : "Map genres embedded in your music files to genres within Loom."
                    onClicked: libDlgs.openGenres()
                    trailing: DButton { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "Edit"; onClicked: libDlgs.openGenres() }
                }
                Section { text: "Import settings" }
                SettingRow {
                    first: true
                    last: true
                    interactive: true
                    title: "Import settings"
                    detail: "Settings relating to how your music files are imported into Loom."
                    onClicked: root.lazy(importLoader).open()
                    trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "tune"; text: "Edit"; onClicked: root.lazy(importLoader).open() }
                }
            }
        }

        // ================================ Displays =============================================
        Loader {
            active: root.built.indexOf("displays") >= 0
            visible: root.tab === "displays"
            width: parent.width
            sourceComponent: Column {
                id: displaysCol
                visible: root.tab === "displays"
                width: parent.width
                spacing: 2
                Section { text: "Displays" }
                Note { text: "Send now playing from " + (Roon.currentZone.name || "the selected zone") + " to a display." }
                // Roon's Settings > Displays rows, each with menu_display_settings: "Rename display", "Disable display" /
                // "Enable display", "Enable lyrics" (checked while lyrics are on).
                StyledText { visible: (Roon.displays || []).length === 0; width: parent.width; text: "No available displays."; color: Theme.onSurfaceVariant }
                Repeater {
                    id: dispRep
                    model: Roon.displays || []
                    delegate: SettingRow {
                        id: dispRow
                        required property var modelData
                        required property int index
                        first: index === 0
                        last: index === dispRep.count - 1
                        title: modelData.name
                        detail: modelData.type + (modelData.supportsEnabled && !modelData.enabled ? " · Disabled" : "")
                        trailing: DIconButton {
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "more_vert"; tooltip: "More"
                            onClicked: dispMenu.open()
                            DMenu {
                                id: dispMenu
                                y: parent.height + 2; x: parent.width - width
                                items: {
                                    const d = dispRow.modelData, m = [{ text: "Rename display", icon: "edit", action: "rename" }];
                                    if (d.supportsEnabled) m.push({ text: d.enabled ? "Disable display" : "Enable display", icon: d.enabled ? "block" : "check_circle", action: "enable" });
                                    if (d.supportsLyrics) m.push({ text: "Enable lyrics", icon: "lyrics", action: "lyrics", checked: !!d.lyrics });
                                    return m;
                                }
                                onTriggered: a => {
                                    const d = dispRow.modelData;
                                    if (a === "rename") { dispRename.oid = d.oid; dispRename.ask(d.name); }
                                    else if (a === "enable") Roon.setDisplayEnabled(d.oid, !d.enabled);
                                    else Roon.setDisplayLyrics(d.oid, !d.lyrics);
                                }
                            }
                        }
                    }
                }
                TextPrompt { id: dispRename; property string oid; heading: "Rename display"; label: "Display name"; confirmText: "Save"; onAccepted: text => Roon.renameDisplay(oid, text) }
                Section { visible: Roon.webDisplayUrl !== ""; text: "Web display" }
                Note {
                    visible: Roon.webDisplayUrl !== ""
                    text: "Launch a Roon web display in a supported browser."
                }
                SettingRow {
                    visible: Roon.webDisplayUrl !== ""
                    first: true; last: true
                    title: "Web display URL"
                    detail: Roon.webDisplayUrl
                    trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "content_copy"; text: "Copy link"; onClicked: { webClip.copy(Roon.webDisplayUrl); webCopied.open(); } }
                }
                ClipboardHelper { id: webClip }
                DDialog {
                    id: webCopied
                    heading: "URL"
                    StyledText { text: "Copied to clipboard" }
                    buttons: [ DButton { variant: "text"; text: "OK"; onClicked: webCopied.close() } ]
                }
            }
        }

        // ================================ Services =============================================
        Loader {
            active: root.built.indexOf("services") >= 0
            visible: root.tab === "services"
            width: parent.width
            sourceComponent: Column {
                id: servicesCol
                visible: root.tab === "services"
                width: parent.width
                spacing: 2
                // Roon's two lists: services on the server, then the selected profile's (Last.fm, ListenBrainz).
                Repeater {
                    model: [{ to: "server", head: "Connected to your server" }, { to: "profile", head: "Connected to your profile" }]
                    delegate: Column {
                        id: grp
                        required property var modelData
                        readonly property var rows: (Roon.serviceLogins || []).filter(s => (s.connectedTo || (s.id === "lastfm" || s.id === "listenbrainz" ? "profile" : "server")) === grp.modelData.to)
                        visible: rows.length > 0
                        width: servicesCol.width
                        spacing: 2
                        Section { text: grp.modelData.head + (grp.modelData.to === "profile" && grp.rows.length && grp.rows[0].profileName ? ": " + grp.rows[0].profileName : "") }
                        Repeater {
                            model: grp.rows
                            delegate: SettingRow {
                                id: loginRow
                                required property var modelData
                                required property int index
                                readonly property bool hasOptions: modelData.status === "LoginSucceeded" && ((modelData.streamingQuality && modelData.streamingQuality.supported) || (modelData.librarySync && modelData.librarySync.supported) || modelData.scrobbleRadio !== undefined)
                                first: index === 0
                                last: index === grp.rows.length - 1
                                interactive: hasOptions
                                onClicked: if (hasOptions) serviceDlg.openFor(modelData.id)
                                title: modelData.name
                                detail: [modelData.username, modelData.upgradeText].filter(x => !!x).join("\n")
                                trailing: [
                                    Rectangle {
                                        anchors.verticalCenter: parent.verticalCenter
                                        height: 28
                                        width: loginText.implicitWidth + Ui.spacingM * 2
                                        radius: Theme.radius("s")
                                        color: loginRow.modelData.signedIn ? Theme.secondaryContainer : loginRow.modelData.status === "LoginFailed" || loginRow.modelData.status === "Suspended" || loginRow.modelData.status === "AttemptExpired" || loginRow.modelData.status === "InvalidSubscription" ? Theme.errorContainer : Theme.surfaceContainerHighest
                                        StyledText {
                                            id: loginText
                                            anchors.centerIn: parent
                                            font.pixelSize: Ui.fontSizeSmall
                                            font.weight: Ui.fontWeightMedium
                                            text: loginRow.modelData.statusText || loginRow.modelData.status
                                            color: loginRow.modelData.signedIn ? Theme.onSecondaryContainer : parent.color === Theme.errorContainer ? Theme.onErrorContainer : Theme.onSurfaceVariant
                                        }
                                    },
                                    DIconButton { visible: loginRow.hasOptions; anchors.verticalCenter: parent.verticalCenter; icon: "tune"; tooltip: "Settings"; onClicked: serviceDlg.openFor(loginRow.modelData.id) }
                                ]
                            }
                        }
                    }
                }
                // The account dialog's rows that are not sign-in: streaming quality, library sync, scrobbling Live Radio.
                DDialog {
                    id: serviceDlg
                    property string sid: ""
                    readonly property var s: (Roon.serviceLogins || []).find(x => x.id === sid) || ({})
                    readonly property var q: s.streamingQuality || ({})
                    readonly property var sync: s.librarySync || ({})
                    function openFor(id) { sid = id; open(); }
                    heading: s.name || ""
                    StyledText { visible: !!serviceDlg.s.username; text: serviceDlg.s.username || ""; color: Theme.onSurfaceVariant }
                    Column {
                        visible: !!serviceDlg.sync.supported
                        width: parent.width
                        spacing: Ui.spacingXS
                        StyledText { text: "Last library sync"; font.weight: Ui.fontWeightMedium }
                        StyledText { text: serviceDlg.sync.syncing ? "Syncing library now" : serviceDlg.sync.lastSyncMs > 0 ? new Date(serviceDlg.sync.lastSyncMs).toLocaleString(Qt.locale(), Locale.ShortFormat) : (serviceDlg.sync.text || ""); color: Theme.onSurfaceVariant }
                        LinkText { visible: !serviceDlg.sync.syncing; text: "Sync library now"; color: Theme.primary; onActivated: Roon.muse("serviceSyncLibrary", { id: serviceDlg.sid }) }
                    }
                    Column {
                        visible: serviceDlg.q.supported !== undefined && serviceDlg.s.id !== "lastfm" && serviceDlg.s.id !== "listenbrainz"
                        width: parent.width
                        spacing: Ui.spacingXS
                        StyledText { text: "Streaming quality"; font.weight: Ui.fontWeightMedium }
                        StyledText { visible: (serviceDlg.q.options || []).length === 0; text: serviceDlg.q.emptyText || "No stream formats available"; color: Theme.onSurfaceVariant }
                        ChoiceField { visible: (serviceDlg.q.options || []).length > 0; fieldWidth: Math.min(320, parent.width); options: serviceDlg.q.options || []; value: serviceDlg.q.value; onChoose: v => Roon.muse("serviceSetStreamQuality", { id: serviceDlg.sid, value: v }) }
                    }
                    DCheck {
                        visible: serviceDlg.s.scrobbleRadio !== undefined
                        width: parent.width
                        text: "Scrobble tracks from Live Radio"
                        checked: !!serviceDlg.s.scrobbleRadio
                        onToggled: on => Roon.muse("profileScrobbleRadio", { service: serviceDlg.sid, on: on })
                    }
                    buttons: [ DButton { variant: "text"; text: "Done"; onClicked: serviceDlg.close() } ]
                }
            }
        }
    }
}
