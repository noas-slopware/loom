import QtQuick
import QtQuick.Controls.Basic
import QtCore
import Loom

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
        case "folder": win.navigate("folders", {}); return;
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
            const replace = (page, args) => { root.win.back(); root.win.go(page, args); };
            if (["albums", "tracks", "artists", "composers", "works"].indexOf(o.page) >= 0) {
                root.win.back();
                root.win.navigate(o.page === "works" ? "compositions" : o.page, {});
                return;
            }
            if (o.failed || !o.oid) { root.win.setArgs({ id: String(o.id), failed: true }); return; }
            if (o.page === "album" && o.key) replace("album", { key: String(o.key) });
            else if (o.page === "artist" && o.key) { root.win.back(); root.win.openArtist(String(o.key)); }
            else if (o.page === "work" && o.key) { root.win.back(); root.win.openWork(String(o.key)); }
            else if (o.page === "tag") { root.win.back(); root.win.openTag(String(o.key || o.oid)); }
            else if (o.page === "mix") { root.win.back(); root.win.openMix(String(o.oid)); }
            else if (o.page === "artist") { root.win.back(); root.win.openArtist("", String(o.oid)); }
            else if (o.page === "playlist") { root.win.back(); root.win.openPlaylist(String(o.oid)); }
            else root.win.setArgs({ id: String(o.id), failed: true });
        }
    }
    Component {
        id: bookmarkLoadingPage
        Item {
            readonly property bool failed: !!root.win.current.args.failed
            LoadingState { visible: !parent.failed; anchors.centerIn: parent; width: Math.min(parent.width - Ui.spacingXXL * 2, 360); text: "Loading…" }
            EmptyState { visible: parent.failed; anchors.centerIn: parent; width: Math.min(parent.width - Ui.spacingXXL * 2, 360); icon: "error"; text: "Error loading saved page" }
        }
    }

    // ---- Pages this file adds (Main.pageComponent asks here first) ----------------------------------
    function pageFor(page) {
        if (Roon.arcMode) {
            const c = ({ downloads: arcDownloadsPage, smartdownloads: arcSmartDownloadsPage, muse: arcMusePage, musedetail: arcMuseDetailPage, musepresets: arcMusePresetsPage })[page];
            if (c) return c;
        }
        switch (page) {
        case "bookmarkloading": return bookmarkLoadingPage;
        case "dailypicks": return dailyPicksPage;
        case "exploregenre": return exploreGenrePage;
        case "radiostation": return radioStationPage;
        case "radiocategory": return radioCategoryPage;
        case "radioall": return radioAllPage;
        case "nugsyear": case "nugssong": case "nugsvenue": return nugsPage;
        case "nugssearch": return nugsSearchPage;
        }
        return null;
    }
    // Loom ARC's own pages (qml/arc).
    Component { id: arcDownloadsPage; DownloadsPage {} }
    Component { id: arcSmartDownloadsPage; SmartDownloadsPage {} }
    Component { id: arcMusePage; ArcMusePage {} }
    Component { id: arcMuseDetailPage; ArcMuseDetailPage { block: root.win.current.args.block || "eq" } }
    Component { id: arcMusePresetsPage; ArcMusePresetsPage {} }
    // Its sign-in and its questions lie over the window.
    Loader { id: arcOverlays; active: Roon.arcMode; sourceComponent: ArcOverlays {} }
    // nugs: artists of a year (SV-43), a song's and a venue's shows (SV-45, SV-46).
    Component {
        id: nugsPage
        NugsPage {
            mode: root.win.current.page === "nugsyear" ? "year" : root.win.current.page === "nugssong" ? "song" : "venue"
            args: root.win.current.args
            onOpenAlbum: key => root.win.openAlbum(key)
            onOpenArtist: key => root.win.openArtist(key)
        }
    }
    // View all nugs search results (SV-47): Venues / Songs with their counts, the Filter, Roon's titles and empties.
    Component {
        id: nugsSearchPage
        Flickable {
            id: ns
            readonly property var a: root.win.current.args
            property string tab: a.tab || "venues"
            property string filter: ""
            function focusFilter() { nsFilter.open = true; }
            readonly property var venues: Roon.searchView.nugsVenues || []
            readonly property var songs: Roon.searchView.nugsSongs || []
            readonly property var all: tab === "venues" ? venues : songs
            readonly property var shown: all.filter(x => filter === "" || String(x.title || "").toLowerCase().indexOf(filter.toLowerCase()) >= 0)
            contentHeight: nsCol.height + Ui.spacingXXL
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Column {
                id: nsCol
                x: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingL
                PageHeader { title: (ns.tab === "venues" ? "All show location search results for \"" : "All show song search results for \"") + (ns.a.terms || "") + "\""; titleSize: Ui.fontSizeXXLarge }
                Row {
                    spacing: Ui.spacingM
                    ConnectedButtonGroup {
                        buttonHeight: Ui.buttonHeightXS
                        value: ns.tab
                        options: [{ text: "Venues (" + ns.venues.length + ")", value: "venues" }, { text: "Songs (" + ns.songs.length + ")", value: "songs" }]
                        onSelected: v => ns.tab = v
                    }
                    FilterField { id: nsFilter; anchors.verticalCenter: parent.verticalCenter; text: ns.filter; onChanged: t => ns.filter = t }
                }
                EmptyState {
                    visible: ns.shown.length === 0
                    width: parent.width
                    icon: "search_off"
                    text: ns.filter !== "" ? (ns.tab === "venues" ? "No venues match \"" : "No songs match \"") + ns.filter + "\"" : ns.tab === "venues" ? "No venues found." : "No songs found."
                }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    Repeater {
                        model: ns.shown
                        delegate: DChip {
                            required property var modelData
                            iconName: ns.tab === "venues" ? "location_on" : "music_note"
                            text: modelData.title || ""
                            onClicked: ns.tab === "venues" ? root.win.navigate("nugsvenue", { venue: modelData.id || modelData.key, name: modelData.title }) : root.win.navigate("nugssong", { song: modelData.title })
                        }
                    }
                }
            }
        }
    }
    // Daily Picks view all (HM-12): the box's whole album list.
    Component {
        id: dailyPicksPage
        ViewAllAlbumsPage {
            readonly property var box: (Roon.home.dailyPicksBoxes || []).find(b => b.id === root.win.current.args.id) || ({})
            title: box.viewAllTitle || "Your Daily Picks"
            subtitle: box.date ? Qt.formatDate(new Date(box.date), "MMMM d, yyyy") : Qt.formatDate(new Date(), "MMMM d, yyyy")
            albums: box.albums || []
            onOpenAlbum: key => root.win.openAlbum(key)
        }
    }
    // Discover's genre / decade view all (HM-57).
    Component {
        id: exploreGenrePage
        ViewAllAlbumsPage {
            header: root.win.current.args.header || ""
            title: root.win.current.args.title || ""
            albums: root.win.current.args.albums || []
            byYear: true
            onOpenAlbum: key => root.win.openAlbum(key)
        }
    }
    function openStation(row) { if (row && row.key) win.navigate("radiostation", { key: String(row.key) }); }
    function openCategory(row) { if (row && row.key) win.navigate("radiocategory", { key: String(row.key) }); }
    Component {
        id: radioStationPage
        RadioStationPage {
            key: root.win.current.args.key || ""
            onOpenCategory: row => root.openCategory(row)
            onToast: text => root.snackbar.show(text)
        }
    }
    Component {
        id: radioCategoryPage
        RadioCategoryPage {
            key: root.win.current.args.key || ""
            onOpenStation: row => root.openStation(row)
            onOpenCategory: row => root.openCategory(row)
            onOpenAll: (list, title, args) => root.win.navigate("radioall", { list: list, title: title, args: args })
        }
    }
    // A Live Radio section's "More": the whole list, with the section's sort.
    Component {
        id: radioAllPage
        Flickable {
            id: ra
            readonly property var a: root.win.current.args
            contentHeight: allCol.height + Ui.spacingXXL
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Component.onCompleted: Roon.loadList(a.list, a.args || {})
            property string sort: "popularity"
            property bool flipped: false
            RowsArray { id: allRows; source: Roon.list(ra.a.list); byName: ra.sort === "name"; reversed: ra.flipped }
            Column {
                id: allCol
                x: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingL
                PageHeader { title: ra.a.title || ""; subtitle: Ui.countOf(allRows.rows.length, "stations") }
                RadioSection {
                    width: parent.width
                    title: ""
                    rows: allRows.rows
                    maxRows: 0
                    sortOptions: ra.a.list === "recentradio" ? [] : [{ value: "popularity", label: "Popularity" }, { value: "name", label: "Name" }]
                    sortValue: ra.sort
                    flipped: ra.flipped
                    onSortChosen: v => ra.sort = v
                    onFlip: ra.flipped = !ra.flipped
                    onOpenStation: row => root.openStation(row)
                }
                LoadingState { visible: allRows.rows.length === 0 && !!Roon.list(ra.a.list).loading; width: parent.width }
                EmptyState { visible: allRows.rows.length === 0 && !Roon.list(ra.a.list).loading; width: parent.width; icon: "radio"; text: "No stations to show." }
            }
        }
    }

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
            else if (p === "genre") { root.genreEditor.genre = root.win.current.args.name || ""; root.genreEditor.open(); }
            else if (p === "playlist" && root.win.current.args.oid) root.playlistActions.edit(root.win.current.args.oid);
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
            width: Ui.spacingXXL * 2; height: Ui.spacingXXL * 4
            anchors.verticalCenter: parent.verticalCenter
            x: isBack ? 0 : parent.width - width
            visible: !Ui.compact && can
            HoverHandler { id: edgeHover }
            Rectangle {
                id: edgeBtn
                anchors.verticalCenter: parent.verticalCenter
                x: edge.isBack ? Ui.spacingS : parent.width - width - Ui.spacingS
                width: Ui.buttonHeightM; height: width; radius: width / 2
                color: Theme.secondaryContainer
                opacity: edgeHover.hovered ? 0.95 : 0
                scale: edgeHover.hovered ? 1 : 0.8
                Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
                Behavior on scale { NumberAnimation { duration: Ui.defaultEffects } }
                DIcon { anchors.centerIn: parent; name: edge.modelData.icon; color: Theme.onSecondaryContainer }
                Accessible.role: Accessible.Button
                Accessible.name: edge.modelData.tip
                StateLayer { radius: parent.radius; hovered: edgeMouse.containsMouse; pressed: edgeMouse.pressed }
                MouseArea {
                    id: edgeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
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
    VolumeFeedback { id: feedback; anchors.horizontalCenter: parent.horizontalCenter; y: Ui.spacingXXL * 2 }

    // ---- Roon's busy window (win_spinner, SH-12): a spinner and one of the label__spinner_* texts while a
    // call waits for the Core (Ui.busy / Ui.busyDone). A safety timer closes it if no answer ever comes.
    Popup {
        id: busyWindow
        property string text: "Loading..."
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        modal: true
        dim: true
        focus: false
        closePolicy: Popup.CloseOnEscape
        padding: Ui.spacingXL
        background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
        Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
        contentItem: Row {
            spacing: Ui.spacingL
            BusyIndicator { running: busyWindow.visible; anchors.verticalCenter: parent.verticalCenter; width: 40; height: 40 }
            StyledText { anchors.verticalCenter: parent.verticalCenter; text: busyWindow.text; font.pixelSize: Ui.fontSizeLarge }
        }
        onOpened: busyGuard.restart()
        onClosed: busyGuard.stop()
        Timer { id: busyGuard; interval: 20000; onTriggered: busyWindow.close() }
    }
    Connections {
        target: Ui
        function onBusy(text) { busyWindow.text = text || "Loading..."; busyWindow.open(); }
        function onBusyDone() { busyWindow.close(); }
    }

    // ---- Drag and drop import (SH-84, SH-85, SH-86) ----------------------------------------------
    DropArea {
        anchors.fill: parent
        enabled: Roon.features.files
        keys: ["text/uri-list"]
        onDropped: drop => { if (drop.hasUrls) { importDlg.begin(drop.urls); drop.accept(); } }
    }
    ImportDialog { id: importDlg; onAddFolder: root.win.navigate("settings", { tab: "storage" }) }
    ImportDuplicatesDialog { id: importDupsDlg }

    // ---- Core messages: the hero card (SH-70) ----------------------------------------------------
    MessageHero { id: hero }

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
    BigImageDialog { id: bigImage }
    Connections { target: Ui; function onBigImage(key) { bigImage.show(key); } }

    // ---- Onboarding wizards (SH-80, SH-81) and Add Music (HM-53) -----------------------------------
    OnboardingWizard { id: wizard; onAddFolder: root.win.navigate("settings", { tab: "storage", addFolder: true }) }
    function openWizard(step) { wizard.openAt(step); }
    AddMusicDialog { id: addMusic; onAddFolder: root.win.navigate("settings", { tab: "storage", addFolder: true }); onOpenWizard: root.openWizard("folders") }
    function openAddMusic() { addMusic.open(); }
    // Roon runs the wizards when a Core is set up; Loom offers them once per Core that has no enabled music
    // location at all (never in mock, screenshot or dry runs).
    Settings { id: wizardStore; category: "onboarding"; property string doneCores: "" }
    readonly property bool needsWizard: !Ui.sandboxed && Roon.internalLink === "connected" && !!Roon.coreId
        && (Roon.storage.locations || []).length > 0 && !(Roon.storage.locations || []).some(l => l.isEnabled)
        && wizardStore.doneCores.split(",").indexOf(Roon.coreId) < 0
    onNeedsWizardChanged: if (needsWizard) {
        wizardStore.doneCores = (wizardStore.doneCores ? wizardStore.doneCores + "," : "") + Roon.coreId;
        openWizard("folders");
    }

    // ---- Support, About, Help (SH-56, SH-89) -------------------------------------------------------

    // ---- Core chooser (SH-71) and "Select a different Roon Server" ----------------------------------
    signal needHelpFinding
    RoonOsDialog { id: roonOs }
    CoreChooser { id: chooser; onNeedHelpFinding: root.needHelpFinding(); onConfigureRoonOs: roonOs.begin() }
    function chooseCore() { chooser.open(); }
    // At start without a chosen Core and several to pick from: Roon's chooser comes first.
    Timer {
        interval: 3000
        running: !Ui.sandboxed && !Roon.arcMode && !Roon.coreId && (Roon.cores || []).length > 1
        onTriggered: if (!Roon.coreId) chooser.open()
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
    DDialog {
        id: shareError
        readonly property var s: Roon.shareLinkOpen || ({})
        readonly property var err: typeof s.error === "object" && s.error ? s.error : ({ title: "", text: s.error || "" })
        readonly property bool wanted: !!s.failed || !!err.title
        onWantedChanged: if (wanted) open()
        heading: err.title || "Can't Access this Content"
        StyledText { width: parent.width; text: shareError.err.text || ""; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant }
        buttons: [ DButton { variant: "text"; text: "OK"; onClicked: shareError.close() } ]
    }

    // Always open on Home: do not restore the previous session's navigation stack.

    // ---- Type to jump and the scroll bubble on the browser pages (SH-13, LB-09, LB-123) --------------------
    readonly property string browserPage: {
        const p = win ? win.current.page : "";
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
        onCannotJump: (title, message) => { cannotJumpDlg.heading = title; cannotJumpDlg.message = message; cannotJumpDlg.open(); }
    }
    DDialog {
        id: cannotJumpDlg
        property string message
        StyledText { width: parent.width; text: cannotJumpDlg.message; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "OK"; onClicked: cannotJumpDlg.close() } ]
    }
    ScrollBubble {
        parent: root.pane
        z: 6
        anchors.right: parent ? parent.right : undefined
        anchors.rightMargin: Ui.spacingL + 12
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
        trackedEntry = win ? win.current : null;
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
        anchors.margins: Ui.spacingM
        onOpenSettings: tab => root.win.navigate("settings", { tab: tab })
        onOpenDownloads: root.win.navigate("downloads", {})
        onReloadPage: root.reloadPage()
        onViewExports: if (root.alertsDialog) root.alertsDialog.open()
    }
    CoreStateScreen {
        id: coreScreen
        parent: root.pane
        z: 4
        y: root.topBar ? root.topBar.height : 0
        height: parent ? parent.height - y : 0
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
        case "bookmark-add": root.bookmarksDialog.mode = "add"; root.bookmarksDialog.suggestedName = root.win.bookmarkName(); root.bookmarksDialog.open(); break;
        case "bookmark-add-empty": root.bookmarksDialog.mode = "add"; root.bookmarksDialog.suggestedName = ""; root.bookmarksDialog.open(); hookTimer.step = () => root.bookmarksDialog.save(); hookTimer.start(); break;
        case "bookmark-manage": root.bookmarksDialog.mode = "manage"; root.bookmarksDialog.open(); break;
        case "chooser": chooser.open(); break;
        case "import": importDlg.begin(["file:///home/noa/Music/Kessoku Band", "file:///home/noa/Music/single.flac"]); break;
        case "import-images": importDlg.begin(["file:///home/noa/cover.jpg"]); break;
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
        case "addstation": stationDlgs.add(); break;
        case "addstation-url": stationDlgs.addByUrl(); break;
        case "editstation": stationDlgs.edit("st04"); break;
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
            importDlg.begin(["file:///home/noa/Music/new"]); importDlg.pick({ oid: "13", current: false, online: true });
            Roon.muse("importFiles", { paths: importDlg.paths, location: "13" }); importDlg.close();
            stationDlgs.edit("st04");
            jump.type("K");
            alertBar.act("update"); alertBar.act("reload");
            Roon.muse("radioStreamPlay", { oid: "9902" });
            break;
        case "jump": win.navigate("albums", {}); hookTimer.step = () => { jump.type("KE"); }; hookTimer.interval = 600; hookTimer.start(); break;
        case "cantjump": cannotJumpDlg.heading = "Can't jump"; cannotJumpDlg.message = "You can't quick jump using this sort method."; cannotJumpDlg.open(); break;
        }
    }
    StationActions { id: stationDlgs; onBrowse: root.win.navigate("liveradio", {}); onToast: text => root.snackbar.show(text) }
    Timer { id: hookTimer; interval: 800; property var step: null; onTriggered: if (step) step() }
    Timer { id: seq; interval: 1200; repeat: true; property var steps: []; onTriggered: { if (steps.length === 0) { stop(); return; } const f = steps[0]; steps = steps.slice(1); f(); } }
}
