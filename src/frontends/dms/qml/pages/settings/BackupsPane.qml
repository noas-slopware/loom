import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Settings > Backups (backup.broo): the warning without schedules, "Scheduled backups" (dialog_automatic_backups
// with a ⋮ per schedule: Force backup now, Edit, Clean/restore; "Add"), dialog_edit_backup (period, start time,
// backups kept, location; Delete -> dialog_remove_backup_destination), "Find backups" and the backup list
// (dialog_backups_restore_items: Restore, Delete, each confirmed), the delete progress (dialog_delete_backup),
// the restore window (win_backup_restore) and the "Snapshotting databases" window (win_backup_in_progress).
// `picker` is the Settings page's StorageDialog: its Core folder chooser picks backup folders.
Column {
    id: root
    property var picker
    readonly property var b: Roon.backups || ({})
    readonly property var schedules: b.schedules || []
    spacing: 2
    property string pickFor: ""        // "manual" | "schedule" | "find"
    property string findLocation: ""

    function when(ms) { return ms > 0 ? new Date(ms).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""; }
    // Roon's dates in the backup list: year first.
    function ymd(ms) { if (!(ms > 0)) return ""; const d = new Date(ms); return Qt.formatDateTime(d, "yyyy-MM-dd hh:mm"); }
    function hourText(h) { const hh = h % 12 === 0 ? 12 : h % 12; return hh + (h < 12 ? " AM" : " PM"); }
    function timeText(sec) { const h = Math.floor(sec / 3600) % 24, m = Math.floor(sec % 3600 / 60); const hh = h % 12 === 0 ? 12 : h % 12; return hh + ":" + (m < 10 ? "0" : "") + m + (h < 12 ? " AM" : " PM"); }
    function days(sec) { const d = Math.max(1, Math.round(sec / 86400)); return d === 1 ? "1 day" : d + " days"; }
    // Roon's status texts (backup_status_immediate).
    readonly property var stateTexts: ({ Preparing: "Preparing", Cancelling: "Cancelling", Restarting: "Unstalling after network issues", CleaningUp: "Cleaning up",
                                        RemovingOldBackups: "Removing old backups", RemovingOld: "Removing old backups", NetworkDelayed: "Stalled due to network issues",
                                        Completed: "Completed", Installing: "Installing" })
    readonly property var errorTexts: ({ Unauthorized: "Unable to create backup directory", MusicPlaying: "Roon cannot start a backup while music is playing",
                                        AlreadyInProgress: "Another backup has already started", NotFound: "Cannot find the backup directory",
                                        NetworkError: "Unable to connect, please check your internet connection", NetworkTimeout: "Unable to connect, please check your internet connection",
                                        NotAvailable: "Backup directory not available", QuotaExceeded: "Selected drive is full", UnexpectedError: "Error backing up database" })
    function progress(st) {
        if (!st || !st.state || st.state === "Idle" || st.state === "None") return "";
        if (st.state === "Copying" || st.state === "Transferring") return Math.round(st.percent || 0) + "%";
        return stateTexts[st.state] || st.state;
    }
    function statusLines(st) {
        if (!st) return [];
        const out = [];
        const p = progress(st);
        if (p !== "") out.push({ text: p });
        if (st.lastFailedMs > 0 && st.lastFailedMs >= (st.lastSuccessMs || 0))
            out.push({ text: "Backup failed at " + when(st.lastFailedMs) + (st.lastFailedError ? " / " + (errorTexts[st.lastFailedError] || st.lastFailedError) : ""), alert: true });
        else if (st.lastSuccessMs > 0)
            out.push({ text: "Last successful backup at " + when(st.lastSuccessMs) });
        if (st.retentionStalled)
            out.push({ text: "Old backups are no longer being removed from this destination. Check that Roon can read and write every file there.", alert: true });
        return out;
    }
    readonly property bool immediateRunning: { const s = b.immediate ? b.immediate.state : ""; return !!s && ["Preparing", "Copying", "Transferring"].indexOf(s) >= 0; }
    function picked(entry, path) {
        if (pickFor === "schedule") { editDlg.location = entry; editDlg.locationPath = path; }
        else if (pickFor === "find") { findLocation = entry; Roon.muse("backupsFind", { location: entry }); listDlg.open(); }
        else { manualConfirm.entry = entry; manualConfirm.open(); }
        pickFor = "";
    }
    function openSchedules() { schedDlg.open(); }
    // Screenshot hooks (SettingsPage.openDialog "backup..."): the dialogs with the snapshot's data.
    function hook(h) {
        if (h === "backuplist") { findLocation = b.itemsFor || ""; listDlg.open(); }
        else if (h === "backupconfirm") manualConfirm.open();
        else if (h === "backupschedules") schedDlg.open();
        else if (h === "backupedit" && schedules.length) editDlg.edit(schedules[0]);
        else if (h === "backupadd") editDlg.add();
        else if (h === "backupremove" && schedules.length) { editDlg.edit(schedules[0]); removeConfirm.open(); }
        else if (h === "backuprestore" && (b.items || []).length) { findLocation = b.itemsFor || ""; listDlg.open(); restoreConfirm.item = b.items[0]; restoreConfirm.open(); }
    }

    component Status: Column {
        id: stc
        property var st
        width: parent ? parent.width : 0
        Repeater {
            model: root.statusLines(stc.st)
            delegate: StyledText { required property var modelData; width: parent.width; text: modelData.text; color: modelData.alert ? Theme.error : Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
    }

    StyledText { width: parent.width; topPadding: Ui.spacingL; bottomPadding: Ui.spacingS; leftPadding: Ui.spacingS; text: "Backups"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; color: Theme.primary }
    StyledText {
        width: parent.width; leftPadding: Ui.spacingS; rightPadding: Ui.spacingS; bottomPadding: Ui.spacingS
        text: "Roon backups contain a copy of your entire Roon database. This includes your account information, settings, edits, and all your profile information, including playlists, favorites, and play history. Backup regularly to ensure your Roon library is safe. If possible, we recommend backing up to multiple locations."
        color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
    }
    StyledText { visible: root.schedules.length === 0; width: parent.width; leftPadding: Ui.spacingS; bottomPadding: Ui.spacingS; text: "Warning! You have no scheduled backups configured."; color: Theme.error; font.weight: Ui.fontWeightMedium }
    ListRow {
        width: parent.width
        height: Math.max(72, schedText.implicitHeight + Ui.spacingM * 2)
        first: true
        onClicked: schedDlg.open()
        Column {
            id: schedText
            anchors.left: parent.left; anchors.right: schedBtn.left; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: "Scheduled backups"; font.pixelSize: Ui.fontSizeLarge }
            StyledText { width: parent.width; text: root.schedules.length === 1 ? "1 scheduled backup" : root.schedules.length + " scheduled backups"; color: Theme.onSurfaceVariant }
        }
        DButton { id: schedBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; text: "View"; buttonHeight: Ui.buttonHeightXS; onClicked: schedDlg.open() }
    }
    ListRow {
        width: parent.width
        height: Math.max(72, manText.implicitHeight + Ui.spacingM * 2)
        interactive: false
        Column {
            id: manText
            anchors.left: parent.left; anchors.right: manBtn.left; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: "Manual backup"; font.pixelSize: Ui.fontSizeLarge }
            StyledText { width: parent.width; text: "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            Status { st: root.b.immediate }
        }
        DButton { id: manBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "filled"; iconName: "backup"; text: "Start"; buttonHeight: Ui.buttonHeightXS; onClicked: { root.pickFor = "manual"; root.picker.pickFolder("Choose folder to backup to"); } }
    }
    ListRow {
        width: parent.width
        height: 72
        last: true
        onClicked: { root.pickFor = "find"; root.picker.pickFolder("Choose folder that contains your backup"); }
        Column {
            anchors.left: parent.left; anchors.right: findBtn.left; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: "Restore from backup"; font.pixelSize: Ui.fontSizeLarge }
            StyledText { width: parent.width; text: "Find backups in a folder, then restore or delete them."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        DButton { id: findBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; iconName: "folder_open"; text: "Find backups"; buttonHeight: Ui.buttonHeightXS; onClicked: { root.pickFor = "find"; root.picker.pickFolder("Choose folder that contains your backup"); } }
    }

    // --- dialog_automatic_backups -------------------------------------------------------------
    DDialog {
        id: schedDlg
        heading: "Scheduled backups"
        dialogWidth: 600
        bodySpacing: 2
        StyledText { visible: root.schedules.length === 0; width: parent.width; text: "Warning! You have no scheduled backups configured."; color: Theme.error }
        Repeater {
            model: root.schedules
            delegate: ListRow {
                id: sr
                required property var modelData
                required property int index
                width: schedDlg.availableWidth
                height: srCol.implicitHeight + Ui.spacingM * 2
                interactive: false
                first: index === 0
                last: index === root.schedules.length - 1
                restColor: Theme.surfaceContainerLow
                Column {
                    id: srCol
                    anchors.left: parent.left; anchors.right: srMore.left; anchors.rightMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: (sr.modelData.location && (sr.modelData.location.path || sr.modelData.location.name)) || "Backup"; font.pixelSize: Ui.fontSizeLarge; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
                    StyledText { width: parent.width; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
                        text: "Backing up every " + root.days(sr.modelData.secondsBetweenBackups || 86400) + " at " + root.timeText(sr.modelData.secondsAfterMidnightLocal || 0) + ", maximum " + (sr.modelData.backupsKept || 0) + " backups." }
                    Status { st: sr.modelData.status }
                }
                DIconButton {
                    id: srMore
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    icon: "more_vert"; tooltip: "More"
                    onClicked: srMenu.open()
                    DMenu {
                        id: srMenu
                        y: parent.height + 2; x: parent.width - width
                        items: [{ text: "Force backup now", icon: "backup", action: "now" }, { text: "Edit", icon: "edit", action: "edit" }, { text: "Clean/restore", icon: "settings_backup_restore", action: "restore" }]
                        onTriggered: a => {
                            if (a === "now") { forceConfirm.oid = sr.modelData.oid; forceConfirm.open(); }
                            else if (a === "edit") editDlg.edit(sr.modelData);
                            else { root.findLocation = sr.modelData.location.oid; Roon.muse("backupsFind", { location: sr.modelData.location.oid }); listDlg.open(); }
                        }
                    }
                }
            }
        }
        buttons: [
            DButton { variant: "text"; text: "Cancel"; onClicked: schedDlg.close() },
            DButton { variant: "filled"; iconName: "add"; text: "Add"; onClicked: editDlg.add() }
        ]
    }
    ConfirmDialog {
        id: forceConfirm
        property string oid
        heading: "Confirm backup"
        message: "Are you sure you want to start a backup? This process can take a while to complete, and Roon will not be accessible during the initial part of the backup procedure. Any music playing will also stop. Are you sure you want to proceed?"
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: Roon.muse("backupNowAutomatic", { oid: oid })
    }
    ConfirmDialog {
        id: manualConfirm
        property string entry
        heading: "Confirm backup"
        message: "Are you sure you want to start a backup? This process can take a while to complete, and Roon will not be accessible during the initial part of the backup procedure. Any music playing will also stop. Are you sure you want to proceed?"
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: Roon.muse("backupNowManual", { entry: entry })
    }

    // --- dialog_edit_backup -------------------------------------------------------------------
    DDialog {
        id: editDlg
        property var sched: null
        property string location: ""
        property string locationPath: ""
        property string error: ""
        heading: sched ? "Edit backup" : "Add backup"
        dialogWidth: 520
        function add() { sched = null; location = ""; locationPath = ""; error = ""; periodField.text = "1"; hourField.text = "3"; pm = false; keptField.text = "10"; open(); }
        function edit(s) {
            sched = s; location = ""; locationPath = (s.location && s.location.path) || ""; error = "";
            periodField.text = String(Math.max(1, Math.round((s.secondsBetweenBackups || 86400) / 86400)));
            const h = Math.floor((s.secondsAfterMidnightLocal || 0) / 3600) % 24;
            hourField.text = String(h % 12 === 0 ? 12 : h % 12); pm = h >= 12;
            keptField.text = String(s.backupsKept || 10);
            open();
        }
        property bool pm: false
        function save() {
            const days = parseInt(periodField.text), hr = parseInt(hourField.text), kept = parseInt(keptField.text);
            if (isNaN(hr) || hr < 1 || hr > 12) { error = "Please enter a valid time."; return; }
            if (isNaN(days) || days < 1 || isNaN(kept) || kept < 2 || kept > 99) { error = "There was an Unexpected error: "; return; }
            if (!sched && location === "") { error = "Invalid path specified"; return; }
            const h24 = (hr % 12) + (pm ? 12 : 0);
            const args = { secondsAfterMidnightLocal: h24 * 3600, secondsBetween: days * 86400, kept: kept };
            if (location !== "") args.location = location;
            if (sched) { args.oid = sched.oid; Roon.muse("backupScheduleEdit", args); }
            else Roon.muse("backupScheduleAdd", args);
            close();
        }
        StyledText { visible: root.immediateRunning; width: parent.width; text: "Backup in progress. Please save after backup is complete."; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { text: "Backup period"; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: "How often to conduct the backup. If the backup fails, Roon will try again the next day. If the backup succeeds, Roon will try again after this period."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Row { spacing: Ui.spacingS
            DTextField { id: periodField; width: 80; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly }
            StyledText { anchors.verticalCenter: parent.verticalCenter; text: periodField.text === "1" ? "Day" : "Days" } }
        StyledText { text: "Time to start backups"; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: "Backups will always start at this time."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
        Row { spacing: Ui.spacingS
            DTextField { id: hourField; width: 80; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly }
            ConnectedButtonGroup { anchors.verticalCenter: parent.verticalCenter; buttonHeight: Ui.buttonHeightXS; value: editDlg.pm ? "pm" : "am"; options: [{ text: "AM", value: "am" }, { text: "PM", value: "pm" }]; onSelected: v => editDlg.pm = v === "pm" } }
        StyledText { text: "Number of backups to keep"; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: "These backups are incremental, so they shouldn't consume a lot of disk storage. Valid values are 2 - 99"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        DTextField { id: keptField; width: 80; horizontalAlignment: TextInput.AlignHCenter; inputMethodHints: Qt.ImhDigitsOnly }
        StyledText { text: "Backup location"; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: "This is where you want your database to be backed up to. We will create a folder called \"RoonBackups\" in the folder you choose, and that folder can support backing up multiple Roon Servers."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { visible: editDlg.locationPath !== ""; width: parent.width; text: editDlg.locationPath; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
        DButton { variant: "tonal"; iconName: "folder_open"; text: "Choose folder to backup to"; buttonHeight: Ui.buttonHeightXS; onClicked: { root.pickFor = "schedule"; root.picker.pickFolder("Choose folder to backup to"); } }
        StyledText { visible: editDlg.error !== ""; width: parent.width; text: editDlg.error; color: Theme.error }
        buttons: [
            DButton { id: delBtn; visible: !!editDlg.sched; variant: "text"; text: "Delete"; onClicked: removeConfirm.open() },
            Item { width: delBtn.visible ? Math.max(0, editDlg.availableWidth - delBtn.width - cBtn.width - sBtn.width - Ui.spacingS * 3) : 0; height: 1 },
            DButton { id: cBtn; variant: "text"; text: "Cancel"; onClicked: editDlg.close() },
            DButton { id: sBtn; variant: "filled"; text: "Save"; enabled: !root.immediateRunning; onClicked: editDlg.save() }
        ]
    }
    ConfirmDialog {
        id: removeConfirm
        heading: "Are you sure you want to remove this backup destination?"
        message: "This will not remove any backup files."
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: { Roon.muse("backupScheduleRemove", { oid: editDlg.sched.oid }); editDlg.close(); }
    }

    // --- dialog_backups_restore_items --------------------------------------------------------
    DDialog {
        id: listDlg
        heading: (root.b.items || []).length ? "Backups found" : "Backups"
        dialogWidth: 620
        bodySpacing: 2
        // backups.itemsState (loading | error | ready) and Roon's line in itemsText; itemsFor tells whose listing it is.
        readonly property bool loading: (root.b.itemsFor !== root.findLocation && root.findLocation !== "") || root.b.itemsState === "loading"
        readonly property bool failed: root.b.itemsState === "error"
        StyledText { visible: listDlg.loading; text: "Loading"; color: Theme.onSurfaceVariant }
        StyledText { visible: !listDlg.loading && listDlg.failed; width: parent.width; text: root.b.itemsText || "There was an error retrieving the backup listing. Please check the backup folder and try again."; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { visible: !listDlg.loading && !listDlg.failed && (root.b.items || []).length === 0; width: parent.width; text: root.b.itemsText || "No backups found. Please check the backup folder and try again."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Repeater {
            model: listDlg.loading ? [] : root.b.items || []
            delegate: ListRow {
                id: br
                required property var modelData
                required property int index
                width: listDlg.availableWidth
                height: brCol.implicitHeight + Ui.spacingM * 2
                interactive: false
                first: index === 0
                last: index === (root.b.items || []).length - 1
                restColor: Theme.surfaceContainerLow
                Column {
                    id: brCol
                    anchors.left: parent.left; anchors.right: brBtns.left; anchors.rightMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: br.modelData.machineName || ""; font.pixelSize: Ui.fontSizeLarge }
                    StyledText { width: parent.width; text: br.modelData.machineId || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    StyledText { width: parent.width; text: root.ymd(br.modelData.dateMs); color: Theme.onSurfaceVariant }
                    StyledText { visible: !!br.modelData.description; width: parent.width; text: br.modelData.description || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
                Row {
                    id: brBtns
                    anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                    DButton { visible: root.b.restoreSupported !== false; variant: "text"; iconName: "refresh"; text: "Restore"; buttonHeight: Ui.buttonHeightXS; onClicked: { restoreConfirm.item = br.modelData; restoreConfirm.open(); } }
                    DButton { variant: "text"; iconName: "delete"; text: "Delete"; buttonHeight: Ui.buttonHeightXS; onClicked: { deleteConfirm.item = br.modelData; deleteConfirm.open(); } }
                }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: listDlg.close() } ]
    }
    ConfirmDialog {
        id: restoreConfirm
        property var item
        heading: "Confirm restore"
        message: "Are you sure you want to restore this backup? This process can take a while to complete, and it cannot be undone. Restoring a backup will permanently overwrite any changes made since your last backup. Are you sure you want to proceed?"
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: { listDlg.close(); Roon.muse("backupRestore", { location: root.findLocation, machineId: item.machineId, backupName: item.backupName }); }
    }
    ConfirmDialog {
        id: deleteConfirm
        property var item
        heading: "Confirm delete"
        message: "Are you sure you want to delete this backup? This process can take a while to complete, and it cannot be undone."
        confirmText: "Yes"; cancelText: "No"
        onConfirmed: Roon.muse("backupDelete", { location: root.findLocation, machineId: item.machineId, backupName: item.backupName })
    }

    // --- dialog_delete_backup: progress, Hide / Cancel / Retry -----------------------------------
    readonly property var del: b.deleting || null
    DDialog {
        id: delDlg
        visible: !!root.del && !!root.del.state && !root.del.done
        heading: "Delete backup"
        StyledText { width: parent.width; text: root.del ? (root.del.stalled ? "Stalled due to network issues" : root.del.text || "Deleting selected backup files") : ""; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText { visible: !!root.del && root.del.percent > 0; text: Math.round(root.del ? root.del.percent || 0 : 0) + "%"; color: Theme.onSurfaceVariant }
        buttons: [
            DButton { visible: !!root.del && !!root.del.stalled; variant: "text"; text: "Retry"; onClicked: Roon.muse("backupDeleteRetry") },
            DButton { variant: "text"; text: "Cancel"; onClicked: Roon.muse("backupDeleteCancel") },
            DButton { variant: "filled"; text: "Hide"; onClicked: { Roon.muse("backupDeleteClose"); delDlg.close(); } }
        ]
    }

    // --- win_backup_restore and win_backup_in_progress: full-window states -----------------------
    readonly property var rest: b.restore || ({})
    Rectangle {
        parent: Overlay.overlay
        anchors.fill: parent
        visible: !!root.rest.text || !!root.rest.resultText || root.immediateRunning
        color: Theme.surface
        z: 1000
        MouseArea { anchors.fill: parent; hoverEnabled: true }
        Column {
            anchors.centerIn: parent
            width: Math.min(520, parent.width - Ui.spacingXL * 2)
            spacing: Ui.spacingL
            StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; font.pixelSize: Ui.fontSizeXXLarge; wrapMode: Text.WordWrap; elide: Text.ElideNone
                text: root.immediateRunning && !root.rest.text && !root.rest.resultText ? "Snapshotting databases for backup..." : "Restoring backup" }
            StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
                text: root.immediateRunning && !root.rest.text && !root.rest.resultText ? "This can take a few minutes or an hour, depending on the size of your Roon Library." : (root.rest.resultText || root.rest.text || "") }
            DButton { visible: !!root.rest.resultText; anchors.horizontalCenter: parent.horizontalCenter; variant: "filled"; text: "OK"; onClicked: Roon.muse("backupRestoreClear") }
        }
    }
}
