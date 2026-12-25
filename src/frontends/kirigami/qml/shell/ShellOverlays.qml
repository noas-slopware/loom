import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's window-wide surfaces that are not pages (alerts.broo, alertbar.broo, messages.broo, topbar.broo, login.broo,
// import.broo, browser.broo): the volume feedback panel, the play toast with Undo, sticky toasts, the alert bar, the
// notifications bell and popup, the message hero, the connection and library screens, the busy window, drag and drop
// import, the search popup, the support dialog, the edge arrows for Back / Forward and the Core's bookmarks.
// Main owns one (id shell) and calls into it; everything here reads Roon's props itself.
Item {
    id: shell
    property var window: null
    readonly property bool compact: !!window && window.compact
    anchors.fill: parent

    // ------------------------------------------------------------ volume feedback panel (browser.broo:387-415)
    // Speaker icon, the number ("+" / "-" for incremental controls), "Muted" / "Unmuted", "Grouped volume" for a zone
    // with several endpoints, "Volume control is fixed" without one.
    function showVolumeFeedback(what) {
        const outs = (Roon.currentZone && Roon.currentZone.outputs) || [];
        const o = outs[0];
        if (!o)
            return;
        let big = "", small = "";
        let icon = Ui.volumeIcon(o);
        if (!o.hasVolume) {
            small = "Volume control is fixed";
        } else if (what === "mute") {
            // The toggle was just sent: the panel says what it becomes.
            big = o.muted ? "Unmuted" : "Muted";
            icon = o.muted ? "audio-volume-high" : "audio-volume-muted";
        } else if (o.volumeType === "incremental") {
            big = what === "up" ? "+" : "-";
        } else {
            const step = (o.step || 1) * 2;
            const v = Math.max(o.min, Math.min(o.max, o.volume + (what === "up" ? step : -step)));
            big = o.volumeType === "db" ? (Math.round(v * 10) / 10) + " dB" : String(Math.round(v));
        }
        if (outs.length > 1 && small === "")
            small = "Grouped volume";
        volPanel.icon = icon;
        volPanel.big = big;
        volPanel.small = small;
        volPanel.opacity = 1;
        volHide.restart();
    }
    Rectangle {
        id: volPanel
        property string icon: ""
        property string big: ""
        property string small: ""
        parent: Controls.Overlay.overlay
        z: 1000
        anchors.centerIn: parent
        width: Kirigami.Units.gridUnit * 9
        height: volCol.implicitHeight + Kirigami.Units.largeSpacing * 2
        radius: Kirigami.Units.cornerRadius * 2
        color: Qt.rgba(Kirigami.Theme.backgroundColor.r, Kirigami.Theme.backgroundColor.g, Kirigami.Theme.backgroundColor.b, 0.95)
        border.color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.2)
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }
        Timer { id: volHide; interval: 1500; onTriggered: volPanel.opacity = 0 }
        ColumnLayout {
            id: volCol
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.largeSpacing * 2
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Kirigami.Units.iconSizes.large
                Layout.preferredHeight: Kirigami.Units.iconSizes.large
                source: volPanel.icon
            }
            Kirigami.Heading {
                visible: volPanel.big !== ""
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                level: 2
                text: volPanel.big
            }
            Controls.Label {
                visible: volPanel.small !== ""
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: volPanel.small
            }
        }
    }

    // ------------------------------------------------------------ play toast with Undo (win_undo_play)
    // playFeedback {seq, zone, text, undo}: "Playing 1 track" ..., an "Undo" link while the zone can undo.
    // loomd leaves it out of the snapshot, so every value with text is a new play's.
    property var lastPlaySeq: undefined
    function showPlayFeedback(f) {
        if (!f || !f.text || f.seq === shell.lastPlaySeq || !shell.window)
            return;
        shell.lastPlaySeq = f.seq;
        const zone = f.zone || Roon.currentZoneId;
        const z = (Roon.zones || []).find(x => x.id === zone) || {};
        if (f.undo && z.canUndo)
            shell.window.showPassiveNotification(f.text, "long", "Undo", () => Roon.muse("undo", { zone: zone }));
        else
            shell.window.showPassiveNotification(f.text, "short");
    }
    Connections {
        target: Roon
        function onPlayFeedbackChanged() {
            shell.showPlayFeedback(Roon.playFeedback || {});
        }
    }

    // ------------------------------------------------------------ "Added to ..." toasts (alerts.broo win_alert_*)
    // Roon makes these in the client after its own actions; Loom makes them from the command it sends.
    function countText(n, noun) { return n === 1 ? "1 " + noun : n + " " + noun + "s"; }
    function addedToast(command, a) {
        a = a || {};
        const n = (a.oids && a.oids.length) || 0;
        const tm = Roon.trackMenu || ({});
        const what = a.title || (a.args && a.args.title) || (tm.oid && String(tm.oid) === String(a.oid) ? tm.title || "" : "") || a.name || (n > 1 ? countText(n, a.kind === "track" ? "track" : a.kind === "artist" ? "artist" : a.kind === "station" ? "live radio station" : a.kind === "album" ? "album" : "item") : "");
        switch (command) {
        case "itemAction":
            if (a.action === "addLibrary") return ["Added to library", what];
            if (a.action === "listenLater") return ["Added to Listen Later", what];
            if (a.action === "playlist") return ["Added to playlist", (a.args && a.args.playlistName) || what];
            if (a.action === "newPlaylist") return ["Created playlist", (a.args && a.args.name) || what];
            return null;
        case "createPlaylist": return ["Created playlist", a.name || ""];
        case "createTag": return ["Created tag", a.name || ""];
        case "tagItem": return [a.on === false ? "Removed tag" : "Added to tag", a.tagName || a.name || ""];
        case "copyPlaylistToFolder": return ["Copied playlist", a.name || ""];
        case "movePlaylist": return ["Moved playlist", a.name || ""];
        case "playlistFolderMove": return ["Moved folder", a.name || ""];
        case "deletePlaylistFolder": return ["Deleted folder", a.name || ""];
        }
        return null;
    }
    Connections {
        target: Roon
        function onCommandRequested(command, args) {
            const t = shell.addedToast(command, args);
            if (t && shell.window)
                shell.window.showPassiveNotification(t[1] ? t[0] + "\n" + t[1] : t[0], "short");
        }
    }

    // ------------------------------------------------------------ busy window (win_spinner, ui.broo:1526)
    // Roon's spinner window with one of its label__spinner_* texts ("Loading...", "Saving...", ...).
    function busy(text) { busyPopup.text = text || "Loading..."; busyPopup.open(); }
    function busyDone() { busyPopup.close(); }
    Controls.Popup {
        id: busyPopup
        property string text: "Loading..."
        parent: Controls.Overlay.overlay
        anchors.centerIn: parent
        modal: true
        closePolicy: Controls.Popup.CloseOnEscape
        padding: Kirigami.Units.gridUnit
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator { running: busyPopup.opened }   // stops before the popup leaves the window, see SheetDialog
            Controls.Label { text: busyPopup.text }
        }
    }

    // ------------------------------------------------------------ bookmarks on the Core (SH-07, SH-08, SH-43..SH-45)
    // Roon keeps bookmarks on the Core per user (prop bookmarks {supported, loaded, items: [{id, name, type, data, target}]});
    // without a Core that stores them (supported false) Loom keeps its own list.
    readonly property bool coreBookmarks: !!Roon.bookmarks && Roon.bookmarks.supported === true
    readonly property var bookmarkItems: coreBookmarks ? (Roon.bookmarks.items || []) : localBookmarks
    Settings {
        id: bmStore
        category: "bookmarks"
        property string items: "[]"
    }
    readonly property var localBookmarks: {
        try { return JSON.parse(bmStore.items || "[]"); } catch (e) { return []; }
    }
    function saveLocalBookmarks(list) { bmStore.items = JSON.stringify(list || []); }
    function openAddBookmark(suggested, page, args) {
        bookmarksDialog.targetPage = page || "home";
        bookmarksDialog.targetArgs = args || {};
        bookmarksDialog.suggestedName = suggested || "";
        bookmarksDialog.mode = "add";
        bookmarksDialog.open();
    }
    function openManageBookmarks() { bookmarksDialog.mode = "manage"; bookmarksDialog.open(); }
    BookmarksDialog {
        id: bookmarksDialog
        parent: Controls.Overlay.overlay
        core: shell.coreBookmarks
        bookmarks: shell.bookmarkItems
        onAdded: name => shell.saveLocalBookmarks(shell.localBookmarks.concat([{ name: name, page: bookmarksDialog.targetPage, args: bookmarksDialog.targetArgs }]))
        onChanged: list => shell.saveLocalBookmarks(list)
    }
    // Open a bookmark: Roon's own (target decoded by loomd) or a Loom-local {name, page, args}.
    property string pendingBookmark: ""
    function openBookmark(b) {
        if (!b || !window)
            return;
        if (!b.target) {
            window.go(b.page || "home", b.args || (b.key ? { key: b.key, oid: b.key, id: b.key, name: b.key } : {}));
            return;
        }
        // A Loom-only page (bookmarkAdd with type "loom:<page>"): its args are the bookmark's data.
        if (String(b.type || "").indexOf("loom:") === 0) {
            window.go(String(b.type).substring(5), b.data || {});
            return;
        }
        if (b.target.restorable === false) {
            window.showPassiveNotification("Error loading saved page");
            return;
        }
        // Roon's GMS_restore_bookmark opens a plain page at once (Home, the browsers, search, a genre, a folder, ...): its
        // target already says where to go, there is nothing for the Core to look up.
        // A library browser with a saved Focus goes through loomd too: it puts the Focus back into the view first.
        const withFocus = ["albums", "tracks", "artists", "composers", "works"].indexOf(b.target.page) >= 0 && !!b.target.focus;
        if (!withFocus && ["album", "artist", "work", "playlist", "mix", "tag"].indexOf(b.target.page) < 0) {
            openTarget(b.target, b);
            return;
        }
        // loomd resolves the page (persistent ids, Sooids) into bookmarkOpen; "Loading..." until it answers.
        pendingBookmark = String(b.id);
        busy("Loading...");
        Roon.muse("bookmarkOpen", { id: b.id });
    }
    // Roon's page names (GMS_restore_bookmark) to Loom's pages.
    function openTarget(t, b) {
        const w = window;
        switch (t.page) {
        case "home": return w.showPage("home");
        case "explore": return w.showPage("discover");
        case "tidal": case "qobuz": case "kkbox": case "nugs": return w.openService(t.page, "");
        case "queue": return w.toggleQueue();
        case "nowPlaying": return w.showPage("nowplaying");
        case "settings": return w.showPage("settings");
        case "search": return w.openSearch(t.terms || "", "");
        case "genres": return w.showPage("genres");
        case "genre": return t.genre ? w.openGenre(t.genre) : w.showPage("genres");
        case "playlists": return w.showPage("playlists");
        case "folder": return t.locationId ? w.openFolder(t.locationId, t.relativePath || "") : w.showPage("folders");
        case "albums": return w.showPage("albums");
        case "artists": return w.showPage("artists");
        case "composers": return w.showPage("composers");
        case "works": return w.showPage("compositions");
        case "tracks": return w.showPage("tracks");
        case "tags": return w.showPage("tags");
        case "history": return w.showPage("history");
        case "radioLibrary": return w.showPage("myliveradio");
        case "radio": return w.showPage("liveradio");
        case "radioStation": return t.channelId ? w.go("station", { oid: t.channelId }) : w.showPage("liveradio");
        case "radioCategory": return w.showPage("liveradio");
        }
        // Roon pages Loom has no copy of ("roon" type, nugs view pages): say so, as Roon does for a page it can't restore.
        w.showPassiveNotification("Error loading saved page");
    }
    Connections {
        target: Roon
        function onBookmarkOpenChanged() {
            const r = Roon.bookmarkOpen || {};
            if (shell.pendingBookmark === "" || String(r.id) !== shell.pendingBookmark || r.loading)
                return;
            shell.pendingBookmark = "";
            shell.busyDone();
            const w = shell.window;
            if (r.failed) {
                w.showPassiveNotification("Error loading saved page");
                return;
            }
            const k = r.key || r.oid || "";
            switch (r.page) {
            case "album": w.openAlbum(k); break;
            case "artist": r.key ? w.openArtist(r.key) : w.openArtistByOid(r.oid); break;
            case "work": w.openWork(k); break;
            case "playlist": case "mix": w.openPlaylist(r.oid || k); break;
            case "tag": w.openTag(r.oid || k); break;
            default: shell.openTarget(r);
            }
        }
    }

    // ------------------------------------------------------------ search popup (popup_search)
    function openSearchPopup() {
        if (compact || !window) {
            window.openSearch("", "");
            return;
        }
        searchPopup.openAt();
    }
    SearchPopup { id: searchPopup; window: shell.window }
    function searchShot(t) { searchPopup.openAt(); searchPopup.setText(t); }

    // ------------------------------------------------------------ notifications bell, popup and message hero
    readonly property var messages: Roon.coreMessages || ({})
    function openNotifications(anchor) { notifications.openAt(anchor); }
    NotificationsPopup { id: notifications }
    MessageHero { id: hero; window: shell.window }

    // ------------------------------------------------------------ Add Music, onboarding wizards
    function openAddMusic() { addMusicLoader.active = true; addMusicLoader.item.open(); }
    Loader { id: addMusicLoader; active: false; sourceComponent: AddMusicDialog { parent: Controls.Overlay.overlay; window: shell.window } }
    function openWizard(step) { wizardLoader.active = true; wizardLoader.item.openAt(step); }
    Loader { id: wizardLoader; active: false; sourceComponent: OnboardingWizard { parent: Controls.Overlay.overlay; window: shell.window; onSignIn: id => shell.signInTo(id) } }
    // loomd says when a server still needs its setup (prop `onboarding`): the wizard then opens and follows it by itself.
    readonly property bool wizardDue: !Roon.arcMode && ["folders", "services", "audio"].indexOf((Roon.onboarding || {}).step || "") >= 0
    onWizardDueChanged: if (wizardDue) wizardLoader.active = true
    Component.onCompleted: if (wizardDue) wizardLoader.active = true

    // ------------------------------------------------------------ signing in: the Roon account and license, one service
    AccountScreen {
        id: accountScreen
        window: shell.window
        aside: atBackups || connection.chooseAsked
        property bool atBackups: false
        onChooseCore: connection.chooseAsked = true
        onOpenBackups: { shell.window.go("settings", { section: "backups" }); atBackups = true; }
    }
    Connections {
        target: shell.window ? shell.window.pageStack : null
        function onCurrentItemChanged() { if (accountScreen.atBackups && shell.window.current.page !== "settings") accountScreen.atBackups = false; }
    }
    Loader { id: signInLoader; active: false; sourceComponent: ServiceSignInDialog { parent: Controls.Overlay.overlay } }
    function signInTo(id) { signInLoader.active = true; signInLoader.item.openFor(id); }

    // ------------------------------------------------------------ support dialog (dialog_settings_help)

    // ------------------------------------------------------------ alert bar (component_alertbar), above the footer
    AlertBar {
        id: alertBar
        window: shell.window
        parent: shell.window ? shell.window.pageStack : shell
        z: 99
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Kirigami.Units.largeSpacing
    }

    // ------------------------------------------------------------ connection and library screens (login.broo)
    ConnectionScreen { id: connection; window: shell.window }
    // Loom ARC signs in and reaches its server another way (qml/arc).
    Loader { id: arcOverlays; active: Roon.arcMode; sourceComponent: ArcOverlays { window: shell.window } }
    function arcShot(which) { if (which === "cellular") arcOverlays.item.shotCellular(); else arcOverlays.item.shot(which); }
    function showConnectionShot(which) { connection.shot = which; }

    // ------------------------------------------------------------ drag and drop import (win_dragdrop, win_import_dups)
    ImportFlow { id: importFlow; window: shell.window }
    function importShot(which) { importFlow.shot(which); }
    DropArea {
        anchors.fill: parent
        enabled: Roon.features.files
        keys: ["text/uri-list"]
        onEntered: drag => drag.accept(Qt.CopyAction)
        onDropped: drop => {
            if (drop.hasUrls)
                importFlow.dropped(drop.urls);
        }
    }

    // ------------------------------------------------------------ edge arrows for Back / Forward (gesture_*_desktop_button)
    // Hovering the page area's left or right edge shows a round arrow that goes back or forward (Roon main.broo:2823-2835).
    EdgeArrow { back: true }
    EdgeArrow { back: false }
    component EdgeArrow: MouseArea {
            id: edge
            property bool back: true
            readonly property bool can: !shell.compact && !!shell.window && (back ? shell.window.pageStack.currentIndex > 0
                                                              : shell.window.pageStack.currentIndex + 1 < shell.window.pageStack.depth)
            parent: shell.window ? shell.window.pageStack : shell
            z: 98
            width: Kirigami.Units.gridUnit * 1.5
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: parent.height * 0.25
            anchors.bottomMargin: parent.height * 0.25
            anchors.left: back ? parent.left : undefined
            anchors.right: back ? undefined : parent.right
            hoverEnabled: true
            acceptedButtons: Qt.NoButton
            visible: can
            Controls.RoundButton {
                anchors.verticalCenter: parent.verticalCenter
                anchors.horizontalCenter: parent.horizontalCenter
                opacity: edge.containsMouse || hovered ? 1 : 0
                visible: opacity > 0
                Behavior on opacity { NumberAnimation { duration: Kirigami.Units.shortDuration } }
                icon.name: edge.back ? "go-previous" : "go-next"
                text: edge.back ? "Back" : "Forward"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: edge.back ? shell.window.goBack() : shell.window.goForward()
            }
    }
}
