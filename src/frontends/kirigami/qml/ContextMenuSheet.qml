import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Every item menu (right click, long press, ⋯), drawn from what loomd built: `trackMenu.menu` is Roon's own
// add menu for the item, its header with the heart, the three quick tiles and the flat entry list in Roon's order,
// labels verbatim (docs/ipc-protocol.md "Item menus"). This file only maps each entry's id to what it does:
// a `call` goes out as it came, a link navigates, the rest open this frontend's dialogs. Desktop gets a Controls.Menu
// at the pointer or under its ⋯ button, phones the bottom drawer. The queue's own ⋮ is drawn the same way (kind queueAll:
// loomd builds its entries, the radio switches included); only Roon's queue picker is this frontend's dialog.
Item {
    id: host

    readonly property var t: Roon.trackMenu || ({})
    property string kind: "track"
    property string oid: ""
    property var hint: ({})
    // A menu for a whole selection (Roon's selection bar ⋯): the selection as the calls take it ({oids} or {page, all, except}).
    property bool isSel: false
    property var selArgs: ({})
    property int selCount: 0
    readonly property string menuKind: t.kind || kind
    readonly property string context: String(t.context || hint.context || "")
    readonly property var menuData: t.menu ? t.menu : ({})
    // loomd's menu has arrived (the Core fills it in a moment after the bare hint).
    readonly property bool ready: !!t.menu
    readonly property bool phone: !!Router.window && (Router.window.compact || Kirigami.Settings.isMobile)
    // Roon's entries, then (after a rule) what Loom keeps of its own for rows that have no play button.
    readonly property var entries: normalize(t.menu, menuKind)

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
        host.isSel = false;
        host.selArgs = ({});
        host.kind = kind || "track";
        host.oid = oid || "";
        host.hint = h;
        Roon.itemMenu(host.kind, host.oid, h);
    }
    // The ⋯ of the selection bar: itemMenu {kind, oids | page + all, hint}; loomd answers with the list menu ("N albums").
    property var selDone: null
    function openSelectionMenu(kind, selection, count, hint, anchor, done) {
        host.selDone = done || null;
        const h = Object.assign({}, hint || ({}));
        h.smallscreen = host.phone;
        host.isSel = true;
        host.selArgs = selection;
        host.selCount = count;
        host.kind = kind;
        host.oid = "";
        host.hint = h;
        Roon.setTrackMenu(Object.assign({ kind: kind, selection: true, count: count }, h));
        Roon.muse("itemMenu", Object.assign({ kind: kind, hint: h }, selection));
        if (host.phone)
            drawer.open();
        else
            desktopMenu.showAt(anchor || null);
    }
    function closeMenu() {
        desktopMenu.close();
        drawer.close();
    }
    // The closing drawer gives the focus back to the page: a dialog that opens with its field focused waits for that.
    property var afterDrawer: null
    function closeMenuThen(next) {
        closeMenu();
        if (drawer.visible) afterDrawer = next; else next();
    }

    // Screenshot / deep-link hook: open a menu or picker for something real (read-only).
    // track | tidal | album | artist | playlist | queue | queueall | tags | playlists | sheet-info
    property string shotStage: ""
    function shotHook(name) {
        const w = Router.window;
        shotStage = name;
        if (name === "clear") { Roon.setTrackSheet({}); return; }
        // Dialogs that hang off the menus, for screenshots: x-export | x-scope | x-gallery | x-gallery-confirm | x-stationremove
        if (name.startsWith("x-multi")) {
            if (name === "x-multi-album" || name === "x-multi-album-options") multiEditor.openFor("album", { oids: ["14671", "14672", "14673"] });
            else if (name === "x-multi-track" || name === "x-multi-track-options") multiEditor.openFor("track", { oids: ["7000", "7001"] });
            else if (name === "x-multi-many") multiEditor.openFor("track", { page: "tracks", all: true, except: [] });
            else if (name === "x-multi-leave") { multiEditor.openFor("album", { oids: ["14671", "14672"] }); xTimer.what = "multi-leave"; xTimer.restart(); return; }
            if (name === "x-multi-calls-album") { multiEditor.openFor("album", { oids: ["14671", "14672", "14673"] }); xTimer.what = "multi-calls"; xTimer.restart(); return; }
            if (name === "x-multi-calls-track") { multiEditor.openFor("track", { oids: ["7000", "7001"] }); xTimer.what = "multi-calls"; xTimer.restart(); return; }
            if (name.endsWith("options")) { xTimer.what = "multi-options"; xTimer.restart(); }
            return;
        }
        if (name.startsWith("x-")) {
            xTimer.what = name.substring(2);
            if (xTimer.what === "scope") Roon.itemMenu("queueAll", "", { title: "Queue", smallscreen: host.phone });
            if (xTimer.what === "export") Roon.muse("itemExport", { kind: "album", oid: "m1" });
            if (xTimer.what.startsWith("gallery") || xTimer.what === "editor-file") { w.showPage("album", "182319"); editor.openFor("album", "13863"); }
            if (xTimer.what === "track-file") { w.showPage("album", "182319"); editor.openFor("track", "7000"); }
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
            // The playlist picker for one track, then a pick of the first playlist: the duplicate check, its dialog and the add.
            else if (what === "picker-dup") { picker.openFor("track", "7000", {}, true); const p = picker.targets[0]; if (p) picker.pick(p.oid); }
            else if (what === "picker-folder") { picker.openFor("track", "7000", {}, true); picker.shotCreate("f1", "New mix"); }
            else if (what === "multi-options") multiEditor.tab = 1;
            else if (what === "multi-calls") multiEditor.runCalls();
            else if (what === "multi-leave") { multiEditor.setEdit("version", "Live"); multiEditor.cancel(); }
            else if (what === "gallery-confirm") editor.shotConfirm();
            else if (what === "editor-file" || what === "track-file") editor.shotBottom();
        }
    }
    function histCall(op) { Roon.muse(op, op === "historyMove" ? Object.assign(historyEditor.targetArgs(), { profile: "p2" }) : historyEditor.targetArgs()); }
    function pickMerge() { const it = Roon.mergeInfo.items || []; if (it.length > 0) mergeDialog.choose(it[1].oid); }
    function runTrig() { trigTimer.step = -1; trigTimer.restart(); }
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
        const p = kind === "artist" ? Roon.artist : Roon.album;
        shareLoader.item.openFor(String(p.oid || "") !== String(oid) ? {}
            : kind === "artist" ? { title: p.name || "", subtitle: "", image: p.image || "", round: true }
                                : { title: p.title || "", subtitle: p.artist || "", image: p.image || "" });
    }
    function openGenreEditor(genreName) { plDialogs.openGenreEditor(genreName); }

    TextEdit { id: clip; visible: false }
    PlaylistDialogs { id: plDialogs }
    MenuPlaylistPicker { id: picker }
    MenuTagPicker { id: tagPicker }
    Loader { id: shareLoader; active: false; sourceComponent: ShareLinkDialog {} }
    Loader { id: exportLoader; active: false; sourceComponent: QueueExportDialog {} }
    MenuTrackSheet { id: trackSheet }
    PlayCountDialog { id: playCount }

    // ---------------------------------------------------------------------------------- entries
    // Breeze icons for Roon's entry ids (the labels are Roon's; the icons are the toolkit's).
    readonly property var icons: ({
        addTag: "tag", shareLink: "document-share", share: "document-share", removeFromTag: "tag-delete", removeFromPlaylist: "list-remove",
        lyrics: "view-media-lyrics", credits: "user-identity", goAlbum: "media-album-cover", goArtist: "view-media-artist",
        goComposer: "view-media-artist", goPerformer: "view-media-artist", goWork: "view-media-track", fileInfo: "documentinfo",
        export: "document-export", goFolder: "folder-open", viewTracks: "view-media-track", viewAlbums: "media-album-cover",
        edit: "document-edit", setPlayCount: "view-media-playcount", hideEssentials: "view-hidden", showEssentials: "view-visible",
        deleteTag: "edit-delete", reportJunk: "dialog-warning", move: "folder-symbolic", copy: "edit-copy", saveLocal: "document-save",
        saveMix: "document-save", deletePlaylist: "edit-delete", removeQueue: "list-remove", dismiss: "list-remove",
        ban: "dialog-cancel", unban: "dialog-ok-apply", contributeEssentials: "internet-services",
        arcDownload: "folder-download", arcRemoveDownload: "edit-delete-remove"
    })

    // Roon's entries as drawn: { id, label, icon, call, link, ... }. `link` is Roon's `open` (navigation); the queue ⋮'s
    // switches bring checkable / checked / enabled, its pickers `picker`, the debug id `copy`.
    function normalize(menu, k) {
        const out = [];
        const src = menu && menu.entries ? menu.entries : [];
        for (let i = 0; i < src.length; i++) {
            const e = src[i];
            out.push({ id: e.id, label: e.label || "", icon: host.icons[e.id] || "", call: e["call"] ? e["call"] : null, link: e["open"] ? e["open"] : null,
                       checkable: !!e.checkable, checked: !!e.checked, enabled: e.enabled !== false, picker: e.picker || "", copy: e.copy || "",
                       oid: e.oid || "", plays: e.plays || 0 });
        }
        if (!menu)
            return out;
        // After Roon's list, Roon's play actions for rows that have no play button of their own (the doc allows them there).
        const x = host.playExtras(k);
        if (x.length)
            out.push({ separator: true });
        for (let j = 0; j < x.length; j++)
            out.push(x[j]);
        return out;
    }

    readonly property var playIcons: ({ now: "media-playback-start", next: "media-skip-forward", queue: "media-playlist-append", shuffle: "media-playlist-shuffle",
                                        radio: "radio", nowFromHere: "media-playback-start", nextFromHere: "media-skip-forward", queueFromHere: "media-playlist-append" })
    // Roon's play actions on rows that have no play button of their own; Roon's own entries stay first and unbroken.
    function playExtras(k) {
        const ctx = host.context, x = [];
        if (host.isSel)
            return x;
        const hasPlay = !!host.hint.header || ctx === "albumPage" || ctx === "albumTrack" || ctx === "workPage" || ctx === "nowPlaying" || ctx === "queue";
        if (hasPlay)
            return x;
        // Roon's own list for this item (play_button_logic, loomd's trackMenu.menu.play): labels, order, from-here.
        const rp = host.menuData && host.menuData.play;
        if (Ui.isList(rp)) {
            if (rp.length === 0 && k !== "queue") {
                x.push({ id: "x:noplay", label: "No Play actions available", enabled: false });
                x.push({ id: "x:playsettings", label: "Visit Settings to customize Play actions.", icon: "configure" });
            }
            for (const e of rp)
                x.push({ id: "x:play:" + e.how, label: e.how === "queue" ? Ui.queueLabel() : e.label, icon: host.playIcons[e.how] || "media-playback-start" });
            return x;
        }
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

    function navigate(entry) {
        const l = entry.link;
        if (!l)
            return;
        if (l.url) { Qt.openUrlExternally(l.url); return; }   // test runs only log it (main.cpp)
        if (l.page === "album") Router.go("album", String(l.key));
        else if (l.page === "work") Router.go("work", String(l.key));
        else if (l.page === "artist") {
            // loomd names the PerformerId (`key`) when it knows it, else the object (`oid`) and the page opens through that.
            if (l.key) Router.go("artist", String(l.key));
            else Router.window.openArtistByOid(String(l.oid));
        } else if (l.page === "tracks" || l.page === "albums") {
            const view = { focus: [{ column: host.menuKind === "composer" ? "composers" : "performers", id: String(l.performer), text: host.name(), exclude: false }], favorites: false, filter: "" };
            if (l.page === "albums") Roon.setAlbumsView(view);
            else Roon.setBrowserView("tracks", view);
            Router.window.showPage(l.page, "");
        }
    }

    // What an entry of the selection's menu does: its own call when loomd built one, else the call for the whole selection.
    function sendSel(method, extra) { Roon.muse(method, Object.assign({ kind: host.callKind() }, extra || ({}), host.selArgs)); }
    function triggerSel(entry) {
        const id = String(entry.id), k = host.menuKind;
        switch (id) {
        case "addTag":
            tagPicker.openFor("", host.menuKind, "", host.selArgs);
            return;
        case "export":
            if (entry.call) host.send(entry.call); else host.sendSel("itemExport");
            exportLoader.active = true;
            exportLoader.item.open();
            return;
        case "edit":
            host.closeMenu();
            multiEditor.openFor(host.callKind(), host.selArgs);
            return;
        case "deleteTag":
            host.confirmDeleteMany("tag", host.selArgs, host.selCount);
            return;
        case "deletePlaylist":
            host.confirmDeleteMany("playlist", host.selArgs, host.selCount);
            return;
        case "ban":
        case "unban":
            if (entry.call) host.send(entry.call); else host.sendSel("itemAction", { action: id, args: ({}) });
            host.closeMenu();
            return;
        default:
            if (entry.call) host.send(entry.call);
            else console.warn("Selection menu: nothing to do for", id);
            host.closeMenu();
        }
    }
    function trigger(entry) {
        const id = String(entry.id), k = host.menuKind, t = host.t, oid = host.itemOid();
        if (entry.link) { host.navigate(entry); return; }
        if (host.isSel) { host.triggerSel(entry); return; }
        if (entry.picker === "queueScope" || id.startsWith("radio")) { host.queueEntry(id, entry); return; }
        if (id.startsWith("x:play:")) { host.play(id.substring(7)); return; }
        if (id === "x:playsettings") { host.closeMenu(); if (Router.window) Router.window.go("settings", { section: "playactions" }); return; }
        switch (id) {
        case "addTag":
            tagPicker.openFor("", k === "composer" ? "artist" : k, oid);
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
            // Roon's link variant: dialog_share_link (Copy link, Email; Mastodon, Bluesky).
            host.send(entry.call);
            shareLoader.active = true;
            shareLoader.item.openFor(t.menu ? t.menu.header : {});
            return;
        case "share": {
            // Roon's dialog variant (no link sharing on this Core): the image card of that album / track / artist.
            const ca = entry.call && entry.call.args ? entry.call.args : ({});
            host.closeMenu();
            shareCard.openFor(ca.kind || k, ca.oid || oid);
            return;
        }
        case "export":
            host.send(entry.call);
            exportLoader.active = true;
            exportLoader.item.open();
            return;
        case "edit":
            host.closeMenu();
            host.edit(k, oid);
            return;
        case "setPlayCount":
            const track = host.name();
            host.closeMenuThen(() => playCount.openFor(String(entry.oid), track, entry.plays));
            return;
        case "move": host.openMovePlaylist(oid); return;
        case "copy": plDialogs.openCopyPlaylist(oid); return;   // Roon: the folder browser as "Copy playlist" / "Copy here"
        case "deletePlaylist": host.confirmDeletePlaylist(oid, host.name()); return;
        case "deleteTag": host.confirmDeleteTag(oid, host.name()); return;
        case "arcDownload":          // Loom ARC: asks first on a metered connection
            ArcApi.download(entry.call.args.objectType, entry.call.args.objectId);
            host.closeMenu();
            return;
        case "arcRemoveDownload":
            ArcApi.removeDownload(entry.call.args.objectType, entry.call.args.objectId);
            host.closeMenu();
            return;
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
        else if (k === "artist" || k === "composer" || k === "work")
            editor.openFor(k, oid);     // Roon's "Artist editor" / "Composition editor" (editLoad kind artist|composer|work)
        else if (k === "playlist")
            host.openEditPlaylist(oid);
        else if (k === "genre")
            genreEditorDlg.openFor(host.name(), oid);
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
        if (host.isSel) {
            host.sendSel("itemAction", { action: String(host.menuData.header ? host.menuData.header.heart : "favorite"), args: ({}) });
            host.closeMenu();
            return;
        }
        Roon.itemAction(host.callKind(), host.itemOid(), String(host.menuData.header ? host.menuData.header.heart : "favorite"), {});
        host.closeMenu();
    }

    // The three tiles.
    function quickSel(id) {
        const tile = (host.menuData.quick || []).find(q => q.id === id);
        host.closeMenu();
        if (id === "playlist") {
            picker.openFor(host.callKind(), "", {}, host.callKind() !== "artist", host.selArgs);
        } else if (id === "tag") {
            tagPicker.openFor("", host.menuKind, "", host.selArgs);
        } else if (tile && tile.call) {
            host.send(tile.call);      // library (previewDelete) and Listen Later come with their call
        } else if (id === "library") {
            if (tile && tile.selected) host.sendSel("previewDelete"); else host.sendSel("itemAction", { action: "addLibrary", args: ({}) });
        } else if (id === "listenLater") {
            host.sendSel("itemAction", { action: tile && tile.selected ? "removeListenLater" : "listenLater", args: ({}) });
        }
    }
    function quick(id) {
        if (host.isSel) { host.quickSel(id); return; }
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
            tagPicker.openFor("", host.callKind(), oid);
        }
    }

    // ---------------------------------------------------------------------------------- the queue's own ⋮
    // Roon's queue picker comes first for the three pickers; the radio switches send the call loomd built (it flips the
    // value); the debug id goes to the clipboard.
    function queueEntry(id, entry) {
        if (entry.picker === "queueScope") {
            queueScope.openFor(id === "queuePlaylist" ? "playlist" : id === "queueTag" ? "tag" : "export");
            return;
        }
        if (entry.call) { host.send(entry.call); host.closeMenu(); return; }
        if (entry.copy) {
            clip.text = entry.copy;
            clip.selectAll();
            clip.copy();
            if (Router.window) Router.window.showPassiveNotification("Copied to clipboard");
            host.closeMenu();
        }
    }
    function queueScopeChosen(purpose, scope) {
        if (purpose === "playlist") picker.openFor("queueAll", "", { scope: scope }, true);
        else if (purpose === "tag") tagPicker.openForQueue(scope);
        else { Roon.exportQueue(scope); exportLoader.active = true; exportLoader.item.open(); }
    }
    QueueScopeDialog { id: queueScope; onChosen: (purpose, scope) => host.queueScopeChosen(purpose, scope) }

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
        onClosed: { const next = host.afterDrawer; host.afterDrawer = null; if (next) next(); }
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
        footerActions: [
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
    MultiEditDialog { id: multiEditor }
    MergeDialog { id: mergeDialog }
    HistoryEditorDialog { id: historyEditor }
    function openEditor(kind, oid) { editor.openFor(kind, oid); }
    // Roon's metadata wizard (album Options: identify), track grouping editor and file tags (editors/*.qml).
    IdentifyWizard { id: identifyWizard }
    AlbumizerWindow { id: albumizerWindow }
    FileTagsDialog { id: fileTagsDialog }
    ShareCardDialog { id: shareCard }
    function openShareCard(kind, oid) { shareCard.openFor(kind, oid); }
    // "ctx@shotShareCard@album~13863" (screenshot hooks cannot carry two arguments).
    function shotShareCard(spec) { const p = String(spec || "album~13863").split("~"); shareCard.openFor(p[0], p[1] || ""); }
    function shotShareLink(spec) { const p = String(spec || "album~13863").split("~"); openShare(p[0], p[1] || ""); }
    function shotExportCalls() { exportLoader.active = true; exportLoader.item.shotExportCalls(); }
    function shotExport(spec) { const p = String(spec || "album~13863").split("~"); Roon.muse("itemExport", { kind: p[0], oid: p[1] || "" }); exportLoader.active = true; exportLoader.item.open(); }
    function openIdentify(albumOid) { identifyWizard.openFor(albumOid); }
    function openAlbumizer(args) { albumizerWindow.openFor(args); }       // {albums: [oid...]} or {tracks: [oid...]}
    function openFileTags(tags, title) { fileTagsDialog.openFor(tags, title); }
    // Screenshot hooks of the editors ("ctx@shotEditor@album~13863~options", "ctx@shotMultiEdit@track~7000,7001").
    function shotEditor(spec) { if (typeof editor.shot === "function") editor.shot(spec); }
    function shotMultiEdit(spec) { if (typeof multiEditor.shot === "function") multiEditor.shot(spec); }
    function shotDelete(step) { deleteFlow.shot(step); }          // "ctx@shotDelete@items"
    // "ctx@shotFolderBar@2": a folder page (the snapshot's folder rows) with n tracks ticked.
    function shotFolderBar(n) {
        const it = Router.window.openFolder("shot", "");
        Qt.callLater(() => { if (it && it.shotBar) it.shotBar(Number(n) || 2); });
    }
    function shotDeleteOne(what) { if (what === "tag") confirmDeleteTag("1", "Road trip"); else confirmDeletePlaylist("29730", "Songs for driving"); }
    function openMultiEdit(kind, selection) { multiEditor.openFor(kind, selection); }
    function openMerge(kind, selection) { mergeDialog.openFor(kind, selection); }
    function openHistoryEditor(selection, count, done) { historyEditor.openFor(selection, count, done); }

    // The selection bar's own confirms (Remove on a playlist, Delete on playlists and tags), in Roon's words: loomd gives the
    // title, the text and which buttons. `done` runs when the user says yes.
    property var barDone: null
    function openBarConfirm(spec, done) {
        barDone = done;
        const del = spec.buttons === "DELETECANCEL";
        barConfirm.title = spec.confirmTitle || "";
        barConfirm.subtitle = spec.confirmText || "";
        barConfirm.yesText = del ? (spec.label || "Delete") : "Yes";
        barConfirm.noText = del ? "Cancel" : "No";
        barConfirm.destructive = del || spec.label === "Remove";
        barConfirm.open();
    }
    Kirigami.PromptDialog {
        id: barConfirm
        property string yesText: "Yes"
        property string noText: "No"
        property bool destructive: false
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: barConfirm.noText; icon.name: "dialog-cancel"; onTriggered: barConfirm.close() },
            Kirigami.Action {
                text: barConfirm.yesText
                icon.name: barConfirm.destructive ? "edit-delete" : "dialog-ok"
                onTriggered: { barConfirm.close(); if (host.barDone) host.barDone(); host.barDone = null; }
            }
        ]
    }
    // Delete tag / Delete playlist on a list menu: Roon's confirm for several, then deleteTags / deletePlaylists.
    function confirmDeleteMany(what, selection, n) {
        const tag = what === "tag";
        const spec = {
            confirmTitle: tag ? (n === 1 ? "Delete 1 tag" : "Delete " + n + " tags") : (n === 1 ? "Delete 1 playlist" : "Delete " + n + " playlists"),
            confirmText: tag ? "Are you sure you want to delete " + n + " tags?" : "Are you sure you want to delete " + n + " playlists?\n\nDeleting playlists cannot be undone.",
            buttons: tag ? "YESNO" : "DELETECANCEL", label: "Delete" };
        host.closeMenu();
        host.openBarConfirm(spec, () => { Roon.muse(tag ? "deleteTags" : "deletePlaylists", selection); if (host.selDone) host.selDone(); });
    }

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
        footerActions: [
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
                visible: String(Roon.tagInfo.oid || Roon.tagInfo.id || "") === renameTagDialog.oid && !Roon.tagInfo.smart && Roon.features.playlistTools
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
        // Roon's confirm_and_delete_playlists for one playlist (Delete / Cancel).
        deleteDialog.title = "Delete 1 playlist";
        deleteDialog.subtitle = "Are you sure you want to delete the playlist \"" + (title || "") + "\"?\n\nDeleting playlists cannot be undone.";
        deleteDialog.yesText = "Delete";
        deleteDialog.noText = "Cancel";
        deleteDialog.open();
    }
    function confirmDeleteTag(oid, name) {
        deleteDialog.what = "tag";
        deleteDialog.oid = oid;
        // Roon's confirm_and_delete_tags for one tag (Yes / No).
        deleteDialog.title = "Delete 1 tag";
        deleteDialog.subtitle = "Are you sure you want to delete the tag \"" + (name || "") + "\"?";
        deleteDialog.yesText = "Yes";
        deleteDialog.noText = "No";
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
        property string yesText: "Delete"
        property string noText: "Cancel"
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: deleteDialog.noText; icon.name: "dialog-cancel"; onTriggered: deleteDialog.close() },
            Kirigami.Action {
                text: deleteDialog.yesText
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
        footerActions: [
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
