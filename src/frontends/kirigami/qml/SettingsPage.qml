import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings, in Roon's order: the Core and its profile, extensions, how Loom looks, then Roon's
// Settings > General (browsing, album page, sort, Listen Later, streaming content), the desktop
// and the audio outputs. Every row works; the Core's own settings stay in Roon.
FormCard.FormCardPage {
    id: page
    title: "Settings"

    property string editProfileOid: ""
    property string renameZoneOid: ""

    // Screenshot / deep-link hook: open one of the page's dialogs by name.
    function openDialog(which) {
        const d = { core: coreDialog, profile: profileDialog, auth: authDialog, album: albumDisplayDialog,
                    listenlater: listenLaterDialog, languages: languagesDialog, editorial: editorialDialog,
                    raatname: raatNameDialog, raatflector: raatflectorDialog, zone: renameZoneDialog }[which];
        if (d) d.open();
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

    // ------------------------------------------------------------------ Roon Core
    FormCard.FormHeader { title: "Roon Core" }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: Roon.coreName || "No Core yet"
            description: Roon.coreVersion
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
            text: "Core address"
            description: Roon.manualCoreHost !== "" ? Roon.manualCoreHost + " (manual unicast + auto-detect)" : "Auto-detect (multicast / broadcast)"
            icon.name: "network-connect"
            onClicked: {
                coreDialog.value1 = Roon.manualCoreHost;
                coreDialog.open();
            }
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

    // ------------------------------------------------------------------ Profiles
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

    // ------------------------------------------------------------------ Extensions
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
                readonly property bool needsAction: !!modelData.needsPairing || !!modelData.needsAuthorization || !modelData.isEnabled
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator {}
                FormCard.FormTextDelegate {
                    text: (extWrap.modelData.name || extWrap.modelData.extensionId || "")
                          + (extWrap.modelData.version ? " · " + extWrap.modelData.version : "")
                    description: {
                        const parts = [];
                        if (extWrap.modelData.publisher) parts.push(extWrap.modelData.publisher);
                        if (extWrap.modelData.status) parts.push(extWrap.modelData.status);
                        else if (extWrap.modelData.needsPairing) parts.push("Needs pairing");
                        else if (extWrap.needsAction) parts.push("Waiting for approval");
                        else parts.push("Enabled");
                        return parts.join(" · ");
                    }
                    trailing: Controls.Button {
                        enabled: !extWrap.isSelf || extWrap.needsAction
                        highlighted: extWrap.needsAction
                        text: extWrap.modelData.needsPairing ? "Pair" : extWrap.needsAction ? "Enable" : extWrap.isSelf ? "Required" : "Disable"
                        onClicked: {
                            if (extWrap.modelData.needsPairing) Roon.pairExtension(extWrap.modelData.oid);
                            else if (extWrap.needsAction) Roon.authorizeExtension(extWrap.modelData.oid);
                            else if (!extWrap.isSelf) Roon.deauthorizeExtension(extWrap.modelData.oid);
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

    // ------------------------------------------------------------------ Appearance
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
                                    Controls.Menu {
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

    // ------------------------------------------------------------------ About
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

    // ------------------------------------------------------------------ Dialogs
    SettingsFieldsDialog {
        id: coreDialog
        title: "Find your Roon Core"
        message: "Enter your Roon Core's IP address or hostname (for example, a Tailscale IP like 100.x.y.z)."
        label1: "IP address or hostname"
        acceptText: "Connect"
        acceptIcon: "network-connect"
        extraText: Roon.manualCoreHost !== "" ? "Clear" : ""
        onSubmitted: first => Roon.connectManualCore(first)
        onExtra: Roon.connectManualCore("")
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
    SettingsAuthorizationsDialog { id: authDialog }
    SettingsAlbumDisplayDialog { id: albumDisplayDialog }
    SettingsListenLaterDialog { id: listenLaterDialog }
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
