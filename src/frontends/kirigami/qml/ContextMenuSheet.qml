import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Every ⋯ menu (Roon's add menu: DMS TrackMenu), plus what hangs off it: tag picker, playlist
// picker, lyrics / credits / file info sheet, and the confirmations. The menu is a Controls.Menu
// under its ⋯ button on desktop and a bottom drawer on phones. Kinds: track (library or
// streaming), album, artist, work, playlist, queue (a queue row), queueAll (the queue's own ⋯).
// hint.context ("album", "playlist", "tracks") drops what Roon leaves out there.
Item {
    id: host

    readonly property var t: Roon.trackMenu || ({})
    property string kind: "track"
    property string oid: ""
    property var hint: ({})
    readonly property string menuKind: t.kind || kind
    readonly property string context: String(t.context || hint.context || "")
    readonly property bool trackLike: menuKind === "track" || menuKind === "queue"
    readonly property bool streaming: !!t.service && !t.inLibrary
    readonly property bool phone: !!Router.window && (Router.window.compact || Kirigami.Settings.isMobile)
    // Roon's entries for the open kind, in Roon's order (icons are the Breeze names).
    readonly property var entries: buildEntries()

    // anchor: the ⋯ button the menu came from. Without one the focused button (the one just
    // clicked) is used, or the window's top centre.
    function openItemMenu(kind, oid, hint, anchor) {
        host.kind = kind || "track";
        host.oid = oid || "";
        host.hint = hint || ({});
        Roon.itemMenu(host.kind, host.oid, host.hint);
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
        host.kind = kind || "track";
        host.oid = oid || "";
        host.hint = hint || ({});
        Roon.itemMenu(host.kind, host.oid, host.hint);
        if (host.phone)
            drawer.open();
        else
            desktopMenu.showAtPoint(item, x, y);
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

    function buildEntries() {
        const t = host.t, k = host.menuKind, ctx = host.context, e = [];
        const streaming = host.streaming, artists = t.artists || [];
        const sep = () => { if (e.length && !e[e.length - 1].separator) e.push({ separator: true }); };
        if (k === "queueAll") {
            e.push({ icon: "edit-clear-list", text: "Clear upcoming", action: "clearUpcoming" });
            e.push({ icon: "edit-clear-all", text: "Clear all", action: "clearAll" });
            const up = t.upcoming || 0, prev = t.previous || 0;
            const adds = [];
            if (up > 0) adds.push({ icon: "media-playlist-append", text: "Add " + (up === 1 ? "1 upcoming item" : up + " upcoming items") + " to a playlist…", action: "addScope:upcoming" });
            if (prev > 0) adds.push({ icon: "media-playlist-append", text: "Add " + (prev === 1 ? "1 previously queued item" : prev + " previously queued items") + " to a playlist…", action: "addScope:previous" });
            adds.push({ icon: "media-playlist-append", text: "Add everything in the queue to a playlist…", action: "addScope:all" });
            // Add to tag and Export take the same three scopes.
            const tags = [], exp = [];
            const scopes = [["upcoming", up, up === 1 ? "1 upcoming item" : up + " upcoming items"], ["previous", prev, prev === 1 ? "1 previously queued item" : prev + " previously queued items"],
                            ["all", up + prev + (t.current ? 1 : 0), "everything in the queue"]];
            for (const s of scopes) {
                if (s[0] !== "all" && s[1] <= 0)
                    continue;
                tags.push({ icon: "tag", text: "Add " + s[2] + " to a tag…", action: "tagScope:" + s[0] });
                exp.push({ icon: "document-export", text: "Export " + s[2] + "…", action: "exportScope:" + s[0] });
            }
            adds.push.apply(adds, tags);
            adds.push.apply(adds, exp);
            const ri = Roon.radioInfo || ({}), radio = [];
            if (ri.supportsExplicitFilter)
                radio.push({ icon: "dialog-cancel", text: "Filter explicit content in Roon Radio", action: "radioExplicit", checkable: true, checked: !!ri.explicitFilter });
            if (ri.supportsLibraryOnly)
                radio.push({ icon: "folder-music", text: "Limit Roon Radio to library", action: "radioLibrary", checkable: true, checked: !!ri.libraryOnly });
            if (ri.debugId)
                radio.push({ icon: "edit-copy", text: "Copy Roon Radio Debug ID", action: "radioDebug" });
            return adds.concat([{ separator: true }], e, radio.length ? [{ separator: true }].concat(radio) : []);
        }
        if (k === "queue") {
            if (!t.current)
                e.push({ icon: "media-playback-start", text: "Play this now", action: "playNow" });
            e.push({ icon: "media-playlist-play", text: "Play from here", action: "playFromHere" });
            e.push({ icon: "list-remove", text: "Remove from queue", action: "remove" });
            sep();
        }
        if (host.trackLike) {
            if (!streaming)
                e.push({ icon: "tag", text: "Add to tag…", action: "tag" });
            if (ctx === "playlist" && t.inEditablePlaylist && t.playlistItem)
                e.push({ icon: "list-remove", text: "Remove from playlist", action: "removeFromPlaylist", args: { item: t.playlistItem } });
            if (!streaming && t.hasLyrics)
                e.push({ icon: "view-media-lyrics", text: "View lyrics…", action: "lyrics" });
            if (!streaming && ctx !== "tracks")
                e.push({ icon: "user-identity", text: "View credits…", action: "credits" });
            if (t.workKey && ctx !== "tracks")
                e.push({ icon: "view-media-track", text: "Go to composition", action: "go:work:" + t.workKey });
            if (ctx !== "album") {
                if (t.albumKey)
                    e.push({ icon: "media-album-cover", image: t.image || "", text: "Go to album", action: "go:album:" + t.albumKey });
                for (const a of artists)
                    e.push({ icon: "view-media-artist", text: "Go to " + a.name, action: "go:artist:" + a.key });
            }
            if (!streaming)
                e.push({ icon: "documentinfo", text: "View file info…", action: "fileInfo" });
            else if (k === "track" && String(t.service || "").toLowerCase() === "tidal")
                e.push({ icon: "documentinfo", text: "View TIDAL info…", action: "fileInfo" });
            if (t.local)
                e.push({ icon: "folder-open", text: "Go to folder", action: "goFolder" });
            if (!streaming && k === "track")
                e.push({ icon: "document-edit", text: "Edit track…", action: "edit", description: "Opens Roon's track editor." });
            if (t.local)
                e.push({ icon: "edit-delete", text: "Delete…", action: "previewDelete" });
            if (t.inLibrary && t.service)
                e.push({ icon: "edit-delete", text: "Remove from library…", action: "removeLibrary" });
            e.push({ icon: "dialog-cancel", text: t.banned ? "Unban this track" : "Ban this track", action: t.banned ? "unban" : "ban" });
            if (k === "track")
                e.push({ icon: "emblem-shared", text: "Share…", action: "share" });
            if (!streaming && k === "track")
                host.libraryEntries(e, "track", sep);
            if (k === "queue")
                return e;
            sep();
            e.push({ icon: "media-playback-start", text: "Play now", action: "now" });
            e.push({ icon: "media-skip-forward", text: "Add next", action: "next" });
            e.push({ icon: "media-playlist-append", text: "Queue", action: "queue" });
            e.push({ icon: "radio", text: "Start radio", action: "radio" });
        } else if (k === "album") {
            e.push({ icon: "tag", text: "Add to tag…", action: "tag" });
            if (t.local)
                e.push({ icon: "folder-open", text: "Go to folder", action: "goFolder" });
            if (t.local)
                e.push({ icon: "edit-delete", text: "Delete…", action: "previewDelete" });
            if (t.inLibrary && t.service)
                e.push({ icon: "edit-delete", text: "Remove from library…", action: "removeLibrary" });
            e.push({ icon: "dialog-cancel", text: t.banned ? "Unban this album" : "Ban this album", action: t.banned ? "unban" : "ban" });
            e.push({ icon: "emblem-shared", text: "Share…", action: "share" });
            if (t.inLibrary !== false)
                e.push({ icon: "document-edit", text: "Edit album…", action: "edit", description: "Opens Roon's album editor." });
            host.libraryEntries(e, "album", sep);
            sep();
            e.push({ icon: "media-playlist-shuffle", text: "Shuffle", action: "play:shuffle" });
            e.push({ icon: "media-skip-forward", text: "Add next", action: "play:next" });
            e.push({ icon: "media-playlist-append", text: "Queue", action: "play:queue" });
            e.push({ icon: "radio", text: "Start radio", action: "play:radio" });
            if (artists.length)
                sep();
            for (const a of artists)
                e.push({ icon: "view-media-artist", text: "Go to " + a.name, action: "go:artist:" + a.key });
        } else if (k === "artist") {
            e.push({ icon: "tag", text: "Add to tag…", action: "tag" });
            if (t.artistOid)
                e.push({ icon: "media-album-cover", text: "View albums in library", action: "artistAlbums" });
            if (t.artistName)
                e.push({ icon: "view-media-track", text: "View tracks in library", action: "artistTracks" });
            e.push({ icon: "dialog-cancel", text: t.banned ? "Unban this artist" : "Ban this artist", action: t.banned ? "unban" : "ban" });
            e.push({ icon: "emblem-shared", text: "Share…", action: "share" });
        } else if (k === "work") {
            e.push({ icon: "tag", text: "Add to tag…", action: "tag" });
            e.push({ icon: "dialog-cancel", text: t.banned ? "Unban this composition" : "Ban this composition", action: t.banned ? "unban" : "ban" });
            sep();
            e.push({ icon: "media-playback-start", text: "Play now", action: "play:now" });
            e.push({ icon: "media-skip-forward", text: "Add next", action: "play:next" });
            e.push({ icon: "media-playlist-append", text: "Queue", action: "play:queue" });
        } else if (k === "playlist") {
            if (!t.service)
                e.push({ icon: "tag", text: "Add to tag…", action: "tag" });
            if (t.editable) {
                e.push({ icon: "document-edit", text: "Edit…", action: "editPlaylist" });
                e.push({ icon: "folder", text: "Move to folder…", action: "movePlaylist" });
            }
            e.push({ icon: "edit-copy", text: "Copy…", action: "copy" });
            if (t.deletable)
                e.push({ icon: "edit-delete", text: "Delete playlist", action: "delete" });
            sep();
            e.push({ icon: "media-playback-start", text: "Play now", action: "play:now" });
            e.push({ icon: "media-playlist-shuffle", text: "Shuffle", action: "play:shuffle" });
            e.push({ icon: "media-skip-forward", text: "Add next", action: "play:next" });
            e.push({ icon: "media-playlist-append", text: "Queue", action: "play:queue" });
        }
        return e;
    }

    // Visibility in Roon (hide / unhide) and, for local files, Your file (rescan, re-identify, re-analyze).
    // Roon's wording and descriptions; the Unhide entry belongs where the item is hidden.
    function libraryEntries(e, what, sep) {
        const t = host.t, album = what === "album", local = !!t.local;
        sep();
        e.push({ header: "Visibility in Roon" });
        if (t.hidden)
            e.push({ icon: "view-visible", text: album ? "Unhide album" : "Unhide track", action: "unhide",
                     description: album ? "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings."
                                        : "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings." });
        else
            e.push({ icon: "view-hidden", text: album ? "Hide album" : "Hide track", action: "hide",
                     description: album ? "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings."
                                        : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings." });
        if (!local)
            return;
        e.push({ header: "Your file" });
        e.push({ icon: "view-refresh", text: album ? "Rescan album" : "Rescan track", action: "file:libReScan",
                 description: album ? "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."
                                    : "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder." });
        e.push({ icon: "edit-find", text: album ? "Re-identify album" : "Re-identify track", action: "file:libReIdentify",
                 description: "Tries to match these " + (album ? "albums" : "tracks") + " to Roon's database, just like a new import. This will not affect any edits you've made previously." });
        e.push({ icon: "tools-check-spelling", text: album ? "Re-analyze album" : "Re-analyze track", action: "file:libReAnalyze",
                 description: album ? "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis."
                                    : "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." });
    }

    // What the menu is about, read before it closes (the Core resets the menu's subject after).
    function act(action, args) {
        const k = host.menuKind, id = host.t.oid || host.oid;
        host.closeMenu();
        Roon.itemAction(k, id, action, args || {});
    }

    function trigger(entry) {
        // An album menu from the open page's own ⋯ has no oid of its own: it is the open album.
        const a = entry.action, k = host.menuKind, t = host.t;
        const id = host.t.oid || host.oid || (k === "album" ? String(Roon.album.oid || "") : "");
        if (a.startsWith("go:album:")) { Router.go("album", a.substring(9)); return; }
        if (a.startsWith("go:artist:")) { Router.go("artist", a.substring(10)); return; }
        if (a.startsWith("go:work:")) { Router.go("work", a.substring(8)); return; }
        if (a === "tag") { tagPicker.openFor("", k, id); return; }
        if (a === "share") {
            // The Core makes the link for the menu's own item (an empty oid: the open page's).
            host.openShare(k === "queue" ? "track" : k, k === "queue" ? (t.trackOid || host.hint.trackOid || "") : id);
            return;
        }
        if (a === "goFolder") { Roon.goToFolder(k === "album" ? "album" : "track", k === "queue" ? (t.trackOid || host.hint.trackOid || "") : id); return; }
        if (a === "removeLibrary" || a === "previewDelete") {
            // The delete flow (DeleteFlowDialog) opens when loomd answers with deletePreview. A queue row
            // is its track; an empty oid is the open album, which loomd resolves itself.
            const dk = k === "queue" ? "track" : k, doid = k === "queue" ? (t.trackOid || host.hint.trackOid || "") : id;
            if (Roon.mock) Roon.requestRemoveFromLibrary(dk, doid);
            else Roon.muse("previewDelete", { kind: dk, oid: doid });
            return;
        }
        if (a === "hide" || a === "unhide") {
            Roon.muse("libHide", { kind: k === "album" ? "album" : "track", oids: [k === "queue" ? (t.trackOid || host.hint.trackOid || "") : id], hide: a === "hide" });
            host.closeMenu();
            return;
        }
        if (a.startsWith("file:")) {
            Roon.muse(a.substring(5), { kind: k === "album" ? "album" : "track", oids: [k === "queue" ? (t.trackOid || host.hint.trackOid || "") : id] });
            host.closeMenu();
            return;
        }
        if (a === "edit") {
            host.closeMenu();
            editor.openFor(k === "album" ? "album" : "track", k === "queue" ? (t.trackOid || host.hint.trackOid || "") : id);
            return;
        }
        if (a === "radioExplicit") { Roon.muse("setRadioExplicitFilter", { on: !entry.checked }); return; }
        if (a === "radioLibrary") { Roon.muse("setRadioLibraryOnly", { on: !entry.checked }); return; }
        if (a === "radioDebug") {
            clip.text = (Roon.radioInfo || {}).debugId || "";
            clip.selectAll();
            clip.copy();
            if (Router.window) Router.window.showPassiveNotification("Copied to clipboard");
            return;
        }
        if (a === "artistAlbums") {
            Roon.setAlbumsView({ focus: [{ column: "performers", id: t.artistOid || "", text: t.artistName || "", exclude: false }], favorites: false, filter: "" });
            Router.window.showPage("albums", "");
            return;
        }
        if (a === "artistTracks") {
            host.pendingTrackFilter = t.artistName || "";
            Router.window.showPage("tracks", "");
            filterTimer.restart();
            return;
        }
        if (a === "editPlaylist") { host.openEditPlaylist(id); return; }
        if (a === "movePlaylist") { host.openMovePlaylist(id); return; }
        if (a.startsWith("tagScope:")) { tagPicker.openForQueue(a.substring(9)); return; }
        if (a.startsWith("exportScope:")) { Roon.exportQueue(a.substring(12)); exportLoader.active = true; exportLoader.item.open(); return; }
        if (a.startsWith("addScope:")) { picker.openFor("queueAll", "", { scope: a.substring(9) }, true); return; }
        if (a === "copy") { host.openCopyPlaylist(id, t.title || host.hint.title || ""); return; }
        if (a === "delete") { host.confirmDeletePlaylist(id, t.title || host.hint.title || ""); return; }
        if (a === "clearUpcoming" || a === "clearAll") { Roon.clearQueue(a === "clearAll"); return; }
        if (a.startsWith("play:")) {
            const how = a.substring(5);
            // Always the menu's own item, never the open page: the album's key comes with the menu
            // (or the cell that opened it); an empty oid means the open page's own menu.
            if (k === "album") Roon.playAlbum(t.albumKey || host.hint.albumKey || (host.oid === "" ? Roon.album.key || "" : ""), how);
            else if (k === "playlist") Roon.playPlaylist(how, "", id);
            else if (k === "work") Roon.playWork(how, id);
            return;
        }
        host.act(a, entry.args);
    }
    function quick(action) {
        const k = host.menuKind, id = host.t.oid || host.oid;
        if (action === "playlist")
            picker.openFor(k, id, {}, k !== "artist" && k !== "playlist");
        else
            Roon.itemAction(k, id, action, {});
    }

    property string pendingTrackFilter: ""
    Timer {
        id: filterTimer
        interval: 400
        onTriggered: Roon.loadList("tracks", { filter: host.pendingTrackFilter })
    }

    ItemMenuDesktop {
        id: desktopMenu
        t: host.t
        kind: host.menuKind
        entries: host.entries
        onEntryTriggered: entry => host.trigger(entry)
        onQuickChosen: action => host.quick(action)
        onHeartClicked: host.act(host.t.favorite ? "unfavorite" : "favorite")
    }
    ItemMenuDrawer {
        id: drawer
        t: host.t
        kind: host.menuKind
        entries: host.entries
        onEntryTriggered: entry => host.trigger(entry)
        onQuickChosen: action => host.quick(action)
        onHeartClicked: host.act(host.t.favorite ? "unfavorite" : "favorite")
    }

    // Go to folder resolves in the Core, then the folder opens here.
    Connections {
        target: Roon
        function onFolderResolved(location, path) { if (Router.window) Router.window.openFolder(location, path); }
    }

    // Create tag
    Kirigami.Dialog {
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
    Kirigami.Dialog {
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
