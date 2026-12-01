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
    readonly property var dialogSection: ({ core: "core", profile: "profiles", profileedit: "profiles", extsettings: "extensions", playactions: "playactions", auth: "extensions", album: "general", hiddenhelp: "general", listenlater: "listenlater",
        languages: "general", editorial: "general", raatname: "audio", raatflector: "audio", zone: "audio",
        storage: "storage", storageedit: "storage", storagepicker: "storage", storageshare: "storage", storageremove: "storage",
        itunesremove: "storage", addmusic: "storage", folders: "storage", importdrop: "storage", importpicker: "storage", importdups: "storage", importerror: "storage" })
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
    // Roon's "Streaming service preference" (serverSettings.streaming: supported, value, options [{value, label}]).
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
    Component { id: playActionsSection; PlayActionsSection {} }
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
            // Roon's server card heading: "This <device>" for a server on this machine, else the server's name
            // with its address.
            FormCard.FormHeader {
                readonly property var core: (Roon.cores || []).find(c => c.id === Roon.coreId)
                readonly property string host: core ? String(core.host || "") : ""
                title: host === "127.0.0.1" || host === "localhost" || host === "::1" ? "This computer"
                     : Roon.coreName ? Roon.coreName + (host !== "" ? " · " + host : "") : "Roon Core"
            }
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
                FormCard.FormDelegateSeparator {}
                // Roon's `settings_server_disconnect`: drop this server and go back to the Core chooser (the
                // remembered choice and a typed-in address are cleared, the Cores found on the network are listed).
                FormCard.FormButtonDelegate {
                    text: "Disconnect"
                    description: "Choose a different Roon Server."
                    icon.name: "dialog-close"
                    onClicked: Roon.connectManualCore("")
                }
            }
            NeedHelpDialog { id: coreDialog }
        }
    }

    // ------------------------------------------------------------------ Profiles (settings/ProfilesSection.qml)
    Component { id: profilesSection; ProfilesSection {} }

    // ------------------------------------------------------------------ Folders (settings/StorageSection.qml); ImportFlow hosts the import dialogs for the screenshot hooks
    Component {
        id: storageSection
        ColumnLayout {
            spacing: 0
            function openDialog(which) { folders.openDialog(which); flow.openDialog(which); }
            StorageSection { id: folders; Layout.fillWidth: true }
            ImportFlow { id: flow; autoDuplicates: false }
        }
    }

    // ------------------------------------------------------------------ Extensions (settings/ExtensionsSection.qml)
    Component { id: extensionsSection; ExtensionsSection {} }

    // ------------------------------------------------------------------ Setup: this app's own display settings (settings/AppearanceSection.qml)
    Component { id: appearanceSection; AppearanceSection {} }

    // ------------------------------------------------------------------ General
    Component {
        id: generalSection
        ColumnLayout {
            spacing: 0
            // Screenshot / deep-link hook: open one of this section's dialogs by name.
            function openDialog(which) {
                if (which === "album") albumDisplayDialog.open();
                if (which === "hiddenhelp") hiddenHelp.open();
                if (which === "languages") languagesDialog.open();
                if (which === "editorial") editorialDialog.open();
            }

            // ------------------------------------------------------------------ Language (Roon's `$languages` dropdown)
            FormCard.FormHeader { title: "Language" }
            FormCard.FormCard {
                FormCard.FormComboBoxDelegate {
                    id: languageRow
                    text: "Language"
                    model: ClientOptions.languages
                    textRole: "name"
                    valueRole: "code"
                    currentIndex: Math.max(0, ClientOptions.languages.findIndex(l => l.code === ClientOptions.language))
                    onActivated: index => {
                        const code = ClientOptions.languages[index].code;
                        if (code === ClientOptions.language)
                            return;
                        ClientOptions.setLanguage(code);
                        languageChanged.open();
                    }
                }
                FormCard.FormDelegateSeparator {}
                FormCard.FormButtonDelegate {
                    text: "Help translate Roon"
                    icon.name: "preferences-desktop-locale"
                    onClicked: Qt.openUrlExternally("http://go.roonlabs.com/Roon/help-translate")
                }
            }
            SettingsRestartDialog {
                id: languageChanged
                title: "Language changed"
                subtitle: "You must restart Loom for the language change to go into effect."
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
                // Drops authoring (Roon-Labs creators' build): shown only while the switch above is on.
                FormCard.FormSwitchDelegate {
                    visible: Roon.prefs.showEssentials !== false
                    text: "Show Drops creation suggestions"
                    description: "Points out tracks in your library that do not have Drops yet."
                    checked: Roon.prefs.dropsCreationSuggestions !== false
                    onToggled: Roon.setPref("dropsCreationSuggestions", checked)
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
                    // Roon's help icon (`win_show_hidden_help`).
                    trailing: Controls.ToolButton {
                        icon.name: "help-contextual"
                        display: Controls.AbstractButton.IconOnly
                        text: "Help"
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: text
                        onClicked: hiddenHelp.open()
                    }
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


            Kirigami.PromptDialog {
                id: hiddenHelp
                title: "Show hidden tracks and albums"
                subtitle: "Tracks and albums may be hidden manually or because they have been automatically flagged as duplicates. By default, Roon does not display these items. Setting this option to \"Yes\" will cause hidden tracks and albums to be shown."
                standardButtons: Kirigami.Dialog.Ok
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
            // The streaming service preference lives in serverSettings, which the Core fills on coreLoad.
            Component.onCompleted: Roon.muse("coreLoad")
            // Roon's "Streaming service preference" (serverSettings.streaming: supported, value, options [{value, label}]).
            readonly property var streamingPref: {
                const ss = Roon.serverSettings;
                if (ss === undefined || ss === null || ss.streaming === undefined)
                    return ({});
                return ss.streaming;
            }
            readonly property var streamingOptions: {
                const out = [];
                const list = streamingPref.options === undefined ? [] : streamingPref.options;
                for (const o of list)
                    out.push({ text: o.label, value: o.value });
                return out;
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
                // Roon shows the dropdown when the Core supports preferences v2 and a streaming service is signed in.
                ChoiceRow {
                    visible: !!streamingPref.supported
                    text: "Streaming service preference"
                    opts: streamingOptions
                    current: streamingPref.value
                    onChosen: value => Roon.muse("corePreferredStreamingService", { value: value })
                }
                FormCard.FormDelegateSeparator { visible: !!streamingPref.supported }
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
        AboutSection {}
    }

}
