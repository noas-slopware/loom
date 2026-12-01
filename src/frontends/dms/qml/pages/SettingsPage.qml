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
        }
    }
    readonly property var tabs: [
        { id: "general", text: "General" }, { id: "setup", text: "Setup" }, { id: "arc", text: "Roon ARC" },
        { id: "backups", text: "Backups" }, { id: "library", text: "Library" }, { id: "displays", text: "Displays" }, { id: "services", text: "Services" }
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
    function setTab(t) {
        tab = t;
        contentY = 0;
        if (t === "library") { Roon.muse("maintenanceLoad"); Roon.muse("importSettingsLoad"); }
        if (t === "backups") findBackups();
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
        if (which === "skipped") { setTab("library"); skippedDlg.begin(); return; }
        if (which === "import") { setTab("library"); importDlg.open(); return; }
        if (which === "backuplist") { setTab("backups"); backupListDlg.open(); return; }
        if (which === "backupconfirm") { setTab("backups"); backupConfirm.entry = "x"; backupConfirm.open(); return; }
        if (which === "hqplayer") { setTab("setup"); hqDlg.ask("localhost"); return; }
        if (which === "cleanup") { setTab("library"); cleanConfirm.open(); return; }
        if (which === "remotes") { setTab("setup"); remotesConfirm.open(); return; }
        // Screenshot hooks for the Storage dialogs: storage-add | -edit | -browse | -share | -remove.
        if (which === "storageSection") { contentY = Math.max(0, storageHead.mapToItem(col, 0, 0).y - Ui.spacingL); return; }
        if (which.indexOf("storage-") === 0) {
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
    function storageDetail(l) {
        const lines = [];
        if (l.path) lines.push(l.path);
        if (l.isScanning) lines.push("Scanning now...");
        else if (!l.isEnabled) lines.push("Disabled");
        else if (!l.isOnline) lines.push(String(l.offlineReason || "").toLowerCase().indexOf("drive") >= 0 ? "This drive is not available. Check the drive or edit this folder if it's been moved."
                                                                       : "This directory is not available. Check the directory or edit this folder if it's been moved.");
        else if (l.realTime) lines.push("Watching for new files in real time");
        if (l.isEnabled) {
            const last = l.lastScanMs > 0 ? "Last scanned: " + new Date(l.lastScanMs).toLocaleString(Qt.locale(), Locale.ShortFormat) : "Never scanned";
            const n = l.musicFileCount || 0;
            lines.push(last + " · " + (n === 1 ? "1 track imported" : n + " tracks imported"));
        }
        return lines.join("\n");
    }

    SettingsDialogs { id: dialogs }
    StorageDialog { id: storageDlg }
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
    ConfirmDialog {
        id: backupConfirm
        property string entry: ""
        property string path: ""
        heading: "Confirm backup"
        message: "Are you sure you want to start a backup? Playback will stop and Roon will be unavailable for a few minutes before the backup starts. Any music playing will also stop."
        confirmText: "Start"
        onConfirmed: Roon.muse("backupNowManual", { entry: entry })
    }
    Connections {
        target: storageDlg
        function onPicked(entry, path) { backupConfirm.entry = entry; backupConfirm.path = path; backupConfirm.open(); }
    }
    DDialog {
        id: backupListDlg
        heading: "Backups found"
        dialogWidth: 560
        StyledText { visible: (root.backups.items || []).length === 0; text: "No backups found."; color: Theme.onSurfaceVariant }
        Repeater {
            model: root.backups.items || []
            delegate: Column {
                required property var modelData
                width: parent.width
                StyledText { width: parent.width; text: modelData.backupName || modelData.machineName }
                StyledText { width: parent.width; text: (modelData.machineName ? modelData.machineName + " · " : "") + root.when(modelData.dateMs) + (modelData.description ? " · " + modelData.description : ""); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: backupListDlg.close() } ]
    }
    DDialog {
        id: skippedDlg
        function begin() { Roon.muse("skippedFilesLoad"); open(); }
        heading: "Skipped files"
        dialogWidth: 720
        StyledText { width: parent.width; text: "See a list of files that Roon skipped while importing."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Row {
            width: parent.width
            StyledText { width: parent.width * 0.3; text: "Storage location"; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width * 0.7; text: "Path to file"; font.weight: Ui.fontWeightMedium }
        }
        StyledText { visible: (root.maint.skipped || []).length === 0; text: "No skipped files."; color: Theme.onSurfaceVariant }
        Repeater {
            model: root.maint.skipped || []
            delegate: Column {
                required property var modelData
                width: parent.width
                Row {
                    width: parent.width
                    StyledText { width: parent.width * 0.3; text: modelData.storage }
                    StyledText { width: parent.width * 0.7; text: modelData.path; wrapMode: Text.WrapAnywhere; elide: Text.ElideNone }
                }
                StyledText { width: parent.width; visible: !!modelData.reason; text: modelData.reason; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: skippedDlg.close() } ]
    }
    DDialog {
        id: importDlg
        readonly property var imp: root.maint.import || ({})
        onAboutToShow: Roon.muse("importSettingsLoad")
        heading: "Import settings"
        dialogWidth: 640
        StyledText { width: parent.width; text: "Settings relating to how your music files are imported into Roon."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Repeater {
            model: Object.keys(importDlg.imp).filter(k => typeof importDlg.imp[k] === "boolean")
            delegate: Item {
                id: impRow
                required property string modelData
                width: parent.width
                height: 48
                StyledText { anchors.left: parent.left; anchors.right: impSw.left; anchors.rightMargin: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; text: root.humanize(impRow.modelData) }
                DToggle { id: impSw; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: !!importDlg.imp[impRow.modelData]; onToggled: on => { const c = {}; c[impRow.modelData] = on; Roon.muse("importSettingsSet", { changes: c }); } }
            }
        }
        Repeater {
            model: ["ArtistTagDelimiters", "GenreTagDelimiters"].filter(k => importDlg.imp[k] !== undefined)
            delegate: Column {
                id: delRow
                required property string modelData
                width: parent.width
                spacing: Ui.spacingXS
                StyledText { text: root.humanize(delRow.modelData); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                DTextField {
                    width: parent.width
                    text: String(importDlg.imp[delRow.modelData] || "")
                    onAccepted: { const c = {}; c[delRow.modelData] = text; Roon.muse("importSettingsSet", { changes: c }); }
                }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Done"; onClicked: importDlg.close() } ]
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

    component Section: StyledText {
        topPadding: Ui.spacingL
        bottomPadding: Ui.spacingS
        leftPadding: Ui.spacingS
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
        interactive: false
        width: parent ? parent.width : 0
        // Compact windows: a control that would crowd the text drops under it, left-aligned.
        readonly property bool stacked: Ui.compact && trail.width > (width - Ui.spacingL * 2) * 0.4
        height: stacked ? texts.implicitHeight + trail.height + Ui.spacingM * 2 + Ui.spacingS
                        : Math.max(d.visible ? 72 : 56, texts.implicitHeight + Ui.spacingM * 2)
        Column {
            id: texts
            x: 0
            width: stacked ? parent.width : parent.width - (trail.width > 0 ? trail.width + Ui.spacingL : 0)
            y: stacked ? Ui.spacingM : (parent.height - height) / 2
            StyledText { id: t; width: parent.width; font.pixelSize: Ui.fontSizeLarge }
            StyledText { id: d; width: parent.width; visible: text !== ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Row {
            id: trail
            x: stacked ? 0 : parent.width - width
            y: stacked ? texts.y + texts.height + Ui.spacingS : (parent.height - height) / 2
            spacing: Ui.spacingS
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
        leftPadding: Ui.spacingS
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

        PageHeader { title: "Settings"; bottomPadding: Ui.spacingL }
        Flickable {
            id: tabBar
            width: parent.width
            height: tabRow.height + Ui.spacingM
            contentWidth: tabRow.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: tabRow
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
        visible: root.tab === "general"
        width: parent.width
        spacing: 2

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
            last: true
            title: "Account"
            detail: [root.account.email, root.account.country].filter(x => !!x).join(" · ")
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
                trailing: DButton {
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
            }
        }
        SettingRow {
            visible: extList.count === 0
            last: true
            title: "No extensions discovered"
            detail: "Roon extensions running on your network appear here."
        }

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
                            else if (a === "remove") { removeFolder.target = sr.l; removeFolder.open(); }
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
                text: "Choose what content your Roon Server prioritizes for radio, artist discographies, search results, and other recommendation features in Roon. "
                    + "When available, Roon will always feature the highest quality content from your library."
                    + (Roon.corePrefs.loaded ? "" : " These settings live on the Core; they show once Loom is connected.")
            }
            ToggleRow {
                width: parent.width; first: true; last: true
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
            title: "Show tooltips on hover"
            detail: "The short labels that appear when the pointer rests on a button."
            checked: Ui.tooltips
            onToggled: on => Ui.setTooltips(on)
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

        // --- Audio Outputs (Roon Settings > Audio) -------------------------------------
        Section { text: "Audio Outputs" }
        Note {
            visible: (Roon.audioDevices || []).length === 0
            text: Roon.internalLink === "connected" ? "No audio devices reported by Roon Core." : "Audio devices appear once Loom is connected to your Roon Core."
        }
        Repeater {
            model: Roon.audioDevices || []
            delegate: Column {
                id: hostGroup
                required property var modelData
                width: col.width
                spacing: 2
                StyledText {
                    topPadding: Ui.spacingM
                    bottomPadding: Ui.spacingXS
                    leftPadding: Ui.spacingS
                    font.pixelSize: Ui.fontSizeMedium
                    font.weight: Ui.fontWeightMedium
                    color: Theme.onSurfaceVariant
                    text: hostGroup.modelData.host
                        + (hostGroup.modelData.ip ? " · " + hostGroup.modelData.ip : "")
                        + (hostGroup.modelData.version ? " · RAAT " + hostGroup.modelData.version : "")
                }
                Repeater {
                    id: devRep
                    model: hostGroup.modelData.devices || []
                    delegate: SettingRow {
                        id: devRow
                        required property var modelData
                        required property int index
                        readonly property bool devEnabled: !!modelData.enabled
                        readonly property bool devHasZone: !!modelData.hasZone
                        readonly property bool devStuck: devEnabled && !devHasZone
                        first: index === 0
                        last: index === devRep.count - 1
                        title: modelData.zoneName ? modelData.zoneName + " (" + modelData.name + ")" : modelData.name
                        detail: {
                            const parts = [];
                            if (modelData.kind) parts.push(modelData.kind);
                            if (modelData.ip) parts.push(modelData.ip);
                            if (devStuck) parts.push("Enabling… (stuck)");
                            else if (devEnabled) parts.push("Enabled");
                            else parts.push("Disabled");
                            return parts.join(" · ");
                        }
                        trailing: [
                            DButton {
                                visible: devRow.devHasZone && !!devRow.modelData.zoneId && devRow.modelData.zoneId !== Roon.currentZoneId
                                variant: "text"
                                text: "Use"
                                buttonHeight: Ui.buttonHeightXS
                                onClicked: Roon.currentZoneId = devRow.modelData.zoneId
                            },
                            DIconButton {
                                visible: devRow.devHasZone && !!devRow.modelData.zoneOid
                                icon: "edit"
                                tooltip: "Rename zone"
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: dialogs.renameZone(devRow.modelData.zoneOid, devRow.modelData.zoneName || devRow.modelData.name)
                            },
                            DButton {
                                visible: devRow.devStuck
                                variant: "tonal"
                                iconName: "refresh"
                                text: "Reset"
                                buttonHeight: Ui.buttonHeightXS
                                onClicked: Roon.resetAudioDevice(devRow.modelData.oid, devRow.modelData.deviceType)
                            },
                            DButton {
                                visible: !devRow.devEnabled
                                variant: "tonal"
                                text: "Enable"
                                buttonHeight: Ui.buttonHeightXS
                                onClicked: Roon.enableAudioDevice(devRow.modelData.oid, devRow.modelData.deviceType)
                            },
                            DButton {
                                visible: devRow.devEnabled
                                variant: "outlined"
                                text: "Disable"
                                buttonHeight: Ui.buttonHeightXS
                                onClicked: Roon.disableAudioDevice(devRow.modelData.oid, devRow.modelData.deviceType)
                            }
                        ]
                    }
                }
            }
        }

        // --- Artist pages: Essentials (docs: Share link and Essentials settings) -------------
        Section { text: "Artist pages" }
        ToggleRow {
            width: parent.width; first: true
            title: "Show Essentials on artist pages"; detail: "Roon's short clips picked for the artist."
            checked: essPrefs.showEssentials; onToggled: on => essPrefs.showEssentials = on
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
            title: "Show playlists in the rail"; detail: "Like Roon's \"Show playlists in the sidebar\"."
            checked: Roon.playlistsInRail; onToggled: on => Roon.playlistsInRail = on
        }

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
            detail: {
                if (!known) return "Waiting for Roon Server...";
                if (up.supported === false) return "This Roon Server does not update from here.";
                if (up.disabled) return "Updates are turned off on this Roon Server.";
                switch (st) {
                case "upToDate": return "You have the latest version installed.";
                case "checking": return "Checking for an update...";
                case "available": return "An update is ready to be downloaded." + (up.available ? "\nRoon Server " + up.available + " is available." : "");
                case "downloading": return "Downloading..." + (up.progress !== null && up.progress !== undefined ? " " + Math.round(up.progress) + "%" : "");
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
                    buttonHeight: Ui.buttonHeightXS; variant: "filled"; iconName: "download"; text: "Update"
                    onClicked: Roon.muse("updatesInstall")
                },
                DButton {
                    visible: serverCard.st === "pending"
                    anchors.verticalCenter: parent.verticalCenter
                    buttonHeight: Ui.buttonHeightXS; variant: "filled"; iconName: "restart_alt"; text: "Relaunch"
                    onClicked: Roon.muse("updatesRelaunch")
                },
                DButton {
                    anchors.verticalCenter: parent.verticalCenter
                    buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "refresh"; text: "Check for updates"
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
        // Roon's About > update settings (about_update_auto_all / auto_bugfix / ask_always).
        SettingRow {
            id: updMode
            readonly property var upd: root.setup.update || ({})
            visible: !!upd.supported
            title: "Software updates"
            trailing: ChoiceField {
                anchors.verticalCenter: parent.verticalCenter
                fieldWidth: Math.min(360, updMode.width - Ui.spacingL * 2)
                value: updMode.upd.mode
                options: [{ value: "AutoAlways", label: "Automatically install all updates" },
                          { value: "AutoCompatible", label: "Automatically install bugfix and other minor updates" },
                          { value: "AskAlways", label: "Ask before downloading any updates" }]
                onChoose: v => Roon.muse("coreSetUpdateMode", { mode: v })
            }
        }
        DDialog {
            id: changeLogDlg
            heading: "Change log"
            dialogWidth: 560
            readonly property string log: serverCard.up.changeLog || ""
            StyledText {
                width: parent.width
                text: changeLogDlg.log || "Loading the change log..."
                wrapMode: Text.Wrap; elide: Text.ElideNone
                color: changeLogDlg.log ? Theme.onSurface : Theme.onSurfaceVariant
            }
            buttons: [ DButton { variant: "text"; text: "Close"; onClicked: changeLogDlg.close() } ]
        }
        SettingRow {
            last: true
            title: "Loom " + Qt.application.version
            detail: "A native Roon remote for Linux, by Noa Himesaka. Not made by or affiliated with Roon Labs.\n\n"
                  + "Protocol notes from roon-api-reverse-engineering (MIT), deep-roon-mcp (Apache-2.0) and rust-roon-api (MIT). "
                  + "Built-in audio output by raat-endpoint (GPL-3.0-or-later). "
                  + "Looks follow Dux Modular Shell (MIT) and Material 3 Expressive.\n\n"
                  + "App icon: Lucide Spool (ISC). Icons: Material Symbols (Apache-2.0). Font: DM Serif Display (OFL).\n\n"
                  + "Licensed GPL-3.0-or-later. Source: github.com/noas-slopware/loom"
        }
        }   // generalCol

        // ================================ Setup ================================================
        Column {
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
                detail: "HQPlayer is an upsampling multichannel audio player for Windows, Linux, and macOS."
                trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "add"; text: "Add HQPlayer"; onClicked: hqDlg.ask("localhost") }
            }
        }

        // ================================ Roon ARC =============================================
        Column {
            id: arcCol
            visible: root.tab === "arc"
            width: parent.width
            spacing: 2
            Note { visible: !root.arc.supported; text: "Roon ARC isn't available on this Roon Server." }
            Section { text: "Roon ARC" }
            Note { text: "Download Roon ARC to connect Roon from outside your home." }
            SettingRow {
                first: true
                title: root.arc.ready ? "Ready" : "Not ready"
                detail: root.arc.status === "ManualPortInUse" ? "Port " + root.arc.port + " is already in use. Either change the listening port or close any applications which may be using this port."
                      : root.arc.status === "NoInternet" ? "Unable to test Roon ARC access. Check your Internet connection."
                      : root.arc.ready ? "Roon ARC can securely access your Roon Server."
                      : "Roon ARC will not be able to access your Roon Server." + (root.arc.reason ? "\n" + root.arc.reason : "")
                trailing: LinkState { anchors.verticalCenter: parent.verticalCenter; state: root.arc.ready ? "connected" : "offline"; visible: false }
            }
            SettingRow {
                visible: !!root.arc.tailscaleText || (root.arc.tailscale && root.arc.tailscale !== "Unknown")
                title: "Tailscale remote access"
                detail: root.arc.tailscaleText || root.arc.tailscale
            }
            SettingRow {
                last: true
                title: "Listening port"
                detail: "Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server."
                trailing: StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.arc.port === null || root.arc.port === undefined ? "Automatic" : root.arc.port === 0 ? "Off" : String(root.arc.port)
                    font.weight: Ui.fontWeightMedium
                }
            }
            Section { text: "Roon Server information" }
            Repeater {
                model: [
                    { t: "Hostname", v: root.serverInfo.coreName || root.serverInfo.name },
                    { t: "MAC Address", v: root.arc.mac },
                    { t: "IPv6 Address", v: root.arc.externalIpv6 },
                    { t: "IPv4 Address", v: root.arc.localIp }
                ]
                delegate: SettingRow {
                    id: infoRow
                    required property var modelData
                    required property int index
                    first: index === 0
                    last: index === 3
                    visible: !!modelData.v
                    title: modelData.t
                    detail: modelData.v || ""
                    trailing: DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: "content_copy"; tooltip: "Copy"; onClicked: clip.copy(infoRow.modelData.v) }
                }
            }
            ClipboardHelper { id: clip }
        }

        // ================================ Backups ==============================================
        Column {
            id: backupsCol
            visible: root.tab === "backups"
            width: parent.width
            spacing: 2
            Section { text: "Scheduled backups" }
            Note { visible: (root.backups.schedules || []).length === 0; text: "You do not have any scheduled backups configured." }
            Repeater {
                model: root.backups.schedules || []
                delegate: SettingRow {
                    id: schedRow
                    required property var modelData
                    required property int index
                    first: index === 0
                    title: (modelData.location && (modelData.location.name || modelData.location.path)) || "Backup"
                    detail: (modelData.location && modelData.location.path ? modelData.location.path + "\n" : "")
                          + "Starts at " + root.clock(modelData.secondsAfterMidnightLocal || 0) + ", " + root.every(modelData.secondsBetweenBackups || 86400)
                          + ", keeping " + (modelData.backupsKept || 0) + (modelData.backupsKept === 1 ? " backup" : " backups")
                          + (root.backupLine(modelData.status) !== "" ? "\n" + root.backupLine(modelData.status) : "")
                    trailing: [
                        DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; text: "Backup manager"; onClicked: { root.findBackups(); backupListDlg.open(); } },
                        DButton { buttonHeight: Ui.buttonHeightXS; variant: "filled"; iconName: "backup"; text: "Force backup now"; onClicked: Roon.muse("backupNowAutomatic", { oid: schedRow.modelData.oid }) }
                    ]
                }
            }
            Section { text: "Manual backup" }
            SettingRow {
                first: true
                last: true
                title: "Manual backup"
                detail: (root.backupLine(root.backups.immediate) !== "" ? root.backupLine(root.backups.immediate) + "\n" : "")
                      + "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts."
                trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "filled"; iconName: "play_arrow"; text: "Start"; onClicked: storageDlg.pickFolder() }
            }
        }

        // ================================ Library ==============================================
        Column {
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
                detail: "These files have been deleted via Roon, from the filesystem, or removed from a streaming service."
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
                onClicked: skippedDlg.begin()
                trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "list"; text: "View"; onClicked: skippedDlg.begin() }
            }
            Section { text: "Audio analysis" }
            ChoiceRow {
                first: true
                visible: !!root.analysis.supported
                title: "Background audio analysis speed"
                detail: "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays."
                value: root.analysis.speed
                options: [{ value: "Off", text: "Off" }, { value: "Normal", text: "Normal" }, { value: "Fast", text: "Fast" }, { value: "Scheduled", text: "Scheduled" }]
                onChosen: v => Roon.muse("analysisSet", v === "Fast" ? { speed: v, parallel: root.analysis.parallel || 2 } : { speed: v })
            }
            SettingRow {
                visible: !!root.analysis.supported && root.analysis.speed === "Fast" && !!root.analysis.parallelSupported
                title: "Fast (" + (root.analysis.parallel || 1) + " cores)"
                trailing: NumberField {
                    anchors.verticalCenter: parent.verticalCenter
                    from: 1
                    to: root.analysis.parallelMax || 1
                    value: root.analysis.parallel || 1
                    onCommit: v => Roon.muse("analysisSet", { speed: "Fast", parallel: v })
                }
            }
            SettingRow {
                visible: !!root.analysis.supported && root.analysis.speed === "Scheduled"
                title: "Background Work"
                detail: "Schedule library metadata updates and system maintenance"
                trailing: [
                    ChoiceField {
                        anchors.verticalCenter: parent.verticalCenter
                        fieldWidth: 110
                        enabled: !root.analysis.scheduleDisabled
                        options: Array.from({ length: 24 }, (_, h) => ({ value: h * 3600, label: root.clock(h * 3600) }))
                        value: Math.floor((root.analysis.scheduleStart || 0) / 3600) * 3600
                        onChoose: v => Roon.muse("analysisSet", { scheduleStart: v })
                    },
                    ChoiceField {
                        anchors.verticalCenter: parent.verticalCenter
                        fieldWidth: 110
                        enabled: !root.analysis.scheduleDisabled
                        options: Array.from({ length: 24 }, (_, h) => ({ value: h * 3600, label: root.clock(h * 3600) }))
                        value: Math.floor((root.analysis.scheduleEnd || 0) / 3600) * 3600
                        onChoose: v => Roon.muse("analysisSet", { scheduleEnd: v })
                    }
                ]
            }
            ToggleRow {
                visible: !!root.analysis.supported && root.analysis.speed === "Scheduled"
                title: "Unscheduled"
                detail: "Analysis can happen at any time, including during playback."
                checked: !!root.analysis.scheduleDisabled
                onToggled: on => Roon.muse("analysisSet", { scheduleDisabled: on })
            }
            ToggleRow {
                visible: !!root.analysis.supported && !!root.analysis.onDemandSupported
                title: "On-demand audio analysis speed"
                detail: "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand."
                checked: !!root.analysis.onDemand
                onToggled: on => Roon.muse("analysisSet", { onDemand: on })
            }
            Note { visible: !!root.analysis.supported; text: "Crossfade, volume leveling, and waveform displays depend on audio analysis. Turning off on-demand audio analysis may cause them to stop working." }
            Section { text: "Import settings" }
            SettingRow {
                first: true
                last: true
                interactive: true
                title: "Import settings"
                detail: "Settings relating to how your music files are imported into Roon."
                onClicked: importDlg.open()
                trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "tune"; text: "Edit"; onClicked: importDlg.open() }
            }
        }

        // ================================ Displays =============================================
        Column {
            id: displaysCol
            visible: root.tab === "displays"
            width: parent.width
            spacing: 2
            Section { text: "Displays" }
            Note { text: "Send now playing from " + (Roon.currentZone.name || "the selected zone") + " to a display." }
            DisplayRows { width: parent.width }
            Section { visible: Roon.webDisplayUrl !== ""; text: "Web display" }
            SettingRow {
                visible: Roon.webDisplayUrl !== ""
                first: true; last: true
                title: "Web display URL"
                detail: Roon.webDisplayUrl
                trailing: DButton { buttonHeight: Ui.buttonHeightXS; variant: "tonal"; iconName: "open_in_new"; text: "Open"; onClicked: Qt.openUrlExternally(Roon.webDisplayUrl) }
            }
        }

        // ================================ Services =============================================
        Column {
            id: servicesCol
            visible: root.tab === "services"
            width: parent.width
            spacing: 2
            Section { text: "Connected to your server" }
            Note { visible: (Roon.serviceLogins || []).length === 0; text: "Streaming and scrobbling services appear once Loom is connected to your Roon Core." }
            Repeater {
                id: loginRep
                model: Roon.serviceLogins || []
                delegate: SettingRow {
                    id: loginRow
                    required property var modelData
                    required property int index
                    first: index === 0
                    last: index === loginRep.count - 1
                    title: modelData.name
                    detail: modelData.username || ""
                    trailing: Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        height: 28
                        width: loginText.implicitWidth + Ui.spacingM * 2
                        radius: Theme.radius("s")
                        color: loginRow.modelData.signedIn ? Theme.secondaryContainer : loginRow.modelData.status === "NoAccountConfigured" || loginRow.modelData.status === "NotSupported" || loginRow.modelData.status === "Disabled" ? Theme.surfaceContainerHighest : Theme.errorContainer
                        StyledText {
                            id: loginText
                            anchors.centerIn: parent
                            font.pixelSize: Ui.fontSizeSmall
                            font.weight: Ui.fontWeightMedium
                            text: loginRow.modelData.statusText || loginRow.modelData.status
                            color: loginRow.modelData.signedIn ? Theme.onSecondaryContainer : loginRow.modelData.status === "NoAccountConfigured" || loginRow.modelData.status === "NotSupported" || loginRow.modelData.status === "Disabled" ? Theme.onSurfaceVariant : Theme.onErrorContainer
                        }
                    }
                }
            }
        }
    }
}
