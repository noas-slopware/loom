import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Every ⋯ / right-click / long-press item menu, drawn from what loomd sends: `trackMenu.menu` is Roon's own add menu
// (docs/ipc-protocol.md "Item menus (Roon's entries and order)"). It has a header (the object and its heart), Roon's three
// quick-action tiles (Add to library, Add to playlist, Add to Listen Later) and the entries as Roon lists them, already
// filtered and in Roon's order, with Roon's own labels. This file only draws them and maps each entry id to its handler.
// Kinds: track, album, artist, composer, work, performance, playlist, tag, genre, station, mix, queue (a queue row) and
// queueAll (the queue's own ⋮; loomd builds it too, with the Roon Radio switches on a phone).
// Play actions are not part of Roon's menu (they live on the play button's own menu). Rows that have no play button here
// get them after Roon's entries, never between them. The library edits (hide, rescan, delete...) are not here: Roon keeps
// them in the editor and on the selection bar.
LoomMenu {
    id: root
    placesItself: true
    readonly property var t: Roon.trackMenu
    readonly property string kind: t.kind || "track"
    // What the opener told loomd (context, playlistItem, tagOid, credited, ...), kept here: Roon needs it again for some entries.
    property var hint: ({})
    readonly property string context: hint.context || ""
    // loomd's menu, drawn as given.
    readonly property var menu: t.menu || null
    readonly property var head: menu && menu.header ? menu.header : ({})
    signal openAlbum(string key)
    signal openArtist(string key, string oid)
    signal openWork(string key)
    signal viewArtistAlbums(string oid, string name)
    signal viewArtistTracks(string name)
    signal editPlaylist(string oid)
    signal movePlaylist(string oid)
    signal copyPlaylist(string oid)
    signal addToPlaylist(string kind, string oid, var args, bool canCreate)
    signal editTags(string kind, string oid)
    signal askName(string kind, string oid, string action, string title, string name)
    signal confirmDelete(string kind, string oid, string name)
    signal toast(string text)
    // Share... and Export... of one item; the queue's own Add to a playlist / tag / Export open Roon's queue picker first.
    signal shareRequested(string kind, string oid, string title, var hint)
    signal shareCardRequested(string kind, string oid, string title, string by)
    signal exportRequested(string kind, string oid, string title)
    signal queuePicker(string what)
    // The menu of a selection (the bar's ⋯): its pickers and dialogs take the list. Roon's list menu has no per-item entries.
    signal selectionTags(string kind, var oids)
    signal selectionPlaylist(string kind, var oids)
    signal selectionExport(string kind, string title, var call)
    signal selectionEdit(string kind, var oids)
    signal selectionConfirm(string title, string text, string yes, string no, string method, var args)
    // Edit...: track and album editor, a tag's rename, a genre's editor, a station's editor.
    signal editRequested(string kind, string oid)
    signal renameTag(string oid, string name)
    // "Set play count" of a track (shell/PlayCountDialog.qml).
    signal playCountRequested(string oid, string title, int plays)
    signal deleteTag(string oid, string name)
    signal editGenre(string name)
    signal editStation(string key)
    signal removeStation(string oid, string title)
    // The object id Edit... names: an album menu opened from the page's header has an empty one (the open album).
    readonly property string editOid: kind === "queue" ? (t.trackOid || "") : (t.oid || (kind === "album" ? (Roon.album.oid || "") : ""))
    function copyText(text) { clip.copy(text); toast("Copied to clipboard."); }

    // Where the menu wants its top-right corner (under the ⋯ it came from) and the button's height
    // (to flip above when below doesn't fit). Artist rows arrive after it opens, so x/y are bindings.
    property point anchorPoint
    property real anchorHeight: 0
    // true: the menu's top-left corner is the pointer (right-click / long-press); false: its
    // top-right corner hangs under a ⋯ button.
    property bool atPointer: false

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
    function prepare(k, oid, h) {
        gaveUp = false;
        giveUpTimer.restart();
        const hh = Object.assign({}, h || {});
        if (!hh.context)
            hh.context = defaultContext(k);
        hh.smallscreen = sheet;
        root.hint = hh;
        Roon.itemMenu(k, oid || "", hh);
    }
    function show() {
        if (!!root.t.menu || Roon.mock) {
            root.open();
            return;
        }
        waiting = true;
        waitTimer.restart();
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
    // The ⋯ of the selection bar: `selection` is {oids} or Roon's Select all {page, all, except}; loomd answers with
    // trackMenu {selection: true, oids, count, menu} (Roon's list rules), and the entries act on those oids.
    function openForSelection(k, selection, anchorItem, h) {
        gaveUp = false;
        giveUpTimer.restart();
        const hh = Object.assign({}, h || {});
        hh.smallscreen = sheet;
        hh.play = false;   // the play button is the bar's
        root.hint = hh;
        Roon.setTrackMenu({ kind: k, selection: true });
        Roon.muse("itemMenu", Object.assign({ kind: k, hint: hh }, selection));
        atPointer = false;
        anchorPoint = anchorItem.mapToItem(parent, anchorItem.width, anchorItem.height);
        anchorHeight = anchorItem.height;
        show();
    }
    readonly property bool list: !!t.selection
    readonly property var listOids: t.oids || []
    function listCall(en) { if (en && en.call) Roon.muse(en.call.method, en.call.args || {}); }
    x: !parent ? 0 : sheet ? 0 : Math.max(margins, Math.min(atPointer ? anchorPoint.x : anchorPoint.x - width, parent.width - width - margins))
    y: {
        if (!parent)
            return 0;
        if (sheet)
            return parent.height - height;
        const gap = atPointer ? 0 : Style.spacingXS;
        const below = anchorPoint.y + gap;
        const above = anchorPoint.y - anchorHeight - gap - height;
        return below + height <= parent.height - margins ? below : above >= margins ? above : Math.max(margins, parent.height - height - margins);
    }
    onClosed: waiting = false

    readonly property real maxHeight: parent ? (sheet ? parent.height * 0.8 : parent.height - margins * 2) : 600
    width: 320
    height: Math.min(implicitHeight, maxHeight)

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
        case "export": return "file_download";
        case "goFolder": return "folder_open";
        case "viewTracks": return "music_note";
        case "viewAlbums": return "album";
        case "edit": return "edit";
        case "setPlayCount": return "tag";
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
        case "arcDownload": return "download";
        case "arcRemoveDownload": return "delete";
        case "queueTag": return "sell";
        case "queueExport": return "file_download";
        case "radioDebugId": return "content_copy";
        default: return "chevron_right";
        }
    }
    // Rows: Roon's entries as loomd sent them, then (only where DMS has no play button for the row) the play actions.
    function entryRows() {
        const out = [];
        const m = root.menu;
        if (!m)
            return out;
        for (const en of (m.entries || []))
            out.push({ kind: "entry", id: en.id, icon: en.icon || iconFor(en.id), text: en.label, entry: en,
                       image: en.id === "goAlbum" ? (t.image || "") : "", round: en.id === "goArtist",
                       toggle: !!en.checkable, checked: !!en.checked, enabled: en.enabled !== false });
        // A page whose header has the play button's own menu (hint.play false) leaves the play actions to it.
        const pl = root.hint.play === false || kind === "queueAll" ? [] : playRows();
        if (pl.length) {
            out.push({ kind: "separator" });
            for (const p of pl)
                out.push(p);
        } else if (root.hint.play !== false && kind !== "queueAll" && m.play !== undefined && m.play !== null && m.play.length === 0) {
            // play_menu.settings: no valid Play action ("No Play actions available", then the link to Settings).
            out.push({ kind: "separator" });
            out.push({ kind: "entry", id: "noPlayActions", icon: "play_disabled", text: "No Play actions available", entry: { id: "noPlayActions" }, enabled: false });
            out.push({ kind: "entry", id: "playActionsSettings", icon: "settings", text: "Visit Settings to customize Play actions.", entry: { id: "playActionsSettings" } });
        }
        return out;
    }
    // "Queue (12:34)": Roon appends the queue's remaining time (queueInfo.lengthSecondsRemaining) to the Queue entry.
    function queueLabel(label) {
        const s = Roon.queueInfo.lengthSecondsRemaining;
        return s > 0 ? label + " (" + Ui.formatTime(s) + ")" : label;
    }
    readonly property var playIcons: ({ now: "play_arrow", next: "playlist_play", queue: "queue_music", shuffle: "shuffle", radio: "radio",
                                        nowFromHere: "play_arrow", nextFromHere: "playlist_play", queueFromHere: "queue_music" })
    function playRows() {
        const p = (icon, text, how) => ({ kind: "entry", id: "play:" + how, icon: icon, text: text, entry: { id: "play:" + how } });
        // loomd sends the user's Play actions for this item (Settings > Play actions through play_button_logic): the list is
        // Roon's, in the user's order, and an empty one means no play entries ("No Play actions available").
        const lp = root.menu ? root.menu.play : undefined;
        if (lp !== undefined && lp !== null && lp.length !== undefined) {
            const out = [];
            for (let i = 0; i < lp.length; ++i) {
                const a = lp[i];
                out.push(p(root.playIcons[a.how] || "play_arrow", a.how === "queue" ? root.queueLabel(a.label || "Queue") : (a.label || a.how), a.how));
            }
            return out;
        }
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
    function act(action, args) {
        const oid = root.t.oid || "";
        close();
        if (root.list) { Roon.muse("itemAction", { kind: root.kind, oids: root.listOids, action: action, args: args || {} }); return; }
        Roon.itemAction(root.callKind, oid, action, args || {});
    }
    function tileTrigger(q) {
        const oid = root.t.oid || "";
        const k = root.kind;
        close();
        if (root.list) {
            if (q.call) root.listCall(q);
            else if (q.id === "playlist") root.selectionPlaylist(k, root.listOids);
            else if (q.id === "tag") root.selectionTags(k, root.listOids);
            return;
        }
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
    function triggerList(en) {
        const id = en.id, k = root.kind, n = root.t.count || root.listOids.length;
        if (id === "addTag") { root.selectionTags(k, root.listOids); return; }
        if (id === "removeFromTag") {
            Roon.muse("loadTagsFor", { kind: k, oids: root.listOids });
            Roon.muse("tagTarget", { tag: root.hint.tagOid || "", on: false });
            return;
        }
        if (id === "export") { root.selectionExport(k, root.head.title || "", en.call); return; }
        if (id === "edit") { root.selectionEdit(k, root.listOids); return; }
        // Roon's confirms for the list's deletes (confirm_and_delete_tags / _playlists), the same as the bar's.
        if (id === "deleteTag") {
            root.selectionConfirm("Delete " + n + " tags", "Are you sure you want to delete " + n + " tags?", "Yes", "No", en.call.method, en.call.args);
            return;
        }
        if (id === "deletePlaylist") {
            root.selectionConfirm("Delete " + n + " playlists", "Are you sure you want to delete " + n + " playlists?\n\nDeleting playlists cannot be undone.", "Delete", "Cancel", en.call.method, en.call.args);
            return;
        }
        // File info, bans, Add to library and the rest: the call loomd named.
        root.listCall(en);
    }
    function trigger(row) {
        const en = row.entry, id = en.id, k = root.kind, oid = root.t.oid || "";
        const title = root.head.title || root.t.title || "";
        close();
        if (root.list) { root.triggerList(en); return; }
        // Navigation: loomd names the target. An artist by its PerformerId (`open.key`), else by the object (`openArtist {oid}`).
        if (id === "goAlbum" && en.open) { root.openAlbum(String(en.open.key)); return; }
        if (id === "goWork" && en.open) { root.openWork(String(en.open.key)); return; }
        if ((id === "goArtist" || id === "goComposer" || id === "goPerformer") && en.open) {
            root.openArtist(en.open.key ? String(en.open.key) : "", en.open.oid ? String(en.open.oid) : "");
            return;
        }
        // Loom ARC: "Download" and "Remove download" (qml/arc/ArcApi.qml asks what has to be asked).
        if ((id === "arcDownload" || id === "arcRemoveDownload") && en.call) {
            const a = en.call.args || {};
            if (id === "arcDownload") ArcApi.download(a.objectType, a.objectId); else ArcApi.removeDownload(a.objectType, a.objectId);
            return;
        }
        if (id === "viewTracks") { root.viewArtistTracks(title); return; }
        if (id === "viewAlbums") { root.viewArtistAlbums(en.open && en.open.performer ? String(en.open.performer) : (root.t.artistOid || ""), title); return; }
        // Dialogs of the frontend's own.
        if (id === "addTag") { root.editTags(root.callKind, oid); return; }
        if (id === "removeFromTag") {
            Roon.muse("loadTagsFor", { kind: root.callKind, oid: oid });
            Roon.muse("tagItem", { tag: root.hint.tagOid || "", on: false });
            return;
        }
        if (id === "removeFromPlaylist") { Roon.itemAction(root.callKind, oid, "removeFromPlaylist", { item: root.hint.playlistItem || "" }); return; }
        // "Share..." without the Core's link sharing is Roon's image card (dialog_share_album / _track / _artist).
        if (id === "share" && !Roon.shareSupport.linkSharing && ["album", "track", "artist"].indexOf(en.call ? en.call.args.kind : root.trackKind) >= 0) { root.shareCardRequested(en.call ? en.call.args.kind : root.trackKind, en.call ? String(en.call.args.oid) : root.trackOid, title, root.head.subtitle || ""); return; }
        if (id === "share" || id === "shareLink") { root.shareRequested(en.call ? en.call.args.kind : root.trackKind, en.call ? String(en.call.args.oid) : root.trackOid, title, { image: root.head.image || "", subtitle: root.head.subtitle || "" }); return; }
        if (id === "export") { root.exportRequested(en.call ? en.call.args.kind : k, en.call ? String(en.call.args.oid) : oid, title); return; }
        if (id === "setPlayCount") { root.playCountRequested(String(en.oid), title, en.plays || 0); return; }
        if (id === "edit") {
            if (k === "track" || k === "album") root.editRequested(k, root.editOid);
            else if (k === "artist" || k === "composer" || k === "work") root.editRequested(k, oid);
            else if (k === "queue") root.editRequested("track", root.t.trackOid || "");
            else if (k === "playlist") root.editPlaylist(oid);
            else if (k === "tag") root.renameTag(oid, title);
            else if (k === "genre") root.editGenre(title);
            else if (k === "station") root.editStation(root.hint.key || root.t.key || "");
            return;
        }
        if (id === "deleteTag") { root.deleteTag(oid, title); return; }
        if (id === "move") { root.movePlaylist(oid); return; }
        if (id === "copy" && k === "playlist") { root.copyPlaylist(oid); return; }
        if (id === "copy") { root.askName(k, oid, "copy", "Copy playlist", title + " (copy)"); return; }
        if (id === "deletePlaylist") { root.confirmDelete(k, oid, title); return; }
        if (id === "saveMix") { Roon.muse("saveDailyMix", en.call ? en.call.args : { oid: oid }); root.toast("Saving the mix as a playlist."); return; }
        // The queue's own ⋮.
        if (id === "queuePlaylist") { root.queuePicker("playlist"); return; }
        if (id === "queueTag") { root.queuePicker("tag"); return; }
        if (id === "queueExport") { root.queuePicker("export"); return; }
        if (id === "radioDebugId") { root.copyText(en.copy || ""); return; }
        // Play actions of rows that have no play button of their own: always on this menu's item.
        if (id === "playActionsSettings") { Window.window.navigate("settings", { tab: "playactions" }); return; }
        if (id.startsWith("play:")) {
            const how = id.substring(5);
            if (k === "track") Roon.itemAction("track", oid, how, {});
            else if (k === "album") { if (root.t.albumKey) Roon.playAlbum(root.t.albumKey, how); }
            else if (k === "mix") Roon.playHome("mix", oid, how);
            else if (k === "playlist") Roon.playPlaylist(how, "", oid);
            else if (k === "work") Roon.playWork(how, oid);
            else if (k === "performance") Roon.playRecording(root.hint.recIndex, how);
            else Roon.itemAction(root.callKind, oid, how, {});
            return;
        }
        // Everything else is a call loomd named: send it exactly as given (lyrics, credits, file info, folder, bans, queue remove,
        // "Save a local copy", "Dismiss from this list"...).
        if (en.call)
            Roon.muse(en.call.method, en.call.args || {});
    }
    function heartTrigger() {
        const h = root.head.heart;
        if (h === "")
            return;
        act(h);
    }

    // Header: what this menu is about, with its heart (Roon: tooltip "Favorite"). The queue's ⋮ has none.
    Item {
        visible: root.kind !== "queueAll"
        width: parent.width
        height: visible ? 48 + Style.spacingS * 2 : 0
        CoverArt {
            id: headCover
            x: Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            width: 48; height: 48
            imageKey: root.head.image || root.t.image || ""
            circle: !!root.head.round || !!root.t.round
            radius: Style.cornerRadiusS
            requestSize: 96
            placeholderIcon: root.kind === "artist" || root.kind === "composer" ? "person" : root.kind === "playlist" || root.kind === "mix" ? "queue_music"
                             : root.kind === "tag" ? "sell" : root.kind === "genre" ? "category" : root.kind === "station" ? "radio" : root.kind === "work" ? "library_music" : "album"
        }
        Column {
            anchors.left: headCover.right
            anchors.leftMargin: Style.spacingM
            anchors.right: heart.visible ? heart.left : parent.right
            anchors.rightMargin: Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            LineText { width: parent.width; text: root.head.title || root.t.title || ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            LineText {
                width: parent.width
                visible: text !== ""
                text: root.head.subtitle || root.t.subtitle || ""
                color: Style.onSurfaceVariant
            }
        }
        LoomIconButton {
            id: heart
            visible: !!root.head.heart
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            iconName: "favorite"
            iconFilled: root.head.heart === "unfavorite"
            iconColor: root.head.heart === "unfavorite" ? Style.primary : Style.onSurfaceVariant
            tooltipText: "Favorite"
            onClicked: root.heartTrigger()
        }
    }
    // Quick actions: Roon's three tiles as one connected group. Greyed when they don't apply, drawn selected when they are
    // on ("Remove from library").
    Row {
        id: quickRow
        visible: root.quick.length > 0
        x: Style.spacingS
        width: parent.width - Style.spacingS * 2
        spacing: Style.groupedListGap
        bottomPadding: Style.spacingS
        Repeater {
            model: root.quick
            delegate: StyledButton {
                id: tile
                required property var modelData
                required property int index
                readonly property bool on: !!modelData.selected
                readonly property color contentColor: !enabled ? Style.onSurface_38 : on ? Style.onSecondaryContainer : Style.onSurface
                width: (quickRow.width - quickRow.spacing * (root.quick.length - 1)) / root.quick.length
                height: 72
                topLeftRadius: index === 0 ? Style.cornerRadiusM : Style.cornerRadiusXS
                bottomLeftRadius: topLeftRadius
                topRightRadius: index === root.quick.length - 1 ? Style.cornerRadiusM : Style.cornerRadiusXS
                bottomRightRadius: topRightRadius
                color: on ? Style.secondaryContainer : Style.chipSurfaceNested
                enabled: !!modelData.enabled
                text: modelData.label
                Accessible.checked: on
                onClicked: root.tileTrigger(modelData)
                StateLayer { control: tile; disabled: !tile.enabled; stateColor: tile.contentColor }
                FocusRing { visible: tile.visualFocus }
                Column {
                    anchors.top: parent.top
                    anchors.topMargin: Style.spacingM
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - Style.spacingS
                    spacing: Style.spacingXXS
                    DIcon {
                        size: Style.iconSize
                        anchors.horizontalCenter: parent.horizontalCenter
                        name: tile.modelData.id === "library" ? (tile.on ? "library_add_check" : "library_add")
                              : tile.modelData.id === "playlist" ? "playlist_add" : tile.modelData.id === "tag" ? "sell" : (tile.on ? "event_available" : "schedule")
                        color: tile.contentColor
                    }
                    LineText {
                        width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        text: tile.modelData.label
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        maximumLineCount: 2
                        lineHeight: 0.9
                        font.pixelSize: Style.fontSizeSmall
                        color: tile.contentColor
                    }
                }
            }
        }
    }
    // What isn't a row (a menu's children are).
    readonly property list<QtObject> parts: [
        ClipboardHelper { id: clip },
        Timer { id: giveUpTimer; interval: 4000; onTriggered: root.gaveUp = true },
        Timer { id: waitTimer; interval: 900; onTriggered: { if (root.waiting) { root.waiting = false; root.open(); } } },
        Connections {
            target: Roon
            function onTrackMenuChanged() { if (root.waiting && !!Roon.trackMenu.menu) { root.waiting = false; waitTimer.stop(); root.open(); } }
        },
        Component { id: divider; DMenuDivider {} },
        Component {
            id: row
            DMenuItem {
                // A switch loomd marks `enabled: false` stays on the menu, greyed (Roon's Roon Radio switches without a streaming service).
                readonly property var entry: parent && parent.entry || ({})
                text: entry.text || ""
                iconName: entry.toggle ? (entry.checked ? "check_box" : "check_box_outline_blank") : entry.image ? " " : (entry.icon || " ")
                enabled: entry.enabled !== false
                Accessible.role: Accessible.MenuItem
                onClicked: root.trigger(entry)
                CoverArt {
                    visible: !!parent.entry.image
                    x: Style.spacingM
                    anchors.verticalCenter: parent.verticalCenter
                    width: Style.menuItemIconSize; height: width
                    imageKey: parent.entry.image || ""
                    radius: Style.cornerRadiusXS
                    requestSize: 64
                    placeholderIcon: parent.entry.icon || "album"
                }
            }
        }
    ]
    // Roon's list: flat, in the order loomd gave.
    Repeater {
        model: root.entryRows()
        delegate: Loader {
            required property var modelData
            readonly property var entry: modelData
            width: parent ? parent.width : 0
            sourceComponent: modelData.kind === "separator" ? divider : row
        }
    }
    // Nothing from loomd (yet): the header above is what the row knew.
    Item {
        visible: !root.menu
        width: parent.width
        height: visible ? 56 : 0
        DLoadingIndicator { anchors.centerIn: parent; size: 32; visible: !root.gaveUp; running: visible }
        LineText { anchors.centerIn: parent; visible: root.gaveUp; text: "Your Roon Server didn't send this menu."; color: Style.onSurfaceVariant }
    }
}
