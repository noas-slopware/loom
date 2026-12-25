import QtQuick
import QtCore
import QtQuick.Controls.Basic
import Loom

// Layout: M3 Expressive navigation rail on a tonal background, the page in a
// rounded content pane, the queue as a docked side pane that pushes the page,
// and the player as a rounded toolbar card along the bottom. Roon's
// destinations, flows and shortcuts, arranged the DMS/M3E way.
ApplicationWindow {
    id: win
    width: 1440
    height: 900
    minimumWidth: 720
    minimumHeight: 560
    visible: true
    readonly property string appName: Roon.arcMode ? "Loom ARC" : "Loom"
    title: Roon.nowPlaying.title ? Roon.nowPlaying.title + " · " + appName : appName
    color: Theme.surfaceContainer

    readonly property real inset: Ui.spacingM   // DMS windowInset

    // Back/forward history (Roon's arrows, Ctrl+Left / Ctrl+Right).
    property var history: [{ page: "home", args: {} }]
    property int historyIndex: 0
    readonly property var current: history[historyIndex]
    property bool railManual: false
    property bool railManualExpanded: true
    readonly property bool compact: width < 600
    Binding { target: Ui; property: "compact"; value: win.compact }
    property bool drawerOpen: false
    onCompactChanged: drawerOpen = false
    readonly property bool railExpanded: compact ? true : width >= 1100 ? (railManual ? railManualExpanded : Roon.railStartsExpanded) : false
    function setRailExpanded(on) { railManual = true; railManualExpanded = on; }
    function toggleRail() { if (compact) drawerOpen = !drawerOpen; else setRailExpanded(!railExpanded); }
    Connections {
        target: Roon
        function onPrefsChanged() { win.railManual = false; }
    }
    property bool queueOpen: false        // side pane open
    property string sideTab: "queue"
    // Now Playing's page (Roon's switcher), kept while the page is rebuilt or closed.
    property string npPage: ""
    readonly property bool nowPlayingOpen: current.page === "nowplaying"

    function navigate(page, args) {
        const h = history.slice(0, historyIndex + 1);
        h.push({ page: page, args: args || {} });
        history = h;
        historyIndex = h.length - 1;
    }
    function back() { if (historyIndex > 0) historyIndex--; }
    // Update the current entry's args in place (the search page keeps its query there).
    function setArgs(args) {
        const h = history.slice();
        h[historyIndex] = { page: h[historyIndex].page, args: args || {} };
        history = h;
    }
    // Bookmarks: on the Core like Roon's (shell/ShellA.qml).
    readonly property var bookmarks: shellA.bookmarks
    function bookmarkName() {
        const c = win.current, a = c.args || {};
        switch (c.page) {
        case "album": return Roon.album.title || "Album";
        case "artist": return Roon.artist.name || "Artist";
        case "work": return Roon.work.title || "Composition";
        case "playlist": return (Roon.playlistInfo && Roon.playlistInfo.title) || "Playlist";
        case "genre": return a.name || "Genre";
        case "tag": return Roon.tagInfo.name || "Tag";
        case "search": return a.terms ? "Search: " + a.terms : "Search";
        case "servicemore": return (a.spec && a.spec.title) || "TIDAL";
        case "servicegenre": return (a.spec && a.spec.name) || "TIDAL";
        default: {
            const names = { home: "Home", discover: "Discover", albums: "My Albums", artists: "My Artists", tracks: "My Tracks",
                            compositions: "Compositions", composers: "Composers", history: "History",
                            listenlater: "Listen Later", tags: "Tags", myliveradio: "My Live Radio",
                            liveradio: "Live Radio", genres: "Genres", playlists: "Playlists", settings: "Settings" };
            return names[c.page] || (c.page.startsWith("service:") ? c.page.substring(8).toUpperCase() : c.page);
        }
        }
    }
    // Reopen a page with its data, the same way the links to it do.
    function go(page, args) {
        args = args || {};
        if (page === "album" && args.key) openAlbum(args.key);
        else if (page === "artist" && (args.key || args.oid)) openArtist(args.key || "", args.oid || "");
        else if (page === "work" && args.key) openWork(args.key);
        else if (page === "playlist" && args.oid) openPlaylist(args.oid);
        else if (page === "genre" && args.name) { Roon.openGenre(args.name); navigate("genre", args); }
        else if (page === "tag" && args.id) openTag(args.id);
        else navigate(page, args);
    }
    function pageComponent() {
        switch (win.current.page) {
        case "home": return homePage;
        case "albums": return albumsPage;
        case "artists": return artistsPage;
        case "artist": return artistPage;
        case "work": return workPage;
        case "tracks": return tracksPage;
        case "compositions": return worksPage;
        case "history": return historyPage;
        case "listenlater": return listenLaterPage;
        case "tags": return tagsPage;
        case "tag": return tagPage;
        case "myliveradio": return myRadioPage;
        case "liveradio": return radioPage;
        case "homemore": return homeMorePage;
        case "discover": return discoverPage;
        case "genres": return genresPage;
        case "nugstracks": return nugsTracksPage;
        case "genre": return genrePage;
        case "genrealbums": return genreAlbumsPage;
        case "genreartists": return genreArtistsPage;
        case "playlist": return playlistPage;
        case "composers": return composersPage;
        case "album": return albumPage;
        case "search": return searchPage;
        case "playlists": return playlistsPage;
        case "nowplaying": return nowPlayingPage;
        case "settings": return settingsPage;
        case "mix": return mixPage;
        case "viewall": return viewAllPage;
        case "folders": return foldersPage;
        case "folder": return folderPage;
        case "servicemore": return serviceMorePage;
        case "servicegenre": return serviceGenrePage;
        default: return shellA.pageFor(win.current.page) || (win.current.page.startsWith("service:") ? servicePage : placeholderPage);
        }
    }
    function forward() { if (historyIndex < history.length - 1) historyIndex++; }
    function openAlbum(key) { Roon.openAlbum(key); navigate("album", { key: key }); }
    // The album with tracks highlighted (AlbumPage.highlight): track oids or keys.
    function openAlbumAt(key, highlight) { if (!key) return; Roon.openAlbum(key); navigate("album", { key: key, highlight: highlight || [] }); }
    function openPlaylist(oid) { if (!oid) return; Roon.openPlaylist(oid); navigate("playlist", { oid: oid }); }
    // A page opened by object id learns its PerformerId when the artist arrives, so back, forward and bookmarks keep a key, not a session oid.
    Connections {
        target: Roon
        function onArtistChanged() {
            const c = win.current, a = c.args || {};
            if (c.page === "artist" && !a.key && a.oid && !!Roon.artist.key && (!Roon.artist.oid || String(Roon.artist.oid) === String(a.oid)))
                win.setArgs({ key: String(Roon.artist.key) });
        }
    }
    // By PerformerId, or by the object (an item menu's "Go to <name>" when loomd has no key yet): loomd resolves the oid.
    function openArtist(key, oid) {
        if (!key && !oid) return;
        Roon.openArtist(key || "", key ? "" : oid);
        navigate("artist", key ? { key: key } : { oid: oid });
    }
    function openWork(key) { if (!key) return; Roon.openWork(key); navigate("work", { key: key }); }
    // A tag's page by its TagId; the page asks the Core for it (so back, forward and Refresh reload it).
    function openTag(id) { if (id) navigate("tag", { id: id }); }
    // Roon's label page: the album browser with the Label Focus (DT-28, DT-129).
    // An artist opened on a tab with a filter (ArtistPage.entry).
    function openArtistAt(key, entry) { if (!key) return; Roon.openArtist(key, ""); navigate("artist", { key: key, entry: entry || ({}) }); }
    function openMix(oid) { if (!oid) return; Roon.muse("openMix", { oid: oid }); navigate("mix", { oid: oid }); }
    function openLabel(name) { if (!name) return; Roon.setAlbumsView({ focus: [{ column: "labels", id: name, text: name, exclude: false }], favorites: false, filter: "" }); navigate("albums", {}); }
    // A folder by its ContentLocation; the page asks the Core for it from its args, so back/forward work.
    function openFolder(location, path) { if (location) navigate("folder", { location: location, path: path || "" }); }
    // Deep-link entry point for CLI flags and dms-plugin-roon IPC.
    function openDeepLink(req) {
        if (!req) return;
        // A track share link opens its album with the track highlighted (`highlightTrack`: the album page scrolls to it).
        if (req.album) { if (req.highlightTrack) openAlbumAt(String(req.album), [String(req.highlightTrack)]); else openAlbum(String(req.album)); return; }
        if (req.artist) { openArtist(String(req.artist)); return; }
        if (req.work) { openWork(String(req.work)); return; }
        if (req.playlist) { openPlaylist(String(req.playlist)); return; }
        if (req.search) {
            const q = String(req.search);
            navigate("search", { terms: q });
            Roon.search(q);
            return;
        }
        const p = String(req.page || "");
        if (p === "queue") { sideTab = "queue"; queueOpen = true; }
        else if (p === "lyrics") { npPage = "Lyrics"; navigate("nowplaying", {}); }
        else if (p === "nowplaying") { npPage = "NowPlaying"; navigate("nowplaying", {}); }
        else if (p === "settings" || p === "extensions") { navigate("settings", {}); }
        else if (p.startsWith("settings/")) { navigate("settings", { tab: p.substring(9) }); }
        else if (p !== "") { navigate(p, {}); }
    }
    // Roon's ✕ / Ctrl+S: Now Playing is an overlay over the browser, closing goes back to it.
    function closeNowPlaying() {
        if (!nowPlayingOpen)
            return;
        if (historyIndex > 0)
            back();
        else
            navigate("home", {});
    }
    function toggleNowPlaying() {
        if (nowPlayingOpen)
            closeNowPlaying();
        else
            navigate("nowplaying", {});
    }

    // Used by --screenshot.
    function openShareLink(url) { shellA.openShareLink(String(url)); }
    // --press "<text>@<ms>" (test hook, --dry-run / --mock only): run the visible button or menu entry with that label
    // through its own handler, for controls a synthetic click cannot reach.
    function pressText(t) {
        function walk(it) {
            if (!it || !it.visible) return false;
            if (typeof it.pick === "function" && it.modelData && it.modelData.text === t) { it.pick(); return true; }
            if ((it.text === t || (it.text === undefined && it.tooltip === t)) && it.enabled !== false && typeof it.clicked === "function" && it.width > 0) { it.clicked(); return true; }
            const kids = it.children || [];
            for (let i = kids.length - 1; i >= 0; i--) if (walk(kids[i])) return true;   // topmost sibling first
            return false;
        }
        // A popup's content is not among the overlay's QML children: the shell keeps the open DDialog / DMenu popups.
        for (let i = popupStack.length - 1; i >= 0; i--) if (walk(popupStack[i].contentItem)) return true;
        return walk(win.contentItem);
    }
    property var popupStack: []
    function popupOpened(p) { popupStack = popupStack.filter(x => x !== p).concat([p]); }
    function popupClosed(p) { popupStack = popupStack.filter(x => x !== p); }

    function showPage(name) {
        if (name.startsWith("yor-")) { yorStory.hook(name.slice(4)); return; }   // Year On Record (yor/YorStory.qml)
        if (name.startsWith("a-")) { shellA.hook(name.slice(2)); return; }   // group A hooks (shell/ShellA.qml)
        // DUXROON_SHOT_SORTS="albums=added,albums=added": pick sorts through the real handler first.
        for (const pick of (Qt.application.arguments.indexOf("--shot-sorts") >= 0 ? Qt.application.arguments[Qt.application.arguments.indexOf("--shot-sorts") + 1] : "").split(",").filter(x => x.indexOf("=") > 0))
            Roon.chooseSort(pick.split("=")[0], pick.split("=")[1]);
        // Sort and Focus hooks: "<page>-sortmenu" opens a page's SORT BY menu; "albums-focus" opens
        // the Focus panel (--shot-focus applies values), "+header-<col>", "+more-<col>", "+scroll-<col>"
        // and "+smart" then open that column's menu, its View more, scroll to it, or the smart dialog.
        if (name.endsWith("-sortmenu")) { navigate(name.slice(0, -9), {}); pendingShot.action = "sortmenu"; pendingShot.start(); return; }
        if (name.startsWith("albums-focus")) {
            navigate("albums", {});
            focusShot.start();
            const plus = name.indexOf("+");
            if (plus > 0) { pendingShot.action = name.slice(plus + 1); pendingShot.start(); }
            return;
        }
        // Browser Focus panels: tracks-focus, artists-focus, composers-focus, compositions-focus (+more-<col>).
        const fm = /^(tracks|artists|composers|compositions)-focus/.exec(name);
        if (fm) {
            navigate(fm[1], {});
            focusShot.start();
            const plus = name.indexOf("+");
            if (plus > 0) { pendingShot.action = name.slice(plus + 1); pendingShot.start(); }
            return;
        }
        // Round 6: "r6-<surface>[-<variant>]" selects rows on that page and does what the variant names (selection bar hooks).
        if (name.startsWith("c-")) { cShots.run(name.slice(2)); return; }   // MUSE, Settings, editors (qml/ShotsC.qml)
        const r6 = /^r6-([a-z]+)(?:-(.+))?$/.exec(name);
        if (r6) { r6Shot.start2(r6[1], r6[2] || ""); return; }
        if (name.startsWith("b-")) { shotB.run(name.substring(2)); return; }
        switch (name) {
        case "queue": sideTab = "queue"; queueOpen = true; break;
        case "lyrics": sideTab = "lyrics"; queueOpen = true; break;
        case "volume": player.openVolume(); break;
        case "zones": player.openZones(); break;
        case "profile": topBar.openProfileMenu(); break;
        case "artistdisco": navigate("artists", {}); artistShot.start(); discoShot.start(); break;
        case "artistworks": navigate("composers", {}); artistShot.start(); worksTabShot.start(); break;
        // --work <key> picks the composition (default: the first row of Compositions).
        case "work": navigate("compositions", {}); workShot.start(); break;
        // Work page states: the Albums view, and the VIEW / SORT BY menu open.
        case "workalbums": navigate("compositions", {}); workShot.start(); pageShot.act = "albums"; pageShot.start(); break;
        case "workpartial": navigate("compositions", {}); workShot.start(); pageShot.act = "partial"; pageShot.start(); break;
        case "workmenu": navigate("compositions", {}); workShot.start(); pageShot.act = "menu"; pageShot.start(); break;
        case "trackmenu":
            if (Roon.mock) { navigate("albums", {}); tmShot.artists = 2; tmShot.start(); }
            else if (Ui.mockRun) { navigate("albums", {}); albumShot.start(); menuShot.what = "menutrackbar"; menuShot.start(); }
            else { navigate("albums", {}); albumShot.start(); pageShot.act = "trackmenu"; pageShot.start(); }
            break;
        case "artistworksmenu": navigate("composers", {}); artistShot.start(); worksTabShot.start(); pageShot.act = "menu"; pageShot.interval = 9000; pageShot.start(); break;
        case "albumcredits": navigate("albums", {}); albumShot.start(); creditsShot.start(); break;
        case "bookmarks": navigate("albums", {}); topBar.showBookmarks(); break;
        case "bookmarkadd": navigate("albums", {}); bookmarksDialog.mode = "add"; bookmarksDialog.suggestedName = win.bookmarkName(); bookmarksDialog.open(); break;
        case "bookmarkmanage": bookmarksDialog.mode = "manage"; bookmarksDialog.open(); break;
        case "zonesettings": player.openZoneDialog("settings"); break;
        case "sleep": player.openZoneDialog("sleep"); break;
        case "shortcuts": shortcutsDlg.open(); break;
        case "moremenu": topBar.openMoreMenu(); break;
        case "zs-icons": case "zs-standby": case "zs-limits": case "zs-device": case "zs-picker": player.zoneHook(name.substring(3)); break;
        case "displays": player.openDisplays(); break;
        case "delete-summary": case "delete-items": case "delete-confirm": case "delete-result": case "delete-stream": {
            // Mock-socket hooks: the album's menu entry sends previewDelete; the mock answers it.
            navigate("albums", {});
            deleteShot.which = name.substring(7);
            deleteShot.start();
            break;
        }
        // The album ⋯ for a local item (Delete… shows), and the same menu for a streaming one (Remove from library…).
        case "menu-album-local": case "menu-album-stream": navigate("albums", {}); menuLocalShot.stream = name.endsWith("stream"); menuLocalShot.start(); break;
        // dsp-peqall@<y>: every procedural EQ operation open, the editor scrolled to y.
        case "dsp-peqall@500": case "dsp-peqall@1100": case "dsp-peqall@1700": case "dsp-peqall@2300": player.openDsp(); player.dspShot("peq", true, parseInt(name.split("@")[1])); break;
        case "dsp": player.openDsp(); break;
        case "dsp-headroom": case "dsp-src": case "dsp-crossfeed": case "dsp-parametricEq": case "dsp-peq": case "dsp-headphoneEq": case "dsp-convolution": case "dsp-speakerSetup":
            player.openDsp(); player.selectDspKind(name.substring(4)); break;
        case "signalpath": player.openSignalPath(); break;
        case "settings-albumdisplay": navigate("settings", {}); settingsDlgShot.which = "albumDisplay"; settingsDlgShot.start(); break;
        case "settings-languages": navigate("settings", {}); settingsDlgShot.which = "languages"; settingsDlgShot.start(); break;
        case "settings-editorial": navigate("settings", {}); settingsDlgShot.which = "editorial"; settingsDlgShot.start(); break;
        case "settings-listenlater": navigate("settings", {}); settingsDlgShot.which = "listenLater"; settingsDlgShot.start(); break;
        case "settings-createprofile": navigate("settings", {}); settingsDlgShot.which = "createProfile"; settingsDlgShot.start(); break;
        case "settings-storage": navigate("settings", {}); settingsDlgShot.which = "storageSection"; settingsDlgShot.start(); break;
        case "settings-storage-add": case "settings-storage-edit": case "settings-storage-browse": case "settings-storage-share": case "settings-storage-remove":
            navigate("settings", {}); settingsDlgShot.which = name.substring(9); settingsDlgShot.start(); break;
        // Settings tabs and Core-settings dialogs: settings-tab-<setup|arc|backups|library|services>, settings-core-<skipped|import|backuplist|backupconfirm|hqplayer|cleanup|remotes>.
        case "settings-tab-setup": case "settings-tab-arc": case "settings-tab-backups": case "settings-tab-library": case "settings-tab-services":
            navigate("settings", {}); settingsDlgShot.which = "tab:" + name.substring(13); settingsDlgShot.start(); break;
        case "settings-core-skipped": case "settings-core-import": case "settings-core-backuplist": case "settings-core-backupconfirm": case "settings-core-hqplayer": case "settings-core-cleanup": case "settings-core-remotes":
            navigate("settings", {}); settingsDlgShot.which = name.substring(14); settingsDlgShot.start(); break;
        case "settings-authorizations": navigate("settings", {}); settingsDlgShot.which = "authorizations"; settingsDlgShot.start(); break;
        case "rail": setRailExpanded(false); navigate("albums", {}); break;
        // Shell fixtures (mock data; set by hand so every state can be rendered).
        case "railtoggle": toggleRail(); break;
        case "railexpand": setRailExpanded(true); navigate("myliveradio", {}); break;
        case "trackmenu-long": navigate("albums", {}); tmShot.artists = 9; tmShot.start(); break;
        case "sheet-credits": navigate("albums", {}); shCr.start(); break;
        case "sheet-lyrics": navigate("albums", {}); Roon.setTrackSheet({ kind: "lyrics", title: "可愛くてごめん", text: Array(6).fill("私が私の事を愛して\n何が悪いの? 嫉妬でしょうか?\n痛いだとか変わってるとか\n届きませんね そのリプライ\n").join("\n"), footer: "HoneyWorks" }); break;
        case "snack": navigate("albums", {}); snackbar.show("Added to Listen Later."); break;
        case "snack-long": navigate("albums", {}); snackbar.show("Could not reach the Core: the connection was refused after three attempts. Check that your Roon Server is running and try again later."); break;
        case "snack-dlg": player.openZoneDialog("settings"); snackbar.show("Your Roon Server refused the zone setting (InvalidRequest)."); break;
        case "zs-name": Roon.setZoneSettings({ name: "Gustard R26 with a very long zone name that keeps going and going", crossfade: 4, leveling: 2 }); player.openZoneDialog("settings"); break;
        case "sleep-on": Roon.setZoneSettings({ name: "Gustard R26", sleepOn: true, sleepMinutes: 30, sleepUntil: new Date(Date.now() + 1800000) }); player.openZoneDialog("sleep"); break;
        case "noconn": navigate("home", {}); break;
        // Roon's "Need help finding your Roon Server?" dialog, and the banner that offers it.
        case "core-help": navigate("home", {}); globalManualCoreDialog.open(); break;
        case "core-help-empty": navigate("home", {}); globalManualCoreDialog.open(); globalManualCoreDialog.invalid = true; break;
        case "core-banner": navigate("home", {}); pane.showCoreFallback = true; break;
        case "newplaylist": setRailExpanded(true); navigate("albums", {}); playlistActions.newPlaylist(); break;
        case "smart-picker": navigate("playlists", {}); playlistActions.newSmartPlaylist(); break;
        case "playlist-improve": navigate("playlist", { oid: "1003" }); improveShot.start(); break;
        case "playlist-edit": navigate("playlists", {}); playlistActions.edit("1003"); break;
        case "playlistsort": setRailExpanded(true); navigate("albums", {}); break;
        case "album":
            // Live rows load when the grid asks for them: show the albums first.
            navigate("albums", {});
            albumShot.start();
            break;
        // --terms <text> [--section <id>] [--open <section>:<n>] [--library-only]: never records a recent.
        case "search": navigate("search", { terms: win.hookArg("--terms"), section: win.hookArg("--section") }); searchShot.start(); break;
        // Autocomplete dropdown (mock socket): types --terms (default "kessoku") into the field.
        case "searchsuggest": navigate("search", { terms: "" }); hookShot.interval = 1200; hookShot.step = () => pageLoader.item.hookType(win.hookArg("--terms") || "kessoku"); hookShot.start(); break;
        case "searchnew": navigate("search", { terms: "" }); break;
        case "searchpopup": openSearchPopup(); break;
        case "searchpopup-type": openSearchPopup(); searchPopup.hookType("kess"); break;   // what Ctrl+F and the Search FAB do
        case "back": back(); break;
        // Mock only: the recents ✕ / Clear all / Enter, through the page's own handlers.
        case "searchremove":
        case "searchclear":
        case "searchsubmit":
            if (!Roon.mock) { console.warn("refusing", name, "on a live Core"); break; }
            if (pageLoader.item && pageLoader.item.hookRecents) pageLoader.item.hookRecents(name.substring(6));
            break;
        case "artist": navigate("artists", {}); artistShot.start(); break;
        case "playlist": navigate("playlists", {}); playlistShot.start(); break;
        // --genre <name> picks the genre (default Electronic); genrealbums / genreartists are its MORE grids.
        case "genre": case "genrealbums": case "genreartists": {
            const args = Qt.application.arguments, at = args.indexOf("--genre");
            navigate(name, { name: at >= 0 ? args[at + 1] : "Electronic" });
            break;
        }
        case "tidal": navigate("service:tidal", {}); break;
        case "tidal-explore": navigate("service:tidal", { section: "explore" }); break;
        case "tidal-playlists": navigate("service:tidal", { section: "playlists" }); break;
        case "tidal-collection": navigate("service:tidal", { section: "collection" }); break;
        case "tidal-end": navigate("service:tidal", {}); scrollShot.start(); break;
        case "tidal-explore-mid": navigate("service:tidal", { section: "explore" }); scrollShot.fraction = 0.5; scrollShot.start(); break;
        case "tidal-explore-end": navigate("service:tidal", { section: "explore" }); scrollShot.start(); break;
        case "tidal-genre": navigate("servicegenre", { spec: { service: "tidal", kind: "genre", name: "Pop", path: "Pop" } }); break;
        case "tidal-genre-end": navigate("servicegenre", { spec: { service: "tidal", kind: "genre", name: "Pop", path: "Pop" } }); scrollShot.start(); break;
        case "tidal-mood": navigate("servicegenre", { spec: { service: "tidal", kind: "mood", name: "Fiesta", path: "party" } }); break;
        case "tidal-more-mixes": navigate("servicemore", { spec: { service: "tidal", method: "GetDailyMixes", args: {}, title: "Mixes for you", kind: "mixes" } }); break;
        case "tidal-more-tracks": navigate("servicemore", { spec: { service: "tidal", method: "GetNewTracks", args: {}, title: "Recommended new tracks", kind: "tracks" } }); break;
        case "tidal-more-albums": navigate("servicemore", { spec: { service: "tidal", method: "GetNewAlbums", args: {}, title: "Suggested new albums", kind: "albums" } }); break;
        case "tidal-more-albums-end": navigate("servicemore", { spec: { service: "tidal", method: "GetNewAlbums", args: {}, title: "Suggested new albums", kind: "albums" } }); scrollShot.start(); break;
        case "tidal-more-playlists": navigate("servicemore", { spec: { service: "tidal", method: "GetRecommendedPlaylists", args: {}, title: "Staff picks", kind: "playlists" } }); break;
        case "tidal-more-genre": navigate("servicemore", { spec: { service: "tidal", method: "GetGenreAlbums", args: { kind: "genre", name: "Pop", path: "Pop" }, title: "Pop: New albums", kind: "albums" } }); break;
        case "tidal-playlist": navigate("service:tidal", {}); tidalPlaylistShot.target = Roon.shelf("tidal", "GetPopularPlaylists"); tidalPlaylistShot.onCountChanged(); break;
        // --folder <relative path> under the first storage root ("" = the root itself);
        // folderback also goes back one step after the drill.
        case "folder": case "folderback": navigate("folders", {}); folderShot.back = name === "folderback"; folderShot.start(); break;
        // Now Playing's pages: np-Lyrics, np-Bio, ...; np-customize opens Customize; np-queue opens
        // the queue pane after the first frames (the backdrop must follow a resize).
        case "np-customize": navigate("nowplaying", {}); npShot.start(); break;
        case "np-queue": navigate("nowplaying", {}); npQueueShot.start(); break;
        // ⋯ menu renders (only open menus and dialogs; nothing in them is pressed).
        case "menutrack": case "menufileinfo": case "menutags": case "menupicker": case "menupicker-new": case "menualbum":
            navigate("albums", {}); albumShot.start(); menuShot.what = name; menuShot.start(); break;
        case "menuartist": navigate("artists", {}); artistShot.start(); menuShot.what = name; menuShot.start(); break;
        case "menuplaylist": case "menurename": case "menudelete": navigate("playlists", {}); menuShot.what = name; menuShot.start(); break;
        case "menuplaylisttrack": navigate("playlists", {}); menuShot.what = "prep:" + name; menuShot.start(); break;
        case "menutracks": navigate("tracks", {}); menuShot.what = name; menuShot.start(); break;
        case "menutidaltrack": tidalShot.start(); break;
        case "menusearchtrack": case "menutidalinfo": navigate("search", { terms: "Bohemian Rhapsody" }); menuShot.what = "prep:" + name; menuShot.start(); break;
        case "menuqueue": case "menuqueueradio": case "menuqueueall": case "queuedrag": case "queuedrop":
            sideTab = "queue"; queueOpen = true; menuShot.what = name; menuShot.start(); break;
        // Tags: --tag <TagId> picks the tag page (default: the first tag listed).
        case "tagpage": navigate("tags", {}); tagShot.start(); break;
        case "taglink": navigate("albums", {}); albumShot.start(); tagLinkShot.start(); break;
        case "tagintag": openTag(Qt.application.arguments[Qt.application.arguments.indexOf("--tag") + 1]); tagInTagShot.start(); break;
        case "tagsinteract": navigate("tags", {}); tagInteractShot.start(); break;
        case "tagsfilter": navigate("tags", {}); tagFilterShot.start(); break;
        case "tagpagefilter": navigate("tags", {}); tagShot.start(); tagPageFilterShot.start(); break;
        case "tagnotfound": openTag("0b00000000000000000000000000000001"); break;
        case "createtag": navigate("tags", {}); createTagDialog.open(); break;
        case "tagscope": navigate("tags", {}); tagMenuShot.menu = "scope"; tagMenuShot.start(); break;
        case "tagsort": navigate("tags", {}); tagMenuShot.menu = "sort"; tagMenuShot.start(); break;
        // Streaming service pages: qobuz, qobuz-playlists, qobuz-collection, qobuz-genre (filter on), kkbox, kkbox-collection, nugs, nugs-artists, nugs-collection.
        case "qobuz": case "kkbox": case "nugs": navigate("service:" + name, {}); break;
        case "qobuz-playlists": case "qobuz-collection": case "kkbox-collection": case "nugs-artists": case "nugs-collection":
            navigate("service:" + name.split("-")[0], { section: name.split("-")[1] === "playlists" ? "playlists" : name.split("-")[1] }); break;
        case "liveradio-local": navigate("liveradio", {}); pagesShot.what = "liveradio-local"; pagesShot.start(); break;
        case "liveradio-recent": navigate("liveradio", {}); pagesShot.what = "liveradio-recent"; pagesShot.start(); break;
        case "liveradio-edit": navigate("myliveradio", {}); pagesShot.what = "station-edit"; pagesShot.start(); break;
        case "genres-filter": navigate("genres", {}); pagesShot.what = "genres-filter"; pagesShot.start(); break;
        case "home-more": navigate("home", {}); pagesShot.what = "home-more"; pagesShot.start(); break;
        case "artist-extras": navigate("artists", {}); artistShot.start(); break;
        case "qobuz-genre": navigate("service:qobuz", {}); pagesShot.what = "qobuz-genre"; pagesShot.start(); break;
        // LIB lane hooks: album-rating (hero), album-versions, album-credit-filter, edit-album / edit-track / edit-revert / edit-genre, menu-album-lib / menu-track-lib.
        case "album-versions": navigate("albums", {}); libShot.what = "versions"; libShot.start(); break;
        case "album-credits": navigate("albums", {}); libShot.what = "credits"; libShot.start(); break;
        case "album-creditfilter": navigate("albums", {}); libShot.what = "creditfilter"; libShot.start(); break;
        case "album-hidden": navigate("albums", {}); libShot.what = "hidden"; libShot.start(); break;
        case "edit-album": case "edit-track": case "edit-genre": case "edit-revert": case "edit-file": case "edit-file-fire": navigate("albums", {}); libShot.what = name; libShot.start(); break;
        // Round 5b: the selection bar on My Tracks, My Albums and an album's track list, with two items ticked (sel-<what>-one: one item, Edit and Delete enabled).
        case "history-select": case "history-delete": case "history-move": navigate("history", {}); libShot.what = name; libShot.start(); break;
        // Round 2c hooks (shot2c): alerts, alerts-open (details open), share, export, queue-tags, stats-more-<artists|albums|genres>,
        // displays-menu / displays-rename (volume popup dialog), settings-displays, browser filters (tracks-filter, genres-filter, history-filter, ...).
        case "alerts": case "alerts-open": case "share": case "export": case "queue-tags": case "stats-more-artists": case "stats-more-albums": case "stats-more-genres":
        case "displays-menu": case "displays-rename": case "tracks-filter": case "tracks-columns": case "artists-filter": case "composers-filter": case "compositions-filter": case "history-filter":
        case "listenlater-menu": case "queue-menu-all": case "menu-mix": case "menu-queueall-scope": case "wizard-folders": case "wizard-audio": case "wizard-services": case "signin-qobuz": case "signin-tidal": case "signin-listenbrainz": case "signin-dropbox": case "add-music":
            shot2c.what = name;
            if (name.startsWith("stats-more")) navigate("home", {});
            else if (name === "tracks-filter" || name === "tracks-columns") navigate("tracks", {});
            else if (name === "artists-filter") navigate("artists", {});
            else if (name === "composers-filter") navigate("composers", {});
            else if (name === "compositions-filter") navigate("compositions", {});
            else if (name === "history-filter") navigate("history", {});
            else if (name === "listenlater-menu") navigate("listenlater", {});
            else if (name === "menu-mix") navigate("home", {});
            else if (name === "queue-menu-all" || name === "menu-queueall-scope" || name === "queue-tags") { sideTab = "queue"; queueOpen = true; }
            else if (name === "displays-menu" || name === "displays-rename") navigate("albums", {});
            shot2c.start();
            break;
        case "people-more": navigate("homemore", { title: "Top conductors of Kessoku Band", rows: [0, 1, 2, 3, 4, 5, 6].map(i => Object.assign({ kind: "artist" }, Roon.artists.get(i))) }); break;
        case "settings-about": navigate("settings", { tab: "about" }); break;
        case "settings-displays": navigate("settings", { tab: "displays" }); break;
        case "settings-library": navigate("settings", { tab: "library" }); break;
        case "menu-album-lib": case "menu-track-lib": navigate("albums", {}); libShot.what = name; libShot.start(); break;
        default:
            if (name.startsWith("np-")) {
                npPage = name.slice(3);
                navigate("nowplaying", {});
            } else if (name.startsWith("m5-")) {
                menu5Hook(name.slice(3));
            } else if (name.startsWith("pl-")) {
                // Playlist hooks: "pl-<what>" opens a menu or dialog on My Playlists, the rail or the
                // first playlist's page. Edits (pl-mock-*) only run on --mock: never sent to a Core.
                playlistHook(name.slice(3));
            } else {
                navigate(name, {});
            }
            break;
        }
    }
    // Round 5 screenshot hooks (m5-<what>): a page, then one item menu / dialog of Roon's menu flow. mockVariant picks the mock loomd's facts
    // (scratchpad mock2/hooks/0r5-menus.py); a live loomd ignores it.
    property var menu5Spec: null
    // The smart playlist whose focus the browser is editing (PlaylistHead "Edit Focus" -> smartPlaylistEdit): {oid, name, page}.
    property var editingSmart: null
    function menu5Hook(what) {
        const S = {
            "album-local": { page: "albums", kind: "album", oid: "14671", hint: { mockVariant: "album-local", context: "grid", title: "Kessoku Band", subtitle: "Kessoku Band", albumKey: "44335" } },
            "album-tidal-lib": { page: "albums", kind: "album", oid: "14672", hint: { mockVariant: "album-tidal-lib", context: "grid", title: "Sunshine Rainbow", subtitle: "Kessoku Band", albumKey: "44336", inLibrary: true, service: "tidal" } },
            "album-tidal-only": { page: "search", kind: "album", oid: "14673", hint: { mockVariant: "album-tidal-only", context: "search", title: "Sunshine Rainbow (Deluxe)", subtitle: "Kessoku Band", albumKey: "44337" } },
            "album-header": { page: "album", open: "44335", kind: "album", oid: "", hint: { mockVariant: "album-local", context: "albumPage", play: false, artists: [{ oid: "7101", name: "Kessoku Band", key: "10186590" }], title: "Kessoku Band", subtitle: "Kessoku Band", albumKey: "44335" } },
            "track-album": { page: "album", open: "44335", kind: "track", oid: "9001", hint: { mockVariant: "track-library", context: "albumTrack", title: "Guitar, Loneliness and Blue Planet", subtitle: "Kessoku Band",
                             credited: [{ oid: "7101", name: "Kessoku Band", key: "10186590" }, { oid: "7102", name: "Hitori Gotoh", key: "10186591" }] } },
            "track-album-nokey": { page: "album", open: "44335", kind: "track", oid: "9001", hint: { mockVariant: "track-library", mockNoKey: true, context: "albumTrack", title: "Guitar, Loneliness and Blue Planet", subtitle: "Kessoku Band",
                             credited: [{ oid: "7101", name: "Kessoku Band", key: "10186590" }, { oid: "7102", name: "Hitori Gotoh", key: "10186591" }] } },
            "track-mytracks": { page: "tracks", kind: "track", oid: "9001", hint: { mockVariant: "track-library", context: "tracks", title: "Guitar, Loneliness and Blue Planet", subtitle: "Kessoku Band" } },
            "track-stream": { page: "search", kind: "track", oid: "9002", hint: { mockVariant: "track-stream", context: "search", title: "Seisyun Complex", subtitle: "Kessoku Band", service: "tidal" } },
            "track-stream-nokey": { page: "search", kind: "track", oid: "9002", hint: { mockVariant: "track-stream", mockNoKey: true, context: "search", title: "Seisyun Complex", subtitle: "Kessoku Band", service: "tidal" } },
            "track-now": { page: "albums", kind: "track", oid: "9001", hint: { mockVariant: "track-library", context: "nowPlaying", title: "Guitar, Loneliness and Blue Planet", subtitle: "Kessoku Band" } },
            "artist": { page: "artists", kind: "artist", oid: "7101", hint: { mockVariant: "artist", context: "artistPage", play: false, title: "Kessoku Band", round: true } },
            "artist-grid": { page: "artists", kind: "artist", oid: "7101", hint: { mockVariant: "artist", context: "grid", title: "Kessoku Band", round: true } },
            "composer": { page: "composers", kind: "composer", oid: "7201", hint: { mockVariant: "composer", context: "grid", title: "Ludwig van Beethoven", round: true } },
            "work": { page: "compositions", kind: "work", oid: "8001", hint: { mockVariant: "work", context: "grid", title: "Symphony No. 5 in C minor, Op. 67", subtitle: "Beethoven" } },
            "performance": { page: "albums", kind: "performance", oid: "9101", hint: { mockVariant: "performance", context: "workRecording", recIndex: 0, title: "Symphony No. 5 in C minor, Op. 67", subtitle: "Berliner Philharmoniker", albumKey: "44338" } },
            "playlist-own": { page: "playlists", kind: "playlist", oid: "5001", hint: { mockVariant: "playlist-own", context: "grid", title: "vocaloid", subtitle: "12 tracks" } },
            "playlist-stream": { page: "playlists", kind: "playlist", oid: "5002", hint: { mockVariant: "playlist-stream", context: "grid", title: "Today's hits", subtitle: "TIDAL" } },
            "tag": { page: "tags", kind: "tag", oid: "6001", hint: { mockVariant: "tag", context: "grid", title: "Shoegaze", play: false } },
            "genre": { page: "genres", kind: "genre", oid: "100", hint: { mockVariant: "genre", context: "grid", title: "Electronic", play: false } },
            "station": { page: "liveradio", kind: "station", oid: "3001", hint: { mockVariant: "station", context: "stationPage", title: "SomaFM Groove Salad", subtitle: "Chillout", key: "ab12" } },
            "station-lib": { page: "myliveradio", kind: "station", oid: "3002", hint: { mockVariant: "station-lib", context: "stationPage", title: "KEXP 90.3 FM", subtitle: "Seattle", key: "cd34" } },
            "mix": { page: "home", kind: "mix", oid: "4001", hint: { mockVariant: "mix", context: "home", title: "Daily Mix 1", subtitle: "Kessoku Band, Asian Kung-Fu Generation" } },
            "track-remove-tag": { page: "tags", kind: "track", oid: "9001", hint: { mockVariant: "track-library", context: "tagItem", tagOid: "6001", title: "Guitar, Loneliness and Blue Planet", subtitle: "Kessoku Band" } },
            "track-playlist": { page: "playlists", kind: "track", oid: "9001", hint: { mockVariant: "track-library", context: "playlistItem", playlistItem: "77", title: "Guitar, Loneliness and Blue Planet", subtitle: "Kessoku Band" } },
            "queue-row": { page: "albums", queue: true, kind: "queue" },
            "queue-click": { page: "albums", queue: true, click: true },
            "queue-all": { page: "albums", queue: true, kind: "queueAll", variant: "queue-all-mixed" },
            "queue-parts": { page: "albums", queue: true, parts: true },
            "queue-parts-menu": { page: "albums", queue: true, parts: true, partMenu: true },
            "queue-picker": { page: "albums", queue: true, picker: "playlist" },
            "queue-picker-tag": { page: "albums", queue: true, picker: "tag" },
            "picker-dups": { page: "albums", picker: "dups" },
            "export-item": { page: "albums", dialog: "export" },
            "images": { page: "albums", dialog: "images" },
            "confirm-cover": { page: "albums", dialog: "cover" },
            "confirm-station": { page: "albums", dialog: "station" },
            "confirm-tag": { page: "albums", dialog: "tag" },
            "waiting": { page: "albums", dialog: "waiting" },
            "calls": { page: "albums", queue: true, calls: true }
        };
        // fire-<what>: the same menu, then every tile and entry is triggered once (the mock log shows each call).
        const fire = what.startsWith("fire-");
        const spec = Object.assign({}, S[fire ? what.substring(5) : what]);
        if (!spec.page) return;
        spec.fire = fire;
        menu5Shot.spec = spec;
        if (spec.queue) { sideTab = "queue"; queueOpen = true; }
        if (spec.open) { openAlbum(spec.open); } else navigate(spec.page, {});
        menu5Shot.start();
    }
    Timer {
        id: menu5Shot
        property var spec: null
        interval: 3200
        onTriggered: {
            const sp = spec;
            if (!sp) return;
            if (sp.dialog) {
                if (sp.dialog === "export") exportDlg.openForItem("album", "14671", "Kessoku Band");
                else if (sp.dialog === "images") albumImagesDlg.openFor("14671", "Kessoku Band");
                else if (sp.dialog === "cover") {
                    albumImagesDlg.openFor("14671", "Kessoku Band");
                    coverShot.start();
                } else if (sp.dialog === "station") nameDialog.confirmCall("Delete station", "Are you sure you want to remove 1 station from your library?", "Delete", () => {});
                else if (sp.dialog === "tag") nameDialog.confirmCall("Delete tag", "Are you sure you want to delete the tag \"Shoegaze\"?", "Delete", () => {});
                else if (sp.dialog === "waiting") { pane.wasConnected = true; pane.showCoreFallback = true; }
                return;
            }
            if (sp.calls) { callsShot.step = 0; callsShot.start(); return; }
            if (sp.picker === "dups") { playlistPicker.overlayHost = Overlay.overlay; playlistPicker.openFor("album", "14671", {}, true); playlistPicker.pick("5002"); return; }
            if (sp.picker) { queuePickerDlg.begin(sp.picker); return; }
            if (sp.parts) {
                // The first queue row that offers parts (the mock marks one), opened as "View parts..." does.
                for (let i = 0; i < Roon.queue.count; i++)
                    if (Roon.queue.get(i).viewParts) { queuePartsDlg.openFor(Roon.queue.get(i).id); break; }
                if (sp.partMenu) partMenuShot.start();
                return;
            }
            if (sp.click) { queuePane.shotRowMenu(); return; }
            if (sp.queue) {
                if (sp.kind === "queueAll") { win.openItemMenu("queueAll", "", shotAnchor, { mockVariant: sp.variant || "" }); if (sp.fire) fireShot.start(); return; }
                let pick = -1;
                for (let i = 0; i < Roon.queue.count && pick < 0; i++) {
                    const q = Roon.queue.get(i);
                    if (!q.played && !q.current) pick = i;
                }
                if (pick >= 0) { const q = Roon.queue.get(pick); win.openItemMenu("queue", q.id, shotAnchor, { mockVariant: "queue", title: q.title, subtitle: q.artist, image: q.image, trackOid: q.trackOid }); }
                return;
            }
            const h = Object.assign({}, sp.hint);
            if (Roon.albums.count > 0 && !h.image && ["artist", "composer", "genre", "tag"].indexOf(sp.kind) < 0) h.image = Roon.albums.get(0).image;
            win.openItemMenu(sp.kind, sp.oid, shotAnchor, h);
            if (sp.fire) fireShot.start();
        }
    }
    Timer {
        id: fireShot
        interval: 1500
        onTriggered: {
            const rows = trackMenu.rows(), quick = trackMenu.quick.slice();
            for (const q of quick) if (q.enabled) trackMenu.tileTrigger(q);
            for (const r of rows) if (r.kind === "entry" && r.enabled !== false) trackMenu.trigger(r);
        }
    }
    // m5-calls: every control that ends in a dialog or a picker is driven to its call (heart, tiles, pickers, confirms, queue menus).
    Timer {
        id: callsShot
        property int step: 0
        interval: 300
        repeat: true
        onTriggered: {
            const A = { mockVariant: "album-local", context: "grid", title: "Kessoku Band", subtitle: "Kessoku Band", albumKey: "44335" };
            switch (step++) {
            case 0: win.openItemMenu("album", "14671", shotAnchor, A); break;
            case 1: trackMenu.heartTrigger(); break;
            case 2: win.openItemMenu("album", "14671", shotAnchor, Object.assign({ listenLater: true }, A)); break;
            case 3: trackMenu.tileTrigger(trackMenu.quick[2]); break;
            case 4: win.openItemMenu("playlist", "5001", shotAnchor, { mockVariant: "playlist-own", context: "grid", title: "vocaloid" }); break;
            case 5: trackMenu.tileTrigger(trackMenu.quick[1]); break;
            case 6: playlistPicker.pick("5002"); break;
            case 7: nameDialog.ask("playlist", "5001", "copy", "Copy playlist", "vocaloid (copy)"); break;
            case 8: nameDialog.accept(); break;
            case 9: nameDialog.confirmDelete("playlist", "5001", "vocaloid"); break;
            case 10: nameDialog.accept(); break;
            case 11: trackMenu.renameTag("6001", "Shoegaze"); break;
            case 12: nameDialog.accept(); break;
            case 13: trackMenu.deleteTag("6001", "Shoegaze"); break;
            case 14: nameDialog.accept(); break;
            case 15: trackMenu.removeStation("3002", "KEXP 90.3 FM"); break;
            case 16: nameDialog.accept(); break;
            case 17: queuePane.shotRowAction("playNow"); queuePane.shotRowAction("playFromHere"); queuePane.shotRowAction("remove"); break;
            case 18: queuePickerDlg.chosen("export", "upcoming"); break;
            case 19: queuePickerDlg.chosen("playlist", "all"); break;
            case 20: playlistPicker.pick("5002"); break;
            case 21: queuePickerDlg.chosen("tag", "previous"); break;
            case 22: albumImagesDlg.openFor("14671", "Kessoku Band"); break;
            case 23: albumImagesDlg.picked = 1; break;
            case 24: albumImagesDlg.shotYes(); albumImagesDlg.close(); break;
            case 25: win.openItemMenu("station", "3002", shotAnchor, { mockVariant: "station-lib", context: "stationPage", title: "KEXP 90.3 FM", key: "cd34" }); break;
            case 26: trackMenu.tileTrigger(trackMenu.quick[0]); break;
            case 27: queuePane.shotRowAction("viewParts"); break;
            case 28: queuePartsDlg.shotAction(0, "playNow"); queuePartsDlg.shotAction(1, "playFromHere"); break;
            case 29: queuePartsDlg.close(); break;
            default: stop();
            }
        }
    }
    // Editor hooks act once the editor has its fields and has finished opening (not after a fixed wait, which a loaded
    // machine outran): edit-file shows the Options tab's "Your file" section, edit-file-fire presses its buttons,
    // edit-revert opens "Revert edits".
    property string editHookWhat: ""
    function editHook(what) { editHookWhat = what; editHookRun(); }
    function editHookRun() {
        if (editHookWhat === "" || !editorDlg.ready || !editorDlg.opened) return;
        const what = editHookWhat;
        editHookWhat = "";
        if (what === "edit-file") { editorDlg.tab = "Options"; Qt.callLater(editorDlg.scrollToEnd); }
        else if (what === "edit-file-fire") editorDlg.shotFile();
        else if (what === "edit-revert") editorDlg.confirmRevert = true;
    }
    Connections {
        target: editorDlg
        enabled: win.editHookWhat !== ""
        function onReadyChanged() { win.editHookRun(); }
        function onOpened() { win.editHookRun(); }
    }
    Timer { id: partMenuShot; interval: 1200; onTriggered: queuePartsDlg.shotMenu(1) }
    Timer { id: coverShot; interval: 1500; onTriggered: { albumImagesDlg.picked = 1; albumImagesDlg.shotConfirm(); } }
    function playlistHook(what) {
        const first = () => Roon.playlists.get(0).oid;
        const page = () => pageLoader.item;
        let step = null;
        if (what === "pagemenu") {
            playlistShot.start();
            step = () => page().openPlaylistMenu();
            hookShot.interval = 4000;
        } else {
            navigate("playlists", {});
            hookShot.interval = 1200;
            if (what === "sort") step = () => page().openSortMenu();
            else if (what === "new") step = () => page().openNewMenu();
            else if (what === "create") step = () => playlistActions.newPlaylist();
            else if (what === "rowmenu") step = () => page().openRowMenu(0);
            else if (what === "edit") step = () => playlistActions.edit(first());
            else if (what === "delete") step = () => playlistActions.confirmDelete(first());
            else if (what === "railadd") step = () => rail.openPlaylistMenu("add");
            else if (what === "railsort") step = () => rail.openPlaylistMenu("sort");
            else if (what.startsWith("sort-")) step = () => Roon.sortPlaylists("page", what.slice(5));
            else if (what.startsWith("railsort-")) step = () => Roon.sortPlaylists("rail", what.slice(9));
            else if (what.startsWith("filter-")) step = () => page().filterBy(what.slice(7));
            else if (Roon.mock && what === "mock-create") step = () => Roon.createPlaylist("Night bus");
            else if (Roon.mock && what === "mock-dup") step = () => Roon.createPlaylist("vocaloid");
            else if (Roon.mock && what === "mock-rename") step = () => Roon.renamePlaylist(first(), "Late night drive");
            else if (Roon.mock && what === "mock-delete") step = () => Roon.deletePlaylist(first());
        }
        if (step) {
            hookShot.step = step;
            hookShot.start();
        }
    }
    function findFlickable(it) {
        if (!it) return null;
        if (it.contentY !== undefined && it.contentHeight !== undefined) return it;
        for (let i = 0; i < it.children.length; i++) { const f = findFlickable(it.children[i]); if (f) return f; }
        return null;
    }
    ShotHooksB { id: shotB; win: win; player: player }
    // --scroll: the page's own Flickable (the page itself, or the list inside it).
    function scrollPage(y) {
        const f = findFlickable(pageLoader.item);
        if (f) f.contentY = Math.max(0, Math.min(y, f.contentHeight - f.height));
    }
    Timer {
        id: hookShot
        property var step: null
        onTriggered: if (step) step()
    }
    function hookArg(flag) {
        const a = Qt.application.arguments, at = a.indexOf(flag);
        return at >= 0 && at + 1 < a.length ? a[at + 1] : "";
    }
    Timer {
        id: searchShot
        interval: 1500
        onTriggered: {
            const page = pageLoader.item;
            if (!page || page.libraryOnly === undefined)
                return;
            if (Qt.application.arguments.indexOf("--library-only") >= 0)
                page.libraryOnly = true;
            searchOpenHook.enabled = win.hookArg("--open") !== "";
            searchOpenHook.tryOpen();
        }
    }
    // --open <section>:<n>: once the results are in, open the nth result of a section (top = the
    // top result) without recording it.
    Connections {
        id: searchOpenHook
        target: Roon
        enabled: false
        // Later in the event loop: the page's own bindings see the new results first.
        function onSearchViewChanged() { Qt.callLater(searchOpenHook.tryOpen); }
        function tryOpen() {
            const page = pageLoader.item, spec = win.hookArg("--open").split(":");
            if (!searchOpenHook.enabled || !page || !page.hookOpen || Roon.searchView.state !== "done")
                return;
            if (page.hookOpen(spec[0], parseInt(spec[1] || "0")))
                searchOpenHook.enabled = false;
        }
    }
    Timer {
        id: scrollShot
        property real fraction: 1
        // Just before the shot, when the shelves have filled in (showPage runs at --delay / 2 live).
        interval: { const a = Qt.application.arguments, i = a.indexOf("--delay"); return Math.max(1000, (i >= 0 ? Number(a[i + 1]) : 2500) / 2 - 1500); }
        onTriggered: {
            const f = pageLoader.item;
            if (f && f.scrollTo) f.scrollTo(fraction);
            else if (f && f.contentHeight !== undefined) f.contentY = Math.max(0, (f.contentHeight - f.height) * fraction + (f.originY || 0));
        }
    }
    Connections {
        id: tidalPlaylistShot
        target: null
        function onCountChanged() {
            if (target && target.count) {
                const oid = target.get(0).oid;
                target = null;
                win.openPlaylist(oid);
            }
        }
    }
    Timer {
        id: pendingShot
        property string action
        property int ready: 0
        interval: 500
        repeat: true
        onTriggered: {
            const item = pageLoader.item;
            if (!item || (action !== "sortmenu" && Roon.focusColumns.length === 0)) return;
            if (++ready < 4) return;   // let applied values and the re-query land first
            stop();
            if (action === "sortmenu") { const b = win.findSortButton(item); if (b) b.openMenu(); }
            else if (action === "smart") item.shotSmart();
            else if (action === "mini") item.shotMini();
            else if (action.startsWith("header-")) item.shotHeader(action.slice(7));
            else if (action.startsWith("more-")) item.shotMore(action.slice(5));
            else if (action.startsWith("scroll-")) item.shotScroll(action.slice(7));
        }
    }
    function findSortButton(item) {
        if (!item) return null;
        if (item.page !== undefined && item.openMenu !== undefined) return item;
        const kids = item.children || [];
        for (let i = 0; i < kids.length; i++) { const r = findSortButton(kids[i]); if (r) return r; }
        if (item.headerItem) return findSortButton(item.headerItem);
        if (item.contentItem && item.contentItem !== item) return findSortButton(item.contentItem);
        return null;
    }
    Timer {
        id: focusShot
        interval: 1200
        onTriggered: {
            if (pageLoader.item && pageLoader.item.shotFocus) pageLoader.item.shotFocus();
            if (Qt.application.arguments.indexOf("--shot-focus") >= 0) focusApplyShot.start();
        }
    }
    Timer {
        id: improveShot
        interval: 400
        onTriggered: if (pageLoader.item && pageLoader.item.openImprove) pageLoader.item.openImprove()
    }
    // --shot-focus "mostplayed=25~genres=Pop/Rock": apply Focus values once the panel has its columns.
    Timer {
        id: focusApplyShot
        interval: 300
        repeat: true
        onTriggered: {
            if (!pageLoader.item || !pageLoader.item.shotApply || Roon.focusColumns.length === 0) return;
            stop();
            const args = Qt.application.arguments, at = args.indexOf("--shot-focus");
            for (const pick of (at >= 0 ? args[at + 1] : "").split("~").filter(x => x.indexOf("=") > 0))
                pageLoader.item.shotApply(pick.split("=")[0], pick.slice(pick.indexOf("=") + 1));
        }
    }
    Timer {
        id: settingsDlgShot
        property string which
        interval: 400
        onTriggered: if (pageLoader.item && pageLoader.item.openDialog) pageLoader.item.openDialog(which)
    }
    Timer {
        id: tmShot
        property int artists: 2
        interval: 300
        onTriggered: {
            const names = ["HoneyWorks", "ちゅーたん (CV: 早見沙織)", "Aiobahn +81", "Nanahira", "Pmaru-sama.", "Alicemetix", "Kijibato", "をとは", "filmiiz"];
            const hint = { title: "Chu! 可愛くてごめん", subtitle: "HoneyWorks feat. ちゅーたん(CV:Saori Hayami)", image: Roon.albums.get(2).image,
                           favorite: false, albumKey: "1", albumTitle: "可愛くてごめん",
                           artists: names.slice(0, artists).map((n, i) => ({ key: String(i), name: n })) };
            trackMenu.openFor("track", "x", rail, hint);
        }
    }
    Timer {
        id: shCr
        interval: 300
        onTriggered: Roon.setTrackSheet({ kind: "credits", title: "Chu! 可愛くてごめん and a long title that wraps over lines",
                                          credits: [{ key: "a", name: "HoneyWorks", role: "Composer, Lyricist" }, { key: "b", name: "ちゅーたん (CV: 早見沙織)", role: "Vocals" },
                                                    { key: "c", name: "Someone with a particularly long name indeed, longer than the sheet", role: "" },
                                                    { key: "d", name: "Y", role: "Mixing Engineer, Mastering Engineer, Producer, Arranger" }] })
    }
    Timer {
        id: playlistShot
        interval: 1500
        onTriggered: if (Roon.playlists.get(0).oid) win.openPlaylist(Roon.playlists.get(0).oid)
    }
    Timer {
        id: artistShot
        interval: 1500
        // DUXROON_SHOT_ARTIST picks the artist for a screenshot (default: the first one).
        onTriggered: {
            const k = Qt.application.arguments.indexOf("--artist") >= 0 ? Qt.application.arguments[Qt.application.arguments.indexOf("--artist") + 1] : Roon.artists.get(0).key;
            if (k) win.openArtist(k);
        }
    }
    Timer {
        id: pageShot
        property string act
        interval: 7000
        onTriggered: {
            if (act === "albums") Roon.setWorkView({ view: "albums", ordering: "Popularity" });
            else if (act === "partial") Roon.setWorkView({ view: "recordings", ordering: "Popularity", complete: false });
            else if (act === "trackmenu") {
                const t = (Roon.album.tracks || [])[0] || {};
                const oid = t.oid || (t.rows && t.rows.length ? t.rows[0].oid : "");
                win.openTrackMenu(oid, topBar);
            }
            else if (pageLoader.item && pageLoader.item.openSortMenu) pageLoader.item.openSortMenu();
        }
    }
    Timer { id: worksTabShot; interval: 6000; onTriggered: if (pageLoader.item && pageLoader.item.tab !== undefined) pageLoader.item.tab = "compositions" }
    Timer {
        id: workShot
        interval: 1500
        onTriggered: {
            const args = Qt.application.arguments, at = args.indexOf("--work");
            const k = at >= 0 ? args[at + 1] : Roon.library("works").get(0).key;
            if (k) win.openWork(k);
        }
    }
    Timer {
        id: tagShot
        interval: 1500
        onTriggered: {
            const args = Qt.application.arguments, at = args.indexOf("--tag");
            const k = at >= 0 ? args[at + 1] : Roon.list("tags").get(0).key;
            if (k) win.openTag(k);
        }
    }
    Timer {
        id: tagLinkShot
        interval: 3500
        onTriggered: {
            const tr = (Roon.album.tracks || []).find(t => (t.tags || []).length > 0);
            if (tr) win.openTag(tr.tags[0].key);
        }
    }
    Timer {
        id: tagInTagShot
        interval: 2500
        onTriggered: {
            const items = Roon.list("tagItems");
            for (let i = 0; i < items.count; i++)
                if (items.get(i).kind === "tag") { win.openTag(items.get(i).key); return; }
        }
    }
    Timer {
        id: tagInteractShot
        interval: 1500
        onTriggered: {
            Roon.setTagsView({ sort: "modified", shared: false });
            Roon.createTag("Workout");
            Roon.createTag("late night");
        }
    }
    Timer { id: tagFilterShot; interval: 1500; onTriggered: { pageLoader.item.filtering = true; Roon.setTagsView({ filter: "zzz" }); } }
    Timer { id: tagPageFilterShot; interval: 3500; onTriggered: { pageLoader.item.filtering = true; pageLoader.item.filter = "aya"; } }
    Timer {
        id: tagMenuShot
        property string menu
        interval: 1500
        onTriggered: if (pageLoader.item) menu === "scope" ? pageLoader.item.openScopeMenu() : pageLoader.item.openSortMenu()
    }
    // Opens the ⋯ menu a screenshot asks for, once its page has data. The anchor stands in for the ⋯ button.
    // A TIDAL playlist from Home (its rows are streaming tracks), then the first row's ⋯.
    // PAGES lane hooks that act on the open page after its data has had time to arrive.
    Timer {
        id: pagesShot
        property string what
        interval: 1500
        onTriggered: {
            const page = pageLoader.item;
            if (!page) return;
            if (what === "qobuz-genre") page.genre = "g1";
            else if (what === "home-more") win.navigate("homemore", { title: "Recent activity: Played", rows: Roon.home.recentPlayed || [] });
            else if (what === "genres-filter") page.setFilterText("pop");
            else if (what === "liveradio-local") page.pick("@local");
            else if (what === "liveradio-recent") page.pick("@recent");
            else if (what === "station-edit") { const r = Roon.list("myliveradio").get(0); if (r.key) page.openStationEdit(r.key); }
        }
    }
    Timer {
        id: tidalShot
        interval: 2500
        onTriggered: {
            const shelf = Roon.shelf("tidal", "GetRecommendedPlaylists");
            if (shelf && shelf.count > 0 && shelf.get(0).oid) {
                win.openPlaylist(shelf.get(0).oid);
                menuShot.what = "menuplaylisttrack";
                menuShot.interval = 12000;
                menuShot.start();
            } else {
                restart();
            }
        }
    }
    // The selection bar's actions, each once (the mock log shows the calls).
    function findObj(item, name) {
        if (!item) return null;
        if (item.objectName === name) return item;
        const kids = item.children || [];
        for (let i = 0; i < kids.length; i++) { const r = findObj(kids[i], name); if (r) return r; }
        return null;
    }
    // Round 6 selection-bar hooks: r6-<surface>[-<variant>]. Surfaces: albums tracks album artists composers works history playlists
    // playlist tags. Variants: (none) two rows picked, one, all (Select all), allexcept (Select all, first row deselected), menu (the
    // bar's ⋯), selmenu (the ▾), playmenu, fire (every button once), fireall (the same with Select all + except), confirm (Remove /
    // Delete confirm), merge, edit (History editor), multi / multi-prefs / multi-options / multi-many / multi-albums (the multi editor).
    Timer {
        id: r6Shot
        property string surface
        property string variant
        property int step: 0
        interval: 700
        repeat: true
        function start2(s, v) {
            if (s === "multi") { v = v ? "multi-" + v : "multi"; s = "tracks"; }
            surface = s; variant = v; step = 0;
            const pages = { albums: "albums", tracks: "tracks", artists: "artists", composers: "composers", works: "compositions", history: "history", playlists: "playlists", tags: "tags", playlist: "playlists", album: "albums" };
            navigate(pages[s] || s, {});
            start();
        }
        function count() {
            switch (surface) {
            case "albums": return Roon.albums.count;
            case "tracks": return Roon.library("tracks").count;
            case "artists": return Roon.artists.count;
            case "composers": return Roon.library("composers").count;
            case "works": return Roon.library("works").count;
            case "history": return Roon.library("history").count;
            case "playlists": return Roon.playlists.count;
            case "tags": return Roon.list("tags").count;
            case "playlist": return Roon.list("playlist").count;
            case "album": return (Roon.album.tracks || []).length;
            }
            return 0;
        }
        // The first row's key as the page's selection names it (for "all except one").
        function firstKey() {
            switch (surface) {
            case "albums": return String(Roon.albums.get(0).oid);
            case "tracks": return String(Roon.library("tracks").get(0).oid);
            case "artists": return String(Roon.artists.get(0).oid);
            case "composers": return String(Roon.library("composers").get(0).oid);
            case "works": return String(Roon.library("works").get(0).oid);
            case "history": return String(Roon.library("history").get(0).playOid);
            }
            return "";
        }
        property var bar: null
        onTriggered: {
            step++;
            if (variant.startsWith("multi")) {
                stop();
                const alb = variant === "multi-albums";
                const n = variant === "multi-many" ? 1000 : 3;
                multiEditDlg.openFor(alb ? "album" : "track", Array.from({ length: n }, (_, i) => String(14671 + i)));
                if (variant === "multi-prefs") tabStep.tab = "preferences";
                else if (variant === "multi-options") tabStep.tab = "options";
                else tabStep.tab = "";
                tabStep.start();
                return;
            }
            if (step === 1) {
                if (surface === "playlist" && Roon.playlists.count > 0) win.openPlaylist(Roon.playlists.get(0).oid);
                else if (surface === "album") win.openAlbum(win.hookArg("--album") || "44335");
                return;
            }
            const pg = pageLoader.item;
            if (step < 4 || !pg || !pg.shotPick || count() < 2) return;
            if (surface === "playlists" && step < 5) return;
            stop();
            const v = variant;
            pg.shotPick(v === "one" ? 1 : v === "all" || v === "allexcept" || v === "fireall" ? 0 : 2);
            if (v === "all" || v === "allexcept" || v === "fireall") { pg.sel.selectAll(); if (v !== "all" && firstKey() !== "") pg.sel.toggle(firstKey(), {}); }
            if (["", "one", "all", "allexcept"].indexOf(v) >= 0) return;
            r6Act.variant = v;
            r6Act.start();
        }
    }
    Timer {
        id: tabStep
        property string tab
        interval: 1200
        onTriggered: { if (tab !== "") multiEditDlg.tab = tab; }
    }
    Timer {
        id: r6Act
        property string variant
        interval: 900
        onTriggered: {
            const bar = win.findObj(win.contentItem, "selectionBar");
            if (!bar) { console.log("loom: no selection bar found"); return; }
            if (variant === "menu") bar.more();
            else if (variant === "selmenu") bar.shotSelectMenu();
            else if (variant === "playmenu") bar.shotPlayMenu();
            else if (variant === "confirm") bar.shotConfirm(bar.bar.remove ? "remove" : "delete");
            else if (variant === "merge") bar.merge();
            else if (variant === "edit") bar.editRequested();
            else if (variant === "fire" || variant === "fireall") { bar.shotFire(); if (pageLoader.item && pageLoader.item.shotFire) pageLoader.item.shotFire(); fireMenu.start(); }
            else if (variant === "firemenu") { bar.more(); fireMenu.start(); }
        }
    }
    // Every entry of the selection's ⋯ menu once (the mock log shows each call), then the pickers with their list calls.
    Timer {
        id: fireMenu
        interval: 1200
        onTriggered: {
            if (!trackMenu.list) { console.log("loom: no list menu"); return; }
            const m = Roon.trackMenu.menu || {};
            if (m.header && m.header.heart) trackMenu.heartTrigger();
            for (const q of (m.quick || [])) if (q.call && q.enabled) trackMenu.tileTrigger(q);
            for (const en of (m.entries || [])) if (!["addTag", "removeFromTag", "export", "edit", "deleteTag", "deletePlaylist"].includes(en.id)) trackMenu.trigger({ entry: en });
            trackMenu.trigger({ entry: { id: "export", call: (m.entries.find(e => e.id === "export") || {}).call } });
            const kind = trackMenu.kind, oids = trackMenu.listOids;
            playlistPicker.openForMany(kind, oids); playlistPicker.pick("5002");
            playlistPicker.openForMany(kind, oids); playlistPicker.oids = oids; Roon.muse("itemAction", { kind: kind, oids: oids, action: "newPlaylist", args: { name: "Fire" } });
            menuTags.kind = kind; menuTags.oids = oids; menuTags.open(); menuTags.close();
            Roon.muse("tagTarget", { tag: "5001", on: true });
            for (const en of (m.entries || [])) if (en.id === "deleteTag" || en.id === "deletePlaylist") { trackMenu.trigger({ entry: en }); selConfirm.confirmed(); selConfirm.close(); }
            multiEditDlg.openFor(kind, oids);
        }
    }
    // LIB lane screenshot hooks: open the album from the mock first, then do what `what` names.
    Timer {
        id: libShot
        property string what
        property int step: 0
        interval: 600
        repeat: true
        onTriggered: {
            step++;
            if (what.startsWith("history-")) {
                const hp = pageLoader.item;
                if (step < 4 || !hp || !hp.shotPick || hp.rows.count < 3) return;
                stop();
                hp.shotPick(2);
                if (what === "history-delete") hp.openDeleteConfirm();
                else if (what === "history-move") hp.openMoveMenu();
                return;
            }
            if (step === 1) { win.openAlbum(win.hookArg("--album") || "44335"); return; }
            if (step < 4 || !Roon.album.tracks) return;
            stop();
            const page = pageLoader.item, tr = (Roon.album.tracks || [])[0] || {};
            if (what === "versions") { page.tab = "versions"; page.contentY = 400; }
            else if (what === "credits") page.tab = "credits";
            else if (what === "creditfilter") { page.creditFilter = { key: "10186590", name: "Various Artists" }; page.tab = "tracks"; }
            else if (what === "edit-file" || what === "edit-file-fire") { win.openEditor("album", Roon.album.oid); win.editHook(what); }
            else if (what === "edit-genre") { menuGenreEditor.genre = "Pop"; menuGenreEditor.open(); }
            else if (what === "edit-album" || what === "edit-revert") { win.openEditor("album", Roon.album.oid); if (what === "edit-revert") win.editHook(what); }
            else if (what === "edit-track") win.openEditor("track", tr.oid);
            else if (what === "menu-album-lib") win.openItemMenu("album", Roon.album.oid, shotAnchor, { title: Roon.album.title, subtitle: Roon.album.artist, image: Roon.album.image, albumKey: Roon.album.key, hidden: !!Roon.album.hidden });
            else if (what === "menu-track-lib") win.openTrackMenu(tr.oid, shotAnchor, { context: "albumTrack" });
        }
    }
    // Screenshot runs: true while a hook still has to open what it shows; main.cpp holds the shot until it is false.
    property bool hookPending: false
    Timer {
        id: shot2c
        property string what
        interval: 1800
        onRunningChanged: if (running) win.hookPending = true
        onTriggered: {
            Qt.callLater(() => win.hookPending = false);   // after the action below has opened its popup
            const page = pageLoader.item;
            switch (what) {
            case "alerts": alertsDlg.open(); break;
            case "wizard-folders": shellA.openWizard("folders"); break;
            case "wizard-audio": shellA.openWizard("audio"); break;
            case "wizard-services": shellA.openWizard("services"); break;
            case "signin-qobuz": case "signin-tidal": case "signin-listenbrainz": case "signin-dropbox": shellA.signInTo(what.substring(7)); break;
            case "add-music": shellA.openAddMusic(); break;
            case "alerts-open": alertsDlg.open(); alertsDlg.shotExpand(); break;
            case "share": shareDlg.openFor("album", "14671", "Order the songs"); break;
            case "export": exportDlg.openFor("upcoming"); break;
            case "queue-tags": if (typeof trackMenu.queueTags === "function") trackMenu.queueTags("upcoming"); break;   // the menu has no such entry point: the hook only opens the queue
            case "stats-more-artists": case "stats-more-albums": case "stats-more-genres": if (page && page.openStatsMore) page.openStatsMore(what.substring(11)); break;
            case "displays-menu": player.openDisplays(); displaysShot.what = "menu"; displaysShot.start(); break;
            case "displays-rename": player.openDisplays(); displaysShot.what = "rename"; displaysShot.start(); break;
            case "tracks-filter": if (page && page.shotColumnFilter) page.shotColumnFilter("title", "kessoku"); break;
            case "tracks-columns": if (page && page.shotColumns) page.shotColumns(); break;
            case "artists-filter": case "composers-filter": case "history-filter": if (page && page.shotFilter) page.shotFilter("kess"); break;
            case "compositions-filter": if (page && page.shotColumnFilter) page.shotColumnFilter("title", "symph"); break;
            case "listenlater-menu": if (page && page.shotMenu) page.shotMenu(); break;
            case "menu-mix": win.openItemMenu("mix", Roon.home.mixes && Roon.home.mixes.length ? Roon.home.mixes[0].oid : "1", shotAnchor, { title: "Mix", subtitle: "Featuring", image: "" }); break;
            case "queue-menu-all": case "menu-queueall-scope": win.openItemMenu("queueAll", "", shotAnchor, {}); break;
            }
        }
    }
    Timer {
        id: displaysShot
        property string what
        interval: 800
        onTriggered: player.displaysShot(what)
    }
    Timer {
        id: deleteShot
        property string which
        interval: 600
        onTriggered: { Roon.muse("previewDelete", { kind: "album", oid: "1" }); deleteStepShot.start(); }
    }
    Timer {
        id: deleteStepShot
        interval: 500
        onTriggered: {
            const which = deleteShot.which;
            if (!deleteDlg.visible || which === "summary")
                return;
            if (which === "items") deleteDlg.step = "items";
            else if (which === "confirm") { deleteDlg.step = "confirm"; deleteDlg.showError = true; }
            else if (which === "result") { deleteDlg.step = "confirm"; deleteDlg.understood = true; deleteDlg.kindsOk = { local: true, tidal: true, qobuz: true, kkbox: true }; deleteDlg.confirmYes(); }
        }
    }
    Timer {
        id: menuLocalShot
        property bool stream: false
        interval: 700
        onTriggered: win.openItemMenu("album", "14671", shotAnchor, { title: "Example album", subtitle: "Various Artists", image: Roon.albums.get(0).image, albumKey: "44335",
                                                                    local: !stream, inLibrary: true, service: stream ? "tidal" : "" })
    }
    Item { id: shotAnchor; x: win.width * 0.55; y: 160; width: 40; height: 40 }
    Timer {
        id: menuShot
        property string what
        interval: Ui.mockRun || Qt.application.arguments.indexOf("--dry-run") >= 0 ? 1500 : 8000
        onTriggered: {
            const tr = (Roon.album.tracks || [])[0];
            if (what.startsWith("prep:")) {   // live data comes slowly: open the page's data first, the menu next round
                what = what.substring(5);
                if (what === "menuplaylisttrack") win.openPlaylist(Roon.playlists.get(0).oid);
                if (what === "menusearchtrack" || what === "menutidalinfo") Roon.search("Bohemian Rhapsody");
                start();
                return;
            }
            switch (what) {
            case "menutrack": if (tr) win.openTrackMenu(tr.oid, shotAnchor, { context: "albumTrack" }); break;
            case "menutrackbar": if (tr) win.openTrackMenu(tr.oid, topBar); break;
            case "menufileinfo": if (tr) Roon.itemAction("track", tr.oid, "fileInfo", {}); break;
            // The menu opens first and settles; "Add to tag" is picked a round later, so the picker lands where the menu is (as a click would).
            case "menutags": if (tr) { win.openTrackMenu(tr.oid, shotAnchor, { context: "albumTrack" }); what = "menutags-pick"; start(); } break;
            case "menutags-pick": trackMenu.trigger({ entry: { id: "addTag" } }); break;
            case "menupicker": if (tr) playlistPicker.openFor("track", tr.oid, {}, true); break;
            // Call check: "New playlist" named in the picker (the duplicate check, then Create).
            case "menupicker-new": if (tr) { playlistPicker.openFor("track", tr.oid, {}, true); playlistPicker.shotCreate(win.hookArg("--terms") || "Road trip"); } break;
            case "menualbum": win.openItemMenu("album", "", shotAnchor, { title: Roon.album.title, subtitle: Roon.album.artist, image: Roon.album.image, artists: Roon.album.artists || [] }); break;
            case "menuartist": win.openItemMenu("artist", "", shotAnchor, { title: Roon.artist.name, image: Roon.artist.image, round: true }); break;
            case "menuplaylist": { const p = Roon.playlists.get(0); win.openItemMenu("playlist", p.oid, shotAnchor, { title: p.title, subtitle: p.subtitle }); break; }
            case "menurename": { const p = Roon.playlists.get(0); nameDialog.ask("playlist", p.oid, "rename", "Rename playlist", p.title); break; }
            case "menudelete": { const p = Roon.playlists.get(0); nameDialog.confirmDelete("playlist", p.oid, p.title); break; }
            case "menuplaylisttrack": { const r = Roon.list("playlist").get(0); if (r.oid) win.openTrackMenu(r.oid, shotAnchor, { context: "playlistItem", playlistItem: r.key, title: r.title, subtitle: r.subtitle, image: r.image }); break; }
            case "menutracks": { const r = Roon.library("tracks").get(0); if (r.oid) win.openTrackMenu(r.oid, shotAnchor, { context: "tracks", title: r.title, subtitle: r.subtitle, image: r.image }); break; }
            case "menuqueue": case "menuqueueradio": {
                // the first upcoming row (radio: the first Roon Radio row, usually a streaming track)
                let pick = -1;
                for (let i = 0; i < Roon.queue.count && pick < 0; i++) {
                    const q = Roon.queue.get(i);
                    if (!q.played && !q.current && (what === "menuqueue" || q.fromRadio))
                        pick = i;
                }
                if (pick >= 0) { const q = Roon.queue.get(pick); win.openItemMenu("queue", q.id, shotAnchor, { title: q.title, subtitle: q.artist, image: q.image }); }
                break;
            }
            case "menuqueueall": win.openItemMenu("queueAll", "", shotAnchor, {}); break;
            case "menusearchtrack": case "menutidalinfo":   // the first streaming track in the results: Roon's TIDAL variant
                for (const r of (Roon.searchView.tracks || [])) {
                    if (r.oid && (r.service || (r.sources || []).length > 0)) {
                        if (what === "menutidalinfo") Roon.itemAction("track", r.oid, "fileInfo", {});   // a read
                        else win.openTrackMenu(r.oid, shotAnchor, { title: r.title, subtitle: r.artist, image: r.image });
                        break;
                    }
                }
                break;
            // Mock only (a drop sends Queue::MoveItems live): hold row 5 over row 1 / drop it there.
            case "queuedrag": queuePane.shotDrag(5, 1, false); break;
            case "queuedrop": queuePane.shotDrag(5, 1, true); break;
            }
        }
    }
    Timer {
        id: folderShot
        property bool back: false
        interval: 1500
        onTriggered: {
            const root = Roon.list("folderRoots").get(0);
            if (!root.location) {
                folderRootsWait.enabled = true;   // the Core hasn't answered yet: go when it does
                return;
            }
            const args = Qt.application.arguments, at = args.indexOf("--folder");
            win.openFolder(root.location, "");
            if (args.indexOf("--folder-filter") >= 0)
                folderFilter.start();
            if (args.indexOf("--folder-heart") >= 0 && Roon.mock)
                folderHeart.start();
            if (args.indexOf("--folder-sort") >= 0) {
                folderSort.ords = args[args.indexOf("--folder-sort") + 1].split(",").map(Number);
                folderSort.interval = at >= 0 && args[at + 1] ? 5000 : 2500;   // after the drill
                folderSort.start();
            }
            if (at >= 0 && args[at + 1]) {
                folderDrill.path = args[at + 1];
                folderDrill.location = root.location;
                folderDrill.start();
            } else if (args.indexOf("--folder-gear") >= 0) {
                folderGear.start();
            }
        }
    }
    Connections {
        id: folderRootsWait
        target: Roon.list("folderRoots")
        enabled: false
        function onCountChanged() {
            if (Roon.list("folderRoots").count > 0) {
                folderRootsWait.enabled = false;
                folderShot.restart();
            }
        }
    }
    Timer {
        id: folderDrill
        property string location
        property string path
        interval: 2500
        onTriggered: {
            win.openFolder(location, path);
            if (folderShot.back)
                folderBack.start();
            else if (Qt.application.arguments.indexOf("--folder-gear") >= 0)
                folderGear.start();
        }
    }
    // --folder-gear: open the folder table's column menu (the gear).
    Timer { id: folderGear; interval: 2500; onTriggered: if (pageLoader.item && pageLoader.item.openColumnsMenu) pageLoader.item.openColumnsMenu() }
    Timer { id: folderBack; interval: 2500; onTriggered: win.back() }
    // --folder-sort <ord[,ord...]>: header clicks on those FolderItemOrdering columns, 2 s apart
    // (read-only: each is a new folder query; the same column again flips it).
    Timer {
        id: folderSort
        property var ords: []
        onTriggered: {
            if (!pageLoader.item || !pageLoader.item.sortBy || ords.length === 0)
                return;
            pageLoader.item.sortBy(ords[0]);
            ords = ords.slice(1);
            if (ords.length > 0) {
                interval = 2000;
                start();
            }
        }
    }
    // --folder-heart (mock only: never a live FavoriteOrBan): heart the storage root before the drill.
    Timer { id: folderHeart; interval: 1000; onTriggered: Roon.favoriteFolder(true) }
    // --folder-filter <text>: type into the folder page's Filter (read-only: a new query).
    Timer {
        id: folderFilter
        interval: 2500
        onTriggered: {
            const args = Qt.application.arguments;
            if (pageLoader.item && pageLoader.item.applyFilter)
                pageLoader.item.applyFilter(args[args.indexOf("--folder-filter") + 1]);
        }
    }
    Timer { id: npShot; interval: 1200; onTriggered: if (pageLoader.item && pageLoader.item.openCustomize) pageLoader.item.openCustomize() }
    Timer { id: npQueueShot; interval: 1200; onTriggered: { win.sideTab = "queue"; win.queueOpen = true; } }
    Timer { id: discoShot; interval: 6000; onTriggered: if (pageLoader.item && pageLoader.item.tab !== undefined) pageLoader.item.tab = "discography" }
    Timer { id: creditsShot; interval: 3500; onTriggered: if (pageLoader.item && pageLoader.item.tab !== undefined) pageLoader.item.tab = "credits" }
    Timer {
        id: albumShot
        interval: 800
        // --album <key> picks the album for a screenshot (default: the first one).
        onTriggered: {
            const args = Qt.application.arguments, at = args.indexOf("--album");
            const k = at >= 0 ? args[at + 1] : Roon.albums.get(0).key;
            if (k) win.openAlbum(k);
        }
    }

    NavRail {
        id: rail
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: player.top
        // Compact windows: a modal navigation drawer over the page instead of a permanent rail.
        modal: win.compact
        z: win.compact ? 20 : 0
        anchors.leftMargin: win.compact && !win.drawerOpen ? -width : 0
        Behavior on anchors.leftMargin { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel } }
        visible: !win.compact || anchors.leftMargin > -width
        expanded: win.railExpanded
        currentPage: win.current.page
        onNavigateTo: page => { win.drawerOpen = false; win.navigate(page, {}); }
        onSearch: { win.drawerOpen = false; win.openSearchPopup(); }
        onOpenPlaylist: oid => { win.drawerOpen = false; win.openPlaylist(oid); }
        onToggle: win.toggleRail()
        canForward: win.historyIndex < win.history.length - 1
        onForward: win.forward()
        onOpenSettings: { win.drawerOpen = false; win.navigate("settings"); }
        onOpenAlerts: alertsDlg.open()
        onOpenNotifications: topBar.openNotifications()
        onShowMenu: (which, item) => topBar.showMenuAt(which, item)
        onNewPlaylist: playlistActions.newPlaylist()
        onNewSmartPlaylist: playlistActions.newSmartPlaylist()
        fullScreen: win.visibility === Window.FullScreen
        onExitFullScreen: win.toggleFullScreen()
    }

    // The drawer's scrim: a tap outside closes it.
    Rectangle {
        anchors.fill: parent
        z: 19
        color: Theme.withAlpha(Theme.scrim, 0.32)
        opacity: win.compact && win.drawerOpen ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Ui.fastEffects } }
        MouseArea { anchors.fill: parent; onClicked: win.drawerOpen = false }
    }

    Rectangle {
        id: pane
        anchors.left: win.compact ? parent.left : rail.right
        anchors.leftMargin: win.compact ? win.inset : 0
        anchors.right: win.compact ? parent.right : queuePane.left
        anchors.rightMargin: win.compact ? win.inset : queuePane.width > 0 ? win.inset : 0
        anchors.top: parent.top
        anchors.topMargin: win.inset
        anchors.bottom: player.top
        anchors.bottomMargin: win.inset
        radius: Theme.radius("xl")
        color: Theme.surface
        clip: true
        // Keys nothing on the page took: Roon's type to jump on the browsers (shell/ShellA.qml).
        Keys.onPressed: ev => { if (shellA.typeKey(ev)) ev.accepted = true; }
        Connections {
            target: win
            function onActiveFocusItemChanged() { if (!win.activeFocusItem || win.activeFocusItem === win.contentItem) pageLoader.forceActiveFocus(); }
        }

        TopBar {
            id: topBar
            z: 1   // over full-bleed pages
            width: parent.width
            closeMode: win.nowPlayingOpen
            onClose: win.closeNowPlaying()
            bookmarks: win.bookmarks
            onAddBookmark: { bookmarksDialog.mode = "add"; bookmarksDialog.suggestedName = win.bookmarkName(); bookmarksDialog.open(); }
            onManageBookmarks: { bookmarksDialog.mode = "manage"; bookmarksDialog.open(); }
            onOpenBookmark: i => shellA.openBookmark(i)
            shareTarget: win.current.page === "album" && Roon.album.oid ? { kind: "album", oid: String(Roon.album.oid), title: Roon.album.title || "", subtitle: Roon.album.artist || "", image: Roon.album.image || "" }
                       : win.current.page === "artist" && Roon.artist.oid && Roon.features.shareCards ? { kind: "artist", oid: String(Roon.artist.oid), title: Roon.artist.name || "", image: Roon.artist.image || "" } : null
            onShare: shareDlg.openFor(shareTarget.kind, shareTarget.oid, shareTarget.title, shareTarget)
            onOpenYearOnRecord: yorStory.begin()
            onOpenSettingsTab: tab => win.navigate("settings", { tab: tab })
            compact: win.compact
            bottomBarShown: !win.compact && win.railExpanded
            onOpenDrawer: win.drawerOpen = true
            canBack: win.historyIndex > 0
            canForward: win.historyIndex < win.history.length - 1
            showRefresh: win.current.page.startsWith("service:") || win.current.page === "servicegenre" || win.current.page === "servicemore"
            onBack: win.back()
            onForward: win.forward()
            onOpenSettings: win.navigate("settings")
            onOpenAlerts: alertsDlg.open()
            fullScreen: win.visibility === Window.FullScreen
            onToggleFullScreen: win.toggleFullScreen()
            onShowShortcuts: shortcutsDlg.open()
            // Rebuild the page: it asks the Core for its data again (streaming shelves too).
            onRefresh: { Roon.refreshShelves(); pageLoader.active = false; pageLoader.active = true; }
        }
        // Roon-style fallback: after a few seconds of searching without finding a Core,
        // offer a manual IP/hostname entry (for Tailscale / routed networks).
        property bool showCoreFallback: false
        // Roon's window for a server that was there and went away says "Waiting for your Roon Server" (win_localserver_disconnected);
        // before the first connection it is still "Looking for your Roon Server".
        property bool wasConnected: false
        Timer {
            id: coreFallbackTimer
            interval: 4000
            running: !Roon.mock && Roon.internalLink !== "connected" && !pane.showCoreFallback
            onTriggered: pane.showCoreFallback = true
        }
        Connections {
            target: Roon
            Component.onCompleted: if (Roon.internalLink === "connected") pane.wasConnected = true
            function onConnectionChanged() {
                if (Roon.internalLink === "connected") {
                    pane.showCoreFallback = false;
                    pane.wasConnected = true;
                }
            }
        }
        // The connection strip (shell/ConnectionBanner.qml: Roon's searching / waiting texts and links).
        ConnectionBanner {
            id: coreFallbackBanner
            show: pane.showCoreFallback && !Roon.mock && !Roon.arcMode   // Loom ARC: the alert strip says it is offline
            wasConnected: pane.wasConnected
            anchors.top: topBar.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Ui.spacingXL
            anchors.rightMargin: Ui.spacingXL
            onNeedHelpFinding: { globalManualCoreInput.text = Roon.manualCoreHost; globalManualCoreDialog.open(); }
            onChooseCore: shellA.chooseCore()
        }
        // loomd older than this app (shell/DaemonOutdatedBanner.qml).
        DaemonOutdatedBanner {
            id: daemonOutdatedBanner
            anchors.top: coreFallbackBanner.visible ? coreFallbackBanner.bottom : topBar.bottom
            anchors.topMargin: visible && coreFallbackBanner.visible ? Ui.spacingS : 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: Ui.spacingXL
            anchors.rightMargin: Ui.spacingXL
        }
        Loader {
            id: pageLoader
            // Full-bleed pages (Now Playing) start under the top bar and leave it a topInset.
            anchors.top: item && item.fullBleed ? parent.top
                       : daemonOutdatedBanner.visible ? daemonOutdatedBanner.bottom
                       : (coreFallbackBanner.visible ? coreFallbackBanner.bottom : topBar.bottom)
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            sourceComponent: win.pageComponent()
            opacity: status === Loader.Ready ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
            // The page it showed before: dropped with its context cleared, deleted later (DmsTools.releaseViews).
            property Item shown: null
            onItemChanged: {
                if (shown && shown !== item) Tools.releaseViews(shown);
                shown = item;
                scrollTopAnim.stop();
                pane.activeFlickable = win.findFlickable(item);
            }
        }
        property var activeFlickable: null
        NumberAnimation {
            id: scrollTopAnim
            target: pane.activeFlickable
            property: "contentY"
            duration: 320
            easing.type: Easing.BezierSpline
            easing.bezierCurve: Ui.curveEmphasizedDecel
        }
        DIconButton {
            id: scrollTopBtn
            readonly property bool shown: Roon.prefs.showScrollToTop !== false
                && !win.nowPlayingOpen
                && Ui.selectionBars === 0
                && !!pane.activeFlickable
                && (pane.activeFlickable.contentY - pane.activeFlickable.originY) > 360
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Ui.spacingXL
            z: 5
            visible: opacity > 0.01
            opacity: shown ? 1 : 0
            scale: shown ? 1 : 0.85
            Behavior on opacity { NumberAnimation { duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }
            Behavior on scale { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel } }
            buttonSize: 48
            icon: "arrow_upward"
            variant: "tonal"
            tooltip: "Back to top"
            onClicked: {
                if (!pane.activeFlickable) return;
                scrollTopAnim.stop();
                scrollTopAnim.from = pane.activeFlickable.contentY;
                scrollTopAnim.to = pane.activeFlickable.originY;
                scrollTopAnim.start();
            }
        }
    }

    QueuePane {
        id: queuePane
        onOpenAlbum: key => win.openAlbum(key)
        anchors.right: parent.right
        anchors.rightMargin: win.inset
        anchors.top: parent.top
        anchors.topMargin: win.inset
        anchors.bottom: player.top
        anchors.bottomMargin: win.inset
        // M3 side sheet, up to 400; never below the 320 its header needs (compact tabs + 4 actions).
        // Compact: a full-width sheet over the page.
        openWidth: win.compact ? win.width - win.inset * 2 : Math.max(320, Math.min(400, win.width * 0.34))
        width: win.queueOpen ? openWidth : 0
        z: win.compact ? 10 : 0
        visible: width > 0
        Behavior on width { NumberAnimation { duration: Ui.defaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultSpatial } }
        tab: win.sideTab
        onTabSelected: t => win.sideTab = t
        onClose: win.queueOpen = false
        onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
        onViewParts: id => queuePartsDlg.openFor(id)
        onToast: text => snackbar.show(text)
    }
    QueuePartsDialog { id: queuePartsDlg; onOpenArtist: key => win.openArtist(key, "") }

    Component {
        id: homePage
        HomePage {
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onNavigateTo: page => win.navigate(page, {})
            onOpenGenre: name => win.navigate("genre", { name: name })
            onOpenMore: (title, rows) => win.navigate("homemore", { title: title, rows: rows })
            onOpenPage: (page, args) => win.go(page, args)
        }
    }
    Component {
        id: discoverPage
        DiscoverPage {
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenWork: key => win.openWork(key)
            onAddMusic: shellA.openAddMusic()
            onOpenGenre: name => win.navigate("genre", { name: name })
            onOpenViewAll: (header, title, albums) => win.navigate("exploregenre", { header: header, title: title, albums: albums })
        }
    }
    Component {
        id: homeMorePage
        HomeMorePage {
            title: win.current.args.title || ""
            rows: win.current.args.rows || []
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
        }
    }
    Component { id: albumsPage; AlbumsPage { onOpenAlbum: key => win.openAlbum(key) } }
    Component { id: artistsPage; ArtistsPage { browserPage: "artists"; onOpenArtist: key => win.openArtist(key) } }
    Component { id: artistPage; ArtistPage { entry: win.current.args.entry || ({}); onOpenArtistAt: (key, e) => win.openArtistAt(key, e); onOpenAlbum: key => win.openAlbum(key); onOpenArtist: key => win.openArtist(key); onOpenWork: key => win.openWork(key); onOpenGenre: name => win.openGenre(name); onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint); onOpenSearch: terms => { win.navigate("search", { terms: terms }); Roon.search(terms); }; onOpenPeople: (title, rows) => win.navigate("viewall", { title: title, rows: rows }) } }
    Component {
        id: workPage
        WorkPage {
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenWork: key => win.openWork(key)
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
            onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
        }
    }
    // Row browsers. Tracks and history rows: click plays the track, ⋯ is the track menu.
    Component {
        id: tracksPage
        TracksPage { onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint) }
    }
    // Row browsers loaded on open: Listen Later, Tags, radio, genres.
    function activate(row) {
        switch (row.kind) {
        case "album": win.openAlbum(row.key); break;
        case "artist": win.openArtist(row.key); break;
        case "genre": navigate("genre", { name: row.title }); break;
        case "tag": win.openTag(row.key); break;
        default: Roon.activateRow(row); break;
        }
    }
    Component {
        id: listenLaterPage
        ListenLaterPage {
            onEmptyAction: win.navigate("albums", {})
            onOpenRow: row => win.activate(row)
        }
    }
    Component { id: tagsPage; TagsPage { onOpenTag: id => win.openTag(id); onNewTag: createTagDialog.open() } }
    Component {
        id: tagPage
        TagPage {
            tagId: win.current.args.id || ""
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onOpenGenre: name => { Roon.openGenre(name); win.navigate("genre", { name: name }); }
            onOpenTag: id => win.openTag(id)
            onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint)
            onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
        }
    }
    Component {
        id: myRadioPage
        LibraryListPage {
            id: myRadioList
            FilteredRows { id: myRadioFiltered; source: Roon.list("myliveradio") }
            StationActions { id: myStationActions; onBrowse: win.navigate("liveradio", {}); onToast: text => snackbar.show(text) }
            function openAddStation() { myStationActions.add(); }
            function focusFilter() { myRadioFiltered.focusRequested(); }
            function openStationEdit(key) { myStationActions.edit(key); }
            showMore: true
            onMoreRequested: (row, anchor) => Ui.itemMenu("station", row.oid || "", anchor, { context: "stationPage", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "", key: row.key || "" })
            rows: myRadioFiltered.model; title: "My Live Radio"; noun: "stations"; placeholderIcon: "podcasts"
            emptyTitle: "You have no radio stations"; emptyText: ""
            emptyActionText: "Browse Live Radio"; onEmptyAction: win.navigate("liveradio", {})
            headerExtra: Component {
                Row {
                    spacing: Ui.spacingS
                    DButton { variant: "tonal"; iconName: "add"; text: "Add station"; buttonHeight: Ui.buttonHeightS; onClicked: addOrBrowse.open() }
                    AddOrBrowseDialog { id: addOrBrowse; onBrowse: win.navigate("liveradio", {}); onManual: myStationActions.add() }
                    FilterField {
                        id: myRadioFilterField
                        anchors.verticalCenter: parent.verticalCenter; text: myRadioFiltered.text; onChanged: t => myRadioFiltered.text = t
                        Connections { target: myRadioFiltered; function onFocusRequested() { myRadioFilterField.open = true; } }
                    }
                }
            }
            Component.onCompleted: Roon.loadList("myliveradio")
            onActivated: row => win.activate(row)
        }
    }
    Component {
        id: radioPage
        LiveRadioPage {
            onActivated: row => win.activate(row)
            onOpenStation: row => shellA.openStation(row)
            onOpenCategory: row => shellA.openCategory(row)
            onOpenAll: (list, title, args) => win.navigate("radioall", { list: list, title: title, args: args })
        }
    }
    Component {
        id: nugsTracksPage
        NugsTracksPage { tracks: win.current.args.tracks || []; onTrackMenu: (oid, item) => win.openTrackMenu(oid, item, { context: "search" }) }
    }
    Component {
        id: genresPage
        // Roon's genre browser: photo tiles (pages/GenresGridPage.qml).
        GenresGridPage { onOpenGenre: name => win.navigate("genre", { name: name }) }
    }
    // Genre pages load from their own args, so back / forward between genres shows the right one.
    Component {
        id: genrePage
        GenrePage {
            name: win.current.args.name || ""
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenGenre: name => win.navigate("genre", { name: name })
            onShowAlbums: name => win.navigate("genrealbums", { name: name })
            onShowArtists: name => win.navigate("genreartists", { name: name })
            onOpenWork: key => win.openWork(key)
            onOpenMore: (title, rows) => win.navigate("homemore", { title: title, rows: rows })
        }
    }
    Component {
        id: genreAlbumsPage
        AlbumGridPage {
            readonly property string genreName: win.current.args.name || ""
            property bool shown: false
            onGenreNameChanged: if (shown) Roon.loadGenreAlbums(genreName)
            Component.onCompleted: { shown = true; Roon.loadGenreAlbums(genreName); }
            readonly property bool linked: Roon.internalLink === "connected"
            onLinkedChanged: if (shown && linked) Roon.loadGenreAlbums(genreName)
            albums: Roon.library("genreAlbums"); title: genreName
            emptyText: genreName !== "" ? "The genre \"" + genreName + "\" was not found in your library." : ""
            onOpenAlbum: key => win.openAlbum(key)
        }
    }
    Component {
        id: genreArtistsPage
        ArtistsPage {
            readonly property string genreName: win.current.args.name || ""
            property bool shown: false
            onGenreNameChanged: if (shown) Roon.loadGenreArtists(genreName)
            Component.onCompleted: { shown = true; Roon.loadGenreArtists(genreName); }
            readonly property bool linked: Roon.internalLink === "connected"
            onLinkedChanged: if (shown && linked) Roon.loadGenreArtists(genreName)
            artists: Roon.library("genreArtists"); title: genreName; sortPage: ""; onOpenArtist: key => win.openArtist(key)
        }
    }
    Component {
        id: worksPage
        TablePage {
            rows: Roon.library("works"); noun: "compositions"; placeholderIcon: "library_music"; sortPage: "works"
            // Roon's classical switch (workbrowser_classical_toggle; "Show Only classical compositions" is Roon's casing).
            readonly property bool classicalOnly: !!(Roon.browserViews.works && Roon.browserViews.works.classical)
            title: classicalOnly ? "My Classical Compositions" : "My Compositions"
            titleExtra: Component {
                DButton {
                    variant: "text"; buttonHeight: Ui.buttonHeightXS
                    text: Roon.browserViews.works && Roon.browserViews.works.classical ? "Show all compositions" : "Show Only classical compositions"
                    onClicked: Roon.setBrowserView("works", Object.assign({}, Roon.browserViews.works || {}, { classical: !(Roon.browserViews.works && Roon.browserViews.works.classical) }))
                }
            }
            browserPage: "works"
            selectRole: "oid"; selSurface: "works"; selKind: "work"; selPage: "works"; selContext: "grid"
            // [N5b]: Composition ascending by default. filterKey: Roon's per-column search (view.columns).
            columns: [
                { role: "title", title: "Composition", sort: "title", flex: 3, art: true, heart: true, filterKey: "title" },
                { role: "subtitle", title: "Composer", sort: "composer", flex: 2, filterKey: "composer" },
                { role: "date", title: "Date", sort: "date", width: 104, tnum: true },
                { role: "period", title: "Period", sort: "period", flex: 1, filterKey: "period" },
                { role: "form", title: "Form", sort: "form", flex: 1, filterKey: "form" },
                { role: "instrumentation", title: "Instrumentation", sort: "instrumentation", flex: 1.5, filterKey: "instrumentation" },
                { role: "trailing", title: "Recordings", sort: "recordings", width: 120, tnum: true }
            ]
            onActivated: row => win.openWork(row.key)
            onHeartClicked: row => Roon.itemAction("work", String(row.oid || ""), row.favorite ? "unfavorite" : "favorite")
            showMore: true
            onMoreRequested: (row, anchor) => Ui.itemMenu("work", row.oid || "", anchor, { context: "grid", title: row.title || "", subtitle: row.subtitle || "", image: row.image || "" })
        }
    }
    Component {
        id: historyPage
        HistoryPage {
            onPlayTrack: oid => Roon.trackAction(oid, "now")
            onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint)
            onOpenArtist: key => win.openArtist(key)
            onOpenAlbum: key => win.openAlbum(key)
            onToast: text => snackbar.show(text)
        }
    }
    // Roon's composer browser: classical composers by default, "Show all composers" switches (remembered).
    Component {
        id: composersPage
        ArtistsPage {
            readonly property bool classical: Roon.composersClassicalOnly
            artists: Roon.library("composers")
            title: classical ? "My Classical Composers" : "My Composers"
            noun: "composers"
            sortPage: "composers"
            browserPage: "composers"
            countText: classical && Roon.composerCounts.all !== undefined
                ? artists.count + " of " + Roon.composerCounts.all + " composers" : artists.count + " composers"
            toggleText: classical ? "Show all composers" : "Show only classical composers"
            emptyText: classical ? "You don't have any classical composers" : "You don't have any composers in your library"
            onToggled: Roon.composersClassicalOnly = !classical
            onOpenArtist: key => win.openArtist(key)
        }
    }
    Component { id: albumPage; AlbumPage { highlight: win.current.args.highlight || []; onOpenPlaylist: oid => win.openPlaylist(oid); onOpenTag: id => win.openTag(id); onOpenAlbum: key => win.openAlbum(key); onOpenWork: key => win.openWork(key); onOpenGenre: name => win.navigate("genre", { name: name }); onOpenArtist: key => win.openArtist(key); onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint); onShowImages: { if (Roon.album.oid) albumImagesDlg.openFor(String(Roon.album.oid), Roon.album.title); } onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint) } }
    Component {
        id: searchPage
        SearchPage {
            terms: win.current.args.terms || ""
            section: win.current.args.section || ""
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenWork: key => win.openWork(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onOpenGenre: name => win.navigate("genre", { name: name })
            onOpenTag: id => win.openTag(id)
            onOpenTags: win.navigate("tags", {})
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
            onShowSection: (terms, section) => win.navigate("search", { terms: terms, section: section })
            onOpenPage: (page, args) => win.go(page, args)
            fromRadio: win.historyIndex > 0 && ["liveradio", "myliveradio", "radiocategory", "radiostation"].indexOf(win.history[win.historyIndex - 1].page) >= 0
            onRemember: (terms, section) => win.setArgs({ terms: terms, section: section })
        }
    }
    Component {
        id: playlistsPage
        PlaylistsPage {
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
            onPlaylistMenu: (oid, item) => playlistActions.openMenu(oid, item, true)
            onNewPlaylist: playlistActions.newPlaylist()
            onNewSmartPlaylist: playlistActions.newSmartPlaylist()
            onNewFolder: parentId => playlistActions.newFolder(parentId)
            onRenameFolder: (fid, name) => playlistActions.renameFolder(fid, name)
        }
    }
    Component {
        id: playlistPage
        PlaylistPage {
            onTrackMenu: (oid, item, hint) => win.openTrackMenu(oid, item, hint)
            onItemMenu: (kind, oid, item, hint) => win.openItemMenu(kind, oid, item, hint)
            onPlaylistMenu: (oid, item) => playlistActions.openMenu(oid, item, false)
        }
    }
    Component {
        id: nowPlayingPage
        NowPlayingPage {
            topInset: topBar.height
            page: win.npPage
            onPageChosen: p => win.npPage = p
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
            onViewParts: id => queuePartsDlg.openFor(id)
        }
    }
    Component { id: mixPage; MixPage { oid: win.current.args.oid || "" } }
    Component { id: viewAllPage; ViewAllPage { title: win.current.args.title || ""; rows: win.current.args.rows || []; onOpenAlbum: key => win.openAlbum(key); onOpenArtist: key => win.openArtist(key); onOpenPlaylist: oid => win.openPlaylist(oid) } }
    Component { id: settingsPage; SettingsPage { target: win.current.args.tab || ""; onShowShortcuts: shortcutsDlg.open(); onSignInTo: service => shellA.signInTo(service) } }
    Component { id: foldersPage; FoldersPage { onOpenFolder: (location, path) => win.openFolder(location, path) } }
    Component {
        id: folderPage
        FolderPage {
            args: win.current.args
            onOpenFolder: (location, path) => win.openFolder(location, path)
            onOpenFolders: win.navigate("folders", {})
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
        }
    }
    Component {
        id: servicePage
        ServicePage {
            service: win.current.page.slice(8)
            section: win.current.args.section || "new"
            serviceName: (Roon.services.find(s => s.id === service) || { name: service }).name
            onSectionSelected: s => win.setArgs({ section: s })
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onOpenMore: spec => win.navigate("servicemore", { spec: spec })
            onOpenGenre: spec => win.navigate("servicegenre", { spec: spec })
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
            onOpenPage: (page, args) => win.go(page, args)
        }
    }
    Component {
        id: serviceMorePage
        ServiceMorePage {
            spec: win.current.args.spec || {}
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
        }
    }
    Component {
        id: serviceGenrePage
        ServiceGenrePage {
            spec: win.current.args.spec || {}
            onOpenAlbum: key => win.openAlbum(key)
            onOpenArtist: key => win.openArtist(key)
            onOpenPlaylist: oid => win.openPlaylist(oid)
            onOpenMore: spec => win.navigate("servicemore", { spec: spec })
            onTrackMenu: (oid, item) => win.openTrackMenu(oid, item)
        }
    }
    Component { id: placeholderPage; PlaceholderPage { page: win.current.page } }

    ShotsC { id: cShots; win: win; player: player; pageLoader: pageLoader; exportDlg: exportDlg; shareDlg: shareDlg; shareCardDlg: shareCardDlg; importDlgs: importDlgs; editorDlg: editorDlg; multiEditDlg: multiEditDlg }
    ShareCardDialog { id: shareCardDlg }
    ImportDialogs { id: importDlgs; anchors.fill: parent; z: -1; onAddFolderRequested: win.navigate("settings", { tab: "storage-add" }) }
    PlayerBar {
        id: player
        snackbar: snackbar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: win.inset
        queueOpen: win.queueOpen && win.sideTab === "queue"
        // On Now Playing: lit while its Lyrics page is the one shown (not merely the remembered one).
        lyricsOpen: (win.queueOpen && win.sideTab === "lyrics") || (win.nowPlayingOpen && !!pageLoader.item && pageLoader.item.current === "Lyrics")
        onOpenAlbum: key => win.openAlbum(key)
        onOpenArtist: key => win.openArtist(key)
        onOpenAudioSettings: win.navigate("settings", { tab: "audio" })
        onOpenQueuePane: { win.sideTab = "queue"; win.queueOpen = true; }
        function showSide(tab) {
            if (win.queueOpen && win.sideTab === tab) {
                win.queueOpen = false;
            } else {
                win.sideTab = tab;
                win.queueOpen = true;
            }
        }
        onToggleQueue: showSide("queue")
        // On Now Playing the lyrics button picks its Lyrics page (and back), like Roon.
        onToggleLyrics: {
            const np = win.nowPlayingOpen ? pageLoader.item : null;
            if (np && np.hasPage && np.hasPage("Lyrics"))
                np.selectPage(np.current === "Lyrics" ? "Nowplaying" : "Lyrics");
            else
                showSide("lyrics");
        }
        onOpenNowPlaying: win.toggleNowPlaying()
    }

    function toggleFullScreen() { visibility = visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen; }
    KeyboardShortcutsDialog { id: shortcutsDlg }
    // Roon's search popup (Ctrl+F, the Search button): autocomplete under the top bar. Phones keep the Search page.
    SearchPopup {
        id: searchPopup
        parent: Overlay.overlay
        onOpenSearch: t => { win.navigate("search", { terms: t }); Roon.search(t); }
        onOpenItem: it => win.openSearchItem(it)
    }
    function openSearchPopup() { if (compact) navigate("search", { terms: "" }); else searchPopup.begin(); }
    function openSearchItem(item) {
        switch (item.kind) {
        case "artist": case "composer": openArtist(item.key); break;
        case "album": openAlbum(item.key); break;
        case "work": openWork(item.key); break;
        case "track": if (item.albumKey) openAlbum(item.albumKey); break;
        case "playlist": openPlaylist(item.oid); break;
        case "genre": navigate("genre", { name: item.title }); break;
        case "tag": if (item.key) openTag(item.key); else navigate("tags", {}); break;
        case "station": Roon.activateRow(item); break;
        default: navigate("search", { terms: item.title }); Roon.search(item.title);
        }
    }
    // The page's own handlers for Roon's "/" (filter) and Ctrl+G (Focus); a page without one leaves the key alone.
    readonly property bool pageFilters: !!pageLoader.item && typeof pageLoader.item.focusFilter === "function"
    readonly property bool pageFocuses: !!pageLoader.item && typeof pageLoader.item.toggleFocus === "function"
    Shortcut { sequence: "F11"; onActivated: win.toggleFullScreen() }
    Shortcut { sequence: "Ctrl+,"; onActivated: win.navigate("settings", {}) }
    Shortcut { sequence: "F1"; onActivated: shortcutsDlg.open() }
    Shortcut { sequence: "/"; enabled: win.pageFilters; onActivated: pageLoader.item.focusFilter() }
    Shortcut { sequence: "Ctrl+G"; enabled: win.pageFocuses; onActivated: pageLoader.item.toggleFocus() }
    // Roon's keyboard shortcuts (Ctrl on Linux).
    // Tab moves keyboard focus like everywhere else; the sidebar has its own key. Space presses the focused
    // control, and plays or pauses only when nothing that takes Space has the focus.
    Shortcut { sequence: "Ctrl+\\"; onActivated: win.toggleRail() }
    Shortcut { sequence: "Space"; enabled: !win.activeFocusItem || !win.activeFocusItem.activeFocusOnTab; onActivated: Roon.playPause() }
    Shortcut { sequence: "Ctrl+J"; onActivated: Roon.previous() }
    Shortcut { sequence: "Ctrl+K"; onActivated: Roon.next() }
    Shortcut { sequence: "Ctrl+T"; onActivated: Roon.stop() }
    Shortcut { sequence: "Ctrl+F"; onActivated: win.openSearchPopup() }
    // Roon's Ctrl+E (GMS_go_queue / GMS_back): the queue when it is not up and a zone is selected, otherwise back to what was behind it.
    Shortcut {
        sequence: "Ctrl+E"
        onActivated: {
            if (win.queueOpen && win.sideTab === "queue") win.queueOpen = false;
            else if (!!Roon.currentZoneId) { win.sideTab = "queue"; win.queueOpen = true; }
        }
    }
    // Roon's TAB: shows or hides the sidebar and hides the zone picker, while no control has the keyboard focus (so Tab
    // still moves focus between controls). Ctrl+\ does the same.
    Shortcut {
        sequence: "Tab"
        enabled: !win.activeFocusItem || win.activeFocusItem === win.contentItem
        onActivated: { zonePicker.close(); win.toggleRail(); }
    }
    Shortcut { sequence: "Ctrl+Y"; enabled: Roon.features.history; onActivated: win.navigate("history", {}) }
    // Roon's Ctrl-I: the editor for what the page shows (the open album).
    Shortcut { sequence: "Ctrl+I"; enabled: win.current.page === "album" && !!Roon.album.oid && Roon.features.metadataEdit; onActivated: win.openEditor("album", Roon.album.oid) }
    Shortcut { sequence: "Ctrl+B"; enabled: Roon.features.bookmarks; onActivated: { bookmarksDialog.mode = "add"; bookmarksDialog.suggestedName = win.bookmarkName(); bookmarksDialog.open(); } }
    CreateTagDialog { id: createTagDialog; parent: Overlay.overlay }
    BookmarksDialog {
        id: bookmarksDialog
        parent: Overlay.overlay
        bookmarks: win.bookmarks
        onAdded: name => shellA.addBookmark(name)
        onRenamed: (id, name) => shellA.renameBookmark(id, name)
        onRemoved: ids => shellA.removeBookmarks(ids)
        onReordered: ids => shellA.reorderBookmarks(ids)
    }
    // Group A's shell parts (keys, Core bookmarks, import, messages, Undo, chooser, share links, pages).
    ShellA {
        id: shellA
        win: win; player: player; snackbar: snackbar; pageLoader: pageLoader; pane: pane; topBar: topBar
        genreEditor: menuGenreEditor; playlistActions: playlistActions; bookmarksDialog: bookmarksDialog; alertsDialog: alertsDlg
        onNeedHelpFinding: { globalManualCoreInput.text = Roon.manualCoreHost; globalManualCoreDialog.open(); }
    }
    Shortcut { sequence: "Ctrl+Left"; onActivated: win.back() }
    Shortcut { sequence: "Ctrl+Right"; onActivated: win.forward() }
    // Roon: Ctrl+/ opens MUSE (the volume popup names it).
    Shortcut { sequence: "Ctrl+/"; onActivated: player.openDsp() }
    Shortcut { sequence: "Ctrl+Up"; onActivated: shellA.stepVolume(1, false) }
    Shortcut { sequence: "Ctrl+Down"; onActivated: shellA.stepVolume(-1, false) }
    Shortcut { sequence: "Ctrl+M"; onActivated: shellA.muteAll() }
    Shortcut { sequence: "Ctrl+S"; onActivated: win.toggleNowPlaying() }
    // Esc and ←/→ belong to Now Playing only while nothing pops up over it: a popup that has the
    // focus (menus, dialogs) keeps its own Esc and arrows, and the page never closes or turns
    // under any open popup (volume, zones).
    function inOverlay(item) {
        for (let i = item; i; i = i.parent)
            if (i === win.Overlay.overlay)
                return true;
        return false;
    }
    function popupShown() {
        const o = win.Overlay.overlay;
        return !!o && o.children.some(c => c.visible && c.opacity > 0);
    }
    readonly property bool npKeys: nowPlayingOpen && !inOverlay(activeFocusItem)
    Shortcut { sequence: "Esc"; enabled: win.npKeys; onActivated: if (!win.popupShown()) win.closeNowPlaying() }
    Shortcut { sequence: "Left"; enabled: win.npKeys; onActivated: if (!win.popupShown()) pageLoader.item.step(-1) }
    Shortcut { sequence: "Right"; enabled: win.npKeys; onActivated: if (!win.popupShown()) pageLoader.item.step(1) }
    TrackMenu {
        id: trackMenu
        // What page this menu came from, in Roon's words (docs: Item menus, hint.context), for rows that don't say.
        pageContext: {
            switch (win.current.page) {
            case "album": return "albumTrack";
            case "tracks": return "tracks";
            case "history": return "history";
            case "folders": case "folder": return "folder";
            case "playlist": return "playlistItem";
            case "tag": return "tagItem";
            case "listenlater": return "listenLater";
            case "work": return "workRecording";
            case "nowplaying": return "nowPlaying";
            case "home": case "homemore": case "discover": return "home";
            default: return "search";
            }
        }
        onOpenAlbum: key => win.openAlbum(key)
        onOpenArtist: (key, oid) => win.openArtist(key, oid)
        onOpenWork: key => win.openWork(key)
        onViewArtistAlbums: (oid, name) => {
            Roon.setAlbumsView({ focus: [{ column: "performers", id: oid, text: name, exclude: false }], favorites: false, filter: "" });
            win.navigate("albums", {});
        }
        // The Tracks browser is view-driven (docs: Browser views): the artist column's text filter, nothing else.
        onViewArtistTracks: name => {
            Roon.setBrowserView("tracks", { columns: { artist: name }, favorites: false, focus: [], filter: "" });
            win.navigate("tracks", {});
        }
        onEditPlaylist: oid => playlistActions.edit(oid)
        onMovePlaylist: oid => playlistActions.move(oid, "move")
        onCopyPlaylist: oid => playlistActions.move(oid, "copy")
        onAddToPlaylist: (kind, oid, args, canCreate) => playlistPicker.openFor(kind, oid, args, canCreate)
        // The selection's ⋯ menu (Roon's list menu): pickers and dialogs that take every item.
        onSelectionPlaylist: (kind, oids) => playlistPicker.openForMany(kind, oids)
        onSelectionTags: (kind, oids) => {
            menuTags.kind = kind;
            menuTags.oid = "";
            menuTags.oids = oids;
            menuTags.x = Math.max(Ui.spacingS, Math.min(trackMenu.x, win.width - menuTags.width - Ui.spacingS));
            menuTags.y = Math.max(Ui.spacingS, Math.min(trackMenu.y, win.height - menuTags.height - Ui.spacingS));
            menuTags.open();
        }
        onSelectionExport: (kind, title, call) => exportDlg.openForCall(kind, title, call)
        onSelectionEdit: (kind, oids) => multiEditDlg.openFor(kind, oids)
        onSelectionConfirm: (title, text, yes, no, method, args) => selConfirm.ask(title, text, yes, no, method, args)
        onEditTags: (kind, oid) => {
            menuTags.kind = kind;
            menuTags.oid = oid;
            menuTags.oids = [];
            menuTags.x = Math.max(Ui.spacingS, Math.min(trackMenu.x, win.width - menuTags.width - Ui.spacingS));
            menuTags.y = Math.max(Ui.spacingS, Math.min(trackMenu.y, win.height - menuTags.height - Ui.spacingS));
            menuTags.open();
        }
        onAskName: (kind, oid, action, title, name) => nameDialog.ask(kind, oid, action, title, name)
        onToast: text => snackbar.show(text)
        onConfirmDelete: (kind, oid, name) => nameDialog.confirmDelete(kind, oid, name)
        onShareRequested: (kind, oid, title, hint) => shareDlg.openFor(kind, oid, title, hint)
        onShareCardRequested: (kind, oid, title, by) => shareCardDlg.begin(kind, oid, kind === "artist" && String(Roon.artist.oid) === oid ? Roon.artist : kind === "album" && String(Roon.album.oid) === oid ? Roon.album : ({ title: title, by: by }))
        onExportRequested: (kind, oid, title) => exportDlg.openForItem(kind, oid, title)
        onQueuePicker: what => queuePickerDlg.begin(what)
        onEditRequested: (kind, oid) => win.openEditor(kind, oid)
        onRenameTag: (oid, name) => nameDialog.askCall("Rename tag", name, "Save", n => Roon.renameTag(oid, n))
        onDeleteTag: (oid, name) => nameDialog.confirmCall("Delete 1 tag", "Are you sure you want to delete the tag \"" + name + "\"?", "Yes", () => Roon.deleteTag(oid))
        onEditGenre: name => { menuGenreEditor.genre = name; menuGenreEditor.open(); }
        onEditStation: key => { if (key) stationEditor.edit(key); }
        onRemoveStation: (oid, title) => nameDialog.confirmCall("Delete station", "Are you sure you want to remove 1 station from your library?", "Delete", () => Roon.muse("stationLibrary", { oid: oid, add: false }))
    }
    // Right-click / long-press on any row or cell with a menu (widgets/ContextTap.qml).
    Connections {
        target: Ui
        // A cell the daemon gave no oid for can't be resolved to its own item: no menu rather than the open page's.
        function onEditRequested(kind, oid) { win.openEditor(kind, oid); }
        // The selection bar's ⋯ (under the button) and Merge.
        function onSelectionMenu(kind, selection, item, hint) { trackMenu.openForSelection(kind, selection, item, hint || {}); }
        function onMergeRequested(kind, selection) { mergeDlg.begin(kind, selection); }
        function onContextMenu(kind, oid, item, x, y, hint) { if (oid) trackMenu.openAt(kind, oid, item, x, y, hint || {}); }
        // An empty oid is the open page's own item (genre pages, headers); rows without an id get no menu.
        function onItemMenu(kind, oid, item, hint) { if (oid || ["genre", "album", "artist", "work", "playlist"].indexOf(kind) >= 0) trackMenu.openFor(kind, oid, item, hint || {}); }
    }
    Connections {
        target: Roon
        function onFolderResolved(location, path) { win.openFolder(location, path); }
        function onDeletePreviewChanged() { if (Roon.deletePreview.open && !deleteDlg.visible) deleteDlg.begin(); }
    }
    // The top bar's warning triangle (shell/AlertsDialog.qml): an action goes to its Settings page (docs: Alerts).
    AlertsDialog {
        id: alertsDlg
        onOpenTarget: target => win.navigate("settings", { tab: target.indexOf("settings/") === 0 ? target.substring(9) : "" })
    }
    YorStory { id: yorStory; win: win }
    ShareDialog { id: shareDlg; onToast: text => snackbar.show(text) }
    ExportDialog { id: exportDlg; onToast: text => snackbar.show(text) }
    // The queue's ⋮ asks which items first (Roon's queue picker), then goes on to the playlist picker, the tag picker or Export.
    QueuePickerDialog {
        id: queuePickerDlg
        onChosen: (what, scope) => {
            if (what === "playlist") {
                playlistPicker.openFor("queueAll", "", { scope: scope }, true);
            } else if (what === "tag") {
                menuTags.kind = "queueAll";
                menuTags.scope = scope;
                menuTags.oid = "";
                menuTags.x = Math.max(Ui.spacingS, (win.width - menuTags.width) / 2);
                menuTags.y = Math.max(Ui.spacingS, (win.height - menuTags.height) / 3);
                menuTags.open();
            } else {
                exportDlg.openFor(scope);
            }
        }
    }
    // Item menus' Edit... for a genre and a station (the pages that own them open the same editors).
    GenreEditor { id: menuGenreEditor }
    StationActions { id: stationEditor }
    AlbumImagesDialog { id: albumImagesDlg }
    // AlertIssued toasts (docs: Alerts): `text` is what Roon shows; only ones newer than what was there
    // when the page opened are shown, so a restart does not replay the last twenty.
    property var seenToasts: ({})
    property bool toastsPrimed: false
    function showToasts() {
        const list = (Roon.alerts || {}).toasts || [];
        const seen = Object.assign({}, win.seenToasts);
        for (const t of list) {
            if (seen[t.id]) continue;
            seen[t.id] = true;
            if (!win.toastsPrimed) continue;
            // Roon's own words for it (loomd resolves them); Roon's toasts have no title.
            if (t.text) snackbar.show(t.text, "", null, !!t.sticky);
        }
        win.seenToasts = seen;
        if (Roon.alerts && Roon.alerts.items !== undefined) win.toastsPrimed = true;   // the first alerts the Core sends are history
    }
    Connections { target: Roon; function onAlertsChanged() { win.showToasts(); } }
    Component.onCompleted: win.showToasts()
    // Delete / Remove from library: Roon's multi-step flow, one dialog (shell/DeleteDialog.qml).
    DeleteDialog { id: deleteDlg }
    // Edit album… / Edit track… (Ctrl+I): the metadata editor.
    EditorDialog { id: editorDlg }
    function openEditor(kind, oid) { if (oid) editorDlg.openFor(kind, oid); }
    // Several tracks or albums: Roon's multi editor (the item menu's Edit... of a selection).
    MultiEditorDialog { id: multiEditDlg }
    // Roon's merge dialog (the bar's Merge on Artists, Composers and Compositions).
    MergeDialog { id: mergeDlg; onToast: text => snackbar.show(text) }
    // A selection menu's delete (Delete tag / Delete playlist for several): Roon's confirm, then the call loomd named.
    ConfirmDialog {
        id: selConfirm
        property string method
        property var callArgs: ({})
        function ask(title, text, yes, no, m, a) { heading = title; message = text; confirmText = yes; cancelText = no; method = m; callArgs = a || ({}); open(); }
        onConfirmed: Roon.muse(method, callArgs)
    }
    Popup {
        id: globalManualCoreDialog
        focus: true
        modal: true; dim: true; parent: Overlay.overlay; anchors.centerIn: Overlay.overlay
        width: Math.min(480, parent ? parent.width - 48 : 480)
        padding: Ui.spacingXL
        background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
        Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
                NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
            }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
        }
        onOpened: { globalManualCoreInput.forceActiveFocus(); globalManualCoreInput.selectAll(); }
        property bool invalid: false
        onAboutToShow: invalid = false
        function submit() {
            if (globalManualCoreInput.text.trim() === "") { invalid = true; return; }
            Roon.connectManualCore(globalManualCoreInput.text.trim());
            close();
        }
        contentItem: Column {
            spacing: Ui.spacingL
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Need help finding your Roon Server?"; font.pixelSize: Ui.fontSizeXXLarge }
            Text {
                width: parent.width; wrapMode: Text.WordWrap; color: Theme.onSurfaceVariant; textFormat: Text.RichText
                font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium
                text: "To connect to a Roon Server on another device, please check that:<br><br>&bull; This Loom is connected to your network.<br>&bull; The other device is powered on and connected to your network.<br>&bull; Roon Server is running on the other device.<br>&bull; Roon Server on the other device is configured to accept "
                      + "Remote connections."
                      + "<br><br>If you're sure everything else is working properly, you can also suggest an IP address or hostname for us to scan."
                onLinkActivated: link => Ui.openExternal(link)
            }
            Rectangle {
                width: parent.width; height: 48; radius: Theme.radius("xs"); color: Theme.surfaceContainerHighest
                border.width: globalManualCoreInput.activeFocus ? 2 : 0; border.color: Theme.primary
                TextInput {
                    id: globalManualCoreInput
                    anchors.fill: parent; anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                    verticalAlignment: TextInput.AlignVCenter; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurface; clip: true
                    onAccepted: globalManualCoreDialog.submit()
                    Text { visible: parent.text === ""; anchors.fill: parent; verticalAlignment: Text.AlignVCenter; text: "IP address or hostname   (ex. 1.2.3.4)"; font: parent.font; color: Theme.onSurfaceVariant }
                }
            }
            StyledText { visible: globalManualCoreDialog.invalid; width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Please enter a valid IP address or hostname to scan"; color: Theme.error }
            Item {
                width: parent.width; height: Ui.buttonHeightS
                DButton {
                    visible: Roon.manualCoreHost !== ""
                    variant: "text"; text: "Clear"; anchors.left: parent.left; anchors.leftMargin: -Ui.spacingL
                    onClicked: { Roon.connectManualCore(""); globalManualCoreDialog.close(); }
                }
                Row {
                    anchors.right: parent.right; spacing: Ui.spacingS
                    DButton { variant: "text"; text: "Cancel"; onClicked: globalManualCoreDialog.close() }
                    DButton { variant: "filled"; text: "Scan"; onClicked: globalManualCoreDialog.submit() }
                }
            }
        }
    }
    PlaylistPicker { id: playlistPicker; parent: Overlay.overlay }
    NameDialog { id: nameDialog; parent: Overlay.overlay }
    TagPicker { id: menuTags; kind: "track" }
    TrackSheet {
        id: trackSheet
        onOpenArtist: key => win.openArtist(key)
    }
    function openTrackMenu(oid, anchorItem, hint) { if (oid) trackMenu.openFor("track", oid, anchorItem, hint || {}); }
    // Any ⋯ menu: kind track | album | artist | playlist | work | queue | queueAll (TrackMenu.qml).
    function openItemMenu(kind, oid, anchorItem, hint) { trackMenu.openFor(kind, oid, anchorItem, hint || {}); }
    // New playlist / Smart playlist / Folder / Move / Edit / Delete, for every page and the rail.
    PlaylistActions {
        id: playlistActions
        z: 50
        onOpenAlbumsFocus: { win.navigate("albums", {}); focusShot.start(); }
    }
    // Above modal dialogs too: a refusal from a dialog (zone settings, bookmarks) still has to be seen.
    Snackbar {
        id: snackbar
        parent: Overlay.overlay
        x: pane.x + (pane.width - width) / 2
        y: player.y - height - Ui.spacingM
        z: 1000
    }
    Connections {
        target: Roon
        function onMessage(text) { snackbar.show(text); }
        function onTrackSheetChanged() { if (Roon.trackSheet.kind) trackSheet.open(); }
        // A deleted playlist's page has nothing left to show: go to My Playlists.
        function onPlaylistDeleted(oid) { if (win.current.page === "playlist" && win.current.args.oid === oid) win.navigate("playlists", {}); }
    }
}
