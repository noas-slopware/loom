import QtQuick
import QtQuick.Controls.Basic
import Loom

// DuxRoon's settings: things a remote decides (which Core, which profile, how
// it looks, where lyrics come from). The Core's own settings stay in Roon.
Flickable {
    id: root
    readonly property real margin: Ui.spacingXL
    function openDialog(which) {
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
        height: Math.max(d.visible ? 72 : 56, texts.implicitHeight + Ui.spacingM * 2)
        Column {
            id: texts
            anchors.left: parent.left
            anchors.right: trail.left
            anchors.rightMargin: trail.width > 0 ? Ui.spacingL : 0
            anchors.verticalCenter: parent.verticalCenter
            StyledText { id: t; width: parent.width; font.pixelSize: Ui.fontSizeLarge }
            StyledText { id: d; width: parent.width; visible: text !== ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        Row {
            id: trail
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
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
            last: true
            title: "Theme"
            detail: Theme.fromShell ? "Colours come from Dux Modular Shell." : "Dux Modular Shell isn't running: built-in colours."
            trailing: ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightXS
                value: Theme.preference
                options: [{ text: "Shell", value: "shell" }, { text: "Light", value: "light" }, { text: "Dark", value: "dark" }]
                onSelected: v => Theme.preference = v
            }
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

        // --- Library -------------------------------------------------------------------
        Section { text: "Library" }
        ToggleRow {
            first: true; last: true
            title: "Show playlists in the rail"; detail: "Like Roon's \"Show playlists in the sidebar\"."
            checked: Roon.playlistsInRail; onToggled: on => Roon.playlistsInRail = on
        }

        // --- About ---------------------------------------------------------------------
        Section { text: "About" }
        SettingRow {
            first: true; last: true
            title: "Loom " + Qt.application.version
            detail: "A native Roon remote for Linux, by Noa Himesaka. Not made by or affiliated with Roon Labs.\n\n"
                  + "Protocol notes from roon-api-reverse-engineering (MIT), deep-roon-mcp (Apache-2.0) and rust-roon-api (MIT). "
                  + "Built-in audio output by raat-endpoint (GPL-3.0-or-later). "
                  + "Looks follow Dux Modular Shell (MIT) and Material 3 Expressive.\n\n"
                  + "App icon: Lucide Spool (ISC). Icons: Material Symbols (Apache-2.0). Font: DM Serif Display (OFL).\n\n"
                  + "Licensed GPL-3.0-or-later. Source: github.com/noas-slopware/loom"
        }
    }
}
