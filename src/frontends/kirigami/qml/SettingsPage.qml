import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings, as Roon's categories: the Core and its profiles, General (how Loom looks, browsing, album
// page, sort, Listen Later, streaming content, desktop), Folders, Extensions, Audio, About. The page
// is the category list; a category is its own page, built when opened. Every row works; the Core's
// own settings stay in Roon.
FormCard.FormCardPage {
    id: page
    property string editProfileOid: ""
    property string renameZoneOid: ""

    // Roon's Settings categories. The list is the page; a category opens as its own page of the
    // stack (Back returns to the list), and only that category is built: one long page of every
    // row, dialog and audio device was ~3300 items and took the phone more than a second to open.
    // Roon's tabs in Roon's order (settings.broo:3969): General, Storage, Services, Setup, Roon ARC, Profiles,
    // Play actions, Library, Audio, Displays (only when the Core has zone displays), Backups, Extensions, About,
    // Keyboard shortcuts (desktop only). Roon's dev tabs (Quill API, Bits, Dev, Drops) are not shown.
    readonly property var categories: [
        { id: "general", title: "General", description: "Your Roon Server, browsing, album display, sorting, Listen Later and streaming content.", icon: "preferences-system" },
        { id: "storage", title: "Storage", description: "Where Roon looks for your music.", icon: "folder-music" },
        { id: "services", title: "Services", description: "Streaming and scrobbling services.", icon: "internet-services" },
        { id: "setup", title: "Setup", description: "The Roon Server's name and setup, and how this app looks.", icon: "configure" },
        { id: "arc", title: "Roon ARC", description: "Whether Roon ARC can reach your server.", icon: "network-wireless" },
        { id: "profiles", title: "Profiles", description: "Each profile keeps its own history, favorites, tags and picks.", icon: "system-users" },
        { id: "playactions", title: "Play actions", description: "Which play options each Play button offers.", icon: "media-playback-start" },
        { id: "library", title: "Library", description: "Maintenance, skipped files, audio analysis and import.", icon: "library-music" },
        { id: "audio", title: "Audio", description: "Loom's own audio output and the devices Roon sees.", icon: "audio-speakers" },
        { id: "displays", title: "Displays", description: "Show Now Playing on a display, and start it with playback.", icon: "video-display", hidden: !Roon.displays },
        { id: "backups", title: "Backups", description: "Scheduled and manual backups.", icon: "folder-sync" },
        { id: "extensions", title: "Extensions", description: "Roon extensions on your network.", icon: "plugins" },
        { id: "about", title: "About", description: (Roon.updates && Roon.updates.status === "available") ? "Software updates are available" : "Loom " + Qt.application.version + " and credits.", icon: "help-about" },
        { id: "shortcuts", title: "Keyboard shortcuts", description: "Keys that work anywhere in Loom.", icon: "input-keyboard", hidden: Kirigami.Settings.isMobile }
    ].filter(c => !c.hidden)
    // Earlier names of the tabs (deep links, screenshot hooks) and where they live now.
    readonly property var aliases: ({ core: "general", server: "setup", albumpage: "general", listenlater: "general", folders: "storage" })
    // What each tab shows: one or more of the section components below, in order.
    readonly property var tabParts: ({
        general: [coreSection, generalSection, albumpageSection, listenlaterSection],
        storage: [storageSection], services: [servicesSection], setup: [serverSection, appearanceSection], arc: [arcSection],
        profiles: [profilesSection], playactions: [playActionsSection], library: [librarySection], audio: [audioSection],
        displays: [displaysSection], backups: [backupsSection], extensions: [extensionsSection], about: [aboutSection],
        shortcuts: [shortcutsSection]
    })
    property string section: ""
    property var navArgs: ({})
    readonly property string tab: page.aliases[page.section] || page.section
    readonly property string sectionTitle: {
        const c = page.categories.find(x => x.id === page.tab);
        return c ? c.title : "Settings";
    }
    title: sectionTitle
    // Which section holds each dialog (screenshot and deep-link hooks open dialogs by name).
    readonly property var dialogSection: ({ core: "core", profile: "profiles", auth: "extensions", album: "general", listenlater: "listenlater",
        languages: "general", editorial: "general", raatname: "audio", raatflector: "audio", zone: "audio",
        storage: "storage", storageedit: "storage", storagepicker: "storage", storageshare: "storage" })
    function openDialog(which) {
        const s = page.dialogSection[which];
        if (!s)
            return;
        page.section = s;
        dialogHook.which = which;
        dialogHook.restart();
    }
    Timer {
        id: dialogHook
        property string which
        interval: 400
        onTriggered: if (body.item && body.item.openDialog) body.item.openDialog(which)
    }
    function locationState(l) {
        if (!l.isEnabled)
            return "Disabled.";
        if (!l.isOnline)
            return "This directory is not available. Check the directory or edit this folder if it's been moved.";
        const p = [];
        if (l.isScanning) p.push("Scanning now...");
        else {
            if (l.realTime) p.push("Watching for new files in real time");
            p.push(l.lastScanMs > 0 ? "Last scanned: " + new Date(l.lastScanMs).toLocaleString(Qt.locale(), Locale.ShortFormat) : "Never scanned");
        }
        const n = Number(l.musicFileCount) || 0;
        p.push(n === 1 ? "1 track imported" : n.toLocaleString(Qt.locale(), "f", 0) + " tracks imported");
        return p.join(" · ");
    }
    property var removeLocation: null
    readonly property var storageInfo: Roon.storage || ({})
    function albumDisplaySummary() {
        const on = [];
        if (Roon.prefs.albumFormat) on.push("Format");
        if (Roon.prefs.albumLoudness) on.push("Dynamic range");
        if (Roon.prefs.albumCompilation) on.push("Compilation");
        if (Roon.prefs.albumExplicit !== false) on.push("Explicit");
        if (Roon.prefs.albumTidal !== false) on.push("TIDAL");
        if (Roon.prefs.albumPick) on.push("Pick");
        if (Roon.prefs.albumInLibrary !== false) on.push("In library");
        if (Roon.prefs.albumRating) on.push("Rating");
        return on.length ? on.join(" · ") : "None shown";
    }
    function languagesSummary() {
        const on = [];
        for (const l of Roon.nameLanguages || [])
            if (l.enabled) on.push(l.native || l.tag);
        return on.length ? on.join(" · ") : "English";
    }
    function editorialSummary() {
        const on = [];
        for (const l of Roon.editorialList || [])
            if (l.enabled) on.push(l.name || l.source);
        return on.length > 3 ? on.slice(0, 3).join(" · ") + " (+" + (on.length - 3) + ")" : on.join(" · ");
    }
    function listenLaterSummary() {
        const p = Roon.listenLaterPrefs || {};
        const d = p.duration !== undefined ? p.duration : 1800;
        const dur = d === 0 ? "Never" : d === 900 ? "15 min" : d === 1800 ? "30 min" : d === 3600 ? "1 hr" : d === 7200 ? "2 hrs" : "30 min";
        const pct = p.percent === 0 ? "Never" : Math.round((p.percent !== undefined ? p.percent : 0.25) * 100) + "%";
        return dur + " · " + pct;
    }
    // A pref with a few named choices: shows Roon's wording, never the stored value.
    component ChoiceRow: FormCard.FormComboBoxDelegate {
        id: choice
        property var opts: []
        property var current
        signal chosen(var value)
        model: choice.opts
        textRole: "text"
        valueRole: "value"
        currentIndex: Math.max(0, choice.opts.findIndex(o => o.value === choice.current))
        onActivated: index => choice.chosen(choice.opts[index].value)
    }
    // One of several choices (which Core, which profile, MQA): the current one has a check.
    component ChooseRow: FormCard.FormButtonDelegate {
        id: choose
        property bool current: false
        trailingLogo.visible: false
        leading: Item {
            implicitWidth: Kirigami.Units.iconSizes.smallMedium
            implicitHeight: implicitWidth
            Kirigami.Icon {
                anchors.fill: parent
                source: "checkmark"
                visible: choose.current
            }
        }
    }
    component LinkChip: Controls.Label {
        property string link: "offline"
        text: ({ connected: "Connected", connecting: "Connecting", pairing: "Waiting for Enable", searching: "Searching", offline: "Offline" })[link] || link
        font: Ui.smallFont
        color: link === "connected" ? Kirigami.Theme.positiveTextColor : link === "offline" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.neutralTextColor
        leftPadding: Kirigami.Units.largeSpacing
        rightPadding: Kirigami.Units.largeSpacing
        topPadding: Kirigami.Units.smallSpacing
        bottomPadding: Kirigami.Units.smallSpacing
        background: Rectangle {
            radius: height / 2
            color: parent.link === "connected" ? Kirigami.Theme.positiveBackgroundColor : parent.link === "offline" ? Kirigami.Theme.negativeBackgroundColor : Kirigami.Theme.neutralBackgroundColor
        }
    }

    // ------------------------------------------------------------------ the category list and the open category
    Component {
        id: listSection
        ColumnLayout {
            spacing: 0
            FormCard.FormCard {
                Layout.topMargin: Kirigami.Units.largeSpacing
                Repeater {
                    model: page.categories
                    delegate: ColumnLayout {
                        id: catWrap
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator { visible: catWrap.index > 0 }
                        FormCard.FormButtonDelegate {
                            text: catWrap.modelData.title
                            description: catWrap.modelData.description
                            icon.name: catWrap.modelData.icon
                            onClicked: if (Router.window) Router.window.go("settings", { section: catWrap.modelData.id })
                        }
                    }
                }
            }
        }
    }
    Component { id: serverSection; ServerSection {} }
    Component { id: arcSection; ArcSection {} }
    Component {
        id: playActionsSection
        ColumnLayout {
            spacing: 0
            Repeater {
                model: PlayActions.groups
                delegate: ColumnLayout {
                    id: grp
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    readonly property var shown: PlayActions.options(modelData.kind, modelData.hows)
                    FormCard.FormHeader { title: grp.modelData.title }
                    FormCard.FormCard {
                        Repeater {
                            model: grp.modelData.hows
                            delegate: FormCard.FormCheckDelegate {
                                required property string modelData
                                text: PlayActions.names[modelData]
                                checked: grp.shown.indexOf(modelData) >= 0
                                // "Play now" stays: it is the fallback for the main button.
                                enabled: modelData !== "now"
                                onToggled: {
                                    const on = grp.shown.slice();
                                    const i = on.indexOf(modelData);
                                    if (i >= 0) on.splice(i, 1); else on.push(modelData);
                                    PlayActions.set(grp.modelData.id, on, PlayActions.oneClick(grp.modelData.kind, on));
                                }
                            }
                        }
                        FormCard.FormComboBoxDelegate {
                            text: "One click action"
                            description: "What the main button does."
                            model: grp.shown.map(h => PlayActions.names[h])
                            currentIndex: Math.max(0, grp.shown.indexOf(PlayActions.oneClick(grp.modelData.kind, grp.shown)))
                            onActivated: idx => PlayActions.set(grp.modelData.id, grp.shown, grp.shown[idx])
                        }
                    }
                }
            }
            FormCard.FormCard {
                Layout.topMargin: Kirigami.Units.largeSpacing
                FormCard.FormButtonDelegate { text: "Restore defaults"; icon.name: "edit-undo"; onClicked: PlayActions.reset() }
            }
        }
    }
    Component { id: displaysSection; DisplaysSection {} }
    Component { id: backupsSection; BackupsSection {} }
    Component { id: librarySection; LibrarySection {} }
    Component { id: servicesSection; ServicesSection {} }
    Component { id: shortcutsSection; ShortcutsTab {} }
    // A tab: its parts one under the other. openDialog goes to every part (each opens only its own dialogs).
    Component {
        id: tabStack
        ColumnLayout {
            id: stack
            spacing: 0
            function openDialog(which) {
                for (let i = 0; i < parts.count; ++i) {
                    const it = parts.itemAt(i);
                    if (it && it.item && it.item.openDialog) it.item.openDialog(which);
                }
            }
            Repeater {
                id: parts
                model: page.tabParts[page.tab] || []
                delegate: Loader {
                    required property var modelData
                    Layout.fillWidth: true
                    sourceComponent: modelData
                }
            }
        }
    }
    Loader {
        id: body
        Layout.fillWidth: true
        sourceComponent: page.tabParts[page.tab] ? tabStack : listSection
    }

    // ------------------------------------------------------------------ Roon Core
    Component {
        id: coreSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "core") coreDialog.open();
            }
            FormCard.FormHeader { title: "Roon Core" }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    // While there is no Core: Roon's own words (ui.broox, the connect screens).
                    text: Roon.coreName || (Roon.internalLink === "connecting" ? "Connecting"
                                          : Roon.internalLink === "searching" ? "Looking for your Roon Server" : "Waiting for your Roon Server")
                    description: Roon.coreVersion || (!Roon.coreName && Roon.internalLink === "searching" ? "Make sure your Roon Server is powered on and connected to your network." : "")
                    trailing: Controls.Button { text: "Reconnect"; icon.name: "view-refresh"; onClicked: Roon.reconnect() }
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: "Library and search"
                    description: "Roon's internal protocol, port 9332"
                    trailing: LinkChip { link: Roon.internalLink }
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: "Zones and playback"
                    description: Roon.publicLink === "pairing"
                        ? (Roon.autoApproveExtensions ? "Auto-approving Loom…" : "Enable Loom below under Extensions.")
                        : "Roon's extension API, as \"Loom\""
                    trailing: LinkChip { link: Roon.publicLink }
                }
                Repeater {
                    model: Roon.cores
                    delegate: ColumnLayout {
                        id: coreWrap
                        required property var modelData
                        readonly property bool current: !!modelData && modelData.id === Roon.coreId
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator {}
                        ChooseRow {
                            current: coreWrap.current
                            text: coreWrap.modelData.name
                            description: coreWrap.modelData.version + " · " + coreWrap.modelData.host
                            onClicked: if (!coreWrap.current) Roon.chooseCore(coreWrap.modelData.id)
                        }
                    }
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Need help finding your Roon Server?"
                    description: Roon.manualCoreHost
                    icon.name: "network-connect"
                    onClicked: coreDialog.open()
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Find Cores"
                    description: "Look for Roon Cores on the network again."
                    icon.name: "edit-find"
                    onClicked: Roon.rescanCores()
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Forget pairing"
                    description: "Forgetting it means enabling Loom in Roon again."
                    icon.name: "network-disconnect"
                    onClicked: Roon.forgetPairing()
                }
            }
            NeedHelpDialog { id: coreDialog }
        }
    }

    // ------------------------------------------------------------------ Profiles (Roon's own tab)
    Component {
        id: profilesSection
        ColumnLayout {
            spacing: 0
            function openDialog(which) {
                if (which === "profile") profileDialog.open();
            }
            FormCard.FormHeader { title: "Profiles" }
            FormCard.FormCard {
                Repeater {
                    model: Roon.profiles
                    delegate: ColumnLayout {
                        id: profWrap
                        required property var modelData
                        required property int index
                        readonly property bool current: !!modelData && modelData.id === Roon.profileId
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator { visible: profWrap.index > 0 }
                        ChooseRow {
                            current: profWrap.current
                            text: profWrap.modelData.name
                            description: profWrap.current ? "Library, history and picks are this profile's." : ""
                            onClicked: if (!profWrap.current) Roon.chooseProfile(profWrap.modelData.id)
                            trailing: Controls.ToolButton {
                                icon.name: "document-edit"
                                display: Controls.AbstractButton.IconOnly
                                text: "Edit profile"
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: text
                                onClicked: {
                                    page.editProfileOid = String(profWrap.modelData.oid || profWrap.modelData.id || "");
                                    profileDialog.value1 = profWrap.modelData.name || "";
                                    profileDialog.value2 = "";
                                    profileDialog.open();
                                }
                            }
                        }
                    }
                }
                FormCard.FormDelegateSeparator { visible: (Roon.profiles || []).length > 0 }
                FormCard.FormButtonDelegate {
                    text: "Create profile"
                    description: "Each profile keeps its own history, favorites, tags and picks."
                    icon.name: "list-add-user"
                    onClicked: {
                        page.editProfileOid = "";
                        profileDialog.value1 = "";
                        profileDialog.value2 = "";
                        profileDialog.open();
                    }
                }
            }

            SettingsFieldsDialog {
                id: profileDialog
                readonly property bool editing: page.editProfileOid !== ""
                title: editing ? "Edit profile" : "Create profile"
                label1: "Name"
                second: !editing
                label2: "Birth date (optional, YYYY-MM-DD)"
                acceptText: editing ? "Save" : "Create"
                extraText: editing && (Roon.profiles || []).length > 1 ? "Delete profile" : ""
                extraIcon: "edit-delete"
                onSubmitted: (first, birth) => {
                    if (editing) Roon.renameProfile(page.editProfileOid, first);
                    else Roon.createProfile(first, birth);
                }
                onExtra: Roon.deleteProfile(page.editProfileOid)
            }
        }
    }

    // ------------------------------------------------------------------ Folders
    Component {
        id: storageSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "storage") storageDialog.openAdd();
                else if (which === "storageedit") { const l = (Roon.storage.locations || []).find(x => x.canEditOptions); if (l) storageDialog.openEdit(l); }
                else if (which === "storagepicker") { storageDialog.openAdd(); storageDialog.openPicker(); }
                else if (which === "storageshare") storageShare.open();
            }
            FormCard.FormHeader { title: "Folders" }
            FormCard.FormCard {
                FormCard.FormTextDelegate {
                    text: "Roon will monitor folders for new music."
                    description: "Your files are left in the folder and won't be copied or modified in any way, unless you explicitly choose to add or delete them from your library."
                }
                Repeater {
                    id: locList
                    model: page.storageInfo.locations || []
                    delegate: ColumnLayout {
                        id: loc
                        required property var modelData
                        readonly property bool hasMenu: modelData.canRescan || modelData.canEnableDisable || modelData.canEditLocation || modelData.canEditOptions || modelData.canRemove
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator {}
                        FormCard.AbstractFormDelegate {
                            Layout.fillWidth: true
                            hoverEnabled: false
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Kirigami.Icon {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                    source: loc.modelData.type === "CIFSShare" ? "folder-network" : "folder"
                                    opacity: loc.modelData.isEnabled ? 1 : 0.5
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Controls.Label { Layout.fillWidth: true; text: loc.modelData.name || "Folder"; elide: Text.ElideRight }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        visible: !!loc.modelData.path
                                        text: loc.modelData.path || ""
                                        elide: Text.ElideMiddle
                                        font: Ui.smallFont
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: page.locationState(loc.modelData)
                                        wrapMode: Text.Wrap
                                        font: Ui.smallFont
                                        color: !loc.modelData.isOnline && loc.modelData.isEnabled ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                                    }
                                }
                                Controls.ToolButton {
                                    id: locMore
                                    visible: loc.hasMenu
                                    icon.name: "overflow-menu"
                                    text: "More"
                                    display: Controls.AbstractButton.IconOnly
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: text
                                    onClicked: locMenu.popup(locMore, locMore.width - locMenu.width, locMore.height)
                                    SheetMenu {
                                        id: locMenu
                                        Controls.MenuItem {
                                            visible: !!loc.modelData.canRescan
                                            height: visible ? implicitHeight : 0
                                            text: "Force rescan"
                                            icon.name: "view-refresh"
                                            onTriggered: Roon.muse("storageRescan", { oid: loc.modelData.oid })
                                        }
                                        Controls.MenuItem {
                                            visible: !!loc.modelData.canEnableDisable
                                            height: visible ? implicitHeight : 0
                                            text: loc.modelData.isEnabled ? "Disable" : "Enable"
                                            icon.name: loc.modelData.isEnabled ? "media-playback-pause" : "media-playback-start"
                                            onTriggered: Roon.muse(loc.modelData.isEnabled ? "storageDisable" : "storageEnable", { oid: loc.modelData.oid })
                                        }
                                        Controls.MenuItem {
                                            visible: !!loc.modelData.canEditLocation || !!loc.modelData.canEditOptions
                                            height: visible ? implicitHeight : 0
                                            text: "Edit"
                                            icon.name: "document-edit"
                                            onTriggered: storageDialog.openEdit(loc.modelData)
                                        }
                                        Controls.MenuItem {
                                            visible: !!loc.modelData.canRemove
                                            height: visible ? implicitHeight : 0
                                            text: "Remove"
                                            icon.name: "edit-delete"
                                            onTriggered: { page.removeLocation = loc.modelData; removeStorage.open(); }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Add folder"
                    icon.name: "folder-new"
                    onClicked: storageDialog.openAdd()
                }
            }

            SettingsStorageDialog { id: storageDialog }
            StorageShareDialog { id: storageShare }
            Kirigami.PromptDialog {
                id: removeStorage
                title: "Remove folder?"
                subtitle: page.removeLocation ? "Roon will stop monitoring \"" + (page.removeLocation.name || "this folder") + "\" and remove its tracks from your library. Your files are left in the folder." : ""
                standardButtons: Kirigami.Dialog.NoButton
                customFooterActions: [
                    Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: removeStorage.close() },
                    Kirigami.Action {
                        text: "Remove"
                        icon.name: "edit-delete"
                        onTriggered: { if (page.removeLocation) Roon.muse("storageRemove", { oid: page.removeLocation.oid }); removeStorage.close(); }
                    }
                ]
            }
        }
    }

    // ------------------------------------------------------------------ Extensions
    Component {
        id: extensionsSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "auth") authDialog.open();
            }
            FormCard.FormHeader { title: "Extensions" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "Auto-approve Loom & DMS"
                    description: "Automatically enable Loom and DMS Roon extensions when detected."
                    checked: Roon.autoApproveExtensions
                    onToggled: Roon.autoApproveExtensions = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Authorizations"
                    description: {
                        const n = (Roon.extensionAuthorizations || []).length;
                        return n === 0 ? "No saved authorizations." : n === 1 ? "1 authorized extension" : n + " authorized extensions";
                    }
                    icon.name: "dialog-password"
                    onClicked: authDialog.open()
                }
                Repeater {
                    id: extList
                    model: Roon.extensions
                    delegate: ColumnLayout {
                        id: extWrap
                        required property var modelData
                        readonly property bool isSelf: modelData.extensionId === Roon.selfExtensionId
                        // Roon's rule: Enable when it needs authorizing (or you turned it off here), else Pair when it
                        // needs pairing, else Disable (never for Loom itself).
                        readonly property string action: (modelData.needsAuthorization || modelData.userDisabled) ? "enable"
                                                        : modelData.needsPairing ? "pair" : isSelf ? "" : "disable"
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator {}
                        FormCard.AbstractFormDelegate {
                            Layout.fillWidth: true
                            hoverEnabled: false
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: (extWrap.modelData.name || extWrap.modelData.extensionId || "") + (extWrap.modelData.version ? " · " + extWrap.modelData.version : "")
                                        elide: Text.ElideRight
                                    }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        visible: !!extWrap.modelData.publisher
                                        text: extWrap.modelData.publisher || ""
                                        font: Ui.smallFont
                                        color: Kirigami.Theme.disabledTextColor
                                        elide: Text.ElideRight
                                    }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: extWrap.modelData.status || (extWrap.action === "pair" ? "Needs pairing" : extWrap.action === "enable" ? "Waiting for approval" : "")
                                        visible: text !== ""
                                        font: Ui.smallFont
                                        color: extWrap.modelData.statusIsError ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                                        wrapMode: Text.Wrap
                                    }
                                }
                                Controls.Button {
                                    visible: extWrap.action !== ""
                                    highlighted: extWrap.action === "enable" || extWrap.action === "pair"
                                    text: extWrap.action === "enable" ? "Enable" : extWrap.action === "pair" ? "Pair" : "Disable"
                                    onClicked: {
                                        if (extWrap.action === "enable") Roon.authorizeExtension(extWrap.modelData.oid);
                                        else if (extWrap.action === "pair") Roon.pairExtension(extWrap.modelData.oid);
                                        else if (extWrap.action === "disable") Roon.deauthorizeExtension(extWrap.modelData.oid);
                                    }
                                }
                            }
                        }
                    }
                }
                FormCard.FormDelegateSeparator { visible: extList.count === 0 }
                FormCard.FormTextDelegate {
                    visible: extList.count === 0
                    text: "No extensions discovered"
                    description: "Roon extensions running on your network appear here."
                }
            }

            SettingsAuthorizationsDialog { id: authDialog }
        }
    }

    // ------------------------------------------------------------------ Setup: this app's own display settings
    Component {
        id: appearanceSection
        ColumnLayout {
            spacing: 0
            FormCard.FormHeader { title: "Appearance" }
            FormCard.FormCard {
                // KDE color schemes (KColorSchemeManager), so dark mode works off Plasma too; on Plasma
                // "Default" follows the system's scheme.
                FormCard.FormComboBoxDelegate {
                    text: "Color scheme"
                    model: ColorSchemes.schemes
                    textRole: "name"
                    valueRole: "id"
                    currentIndex: Math.max(0, ColorSchemes.schemes.findIndex(s => s.id === ColorSchemes.activeId))
                    onActivated: index => ColorSchemes.activate(ColorSchemes.schemes[index].id)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormComboBoxDelegate {
                    text: "Text size"
                    description: "Makes the text in this window bigger or smaller."
                    readonly property var scales: [0.85, 1.0, 1.15, 1.3, 1.5]
                    model: ["Small", "Normal", "Large", "Larger", "Largest"]
                    currentIndex: { let b = 1; for (let i = 0; i < scales.length; i++) if (Math.abs(scales[i] - ClientPrefs.textScale) < Math.abs(scales[b] - ClientPrefs.textScale)) b = i; return b; }
                    onActivated: index => ClientPrefs.textScale = scales[index]
                }
                FormCard.FormDelegateSeparator { visible: !Kirigami.Settings.isMobile }
                FormCard.FormSwitchDelegate {
                    visible: !Kirigami.Settings.isMobile
                    text: "Hide the mouse pointer"
                    description: "Over this window; for a display with no mouse."
                    checked: ClientPrefs.hidePointer
                    onToggled: ClientPrefs.hidePointer = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    id: clearCache
                    property real bytes: ClientPrefs.imageCacheBytes()
                    text: "Clear image cache"
                    description: bytes > 0 ? "Covers and photos saved from the Core use " + (bytes / 1048576).toFixed(1) + " MB." : "The image cache is empty."
                    icon.name: "edit-clear-history"
                    enabled: bytes > 0
                    onClicked: { ClientPrefs.clearImageCache(); bytes = ClientPrefs.imageCacheBytes(); }
                }
            }
        }
    }

    // ------------------------------------------------------------------ General
    Component {
        id: generalSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "album") albumDisplayDialog.open();
                if (which === "languages") languagesDialog.open();
                if (which === "editorial") editorialDialog.open();
            }

            // ------------------------------------------------------------------ Browsing
            FormCard.FormHeader { title: "Browsing" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "Always show the sidebar (when space permits)"
                    description: "Tab switches it any time."
                    checked: Roon.railStartsExpanded
                    onToggled: Roon.railStartsExpanded = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Customize album display"
                    description: page.albumDisplaySummary()
                    icon.name: "view-list-icons"
                    onClicked: albumDisplayDialog.open()
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Allow for more covers and photos"
                    description: "Smaller grid cells so more albums and artists fit on screen."
                    checked: !!Roon.prefs.allowMoreCovers
                    onToggled: Roon.setPref("allowMoreCovers", checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Show scroll-to-top button"
                    description: "A floating button that jumps back to the top of long pages."
                    checked: Roon.prefs.showScrollToTop !== false
                    onToggled: Roon.setPref("showScrollToTop", checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Show Essentials on artist pages"
                    description: "Shows a strip on artist pages, with quick access to the artist's Essentials."
                    checked: Roon.prefs.showEssentials !== false
                    onToggled: Roon.setPref("showEssentials", checked)
                }
                FormCard.FormButtonDelegate {
                    readonly property int hiddenCount: Number(Roon.artistExtras.essentialsHiddenCount) || 0
                    text: "Show Essentials for all artists"
                    description: hiddenCount > 0 ? (hiddenCount === 1 ? "1 artist has Essentials hidden." : hiddenCount + " artists have Essentials hidden.") : "No artist has Essentials hidden."
                    enabled: hiddenCount > 0
                    onClicked: { Roon.showEssentialsForAllArtists(); Roon.loadEssentialsHiddenCount(); }
                    Component.onCompleted: Roon.loadEssentialsHiddenCount()
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Show hidden tracks and albums"
                    description: "Library views list what you hid too."
                    checked: !!Roon.prefs.showHidden
                    onToggled: Roon.setPref("showHidden", checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Folder browser shows cover art when available"
                    description: "Folders with an album cover show it instead of the folder icon."
                    checked: Roon.prefs.folderArt === true
                    onToggled: Roon.setPref("folderArt", checked)
                }
                FormCard.FormDelegateSeparator {}
                ChoiceRow {
                    text: "Show composer credits"
                    description: "Which credit lines tracks show."
                    opts: [{ text: "Less", value: "less" }, { text: "Default", value: "default" }, { text: "More", value: "more" }, { text: "Always", value: "always" }]
                    current: Roon.composerCredits
                    onChosen: value => Roon.composerCredits = value
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Languages for artist and album names"
                    description: page.languagesSummary()
                    icon.name: "preferences-desktop-locale"
                    onClicked: languagesDialog.open()
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Editorial sources"
                    description: page.editorialSummary()
                    icon.name: "view-readermode"
                    onClicked: editorialDialog.open()
                }
            }

            // ------------------------------------------------------------------ Playlists
            FormCard.FormHeader { title: "Playlists" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "Show playlists in the sidebar"
                    checked: Roon.playlistsInRail
                    onToggled: Roon.playlistsInRail = checked
                }
            }

            // ------------------------------------------------------------------ Desktop integration
            FormCard.FormHeader { title: "Desktop integration" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "MPRIS media controls"
                    description: Roon.mprisStatus.autoDisabled
                        ? "Auto-disabled because the DMS Roon extension (org.mpris.MediaPlayer2.roon) is active."
                        : Roon.mprisStatus.active
                        ? "Active on D-Bus (org.mpris.MediaPlayer2.loom)."
                        : "Expose playback controls and metadata to desktop media applets and lockscreens."
                    checked: Roon.mprisStatus.enabled !== undefined ? !!Roon.mprisStatus.enabled : true
                    onToggled: Roon.setMprisEnabled(checked)
                }
            }


            SettingsAlbumDisplayDialog { id: albumDisplayDialog }
            SettingsOrderedDialog {
                id: languagesDialog
                title: "Languages for artist and album names"
                intro: "Roon will display artist and album names in the languages you can read. Order the list below to reflect which languages you're most comfortable with."
                source: Roon.nameLanguages || []
                keepOne: true
                labelOf: item => String(item.native || item.tag || "")
                onCommit: list => Roon.nameLanguages = list
            }
            SettingsOrderedDialog {
                id: editorialDialog
                title: "Editorial sources"
                intro: "Roon can display long form text like album descriptions and artist biographies from multiple sources."
                source: Roon.editorialList || []
                labelOf: item => String(item.name || item.source || "")
                overlineOf: item => {
                    const s = item.source || "", c = s.indexOf(":");
                    return c >= 0 ? s.slice(c + 1).toUpperCase() : "";
                }
                onCommit: list => Roon.editorialList = list
            }
        }
    }

    // ------------------------------------------------------------------ Album page and sort
    Component {
        id: albumpageSection
        ColumnLayout {
            spacing: 0
            // ------------------------------------------------------------------ Album page
            FormCard.FormHeader { title: "Album page" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "Show track numbers"
                    description: "Before each track title."
                    checked: Roon.showTrackNumbers
                    onToggled: Roon.showTrackNumbers = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Show playlist links"
                    description: "Under each track: the playlists it is in."
                    checked: Roon.showPlaylistLinks
                    onToggled: Roon.showPlaylistLinks = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Show track tag links"
                    description: "Under each track: its tags."
                    checked: Roon.showTagLinks
                    onToggled: Roon.showTagLinks = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSwitchDelegate {
                    text: "Show library counts for recordings"
                    description: "On album tracks: count only the recordings in your library, not streaming ones."
                    checked: !!Roon.prefs.libraryCounts
                    onToggled: Roon.setPref("libraryCounts", checked)
                }
            }

            // ------------------------------------------------------------------ Sort
            FormCard.FormHeader { title: "Sort" }
            FormCard.FormCard {
                ChoiceRow {
                    text: "Album dates for sorting"
                    opts: [{ text: "Original release date", value: "original" }, { text: "Release date", value: "release" }]
                    current: Roon.prefs.albumDates
                    onChosen: value => Roon.setPref("albumDates", value)
                }
                FormCard.FormDelegateSeparator {}
                ChoiceRow {
                    text: "Name for artist sorting"
                    opts: [{ text: "First name", value: "first" }, { text: "Last name", value: "last" }]
                    current: Roon.prefs.artistSort
                    onChosen: value => Roon.setPref("artistSort", value)
                }
                FormCard.FormDelegateSeparator {}
                ChoiceRow {
                    text: "Name for composer sorting"
                    opts: [{ text: "First name", value: "first" }, { text: "Last name", value: "last" }]
                    current: Roon.prefs.composerSort
                    onChosen: value => Roon.setPref("composerSort", value)
                }
                FormCard.FormDelegateSeparator {}
                ChoiceRow {
                    text: "Name for compilation sorting"
                    opts: [{ text: "Use album title", value: "title" }, { text: "Use \"Various Artists\"", value: "various" }]
                    current: Roon.prefs.compilationSort
                    onChosen: value => Roon.setPref("compilationSort", value)
                }
            }


        }
    }

    // ------------------------------------------------------------------ Listen Later and streaming
    Component {
        id: listenlaterSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "listenlater") listenLaterDialog.open();
            }
            // ------------------------------------------------------------------ Listen Later
            FormCard.FormHeader { title: "Listen Later" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "Show Listen Later on Home"
                    description: "A Listen Later card after Recent activity."
                    checked: Roon.listenLaterOnHome
                    onToggled: Roon.listenLaterOnHome = checked
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Customize when items are marked as played"
                    description: page.listenLaterSummary()
                    icon.name: "clock"
                    onClicked: listenLaterDialog.open()
                }
            }

            // ------------------------------------------------------------------ Streaming content
            // These two live on the Core (Library object). Roon shows the section only when the Core says
            // streaming content preferences are supported; while disconnected it stays, disabled.
            FormCard.FormHeader { title: "Streaming content"; visible: !Roon.corePrefs.loaded || !!Roon.corePrefs.supported }
            FormCard.FormCard {
                visible: !Roon.corePrefs.loaded || !!Roon.corePrefs.supported
                FormCard.FormSectionText {
                    text: "Choose what content your Roon Server prioritizes for radio, artist discographies, search results, and other recommendation features in Roon. "
                        + "When available, Roon will always feature the highest quality content from your library."
                        + (Roon.corePrefs.loaded ? "" : " These settings live on the Core; they show once Loom is connected.")
                }
                FormCard.FormSwitchDelegate {
                    enabled: !!Roon.corePrefs.loaded
                    text: "Prefer edited versions (\"Clean\")"
                    description: "This does not block access to explicit content."
                    checked: !!Roon.corePrefs.preferEdited
                    onToggled: Roon.setCorePref("preferEdited", checked)
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormSectionText { text: "How would you like Roon to treat MQA encoded content?" }
                Repeater {
                    model: [{ value: "Prefer", text: "Prefer MQA over anything else" },
                            { value: "Default", text: "Treat MQA as better than CD quality, but not as good as lossless hi-res content" },
                            { value: "Avoid", text: "Treat MQA as worse than CD quality, but not as bad as lossy codecs" },
                            { value: "ReallyAvoid", text: "Prefer anything else over MQA" }]
                    delegate: ChooseRow {
                        required property var modelData
                        enabled: !!Roon.corePrefs.loaded
                        current: !!Roon.corePrefs.loaded && Roon.corePrefs.mqa === modelData.value
                        text: modelData.text
                        onClicked: if (!current) Roon.setCorePref("mqa", modelData.value)
                    }
                }
            }


            SettingsListenLaterDialog { id: listenLaterDialog }
        }
    }

    // ------------------------------------------------------------------ Audio
    Component {
        id: audioSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "raatname") raatNameDialog.open();
                if (which === "raatflector") raatflectorDialog.open();
                if (which === "zone") renameZoneDialog.open();
            }
            FormCard.FormHeader { title: "Built-in audio output (RAAT)" }
            FormCard.FormCard {
                FormCard.FormSwitchDelegate {
                    text: "Native RAAT endpoint"
                    description: !Roon.raatEndpoint.compiled
                        ? "Built without libraat-endpoint.so support."
                        : Roon.raatEndpoint.error
                        ? String(Roon.raatEndpoint.error)
                        : Roon.raatEndpoint.running
                        ? "Running as \"" + (Roon.raatEndpoint.effectiveName || "Loom") + "\" on port " + Roon.raatEndpoint.managerPort + (Roon.raatEndpoint.raatflectorServer ? " · RAATflector active" : "")
                        : "Expose this device as a Roon Ready audio output using libraat-endpoint.so."
                    enabled: !!Roon.raatEndpoint.compiled
                    checked: !!Roon.raatEndpoint.enabled
                    onToggled: Roon.setRaatEndpointConfig({ enabled: checked })
                }
                FormCard.FormDelegateSeparator { visible: !!Roon.raatEndpoint.compiled }
                ChoiceRow {
                    visible: !!Roon.raatEndpoint.compiled
                    text: "Audio backend"
                    description: Roon.raatEndpoint.backend === "alsa"
                        ? "Direct ALSA hw: (bit-perfect PCM)."
                        : "PipeWire user-process mode (follows the desktop's default output)."
                    opts: Roon.raatEndpoint.hasPipeWire === false ? [{ text: "ALSA", value: "alsa" }] : [{ text: "PipeWire", value: "pipewire" }, { text: "ALSA", value: "alsa" }]
                    current: Roon.raatEndpoint.backend || "pipewire"
                    onChosen: value => Roon.setRaatEndpointConfig({ backend: value })
                }
                FormCard.FormDelegateSeparator { visible: !!Roon.raatEndpoint.compiled }
                FormCard.FormButtonDelegate {
                    visible: !!Roon.raatEndpoint.compiled
                    text: "Endpoint name"
                    description: Roon.raatEndpoint.effectiveName || "Loom"
                    icon.name: "document-edit"
                    onClicked: {
                        raatNameDialog.value1 = (Roon.raatEndpoint && Roon.raatEndpoint.name) || "";
                        raatNameDialog.open();
                    }
                }
                FormCard.FormDelegateSeparator { visible: !!Roon.raatEndpoint.compiled && !!Roon.raatEndpoint.hasRaatflector }
                FormCard.FormButtonDelegate {
                    visible: !!Roon.raatEndpoint.compiled && !!Roon.raatEndpoint.hasRaatflector
                    text: "RAATflector (Tailscale / VPN)"
                    description: Roon.raatEndpoint.raatflectorServer
                        ? Roon.raatEndpoint.raatflectorServer + (Roon.raatEndpoint.raatflectorToken ? " (token set)" : "")
                        : "Disabled (LAN multicast only). Set a RAATflector server for playback over Tailscale."
                    icon.name: "network-vpn"
                    onClicked: {
                        raatflectorDialog.value1 = (Roon.raatEndpoint && Roon.raatEndpoint.raatflectorServer) || "";
                        raatflectorDialog.value2 = (Roon.raatEndpoint && Roon.raatEndpoint.raatflectorToken) || "";
                        raatflectorDialog.open();
                    }
                }
            }

            // ------------------------------------------------------------------ Audio outputs
            FormCard.FormHeader { title: "Audio outputs" }
            FormCard.FormCard {
                visible: (Roon.audioDevices || []).length === 0
                FormCard.FormTextDelegate {
                    text: Roon.internalLink === "connected" ? "No audio devices reported by Roon Core." : "Audio devices appear once Loom is connected to your Roon Core."
                }
            }
            Repeater {
                model: Roon.audioDevices || []
                delegate: ColumnLayout {
                    id: hostSec
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    FormCard.FormHeader {
                        title: hostSec.modelData.host
                            + (hostSec.modelData.ip ? " · " + hostSec.modelData.ip : "")
                            + (hostSec.modelData.version ? " · RAAT " + hostSec.modelData.version : "")
                    }
                    FormCard.FormCard {
                        Repeater {
                            id: devRep
                            model: hostSec.modelData.devices || []
                            delegate: ColumnLayout {
                                id: devWrap
                                required property var modelData
                                required property int index
                                readonly property bool devEnabled: !!modelData.enabled
                                readonly property bool devHasZone: !!modelData.hasZone
                                readonly property bool devStuck: devEnabled && !devHasZone
                                readonly property bool canUse: devHasZone && !!modelData.zoneId && modelData.zoneId !== Roon.currentZoneId
                                readonly property bool canRename: devHasZone && !!modelData.zoneOid
                                Layout.fillWidth: true
                                spacing: 0
                                FormCard.FormDelegateSeparator { visible: devWrap.index > 0 }
                                FormCard.FormTextDelegate {
                                    text: devWrap.modelData.zoneName ? devWrap.modelData.zoneName + " (" + devWrap.modelData.name + ")" : devWrap.modelData.name
                                    description: {
                                        const parts = [];
                                        if (devWrap.modelData.kind) parts.push(devWrap.modelData.kind);
                                        if (devWrap.modelData.ip) parts.push(devWrap.modelData.ip);
                                        if (devWrap.devStuck) parts.push("Enabling… (stuck)");
                                        else if (devWrap.devEnabled) parts.push("Enabled");
                                        else parts.push("Disabled");
                                        return parts.join(" · ");
                                    }
                                    trailing: RowLayout {
                                        spacing: Kirigami.Units.smallSpacing
                                        Controls.Button {
                                            text: devWrap.devEnabled ? "Disable" : "Enable"
                                            highlighted: !devWrap.devEnabled
                                            onClicked: devWrap.devEnabled
                                                ? Roon.disableAudioDevice(devWrap.modelData.oid, devWrap.modelData.deviceType)
                                                : Roon.enableAudioDevice(devWrap.modelData.oid, devWrap.modelData.deviceType)
                                        }
                                        Controls.ToolButton {
                                            visible: devWrap.canUse || devWrap.canRename || devWrap.devStuck
                                            icon.name: "overflow-menu"
                                            display: Controls.AbstractButton.IconOnly
                                            text: "More"
                                            Controls.ToolTip.visible: hovered
                                            Controls.ToolTip.text: text
                                            onClicked: devMenu.popup(this, 0, height)
                                            SheetMenu {
                                                id: devMenu
                                                Controls.MenuItem {
                                                    visible: devWrap.canUse
                                                    height: visible ? implicitHeight : 0
                                                    text: "Use zone"
                                                    icon.name: "media-playback-start"
                                                    onTriggered: Roon.currentZoneId = devWrap.modelData.zoneId
                                                }
                                                Controls.MenuItem {
                                                    visible: devWrap.canRename
                                                    height: visible ? implicitHeight : 0
                                                    text: "Rename zone"
                                                    icon.name: "document-edit"
                                                    onTriggered: {
                                                        page.renameZoneOid = String(devWrap.modelData.zoneOid);
                                                        renameZoneDialog.value1 = devWrap.modelData.zoneName || devWrap.modelData.name || "";
                                                        renameZoneDialog.open();
                                                    }
                                                }
                                                Controls.MenuItem {
                                                    visible: devWrap.devStuck
                                                    height: visible ? implicitHeight : 0
                                                    text: "Reset"
                                                    icon.name: "view-refresh"
                                                    onTriggered: Roon.resetAudioDevice(devWrap.modelData.oid, devWrap.modelData.deviceType)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            SettingsFieldsDialog {
                id: raatNameDialog
                title: "RAAT endpoint name"
                message: "How this device appears under Roon's Settings › Audio. Leave blank to use the default hostname."
                label1: "Name"
                needFirst: false
                onSubmitted: first => Roon.setRaatEndpointConfig({ name: first })
            }
            SettingsFieldsDialog {
                id: raatflectorDialog
                title: "RAATflector (Tailscale / VPN)"
                message: "Reflects Roon SOOD discovery across Tailscale or L3 VPNs. Audio and clock traffic still go directly peer-to-peer."
                label1: "Server address (host:port, default port 9004)"
                second: true
                label2: "Shared token (optional)"
                secret2: true
                needFirst: false
                extraText: Roon.raatEndpoint && Roon.raatEndpoint.raatflectorServer ? "Disable" : ""
                extraIcon: "network-disconnect"
                onSubmitted: (server, token) => Roon.setRaatEndpointConfig({ raatflectorServer: server, raatflectorToken: token })
                onExtra: Roon.setRaatEndpointConfig({ raatflectorServer: "", raatflectorToken: "" })
            }
            SettingsFieldsDialog {
                id: renameZoneDialog
                title: "Rename zone"
                label1: "Name"
                onSubmitted: first => { if (page.renameZoneOid) Roon.renameAudioZone(page.renameZoneOid, first); }
            }
        }
    }

    // ------------------------------------------------------------------ About
    Component {
        id: aboutSection
        ColumnLayout {
            spacing: 0
            UpdatesCard { Layout.fillWidth: true }
            FormCard.FormHeader { title: "About" }
            FormCard.FormCard {
                FormCard.FormButtonDelegate {
                    text: "About Loom " + Qt.application.version
                    icon.name: "help-about"
                    onClicked: if (Router.window) Router.window.showPage("about", "")
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: "Credits"
                    description: "Protocol work builds on roon-api-reverse-engineering (MIT), deep-roon-mcp (Apache-2.0) and rust-roon-api (MIT). "
                               + "Native RAAT audio via raat-endpoint (GPL-3.0-or-later). "
                               + "Looks from KDE's Kirigami and Breeze. App icon: Lucide Spool (ISC)."
                }
            }

        }
    }

}
