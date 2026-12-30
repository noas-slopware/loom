import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The shell pieces of Roon's window that sit beside Main.qml's own: bookmarks kept on the Core, the
// keys Roon binds (full screen, history, MUSE, edit, media and volume keys with the feedback panel,
// the sidebar's number keys, reload), drag and drop import, Core messages (hero), the play toast's
// Undo, the support dialog, the Core chooser, share links, the navigation stack kept per Core across
// restarts, and the pages this file registers (pageFor). Main wires the items it needs below.
Item {
    id: root
    anchors.fill: parent
    z: 30
    // Main's objects this file drives.
    property var win
    property var player
    property var snackbar
    property var pageLoader
    property var pane
    property var topBar
    property var genreEditor
    property var playlistActions
    property var bookmarksDialog
    // Test hooks that send real calls run only against a mock loomd socket.
    readonly property bool mockSocket: Qt.application.arguments.some(x => String(x).indexOf("loomd-mock") >= 0)

    // ---- Bookmarks on the Core (SH-43, SH-44, SH-45, SH-08) ---------------------------------------
    readonly property var core: Roon.bookmarks || ({})
    readonly property bool coreBookmarks: core.supported === true
    // Without a Core that keeps ClientData: Loom's own list, as before.
    Settings { id: localStore; category: "bookmarks"; property string json: "[]" }
    readonly property var localList: { try { return JSON.parse(localStore.json); } catch (e) { return []; } }
    readonly property var bookmarks: coreBookmarks ? (core.items || []).map(b => ({ id: String(b.id), name: b.name, target: b.target || {}, type: b.type, data: b.data }))
                                                   : localList.map((b, i) => ({ id: String(i), name: b.name, page: b.page, args: b.args }))
    // Loom pages -> the page names loomd writes as Roon's bookmark types (bookmarkAddPage).
    readonly property var plainPages: ({ home: "home", discover: "explore", albums: "albums", artists: "artists", composers: "composers",
                                         compositions: "works", tracks: "tracks", tags: "tags", history: "history", liveradio: "radio",
                                         myliveradio: "radioLibrary", folders: "folders", genres: "genres", playlists: "playlists",
                                         nowplaying: "nowPlaying" })
    function addBookmark(name) {
        const c = win.current, a = c.args || {};
        if (!coreBookmarks) {
            localStore.json = JSON.stringify(localList.concat([{ name: name, page: c.page, args: a }]));
            return;
        }
        const svc = c.page.startsWith("service:") ? c.page.substring(8) : "";
        let args = null;
        if (plainPages[c.page]) args = { name: name, page: plainPages[c.page] };
        else if (["tidal", "qobuz", "kkbox", "nugs"].indexOf(svc) >= 0) args = { name: name, page: svc };
        else if (c.page === "search") args = { name: name, page: "search", terms: a.terms || "" };
        else if (c.page === "genre") args = { name: name, page: "genre", genre: a.name || "" };
        else if (c.page === "album" && Roon.album.oid) args = { name: name, page: "album", oid: String(Roon.album.oid) };
        else if (c.page === "artist" && Roon.artist.oid) args = { name: name, page: "artist", oid: String(Roon.artist.oid) };
        else if (c.page === "work" && Roon.work.oid) args = { name: name, page: "work", oid: String(Roon.work.oid) };
        else if (c.page === "playlist" && a.oid) args = { name: name, page: "playlist", oid: String(a.oid) };
        else if (c.page === "tag" && Roon.tagInfo.oid) args = { name: name, page: "tag", oid: String(Roon.tagInfo.oid) };
        if (args) Roon.muse("bookmarkAddPage", args);
        // A Loom-only page: a type Roon's restore doesn't know (docs: Shell services).
        else Roon.muse("bookmarkAdd", { name: name, type: "loom:" + c.page, data: a });
    }
    function renameBookmark(id, name) {
        if (coreBookmarks) { Roon.muse("bookmarkRename", { id: id, name: name }); return; }
        const l = localList.slice();
        l[Number(id)] = Object.assign({}, l[Number(id)], { name: name });
        localStore.json = JSON.stringify(l);
    }
    function removeBookmarks(ids) {
        if (coreBookmarks) { Roon.muse("bookmarkDelete", { ids: ids }); return; }
        localStore.json = JSON.stringify(localList.filter((b, i) => ids.indexOf(String(i)) < 0));
    }
    function reorderBookmarks(ids) {
        if (coreBookmarks) { Roon.muse("bookmarkMove", { ids: ids }); return; }
        localStore.json = JSON.stringify(ids.map(i => localList[Number(i)]));
    }
    // Roon's GMS_restore_bookmark: plain pages open at once; album / artist / work / playlist / tag, and the
    // library browsers with a saved Focus, ask the Core first (bookmarkOpen) and show "Loading..." until it
    // answers, "Error loading saved page" when it can't.
    property string pendingBookmark: ""
    function openBookmark(i) {
        const b = bookmarks[i];
        if (!b) return;
        if (!coreBookmarks) { win.go(b.page, b.args); return; }
        const t = b.target || {};
        const back = { explore: "discover", works: "compositions", radio: "liveradio", radioLibrary: "myliveradio", nowPlaying: "nowplaying" };
        if (String(b.type || "").startsWith("loom:")) { win.go(String(b.type).substring(5), b.data || {}); return; }
        switch (t.page) {
        case "tidal": case "qobuz": case "kkbox": case "nugs": win.navigate("service:" + t.page, {}); return;
        case "queue": win.sideTab = "queue"; win.queueOpen = true; return;
        case "search": win.navigate("search", { terms: t.terms || "" }); if (t.terms) Roon.search(t.terms); return;
        case "genre": win.go("genre", { name: t.genre || "" }); return;
        case "genres": win.navigate("genres", {}); return;
        case "folder": t.location ? win.openFolder(t.location, t.relativePath || "") : win.navigate("folders", {}); return;
        case "radioStation": win.navigate("radiostation", { key: t.channelId || "" }); return;
        case "radioCategory": win.navigate("radiocategory", { key: t.categoryId || "" }); return;
        case "albums": case "tracks": case "artists": case "composers": case "works":
            // A library browser bookmark with its Focus: loomd puts the Focus back into the view first.
            if (!t.focus) { win.navigate(back[t.page] || t.page, {}); return; }
            pendingBookmark = b.id;
            win.navigate("bookmarkloading", { id: b.id });
            Roon.muse("bookmarkOpen", { id: b.id });
            return;
        case "album": case "artist": case "work": case "playlist": case "tag": case "mix":
            pendingBookmark = b.id;
            win.navigate("bookmarkloading", { id: b.id });
            Roon.muse("bookmarkOpen", { id: b.id });
            return;
        default:
            if (back[t.page]) win.navigate(back[t.page], {});
            else if (plainPages[t.page] || ["home", "albums", "artists", "composers", "tracks", "tags", "history", "folders", "playlists", "settings"].indexOf(t.page) >= 0) win.navigate(t.page, {});
            else { win.navigate("bookmarkloading", { id: b.id, failed: true }); }
        }
    }
    Connections {
        target: Roon
        function onBookmarkOpenChanged() {
            const o = Roon.bookmarkOpen || {};
            if (!root.pendingBookmark || String(o.id) !== root.pendingBookmark) return;
            root.pendingBookmark = "";
            if (root.win.current.page !== "bookmarkloading") return;
            const replace = (page, args) => { root.win.dropEntry(); root.win.go(page, args); };
            if (["albums", "tracks", "artists", "composers", "works"].indexOf(o.page) >= 0) {
                root.win.dropEntry();
                root.win.navigate(o.page === "works" ? "compositions" : o.page, {});
                return;
            }
            if (o.failed || !o.oid) { root.win.setArgs({ id: String(o.id), failed: true }); return; }
            if (o.page === "album" && o.key) replace("album", { key: String(o.key) });
            else if (o.page === "artist" && o.key) { root.win.dropEntry(); root.win.openArtist(String(o.key)); }
            else if (o.page === "work" && o.key) { root.win.dropEntry(); root.win.openWork(String(o.key)); }
            else if (o.page === "tag") { root.win.dropEntry(); root.win.openTag(String(o.key || o.oid)); }
            else if (o.page === "mix") { root.win.dropEntry(); root.win.openMix(String(o.oid)); }
            else if (o.page === "artist") { root.win.dropEntry(); root.win.openArtist("", String(o.oid)); }
            else if (o.page === "playlist") { root.win.dropEntry(); root.win.openPlaylist(String(o.oid)); }
            else root.win.setArgs({ id: String(o.id), failed: true });
        }
    }

    // ---- Pages this file adds (Main.pageRoute asks here first) ----------------------------------
    function pageFor(page) {
        if (Roon.arcMode) {
            const c = ({ downloads: "ArcDownloadsRoute", smartdownloads: "ArcSmartDownloadsRoute", muse: "ArcMuseRoute", musedetail: "ArcMuseDetailRoute", musepresets: "ArcMusePresetsRoute" })[page];
            if (c) return c;
        }
        switch (page) {
        case "bookmarkloading": return "BookmarkLoadingRoute";
        case "dailypicks": return "DailyPicksRoute";
        case "exploregenre": return "ExploreGenreRoute";
        case "radiostation": return "RadioStationRoute";
        case "radiocategory": return "RadioCategoryRoute";
        case "radioall": return "RadioAllRoute";
        case "nugsyear": case "nugssong": case "nugsvenue": return "NugsRoute";
        case "nugssearch": return "NugsSearchRoute";
        }
        return null;
    }
    // Its sign-in and its questions lie over the window.
    Loader { id: arcOverlays; active: Roon.arcMode; sourceComponent: ArcOverlays {} }
    function openStation(row) { if (row && row.key) win.navigate("radiostation", { key: String(row.key) }); }
    function openCategory(row) { if (row && row.key) win.navigate("radiocategory", { key: String(row.key) }); }

    // ---- Keys (SH-02, SH-06, SH-20, SH-23, SH-24, SH-25, SH-26, SH-29, HM-54) ------------------------
    Shortcut { sequences: ["Ctrl+Return", "Ctrl+Enter"]; onActivated: root.win.toggleFullScreen() }
    Shortcut { sequences: ["Ctrl+[", "Back"]; onActivated: root.win.back() }
    Shortcut { sequences: ["Ctrl+]", "Forward"]; onActivated: root.win.forward() }
    // MUSE (Ctrl+/): Roon opens the DSP page of the selected zone.
    Shortcut { sequence: "Ctrl+/"; onActivated: root.player.openDsp() }
    // Ctrl+I: the editor for what the page shows (album is Main's own).
    Shortcut {
        sequence: "Ctrl+I"
        enabled: (Roon.features.metadataEdit ? ["artist", "genre", "playlist"] : ["playlist"]).indexOf(root.win.current.page) >= 0
        onActivated: {
            const p = root.win.current.page;
            if (p === "artist" && Roon.artist.oid) root.win.openEditor(Roon.artist.isComposer ? "composer" : "artist", String(Roon.artist.oid));
            else if (p === "genre") { root.genreEditor.get().genre = root.win.current.args.name || ""; root.genreEditor.get().open(); }
            else if (p === "playlist" && root.win.current.args.oid) root.playlistActions.get().edit(root.win.current.args.oid);
        }
    }
    Shortcut { sequences: ["Media Play", "Toggle Media Play/Pause"]; onActivated: Roon.playPause() }
    Shortcut { sequence: "Media Pause"; onActivated: Roon.playPause() }
    Shortcut { sequence: "Media Next"; onActivated: Roon.next() }
    Shortcut { sequence: "Media Previous"; onActivated: Roon.previous() }
    Shortcut { sequence: "Media Stop"; onActivated: Roon.stop() }
    Shortcut { sequence: "Volume Up"; onActivated: root.stepVolume(1, false) }
    Shortcut { sequence: "Volume Down"; onActivated: root.stepVolume(-1, false) }
    Shortcut { sequence: "Volume Mute"; onActivated: root.muteAll() }
    Shortcut { sequence: "Ctrl+Shift+Up"; onActivated: root.stepVolume(1, true) }
    Shortcut { sequence: "Ctrl+Shift+Down"; onActivated: root.stepVolume(-1, true) }
    // Reload the page (Roon's ^R on Discover and the streaming pages).
    Shortcut { sequence: "Ctrl+R"; onActivated: root.reloadPage() }
    function reloadPage() {
        Roon.refreshShelves();
        if (root.win.current.page === "discover") Roon.loadDiscover();
        if (root.win.current.page === "home") Roon.loadHome();
        root.pageLoader.active = false;
        root.pageLoader.active = true;
    }
    // Roon's sidebar keys (home.broo:4725-4736) while the navigation drawer is open: 1..9, 0, - in
    // its order, Esc closes it.
    readonly property var sidebarPages: ["home", "discover", "genres", "liveradio", "albums", "artists", "tracks", "compositions", "composers", "tags", "history"]
        .filter(p => Roon.features[p] !== false)   // Discover and History only where the daemon has them
    Repeater {
        model: root.sidebarPages
        delegate: Item {
            required property int index
            required property string modelData
            Shortcut {
                sequence: index < 9 ? String(index + 1) : index === 9 ? "0" : "-"
                // The always-shown desktop rail answers them too (a focused text field keeps its own keys:
                // Qt lets a TextInput override a plain-key shortcut).
                enabled: root.win && (root.win.drawerOpen || !Ui.compact)
                onActivated: { root.win.drawerOpen = false; root.win.navigate(modelData, {}); }
            }
        }
    }
    Shortcut { sequence: "Esc"; enabled: root.win && root.win.drawerOpen; onActivated: root.win.drawerOpen = false }
    // Roon's hover arrows at the window edges (gesture_*_desktop_button, main.broo:2823-2835): a round
    // arrow fades in when the pointer nears the left or right edge and steps through the history.
    Repeater {
        model: [{ side: "left", icon: "arrow_back", tip: "Back" }, { side: "right", icon: "arrow_forward", tip: "Forward" }]
        delegate: Item {
            id: edge
            required property var modelData
            readonly property bool isBack: modelData.side === "left"
            readonly property bool can: root.win ? (isBack ? root.win.historyIndex > 0 : root.win.historyIndex < root.win.history.length - 1) : false
            width: (Style.spacingXL + Style.spacingS) * 2; height: (Style.spacingXL + Style.spacingS) * 4
            anchors.verticalCenter: parent.verticalCenter
            x: isBack ? 0 : parent.width - width
            visible: !Ui.compact && can
            HoverHandler { id: edgeHover }
            Rectangle {
                id: edgeBtn
                anchors.verticalCenter: parent.verticalCenter
                x: edge.isBack ? Style.spacingS : parent.width - width - Style.spacingS
                width: Style.buttonHeightM; height: width; radius: width / 2
                color: Style.secondaryContainer
                opacity: edgeHover.hovered ? 0.95 : 0
                scale: edgeHover.hovered ? 1 : 0.8
                Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects } }
                Behavior on scale { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects } }
                DIcon { size: Style.iconSize; anchors.centerIn: parent; name: edge.modelData.icon; color: Style.onSecondaryContainer }
                Accessible.role: Accessible.Button
                Accessible.name: edge.modelData.tip
                StateLayer {
                    id: edgeMouse
                    anchors.fill: parent
                    onClicked: { if (edge.isBack) root.win.back(); else root.win.forward(); }
                }
            }
        }
    }
    // The mouse's back and forward buttons: Roon's history arrows (SH-28).
    TapHandler {
        acceptedButtons: Qt.BackButton | Qt.ForwardButton
        gesturePolicy: TapHandler.DragThreshold
        onTapped: (point, button) => { if (button === Qt.BackButton) root.win.back(); else root.win.forward(); }
    }

    // Volume on every output of the zone (Roon's ganged change), as Roon's + / - buttons do (volumeStep),
    // the hard limit with Shift; then the feedback panel.
    function outputs() { return (root.player && root.player.zone && root.player.zone.outputs) || []; }
    function stepVolume(dir, hard) {
        const outs = outputs();
        if (outs.length === 0) return;
        const withVolume = outs.filter(o => o.hasVolume);
        for (const o of withVolume)
            Roon.muse("volumeStep", { output: o.id, dir: dir > 0 ? "up" : "down", limit: hard ? "hardlimit" : "softlimit" });
        if (withVolume.length === 0) feedback.show("Volume control is fixed", false);
        else if (outs.length > 1) feedback.show("Grouped volume", false);
        else if (withVolume[0].volumeType === "incremental") feedback.show(dir > 0 ? "+" : "-", false);
        else feedbackFollow.start();
    }
    function muteAll() {
        const outs = outputs();
        if (outs.length === 0) return;
        const on = outs.some(o => !o.muted);
        Roon.muse("muteAll", { on: on });
        feedback.show(on ? "Muted" : "Unmuted", on);
    }
    // The number once the Core has answered with the new volume.
    Timer {
        id: feedbackFollow
        interval: 250
        onTriggered: { const o = root.outputs()[0]; if (o) feedback.show(Ui.volumeText(o), !!o.muted); }
    }
    VolumeFeedback { id: feedback; anchors.horizontalCenter: parent.horizontalCenter; y: (Style.spacingXL + Style.spacingS) * 2 }

    // ---- Roon's busy window (win_spinner, SH-12): a spinner and one of the label__spinner_* texts while a
    // call waits for the Core (Ui.busy / Ui.busyDone). A safety timer closes it if no answer ever comes.
    Lazy {
        id: busyWindow
        DialogFrame {
            id: busyWindow
            property string text: "Loading..."
            closePolicy: Popup.CloseOnEscape
            contentItem: Row {
                spacing: Style.spacingL
                DLoadingIndicator { visible: running; running: busyWindow.visible; anchors.verticalCenter: parent.verticalCenter; size: 40; }
                LineText { anchors.verticalCenter: parent.verticalCenter; text: busyWindow.text; font.pixelSize: Style.fontSizeLarge }
            }
            onOpened: busyGuard.restart()
            onClosed: busyGuard.stop()
            Timer { id: busyGuard; interval: 20000; onTriggered: busyWindow.close() }
        }
    }
    Connections {
        target: Ui
        function onBusy(text) { busyWindow.get().text = text || "Loading..."; busyWindow.get().open(); }
        function onBusyDone() { busyWindow.item?.close(); }
    }

    // ---- Drag and drop import (SH-84, SH-85, SH-86) ----------------------------------------------
    DropArea {
        anchors.fill: parent
        enabled: Roon.features.files
        keys: ["text/uri-list"]
        onDropped: drop => { if (drop.hasUrls) { importDlg.get().begin(drop.urls); drop.accept(); } }
    }
    Lazy { id: importDlg; ImportDialog { onAddFolder: root.win.navigate("settings", { tab: "storage" }) } }
    Lazy { id: importDupsDlg; due: ((Roon.importStatus || {}).duplicates || []).length > 0; ImportDuplicatesDialog {} }

    // ---- Core messages: the hero card (SH-70) ----------------------------------------------------
    Lazy { id: hero; due: !!(Roon.coreMessages.hero || {}).oid; MessageHero {} }

    // ---- The play toast and its Undo (SH-61) -----------------------------------------------------
    // The only place that shows playFeedback (the player bar had a second listener with its own toast, so every
    // play showed two). Roon's text for 6 s, with "Undo" while the action can be undone and the zone says canUndo.
    property int seenFeedback: -1
    property var undoAction: null
    property string undoZone: ""
    function zoneCanUndo(id) { return !!((Roon.zones || []).find(z => z.id === id) || {}).canUndo; }
    Connections {
        target: Roon
        function onPlayFeedbackChanged() {
            const pf = Roon.playFeedback || {};
            if (!pf.text || pf.seq === root.seenFeedback) return;
            root.seenFeedback = pf.seq;
            const zone = pf.zone || Roon.currentZoneId;
            root.undoZone = zone;
            root.undoAction = pf.undo ? () => Roon.muse("undo", { zone: zone }) : null;
            root.snackbar.show(pf.text, root.undoAction && root.zoneCanUndo(zone) ? "Undo" : "", root.undoAction, false, 6000);
        }
        // While that toast is up, "Undo" follows the zone's canUndo both ways.
        function onZonesChanged() {
            if (root.undoAction && root.snackbar.action === root.undoAction && root.snackbar.visible)
                root.snackbar.actionText = root.zoneCanUndo(root.undoZone) ? "Undo" : "";
        }
    }

    // ---- Roon's "Added to ..." toasts (alerts.broo win_alert_*, SH-62) ---------------------------------
    // Roon makes them in the client after its own actions, so Loom makes them from the command it sends:
    // library, Listen Later, tag, playlist, folder; "N albums" / "N tracks" / ... for several items.
    function countText(n, noun) { return n === 1 ? "1 " + noun : n + " " + noun + "s"; }
    function addedToast(command, a) {
        a = a || {};
        const n = (a.oids && a.oids.length) || 0;
        const tm = Roon.trackMenu || ({});
        const nouns = { track: "track", artist: "artist", station: "live radio station", album: "album", composer: "composer", work: "composition" };
        const what = a.title || (a.args && a.args.title) || (tm.oid && String(tm.oid) === String(a.oid) ? tm.title || "" : "") || a.name
                     || (n > 1 ? countText(n, nouns[a.kind] || "item") : "");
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
        case "dspHeadphoneExport": return ["Saved to parametric EQ!", ""];
        case "playSelection":
            return a.how === "listenLater" ? ["Added to Listen Later", n > 0 ? countText(n, nouns[a.kind] || "item") : ""] : null;
        }
        return null;
    }
    Connections {
        target: Roon
        function onCommandRequested(command, args) {
            const t = root.addedToast(command, args);
            if (t && root.snackbar) root.snackbar.show(t[1] ? t[0] + ": " + t[1] : t[0]);
        }
    }

    TrayIcon { win: root.win }
    Lazy { id: bigImage; BigImageDialog {} }
    Connections { target: Ui; function onBigImage(key) { bigImage.get().show(key); } }

    // ---- Onboarding wizards (SH-80, SH-81) and Add Music (HM-53) -----------------------------------
    Lazy { id: wizard; due: !Roon.arcMode && ["folders", "services", "audio"].includes((Roon.onboarding || {}).step); OnboardingWizard { onAddFolder: { wizardStorage.active = true; wizardStorage.item.addFolder(); } onSignIn: id => root.signInTo(id) } }
    Loader { id: wizardStorage; active: false; sourceComponent: StorageDialog {} }
    // Signing in: the Roon account and the license (over everything), and one service at a time.
    Lazy {
        id: accountScreen
        due: !Roon.arcMode && ["login", "license"].includes((Roon.onboarding || {}).step)
        AccountScreen {
            onChooseCore: root.chooseCore()
            onOpenBackups: { aside = true; root.win.navigate("settings", { tab: "backups" }); }
        }
    }
    Connections { target: root.win; function onCurrentChanged() { if (accountScreen.item && root.win.current.page !== "settings") accountScreen.item.aside = false; } }
    Lazy { id: serviceSignIn; ServiceSignInDialog {} }
    function signInTo(id) { serviceSignIn.get().openFor(id); }
    function openWizard(step) { wizard.get().openAt(step); }
    Lazy { id: addMusic; AddMusicDialog { onAddFolder: root.win.navigate("settings", { tab: "storage", addFolder: true }); onOpenWizard: root.openWizard("folders") } }
    function openAddMusic() { addMusic.get().open(); }
    // ---- Support, About, Help (SH-56, SH-89) -------------------------------------------------------

    // ---- Core chooser (SH-71) and "Select a different Roon Server" ----------------------------------
    signal needHelpFinding
    Lazy { id: roonOs; RoonOsDialog {} }
    Lazy { id: chooser; CoreChooser { onNeedHelpFinding: root.needHelpFinding(); onConfigureRoonOs: roonOs.get().begin() } }
    function chooseCore() { chooser.get().open(); }
    // At start without a chosen Core and several to pick from: Roon's chooser comes first.
    Timer {
        interval: 3000
        running: !Ui.sandboxed && !Roon.arcMode && !Roon.coreId && (Roon.cores || []).length > 1
        onTriggered: if (!Roon.coreId) chooser.get().open()
    }

    // ---- Share links (SH-05) ---------------------------------------------------------------------
    // roon://open/... on the command line (or forwarded by a second launch): loomd translates it and
    // answers with an `open` event (Main.openDeepLink); a failure shows Roon's share error.
    property string pendingShare: {
        const a = Qt.application.arguments;
        for (const x of a) if (String(x).startsWith("roon://")) return String(x);
        return "";
    }
    readonly property bool daemonUp: Roon.internalLink !== ""
    onDaemonUpChanged: if (daemonUp && pendingShare) { Roon.muse("openShareLink", { url: pendingShare }); pendingShare = ""; }
    Component.onCompleted: if (daemonUp && pendingShare) { Roon.muse("openShareLink", { url: pendingShare }); pendingShare = ""; }
    function openShareLink(url) {
        if (daemonUp) Roon.muse("openShareLink", { url: url });
        else pendingShare = url;
    }
    Lazy {
        id: shareError
        due: !!(Roon.shareLinkOpen || {}).failed || !!(Roon.shareLinkOpen || {}).error
        LoomDialog {
            id: shareError
            readonly property var s: Roon.shareLinkOpen || ({})
            readonly property var err: typeof s.error === "object" && s.error ? s.error : ({ title: "", text: s.error || "" })
            readonly property bool wanted: !!s.failed || !!err.title
            onWantedChanged: if (wanted) open()
            Component.onCompleted: if (wanted) open()
            heading: err.title || "Can't Access this Content"
            LineText { width: parent.width; text: shareError.err.text || ""; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant }
            buttons: [ LoomButton { variant: "text"; text: "OK"; onClicked: shareError.close() } ]
        }
    }

    // Always open on Home: do not restore the previous session's navigation stack.

    // ---- Type to jump and the scroll bubble on the browser pages (SH-13, LB-09, LB-123) --------------------
    readonly property string browserPage: {
        const p = win ? win.pageEntry.page : "";
        return ({ albums: "albums", artists: "artists", composers: "composers", tracks: "tracks", compositions: "works", history: "history", folder: "folder" })[p] || "";
    }
    // Main's pane hands its unhandled keys here (Keys.onPressed): true when the jump took the key.
    function typeKey(ev) {
        const f = win.activeFocusItem;
        if (f && (f.cursorPosition !== undefined || f instanceof TextInput)) return false;   // typing into a field
        return jump.key(ev);
    }
    // Keys reach the pane (and so the jump) only from an item inside it: a new page takes the focus when nothing has it.
    function claimKeys() { const f = win ? win.activeFocusItem : null; if (pageLoader && (!f || f === win.contentItem)) pageLoader.forceActiveFocus(); }
    Connections { target: root.pageLoader; function onItemChanged() { Qt.callLater(root.claimKeys); } }
    JumpPanel {
        id: jump
        parent: root.pane
        z: 6
        anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
        y: 80
        page: root.browserPage
        target: root.pageLoader ? root.pageLoader.item : null
        onCannotJump: (title, message) => { cannotJumpDlg.get().heading = title; cannotJumpDlg.get().message = message; cannotJumpDlg.get().open(); }
    }
    Lazy {
        id: cannotJumpDlg
        LoomDialog {
            id: cannotJumpDlg
            property string message
            LineText { width: parent.width; text: cannotJumpDlg.message; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "OK"; onClicked: cannotJumpDlg.close() } ]
        }
    }
    ScrollBubble {
        parent: root.pane
        z: 6
        anchors.right: parent ? parent.right : undefined
        anchors.rightMargin: Style.spacingL + 12
        page: root.browserPage
        flick: root.pane ? root.pane.activeFlickable : null
    }
    // The sections of the running query: asked on page open and after a sort or view change.
    function askSections() { if (browserPage !== "") Roon.muse("browserSections", { page: browserPage }); }
    onBrowserPageChanged: { jump.close(); sectionsTimer.restart(); }
    Timer { id: sectionsTimer; interval: 800; onTriggered: root.askSections() }
    Connections {
        target: Roon
        function onSortsChanged() { sectionsTimer.restart(); }
        function onBrowserViewsChanged() { sectionsTimer.restart(); }
    }

    // ---- Scroll position per history entry (Roon's GMS_save / GMS_restore: HM-42, LB-124, SV-13) ------
    // Coming back to a page (Back, Forward) puts it where it was, once its rows are in.
    property var scrollMemory: new Map()
    property var trackedEntry: null
    readonly property var activeFlick: pane ? pane.activeFlickable : null
    onActiveFlickChanged: {
        trackedEntry = win ? win.pageEntry : null;
        const y = trackedEntry ? scrollMemory.get(trackedEntry) : undefined;
        if (y !== undefined && y > 0) { restoreY.y = y; restoreY.tries = 0; restoreY.start(); }
    }
    Connections {
        target: root.activeFlick
        ignoreUnknownSignals: true
        function onContentYChanged() {
            if (root.trackedEntry && !restoreY.running && root.activeFlick.movingVertically !== undefined)
                root.scrollMemory.set(root.trackedEntry, root.activeFlick.contentY - (root.activeFlick.originY || 0));
        }
    }
    Timer {
        id: restoreY
        property real y: 0
        property int tries: 0
        interval: 300
        repeat: true
        onTriggered: {
            const f = root.activeFlick;
            if (!f) { stop(); return; }
            if (f.contentHeight - f.height >= y || ++tries > 8) {
                f.contentY = Math.min(y, Math.max(0, f.contentHeight - f.height)) + (f.originY || 0);
                stop();
            }
        }
    }

    // ---- The alert strip and the Core-state screens (SH-64, SH-75, SH-77, SH-78, SH-79) ----------
    property var alertsDialog
    AlertBar {
        id: alertBar
        parent: root.pane
        z: 7
        anchors.left: parent ? parent.left : undefined
        anchors.right: parent ? parent.right : undefined
        anchors.bottom: parent ? parent.bottom : undefined
        anchors.margins: Style.spacingM
        onOpenSettings: tab => root.win.navigate("settings", { tab: tab })
        onOpenDownloads: root.win.navigate("downloads", {})
        onReloadPage: root.reloadPage()
        onViewExports: if (root.alertsDialog) root.alertsDialog.get().open()
    }
    CoreStateScreen {
        id: coreScreen
        parent: root.pane
        z: 4
        height: parent ? parent.height : 0
        anchors.left: parent ? parent.left : undefined
        anchors.right: parent ? parent.right : undefined
        onChooseCore: root.chooseCore()
        onOpenBackups: root.win.navigate("settings", { tab: "backups" })
    }

    // ---- Screenshot hooks: "a-<what>" (Main.showPage) -------------------------------------------
    function hook(what) {
        if (what.startsWith("arc-")) {   // Loom ARC: a-arc-page-<page>, a-arc-muse-<block>, a-arc-settings-<tab>, a-arc-<sign-in step>
            const w = what.substring(4), rest = w.substring(w.indexOf("-") + 1);
            if (w.startsWith("page-")) root.win.navigate(rest, {});
            else if (w.startsWith("muse-")) root.win.navigate("musedetail", { block: rest });
            else if (w.startsWith("settings-")) root.win.navigate("settings", { tab: rest });
            else arcOverlays.item.shot(w);
            return;
        }
        switch (what) {
        case "notifications": root.topBar.openNotifications(); break;
        case "bookmark-add": root.bookmarksDialog.get().mode = "add"; root.bookmarksDialog.get().suggestedName = root.win.bookmarkName(); root.bookmarksDialog.get().open(); break;
        case "bookmark-add-empty": root.bookmarksDialog.get().mode = "add"; root.bookmarksDialog.get().suggestedName = ""; root.bookmarksDialog.get().open(); hookTimer.step = () => root.bookmarksDialog.get().save(); hookTimer.start(); break;
        case "bookmark-manage": root.bookmarksDialog.get().mode = "manage"; root.bookmarksDialog.get().open(); break;
        case "chooser": chooser.get().open(); break;
        case "import": importDlg.get().begin(["file:///home/noa/Music/Kessoku Band", "file:///home/noa/Music/single.flac"]); break;
        case "import-images": importDlg.get().begin(["file:///home/noa/cover.jpg"]); break;
        case "volume-up": if (root.mockSocket) stepVolume(1, false); break;
        case "volume-mute": feedback.show("Muted", true); break;
        case "loadingbookmark": root.win.navigate("bookmarkloading", { id: "x" }); break;
        case "loadingbookmark-failed": root.win.navigate("bookmarkloading", { id: "x", failed: true }); break;
        case "undo": if (root.mockSocket) root.snackbar.show("Playing Kessoku Band", "Undo", () => Roon.muse("undo", { zone: Roon.currentZoneId })); break;
        case "sticky": root.snackbar.show("There was a problem syncing your changes to TIDAL", "", null, true); break;
        case "station": win.navigate("radiostation", { key: "st04" }); break;
        case "category": win.navigate("radiocategory", { key: Roon.list("radiocategories").get(0).key || "" }); break;
        case "radioall": win.navigate("radioall", { list: "liveradio", title: "Popular stations", args: {} }); break;
        case "dailypicks": win.navigate("dailypicks", { id: ((Roon.home.dailyPicksBoxes || [])[0] || {}).id || "" }); break;
        case "exploregenre": win.navigate("exploregenre", { header: "Discover", title: "2010s", albums: (Roon.discover.shelves || {}).decades || [] }); break;
        case "details": win.navigate("home", {}); hookTimer.step = () => { if (root.pageLoader.item && root.pageLoader.item.shotDetails) root.pageLoader.item.shotDetails(); }; hookTimer.interval = 1200; hookTimer.start(); break;
        case "addstation": stationDlgs.get().add(); break;
        case "addstation-url": stationDlgs.get().addByUrl(); break;
        case "editstation": stationDlgs.get().edit("st04"); break;
        case "playlists-move": win.navigate("playlists", {}); break;
        // Scroll My Albums, go Home, come Back: the page returns where it was (HM-42, LB-124).
        case "scrollback":
            win.navigate("albums", {});
            seq.steps = [() => root.win.scrollPage(1400), () => root.win.navigate("home", {}), () => root.win.back()];
            seq.start();
            break;
        case "nugsbrowse": win.navigate("service:nugs", { section: "browse" }); break;
        case "nugsyear": win.navigate("nugsyear", { year: 1995 }); break;
        case "nugssong": win.navigate("nugssong", { song: "Dark Star" }); break;
        case "nugssearch": win.navigate("nugssearch", { terms: "Beethoven", tab: "venues" }); break;
        case "qobuztaste": win.navigate("service:qobuz", { section: "taste" }); break;
        // Mock only: drive group A's controls to their calls once (the mock log shows each).
        case "fire":
            if (!root.mockSocket) { console.warn("refusing a-fire without a mock socket"); break; }
            addBookmark("Fire test"); renameBookmark("b1", "Renamed"); reorderBookmarks(["b2", "b1"]); removeBookmarks(["b1"]);
            Roon.muse("bookmarkOpen", { id: "b1" });
            stepVolume(1, false); stepVolume(-1, true); muteAll();
            openShareLink("roon://open/album?id=1");
            importDlg.get().begin(["file:///home/noa/Music/new"]); importDlg.get().pick({ oid: "13", current: false, online: true });
            Roon.muse("importFiles", { paths: importDlg.get().paths, location: "13" }); importDlg.item?.close();
            stationDlgs.get().edit("st04");
            jump.type("K");
            alertBar.act("update"); alertBar.act("reload");
            Roon.muse("radioStreamPlay", { oid: "9902" });
            break;
        case "jump": win.navigate("albums", {}); hookTimer.step = () => { jump.type("KE"); }; hookTimer.interval = 600; hookTimer.start(); break;
        case "cantjump": cannotJumpDlg.get().heading = "Can't jump"; cannotJumpDlg.get().message = "You can't quick jump using this sort method."; cannotJumpDlg.get().open(); break;
        }
    }
    Lazy { id: stationDlgs; StationActions { onBrowse: root.win.navigate("liveradio", {}); onToast: text => root.snackbar.show(text) } }
    Timer { id: hookTimer; interval: 800; property var step: null; onTriggered: if (step) step() }
    Timer { id: seq; interval: 1200; repeat: true; property var steps: []; onTriggered: { if (steps.length === 0) { stop(); return; } const f = steps[0]; steps = steps.slice(1); f(); } }
}
