import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Settings > Storage dialogs: "Add storage location" / "Edit storage location" (the
// folder, the playlist imports, ignored paths, the rescan interval), the folder picker that
// browses the CORE's filesystem, "New folder", and "Add network share". Every step is a loomd
// call (docs/ipc-protocol.md, "Storage"): storageDrives, storageEntries, storageNewFolder,
// storageAdd, storageEdit, storageAddShare, storageRemoveShare, and storageCloseBrowse when the
// picker closes.
DDialog {
    id: root
    property string mode: "add"          // "add" | "edit"
    property var loc: null               // the location being edited
    property string entryOid: ""         // the chosen folder (an entry object on the Core)
    property string folderPath: ""
    property bool itunes: true
    property bool playlists: true
    property var patterns: []
    property var interval: 4             // 0, 1, 2, 4, 8, 12, 24 or "schedule"
    property string problem: ""
    property var lastInterval: 4
    property bool shareChosen: false     // the folder picked while adding sits on a network share
    readonly property bool isShare: mode === "add" ? shareChosen : (!!loc && loc.type === "CIFSShare")
    // Roon's folder chooser titles: what the caller asks for.
    property string pickTitle: "Choose music storage folder"
    readonly property bool canLocation: mode === "add" || (!!loc && !!loc.canEditLocation)
    readonly property bool canOptions: mode === "add" || (!!loc && !!loc.canEditOptions)
    readonly property var intervals: [
        { value: 0, label: "Only on startup" }, { value: 1, label: "1 hour" }, { value: 2, label: "2 hours" },
        { value: 4, label: "4 hours" }, { value: 8, label: "8 hours" }, { value: 12, label: "12 hours" },
        { value: 24, label: "24 hours" }, { value: "schedule", label: "Schedule" }
    ]
    function seed(defaults) {
        const c = defaults || {};
        itunes = c.ignoreItunes === undefined ? true : !c.ignoreItunes;
        playlists = c.ignorePlaylists === undefined ? true : !c.ignorePlaylists;
        patterns = (c.ignorePatterns || Roon.storage.defaultIgnorePatterns || []).slice();
        interval = c.schedule ? "schedule" : (c.rescanDelay === undefined ? 4 : c.rescanDelay);
        lastInterval = c.rescanDelay === undefined ? 4 : c.rescanDelay;
        shareChosen = false;
        problem = ""; saveWatch.disarm();
    }
    function addFolder() {
        mode = "add";
        loc = null;
        entryOid = "";
        folderPath = "";
        seed({});
        open();
    }
    function editLocation(l) {
        mode = "edit";
        loc = l;
        entryOid = "";
        folderPath = l.path || "";
        seed(l.config || {});
        open();
    }
    function addPatterns(text) {
        const add = String(text).split(";").map(t => t.trim()).filter(t => t !== "" && patterns.indexOf(t) < 0);
        if (add.length)
            patterns = patterns.concat(add);
    }
    function save() {
        if (mode === "add" && entryOid === "") {
            problem = "Invalid path specified";
            return;
        }
        // Roon's Save also takes a pattern still sitting in the field.
        if (patternField.text.trim() !== "") { addPatterns(patternField.text); patternField.text = ""; }
        const args = {
            ignorePatterns: patterns,
            ignoreItunes: !itunes,
            ignorePlaylists: !playlists,
            rescanDelay: interval === "schedule" ? lastInterval : interval,
            schedule: interval === "schedule"
        };
        if (mode === "add") {
            Roon.muse("storageAdd", Object.assign({ entry: entryOid }, args));
        } else {
            const a = Object.assign({ oid: loc.oid }, canOptions ? args : {});
            if (entryOid !== "")
                a.entry = entryOid;
            Roon.muse("storageEdit", a);
        }
        // Roon keeps the dialog open and shows its banner; the callResult prop closes it on ok.
        saveWatch.call = mode === "add" ? "storageAdd" : "storageEdit";
        saveWatch.arm();
        problem = "";
    }
    // "Backup in progress. Please save after backup is complete." (settings_storage.broo:712)
    function backupRunning() { const l = Roon.backups.schedules || []; for (let i = 0; i < l.length; ++i) { if (l[i].status && l[i].status.state) return true; } return false; }
    CallResultWatcher {
        id: saveWatch
        onGot: (ok, text) => { if (ok) root.close(); else root.problem = text; }
    }
    // Manual backup: the same Core folder picker, no folder dialog around it. picked(entry, path) on Select.
    property bool pickOnly: false
    signal picked(string entry, string path)
    function pickFolder(title) { pickOnly = true; pickTitle = title || "Choose folder to backup to"; picker.begin(); }
    function openPicker() {
        pickTitle = "Choose music storage folder";
        picker.begin();
    }
    function openShare() {
        picker.begin();
        share.begin();
    }

    heading: mode === "add" ? "Add storage location" : "Edit storage location"
    dialogWidth: 580
    StyledText {
        width: parent.width
        text: "Roon will scan this folder, and any supported files it finds will be added to your library. It will also monitor this folder for future imports."
        color: Theme.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    // The folder
    Rectangle {
        width: parent.width
        height: 56
        radius: Theme.radius("xs")
        color: Theme.surfaceContainerHighest
        StyledText {
            anchors.left: parent.left
            anchors.leftMargin: Ui.spacingL
            anchors.right: browseBtn.left
            anchors.rightMargin: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            text: root.folderPath !== "" ? root.folderPath : "Choose music storage folder"
            color: root.folderPath !== "" ? Theme.onSurface : Theme.onSurfaceVariant
        }
        DButton {
            id: browseBtn
            anchors.right: parent.right
            anchors.rightMargin: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            variant: "tonal"
            iconName: "folder_open"
            text: "Browse"
            buttonHeight: Ui.buttonHeightXS
            enabled: root.canLocation
            onClicked: root.openPicker()
        }
    }
    StyledText { text: "Options"; font.weight: Ui.fontWeightMedium; color: Theme.primary; visible: root.canOptions }
    DCheck {
        visible: root.canOptions
        width: parent.width
        text: "Import iTunes playlists"
        detail: "If an iTunes XML is found in this folder, Roon will import any iTunes playlists into your library."
        checked: root.itunes
        onToggled: on => root.itunes = on
    }
    LinkText { visible: root.canOptions; x: 40; text: "Learn more"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/kbitunes") }
    DCheck {
        visible: root.canOptions
        width: parent.width
        text: "Import other playlists"
        detail: "If any M3U files are found in this folder, Roon will import them into your library."
        checked: root.playlists
        onToggled: on => root.playlists = on
    }
    LinkText { visible: root.canOptions; x: 40; text: "Learn more"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/kbplaylist") }
    Column {
        visible: root.canOptions
        width: parent.width
        spacing: Ui.spacingS
        StyledText { text: "Ignored paths"; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; text: "Folders matching any of these patterns will be skipped when Roon scans."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        Flow {
            width: parent.width
            spacing: Ui.spacingXS
            Repeater {
                model: root.patterns
                delegate: DChip {
                    required property string modelData
                    text: modelData
                    selected: true
                    removable: true
                    onRemoved: root.patterns = root.patterns.filter(p => p !== modelData)
                }
            }
        }
        DTextField {
            id: patternField
            width: parent.width
            label: "Add a pattern"
            onAccepted: { root.addPatterns(text); text = ""; }
        }
        // Roon's hint under the field, counting what Enter would add.
        StyledText {
            readonly property int pending: patternField.text.split(";").map(t => t.trim()).filter(t => t !== "").length
            width: parent.width
            text: pending > 1 ? "Enter adds " + pending + " patterns." : "Press Enter to add. Separate several with a semi-colon ( ; )"
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
    }
    // Network shares only: the rescan interval and the separate Schedule switch.
    Column {
        visible: root.canOptions && root.isShare
        width: parent.width
        spacing: Ui.spacingXS
        StyledText { text: "Automatic rescan interval"; font.weight: Ui.fontWeightMedium }
        StyledText {
            width: parent.width
            text: "Any changes reported by this folder will automatically be reflected in Roon. This setting will determine how often the folder will also be rescanned for changes."
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        ChoiceField { width: parent.width; options: root.intervals.filter(o => o.value !== "schedule"); value: root.interval === "schedule" ? root.lastInterval : root.interval; onChoose: v => { root.interval = v; root.lastInterval = v; } }
        DCheck {
            width: parent.width
            text: "Schedule"
            detail: "Only rescan during scheduled background work."
            checked: root.interval === "schedule"
            onToggled: on => root.interval = on ? "schedule" : root.lastInterval
        }
        LinkText { x: 40; text: "Learn more"; color: Theme.primary; font.pixelSize: Ui.fontSizeSmall; onActivated: Ui.openWebLink("http://go.roonlabs.com/Roon/Help_BackgroundWork") }
    }
    StyledText { visible: root.backupRunning(); width: parent.width; text: "Backup in progress. Please save after backup is complete."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    Row {
        visible: root.problem !== ""
        width: parent.width
        spacing: Ui.spacingS
        StyledText { width: parent.width - closeBanner.width - Ui.spacingS; text: root.problem; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        DIconButton { id: closeBanner; icon: "close"; tooltip: "Close"; onClicked: root.problem = "" }
    }
    buttons: [
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        DButton { variant: "filled"; text: root.mode === "add" ? "Add" : "Save"; onClicked: root.save() }
    ]

    // --- the folder picker: the Core's own filesystem -------------------------------------------
    DDialog {
        id: picker
        property var drives: []
        property string drive: ""
        property string entry: ""        // the folder being shown
        property string path: ""
        property bool isRoot: true
        property var entries: []
        property var files: []           // Roon lists the folder's files too (name and size, not choosable)
        property var trail: []           // folders entered on the way here (to go up)
        property bool restricted: false
        readonly property var driveOptions: drives.map(d => ({ value: d.oid, label: (String(d.title || "").trim() || "Drive") + (d.subtitle ? " (" + d.subtitle + ")" : "") + (d.error ? ": " + d.error : "") }))
        readonly property var driveInfo: drives.find(d => d.oid === drive) || null
        function begin() {
            drives = []; drive = ""; entry = ""; path = ""; entries = []; files = []; trail = []; isRoot = true; restricted = false;
            open();
            Roon.muse("storageDrives");
        }
        function pickDrive(oid) {
            const d = drives.find(x => x.oid === oid);
            drive = oid;
            trail = [];
            restricted = false;
            if (d)
                Roon.muse("storageEntries", { drive: oid, entry: d.root });
        }
        function openFolder(e) {
            trail = trail.concat([{ entry: entry, path: path, restricted: restricted }]);
            restricted = !!e.restricted;
            Roon.muse("storageEntries", { drive: drive, entry: e.oid });
        }
        function up() {
            if (!trail.length)
                return;
            const p = trail[trail.length - 1];
            trail = trail.slice(0, -1);
            restricted = !!p.restricted;
            Roon.muse("storageEntries", { drive: drive, entry: p.entry });
        }
        function choose() {
            const asked = root.pickOnly;
            root.pickOnly = false;
            if (asked) {
                root.picked(entry, path);
            } else {
                root.entryOid = entry;
                root.folderPath = path;
                root.shareChosen = !!driveInfo && driveInfo.type === 1;
            }
            close();
        }
        // A listing, or the list of drives, comes back as the storageBrowse prop.
        Connections {
            target: Roon
            function onStorageBrowseChanged() {
                const b = Roon.storageBrowse || {};
                if (!picker.visible)
                    return;
                if (b.drives) {
                    picker.drives = b.drives;
                    if (picker.drive === "" && b.drives.length) {
                        const pre = b.drives.find(d => d.default && d.default !== "0") || b.drives[0];
                        picker.pickDrive(pre.oid);
                    }
                }
                if (b.entries) {
                    picker.entries = b.entries;
                    picker.files = b.files || [];
                    picker.entry = b.entry || picker.entry;
                    picker.path = b.path || "";
                    picker.isRoot = !!b.isRoot;
                }
            }
        }
        onClosed: { root.pickOnly = false; Roon.muse("storageCloseBrowse"); }
        heading: root.pickTitle
        dialogWidth: 640
        Row {
            width: parent.width
            spacing: Ui.spacingS
            ChoiceField {
                width: parent.width - upBtn.width - newBtn.width - shareBtn.width - Ui.spacingS * 3
                options: picker.driveOptions
                value: picker.drive
                onChoose: v => picker.pickDrive(v)
            }
            DIconButton { id: upBtn; icon: "arrow_upward"; tooltip: "Up"; enabled: !picker.isRoot && picker.trail.length > 0; anchors.verticalCenter: parent.verticalCenter; onClicked: picker.up() }
            DIconButton { id: newBtn; icon: "create_new_folder"; tooltip: "New folder"; enabled: picker.entry !== ""; anchors.verticalCenter: parent.verticalCenter; onClicked: newFolder.ask("") }
            DIconButton { id: shareBtn; icon: "lan"; tooltip: "Add network share"; anchors.verticalCenter: parent.verticalCenter; onClicked: share.begin() }
        }
        Column {
            width: parent.width
            spacing: 2
            StyledText { text: "Selected folder"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            StyledText { width: parent.width; text: picker.path !== "" ? picker.path : "/"; font.pixelSize: Ui.fontSizeLarge }
        }
        StyledText {
            visible: picker.drive !== "" && picker.entries.length === 0 && picker.files.length === 0
            width: parent.width
            text: "Empty folder"
            color: Theme.onSurfaceVariant
        }
        Column {
            width: parent.width
            spacing: 2
            Repeater {
                model: picker.entries
                delegate: ListRow {
                    id: er
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 48
                    first: index === 0
                    last: index === picker.entries.length - 1
                    onClicked: picker.openFolder(er.modelData)
                    DIcon { id: fi; anchors.verticalCenter: parent.verticalCenter; name: "folder"; filled: true; color: Theme.primary }
                    StyledText { anchors.left: fi.right; anchors.leftMargin: Ui.spacingM; anchors.right: warn.left; anchors.verticalCenter: parent.verticalCenter; text: er.modelData.name }
                    DIcon { id: warn; visible: !!er.modelData.restricted; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: "warning"; color: Theme.error }
                }
            }
        }
        Column {
            visible: picker.files.length > 0
            width: parent.width
            spacing: 2
            Repeater {
                model: picker.files
                delegate: ListRow {
                    id: fr
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 40
                    first: index === 0
                    last: index === picker.files.length - 1
                    DIcon { id: fli; anchors.verticalCenter: parent.verticalCenter; name: "description"; color: Theme.onSurfaceVariant }
                    StyledText { anchors.left: fli.right; anchors.leftMargin: Ui.spacingM; anchors.right: fsz.left; anchors.rightMargin: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; text: fr.modelData.name; color: Theme.onSurfaceVariant }
                    StyledText { id: fsz; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: fr.modelData.sizeText || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                }
            }
        }
        buttons: [
            DButton {
                visible: !!picker.driveInfo && picker.driveInfo.type === 1
                variant: "text"
                text: "Remove drive"
                onClicked: removeShare.open()
            },
            DButton { variant: "text"; text: "Cancel"; onClicked: picker.close() },
            DButton { variant: "filled"; text: "Select this folder"; enabled: picker.entry !== ""; onClicked: { if (picker.restricted) restrictedConfirm.open(); else picker.choose(); } }
        ]
        TextPrompt {
            id: newFolder
            heading: "New folder"
            message: "Please enter the name of the folder you wish to create."
            label: "Folder name"
            confirmText: "Create"
            emptyError: "Please enter the name of the folder you wish to create."
            onAccepted: text => {
                Roon.muse("storageNewFolder", { drive: picker.drive, entry: picker.entry, name: text });
                Roon.muse("storageEntries", { drive: picker.drive, entry: picker.entry });
            }
        }
        ConfirmDialog {
            id: removeShare
            heading: "Remove drive?"
            message: "Are you sure you want to remove " + (picker.driveInfo ? String(picker.driveInfo.title || "").trim() : "") + "?"
            confirmText: "Remove"
            onConfirmed: {
                Roon.muse("storageRemoveShare", { drive: picker.drive });
                picker.drive = "";
                Roon.muse("storageDrives");
            }
        }
        ConfirmDialog {
            id: restrictedConfirm
            heading: "Use this folder?"
            message: "Using this directory is not recommended in Roon. Using paths in this directory will most likely cause usability and potentially data loss problems now, and in the future."
            confirmText: "Proceed anyway"
            onConfirmed: picker.choose()
        }
        // --- Add network share ---------------------------------------------------------------
        DDialog {
            id: share
            property string problem: ""
            function begin() { problem = ""; shareWatch.disarm(); netPath.text = ""; netUser.text = ""; netPass.text = ""; netGroup.text = ""; open(); netPath.focusAndSelect(); }
            heading: "Add network share"
            StyledText { width: parent.width; text: "Please enter the location of network share."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            StyledText { width: parent.width; text: "You can specify a directory in the share location as well, but it will be ignored."; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            Row {
                visible: share.problem !== ""
                width: parent.width
                spacing: Ui.spacingS
                StyledText { width: parent.width - shareClose.width - Ui.spacingS; text: share.problem; color: Theme.error; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                DIconButton { id: shareClose; icon: "close"; tooltip: "Close"; onClicked: share.problem = "" }
            }
            CallResultWatcher {
                id: shareWatch
                call: "storageAddShare"
                onGot: (ok, text) => { if (ok) { Roon.muse("storageDrives"); share.close(); } else share.problem = text; }
            }
            DTextField { id: netPath; width: parent.width; label: "Network share location"; placeholder: "ex: \\\\host\\share or smb://host/share" }
            DTextField { id: netUser; width: parent.width; label: "Username"; placeholder: "only if required" }
            DTextField { id: netPass; width: parent.width; label: "Password"; password: true }
            DTextField { id: netGroup; width: parent.width; label: "Workgroup"; placeholder: "only if required" }
            buttons: [
                DButton { variant: "text"; text: "Help"; onClicked: Ui.openWebLink("http://go.roonlabs.com/Roon/kbaddingpaths") },
                DButton { variant: "text"; text: "Cancel"; onClicked: share.close() },
                DButton {
                    variant: "filled"
                    text: "Add"
                    enabled: netPath.text.trim() !== ""
                    onClicked: {
                        share.problem = "";
                        shareWatch.arm();
                        Roon.muse("storageAddShare", { path: netPath.text.trim(), username: netUser.text, password: netPass.text, workgroup: netGroup.text });
                    }
                }
            ]
        }
    }
}
