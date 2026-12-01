import QtQuick
import QtQuick.Controls.Basic
import Loom

// Every ⋯ menu, as Roon's add menu (survey [N9a] [N9b] [N7], queue strings): a header with the
// thing's cover, name and heart; the quick actions Add to library / Add to playlist / Add to
// Listen Later as an M3E connected group; then the entries that apply to that kind of thing,
// in Roon's order. Kinds: track (library or streaming), album, artist, playlist, queue (a
// queue row), queueAll (the queue's own ⋯). Context ("album", "playlist", "tracks", "queue")
// drops what Roon leaves out there (no Go to album on the album page, no credits on My Tracks).
Popup {
    id: root
    focus: true
    readonly property var t: Roon.trackMenu
    readonly property string kind: t.kind || "track"
    readonly property string context: t.context || ""
    readonly property bool trackLike: kind === "track" || kind === "queue"
    readonly property bool streaming: !!t.service && !t.inLibrary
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
    // Share… (docs: Share link) for an album, track or artist; the queue's Add to tag and Export per scope (docs: Queue tags and export).
    signal shareRequested(string kind, string oid, string title)
    signal queueTags(string scope)
    signal queueExport(string scope)
    // Edit album… / Edit track…: the metadata editor (shell/EditorDialog.qml) for this item's object id.
    signal editRequested(string kind, string oid)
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
    // The object id library edits name: an album menu opened from the page's header has an empty one (the open album).
    readonly property string editOid: kind === "queue" ? (t.trackOid || "") : (t.oid || (kind === "album" ? (Roon.album.oid || "") : ""))
    ClipboardHelper { id: clip }
    function copyText(text) { clip.copy(text); toast("Copied to clipboard."); }

    // Where the menu wants its top-right corner (under the ⋯ it came from) and the button's height
    // (to flip above when below doesn't fit). Artist rows arrive after it opens, so x/y are bindings.
    property point anchorPoint
    property real anchorHeight: 0
    // true: the menu's top-left corner is the pointer (right-click / long-press); false: its
    // top-right corner hangs under a ⋯ button.
    property bool atPointer: false
    // Phone widths: a bottom sheet over a scrim, like the rest of the shell's sheets.
    readonly property bool sheet: parent ? parent.width < 600 : false
    // anchorItem: the ⋯ button; hint: what the row already shows ({title, subtitle, image, context, playlistItem}).
    function openFor(kind, oid, anchorItem, hint) {
        Roon.itemMenu(kind, oid || "", hint || {});
        // A 1 px item named "pointer" (ListRow.pointerAt) stands for a right-click / long-press spot.
        atPointer = anchorItem.objectName === "pointer";
        anchorPoint = atPointer ? anchorItem.mapToItem(parent, 0, 0) : anchorItem.mapToItem(parent, anchorItem.width, anchorItem.height);
        anchorHeight = atPointer ? 0 : anchorItem.height;
        open();
    }
    // The same menu at the pointer: (x, y) are in `source`'s own coordinates.
    function openAt(kind, oid, source, x, y, hint) {
        Roon.itemMenu(kind, oid || "", hint || {});
        atPointer = true;
        anchorPoint = source.mapToItem(parent, x, y);
        anchorHeight = 0;
        open();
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
    function act(action, args) {
        const k = root.kind, oid = root.t.oid || "";
        close();
        Roon.itemAction(k, oid, action, args || {});
    }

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

    // Roon's entries for this kind, in its order. Play options stay at the end: DuxRoon rows have no
    // selection bar with a Play now split, so the menu is where Add next / Queue live.
    // Edit, Visibility in Roon and Your file (Roon's library edits; texts verbatim from the docs). `what` is "track" or "album".
    function libraryEntries(e, what, skipEdit) {
        const t = root.t, hid = root.hiddenNow, album = what === "album";
        if (t.local && !skipEdit)
            e.push({ icon: "edit", text: album ? "Edit album…" : "Edit track…", action: "edit" });
        e.push({ separator: true });
        e.push({ header: true, text: "Visibility in Roon" });
        e.push({ icon: hid ? "visibility" : "visibility_off", text: (hid ? "Unhide " : "Hide ") + what, action: "hide",
                 tip: album ? (hid ? "Unhides albums you've previously hidden in Roon. To see all hidden albums, visit Settings."
                                   : "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings.")
                            : (hid ? "Unhides tracks you've previously hidden in Roon. To see all hidden tracks, visit Settings."
                                   : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings.") });
        if (t.local) {
            e.push({ header: true, text: "Your file" });
            e.push({ icon: "refresh", text: "Rescan " + what, action: "libReScan",
                     tip: album ? "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."
                                : "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder." });
            e.push({ icon: "manage_search", text: "Re-identify " + what, action: "libReIdentify",
                     tip: "Tries to match " + (album ? "this album" : "these tracks") + " to Roon's database, just like a new import. This will not affect any edits you've made previously." });
            e.push({ icon: "graphic_eq", text: "Re-analyze " + what, action: "libReAnalyze",
                     tip: album ? "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis."
                                : "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis." });
        }
    }
    function entries() {
        const t = root.t, e = [];
        const sep = () => { if (e.length && !e[e.length - 1].separator) e.push({ separator: true }); };
        if (kind === "queue") {
            e.push({ icon: "playlist_play", text: "Play from here", action: "playFromHere" });
            e.push({ icon: "playlist_remove", text: "Remove from queue", action: "remove" });
            sep();
        }
        if (kind === "queueAll") {
            e.push({ icon: "playlist_remove", text: "Clear upcoming", action: "clearUpcoming" });
            e.push({ icon: "clear_all", text: "Clear all", action: "clearAll" });
            // Roon Radio's items live in the queue's ⋯ too (what the radio panel's ⋯ has).
            const r = Roon.radioInfo || {};
            if (r.supportsExplicitFilter || r.supportsLibraryOnly || r.debugId)
                e.push({ separator: true });
            if (r.supportsExplicitFilter)
                e.push({ icon: r.explicitFilter ? "check_box" : "check_box_outline_blank", text: "Filter explicit content in Roon Radio", action: "radioExplicit" });
            if (r.supportsLibraryOnly)
                e.push({ icon: r.libraryOnly ? "check_box" : "check_box_outline_blank", text: "Limit Roon Radio to library", action: "radioLibrary" });
            if (r.debugId)
                e.push({ icon: "content_copy", text: "Copy Roon Radio Debug ID", action: "radioDebug" });
            return e;
        }
        if (trackLike) {
            if (!streaming)
                e.push({ icon: "sell", text: "Add to tag…", action: "tag" });
            if (context === "playlist" && t.inEditablePlaylist && t.playlistItem)
                e.push({ icon: "playlist_remove", text: "Remove from playlist", action: "removeFromPlaylist", args: { item: t.playlistItem } });
            if (!streaming && t.hasLyrics)
                e.push({ icon: "lyrics", text: "View lyrics…", action: "lyrics" });
            if (!streaming && context !== "tracks")
                e.push({ icon: "badge", text: "View credits…", action: "credits" });
            if (t.workKey && context !== "tracks")
                e.push({ icon: "library_music", text: "Go to composition", action: "go:work:" + t.workKey });
            if (context !== "album") {
                if (t.albumKey)
                    e.push({ icon: "album", image: t.image || "", text: "Go to album", action: "go:album:" + t.albumKey });
                for (const a of (t.artists || []))
                    e.push({ icon: "person", round: true, text: "Go to " + a.name, action: "go:artist:" + a.key });
            }
            // Roon's "View TIDAL info…" for streaming tracks isn't here: GetExtendedTrackInfo on a TIDAL track
            // showed no answer in a live test, and what else the dialog reads isn't known yet.
            if (!streaming)
                e.push({ icon: "info", text: "View file info…", action: "fileInfo" });
            e.push({ icon: "share", text: "Share…", action: "share" });
            if (t.local)
                e.push({ icon: "folder_open", text: "Go to folder", action: "goFolder" });
            if (t.inLibrary && !streaming && t.local)
                e.push({ icon: "edit", text: "Edit track…", action: "edit" });
            if (t.inLibrary && t.service)
                e.push({ icon: "delete_outline", text: "Remove from library…", action: "removeLibrary" });
            if (t.local)
                e.push({ icon: "delete_forever", text: "Delete…", action: "removeLibrary" });
            e.push({ icon: "block", text: t.banned ? "Unban this track" : "Ban this track", action: t.banned ? "unban" : "ban" });
            if (kind === "queue")
                return e;   // a queue row plays from the entries at the top
            if (t.inLibrary && !streaming)
                libraryEntries(e, "track", true);
            sep();
            e.push({ icon: "play_arrow", text: "Play now", action: "now" });
            e.push({ icon: "playlist_play", text: "Add next", action: "next" });
            e.push({ icon: "queue_music", text: "Queue", action: "queue" });
            e.push({ icon: "radio", text: "Start radio", action: "radio" });
        } else if (kind === "album") {
            e.push({ icon: "sell", text: "Add to tag…", action: "tag" });
            e.push({ icon: "share", text: "Share…", action: "share" });
            if (t.local)
                e.push({ icon: "folder_open", text: "Go to folder", action: "goFolder" });
            if (t.local)
                e.push({ icon: "edit", text: "Edit album…", action: "edit" });
            if (t.inLibrary && t.service)
                e.push({ icon: "delete_outline", text: "Remove from library…", action: "removeLibrary" });
            if (t.local)
                e.push({ icon: "delete_forever", text: "Delete…", action: "removeLibrary" });
            e.push({ icon: "block", text: t.banned ? "Unban this album" : "Ban this album", action: t.banned ? "unban" : "ban" });
            if (t.inLibrary && !t.service)
                libraryEntries(e, "album", true);
            sep();
            e.push({ icon: "shuffle", text: "Shuffle", action: "play:shuffle" });
            e.push({ icon: "playlist_play", text: "Add next", action: "play:next" });
            e.push({ icon: "queue_music", text: "Queue", action: "play:queue" });
            e.push({ icon: "radio", text: "Start radio", action: "play:radio" });
            if ((t.artists || []).length)
                sep();
            for (const a of (t.artists || []))
                e.push({ icon: "person", round: true, text: "Go to " + a.name, action: "go:artist:" + a.key });
        } else if (kind === "artist") {
            e.push({ icon: "sell", text: "Add to tag…", action: "tag" });
            e.push({ icon: "share", text: "Share…", action: "share" });
            if (t.artistName)
                e.push({ icon: "music_note", text: "View tracks in library", action: "artistTracks" });
            if (t.artistOid)
                e.push({ icon: "album", text: "View albums in library", action: "artistAlbums" });
            e.push({ icon: "block", text: t.banned ? "Unban this artist" : "Ban this artist", action: t.banned ? "unban" : "ban" });
        } else if (kind === "mix") {
            // A Daily Mix: play it, or keep it as a playlist (Roon's "Save daily mix").
            e.push({ icon: "play_arrow", text: "Play now", action: "mix:now" });
            e.push({ icon: "playlist_play", text: "Add next", action: "mix:next" });
            e.push({ icon: "queue_music", text: "Queue", action: "mix:queue" });
            e.push({ separator: true });
            e.push({ icon: "playlist_add", text: "Save daily mix", action: "saveMix" });
        } else if (kind === "work") {
            e.push({ icon: "sell", text: "Add to tag…", action: "tag" });
            e.push({ icon: "block", text: t.banned ? "Unban this composition" : "Ban this composition", action: t.banned ? "unban" : "ban" });
            sep();
            e.push({ icon: "play_arrow", text: "Play now", action: "play:now" });
            e.push({ icon: "playlist_play", text: "Add next", action: "play:next" });
            e.push({ icon: "queue_music", text: "Queue", action: "play:queue" });
        } else if (kind === "playlist") {
            if (!t.service)
                e.push({ icon: "sell", text: "Add to tag…", action: "tag" });
            if (t.editable) {
                e.push({ icon: "edit", text: "Edit…", action: "editPlaylist" });
                e.push({ icon: "drive_file_move", text: "Move…", action: "movePlaylist" });
            }
            e.push({ icon: "content_copy", text: "Copy…", action: "copy" });
            if (t.deletable)
                e.push({ icon: "delete", text: "Delete playlist", action: "delete" });
            sep();
            e.push({ icon: "play_arrow", text: "Play now", action: "play:now" });
            e.push({ icon: "shuffle", text: "Shuffle", action: "play:shuffle" });
            e.push({ icon: "playlist_play", text: "Add next", action: "play:next" });
            e.push({ icon: "queue_music", text: "Queue", action: "play:queue" });
        }
        return e;
    }
    function trigger(entry) {
        const a = entry.action, k = root.kind, oid = root.t.oid || "";
        if (a.startsWith("go:album:")) { close(); root.openAlbum(a.substring(9)); return; }
        if (a.startsWith("go:artist:")) { close(); root.openArtist(a.substring(10)); return; }
        if (a.startsWith("go:work:")) { close(); root.openWork(a.substring(8)); return; }
        if (a === "tag") { close(); root.editTags(k, oid); return; }
        if (a === "goFolder") { close(); Roon.goToFolder(k === "album" ? "album" : "track", k === "queue" ? (root.t.trackOid || "") : oid); return; }
        if (a === "removeLibrary") {
            close();
            const dk = k === "queue" ? "track" : k, doid = k === "queue" ? (root.t.trackOid || "") : oid;
            // An empty oid is the open page's own album (its header's ⋯): loomd resolves that itself,
            // which requestRemoveFromLibrary would refuse to send.
            if (doid) Roon.requestRemoveFromLibrary(dk, doid); else Roon.muse("previewDelete", { kind: dk, oid: "" });
            return;
        }
        if (a === "edit") { close(); root.editRequested(k === "album" ? "album" : "track", root.editOid); return; }
        if (a === "hide" || a === "libReScan" || a === "libReIdentify" || a === "libReAnalyze") {
            close();
            const lk = k === "album" ? "album" : "track";
            if (root.editOid === "") return;
            Roon.muse(a === "hide" ? "libHide" : a, a === "hide" ? { kind: lk, oids: [root.editOid], hide: !root.hiddenNow } : { kind: lk, oids: [root.editOid] });
            return;
        }
        if (a === "share") {
            close();
            const sk = k === "queue" ? "track" : k, soid = k === "queue" ? (root.t.trackOid || "") : oid;
            root.shareRequested(sk, soid, root.t.title || "");
            return;
        }
        if (a.startsWith("mix:")) { close(); Roon.playHome("mix", oid, a.substring(4)); return; }
        if (a === "saveMix") { close(); Roon.saveDailyMix(oid, ""); root.toast("Saving the mix as a playlist."); return; }
        if (a.startsWith("tagScope:")) { close(); root.queueTags(a.substring(9)); return; }
        if (a.startsWith("exportScope:")) { close(); root.queueExport(a.substring(12)); return; }
        if (a === "radioExplicit") { close(); Roon.muse("setRadioExplicitFilter", { on: !Roon.radioInfo.explicitFilter }); return; }
        if (a === "radioLibrary") { close(); Roon.muse("setRadioLibraryOnly", { on: !Roon.radioInfo.libraryOnly }); return; }
        if (a === "radioDebug") { close(); root.copyText(Roon.radioInfo.debugId || ""); return; }
        if (a === "artistAlbums") { close(); root.viewArtistAlbums(root.t.artistOid || "", root.t.artistName || ""); return; }
        if (a === "artistTracks") { close(); root.viewArtistTracks(root.t.artistName || ""); return; }
        if (a === "editPlaylist") { close(); root.editPlaylist(oid); return; }
        if (a === "movePlaylist") { close(); root.movePlaylist(oid); return; }
        if (a.startsWith("addScope:")) { close(); root.addToPlaylist("queueAll", "", { scope: a.substring(9) }, true); return; }
        if (a === "rename" || a === "copy") {
            close();
            root.askName(k, oid, a, a === "rename" ? "Rename playlist" : "Copy playlist", a === "rename" ? (root.t.title || "") : (root.t.title || "") + " (copy)");
            return;
        }
        if (a === "delete") { close(); root.confirmDelete(k, oid, root.t.title || ""); return; }
        if (a === "clearUpcoming" || a === "clearAll") { close(); Roon.clearQueue(a === "clearAll"); return; }
        if (a.startsWith("play:")) {
            close();
            // Always the menu's own item: the album's key, the playlist's or the work's oid.
            // (An empty oid is the open page's own playlist or work: the menu came from its header.)
            if (k === "album") { if (root.t.albumKey) Roon.playAlbum(root.t.albumKey, a.substring(5)); }
            else if (k === "playlist") Roon.playPlaylist(a.substring(5), "", oid);
            else if (k === "work") Roon.playWork(a.substring(5), oid);
            return;
        }
        act(a, entry.args);
    }

    // One left edge for everything: the header, the quick group and the rows all start at `inset`.
    readonly property real inset: Ui.spacingS
    component Entry: Rectangle {
        id: row
        property var entry: ({})
        width: parent ? parent.width : 0
        height: entry.separator ? 9 : entry.header ? 32 : 44
        radius: Theme.radius("xs")
        color: "transparent"
        ToolTip.visible: !!entry.tip && area.containsMouse
        ToolTip.delay: 600
        ToolTip.text: entry.tip || ""
        Rectangle {
            visible: !!row.entry.separator
            anchors.centerIn: parent
            width: parent.width - root.inset * 2
            height: 1
            color: Theme.outlineVariant
            opacity: 0.6
        }
        StateLayer { visible: !row.entry.separator && !row.entry.header; radius: row.radius; hovered: area.containsMouse; pressed: area.pressed }
        StyledText {
            visible: !!row.entry.header
            x: root.inset
            anchors.verticalCenter: parent.verticalCenter
            text: row.entry.text || ""
            font.pixelSize: Ui.fontSizeSmall
            font.weight: Ui.fontWeightMedium
            color: Theme.onSurfaceVariant
        }
        Row {
            visible: !row.entry.separator && !row.entry.header
            x: root.inset
            anchors.verticalCenter: parent.verticalCenter
            spacing: Ui.spacingM
            Item {
                width: 24; height: 24
                anchors.verticalCenter: parent.verticalCenter
                DIcon { anchors.centerIn: parent; name: row.entry.icon || ""; visible: !row.entry.image; color: Theme.onSurfaceVariant }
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
            enabled: !row.entry.separator && !row.entry.header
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
            // Header: what this menu is about, with its heart.
            Item {
                width: parent.width
                height: 48 + Ui.spacingS * 2
                CoverArt {
                    id: headCover
                    x: root.inset
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48; height: 48
                    imageKey: root.t.image || ""
                    circle: !!root.t.round
                    radius: Theme.radius("s")
                    requestSize: 96
                    placeholderIcon: root.kind === "artist" ? "person" : root.kind === "playlist" ? "queue_music" : root.kind === "queueAll" || root.kind === "mix" ? "queue_music" : "album"
                }
                Column {
                    anchors.left: headCover.right
                    anchors.leftMargin: Ui.spacingM
                    anchors.right: heart.visible ? heart.left : parent.right
                    anchors.rightMargin: Ui.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { width: parent.width; text: root.t.title || ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    StyledText {
                        width: parent.width
                        visible: text !== ""
                        text: root.kind === "queueAll"
                              ? (root.t.upcoming === 1 ? "1 upcoming item" : (root.t.upcoming || 0) + " upcoming items")
                              : (root.t.subtitle || "")
                        color: Theme.onSurfaceVariant
                    }
                }
                DIconButton {
                    id: heart
                    visible: root.trackLike || root.kind === "album" || root.kind === "artist"
                    anchors.right: parent.right
                    anchors.rightMargin: root.inset - (buttonSize - Ui.iconSize) / 2
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "favorite"
                    iconFilled: !!root.t.favorite
                    iconColor: root.t.favorite ? Theme.primary : Theme.onSurfaceVariant
                    tooltip: root.t.favorite ? "Remove from favourites" : "Add to favourites"
                    onClicked: root.act(root.t.favorite ? "unfavorite" : "favorite")
                }
            }
            // Quick actions: Roon's three, an M3E connected button group.
            Row {
                id: quick
                visible: root.kind !== "queueAll" && root.kind !== "mix"
                x: root.inset
                width: parent.width - root.inset * 2
                spacing: 2
                bottomPadding: Ui.spacingXS
                Repeater {
                    model: [
                        { icon: "library_add", text: "Library", action: "addLibrary", enabled: root.kind !== "queueAll" && !root.t.inLibrary && !!root.t.service },
                        { icon: "playlist_add", text: "Playlist", action: "playlist", enabled: true },
                        { icon: "schedule", text: "Listen Later", action: "listenLater",
                          enabled: (root.trackLike || root.kind === "album" || root.kind === "artist") && !root.t.listenLater }
                    ]
                    delegate: Rectangle {
                        id: q
                        required property var modelData
                        required property int index
                        width: (quick.width - 4) / 3
                        height: 64
                        topLeftRadius: index === 0 ? Theme.radius("m") : Theme.radius("xs")
                        bottomLeftRadius: topLeftRadius
                        topRightRadius: index === 2 ? Theme.radius("m") : Theme.radius("xs")
                        bottomRightRadius: topRightRadius
                        color: Theme.surfaceContainerHigh
                        opacity: modelData.enabled ? 1 : 0.38
                        Accessible.role: Accessible.Button
                        Accessible.name: q.modelData.action === "addLibrary" ? "Add to library" : q.modelData.action === "playlist" ? "Add to playlist" : "Add to Listen Later"
                        // The state layer takes the button's own corners, so it never pokes out of them.
                        Rectangle {
                            anchors.fill: parent
                            topLeftRadius: q.topLeftRadius; bottomLeftRadius: q.bottomLeftRadius
                            topRightRadius: q.topRightRadius; bottomRightRadius: q.bottomRightRadius
                            color: Theme.onSurface
                            opacity: qa.pressed ? Ui.pressOpacity : qa.containsMouse ? Ui.hoverOpacity : 0
                            Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
                        }
                        Column {
                            anchors.centerIn: parent
                            spacing: 2
                            DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: q.modelData.icon; color: Theme.onSurface }
                            StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: q.modelData.text; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                        }
                        MouseArea {
                            id: qa
                            anchors.fill: parent
                            enabled: q.modelData.enabled
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (q.modelData.action === "playlist") {
                                    const k = root.kind, oid = root.t.oid || "";
                                    root.close();
                                    root.addToPlaylist(k, oid, {}, k !== "artist" && k !== "playlist");
                                } else {
                                    root.act(q.modelData.action);
                                }
                            }
                        }
                    }
                }
            }
            // The queue's ⋯: Roon's "Add to a playlist" with its picker of which items.
            Repeater {
                model: root.kind === "queueAll" ? [
                    { scope: "upcoming", n: root.t.upcoming || 0, text: (root.t.upcoming === 1 ? "1 upcoming item" : (root.t.upcoming || 0) + " upcoming items") },
                    { scope: "previous", n: root.t.previous || 0, text: (root.t.previous === 1 ? "1 previously queued item" : (root.t.previous || 0) + " previously queued items") },
                    { scope: "all", n: (root.t.upcoming || 0) + (root.t.previous || 0) + 1, text: "Everything in the queue" }
                ] : []
                delegate: Entry {
                    required property var modelData
                    visible: modelData.n > 0
                    entry: ({ icon: "playlist_add", text: "Add " + modelData.text.replace(/^E/, "e") + " to a playlist…", action: "addScope:" + modelData.scope })
                }
            }
            // ... and to a tag, and Export: the same three parts of the queue.
            Repeater {
                model: root.kind === "queueAll" ? [
                    { scope: "upcoming", n: root.t.upcoming || 0, text: (root.t.upcoming === 1 ? "1 upcoming item" : (root.t.upcoming || 0) + " upcoming items") },
                    { scope: "previous", n: root.t.previous || 0, text: (root.t.previous === 1 ? "1 previously queued item" : (root.t.previous || 0) + " previously queued items") },
                    { scope: "all", n: (root.t.upcoming || 0) + (root.t.previous || 0) + 1, text: "everything in the queue" }
                ] : []
                delegate: Entry {
                    required property var modelData
                    visible: modelData.n > 0
                    height: visible ? 44 : 0
                    entry: ({ icon: "sell", text: "Add " + modelData.text + " to a tag…", action: "tagScope:" + modelData.scope })
                }
            }
            Repeater {
                model: root.kind === "queueAll" ? [
                    { scope: "upcoming", n: root.t.upcoming || 0, text: (root.t.upcoming === 1 ? "1 upcoming item" : (root.t.upcoming || 0) + " upcoming items") },
                    { scope: "previous", n: root.t.previous || 0, text: (root.t.previous === 1 ? "1 previously queued item" : (root.t.previous || 0) + " previously queued items") },
                    { scope: "all", n: (root.t.upcoming || 0) + (root.t.previous || 0) + 1, text: "everything in the queue" }
                ] : []
                delegate: Entry {
                    required property var modelData
                    visible: modelData.n > 0
                    height: visible ? 44 : 0
                    entry: ({ icon: "file_download", text: "Export " + modelData.text + "…", action: "exportScope:" + modelData.scope })
                }
            }
            Entry { visible: root.kind === "queueAll"; entry: ({ separator: true }) }
            Repeater {
                model: root.entries()
                delegate: Entry {
                    required property var modelData
                    entry: modelData
                }
            }
        }
    }
}
