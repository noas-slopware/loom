import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Every item menu (right click, long press, ⋯), drawn from what loomd built: `trackMenu.menu` is Roon's own
// add menu for the item, its header with the heart, the three quick tiles and the flat entry list in Roon's order,
// labels verbatim (docs/ipc-protocol.md "Item menus"). This file only maps each entry's id to what it does:
// a `call` goes out as it came, a link navigates, the rest open this frontend's dialogs. Desktop gets a Controls.Menu
// at the pointer or under its ⋯ button, phones the bottom drawer. The queue's own ⋮ is the one menu loomd builds no
// `menu` for: its three entries and the queue picker are Roon's fixed texts, drawn here.
Item {
    id: host

    readonly property var t: Roon.trackMenu || ({})
    property string kind: "track"
    property string oid: ""
    property var hint: ({})
    readonly property string menuKind: t.kind || kind
    readonly property string context: String(t.context || hint.context || "")
    readonly property var menuData: t.menu ? t.menu : ({})
    // loomd's menu has arrived (the Core fills it in a moment after the bare hint; the queue ⋮ has none).
    readonly property bool ready: !!t.menu || menuKind === "queueAll"
    readonly property bool phone: !!Router.window && (Router.window.compact || Kirigami.Settings.isMobile)
    // Roon's entries, then (after a rule) what Loom keeps of its own for rows that have no play button.
    readonly property var entries: normalize(t.menu, menuKind, phone, menuKind === "queueAll" ? Roon.radioInfo : null)

    // anchor: the ⋯ button the menu came from. Without one the focused button (the one just
    // clicked) is used, or the window's top centre.
    function openItemMenu(kind, oid, hint, anchor) {
        host.start(kind, oid, hint);
        if (host.phone) {
            drawer.open();
            return;
        }
        let a = anchor || null;
        if (!a) {
            const f = Router.window ? Router.window.activeFocusItem : null;
            if (f && f instanceof Controls.AbstractButton && f.visible && f.width > 0)
                a = f;
        }
        desktopMenu.showAt(a);
    }
    // From a right click or a long press: where the pointer was on `item`.
    function openItemMenuAt(kind, oid, hint, item, x, y) {
        host.start(kind, oid, hint);
        if (host.phone)
            drawer.open();
        else
            desktopMenu.showAtPoint(item, x, y);
    }
    // Asks loomd for the menu; `smallscreen` is Roon's phone layout (it drops Export, file info and Edit).
    function start(kind, oid, hint) {
        const h = Object.assign({}, hint || ({}));
        h.smallscreen = host.phone;
        host.kind = kind || "track";
        host.oid = oid || "";
        host.hint = h;
        Roon.itemMenu(host.kind, host.oid, h);
    }
    function closeMenu() {
        desktopMenu.close();
        drawer.close();
    }

    // Screenshot / deep-link hook: open a menu or picker for something real (read-only).
    // track | tidal | album | artist | playlist | queue | queueall | tags | playlists | sheet-info
    property string shotStage: ""
    function shotHook(name) {
        const w = Router.window;
        shotStage = name;
        if (name === "clear") { Roon.setTrackSheet({}); return; }
        // Dialogs that hang off the menus, for screenshots: x-export | x-scope | x-gallery | x-gallery-confirm | x-stationremove
        if (name.startsWith("x-")) {
            xTimer.what = name.substring(2);
            if (xTimer.what === "scope") Roon.itemMenu("queueAll", "", { title: "Queue" });
            if (xTimer.what === "export") Roon.muse("itemExport", { kind: "album", oid: "m1" });
            if (xTimer.what.startsWith("gallery")) { w.showPage("album", "182319"); editor.openFor("album", "13863"); }
            xTimer.restart();
            return;
        }
        // A menu for a made-up item, straight from the mock loomd: m-<kind>-<context>-<scenario>[-<hint key>=<value>]
        // (t-... is the same, then every tile, the heart and every entry is triggered in turn, to read the calls in the mock's log).
        if (name.startsWith("m-") || name.startsWith("t-")) {
            const p = name.split("-"), kind = p[1], hh = { context: p[2] === "_" ? "" : p[2], mock: p[3] === "_" ? "" : p[3], image: "gphdaaaa" };
            const names = { track: ["クラスメイト", "結束バンド"], album: ["Kessoku Band", "結束バンド"], artist: ["結束バンド", ""], composer: ["Ludwig van Beethoven", ""],
                            work: ["Symphony No. 5 in C minor, Op. 67", "Ludwig van Beethoven"], performance: ["Karajan, Berlin Philharmonic", "1963"],
                            playlist: ["Studio sessions", "12 tracks"], tag: ["Study", "44 items"], genre: ["Rock", ""], station: ["Radio Paradise (320k AAC)", "Eclectic"],
                            mix: ["Daily Mix: Rock", "30 tracks"], queue: ["ひとりぼっち東京", "結束バンド"] };
            const n = names[kind] || ["Item", ""];
            hh.title = n[0];
            hh.subtitle = n[1];
            for (let i = 4; i < p.length; i++) { const kv = p[i].split("="); hh[kv[0]] = kv[1] === "true" ? true : kv[1]; }
            if (kind === "artist" || kind === "composer") hh.round = true;
            if (kind === "queue") hh.trackOid = "6977";
            w.openContextMenu(kind, "m1", hh);
            if (name.startsWith("t-")) { trigTimer.step = -1; trigTimer.restart(); }
            return;
        }
        // The delete flow, step by step: delete | delete-items | delete-confirm | delete-result.
        if (name.startsWith("delete")) {
            Roon.muse("previewDelete", { kind: "album", oid: "1" });
            deleteTimer.step = name;
            deleteTimer.restart();
            return;
        }
        if (name === "track" || name === "album" || name === "tidal")
            w.openSearch("Mitsukiyo", "");
        else if (name === "artist")
            w.shotFirst("artist");
        else if (name === "playlist" || name === "playlists")
            w.shotFirst("playlist");
        else if (name === "queue" || name === "queueall")
            w.toggleQueue();
        else if (name === "tags" || name === "info" || name === "credits" || name === "picker")
            w.openSearch("Mitsukiyo", "");
        shotTimer.restart();
    }
    Timer {
        id: xTimer
        property string what: ""
        interval: 1800
        onTriggered: {
            if (what === "scope") queueScope.openFor("playlist");
            else if (what === "export") { exportLoader.active = true; exportLoader.item.open(); }
            else if (what === "stationremove") host.confirmStationRemove("o1");
            else if (what.startsWith("gallery")) {
                editor.galleryTest = { oid: "13863", loading: false, supportsSetMain: true, images: [
                    { id: "a0", url: "", title: "cover.jpg", subtitle: "Folder image", width: 1200, height: 1200 },
                    { id: "a1", url: "", title: "back.jpg", subtitle: "Folder image", width: 1000, height: 1000 },
                    { id: "a2", url: "", title: "booklet-01.jpg", subtitle: "Embedded image", width: 1600, height: 1131 }] };
                if (what === "gallery-confirm") editor.shotConfirm();
            }
        }
    }
    // Test hook: wait for the menu, then trigger the heart, each enabled tile and each entry, one every half second.
    Timer {
        id: trigTimer
        property int step: -1
        interval: 450
        repeat: true
        onTriggered: {
            const q = (host.menuData.quick || []).filter(x => x.enabled), e = host.entries.filter(x => !x.separator);
            if (!host.ready) return;
            const n = step++;
            if (n === -1) { if (host.menuData.header && host.menuData.header.heart) { console.log("TRIG heart"); host.heart(); } }
            else if (n < q.length) { console.log("TRIG tile " + q[n].id); host.quick(q[n].id); }
            else if (n - q.length < e.length) { const x = e[n - q.length]; console.log("TRIG entry " + x.id + " " + x.label); host.trigger(x); }
            else stop();
        }
    }
    Timer {
        id: deleteTimer
        property string step: ""
        interval: 1200
        onTriggered: {
            if (step === "delete-items") deleteFlow.step = "items";
            else if (step === "delete-confirm") deleteFlow.step = "confirm";
            else if (step === "delete-result") { deleteFlow.step = "confirm"; deleteFlow.understood = true; deleteFlow.busy = true; Roon.muse("confirmDelete"); }
        }
    }
    Timer {
        id: shotTimer
        interval: 3500
        onTriggered: {
            const w = Router.window, n = host.shotStage;
            if (n === "track") {
                const t = (Roon.searchView.tracks || []).find(x => !!x.lib);
                if (t) w.openContextMenu("track", t.oid, { title: t.title, subtitle: t.subtitle || "", image: t.image || "" });
            } else if (n === "album") {
                const a = (Roon.searchView.albums || [])[0];
                if (a) w.openContextMenu("album", a.oid || "", { title: a.title, subtitle: a.subtitle || a.artist || "", image: a.image || "" });
            } else if (n === "artist") {
                w.openContextMenu("artist", "", { title: Roon.artist.name || "", image: Roon.artist.image || "", round: true });
            } else if (n === "playlist") {
                const p = Roon.playlists.get(0);
                if (p) w.openContextMenu("playlist", p.oid, { title: p.title, subtitle: p.subtitle || "", image: p.image || "" });
            } else if (n === "tidal") {
                const tr = (Roon.searchView.tracks || []).find(x => !x.lib) || (Roon.searchView.tracks || [])[0];
                console.log("shot tidal track", tr ? tr.title + " lib=" + tr.lib : "none");
                if (tr) w.openContextMenu("track", tr.oid, { title: tr.title, subtitle: tr.subtitle || tr.artist || "", image: tr.image || "" });
            } else if (n === "queue") {
                for (let i = 0; i < Roon.queue.count; i++) {
                    const q = Roon.queue.get(i);
                    if (!q.played) { w.openContextMenu("queue", q.id, { title: q.title, subtitle: q.artist, image: q.image, trackOid: q.trackOid }); break; }
                }
            } else if (n === "queueall") {
                w.openContextMenu("queueAll", "", { title: "Queue" });
            } else if (n === "playlists") {
                const p = Roon.playlists.get(0);
                if (p) host.openCopyPlaylist(p.oid, p.title || "");
            } else if (n === "tags") {
                const a = (Roon.searchView.albums || [])[0];
                if (a) host.openTagPicker("", "album", a.oid || "");
            } else if (n === "info" || n === "credits") {
                const t = (Roon.searchView.tracks || []).find(x => !!x.lib);
                if (t) { Roon.itemMenu("track", t.oid, {}); Roon.itemAction("track", t.oid, n === "info" ? "fileInfo" : "credits", {}); }
            } else if (n === "picker") {
                host.openPlaylistPicker("track", "", {}, true);
            }
        }
    }

    function openTagPicker(target, kind, oid) { tagPicker.openFor(target, kind, oid); }
    function openCreateTag() {
        createTagInput.text = "";
        createTagDialog.open();
    }
    function openPlaylistPicker(kind, oid, args, canCreate) { picker.openFor(kind, oid, args, canCreate); }
    function openCreatePlaylist() { plDialogs.openCreatePlaylist(); }
    function openCreateSmartPlaylist(appliedCriteria, page) { plDialogs.openCreateSmartPlaylist(appliedCriteria, page); }
    function openCreateFolder(parentId) { plDialogs.openCreateFolder(parentId); }
    function openRenameFolder(folderId, curName) { plDialogs.openRenameFolder(folderId, curName); }
    function openEditPlaylist(oid) { plDialogs.openEditPlaylist(oid); }
    function openMovePlaylist(oid) { plDialogs.openMovePlaylist(oid); }
    function openShare(kind, oid) {
        Roon.loadShareLink(kind, oid);
        shareLoader.active = true;
        shareLoader.item.open();
    }
    function openGenreEditor(genreName) { plDialogs.openGenreEditor(genreName); }

    TextEdit { id: clip; visible: false }
    PlaylistDialogs { id: plDialogs }
    MenuPlaylistPicker { id: picker }
    MenuTagPicker { id: tagPicker }
    Loader { id: shareLoader; active: false; sourceComponent: ShareLinkDialog {} }
    Loader { id: exportLoader; active: false; sourceComponent: QueueExportDialog {} }
    MenuTrackSheet { id: trackSheet }

    // ---------------------------------------------------------------------------------- entries
    // Breeze icons for Roon's entry ids (the labels are Roon's; the icons are the toolkit's).
    readonly property var icons: ({
        addTag: "tag", shareLink: "emblem-shared", share: "emblem-shared", removeFromTag: "tag-delete", removeFromPlaylist: "list-remove",
        lyrics: "view-media-lyrics", credits: "user-identity", goAlbum: "media-album-cover", goArtist: "view-media-artist",
        goComposer: "view-media-artist", goPerformer: "view-media-artist", goWork: "view-media-track", fileInfo: "documentinfo",
        export: "document-export", goFolder: "folder-open", viewTracks: "view-media-track", viewAlbums: "media-album-cover",
        edit: "document-edit", improveImage: "view-preview", hideEssentials: "view-hidden", showEssentials: "view-visible",
        deleteTag: "edit-delete", reportJunk: "dialog-warning", move: "folder-symbolic", copy: "edit-copy", saveLocal: "document-save",
        saveMix: "document-save", deletePlaylist: "edit-delete", removeQueue: "list-remove", dismiss: "list-remove",
        ban: "dialog-cancel", unban: "dialog-ok-apply"
    })

    // Roon's entries as drawn: { id, label, icon, call, link }. `link` is Roon's `open` (navigation).
    function normalize(menu, k, phone, ri) {
        if (k === "queueAll")
            return host.queueAllEntries(phone, ri);
        const out = [];
        const src = menu && menu.entries ? menu.entries : [];
        for (let i = 0; i < src.length; i++) {
            const e = src[i];
            out.push({ id: e.id, label: e.label || "", icon: host.icons[e.id] || "", call: e["call"] ? e["call"] : null, link: e["open"] ? e["open"] : null });
        }
        if (!menu)
            return out;
        const x = host.extras(k);
        if (x.length) {
            out.push({ separator: true });
            for (let j = 0; j < x.length; j++)
                out.push(x[j]);
        }
        return out;
    }

    // What Loom keeps beside Roon's list, after it: Delete for local files (Roon's library tile is greyed for them,
    // and this is the one way into the delete flow), and Roon's play actions on rows that have no play button of their own.
    function extras(k) {
        const t = host.t, ctx = host.context, x = [];
        if (!!t.local && (k === "track" || k === "album"))
            x.push({ id: "x:delete", label: "Delete...", icon: "edit-delete" });
        const hasPlay = !!host.hint.header || ctx === "albumPage" || ctx === "albumTrack" || ctx === "workPage" || ctx === "nowPlaying" || ctx === "queue";
        if (hasPlay)
            return x;
        if (k === "track") {
            x.push({ id: "x:play:now", label: "Play now", icon: "media-playback-start" });
            x.push({ id: "x:play:next", label: "Add next", icon: "media-skip-forward" });
            x.push({ id: "x:play:queue", label: "Queue", icon: "media-playlist-append" });
            x.push({ id: "x:play:radio", label: "Start radio", icon: "radio" });
        } else if (k === "album") {
            x.push({ id: "x:play:shuffle", label: "Shuffle", icon: "media-playlist-shuffle" });
            x.push({ id: "x:play:next", label: "Add next", icon: "media-skip-forward" });
            x.push({ id: "x:play:queue", label: "Queue", icon: "media-playlist-append" });
            x.push({ id: "x:play:radio", label: "Start radio", icon: "radio" });
        } else if (k === "playlist") {
            x.push({ id: "x:play:now", label: "Play now", icon: "media-playback-start" });
            x.push({ id: "x:play:shuffle", label: "Shuffle", icon: "media-playlist-shuffle" });
            x.push({ id: "x:play:next", label: "Add next", icon: "media-skip-forward" });
            x.push({ id: "x:play:queue", label: "Queue", icon: "media-playlist-append" });
        } else if (k === "work") {
            x.push({ id: "x:play:now", label: "Play now", icon: "media-playback-start" });
            x.push({ id: "x:play:next", label: "Add next", icon: "media-skip-forward" });
            x.push({ id: "x:play:queue", label: "Queue", icon: "media-playlist-append" });
        } else if (k === "performance") {
            x.push({ id: "x:play:now", label: "Play now", icon: "media-playback-start" });
            x.push({ id: "x:play:next", label: "Add next", icon: "media-skip-forward" });
            x.push({ id: "x:play:queue", label: "Queue", icon: "media-playlist-append" });
        }
        return x;
    }

    // The queue's own ⋮ (Roon's queue_add_menu; loomd builds no menu for it): the three entries, each through the
    // queue picker. On a phone Roon's radio entries follow (on the desktop they are the radio panel's own ⋮).
    function queueAllEntries(phone, ri) {
        const e = [
            { id: "q:playlist", label: "Add to a playlist...", icon: "media-playlist-append" },
            { id: "q:tag", label: "Add to tag...", icon: "tag" }
        ];
        if (!phone)
            e.push({ id: "q:export", label: "Export...", icon: "document-export" });
        if (phone && ri) {
            const radio = [];
            if (ri.supportsExplicitFilter)
                radio.push({ id: "q:radioExplicit", label: "Filter explicit content in Roon Radio", icon: "dialog-cancel", checkable: true, checked: !!ri.explicitFilter });
            if (ri.supportsLibraryOnly)
                radio.push({ id: "q:radioLibrary", label: "Limit Roon Radio to library", icon: "folder-music", checkable: true, checked: !!ri.libraryOnly });
            if (ri.debugId)
                radio.push({ id: "q:radioDebug", label: "Copy Roon Radio Debug ID", icon: "edit-copy" });
            if (radio.length) {
                e.push({ separator: true });
                for (let i = 0; i < radio.length; i++)
                    e.push(radio[i]);
            }
        }
        return e;
    }

    // ---------------------------------------------------------------------------------- what an entry does
    // The menu's item: its oid (an empty one is the open page's own item, which loomd resolves), its kind for calls
    // that take Roon's kinds (a composer is an artist), and the track a queue row stands for.
    function itemOid() { return host.t.oid || host.oid || (host.menuKind === "album" ? String(Roon.album.oid || "") : ""); }
    function callKind() {
        const k = host.menuKind;
        return k === "composer" ? "artist" : k;
    }
    function subjectOid() { return host.menuKind === "queue" ? (host.t.trackOid || host.hint.trackOid || "") : host.itemOid(); }
    function send(call) { if (call) Roon.muse(call.method, call.args || ({})); }
    function name() { return host.menuData.header && host.menuData.header.title ? String(host.menuData.header.title) : String(host.t.title || host.hint.title || ""); }

    // Go to <name> carries the performer's object id; the artist page opens by the PerformerId key, which the
    // menu's own `artists` list pairs with the name.
    function artistKey(link, label) {
        const list = host.t.artists || [];
        for (let i = 0; i < list.length; i++)
            if (list[i].oid !== undefined && String(list[i].oid) === String(link.oid))
                return String(list[i].key);
        const who = String(label || "").replace(/^Go to /, "");
        for (let i = 0; i < list.length; i++)
            if (list[i].name === who)
                return String(list[i].key);
        return "";
    }
    function navigate(entry) {
        const l = entry.link;
        if (!l)
            return;
        if (l.url) { Qt.openUrlExternally(l.url); return; }
        if (l.page === "album") Router.go("album", String(l.key));
        else if (l.page === "work") Router.go("work", String(l.key));
        else if (l.page === "artist") {
            const key = host.artistKey(l, entry.label);
            if (key !== "") Router.go("artist", key);
            else console.warn("Go to artist: no PerformerId for object", l.oid);
        } else if (l.page === "tracks" || l.page === "albums") {
            const view = { focus: [{ column: host.menuKind === "composer" ? "composers" : "performers", id: String(l.performer), text: host.name(), exclude: false }], favorites: false, filter: "" };
            if (l.page === "albums") Roon.setAlbumsView(view);
            else Roon.setBrowserView("tracks", view);
            Router.window.showPage(l.page, "");
        }
    }

    function trigger(entry) {
        const id = String(entry.id), k = host.menuKind, t = host.t, oid = host.itemOid();
        if (entry.link) { host.navigate(entry); return; }
        if (id.startsWith("q:")) { host.queueEntry(id, entry); return; }
        if (id.startsWith("x:play:")) { host.play(id.substring(7)); return; }
        if (id === "x:delete") {
            // The delete flow opens when loomd answers previewDelete with deletePreview; a queue row is its track.
            const dk = k === "queue" ? "track" : k;
            if (Roon.mock) Roon.requestRemoveFromLibrary(dk, host.subjectOid());
            else Roon.muse("previewDelete", { kind: dk, oid: host.subjectOid() });
            return;
        }
        switch (id) {
        case "addTag":
            if (k === "genre") { if (host.hint.fromList) Roon.openGenre(host.name()); tagPicker.openFor("genre", "", ""); }
            else tagPicker.openFor("", k === "composer" ? "artist" : k, oid);
            return;
        case "removeFromTag":
            Roon.loadTagsFor(k, oid);
            Roon.muse("tagItem", { tag: host.hint.tagOid || "", on: false });
            host.closeMenu();
            return;
        case "removeFromPlaylist":
            Roon.itemAction(k, oid, "removeFromPlaylist", { item: host.hint.playlistItem || t.playlistItem || "" });
            host.closeMenu();
            return;
        case "shareLink":
        case "share":
            host.send(entry.call);
            shareLoader.active = true;
            shareLoader.item.open();
            return;
        case "export":
            host.send(entry.call);
            exportLoader.active = true;
            exportLoader.item.open();
            return;
        case "edit":
            host.closeMenu();
            host.edit(k, oid);
            return;
        case "move": host.openMovePlaylist(oid); return;
        case "copy": host.openCopyPlaylist(oid, host.name()); return;
        case "deletePlaylist": host.confirmDeletePlaylist(oid, host.name()); return;
        case "deleteTag": host.confirmDeleteTag(oid, host.name()); return;
        case "hideEssentials":
        case "showEssentials":
        case "reportJunk":
        case "saveMix":
        default:
            // Everything with a call: the call goes out exactly as loomd built it.
            if (entry.call) host.send(entry.call);
            else console.warn("Item menu: nothing to do for", id);
            host.closeMenu();
        }
    }
    function edit(k, oid) {
        if (k === "track" || k === "album" || k === "queue")
            editor.openFor(k === "album" ? "album" : "track", host.subjectOid());
        else if (k === "playlist")
            host.openEditPlaylist(oid);
        else if (k === "genre")
            genreEditorDlg.openFor(host.name());
        else if (k === "tag")
            host.openRenameTag(oid, host.name());
        else if (k === "station")
            stationEditor.openFor(String(host.hint.key || host.hint.albumKey || oid));
    }
    // Roon's play actions on a row that has no play button of its own (after Roon's entries).
    function play(how) {
        const k = host.menuKind, t = host.t, id = host.itemOid();
        if (k === "album") Roon.playAlbum(t.albumKey || host.hint.albumKey || (host.oid === "" ? Roon.album.key || "" : ""), how);
        else if (k === "playlist") Roon.playPlaylist(how, "", id);
        else if (k === "work") Roon.playWork(how, id);
        else if (k === "performance") Roon.playRecording(host.hint.index, how);
        else Roon.itemAction(k, id, how, {});
        host.closeMenu();
    }

    // The heart: loomd says which way it flips.
    function heart() {
        Roon.itemAction(host.callKind(), host.itemOid(), String(host.menuData.header ? host.menuData.header.heart : "favorite"), {});
        host.closeMenu();
    }

    // The three tiles.
    function quick(id) {
        const k = host.menuKind, oid = host.itemOid(), t = host.t;
        const sel = (host.menuData.quick || []).find(q => q.id === id);
        host.closeMenu();
        if (id === "library") {
            if (k === "station") {
                if (sel && sel.selected) host.confirmStationRemove(oid);
                else Roon.muse("stationLibrary", { oid: oid, add: true });
            } else if (sel && sel.selected) {
                // Roon's "Remove from library" is the streaming branch of Delete.
                if (Roon.mock) Roon.requestRemoveFromLibrary(k === "queue" ? "track" : k, host.subjectOid());
                else Roon.muse("previewDelete", { kind: k === "queue" ? "track" : k, oid: host.subjectOid() });
            } else {
                Roon.itemAction(k, oid, "addLibrary", {});
            }
        } else if (id === "playlist") {
            picker.openFor(host.callKind(), oid, {}, k !== "artist" && k !== "playlist");
        } else if (id === "listenLater") {
            // A queue row is its track for Listen Later.
            const lk = k === "queue" ? "track" : host.callKind(), lo = k === "queue" ? host.subjectOid() : oid;
            if (t.listenLater)
                Roon.removeListenLater(host.hint.listenLaterOid || "", lk, lo, host.name());
            else
                Roon.itemAction(lk, lo, "listenLater", {});
        } else if (id === "tag") {
            if (k === "genre") { if (host.hint.fromList) Roon.openGenre(host.name()); tagPicker.openFor("genre", "", ""); }
            else tagPicker.openFor("", host.callKind(), oid);
        }
    }

    // ---------------------------------------------------------------------------------- the queue's own ⋮
    function queueEntry(id, entry) {
        if (id === "q:playlist") { queueScope.openFor("playlist"); return; }
        if (id === "q:tag") { queueScope.openFor("tag"); return; }
        if (id === "q:export") { queueScope.openFor("export"); return; }
        if (id === "q:radioExplicit") { Roon.muse("setRadioExplicitFilter", { on: !entry.checked }); return; }
        if (id === "q:radioLibrary") { Roon.muse("setRadioLibraryOnly", { on: !entry.checked }); return; }
        if (id === "q:radioDebug") {
            clip.text = (Roon.radioInfo || {}).debugId || "";
            clip.selectAll();
            clip.copy();
            if (Router.window) Router.window.showPassiveNotification("Copied to clipboard");
        }
    }
    function queueScopeChosen(purpose, scope) {
        if (purpose === "playlist") picker.openFor("queueAll", "", { scope: scope }, true);
        else if (purpose === "tag") tagPicker.openForQueue(scope);
        else { Roon.exportQueue(scope); exportLoader.active = true; exportLoader.item.open(); }
    }
    QueueScopeDialog { id: queueScope; previous: host.t.previous || 0; upcoming: host.t.upcoming || 0; onChosen: (purpose, scope) => host.queueScopeChosen(purpose, scope) }

    ItemMenuDesktop {
        id: desktopMenu
        t: host.t
        menuData: host.menuData
        ready: host.ready
        kind: host.menuKind
        entries: host.entries
        onEntryTriggered: entry => host.trigger(entry)
        onQuickChosen: id => host.quick(id)
        onHeartClicked: host.heart()
    }
    ItemMenuDrawer {
        id: drawer
        t: host.t
        menuData: host.menuData
        ready: host.ready
        kind: host.menuKind
        entries: host.entries
        onEntryTriggered: entry => host.trigger(entry)
        onQuickChosen: id => host.quick(id)
        onHeartClicked: host.heart()
    }

    // Go to folder resolves in the Core, then the folder opens here.
    Connections {
        target: Roon
        function onFolderResolved(location, path) { if (Router.window) Router.window.openFolder(location, path); }
    }

    // Create tag
    SheetDialog {
        id: createTagDialog
        title: "Create tag"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: createTagDialog.close() },
            Kirigami.Action {
                text: "Create"
                icon.name: "tag-new"
                enabled: createTagInput.text.trim() !== ""
                onTriggered: { Roon.createTag(createTagInput.text.trim()); createTagDialog.close(); }
            }
        ]
        onOpened: createTagInput.forceActiveFocus()
        Controls.TextField {
            id: createTagInput
            placeholderText: "Tag name"
            onAccepted: if (text.trim() !== "") { Roon.createTag(text.trim()); createTagDialog.close(); }
        }
    }

    // Roon's delete flow: preview, items, "are you sure", results.
    DeleteFlowDialog { id: deleteFlow }
    MetadataEditorDialog { id: editor }
    function openEditor(kind, oid) { editor.openFor(kind, oid); }

    StationEditDialog { id: stationEditor }
    GenreEditorDialog { id: genreEditorDlg }

    // Edit... on a tag: its name.
    function openRenameTag(oid, name) {
        renameTagDialog.oid = oid;
        renameTagField.text = name || "";
        renameTagDialog.open();
    }
    SheetDialog {
        id: renameTagDialog
        property string oid
        title: "Rename tag"
        standardButtons: Kirigami.Dialog.NoButton
        padding: Kirigami.Units.largeSpacing
        preferredWidth: Kirigami.Units.gridUnit * 22
        onOpened: { renameTagField.forceActiveFocus(); renameTagField.selectAll(); }
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: renameTagDialog.close() },
            Kirigami.Action {
                text: "Save"
                icon.name: "document-save"
                enabled: renameTagField.text.trim() !== ""
                onTriggered: { Roon.renameTag(renameTagDialog.oid, renameTagField.text.trim()); renameTagDialog.close(); }
            }
        ]
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            Controls.TextField {
                id: renameTagField
                Layout.fillWidth: true
                placeholderText: "Tag name"
                onAccepted: if (text.trim() !== "") { Roon.renameTag(renameTagDialog.oid, text.trim()); renameTagDialog.close(); }
            }
            // Whose tag it is: only for the tag the open tag page shows (that is where the Core tells).
            Controls.Button {
                visible: String(Roon.tagInfo.oid || Roon.tagInfo.id || "") === renameTagDialog.oid && !Roon.tagInfo.smart
                icon.name: Roon.tagInfo.shared ? "user" : "group"
                text: Roon.tagInfo.shared ? "Assign to my profile" : "Make shared (all profiles)"
                onClicked: {
                    const prof = (Roon.profiles || []).find(p => p.id === Roon.profileId);
                    Roon.setTagOwner(renameTagDialog.oid, Roon.tagInfo.shared && prof ? String(prof.oid || prof.id || "") : "");
                    renameTagDialog.close();
                }
            }
        }
    }

    // Remove from library on a station: Roon's confirm, then stationLibrary.
    property string stationToRemove: ""
    function confirmStationRemove(oid) {
        host.stationToRemove = String(oid);
        stationRemoveDialog.open();
    }
    Kirigami.PromptDialog {
        id: stationRemoveDialog
        title: "Delete station"
        subtitle: "Are you sure you want to remove 1 station from your library?"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: stationRemoveDialog.close() },
            Kirigami.Action {
                text: "Delete"
                icon.name: "edit-delete"
                onTriggered: { Roon.muse("stationLibrary", { oid: host.stationToRemove, add: false }); stationRemoveDialog.close(); }
            }
        ]
    }

    // Roon's confirmations, in Roon's words.
    function confirmDeletePlaylist(oid, title) {
        deleteDialog.what = "playlist";
        deleteDialog.oid = oid;
        deleteDialog.title = "Delete playlist";
        deleteDialog.subtitle = "Are you sure you want to delete the playlist \"" + (title || "") + "\"? Playlists from your hard drive will be permanently deleted. Playlists from streaming services will be removed from that service.";
        deleteDialog.open();
    }
    function confirmDeleteTag(oid, name) {
        deleteDialog.what = "tag";
        deleteDialog.oid = oid;
        deleteDialog.title = "Delete tag";
        deleteDialog.subtitle = "Are you sure you want to delete the tag \"" + (name || "") + "\"?";
        deleteDialog.open();
    }
    function openCopyPlaylist(oid, title) {
        copyDialog.oid = oid;
        copyField.text = (title || "") + " (copy)";
        copyDialog.open();
    }
    Kirigami.PromptDialog {
        id: deleteDialog
        property string what
        property string oid
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: deleteDialog.close() },
            Kirigami.Action {
                text: "Delete"
                icon.name: "edit-delete"
                onTriggered: {
                    if (deleteDialog.what === "playlist")
                        Roon.deletePlaylist(deleteDialog.oid);
                    else if (deleteDialog.what === "tag")
                        Roon.deleteTag(deleteDialog.oid);
                    deleteDialog.close();
                }
            }
        ]
    }
    SheetDialog {
        id: copyDialog
        property string oid
        title: "Copy playlist"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: copyDialog.close() },
            Kirigami.Action {
                text: "Copy"
                icon.name: "edit-copy"
                enabled: copyField.text.trim() !== ""
                onTriggered: { Roon.itemAction("playlist", copyDialog.oid, "copy", { name: copyField.text.trim() }); copyDialog.close(); }
            }
        ]
        onOpened: { copyField.forceActiveFocus(); copyField.selectAll(); }
        Controls.TextField { id: copyField; placeholderText: "Playlist name"; onAccepted: if (text.trim() !== "") { Roon.itemAction("playlist", copyDialog.oid, "copy", { name: text.trim() }); copyDialog.close(); } }
    }
}
