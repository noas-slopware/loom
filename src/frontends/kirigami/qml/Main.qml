import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// The window: Roon's destinations in a Kirigami sidebar (globalDrawer: docked and collapsible on
// desktop, modal on a phone), pages in the pageStack with Kirigami's own header (back, title, the
// page's actions + Search, Bookmarks and the profile avatar), the player bar as the footer on
// desktop, a mini player + bottom tab bar on a phone, the queue as the right drawer.
//
// Navigation: every page in the stack keeps its own entry { page, args } (navMeta), so going back
// and forward re-asks the Core for that page's data (page.reload() when the page has one, else
// Roon.open*(args)). Pages read their args from `navArgs` and may update them with setArgs().
Kirigami.ApplicationWindow {
    id: root
    width: 1280
    height: 800
    minimumWidth: 360
    minimumHeight: 560
    readonly property string appName: Roon.arcMode ? "Loom ARC" : "Loom"
    title: Roon.nowPlaying.title ? Roon.nowPlaying.title + " · " + appName : appName

    readonly property bool compact: width < 600
    property string currentPage: "home"
    property var navMeta: [{ page: "home", args: {} }]
    readonly property var current: navMeta[Math.max(0, Math.min(navMeta.length - 1, pageStack.currentIndex))] || ({ page: "home", args: {} })
    property string npPage: ""              // Now Playing's page, remembered while it is closed
    property bool queueOpen: false
    property string sideTab: "queue"
    readonly property bool nowPlayingOpen: currentPage === "nowplaying"
    readonly property bool servicePage: currentPage.startsWith("service:") || currentPage === "servicemore" || currentPage === "servicegenre"

    // Sidebar: expanded on wide windows per Settings > "Always show sidebar" (railStartsExpanded)
    // until toggled by hand (Tab / the collapse button); a pref change resets the hand choice.
    property bool railManual: false
    property bool railManualExpanded: true
    readonly property bool railExpanded: compact ? true : (railManual ? railManualExpanded : (width >= 1000 && Roon.railStartsExpanded))
    function toggleRail() {
        if (compact) {
            drawer.drawerOpen ? drawer.close() : drawer.open();
            return;
        }
        railManual = true;
        railManualExpanded = !railExpanded;
    }
    Connections {
        target: Roon
        function onPrefsChanged() { root.railManual = false; }
    }

    Component.onCompleted: {
        Router.window = root;
        decorate(pageStack.currentItem);
    }

    // Always open on Home: do not restore the previous session's navigation stack.
    readonly property bool shotRun: Qt.application.arguments.indexOf("--screenshot") >= 0

    // ---------------------------------------------------------------- navigation
    property bool pushing: false
    function pushNav(comp, pageName, args, props) {
        args = args || {};
        pushing = true;
        while (pageStack.depth > pageStack.currentIndex + 1) {
            pageStack.pop();
        }
        const meta = navMeta.slice(0, pageStack.depth);
        meta.push({ page: pageName, args: args });
        navMeta = meta;
        currentPage = pageName;
        // Created here with a parent: a pushed Component is created under Kirigami's QtObject,
        // which Qt warns about ("not placed in the graphics scene").
        const item = comp.createObject(pageStack, props || {});
        pageStack.push(item);
        if (item && item.navArgs !== undefined)
            item.navArgs = args;
        decorate(item);
        pushing = false;
        return item;
    }
    // Update the current entry's args in place (search terms, the chosen tab of a page).
    function setArgs(args) {
        const meta = navMeta.slice();
        const i = Math.max(0, pageStack.currentIndex);
        if (!meta[i])
            return;
        meta[i] = { page: meta[i].page, args: args || {} };
        navMeta = meta;
    }
    function goBack() {
        if (pageStack.currentIndex > 0)
            pageStack.currentIndex = pageStack.currentIndex - 1;
    }
    function goForward() {
        if (pageStack.currentIndex + 1 < pageStack.depth)
            pageStack.currentIndex = pageStack.currentIndex + 1;
    }
    // Back/forward: the Roon singletons hold the last opened album/artist/genre/... so the page
    // we return to asks for its own data again.
    function reopen(item, meta) {
        if (item && typeof item.reload === "function") {
            item.reload();
            return;
        }
        if (item && typeof item.load === "function") {
            item.load();
            return;
        }
        const a = meta.args || {};
        switch (meta.page) {
        case "album": if (a.key) Roon.openAlbum(a.key, a.performer || ""); break;
        case "artist": if (a.key) Roon.openArtist(a.key); else if (a.oid) Roon.openArtist("", a.oid); break;
        case "work": if (a.key) Roon.openWork(a.key); break;
        case "playlist": if (a.oid) Roon.openPlaylist(a.oid); break;
        case "mix": if (a.oid) Roon.muse("openMix", { oid: a.oid }); break;
        case "genre": if (a.name) Roon.openGenre(a.name); break;
        case "tag": if (a.id) Roon.openTag(a.id); break;
        case "folder": if (a.location) Roon.openFolder(a.location, a.path || ""); break;
        case "search": if (a.terms) Roon.search(a.terms); break;
        }
    }
    Connections {
        target: pageStack
        function onCurrentIndexChanged() {
            if (root.pushing)
                return;
            const idx = pageStack.currentIndex;
            const m = root.navMeta[idx];
            if (!m)
                return;
            root.currentPage = m.page || "home";
            root.reopen(pageStack.get(idx), m);
        }
    }

    // Roon's GMS_save / GMS_restore keep a page's scroll position: the page left records its own in its entry, the
    // page come back to gets it again once its rows are there again (Back / Forward reload the page). Selections and
    // filters live in the page objects, which stay in the stack.
    property int lastIndex: 0
    Connections {
        target: pageStack
        function onCurrentIndexChanged() {
            const prev = root.lastIndex;
            const pi = pageStack.get(prev);
            if (pi && pi.flickable && root.navMeta[prev])
                root.navMeta[prev].scroll = pi.flickable.contentY - pi.flickable.originY;
            root.lastIndex = pageStack.currentIndex;
            if (root.pushing)
                return;
            const it = pageStack.currentItem, m = root.navMeta[pageStack.currentIndex];
            if (it && it.flickable && m && m.scroll > 0)
                scrollRestore.restore(it.flickable, m.scroll);
        }
    }
    Connections {
        id: scrollRestore
        property real want: 0
        target: null
        function restore(f, y) {
            want = y;
            target = f;
            apply();
        }
        function apply() {
            const f = target;
            if (!f)
                return;
            if (f.contentHeight - f.height >= want) {
                if (f.pinTop === true)   // Folder and Playlist hold the top while their header grows: not over a restored place
                    f.pinTop = false;
                f.contentY = f.originY + want;
                target = null;
            }
        }
        function onContentHeightChanged() { Qt.callLater(apply); }   // later: a list that is laying out new rows goes to its top after this
        function onMovementStarted() { target = null; }
    }

    // Reopen a page from {page, args} exactly (bookmarks, deep links).
    function go(page, args) {
        args = args || {};
        switch (page) {
        case "album": if (args.key) return openAlbum(args.key, "", args.performer); break;
        case "artist": if (args.key) return openArtist(args.key); if (args.oid) return openArtistByOid(args.oid); break;
        case "work": if (args.key) return openWork(args.key); break;
        case "playlist": if (args.oid || args.key) return openPlaylist(args.oid || args.key); break;
        case "mix": if (args.oid || args.key) return openMix(args.oid || args.key); break;
        case "label": if (args.name || args.key) return openLabel(args.name || args.key); break;
        case "genre": if (args.name || args.key) return openGenre(args.name || args.key); break;
        case "genrealbums": if (args.name) return openGenreItems(args.name, "albums"); break;
        case "genreartists": if (args.name) return openGenreItems(args.name, "artists"); break;
        case "tag": if (args.id || args.key) return openTag(args.id || args.key); break;
        case "folder": if (args.location) return openFolder(args.location, args.path || ""); break;
        case "search": return openSearch(args.terms || "", args.section || "");
        case "homemore": if (args.kind) return openHomeMore(args.kind, args.title || ""); break;
        case "servicemore": if (args.spec) return openServiceMore(args.spec); break;
        case "servicegenre": if (args.spec) return openServiceGenre(args.spec); break;
        }
        return openPage(page, "", args);
    }
    // Roon's bookmark names per page (DMS bookmarkName).
    function bookmarkName() {
        const c = root.current, a = c.args || {};
        const item = pageStack.currentItem;
        switch (c.page) {
        case "album": return Roon.album.title || "Album";
        case "artist": return Roon.artist.name || "Artist";
        case "work": return Roon.work.title || "Composition";
        case "playlist": return (Roon.playlistInfo && Roon.playlistInfo.title) || "Playlist";
        case "mix": return (Roon.mix && Roon.mix.title) || "Daily Mix";
        case "genre": return a.name || "Genre";
        case "genrealbums": return "Albums in " + (a.name || "genre");
        case "genreartists": return "Artists in " + (a.name || "genre");
        case "tag": return Roon.tagInfo.name || "Tag";
        case "folder": return (Roon.folderInfo && Roon.folderInfo.title) || "Folder";
        case "search": return a.terms ? "Search: " + a.terms : "Search";
        case "homemore": return a.title || "Home";
        case "servicemore": return (a.spec && a.spec.title) || "TIDAL";
        case "servicegenre": return (a.spec && a.spec.name) || "TIDAL";
        }
        return (item && item.title) || c.page;
    }
    // Bookmarks live on the Core (shell: Roon's ClientData bookmarks), or in Loom's own list without one.
    function addBookmark() { shell.openAddBookmark(bookmarkName(), current.page, current.args || {}); }
    function openBookmark(b) { shell.openBookmark(b); }

    // `performer`: a row's openFrom, the guest whose artist page it is opened from (the album starts with a Focus on them).
    function openAlbum(key, highlightKey, performer) {
        if (!key) return null;
        Roon.openAlbum(String(key), String(performer || ""));
        const it = pushNav(albumComp, "album", performer ? { key: String(key), performer: String(performer) } : { key: String(key) });
        // Roon's track box and a shared track open the album with that track marked.
        if (highlightKey && it && typeof it.highlightTrack === "function")
            it.highlightTrack(String(highlightKey));
        return it;
    }
    function openArtist(key) {
        if (!key) return null;
        Roon.openArtist(String(key));
        return pushNav(artistComp, "artist", { key: String(key) });
    }
    // An item menu's "Go to <name>" when loomd has no PerformerId for the entry: it resolves the object itself.
    function openArtistByOid(oid) {
        if (!oid) return null;
        Roon.openArtist("", String(oid));
        return pushNav(artistComp, "artist", { oid: String(oid) });
    }
    // The artist page's view-all pages (ArtistViewAllPage): kind = tracks | group | newReleases | heyday | related | alsoFrom | people kinds ...
    function openArtistViewAll(kind, group, key) {
        const k = String(key || Roon.artist.key || "");
        return pushNav(artistViewAllComp, "artistall", { kind: String(kind), group: group === undefined ? "" : String(group), key: k });
    }
    function openWork(key) {
        if (!key) return null;
        Roon.openWork(String(key));
        return pushNav(workComp, "work", { key: String(key) });
    }
    function openGenre(name) {
        if (!name) return null;
        return pushNav(genreComp, "genre", { name: String(name) }, { genreName: String(name) });
    }
    // A genre's MORE grids: kind "albums" | "artists".
    function openGenreItems(name, kind) {
        if (!name) return null;
        const k = kind === "artists" ? "artists" : "albums";
        return pushNav(genreItemsComp, k === "artists" ? "genreartists" : "genrealbums", { name: String(name), kind: k }, { genreName: String(name), kind: k });
    }
    function openTag(id) {
        if (!id) return null;
        return pushNav(tagComp, "tag", { id: String(id) }, { tagId: String(id) });
    }
    // Home's Daily Mix cards: the mix page (MixPage asks for it with openMix).
    function openMix(oid) {
        if (!oid) return null;
        return pushNav(mixComp, "mix", { oid: String(oid) });
    }
    // A label's page is the album browser with the Focus "Label" set to it (DT-129).
    function openLabel(name) {
        return labelFocus.open(name);
    }
    LabelFocus { id: labelFocus }
    // Checks a playlist for duplicates before an add and asks first when there are any (PlaylistDuplicateDialog).
    function checkPlaylistDuplicates(playlist, kind, oids, proceed) { duplicateDialog.check(playlist, kind, oids, proceed); }
    // New playlist (DT-121): the same check with no target playlist; proceed(exclude) gets true for "Skip duplicates".
    function checkNewPlaylistDuplicates(name, kind, oids, proceed) { duplicateDialog.check("", kind, oids, proceed, name); }
    PlaylistDuplicateDialog { id: duplicateDialog }
    function openPlaylist(oid) {
        if (!oid) return null;
        Roon.openPlaylist(String(oid));
        return pushNav(playlistComp, "playlist", { oid: String(oid) });
    }
    function openFolder(location, path) {
        if (!location) return null;
        return pushNav(folderComp, "folder", { location: String(location), path: path || "" }, { location: String(location), folderPath: path || "" });
    }
    function openSearch(terms, section) {
        const item = pushNav(searchComp, "search", { terms: terms || "", section: section || "" });
        if (terms)
            Roon.search(terms);
        return item;
    }
    // Home's MORE pages: kind = the Home list (recentPlayed, recentAdded, newAlbums, newSingles, roonPlaylists, recentArtists).
    function openHomeMore(kind, title) { return pushNav(homeMoreComp, "homemore", { kind: kind, title: title }, { kind: kind, heading: title }); }
    // "Your top artists / releases / genres": the full list with its own period.
    function openStatsMore(kind) { statsMoreLoader.active = true; statsMoreLoader.item.openFor(kind); }
    Loader { id: statsMoreLoader; active: false; sourceComponent: HomeStatsMoreDialog {} }
    function openServiceMore(spec) { return pushNav(serviceMoreComp, "servicemore", { spec: spec }, { spec: spec }); }
    function openServiceGenre(spec) { return pushNav(serviceGenreComp, "servicegenre", { spec: spec }, { spec: spec }); }
    function openService(id, tab) {
        const s = (Roon.services || []).find(x => x.id === id) || { id: id || "tidal", name: (id || "tidal").toUpperCase() };
        return pushNav(serviceComp, "service:" + s.id, { tab: tab || "" }, { serviceId: s.id, serviceName: s.name });
    }
    function toggleNowPlaying() {
        if (nowPlayingOpen)
            closeNowPlaying();
        else
            showPage("nowplaying");
    }
    function closeNowPlaying() {
        if (!nowPlayingOpen)
            return;
        if (pageStack.currentIndex > 0)
            goBack();
        else
            showPage("home");
    }
    function toggleQueue() {
        if (compact) {
            npPage = "Queue";
            if (!nowPlayingOpen)
                showPage("nowplaying");
            return;
        }
        if (queueOpen && sideTab === "queue")
            queueOpen = false;
        else {
            sideTab = "queue";
            queueOpen = true;
        }
    }
    function toggleLyrics() {
        const np = nowPlayingOpen ? pageStack.currentItem : null;
        if (np && np.hasPage && np.hasPage("Lyrics")) {
            np.selectPage(np.current === "Lyrics" ? "Nowplaying" : "Lyrics");
        } else if (compact) {
            npPage = "Lyrics";
            showPage("nowplaying");
        } else if (queueOpen && sideTab === "lyrics") {
            queueOpen = false;
        } else {
            sideTab = "lyrics";
            queueOpen = true;
        }
    }

    // The sidebar's pages that take no arguments (Home, the library browsers, ...). Opening one that is already further
    // back in the history moves that page up to the top, as it was left (its scroll, its covers, its rows), instead of
    // building a second copy: a new Home made all of its 2,400 items again (300 ms on the GUI thread, then a second
    // set of covers) and showed the page from the top, freshly filled. Back still returns to the page it was opened
    // from; the history keeps one entry for the page (the newer one), where Roon would keep both.
    readonly property var reusablePages: ["home", "albums", "artists", "composers", "tracks", "compositions", "genres", "liveradio",
                                          "myliveradio", "listenlater", "tags", "history", "folders", "playlists", "discover"]
    function bringForward(pageName, args) {
        if (Object.keys(args || {}).length > 0)
            return null;
        const ci = pageStack.currentIndex;
        let k = -1;
        for (let i = pageStack.depth - 1; i >= 0; i--) {
            const m = navMeta[i];
            if (i !== ci && m && m.page === pageName && Object.keys(m.args || {}).length === 0) {
                k = i;
                break;
            }
        }
        if (k < 0)
            return null;
        const item = pageStack.get(k);
        pushing = true;
        currentPage = pageName;
        // The page becomes the open one where it is, then moves up behind the page it is opened from (ColumnView keeps
        // the current page current through a move). Each step keeps navMeta in line with the stack, so the scroll
        // bookkeeping in onCurrentIndexChanged below files every page's position under its own entry.
        pageStack.currentIndex = k;
        const meta = navMeta.slice();
        const entry = meta.splice(k, 1)[0];
        const scroll = entry.scroll;
        const at = k < ci ? ci : ci + 1;   // right after the page it is opened from
        meta.splice(at, 0, entry);
        navMeta = meta.slice(0, at + 1);
        // The move changes currentIndex again; no page is being left there, so nothing's scroll is filed (a page out of
        // the column layout reads 0 and would overwrite the place it keeps).
        lastIndex = -1;
        pageStack.movePage(k, at);
        lastIndex = at;
        // Whatever was ahead in the history goes, as with any page opened from here (pushNav).
        while (pageStack.depth > at + 1)
            pageStack.pop();
        decorate(item);
        pushing = false;
        reopen(item, entry);
        // Its place comes back as it was left (a page out of the column layout lays out to nothing meanwhile).
        if (item.flickable && scroll > 0)
            scrollRestore.restore(item.flickable, scroll);
        return item;
    }

    // Pages by name (the sidebar, bookmarks, deep links, screenshots). Album/artist/... with a key
    // open that item; screenshot specials open shell surfaces.
    function showPage(name, key) { return openPage(name, key, {}); }
    function openPage(name, key, args) {
        name = String(name || "home");
        key = key ? String(key) : "";
        args = args || {};
        if (key && ["home", "albums", "artists", "composers", "tracks", "compositions", "history", "listenlater", "tags", "genres", "liveradio", "myliveradio"].indexOf(name) >= 0)
            args = Object.assign({ shot: key }, args);
        if (shellHook(name))
            return null;
        if (name === currentPage && name !== "settings" && !key && ["album", "artist", "work", "genre", "tag", "playlist", "folder", "search"].indexOf(name) < 0)
            return pageStack.currentItem;
        if (!key && reusablePages.indexOf(name) >= 0) {
            const again = bringForward(name, args);
            if (again)
                return again;
        }
        if (key.startsWith("q~") && ["album", "artist", "work", "tag"].indexOf(name) >= 0) {
            shotSearch(name, key.substring(2));
            return null;
        }
        switch (name) {
        case "albums": return pushNav(albumsComp, "albums", args);
        case "artists": return pushNav(artistsComp, "artists", args);
        case "composers": return pushNav(composersComp, "composers", args);
        case "tracks": return pushNav(tracksComp, "tracks", args);
        case "compositions": return pushNav(compositionsComp, "compositions", args);
        case "genres": return pushNav(genresComp, "genres", args);
        case "liveradio": return pushNav(liveRadioComp, "liveradio", args);
        case "myliveradio": return pushNav(myLiveRadioComp, "myliveradio", args);
        case "listenlater": return pushNav(listenLaterComp, "listenlater", args);
        case "tags": return pushNav(tagsComp, "tags", args);
        case "history": return pushNav(historyComp, "history", args);
        case "folders": return pushNav(foldersComp, "folders", args);
        case "playlists": return pushNav(playlistsComp, "playlists", args);
        case "settings":
            // A category of Settings is its own page; asking for the one that is open does nothing.
            if (currentPage === "settings" && (current.args.section || "") === (args.section || ""))
                return pageStack.currentItem;
            return pushNav(settingsComp, "settings", args, { section: args.section || "" });
        case "muse": return pushNav(Roon.arcMode ? arcMuseComp : museComp, "muse", args);
        case "musedetail": return Roon.arcMode ? pushNav(arcMuseDetailComp, "musedetail", { block: key || args.block || "eq" }) : null;
        case "musepresets": return Roon.arcMode ? pushNav(arcMusePresetsComp, "musepresets", args) : null;
        case "downloads": return Roon.arcMode ? pushNav(arcDownloadsComp, "downloads", args) : null;
        case "smartdownloads": return Roon.arcMode ? pushNav(arcSmartDownloadsComp, "smartdownloads", args) : null;
        case "discover": return pushNav(discoverComp, "discover", args);
        case "homemore": return openHomeMore(key || args.kind || "recentPlayed", args.title || "Recent activity");
        case "about": return pushNav(aboutComp, "about", args);
        // Parity round 7 pages (group A): each reads its navArgs and has reload().
        case "dailypicks": return pushNav(dailyPicksComp, "dailypicks", args);
        case "exploregenre": return pushNav(exploreGenreComp, "exploregenre", args);
        case "station": return pushNav(stationComp, "station", args);
        case "radiostations": return pushNav(radioStationsComp, "radiostations", args);
        case "nugsreleases": return pushNav(nugsReleasesComp, "nugsreleases", args);
        case "nugsyear": return pushNav(nugsYearComp, "nugsyear", args);
        case "nugstracks": return pushNav(nugsTracksComp, "nugstracks", args);
        case "nugssearch": return pushNav(nugsSearchComp, "nugssearch", args);
        case "nowplaying": return pushNav(nowPlayingComp, "nowplaying", args);
        case "lyrics": npPage = "Lyrics"; return pushNav(nowPlayingComp, "nowplaying", args);
        case "search": return openSearch(key || args.terms || "", args.section || "");
        case "tidal": case "qobuz": case "kkbox": case "nugs": return openService(name, key || args.tab);
        case "work":
            if (key) return openWork(key);
            return shotFirst("work");
        case "artistall": { const m = key.split(":"); return openArtistViewAll(m[0] || "tracks", m[1]); }
        case "genre": return openGenre(key || "Electronic");
        case "genrealbums": return openGenreItems(key || "Electronic", "albums");
        case "genreartists": return openGenreItems(key || "Electronic", "artists");
        case "tag":
            if (key) return openTag(key);
            return pushNav(tagsComp, "tags");
        case "playlist":
            if (key) return openPlaylist(key);
            return shotFirst("playlist");
        case "mix": {
            // Home's first Daily Mix when no key is given (screenshots).
            const hm = (Roon.home && Roon.home.mixes) ? Roon.home.mixes : [];
            return openMix(key || (hm.length > 0 ? hm[0].oid : ""));
        }
        case "label": return openLabel(key || "Sony Music");
        case "tagfirst": return openTag(key || Roon.tagInfo.id || "");
        case "folder":
            if (key) return openFolder(key, args.path || "");
            return shotFirst("folder");
        case "album":
            if (key) {
                // "<key>@<tab>" opens a tab of the page (screenshots, deep links)
                const am = key.match(/^(.+)@(\w+)$/);
                const it = openAlbum(am ? am[1] : key);
                if (am && it && it.selectTab) it.selectTab(am[2]);
                return it;
            }
            return shotFirst("album");
        case "artist":
            if (key) {
                const rm = key.match(/^(.+)@(\w+)$/);
                const it = openArtist(rm ? rm[1] : key);
                if (rm && it && it.selectTab) it.selectTab(rm[2]);
                return it;
            }
            return shotFirst("artist");
        }
        if (name.startsWith("service:"))
            return openService(name.substring(8), key || args.tab);
        return pushNav(homeComp, "home", args);
    }
    // Screenshots/deep links: "album"/"artist"/"work" with key "q~<terms>" searches the Core and
    // opens the first library hit (else the first hit) once the results land.
    function shotSearch(kind, term) {
        shotQuery.term = term;
        if (kind === "tag")
            Roon.loadList("tags", Roon.tagsView);
        else
            Roon.search(term);
        shotQuery.kind = kind;
        shotQuery.tries = 0;
        shotQuery.restart();
    }
    Timer {
        id: shotQuery
        property string kind
        property string term
        property int tries: 0
        interval: 700
        repeat: true
        onTriggered: {
            if (kind === "tag") {
                const tl = Roon.list("tags");
                for (let i = 0; tl && i < tl.count; i++) {
                    const r = tl.get(i);
                    if (term === "" || String(r.title || r.name || "").toLowerCase().indexOf(term.toLowerCase()) >= 0) {
                        stop();
                        openTag(r.key || r.id);
                        return;
                    }
                }
                if (++tries > 20) {
                    console.log("shotQuery gave up (tag)");
                    stop();
                }
                return;
            }
            const sv = Roon.searchView || {};
            const list = (kind === "artist" ? sv.artists : kind === "work" ? sv.works : sv.albums) || [];
            const same = x => String(x.title || x.name || "").toLowerCase() === term.toLowerCase();
            const hit = list.find(same) || list.find(x => x.lib || x.library || x.inLibrary) || list[0];
            if (hit && hit.key) {
                stop();
                if (kind === "artist") openArtist(hit.key);
                else if (kind === "work") openWork(hit.key);
                else openAlbum(hit.key);
            } else if (++tries > 20) {
                console.log("shotQuery gave up: " + JSON.stringify(Object.keys(sv)) + " " + JSON.stringify(list.slice(0,2)));
                stop();
            }
        }
    }
    // Screenshot defaults: the first item of a list (live data may still be loading).
    function shotFirst(kind) {
        if (kind === "album") {
            const a0 = Roon.albums.get(0);
            const rp = (Roon.home && Roon.home.recentPlayed) ? Roon.home.recentPlayed : [];
            const k = a0 && a0.key ? a0.key : (rp.length > 1 ? (rp[1].albumKey || rp[1].key) : "");
            return k ? openAlbum(k) : pushNav(albumsComp, "albums");
        }
        if (kind === "artist") {
            const ra = (Roon.home && Roon.home.recentArtists) ? Roon.home.recentArtists : [];
            const a0 = Roon.artists.get(0);
            const k = ra.length > 0 && ra[0].key ? ra[0].key : (a0 && a0.key ? a0.key : "");
            return k ? openArtist(k) : pushNav(artistsComp, "artists");
        }
        if (kind === "work") {
            const w0 = Roon.library("works").get(0);
            return w0 && w0.key ? openWork(w0.key) : pushNav(compositionsComp, "compositions");
        }
        if (kind === "playlist") {
            const p0 = Roon.playlists.get(0);
            return p0 && p0.oid ? openPlaylist(p0.oid) : pushNav(playlistsComp, "playlists");
        }
        if (kind === "folder") {
            const roots = Roon.list("folderRoots");
            if (roots && roots.count > 0) {
                const r0 = roots.get(0);
                return openFolder(r0.location || "", r0.path || "");
            }
            Roon.loadList("folders");
            return pushNav(foldersComp, "folders");
        }
        return null;
    }
    // Shell surfaces for screenshots and deep links (read-only: they only open things).
    function shellHook(name) {
        if (name.startsWith("settings-")) { go("settings", { section: name.substring(9) }); return true; }
        if (name.startsWith("set-")) { showPage("settings"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.openDialog) it.openDialog(name.substring(4)); }); return true; }
        // "selpress|<page>|<n>|<what,what,...>" (play=now for play:now): open the page, tick n rows, press the bar's buttons one after another (the mock logs the calls).
        if (name.startsWith("selpress|")) {
            const sp = name.split("|");
            if (sp[1] === "album") showPage("album", "182319");
            else if (sp[1] === "playlist") shotFirst("playlist");
            else openPage(sp[1], "", {});
            pressTimer.steps = (sp[3] || "").replace(/=/g, ":").split(",");
            hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotBar) it.shotBar(Number(sp[2]) || 2); pressTimer.start(); });
            return true;
        }
        if (name.startsWith("year-")) {
            const yp = name.split("-");
            hookTimer.run(() => { root.openYear(); hookTimer2.run(() => yearLoader.item.shot(yp[1], Number(yp[2]) || 1)); });
            return true;
        }
        if (name.startsWith("menu-")) { ctxHost.shotHook(name.substring(5)); return true; }
        // "ctx@<function>[@<argument>]": call one of the item menu host's functions (its dialogs: editors, wizard, share ...).
        if (name.startsWith("ctx@")) {
            const cp = name.split("@");
            hookTimer.run(() => { if (typeof ctxHost[cp[1]] === "function") ctxHost[cp[1]](cp[2]); });
            return true;
        }
        // "<page>@<function>[@<argument>]": open the page, then call one of its screenshot hooks (a menu, a dialog).
        if (name.indexOf("@") > 0) {
            const parts = name.split("@");
            openPage(parts[0], "", {});
            hookTimer.run(() => { const it = pageStack.currentItem; if (it && typeof it[parts[1]] === "function") it[parts[1]](parts[2]); });
            return true;
        }
        // "conn-<screen>" / "conn-library:<state>": a connection or library screen over the window.
        if (name.startsWith("arc-")) { shell.arcShot(name.substring(4)); return true; }
        if (name.startsWith("conn-")) { shell.showConnectionShot(name.substring(5)); return true; }
        // "zd-<function>[~<argument>]": call one of ZoneControlDialogs' functions (zone, device and volume dialogs).
        if (name.startsWith("zd-")) { const zd = name.substring(3).split("~"); hookTimer.run(() => { if (typeof zoneDialogs[zd[0]] === "function") zoneDialogs[zd[0]](zd[1]); }); return true; }
        if (name.startsWith("np-")) {
            npPage = name.substring(3);
            showPage("nowplaying");
            return true;
        }
        switch (name) {
        case "editor": showPage("album", "182319"); hookTimer.run(() => root.openEditor("album", Roon.album.oid || "13863")); return true;
        case "album-select": showPage("album", "182319"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotBar) it.shotBar(1); }); return true;
        case "album-select2": showPage("album", "182319"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotBar) it.shotBar(2); }); return true;
        case "album-selmenu": showPage("album", "182319"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotSelMenu) it.shotSelMenu(); }); return true;
        case "playlist-bar": shotFirst("playlist"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotBar) it.shotBar(2); }); return true;
        case "playlist-menu": shotFirst("playlist"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotMenu) it.shotMenu(); }); return true;
        case "playlist-remove": shotFirst("playlist"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotRemove) it.shotRemove(); }); return true;
        case "albumgallery": showPage("album", "182319"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotGalleryInfo) it.shotGalleryInfo(); }); return true;
        case "albummenu": showPage("album", "182319"); hookTimer.run(() => { const it = pageStack.currentItem; if (it && it.shotMenu) it.shotMenu(); }); return true;
        case "trackeditor": hookTimer.run(() => root.openEditor("track", "7000")); return true;
        case "queue": toggleQueue(); return true;
        case "queuelyrics": sideTab = "lyrics"; queueOpen = true; return true;
        case "queue-select": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.selectUpcoming(2); }); return true;
        case "queue-moveend": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.shotMoveEnd(); }); return true;
        case "queue-multidrag": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.shotMultiDrag(); }); return true;
        case "queue-rowmenu": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.shotRowMenu(); }); return true;
        case "queue-parts": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.shotParts(""); }); return true;
        case "queue-parts-menu": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.shotParts("menu"); }); return true;
        case "queue-skipped": toggleQueue(); hookTimer.run(() => { if (Router.queuePane) Router.queuePane.expandSkipped(); }); return true;
        case "queuemenu": toggleQueue(); hookTimer.run(() => root.openContextMenu("queueAll", "", { title: "Queue" })); return true;
        case "zones": hookTimer.run(() => root.openZones(null)); return true;
        case "group": hookTimer.run(() => zoneDialogs.openZones(playerBar.visible ? playerBar.zoneButton : null, "group")); return true;
        case "volume": hookTimer.run(() => root.openVolume(null)); return true;
        case "zonesettings": hookTimer.run(() => zoneDialogs.openZoneSettings()); return true;
        case "sleep": hookTimer.run(() => zoneDialogs.openSleepTimer()); return true;
        case "displays": hookTimer.run(() => zoneDialogs.openDisplays()); return true;
        case "share": hookTimer.run(() => ctxHost.openShare("album", "13863")); return true;
        // The story; "year-<n>": on page n; "year-card-<n>", "year-feed-<n>": that page's share card; "year-all": the last page with every card.
        case "year": hookTimer.run(() => root.openYear()); return true;
        case "alerts": hookTimer.run(() => root.openAlerts()); return true;
        case "searchpopup": hookTimer.run(() => shell.openSearchPopup()); return true;
        case "searchtype": hookTimer.run(() => shell.searchShot("cho")); return true;
        case "addmusic": hookTimer.run(() => shell.openAddMusic()); return true;
        // Scroll restore check: My Albums scrolled down, an album opened, then Back.
        case "scrollback": showPage("albums"); hookTimer.run(() => { scrollPage(1400); Qt.callLater(() => { shotFirst("album"); backTimer.start(); }); }); return true;
        case "wizard-folders": hookTimer.run(() => shell.openWizard("folders")); return true;
        case "wizard-audio": hookTimer.run(() => shell.openWizard("audio")); return true;
        case "wizard-services": hookTimer.run(() => shell.openWizard("services")); return true;
        case "signin-qobuz": case "signin-tidal": case "signin-listenbrainz": case "signin-dropbox": hookTimer.run(() => shell.signInTo(name.substring(7))); return true;
        case "addedtoast": hookTimer.run(() => Roon.itemAction("album", "14129", "addLibrary", { title: "HAPPY ICECREAM BOX" })); return true;
        case "notifications": hookTimer.run(() => shell.openNotifications(null)); return true;
        case "busy": hookTimer.run(() => shell.busy("Loading...")); return true;
        case "undotoast": hookTimer.run(() => shell.showPlayFeedback({ seq: 7, zone: Roon.currentZoneId, text: "Playing 12 tracks", undo: true })); return true;
        case "volfeedback": hookTimer.run(() => shell.showVolumeFeedback("up")); return true;
        case "moremenu": hookTimer.run(() => { if (root.compact) drawer.open(); moreMenu.popup(root.width / 6, root.height / 2); }); return true;
        case "import-ask": hookTimer.run(() => shell.importShot("ask")); return true;
        case "import-dups": hookTimer.run(() => shell.importShot("dups")); return true;
        case "import-empty": hookTimer.run(() => shell.importShot("empty")); return true;
        case "stats-artists": showPage("home"); hookTimer.run(() => root.openStatsMore("artists")); return true;
        case "stats-albums": showPage("home"); hookTimer.run(() => root.openStatsMore("albums")); return true;
        case "stats-genres": showPage("home"); hookTimer.run(() => root.openStatsMore("genres")); return true;
        case "dsp": showPage("muse"); return true;
        case "signalpath": hookTimer.run(() => root.openSignalPath(null)); return true;
        case "npcustomize": showPage("nowplaying"); hookTimer.run(() => zoneDialogs.openNpCustomize()); return true;
        case "profile": hookTimer.run(() => profileMenu.popup(root.width - profileMenu.width - Kirigami.Units.largeSpacing, Kirigami.Units.gridUnit * 2.5)); return true;
        case "appmenu": hookTimer.run(() => { if (root.compact) drawer.open(); appMenu.popup(appMenuButton, 0, appMenuButton.height); }); return true;
        case "bookmarks": hookTimer.run(() => bookmarksMenu.popup(root.width - bookmarksMenu.width - Kirigami.Units.gridUnit * 4, Kirigami.Units.gridUnit * 2.5)); return true;
        case "bookmarkadd": hookTimer.run(() => root.addBookmark()); return true;
        case "bookmarkmanage": hookTimer.run(() => shell.openManageBookmarks()); return true;
        case "shortcuts": go("settings", { section: "shortcuts" }); return true;
        case "coreip": hookTimer.run(() => coreDialog.open()); return true;
        case "drawer": hookTimer.run(() => drawer.open()); return true;
        case "trackmenu":
            shotFirst("album");
            hookTimer.run(() => { const t = (Roon.album.tracks || [])[0]; if (t) root.openContextMenu("track", t.oid, { context: "album", title: t.title }); });
            return true;
        case "sidebar-end": hookTimer.run(() => { const f = navScroll.contentItem; f.contentY = Math.max(0, f.contentHeight - f.height); }); return true;
        case "sidebar-playlists": hookTimer.run(() => { const f = navScroll.contentItem; f.contentY = Math.max(0, Math.min(f.contentHeight - f.height, plHeader.mapToItem(f.contentItem, 0, 0).y - Kirigami.Units.gridUnit * 6)); }); return true;
        case "drawer-end": hookTimer.run(() => { drawer.open(); hookTimer2.run(() => { const f = navScroll.contentItem; f.contentY = Math.max(0, f.contentHeight - f.height); }); }); return true;
        case "drawer-playlists": hookTimer.run(() => { drawer.open(); hookTimer2.run(() => { const f = navScroll.contentItem; f.contentY = Math.max(0, Math.min(f.contentHeight - f.height, plHeader.mapToItem(f.contentItem, 0, 0).y - Kirigami.Units.gridUnit * 14)); }); }); return true;
        case "railcollapsed": railManual = true; railManualExpanded = false; return true;
        }
        return false;
    }
    Timer {
        id: pressTimer
        property var steps: []
        interval: 900
        repeat: true
        onTriggered: {
            const w = steps.shift();
            if (w === undefined) { stop(); return; }
            console.log("PRESS " + w);
            if (w === "menutrig") ctxHost.runTrig();
            else if (w === "mergePick") ctxHost.pickMerge();
            else if (w === "histDelete") ctxHost.histCall("historyDelete");
            else if (w === "histMove") ctxHost.histCall("historyMove");
            else if (Router.selBar) Router.selBar.press(w);
        }
    }
    Timer { id: backTimer; interval: 1500; onTriggered: root.goBack() }
    Timer {
        id: hookTimer2
        property var step: null
        interval: 900
        function run(f) { step = f; restart(); }
        onTriggered: if (step) step()
    }
    Timer {
        id: hookTimer
        property var step: null
        interval: 1500
        function run(f) { step = f; restart(); }
        onTriggered: if (step) step()
    }

    function scrollPage(y) {
        const cur = pageStack.currentItem;
        if (cur && cur.flickable)
            cur.flickable.contentY = Math.max(0, Number(y) || 0);
    }

    function openDeepLink(req) {
        if (!req) return;
        if (req.album) {
            const it = openAlbum(String(req.album));
            if (req.highlightTrack && it && typeof it.highlightTrack === "function")
                it.highlightTrack(String(req.highlightTrack));
        }
        else if (req.artist) openArtist(String(req.artist));
        else if (req.work) openWork(String(req.work));
        else if (req.playlist) openPlaylist(String(req.playlist));
        else if (req.search) openSearch(String(req.search), "");
        else if (req.page) {
            const p = String(req.page);
            if (p === "queue") toggleQueue();
            else if (p === "lyrics") { npPage = "Lyrics"; showPage("nowplaying"); }
            else if (p === "nowplaying") { npPage = "Nowplaying"; showPage("nowplaying"); }
            else if (p === "extensions") go("settings", { section: "extensions" });
            else if (p.indexOf("settings/") === 0) go("settings", { section: p.substring(9) });
            else showPage(p);
        }
    }

    // ---------------------------------------------------------------- shell API for pages
    function artUrl(key, size, aspect) { return Roon.artUrl(key || "", size || 300, aspect || "1by1"); }
    function fmtTime(sec) { return Ui.formatTime(sec || 0); }
    function openContextMenu(kind, oid, hint, anchor) { ctxHost.openItemMenu(kind, oid, hint, anchor); }
    // Right click / long press: the menu where the pointer is (item, x, y in that item's coordinates).
    function openContextMenuAt(kind, oid, hint, item, x, y) { ctxHost.openItemMenuAt(kind, oid, hint, item, x, y); }
    function openTagPicker(target, kind, oid) { ctxHost.openTagPicker(target, kind, oid); }
    function openCreateTag() { ctxHost.openCreateTag(); }
    function openCreatePlaylist() { ctxHost.openCreatePlaylist(); }
    function openCreateSmartPlaylist(applied, page) { ctxHost.openCreateSmartPlaylist(applied, page); }
    function openCreateFolder(parentId) { ctxHost.openCreateFolder(parentId); }
    function openRenameFolder(folderId, curName) { ctxHost.openRenameFolder(folderId, curName); }
    function openEditPlaylist(oid) { ctxHost.openEditPlaylist(oid); }
    function openMovePlaylist(oid) { ctxHost.openMovePlaylist(oid); }
    function openGenreEditor(name) { ctxHost.openGenreEditor(name); }
    function confirmDeleteTag(oid, name) { ctxHost.confirmDeleteTag(oid, name); }
    function confirmDeletePlaylist(oid, title) { ctxHost.confirmDeletePlaylist(oid, title); }
    function openZones(anchor) { zoneDialogs.openZones(anchor || (playerBar.visible ? playerBar.zoneButton : null), "select"); }
    function openVolume(anchor) { zoneDialogs.openVolume(anchor || (playerBar.visible ? playerBar.volumeButton : null)); }
    function openZoneSettings() { zoneDialogs.openZoneSettings(); }
    function openSleepTimer() { zoneDialogs.openSleepTimer(); }
    function openDsp() { zoneDialogs.openDsp(); }
    function openSignalPath(anchor) { zoneDialogs.openSignalPath(anchor || (playerBar.visible ? playerBar.signalButton : null)); }
    function openDisplays() { zoneDialogs.openDisplays(); }
    function openAlerts() { alertsLoader.active = true; alertsLoader.item.open(); }
    // Roon's Add Music dialog and the add-folder dialog of Settings > Folders.
    function openAddMusic() { shell.openAddMusic(); }
    function openAddFolder() {
        go("settings", { section: "storage" });
        Qt.callLater(() => { const it = pageStack.currentItem; if (it && typeof it.openDialog === "function") it.openDialog("storage"); });
    }
    // An alert's action target is a Settings page ("settings/backups"): that category's page.
    function openSettingsTarget(target) { go("settings", { section: String(target).split("/")[1] || "" }); }
    Loader {
        id: alertsLoader
        active: false
        sourceComponent: AlertsDialog {}
    }
    // Alerts the Core raised while the window is open (the alert bar): Roon's own sentence, `text`, as loomd resolved it
    // from the message key; a toast has no title in Roon. loomd already applies Roon's repeat rules, so nothing is
    // filtered here: each (id, atMs) is shown once, an alert id that comes again with a newer time shows again.
    property var seenToasts: null
    Connections {
        target: Roon
        function onAlertsChanged() {
            const t = Roon.alerts.toasts || [];
            if (root.seenToasts === null) {
                root.seenToasts = {};
                for (const x of t) root.seenToasts[x.id + ":" + x.atMs] = true;
                return;
            }
            for (const x of t) {
                const k = x.id + ":" + x.atMs;
                if (root.seenToasts[k])
                    continue;
                root.seenToasts[k] = true;
                if (x.text && x.sticky)
                    root.showPassiveNotification(x.text, 86400000, "OK", () => {});
                else if (x.text)
                    root.showPassiveNotification(x.text);
            }
        }
    }
    function openNpCustomize() { zoneDialogs.openNpCustomize(); }
    readonly property var mainOutput: (Roon.currentZone.outputs || [])[0] || null
    function nudgeVolume(dir) { zoneDialogs.volumeKey(dir > 0 ? "up" : "down"); }   // Roon's volume step + OSD
    function toggleFullScreen() { root.visibility = root.visibility === Window.FullScreen ? Window.AutomaticVisibility : Window.FullScreen; }
    function openEditor(kind, oid) { ctxHost.openEditor(kind, oid); }
    function openSelectionMenu(kind, selection, count, hint, anchor, done) { ctxHost.openSelectionMenu(kind, selection, count, hint, anchor, done); }
    function openBarConfirm(spec, done) { ctxHost.openBarConfirm(spec, done); }
    function openMerge(kind, selection) { ctxHost.openMerge(kind, selection); }
    function openMultiEdit(kind, selection) { ctxHost.openMultiEdit(kind, selection); }
    function openIdentify(albumOid) { ctxHost.openIdentify(albumOid); }
    function openAlbumizer(args) { ctxHost.openAlbumizer(args); }
    function openHistoryEditor(selection, count, done) { ctxHost.openHistoryEditor(selection, count, done); }
    function toggleMute() { zoneDialogs.muteKey(); }
    // Ctrl+I (Roon init.broo:256-271): dialog_edit_albums, dialog_edit_performers, dialog_genre_edit, the playlist editor.
    function editOpenPage() {
        const a = current.args || {};
        if (currentPage === "album") {
            const k = Roon.album && Roon.album.oid;
            if (k) openEditor("album", k);
        } else if (currentPage === "artist") {
            const o = (Roon.artist && Roon.artist.oid) || a.oid;
            if (o) openEditor(Roon.artist && Roon.artist.isComposer ? "composer" : "artist", o);
        } else if (currentPage === "genre") {
            if (a.name) openGenreEditor(a.name);
        } else if (currentPage === "playlist") {
            if (a.oid && (!Roon.playlistInfo || Roon.playlistInfo.editable !== false)) openEditPlaylist(a.oid);
        }
    }

    Connections {
        target: Roon
        function onMessage(text) { if (text) root.showPassiveNotification(text); }
        function onFolderResolved(location, path) { root.openFolder(location, path); }
        function onPlaylistDeleted(oid) {
            if (root.currentPage === "playlist" && root.current.args && root.current.args.oid === oid)
                root.showPage("playlists");
        }
        // "Group alternate versions" (ED-067): Roon opens the grouped album's versions; a failure is its "Warning" dialog.
        function onCallResultChanged() {
            const r = Roon.callResult || ({});
            if (r.call !== "versionsGroup" || r.seq === root.versionsSeq)
                return;
            root.versionsSeq = r.seq;
            if (!r.ok) {
                groupFailed.open();
                return;
            }
            const it = root.openAlbum(r.albumKey);
            if (it && it.selectTab)
                it.selectTab("versions");
        }
    }
    property var versionsSeq: -1
    Kirigami.PromptDialog {
        id: groupFailed
        title: "Warning"
        subtitle: "Grouping duplicate albums failed."
        standardButtons: Kirigami.Dialog.Ok
    }

    // ---------------------------------------------------------------- shortcuts (Roon's, Ctrl on Linux)
    Shortcut { sequence: "Tab"; onActivated: root.toggleRail() }
    Shortcut { sequence: "Space"; onActivated: Roon.playPause() }
    Shortcut { sequence: "Ctrl+J"; onActivated: Roon.previous() }
    Shortcut { sequence: "Ctrl+K"; onActivated: Roon.next() }
    Shortcut { sequence: "Ctrl+T"; onActivated: Roon.stop() }
    Shortcut { sequence: "Ctrl+F"; onActivated: shell.openSearchPopup() }
    Shortcut { sequence: "Ctrl+E"; onActivated: root.toggleQueue() }
    Shortcut { sequence: "Ctrl+Y"; enabled: Roon.features.history; onActivated: root.showPage("history") }
    Shortcut { sequence: "Ctrl+B"; enabled: Roon.features.bookmarks; onActivated: root.addBookmark() }
    Shortcut { sequence: "Ctrl+S"; onActivated: root.toggleNowPlaying() }
    Shortcut { sequence: "Ctrl+M"; onActivated: root.toggleMute() }
    Shortcut { sequence: "Ctrl+Up"; onActivated: root.nudgeVolume(1) }
    Shortcut { sequence: "Ctrl+Down"; onActivated: root.nudgeVolume(-1) }
    // Roon: ^LEFT, ^[ and the browser back key go back; ^RIGHT, ^] and browser forward go forward (popups close first).
    // The browser keys (StandardKey.Back / Forward: Alt+Left / Alt+Right and the Back / Forward keys) are the PageRow's own
    // Shortcuts (pageStack.goBack / goForward). Registering them here too made each key ambiguous, and Qt fires neither.
    Shortcut { sequences: ["Ctrl+Left", "Ctrl+["]; onActivated: root.goBack() }
    Shortcut { sequences: ["Ctrl+Right", "Ctrl+]"]; onActivated: root.goForward() }
    Shortcut { sequences: ["Ctrl+,", StandardKey.Preferences]; onActivated: root.showPage("settings") }
    // Roon: ^ENTER toggles full screen (F11 on Windows); both work here.
    Shortcut { sequences: ["F11", "Ctrl+Return", "Ctrl+Enter", StandardKey.FullScreen]; onActivated: root.toggleFullScreen() }
    // Ctrl+/: MUSE (Roon's DSP page) for the selected zone; again goes back.
    Shortcut {
        sequence: "Ctrl+/"
        enabled: !!Roon.currentZoneId
        onActivated: root.currentPage === "muse" ? root.goBack() : root.showPage("muse")
    }
    // Hardware media keys (Roon's MEDIA* keys) on the selected zone; the volume keys nudge its volume with the feedback panel.
    Shortcut { sequences: ["Media Play", "Toggle Media Play/Pause"]; onActivated: Roon.playPause() }
    Shortcut { sequence: "Media Pause"; onActivated: { if (Roon.playing) Roon.playPause(); } }
    Shortcut { sequences: ["Media Previous", "Media Rewind"]; onActivated: Roon.previous() }
    Shortcut { sequences: ["Media Next", "Media Fast Forward"]; onActivated: Roon.next() }
    Shortcut { sequence: "Media Stop"; onActivated: Roon.stop() }
    Shortcut { sequence: "Volume Up"; onActivated: root.nudgeVolume(1) }
    Shortcut { sequence: "Volume Down"; onActivated: root.nudgeVolume(-1) }
    Shortcut { sequence: "Volume Mute"; onActivated: root.toggleMute() }
    // Ctrl+I: Roon's editor for what the page shows (album, artist or composer, genre, playlist).
    Shortcut {
        sequence: "Ctrl+I"
        enabled: (Roon.features.metadataEdit ? ["album", "artist", "genre", "playlist"] : ["playlist"]).indexOf(root.currentPage) >= 0
        onActivated: root.editOpenPage()
    }
    // Refresh exists on streaming service pages only, like Roon.
    Shortcut {
        sequences: ["F5", StandardKey.Refresh]
        enabled: root.servicePage
        onActivated: {
            const it = pageStack.currentItem;
            if (it && typeof it.refreshNow === "function")
                it.refreshNow();
            else
                Roon.refreshShelves();
        }
    }
    // Page keys (Roon's "/" filter, ^A select all, ^D select none): the open page opts in by defining
    // activateFilter() / selectAll() / selectNone(). A page with its own active SelectionBar sets
    // selectionActive so the bar's own ^A / ^D shortcuts are the only ones enabled.
    readonly property bool typing: !!activeFocusItem && (activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit)
    Shortcut {
        sequence: "/"
        enabled: !root.typing && !!pageStack.currentItem && typeof pageStack.currentItem.activateFilter === "function"
        onActivated: pageStack.currentItem.activateFilter()
    }
    Shortcut {
        sequence: "Ctrl+A"
        enabled: !root.typing && !!pageStack.currentItem && typeof pageStack.currentItem.selectAll === "function" && pageStack.currentItem.selectionActive !== true
        onActivated: pageStack.currentItem.selectAll()
    }
    Shortcut {
        sequence: "Ctrl+D"
        enabled: !root.typing && !!pageStack.currentItem && typeof pageStack.currentItem.selectNone === "function" && pageStack.currentItem.selectionActive !== true
        onActivated: pageStack.currentItem.selectNone()
    }
    // Esc and ←/→ belong to Now Playing while nothing pops up over it.
    readonly property bool npKeys: nowPlayingOpen && !yearLoader.active && !(activeFocusItem && (activeFocusItem instanceof TextInput || activeFocusItem instanceof TextEdit))
    Shortcut { sequence: "Esc"; enabled: root.npKeys; onActivated: root.closeNowPlaying() }
    Shortcut { sequence: "Left"; enabled: root.npKeys; onActivated: if (pageStack.currentItem.step) pageStack.currentItem.step(-1) }
    Shortcut { sequence: "Right"; enabled: root.npKeys; onActivated: if (pageStack.currentItem.step) pageStack.currentItem.step(1) }

    // ---------------------------------------------------------------- header: global actions
    // Appended to every page's own actions (Kirigami's header shows them right-aligned and moves
    // what doesn't fit into its overflow menu). Pages must not reassign `actions` after creation.
    function decorate(item) {
        if (!item || item.actions === undefined)
            return;
        const list = [];
        for (let i = 0; i < item.actions.length; i++) {
            if (item.actions[i] === profileAction)
                return;
            list.push(item.actions[i]);
        }
        item.actions = list.concat([shareAction, alertsAction, giftAction, notificationsAction, searchAction, bookmarkAction, profileAction]);
        // One page gutter (Kirigami.Units.largeSpacing) on every page: Kirigami's own padding is a gridUnit, so pages with
        // loose content sat further in than the lists and grids, whose rows and covers start at largeSpacing.
        if (item.padding !== undefined && !(item.flickable && item.flickable.hasOwnProperty("model")))
            item.padding = Kirigami.Units.largeSpacing;
        // Roon's top bar title scrolls the page to the top when clicked (topbar.title_scroll).
        if (item.titleDelegate !== undefined)
            item.titleDelegate = titleScrollComp;
    }
    Component {
        id: titleScrollComp
        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Layout.fillWidth: true
            Layout.maximumWidth: implicitWidth + 1
            Layout.minimumWidth: 0
            // Roon's Forward button (topbar_forward) beside Kirigami's Back: enabled while there is a page ahead.
            // (Kirigami's own ShowForwardButton style drops the page actions from the header, so it is drawn here.)
            Controls.ToolButton {
                visible: !root.compact
                icon.name: "go-next"
                text: "Forward"
                display: Controls.AbstractButton.IconOnly
                enabled: pageStack.currentIndex + 1 < pageStack.depth
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.goForward()
            }
            Kirigami.Heading {
                level: 1
                text: pageStack.currentItem ? pageStack.currentItem.title : ""
                elide: Text.ElideRight
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: { const f = pageStack.currentItem ? pageStack.currentItem.flickable : null; if (f) f.contentY = f.originY; }
                }
            }
        }
    }
    // Roon's Share button on album and artist pages (topbar.share): when the Core supports link sharing.
    Kirigami.Action {
        id: shareAction
        icon.name: "document-share"
        text: "Share"
        tooltip: "Share"
        displayHint: Kirigami.DisplayHint.IconOnly
        visible: ((!!Roon.shareSupport && Roon.shareSupport.linkSharing === true) || !Roon.features.shareCards)
                 && ((root.currentPage === "album" && !!Roon.album.oid) || (root.currentPage === "artist" && !!Roon.artist.oid && Roon.features.shareCards))
        onTriggered: ctxHost.openShare(root.currentPage, root.currentPage === "album" ? Roon.album.oid : Roon.artist.oid)
    }
    // The top bar's background work, notifications, bookmarks and profile copies exist only while the sidebar with its bottom bar
    // is not showing (Roon: $Gsmallscreen, topbar.broo:574-685; on the desktop they live in the sidebar bottom bar, home.broo:4842-4930).
    // Roon's background work icon (topbar.broo:431-466): one icon, a spinner while work runs, a red alert when a row
    // needs attention ("Alerts"), a blue check when finished work waits to be seen ("Completed"), paused exports.
    // (Written without `(Roon.x || {}).y`: Qt 6's qmlcachegen segfaults compiling that lookup in this file.)
    readonly property var bgItems: Roon.alerts.items || []
    readonly property var bgExport: Roon.exportRun || ({})
    readonly property bool bgWorking: Roon.alerts.working === true || bgExport.running === true
    readonly property bool bgCompleted: bgItems.some(a => a.complete) || bgExport.status === "Success"
    readonly property bool bgPaused: bgExport.status === "Paused"
    readonly property bool alertsWanted: (Roon.alerts.total || 0) > 0 || root.bgWorking || root.bgPaused || root.bgCompleted
    readonly property bool notificationsWanted: !!Roon.coreMessages && Roon.coreMessages.hasMessages === true
    Kirigami.Action {
        id: alertsAction
        icon.name: "dialog-warning"
        text: "Alerts"
        visible: root.compact && root.alertsWanted
        displayHint: Kirigami.DisplayHint.KeepVisible
        onTriggered: root.openAlerts()
        displayComponent: Controls.ToolButton {
            id: alertButton
            readonly property int attention: Roon.alerts.count || 0
            icon.name: attention > 0 ? "dialog-warning" : root.bgPaused ? "media-playback-pause" : root.bgWorking ? "" : root.bgCompleted ? "dialog-ok" : "dialog-information"
            icon.color: attention > 0 ? Kirigami.Theme.negativeTextColor : root.bgCompleted && !root.bgWorking ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
            text: "Alerts"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: attention > 0 ? "Alerts" : root.bgWorking ? "Background work" : root.bgCompleted ? "Completed" : "Background work"
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.openAlerts()
            Controls.BusyIndicator {
                anchors.fill: parent
                padding: 2
                visible: alertButton.attention === 0 && root.bgWorking && !root.bgPaused
                running: visible
            }
            Rectangle {
                visible: alertButton.attention > 0
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 2
                width: Math.max(height, badgeText.implicitWidth + 6)
                height: Kirigami.Units.gridUnit * 0.9
                radius: height / 2
                color: Kirigami.Theme.negativeTextColor
                Controls.Label {
                    id: badgeText
                    anchors.centerIn: parent
                    text: alertButton.attention
                    color: "white"
                    font.pixelSize: parent.height * 0.7
                    font.weight: Font.Bold
                }
            }
        }
    }
    // Year On Record (Roon's gift button in the top bar): there while the Core offers the year's recap. Beside the bell, so in the
    // sidebar's bottom bar on a wide window; a phone has it in the top bar and in the sidebar.
    readonly property bool yearWanted: !Roon.arcMode && Roon.features.yearOnRecord === true && !!Roon.libraryStatus && Roon.libraryStatus.yearOnRecord === true
    function openYear() { yearLoader.active = true; yearLoader.item.start(); }
    Loader {
        id: yearLoader
        active: false
        sourceComponent: YearStory { onClosed: Qt.callLater(() => { yearLoader.active = false; }) }
    }
    Kirigami.Action {
        id: giftAction
        icon.name: "loom-gift-symbolic"
        text: "Your Year On Record"
        tooltip: text
        visible: root.compact && root.yearWanted
        displayHint: Kirigami.DisplayHint.KeepVisible | Kirigami.DisplayHint.IconOnly
        onTriggered: root.openYear()
    }
    // Roon's notifications bell (topbar.notifications): shown when the Core has notification messages, a dot while one is unread.
    Kirigami.Action {
        id: notificationsAction
        icon.name: "notifications"
        text: "Notifications"
        visible: root.compact && root.notificationsWanted
        displayHint: Kirigami.DisplayHint.KeepVisible
        onTriggered: shell.openNotifications(null)
        displayComponent: Controls.ToolButton {
            id: bellButton
            icon.name: "notifications"
            text: "Notifications"
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: shell.openNotifications(bellButton)
            Rectangle {
                visible: !!Roon.coreMessages && Roon.coreMessages.unread === true
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 4
                width: Kirigami.Units.smallSpacing * 2
                height: width
                radius: width / 2
                color: Kirigami.Theme.highlightColor
            }
        }
    }
    Kirigami.Action {
        id: searchAction
        icon.name: "edit-find"
        text: "Search"
        visible: !root.compact && root.currentPage !== "search"
        displayHint: Kirigami.DisplayHint.IconOnly
        tooltip: "Search (Ctrl+F)"
        onTriggered: shell.openSearchPopup()
    }
    Kirigami.Action {
        id: bookmarkAction
        icon.name: "bookmarks"
        text: "Bookmarks"
        tooltip: "Bookmarks (Ctrl+B)"
        visible: root.compact && Roon.features.bookmarks
        onTriggered: bookmarksMenu.popup()
        displayComponent: Controls.ToolButton {
            id: bmButton
            icon.name: "bookmarks"
            text: "Bookmarks"
            display: Controls.AbstractButton.IconOnly
            down: bookmarksMenu.visible
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: "Bookmarks (Ctrl+B)"
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: bookmarksMenu.popup(bmButton, 0, bmButton.height)
        }
    }
    readonly property var me: (Roon.profiles || []).find(p => p.id === Roon.profileId) || null
    Kirigami.Action {
        id: profileAction
        icon.name: "user"
        text: root.me ? root.me.name : "Profile"
        visible: root.compact
        displayHint: Kirigami.DisplayHint.KeepVisible
        onTriggered: profileMenu.popup()
        displayComponent: Controls.ToolButton {
            id: avatarButton
            text: root.me ? root.me.name : "Profile"
            display: Controls.AbstractButton.IconOnly
            down: profileMenu.visible
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            contentItem: Item {
                implicitWidth: Kirigami.Units.iconSizes.smallMedium + 4
                implicitHeight: implicitWidth
                PersonAvatar {
                    anchors.centerIn: parent
                    width: parent.implicitWidth
                    height: width
                    name: root.me ? root.me.name : ""
                    imageKey: root.me ? root.me.image || "" : ""
                    requestSize: 64
                }
            }
            onClicked: profileMenu.popup(avatarButton, avatarButton.width - profileMenu.width, avatarButton.height)
        }
    }
    // Roon's bookmarks: Add bookmark…, the saved ones, Manage bookmarks…
    SheetMenu {
        id: bookmarksMenu
        Controls.MenuItem { visible: Roon.features.bookmarks; height: visible ? implicitHeight : 0; text: "Add bookmark…"; icon.name: "bookmark-new"; onTriggered: root.addBookmark() }
        Controls.MenuSeparator { visible: shell.bookmarkItems.length > 0 }
        Instantiator {
            model: shell.bookmarkItems
            delegate: Controls.MenuItem {
                required property var modelData
                text: modelData.name || "Bookmark"
                icon.name: "bookmarks"
                onTriggered: root.openBookmark(modelData)
            }
            onObjectAdded: (index, object) => bookmarksMenu.insertItem(index + 2, object)
            onObjectRemoved: (index, object) => bookmarksMenu.removeItem(object)
        }
        Controls.MenuSeparator { visible: shell.bookmarkItems.length > 0 }
        Controls.MenuItem { visible: Roon.features.bookmarks; height: visible ? implicitHeight : 0; text: "Manage bookmarks…"; icon.name: "bookmarks-organize"; onTriggered: shell.openManageBookmarks() }
    }
    // Roon's profile popup: every profile (the current one checked; click another to switch), Settings.
    SheetMenu {
        id: profileMenu
        Instantiator {
            model: Roon.profiles || []
            delegate: Controls.MenuItem {
                required property var modelData
                text: modelData.name || ""
                checkable: true
                checked: modelData.id === Roon.profileId
                onTriggered: if (modelData.id !== Roon.profileId) Roon.chooseProfile(modelData.id)
            }
            onObjectAdded: (index, object) => profileMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => profileMenu.removeItem(object)
        }
        Controls.MenuSeparator { visible: Roon.features.profileEdit; height: visible ? implicitHeight : 0 }
        // Roon's "Manage profiles" link: Settings, its Profiles page (Loom's "Roon Core" category holds the profiles).
        Controls.MenuItem { visible: Roon.features.profileEdit; height: visible ? implicitHeight : 0; text: "Manage profiles"; icon.name: "system-users"; onTriggered: root.go("settings", { section: "core" }) }
    }
    // The app menu (sidebar header, Roon's host menu init.broo:338-348): bookmarks, Settings, Keyboard shortcuts, "About"
    // (Settings, About), "Help" (Roon's help pages), About Loom.
    SheetMenu {
        id: appMenu
        Controls.MenuItem { visible: Roon.features.bookmarks; height: visible ? implicitHeight : 0; text: "Add bookmark…"; icon.name: "bookmark-new"; onTriggered: root.addBookmark() }
        Controls.MenuItem { visible: Roon.features.bookmarks; height: visible ? implicitHeight : 0; text: "Manage bookmarks…"; icon.name: "bookmarks-organize"; onTriggered: shell.openManageBookmarks() }
        Controls.MenuSeparator { visible: Roon.features.bookmarks; height: visible ? implicitHeight : 0 }
        Controls.MenuItem { text: "Settings"; icon.name: "configure"; onTriggered: { if (root.compact) drawer.close(); root.showPage("settings"); } }
        Controls.MenuItem { text: "Keyboard shortcuts"; icon.name: "input-keyboard"; onTriggered: shortcutsDialog.open() }
        Controls.MenuSeparator {}
        Controls.MenuItem { text: "About"; icon.name: "help-about"; onTriggered: { if (root.compact) drawer.close(); root.go("settings", { section: "about" }); } }
        Controls.MenuItem { text: "About " + root.appName; icon.source: "qrc:/loom/icons/codes.noa.Loom.svg"; onTriggered: { if (root.compact) drawer.close(); root.showPage("about"); } }
    }
    // Roon's sidebar "More" menu (sidebar_context_menu, home.broo:4644-4670): "Enter full screen" / "Exit full screen"
    // (Community, Support and Roon Store are Roon identity: not offered). Closes the sidebar on a phone.
    SheetMenu {
        id: moreMenu
        Controls.MenuItem {
            text: root.visibility === Window.FullScreen ? "Exit full screen" : "Enter full screen"
            icon.name: root.visibility === Window.FullScreen ? "view-restore" : "view-fullscreen"
            onTriggered: { if (root.compact) drawer.close(); root.toggleFullScreen(); }
        }
    }

    // ---------------------------------------------------------------- sidebar
    globalDrawer: Kirigami.OverlayDrawer {
        id: drawer
        edge: Qt.LeftEdge
        modal: root.compact
        drawerOpen: !root.compact
        handleVisible: false
        width: root.compact ? Math.min(Kirigami.Units.gridUnit * 17, root.width * 0.85)
             : root.railExpanded ? Kirigami.Units.gridUnit * 13 : Kirigami.Units.gridUnit * 3 + Kirigami.Units.smallSpacing
        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0
        Behavior on width { enabled: !root.compact; NumberAnimation { duration: Kirigami.Units.shortDuration; easing.type: Easing.OutCubic } }
        readonly property bool collapsed: !root.compact && !root.railExpanded
        onCompactChanged: drawerOpen = !compact
        readonly property bool compact: root.compact

        contentItem: ColumnLayout {
            spacing: 0
            Controls.ToolBar {
                Layout.fillWidth: true
                Layout.preferredHeight: pageStack.globalToolBar.preferredHeight
                position: Controls.ToolBar.Header
                leftPadding: Kirigami.Units.smallSpacing
                rightPadding: Kirigami.Units.smallSpacing
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Image {
                        visible: !drawer.collapsed
                        Layout.leftMargin: Kirigami.Units.smallSpacing
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        source: "qrc:/loom/icons/codes.noa.Loom.svg"
                        sourceSize: Qt.size(48, 48)
                    }
                    Kirigami.Heading {
                        visible: !drawer.collapsed
                        Layout.fillWidth: true
                        level: 2
                        text: root.appName
                        // Roon's sidebar header (home.sidebar_scroll_top): scrolls the sidebar to the top; on Home it goes home.
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                navScroll.contentItem.contentY = 0;
                                if (root.currentPage === "home") root.showPage("home");
                            }
                        }
                    }
                    Item { visible: drawer.collapsed; Layout.fillWidth: true }
                    Controls.ToolButton {
                        id: appMenuButton
                        visible: !drawer.collapsed
                        icon.name: "application-menu"
                        text: "Menu"
                        display: Controls.AbstractButton.IconOnly
                        down: appMenu.visible
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: appMenu.popup(appMenuButton, 0, appMenuButton.height)
                    }
                    Controls.ToolButton {
                        visible: !root.compact
                        icon.name: drawer.collapsed ? "sidebar-expand-left" : "sidebar-collapse-left"
                        text: drawer.collapsed ? "Expand sidebar" : "Collapse sidebar"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text + " (Tab)"
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: root.toggleRail()
                    }
                    Item { visible: drawer.collapsed; Layout.fillWidth: true }
                }
            }

            Controls.ScrollView {
                id: navScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: availableWidth
                Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
                // Only while scrolling or hovered, like a touch scrollbar: no permanent chrome.
                Controls.ScrollBar.vertical.opacity: Controls.ScrollBar.vertical.active || Controls.ScrollBar.vertical.hovered ? 1 : 0
                // ...and drawn over the rows: the desktop style reserved its width while hidden, so every sidebar row and
                // section rule ended 18 px short of the right edge (12 px left margin, 31 px right).
                rightPadding: 0

                ColumnLayout {
                    width: navScroll.availableWidth
                    spacing: 0

                    NavItem { pageId: "search"; label: "Search"; iconName: "edit-find"; onTriggered: root.openSearch("", "") }
                    Section { text: "Browse" }
                    NavItem { pageId: "home"; label: "Home"; iconName: "go-home" }
                    NavItem { pageId: "genres"; label: "Genres"; iconName: "view-media-genre" }
                    Repeater {
                        model: Roon.services || []
                        delegate: NavItem {
                            required property var modelData
                            pageId: "service:" + modelData.id
                            label: modelData.name
                            iconName: "internet-services"
                        }
                    }
                    NavItem { pageId: "liveradio"; label: "Live Radio"; iconName: "radio" }
                    NavItem { pageId: "listenlater"; label: "Listen Later"; iconName: "chronometer" }
                    NavItem { pageId: "tags"; label: "Tags"; iconName: "tag"; activeAlso: ["tag"] }
                    NavItem { visible: Roon.features.history; pageId: "history"; label: "History"; iconName: "view-history" }
                    NavItem { visible: root.compact && root.yearWanted; label: "Your Year On Record"; iconName: "loom-gift-symbolic"; opensPage: false; onTriggered: root.openYear() }
                    Section { text: "My Library" }
                    NavItem { pageId: "albums"; label: "Albums"; iconName: "media-optical-audio" }
                    NavItem { pageId: "artists"; label: "Artists"; iconName: "view-media-artist" }
                    NavItem { pageId: "tracks"; label: "Tracks"; iconName: "view-media-track" }
                    NavItem { pageId: "composers"; label: "Composers"; iconName: "user-identity" }
                    NavItem { pageId: "compositions"; label: "Compositions"; iconName: "folder-music" }
                    NavItem { pageId: "myliveradio"; label: "My Live Radio"; iconName: "network-wireless" }
                    NavItem { pageId: "folders"; label: "Folders"; iconName: "folder"; activeAlso: ["folder"] }
                    NavItem { visible: Roon.features.arcOffline; pageId: "downloads"; label: "Downloads"; iconName: "folder-download"; activeAlso: ["smartdownloads"] }

                    // Roon's "Playlists ›" header: the label opens My Playlists, + is the New menu,
                    // the sort button the rail list's own sort (Roon keeps it apart from the page's).
                    NavItem {
                        visible: drawer.collapsed || !Roon.playlistsInRail
                        pageId: "playlists"
                        label: "Playlists"
                        iconName: "view-media-playlist"
                        activeAlso: ["playlist"]
                    }
                    Kirigami.ListSectionHeader {
                        id: plHeader
                        leftPadding: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing
                        visible: !drawer.collapsed && Roon.playlistsInRail
                        Layout.fillWidth: true
                        text: "Playlists"
                        onClicked: root.showPage("playlists")
                        Controls.ToolButton {
                            id: plAdd
                            icon.width: Kirigami.Units.iconSizes.smallMedium
                            icon.height: Kirigami.Units.iconSizes.smallMedium
                            implicitHeight: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.smallSpacing
                            implicitWidth: implicitHeight
                            icon.name: "list-add"
                            text: "New"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: plAddMenu.popup(plAdd, 0, plAdd.height)
                            SheetMenu {
                                id: plAddMenu
                                Controls.MenuItem { text: "New Playlist"; icon.name: "list-add"; onTriggered: root.openCreatePlaylist() }
                                Controls.MenuItem { visible: Roon.features.smartPlaylists; height: visible ? implicitHeight : 0; text: "New Smart Playlist"; icon.name: "view-media-playlist"; onTriggered: root.openCreateSmartPlaylist() }
                            }
                        }
                        Controls.ToolButton {
                            id: plSort
                            icon.width: Kirigami.Units.iconSizes.smallMedium
                            icon.height: Kirigami.Units.iconSizes.smallMedium
                            implicitHeight: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.smallSpacing
                            implicitWidth: implicitHeight
                            readonly property var sort: Roon.railPlaylistsSort || ({})
                            icon.name: sort.ascending ? "view-sort-ascending" : "view-sort-descending"
                            text: "Sort"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: plSortMenu.popup(plSort, 0, plSort.height)
                            SheetMenu {
                                id: plSortMenu
                                Controls.MenuItem { text: "Sort by"; enabled: false }
                                Repeater {
                                    model: [{ k: "name", t: "Name" }, { k: "tracks", t: "Track count" }, { k: "length", t: "Length" }, { k: "modified", t: "Date modified" }]
                                    delegate: Controls.MenuItem {
                                        required property var modelData
                                        readonly property bool isCurrent: plSort.sort.key === modelData.k
                                        text: modelData.t
                                        checkable: true
                                        checked: isCurrent
                                        icon.name: isCurrent ? (plSort.sort.ascending ? "view-sort-ascending" : "view-sort-descending") : ""
                                        onTriggered: Roon.sortPlaylists("rail", modelData.k)
                                    }
                                }
                            }
                        }
                    }
                    Repeater {
                        model: !drawer.collapsed && Roon.playlistsInRail ? Roon.railPlaylists : null
                        delegate: Controls.ItemDelegate {
                            required property var model
                            Layout.fillWidth: true
                            icon.name: model.smart ? "view-media-playlist-symbolic" : "view-media-playlist"
                            text: model.title || ""
                            highlighted: root.currentPage === "playlist" && root.current.args && root.current.args.oid === model.oid
                            onClicked: {
                                if (model.oid) root.openPlaylist(model.oid);
                                if (root.compact) drawer.close();
                            }
                        }
                    }
                    Item { Layout.preferredHeight: Kirigami.Units.largeSpacing }
                }
            }
            // Roon's sidebar bottom bar (home.broo:4842-4930): forward, background work, notifications, bookmarks,
            // settings, the profile avatar and "More". On compact phones these live in the top bar instead.
            Kirigami.Separator { Layout.fillWidth: true; visible: !root.compact }
            Flow {
                id: sideBar
                visible: !root.compact
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.smallSpacing
                spacing: 0
                SideButton {
                    icon.name: "go-next"
                    text: "Forward"
                    enabled: pageStack.currentIndex + 1 < pageStack.depth
                    onClicked: root.goForward()
                }
                SideButton {
                    visible: root.alertsWanted
                    icon.name: (Roon.alerts.count || 0) > 0 ? "dialog-warning" : root.bgCompleted && !root.bgWorking ? "dialog-ok" : "view-refresh"
                    icon.color: (Roon.alerts.count || 0) > 0 ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                    text: (Roon.alerts.count || 0) > 0 ? "Alerts" : root.bgCompleted && !root.bgWorking ? "Completed" : "Background work"
                    onClicked: root.openAlerts()
                }
                SideButton {
                    visible: root.yearWanted
                    icon.name: "loom-gift-symbolic"
                    text: "Your Year On Record"
                    onClicked: root.openYear()
                }
                SideButton {
                    id: sideBell
                    visible: root.notificationsWanted
                    icon.name: "notifications"
                    text: "Notifications"
                    onClicked: shell.openNotifications(sideBell)
                }
                SideButton {
                    id: sideBookmarks
                    visible: Roon.features.bookmarks
                    icon.name: "bookmarks"
                    text: "Bookmarks"
                    onClicked: bookmarksMenu.popup(sideBookmarks, 0, -bookmarksMenu.implicitHeight)
                }
                SideButton {
                    icon.name: "configure"
                    text: "Settings"
                    onClicked: { if (root.compact) drawer.close(); root.showPage("settings"); }
                }
                SideButton {
                    id: sideProfile
                    text: root.me ? root.me.name : "Profile"
                    onClicked: profileMenu.popup(sideProfile, 0, -profileMenu.implicitHeight)
                    contentItem: Item {
                        implicitWidth: Kirigami.Units.iconSizes.smallMedium
                        implicitHeight: implicitWidth
                        PersonAvatar {
                            anchors.fill: parent
                            name: root.me ? root.me.name : ""
                            imageKey: root.me ? root.me.image || "" : ""
                            requestSize: 64
                        }
                    }
                }
                SideButton {
                    id: sideMore
                    icon.name: "overflow-menu"
                    text: "More"
                    onClicked: moreMenu.popup(sideMore, 0, -moreMenu.implicitHeight)
                }
            }
        }
    }
    component SideButton: Controls.ToolButton {
        display: Controls.AbstractButton.IconOnly
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    }
    // Roon's sidebar keys (home.broo:4725-4736): while the sidebar has the keyboard (a phone's open drawer, or focus in
    // the sidebar), 1 to 9, 0 and - open its entries in order and close a phone's drawer.
    readonly property var sidebarKeyPages: ["home", "genres"].concat((Roon.services || []).map(s => "service:" + s.id))
        .concat(["liveradio", "listenlater", "tags"], Roon.features.history ? ["history"] : [], ["albums", "artists", "tracks", "composers", "compositions"])
    readonly property bool sidebarKeys: (root.compact && drawer.drawerOpen) || (!!activeFocusItem && drawer.contentItem && isChildOf(activeFocusItem, drawer.contentItem))
    function isChildOf(item, ancestor) {
        for (let p = item; p; p = p.parent)
            if (p === ancestor)
                return true;
        return false;
    }
    function sidebarKey(n) {
        const pg = sidebarKeyPages[n];
        if (!pg)
            return;
        if (root.compact)
            drawer.close();
        root.showPage(pg);
    }
    Repeater {
        model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-"]
        delegate: Item {
            required property string modelData
            required property int index
            Shortcut { sequence: modelData; enabled: root.sidebarKeys; onActivated: root.sidebarKey(index) }
        }
    }


    component Section: Kirigami.ListSectionHeader {
        // The label starts where the rows' icons do (the row's own padding plus the highlight's inset).
        leftPadding: Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing
        visible: !drawer.collapsed
        Layout.fillWidth: true
    }
    component NavItem: Controls.ItemDelegate {
        id: navItem
        property string pageId
        property string label
        property string iconName
        property var activeAlso: []
        property bool opensPage: true
        signal triggered
        Layout.fillWidth: true
        text: label
        icon.name: iconName
        display: drawer.collapsed ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
        highlighted: root.currentPage === pageId || activeAlso.indexOf(root.currentPage) >= 0
        Controls.ToolTip.visible: ClientOptions.tooltips && (drawer.collapsed && hovered)
        Controls.ToolTip.text: label
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: {
            navItem.triggered();
            if (opensPage && pageId !== "search")
                root.showPage(pageId);
            if (root.compact)
                drawer.close();
        }
    }

    // ---------------------------------------------------------------- queue (right drawer, desktop)
    contextDrawer: Kirigami.OverlayDrawer {
        id: queueDrawer
        edge: Qt.RightEdge
        modal: false
        enabled: !root.compact
        handleVisible: false
        // Not a property binding: Kirigami's OverlayDrawer assigns drawerOpen itself (onVisibleChanged: drawerOpen = visible),
        // which drops a binding the first time the drawer shows, so closing the pane left the drawer open with an empty
        // queue (issue #4). A Binding element sets it again whenever queueOpen changes.
        onDrawerOpenChanged: if (!drawerOpen && root.queueOpen && !root.compact) root.queueOpen = false
        width: Math.max(Kirigami.Units.gridUnit * 20, Math.min(Kirigami.Units.gridUnit * 25, root.width * 0.32))
        leftPadding: 0
        rightPadding: 0
        topPadding: 0
        bottomPadding: 0
        // Built only while the drawer is open. A closed drawer's queue (tab buttons, list, radio panel) is invisible
        // but alive, and a Breeze TabButton whose opacity animator starts while it is hidden never finishes, which
        // keeps the window rendering a frame per vsync on a static page (the 5% idle CPU of round 2b).
        Binding on drawerOpen {
            value: root.queueOpen && !root.compact
            restoreMode: Binding.RestoreNone
        }
        contentItem: Loader {
            active: root.queueOpen && !root.compact
            sourceComponent: QueuePane {
                tab: root.sideTab
                onTabChanged: root.sideTab = tab
                onClose: root.queueOpen = false
            }
        }
    }

    ContextMenuSheet { id: ctxHost }
    // Group A shell surfaces: toasts, alert bar, notifications, message hero, connection screens, import, search popup.
    ShellOverlays { id: shell; window: root }
    ZoneControlDialogs { id: zoneDialogs; compact: root.compact; barsHeight: footerWrap.height }

    // ---------------------------------------------------------------- Core not found
    // Roon's connection windows (choose a server, waiting, version mismatch, library states) are the shell's
    // ConnectionScreen; "Need help finding your Roon Server?" (manual IP / hostname) is this dialog.
    NeedHelpDialog { id: coreDialog }

    // ---------------------------------------------------------------- footer
    // Kirigami shifts the footer, or (KF 6.12/6.13) the item around it, by the docked sidebar's width; the bars span the whole window.
    footer: Item {
        id: footerWrap
        implicitHeight: footerCol.implicitHeight
        height: implicitHeight
    ColumnLayout {
        id: footerCol
        x: -(footerWrap.x + (footerWrap.parent ? footerWrap.parent.x : 0))
        width: root.width
        spacing: 0
        RadioAlerts { Layout.fillWidth: true }   // "Coming up in n seconds", "Skipped ... Tell us why:" and the other Roon Radio notices
        PlayerBar {
            id: playerBar
            Layout.fillWidth: true
            visible: !root.compact
            queueOpen: root.queueOpen && root.sideTab === "queue"
            lyricsOpen: (root.queueOpen && root.sideTab === "lyrics") || (root.nowPlayingOpen && !!pageStack.currentItem && pageStack.currentItem.current === "Lyrics")
            onOpenNowPlaying: root.toggleNowPlaying()
            onToggleQueue: root.toggleQueue()
            onToggleLyrics: root.toggleLyrics()
            onOpenZones: zoneDialogs.openZones(playerBar.zoneButton, "select")
            onOpenVolume: zoneDialogs.openVolume(playerBar.volumeButton)
            onOpenSignalPath: zoneDialogs.openSignalPath(playerBar.signalButton)
            onOpenZoneMenu: zoneDialogs.openZoneMenu(playerBar.zoneButton)
        }
        MiniPlayer {
            Layout.fillWidth: true
            visible: root.compact && !root.nowPlayingOpen
            onOpenNowPlaying: { root.npPage = "Nowplaying"; root.showPage("nowplaying"); }
            onOpenZones: anchor => zoneDialogs.openZones(anchor, "select")
            onOpenVolume: anchor => zoneDialogs.openVolume(anchor)
        }
        Kirigami.NavigationTabBar {
            Layout.fillWidth: true
            visible: root.compact
            readonly property var service: (Roon.services || [])[0] || null
            actions: [
                Kirigami.Action {
                    text: "Home"
                    icon.name: "go-home"
                    checked: root.currentPage === "home"
                    onTriggered: root.showPage("home")
                },
                Kirigami.Action {
                    text: "Library"
                    icon.name: "media-optical-audio"
                    checked: ["albums", "artists", "tracks", "composers", "compositions", "folders"].indexOf(root.currentPage) >= 0
                    onTriggered: root.showPage("albums")
                },
                Kirigami.Action {
                    text: "Search"
                    icon.name: "edit-find"
                    checked: root.currentPage === "search"
                    onTriggered: root.openSearch("", "")
                },
                Kirigami.Action {
                    readonly property var service: (Roon.services || [])[0] || null
                    text: service ? service.name : "Browse"
                    icon.name: service ? "internet-services" : "view-media-genre"
                    checked: service ? root.servicePage : root.currentPage === "genres"
                    onTriggered: service ? root.openService(service.id) : root.showPage("genres")
                },
                Kirigami.Action {
                    text: "More"
                    icon.name: "application-menu"
                    checked: drawer.drawerOpen
                    onTriggered: drawer.open()
                }
            ]
        }
    }
    }

    // ---------------------------------------------------------------- scroll to top
    // A child of the page stack, so it sits at the pages' bottom-right corner (above the footer
    // bars) by anchoring alone, whatever the drawers, the footer or the window size do.
    ScrollToTop {
        parent: pageStack
        z: 100
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Kirigami.Units.gridUnit
        visible: shown && !(root.compact && drawer.drawerOpen)
        flickable: pageStack.currentItem && pageStack.currentItem.flickable ? pageStack.currentItem.flickable : null
    }

    // Only the open page is drawn: the ones behind it stay in the stack (Back keeps their place) but their
    // content, header, footer and Kirigami header row are hidden, so their hundreds of items are not walked on every frame (and their
    // BusyIndicators, selection-bar shortcuts and the like stay off). The two pages before the open one and the one after it
    // stay visible: Kirigami's ColumnView lays out visible columns only, and with no column before the open page contentX
    // stayed 0 and Kirigami's Back button (enabled by contentX > 0) was dead (issues #3, #7). Two, so that after a Back the
    // page slid to still has one before it and the button stays lit until the layout catches up.
    // A page shows while its column is in the viewport, so a page sliding in or out (push, Back, a finger's swipe) is
    // never blank. Pages further away leave the layout (visible: false): every column in it is moved and resized with the
    // view, and Qt walks all of a moved column's items (hidden ones too), so with ten pages in the layout the queue pane's
    // slide or a window resize stalled for 250-350 ms a frame. Columns join or leave only while nothing slides (a column
    // added or taken away on the left shifts the rest, and ColumnView keeps the open page in place once it has settled).
    // Page-level timers and shortcuts follow Kirigami's isCurrentPage. The hiding goes through Binding elements
    // (restoreMode RestoreBindingOrValue), so a page's own visible bindings (a header shown only with a selection) come
    // back as they were.
    component PageHider: QtObject {
        required property Item page
        required property Item stack   // the PageRow
        property bool inLayout: true   // a column of the ColumnView (false: out of its layout, like any invisible item)
        // Shown while it is the open page or its column is in the viewport (a binding: a column that has just joined the
        // layout gets its place in ColumnView's next layout pass).
        readonly property Item view: stack ? stack.columnView : null
        readonly property bool hidden: !!page && !!view && page !== stack.currentItem
            && !(inLayout && page.x < view.contentX + view.width && page.x + page.width > view.contentX)
        // `when` tests the same items `target` names (Binding.target itself has no notify signal: Qt 6.8 warns and never
        // re-evaluates a `when` that reads it). The content, header and footer Bindings engage only while the page itself
        // is visible: a Binding keeps the value it found to restore it later, and reading `visible` under an invisible
        // page gives false, which would then hide the part for good.
        readonly property Item contentPart: page ? page.contentItem : null
        readonly property Item headerPart: page ? page.header : null
        readonly property Item footerPart: page ? page.footer : null
        readonly property Item toolBarPart: page && page.globalToolBarItem ? page.globalToolBarItem : null
        readonly property bool hiding: hidden && inLayout && !!page && page.visible
        readonly property list<QtObject> bindings: [
            Binding { target: contentPart; property: "visible"; value: false; when: hiding && !!contentPart; restoreMode: Binding.RestoreBindingOrValue },
            Binding { target: headerPart; property: "visible"; value: false; when: hiding && !!headerPart; restoreMode: Binding.RestoreBindingOrValue },
            Binding { target: footerPart; property: "visible"; value: false; when: hiding && !!footerPart; restoreMode: Binding.RestoreBindingOrValue },
            // Kirigami's own header row for the page (title, actions, Back): a Loader item, made again each time the page
            // turns visible, with no visible binding of its own, so it simply follows `hidden`.
            Binding { target: toolBarPart; property: "visible"; value: !hidden; when: !!toolBarPart; restoreMode: Binding.RestoreNone },
            Binding { target: page; property: "visible"; value: false; when: !inLayout && !!page; restoreMode: Binding.RestoreBindingOrValue }
        ]
    }
    Component { id: pageHiderComp; PageHider {} }
    property var pageHiders: []
    function syncPageVisibility() {
        const cv = pageStack.columnView;
        if (!cv)
            return;
        const ci = pageStack.currentIndex, settled = !cv.moving && !cv.dragging && !pageSettle.running;
        const hiders = root.pageHiders.filter(h => !!h && !!h.page);
        let added = false;
        for (let i = 0; i < pageStack.depth; i++) {
            const pg = pageStack.get(i);
            if (!pg)
                continue;
            let h = hiders.find(x => x.page === pg);
            if (!h) {
                h = pageHiderComp.createObject(pg, { page: pg, stack: pageStack });   // a child of the page: it goes with the page
                hiders.push(h);
                added = true;
            }
            if (settled)
                h.inLayout = i >= ci - 2 && i <= ci + 1;
            else if (pg === pageStack.currentItem)
                h.inLayout = true;
        }
        if (added || hiders.length !== root.pageHiders.length)
            root.pageHiders = hiders;
        if (settled)
            anchorCurrentPage();
    }
    // Keeps the open page in view when columns join or leave on its left (ColumnView leaves contentX where it was).
    function anchorCurrentPage() {
        const cv = pageStack.columnView, cur = pageStack.currentItem;
        if (cv && cur && !cv.moving && !cv.dragging && !pageSettle.running && Math.abs(cv.contentX - cur.x) > 0.5)
            cv.contentX = cur.x;
    }
    // A page change: ColumnView slides to the new page (moving turns true a moment later, or never when there is
    // nothing to slide). The layout changes once the slide has had its time.
    Timer {
        id: pageSettle
        interval: (pageStack.columnView ? pageStack.columnView.scrollDuration : Kirigami.Units.longDuration) + 50
        onTriggered: root.syncPageVisibility()
    }
    Connections {
        target: pageStack.currentItem
        function onXChanged() { root.anchorCurrentPage(); }
    }
    Connections {
        target: pageStack.columnView
        function onMovingChanged() { root.syncPageVisibility(); }
        function onDraggingChanged() { root.syncPageVisibility(); }
    }

    pageStack.initialPage: homeComp.createObject(pageStack)
    pageStack.columnView.columnResizeMode: Kirigami.ColumnView.SingleColumn
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.globalToolBar.canContainHandles: true
    // Back here; Forward sits in each page's title row (titleScrollComp).
    pageStack.globalToolBar.showNavigationButtons: Kirigami.ApplicationHeaderStyle.ShowBackButton
    Connections {
        target: pageStack
        function onCurrentItemChanged() {
            root.decorate(pageStack.currentItem);
            pageSettle.restart();
            root.syncPageVisibility();
        }
    }

    Component { id: homeComp; HomePage {} }
    Component { id: albumsComp; AlbumsPage {} }
    Component { id: albumComp; AlbumPage {} }
    Component { id: genreItemsComp; GenreItemsPage {} }
    Component { id: artistsComp; ArtistsPage { composersMode: false } }
    Component { id: composersComp; ArtistsPage { composersMode: true } }
    Component { id: artistComp; ArtistPage {} }
    Component { id: artistViewAllComp; ArtistViewAllPage {} }
    Component { id: workComp; WorkPage {} }
    Component { id: genreComp; GenrePage {} }
    Component { id: tagComp; TagPage {} }
    Component { id: tracksComp; TracksPage {} }
    Component { id: compositionsComp; CompositionsPage {} }
    Component { id: genresComp; GenresPage {} }
    Component { id: serviceComp; ServicePage {} }
    Component { id: serviceMoreComp; ServiceMorePage {} }
    Component { id: serviceGenreComp; ServiceGenrePage {} }
    Component { id: liveRadioComp; LiveRadioPage {} }
    Component { id: myLiveRadioComp; MyLiveRadioPage {} }
    Component { id: listenLaterComp; ListenLaterPage {} }
    Component { id: tagsComp; TagsPage {} }
    Component { id: historyComp; HistoryPage {} }
    Component { id: foldersComp; FoldersPage {} }
    Component { id: folderComp; FolderPage {} }
    Component { id: playlistsComp; PlaylistsPage {} }
    Component { id: playlistComp; PlaylistPage {} }
    Component { id: mixComp; MixPage {} }
    Component { id: searchComp; SearchPage {} }
    Component { id: nowPlayingComp; NowPlayingPage {} }
    Component { id: settingsComp; SettingsPage {} }
    Component { id: aboutComp; AboutLoomPage {} }
    Component { id: museComp; MusePage {} }
    Component { id: arcMuseComp; ArcMusePage {} }
    Component { id: arcMuseDetailComp; ArcMuseDetailPage {} }
    Component { id: arcMusePresetsComp; ArcMusePresetsPage {} }
    Component { id: arcDownloadsComp; DownloadsPage {} }
    Component { id: arcSmartDownloadsComp; SmartDownloadsPage {} }
    Component { id: homeMoreComp; HomeMorePage {} }
    Component { id: discoverComp; DiscoverPage {} }
    Component { id: dailyPicksComp; DailyPicksPage {} }
    Component { id: exploreGenreComp; ExploreGenrePage {} }
    Component { id: stationComp; StationPage {} }
    Component { id: radioStationsComp; RadioStationsPage {} }
    Component { id: nugsReleasesComp; NugsReleasesPage {} }
    Component { id: nugsYearComp; NugsArtistsByYearPage {} }
    Component { id: nugsTracksComp; NugsTracksPage {} }
    Component { id: nugsSearchComp; NugsSearchAllPage {} }
}
