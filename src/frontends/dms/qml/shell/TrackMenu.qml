import QtQuick
import QtQuick.Controls.Basic
import Loom

// Every ⋯ / right-click / long-press item menu, drawn from what loomd sends: `trackMenu.menu` is Roon's own add menu
// (docs/ipc-protocol.md "Item menus (Roon's entries and order)"). It has a header (the object and its heart), Roon's three
// quick-action tiles (Add to library, Add to playlist, Add to Listen Later) and the entries as Roon lists them, already
// filtered and in Roon's order, with Roon's own labels. This file only draws them and maps each entry id to its handler.
// Kinds: track, album, artist, composer, work, performance, playlist, tag, genre, station, mix, queue (a queue row) and
// queueAll (the queue's own ⋮, which Roon builds itself: loomd sends no menu for it).
// Play actions are not part of Roon's menu (they live on the play button's own menu). Rows that have no play button here
// get them after Roon's entries, never between them; so do the library edits DMS has no selection bar for.
Popup {
    id: root
    focus: true
    readonly property var t: Roon.trackMenu
    readonly property string kind: t.kind || "track"
    // What the opener told loomd (context, playlistItem, tagOid, credited, ...), kept here: Roon needs it again for some entries.
    property var hint: ({})
    readonly property string context: hint.context || ""
    // loomd's menu; the queue's ⋮ has none from loomd, so it is built here from Roon's own list.
    readonly property var menu: kind === "queueAll" ? queueAllMenu() : (t.menu || null)
    readonly property var head: menu && menu.header ? menu.header : ({})
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal viewArtistAlbums(string oid, string name)
    signal viewArtistTracks(string name)
    signal editPlaylist(string oid)
    signal movePlaylist(string oid)
    signal addToPlaylist(string kind, string oid, var args, bool canCreate)
    signal editTags(string kind, string oid)
    signal askName(string kind, string oid, string action, string title, string name)
    signal confirmDelete(string kind, string oid, string name)
    signal toast(string text)
    // Share... and Export... of one item; the queue's own Add to a playlist / tag / Export open Roon's queue picker first.
    signal shareRequested(string kind, string oid, string title)
    signal exportRequested(string kind, string oid, string title)
    signal queuePicker(string what)
    // Edit...: track and album editor, a tag's rename, a genre's editor, a station's editor.
    signal editRequested(string kind, string oid)
    signal renameTag(string oid, string name)
    signal deleteTag(string oid, string name)
    signal editGenre(string name)
    signal editStation(string key)
    signal removeStation(string oid, string title)
    // The object id library edits name: an album menu opened from the page's header has an empty one (the open album).
    readonly property string editOid: kind === "queue" ? (t.trackOid || "") : (t.oid || (kind === "album" ? (Roon.album.oid || "") : ""))
    // The menu map has no `hidden`: the page that opened it hands it over in the hint, else it is read from
    // the open album (its own tracks, or the album itself).
    readonly property bool hiddenNow: {
        if (t.hidden !== undefined)
            return !!t.hidden;
        const o = kind === "queue" ? (t.trackOid || "") : (t.oid || "");
        if (kind === "track") {
            for (const r of (Roon.album.tracks || []))
                if (r.oid === o)
                    return !!r.hidden;
            return false;
        }
        if (kind === "album")
            return (o === "" || o === Roon.album.oid || (!!t.albumKey && t.albumKey === Roon.album.key)) && !!Roon.album.hidden;
        return false;
    }
    ClipboardHelper { id: clip }
    function copyText(text) { clip.copy(text); toast("Copied to clipboard."); }

    // Where the menu wants its top-right corner (under the ⋯ it came from) and the button's height
    // (to flip above when below doesn't fit). Artist rows arrive after it opens, so x/y are bindings.
    property point anchorPoint
    property real anchorHeight: 0
    // true: the menu's top-left corner is the pointer (right-click / long-press); false: its
    // top-right corner hangs under a ⋯ button.
    property bool atPointer: false
    // Phone widths: a bottom sheet over a scrim, like the rest of the shell's sheets. This is Roon's `smallscreen` too.
    readonly property bool sheet: parent ? parent.width < 600 : false

    // Roon's opener flags per page. A page that knows better passes its own hint.context; the rest get what the page
    // they sit on would say (pageContext, set by Main from the current page), and cells in grids and shelves are
    // Roon's browser selection ("grid").
    property string pageContext: ""
    function defaultContext(k) {
        if (k === "queue") return "queue";
        if (k === "queueAll") return "";
        if (k === "track") return pageContext !== "" ? pageContext : "tracks";
        return "grid";
    }
    // Asks loomd for the menu; the popup shows when it arrives (or after a moment, with what the row already knew).
    property bool waiting: false
    // loomd (or a Core that is gone, or --mock) never answered: say so instead of spinning for ever.
    property bool gaveUp: false
    Timer { id: giveUpTimer; interval: 4000; onTriggered: root.gaveUp = true }
    function prepare(k, oid, h) {
        gaveUp = false;
        giveUpTimer.restart();
        const hh = Object.assign({}, h || {});
        if (!hh.context)
            hh.context = defaultContext(k);
        hh.smallscreen = sheet;
        root.hint = hh;
        // A genre's tag picker takes the open genre page, so a genre row opens its genre first.
        if (k === "genre" && hh.genreName)
            Roon.openGenre(hh.genreName);
        Roon.itemMenu(k, oid || "", hh);
    }
    function show() {
        if (root.kind === "queueAll" || !!root.t.menu || Roon.mock) {
            root.open();
            return;
        }
        waiting = true;
        waitTimer.restart();
    }
    Timer { id: waitTimer; interval: 900; onTriggered: { if (root.waiting) { root.waiting = false; root.open(); } } }
    Connections {
        target: Roon
        function onTrackMenuChanged() { if (root.waiting && !!Roon.trackMenu.menu) { root.waiting = false; waitTimer.stop(); root.open(); } }
    }
    // anchorItem: the ⋯ button; hint: what the row already shows ({title, subtitle, image, context, playlistItem, ...}).
    function openFor(kind, oid, anchorItem, hint) {
        prepare(kind, oid, hint);
        // A 1 px item named "pointer" (ListRow.pointerAt) stands for a right-click / long-press spot.
        atPointer = anchorItem.objectName === "pointer";
        anchorPoint = atPointer ? anchorItem.mapToItem(parent, 0, 0) : anchorItem.mapToItem(parent, anchorItem.width, anchorItem.height);
        anchorHeight = atPointer ? 0 : anchorItem.height;
        show();
    }
    // The same menu at the pointer: (x, y) are in `source`'s own coordinates.
    function openAt(kind, oid, source, x, y, hint) {
        prepare(kind, oid, hint);
        atPointer = true;
        anchorPoint = source.mapToItem(parent, x, y);
        anchorHeight = 0;
        show();
    }
    x: !parent ? 0 : sheet ? 0 : Math.max(margins, Math.min(atPointer ? anchorPoint.x : anchorPoint.x - width, parent.width - width - margins))
    y: {
        if (!parent)
            return 0;
        if (sheet)
            return parent.height - height;
        const gap = atPointer ? 0 : Ui.spacingXS;
        const below = anchorPoint.y + gap;
        const above = anchorPoint.y - anchorHeight - gap - height;
        return below + height <= parent.height - margins ? below : above >= margins ? above : Math.max(margins, parent.height - height - margins);
    }
    modal: sheet
    dim: sheet
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onClosed: waiting = false

    readonly property real maxHeight: parent ? (sheet ? parent.height * 0.8 : parent.height - margins * 2) : 600
    width: sheet ? (parent ? parent.width : 320) : 320
    height: Math.min(implicitHeight, maxHeight)
    padding: Ui.spacingXS
    margins: sheet ? 0 : Ui.spacingS
    background: Rectangle {
        color: Theme.surfaceContainerLow
        radius: Theme.radius("l")
        border.width: 1
        border.color: Theme.withAlpha(Theme.outlineVariant, 0.5)
    }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
        NumberAnimation { property: "scale"; from: 0.92; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects } }

    // ---- what is drawn --------------------------------------------------------------------------------------------
    // The kind as Roon's calls name it (a composer is a performer).
    readonly property string callKind: kind === "composer" ? "artist" : kind
    // The track a queue row stands for (the track calls take it; the row's own calls take the queue item).
    readonly property string trackKind: kind === "queue" ? "track" : callKind
    readonly property string trackOid: kind === "queue" ? (t.trackOid || "") : (t.oid || "")
    readonly property var quick: menu && menu.quick ? menu.quick : []

    function iconFor(id) {
        switch (id) {
        case "addTag": case "removeFromTag": return "sell";
        case "shareLink": case "share": return "share";
        case "removeFromPlaylist": case "removeQueue": return "playlist_remove";
        case "lyrics": return "lyrics";
        case "credits": return "badge";
        case "goAlbum": return "album";
        case "goArtist": case "goComposer": case "goPerformer": return "person";
        case "goWork": return "library_music";
        case "fileInfo": return "info";
        case "contributeEssentials": return "star";
        case "export": return "file_download";
        case "goFolder": return "folder_open";
        case "viewTracks": return "music_note";
        case "viewAlbums": return "album";
        case "edit": return "edit";
        case "improveImage": return "image";
        case "hideEssentials": return "visibility_off";
        case "showEssentials": return "visibility";
        case "deleteTag": case "deletePlaylist": return "delete";
        case "reportJunk": return "report";
        case "move": return "drive_file_move";
        case "copy": return "content_copy";
        case "saveLocal": return "save";
        case "saveMix": return "playlist_add";
        case "dismiss": return "close";
        case "ban": case "unban": return "block";
        case "queuePlaylist": return "playlist_add";
        case "queueTag": return "sell";
        case "queueExport": return "file_download";
        case "radioDebug": return "content_copy";
        default: return "chevron_right";
        }
    }
    // Roon's queue ⋮ (queue_add_menu): each of its three opens the queue picker first.
    function queueAllMenu() {
        const up = t.upcoming || 0;
        const r = Roon.radioInfo || {};
        const e = [{ id: "queuePlaylist", label: "Add to a playlist..." }, { id: "queueTag", label: "Add to tag..." }];
        if (!sheet)
            e.push({ id: "queueExport", label: "Export..." });
        // On the desktop these are the radio panel's own ⋮; a phone's queue sheet has them here, after Roon's three.
        if (sheet) {
            if (r.supportsExplicitFilter)
                e.push({ id: "radioExplicit", label: "Filter explicit content in Roon Radio", toggle: true, checked: !!r.explicitFilter });
            if (r.supportsLibraryOnly)
                e.push({ id: "radioLibrary", label: "Limit Roon Radio to library", toggle: true, checked: !!r.libraryOnly });
            if (r.debugId)
                e.push({ id: "radioDebug", label: "Copy Roon Radio Debug ID" });
        }
        return { header: { title: "Queue", subtitle: up === 1 ? "1 upcoming item" : up + " upcoming items", heart: "" }, quick: [], entries: e };
    }
    // Rows: Roon's entries as loomd sent them, then (only where DMS has no other place for them) the play actions and the
    // library edits.
    function rows() {
        const out = [];
        const m = root.menu;
        if (!m)
            return out;
        for (const en of (m.entries || []))
            out.push({ kind: "entry", id: en.id, icon: en.icon || iconFor(en.id), text: en.label, entry: en,
                       image: en.id === "goAlbum" ? (t.image || "") : "", round: en.id === "goArtist", toggle: !!en.toggle, checked: !!en.checked });
        if (kind === "queueAll")
            return out;
        // A page whose header has the play button's own menu (hint.play false) leaves the play actions to it.
        const pl = root.hint.play === false ? [] : playRows();
        if (pl.length) {
            out.push({ kind: "separator" });
            for (const p of pl)
                out.push(p);
        }
        const le = libraryRows();
        if (root.hint.llOid) {
            le.push({ kind: "entry", id: "llMark", icon: root.hint.llPlayed ? "undo" : "check_circle", text: root.hint.llPlayed ? "Mark as unplayed" : "Mark as played", entry: { id: "llMark" } });
        }
        if (le.length) {
            out.push({ kind: "separator" });
            for (const p of le)
                out.push(p);
        }
        return out;
    }
    function playRows() {
        const p = (icon, text, how) => ({ kind: "entry", id: "play:" + how, icon: icon, text: text, entry: { id: "play:" + how } });
        if (kind === "track")
            return [p("play_arrow", "Play now", "now"), p("playlist_play", "Add next", "next"), p("queue_music", "Queue", "queue"), p("radio", "Start radio", "radio")];
        if (kind === "album")
            return [p("shuffle", "Shuffle", "shuffle"), p("playlist_play", "Add next", "next"), p("queue_music", "Queue", "queue"), p("radio", "Start radio", "radio")];
        if (kind === "mix" || kind === "work" || (kind === "performance" && root.hint.recIndex !== undefined))
            return [p("play_arrow", "Play now", "now"), p("playlist_play", "Add next", "next"), p("queue_music", "Queue", "queue")];
        if (kind === "playlist")
            return [p("play_arrow", "Play now", "now"), p("shuffle", "Shuffle", "shuffle"), p("playlist_play", "Add next", "next"), p("queue_music", "Queue", "queue")];
        return [];
    }
    // Roon's library edits (Visibility in Roon, Your file) and the delete of local files: Roon keeps them on its selection bar,
    // which DMS's rows don't have, so they stay here, after everything of Roon's.
    function libraryRows() {
        const out = [];
        const album = kind === "album", track = kind === "track";
        if (!(album || track) || !root.t.inLibrary || (album ? !!root.t.service : !!root.t.service && !root.t.local))
            return out;
        const what = album ? "album" : "track", hid = root.hiddenNow;
        const r = (icon, text, id, tip) => ({ kind: "entry", id: id, icon: icon, text: text, tip: tip || "", entry: { id: id } });
        out.push({ kind: "header", text: "Visibility in Roon" });
        out.push(r(hid ? "visibility" : "visibility_off", (hid ? "Unhide " : "Hide ") + what, "libHide",
                   album ? (hid ? "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings."
                                : "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings.")
                         : (hid ? "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings."
                                : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings.")));
        if (root.t.local) {
            out.push({ kind: "header", text: "Your file" });
            out.push(r("refresh", "Rescan " + what, "libReScan",
                       album ? "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."
                             : "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."));
            out.push(r("manage_search", "Re-identify " + what, "libReIdentify",
                       "Tries to match " + (album ? "this album" : "these tracks") + " to Roon's database, just like a new import. This will not affect any edits you've made previously."));
            out.push(r("graphic_eq", "Re-analyze " + what, "libReAnalyze",
                       album ? "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis."
                             : "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis."));
            out.push(r("delete_forever", "Delete…", "libDelete"));
        }
        return out;
    }

    // The key an artist page opens by (PerformerId). Roon's entry names the artist by its object id, so the lists that carry
    // both are searched: the menu's own credits, the opener's `credited` and `artists`, the open album's artists.
    function artistKey(oid, name) {
        const pools = [root.t.artists || [], root.hint.credited || [], root.hint.artists || [], Roon.album.artists || []];
        // By object id first; credits that carry no oid (a work's composers, an album's artists before MainPerformers arrives) by name.
        for (const pool of pools)
            for (const a of pool)
                if (a && a.key && a.oid && oid && String(a.oid) === String(oid))
                    return String(a.key);
        for (const pool of pools)
            for (const a of pool)
                if (a && a.key && a.name === name)
                    return String(a.key);
        return "";
    }

    function act(action, args) {
        const oid = root.t.oid || "";
        close();
        Roon.itemAction(root.callKind, oid, action, args || {});
    }
    function tileTrigger(q) {
        const oid = root.t.oid || "";
        const k = root.kind;
        close();
        switch (q.id) {
        case "library":
            if (q.selected) {
                // Roon's "Remove from library": the delete flow's streaming branch (a station asks first).
                if (k === "station") { root.removeStation(oid, root.head.title || root.t.title || ""); return; }
                const dk = k === "queue" ? "track" : k, doid = k === "queue" ? (root.t.trackOid || "") : oid;
                // An empty oid is the open page's own album (its header's ⋯): loomd resolves that itself,
                // which requestRemoveFromLibrary would refuse to send.
                if (doid) Roon.requestRemoveFromLibrary(dk, doid); else Roon.muse("previewDelete", { kind: dk, oid: "" });
            } else if (k === "station") {
                Roon.muse("stationLibrary", { oid: oid, add: true });
            } else {
                Roon.itemAction(root.callKind, oid, "addLibrary", {});
            }
            return;
        case "playlist":
            root.addToPlaylist(root.callKind, oid, {}, ["track", "queue", "album", "work"].indexOf(k) >= 0);
            return;
        case "listenLater":
            if (root.t.listenLater)
                Roon.muse("removeListenLater", { kind: root.trackKind, oid: root.trackOid, title: root.head.title || root.t.title || "" });
            else
                Roon.itemAction(root.callKind, oid, "listenLater", {});
            return;
        case "tag":
            root.editTags(root.callKind, oid);
            return;
        }
    }
    // One entry. `row.entry` is Roon's entry as loomd sent it ({id, label, call?, open?}); the id decides what happens.
    function trigger(row) {
        const en = row.entry, id = en.id, k = root.kind, oid = root.t.oid || "";
        const title = root.head.title || root.t.title || "";
        close();
        // Navigation: the album and work by key, an artist by the key its credits carry.
        if (id === "goAlbum" && en.open) { root.openAlbum(String(en.open.key)); return; }
        if (id === "goWork" && en.open) { root.openWork(String(en.open.key)); return; }
        if ((id === "goArtist" || id === "goComposer" || id === "goPerformer") && en.open) {
            const name = en.label.replace(/^Go to /, "");
            const key = root.artistKey(en.open.oid, name);
            if (key !== "") root.openArtist(key);
            else root.toast("Couldn't open " + name + ".");
            return;
        }
        if (id === "viewTracks") { root.viewArtistTracks(title); return; }
        if (id === "viewAlbums") { root.viewArtistAlbums(en.open && en.open.performer ? String(en.open.performer) : (root.t.artistOid || ""), title); return; }
        if (id === "improveImage") {
            const url = en.open && en.open.url ? en.open.url : (root.t.improveImageUrl || "");
            // Screenshot / mock runs must not start a browser.
            if (Roon.mock || Qt.application.arguments.indexOf("--dry-run") >= 0) console.log("loom: would open " + url);
            else Qt.openUrlExternally(url);
            return;
        }
        // Dialogs of the frontend's own.
        if (id === "addTag") { root.editTags(root.callKind, oid); return; }
        if (id === "removeFromTag") {
            Roon.muse("loadTagsFor", { kind: root.callKind, oid: oid });
            Roon.muse("tagItem", { tag: root.hint.tagOid || "", on: false });
            return;
        }
        if (id === "removeFromPlaylist") { Roon.itemAction(root.callKind, oid, "removeFromPlaylist", { item: root.hint.playlistItem || "" }); return; }
        if (id === "share" || id === "shareLink") { root.shareRequested(en.call ? en.call.args.kind : root.trackKind, en.call ? String(en.call.args.oid) : root.trackOid, title); return; }
        if (id === "export") { root.exportRequested(en.call ? en.call.args.kind : k, en.call ? String(en.call.args.oid) : oid, title); return; }
        if (id === "edit") {
            if (k === "track" || k === "album") root.editRequested(k, root.editOid);
            else if (k === "queue") root.editRequested("track", root.t.trackOid || "");
            else if (k === "playlist") root.editPlaylist(oid);
            else if (k === "tag") root.renameTag(oid, title);
            else if (k === "genre") root.editGenre(title);
            else if (k === "station") root.editStation(root.hint.key || root.t.key || "");
            return;
        }
        if (id === "deleteTag") { root.deleteTag(oid, title); return; }
        if (id === "move") { root.movePlaylist(oid); return; }
        if (id === "copy") { root.askName(k, oid, "copy", "Copy playlist", title + " (copy)"); return; }
        if (id === "deletePlaylist") { root.confirmDelete(k, oid, title); return; }
        if (id === "saveMix") { Roon.muse("saveDailyMix", en.call ? en.call.args : { oid: oid }); root.toast("Saving the mix as a playlist."); return; }
        // The queue's own ⋮.
        if (id === "queuePlaylist") { root.queuePicker("playlist"); return; }
        if (id === "queueTag") { root.queuePicker("tag"); return; }
        if (id === "queueExport") { root.queuePicker("export"); return; }
        if (id === "radioExplicit") { Roon.muse("setRadioExplicitFilter", { on: !Roon.radioInfo.explicitFilter }); return; }
        if (id === "radioLibrary") { Roon.muse("setRadioLibraryOnly", { on: !Roon.radioInfo.libraryOnly }); return; }
        if (id === "radioDebug") { root.copyText(Roon.radioInfo.debugId || ""); return; }
        // Play actions and library edits that are DMS's own, always on this menu's item.
        if (id.startsWith("play:")) {
            const how = id.substring(5);
            if (k === "track") Roon.itemAction("track", oid, how, {});
            else if (k === "album") { if (root.t.albumKey) Roon.playAlbum(root.t.albumKey, how); }
            else if (k === "mix") Roon.playHome("mix", oid, how);
            else if (k === "playlist") Roon.playPlaylist(how, "", oid);
            else if (k === "work") Roon.playWork(how, oid);
            else if (k === "performance") Roon.playRecording(root.hint.recIndex, how);
            return;
        }
        if (id === "llMark") { Roon.muse("listenLaterSetState", { items: [root.hint.llOid], state: root.hint.llPlayed ? "unplayed" : "played" }); return; }
        if (id === "libDelete") {
            if (oid) Roon.requestRemoveFromLibrary(k, oid); else Roon.muse("previewDelete", { kind: k, oid: "" });
            return;
        }
        if (id === "libHide" || id === "libReScan" || id === "libReIdentify" || id === "libReAnalyze") {
            if (root.editOid === "") return;
            Roon.muse(id, id === "libHide" ? { kind: k, oids: [root.editOid], hide: !root.hiddenNow } : { kind: k, oids: [root.editOid] });
            return;
        }
        // Everything else is a call loomd named: send it exactly as given (lyrics, credits, file info, folder, bans, queue remove...).
        if (en.call)
            Roon.muse(en.call.method, en.call.args || {});
    }
    function heartTrigger() {
        const h = root.head.heart;
        if (h === "")
            return;
        act(h);
    }

    // One left edge for everything: the header, the quick group and the rows all start at `inset`.
    readonly property real inset: Ui.spacingS
    component Entry: Rectangle {
        id: row
        property var entry: ({})
        width: parent ? parent.width : 0
        height: entry.kind === "separator" ? 9 : entry.kind === "header" ? 32 : 44
        radius: Theme.radius("xs")
        color: "transparent"
        ToolTip.visible: !!entry.tip && area.containsMouse
        ToolTip.delay: 600
        ToolTip.text: entry.tip || ""
        activeFocusOnTab: entry.kind === "entry"
        Keys.onPressed: ev => { if (entry.kind === "entry" && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.trigger(row.entry); ev.accepted = true; } }
        Accessible.role: entry.kind === "entry" ? Accessible.MenuItem : Accessible.Separator
        Accessible.name: entry.text || ""
        Rectangle {
            visible: row.entry.kind === "separator"
            anchors.centerIn: parent
            width: parent.width - root.inset * 2
            height: 1
            color: Theme.outlineVariant
            opacity: 0.6
        }
        StateLayer { visible: row.entry.kind === "entry"; radius: row.radius; hovered: area.containsMouse; pressed: area.pressed; focused: row.activeFocus }
        StyledText {
            visible: row.entry.kind === "header"
            x: root.inset
            anchors.verticalCenter: parent.verticalCenter
            text: row.entry.text || ""
            font.pixelSize: Ui.fontSizeSmall
            font.weight: Ui.fontWeightMedium
            color: Theme.onSurfaceVariant
        }
        Row {
            visible: row.entry.kind === "entry"
            x: root.inset
            anchors.verticalCenter: parent.verticalCenter
            spacing: Ui.spacingM
            Item {
                width: 24; height: 24
                anchors.verticalCenter: parent.verticalCenter
                DIcon { anchors.centerIn: parent; name: row.entry.toggle ? (row.entry.checked ? "check_box" : "check_box_outline_blank") : (row.entry.icon || ""); visible: !row.entry.image; color: Theme.onSurfaceVariant }
                CoverArt {
                    anchors.fill: parent
                    visible: !!row.entry.image
                    imageKey: row.entry.image || ""
                    radius: Theme.radius("xs")
                    requestSize: 64
                    placeholderIcon: row.entry.icon || "album"
                }
            }
            StyledText {
                anchors.verticalCenter: parent.verticalCenter
                text: row.entry.text || ""
                width: row.width - root.inset * 2 - 24 - Ui.spacingM
                font.pixelSize: Ui.fontSizeMedium
            }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            enabled: row.entry.kind === "entry"
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.trigger(row.entry)
        }
    }

    contentItem: Flickable {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        id: flick
        implicitHeight: body.implicitHeight
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        ScrollBar.vertical: ScrollBar { policy: flick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        SmoothWheel {}
        Column {
            id: body
            width: flick.width
            spacing: 2
            // Header: what this menu is about, with its heart (Roon: tooltip "Favorite"). The queue's ⋮ has none.
            Item {
                visible: root.kind !== "queueAll"
                width: parent.width
                height: visible ? 48 + Ui.spacingS * 2 : 0
                CoverArt {
                    id: headCover
                    x: root.inset
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48; height: 48
                    imageKey: root.head.image || root.t.image || ""
                    circle: !!root.head.round || !!root.t.round
                    radius: Theme.radius("s")
                    requestSize: 96
                    placeholderIcon: root.kind === "artist" || root.kind === "composer" ? "person" : root.kind === "playlist" || root.kind === "mix" ? "queue_music"
                                     : root.kind === "tag" ? "sell" : root.kind === "genre" ? "category" : root.kind === "station" ? "radio" : root.kind === "work" ? "library_music" : "album"
                }
                Column {
                    anchors.left: headCover.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: heart.visible ? heart.left : parent.right
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: root.head.title || root.t.title || ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    StyledText {
                        width: parent.width
                        visible: text !== ""
                        text: root.head.subtitle || root.t.subtitle || ""
                        color: Theme.onSurfaceVariant
                    }
                }
                DIconButton {
                    id: heart
                    visible: !!root.head.heart
                    anchors.right: parent.right
                    anchors.rightMargin: root.inset - (buttonSize - Ui.iconSize) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "favorite"
                    iconFilled: root.head.heart === "unfavorite"
                    iconColor: root.head.heart === "unfavorite" ? Theme.primary : Theme.onSurfaceVariant
                    tooltip: "Favorite"
                    onClicked: root.heartTrigger()
                }
            }
            // Quick actions: Roon's three tiles as an M3E connected button group. Greyed when they don't apply,
            // drawn selected when they are on ("Remove from library").
            Row {
                id: quickRow
                visible: root.quick.length > 0
                x: root.inset
                width: parent.width - root.inset * 2
                spacing: 2
                bottomPadding: visible ? Ui.spacingXS : 0
                Repeater {
                    model: root.quick
                    delegate: Rectangle {
                        id: q
                        required property var modelData
                        required property int index
                        readonly property bool on: !!modelData.selected
                        width: (quickRow.width - 4) / 3
                        height: 72
                        topLeftRadius: index === 0 ? Theme.radius("m") : Theme.radius("xs")
                        bottomLeftRadius: topLeftRadius
                        topRightRadius: index === root.quick.length - 1 ? Theme.radius("m") : Theme.radius("xs")
                        bottomRightRadius: topRightRadius
                        color: on ? Theme.secondaryContainer : Theme.surfaceContainerHigh
                        opacity: modelData.enabled ? 1 : 0.38
                        activeFocusOnTab: modelData.enabled
                        Keys.onPressed: ev => { if (modelData.enabled && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.tileTrigger(modelData); ev.accepted = true; } }
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.label
                        Accessible.checked: on
                        // The state layer takes the button's own corners, so it never pokes out of them.
                        Rectangle {
                            anchors.fill: parent
                            topLeftRadius: q.topLeftRadius; bottomLeftRadius: q.bottomLeftRadius
                            topRightRadius: q.topRightRadius; bottomRightRadius: q.bottomRightRadius
                            color: q.on ? Theme.onSecondaryContainer : Theme.onSurface
                            opacity: qa.pressed ? Ui.pressOpacity : q.activeFocus ? Ui.focusOpacity : qa.containsMouse && q.modelData.enabled ? Ui.hoverOpacity : 0
                            Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
                        }
                        Column {
                            anchors.centerIn: parent
                            width: parent.width - Ui.spacingS
                            spacing: 2
                            DIcon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                name: q.modelData.id === "library" ? (q.on ? "library_add_check" : "library_add")
                                      : q.modelData.id === "playlist" ? "playlist_add" : q.modelData.id === "tag" ? "sell" : (q.on ? "event_available" : "schedule")
                                color: q.on ? Theme.onSecondaryContainer : Theme.onSurface
                            }
                            StyledText {
                                width: parent.width
                                horizontalAlignment: Text.AlignHCenter
                                text: q.modelData.label
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                                maximumLineCount: 2
                                lineHeight: 0.9
                                font.pixelSize: Ui.fontSizeSmall
                                color: q.on ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                            }
                        }
                        MouseArea {
                            id: qa
                            anchors.fill: parent
                            enabled: q.modelData.enabled
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.tileTrigger(q.modelData)
                        }
                    }
                }
            }
            // Roon's list: flat, in the order loomd gave.
            Repeater {
                model: root.rows()
                delegate: Entry {
                    required property var modelData
                    entry: modelData
                }
            }
            // Nothing from loomd (yet): the header above is what the row knew.
            Item {
                visible: !root.menu
                width: parent.width
                height: visible ? 56 : 0
                BusyIndicator { anchors.centerIn: parent; width: 32; height: 32; visible: !root.gaveUp; running: visible }
                StyledText { anchors.centerIn: parent; visible: root.gaveUp; text: "Roon didn't send this menu."; color: Theme.onSurfaceVariant }
            }
        }
    }
}
