import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A streaming shelf's MORE page (Roon's component_tidal_view_<albums|playlists|mixes|tracks|
// artists|genre_*>): the TIDAL mark before the title and the whole list, fetched a page at a
// time as it scrolls. Albums, mixes and artists are a cover grid, playlists the wide cards
// three to a row, tracks a table with Play now.
Item {
    id: root
    property var spec: ({})   // { service, method, args, title, kind }
    readonly property string kind: spec.kind || "albums"
    readonly property var model: Roon.shelf(spec.service || "tidal", spec.method || "", spec.args || {})
    readonly property real margin: Style.spacingXL
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal trackMenu(string oid, Item anchor)

    // Roon's selection on every view-all page: Ctrl+A selects all cells, Ctrl+D none (GMS_select_all / GMS_select_none), Ctrl+click or
    // long-press starts it, the shared bar (loomd's selectionBar) acts on the chosen items.
    readonly property alias sel: moreSel
    readonly property bool selecting: moreSel.active
    SelectionState {
        id: moreSel
        surface: root.kind === "tracks" ? "tracks" : root.kind === "artists" ? "artists" : root.kind === "albums" ? "albums" : "playlists"
        kind: root.kind === "tracks" ? "track" : root.kind === "artists" ? "artist" : root.kind === "albums" ? "album" : "playlist"
        context: root.kind === "tracks" ? "tracks" : "grid"
        loadedRows: function () { const out = []; for (let i = 0; i < root.model.count; i++) { const r = root.model.get(i); if (r && r.oid) out.push({ key: String(r.oid), row: { oid: String(r.oid), key: r.key } }); } return out; }
    }
    function closeSelection() { moreSel.close(); }
    function pick(row) { const o = String(row.oid || ""); if (o !== "") moreSel.toggle(o, { oid: o, key: row.key }); }
    Shortcut { sequence: "Ctrl+A"; enabled: root.visible; onActivated: { if (!moreSel.active) moreSel.begin(); moreSel.selectAll(); } }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: moreSel.selectNone() }
    Keys.onEscapePressed: if (selecting) closeSelection()
    SelectionBar { sel: moreSel; visible: moreSel.active }
    function loadMore() {
        if (model && model.count < model.total && !model.loading)
            Roon.shelfMore(spec.service || "tidal", spec.method, spec.args || {});
    }
    // Screenshot hook: the visible list's scroll position (fraction of its height).
    function scrollTo(fraction) {
        const v = kind === "tracks" ? tracksView : gridView;
        v.contentY = v.originY + Math.max(0, v.contentHeight - v.height) * fraction;
    }
    function trackOids() {
        const out = [];
        for (let i = 0; i < model.count; ++i)
            out.push(model.get(i).oid);
        return out.join(",");
    }

    Component {
        id: header
        Column {
            width: root.width - root.margin * 2
            spacing: Style.spacingS
            topPadding: Style.spacingM
            bottomPadding: Style.spacingL
            Item {
                width: parent.width
                height: Math.max(titleRow.height, playSplit.height)
                Row {
                    id: titleRow
                    spacing: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    TidalMark { visible: (root.spec.service || "tidal") === "tidal"; size: 36; anchors.verticalCenter: parent.verticalCenter }
                    PageHeader {
                        title: root.spec.title || ""
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                LoomSplitButton {
                    id: playSplit
                    visible: root.kind === "tracks"
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Play now"
                    iconName: "play_arrow"
                    menuItems: [
                        { text: "Shuffle", icon: "shuffle", action: "shuffle" },
                        { text: "Add next", icon: "playlist_play", action: "next" },
                        { text: "Add to queue", icon: "queue_music", action: "queue" }
                    ]
                    onClicked: if (root.model.count) Roon.playHome("tracks", root.trackOids(), "now")
                    onMenuTriggered: action => { if (root.model.count) Roon.playHome("tracks", root.trackOids(), action); }
                }
            }
            LineText {
                text: root.model ? (root.model.total + (root.kind === "tracks" ? " tracks" : root.kind === "artists" ? " artists" : root.kind === "albums" ? " albums" : " playlists")) : ""
                color: Style.onSurfaceVariant
            }
            LoadingState { visible: !!root.model && root.model.count === 0 && !!root.model.loading; width: parent.width }
            EmptyState { visible: !!root.model && root.model.count === 0 && !root.model.loading; width: parent.width; icon: "search_off"; text: "Nothing to show here yet." }
            // Track table header.
            Row {
                visible: root.kind === "tracks"
                width: parent.width
                height: visible ? 32 : 0
                leftPadding: Style.spacingL
                spacing: Style.spacingM
                LineText { width: 44 + Style.spacingM + tracksView.titleWidth; text: "Track"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; height: parent.height }
                LineText { width: tracksView.colWidth; text: "Artist"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; height: parent.height }
                LineText { width: tracksView.colWidth; text: "Album"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; height: parent.height }
                LineText { width: 56; text: "Length"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; horizontalAlignment: Text.AlignRight; height: parent.height }
            }
        }
    }

    // --- grids ----------------------------------------------------------------------------
    DGridView {
        id: gridView
        visible: root.kind !== "tracks"
        anchors.fill: parent
        // Half of every cell's gap on each side, so a tile's surface has room at the view's edge.
        anchors.leftMargin: root.margin - Style.spacingS
        anchors.rightMargin: root.margin - Style.spacingS
        clip: true
        model: visible ? root.model : null
        header: Item {
            width: gridView.width
            height: gridHead.height
            Loader { id: gridHead; x: Style.spacingS; width: parent.width - x * 2; sourceComponent: header }
        }
        footer: Item { width: 1; height: Style.spacingXL + Style.spacingS + Ui.pageEndInset }
        readonly property int columns: root.kind === "playlists"
            ? (Ui.compact ? 2 : 3) : Math.max(2, Math.floor((width + Style.spacingL) / (Ui.coverCell + Style.spacingL)))
        cellWidth: width / columns
        cellHeight: root.kind === "playlists" ? Math.max(148, Math.round((cellWidth - Style.spacingL) * 0.74)) + Style.spacingL
                  : root.kind === "mixes" ? cellWidth - Style.spacingL + 72
                  : root.kind === "artists" ? cellWidth - Style.spacingL + 48 : cellWidth - Style.spacingL + 104
        onAtYEndChanged: if (atYEnd) root.loadMore()
        // A first page shorter than the window can't be scrolled to its end: fetch on. (countChanged
        // comes before the view re-measures, so this waits for the new contentHeight.)
        onContentHeightChanged: if (count > 0 && contentHeight <= height) root.loadMore()
        delegate: Item {
            id: cell
            required property var model
            width: gridView.cellWidth
            height: gridView.cellHeight
            readonly property real inner: width - Style.spacingL
            Loader {
                x: Style.spacingS
                width: cell.inner
                sourceComponent: root.kind === "playlists" ? playlistCell : root.kind === "mixes" ? mixCell : albumCell
            }
            // Playlist and mix cells in selection mode: a click picks, a ring and a check show the pick.
            readonly property bool pickable: root.selecting && (root.kind === "playlists" || root.kind === "mixes")
            readonly property bool ticked: pickable && moreSel.ticked(String(cell.model.oid || ""))
            Rectangle {
                visible: cell.pickable
                x: Style.spacingS
                width: cell.inner; height: cell.height - Style.spacingL
                radius: Style.cornerRadiusL; color: "transparent"
                border.width: cell.ticked ? 3 : 0; border.color: Style.primary
                Rectangle {
                    x: Style.spacingS; y: Style.spacingS; width: 24; height: 24; radius: 12
                    color: cell.ticked ? Style.primary : Style.withAlpha(Style.chipSurfaceNested, 0.92)
                    border.width: cell.ticked ? 0 : 2; border.color: Style.onSurfaceVariant
                    DIcon { anchors.centerIn: parent; visible: cell.ticked; name: "check"; size: Style.iconSizeSmall; color: Style.onPrimary }
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.pick(cell.model) }
            }
            // Ctrl+click on a playlist or mix starts the selection.
            TapHandler {
                enabled: !cell.pickable && (root.kind === "playlists" || root.kind === "mixes")
                acceptedModifiers: Qt.ControlModifier
                onTapped: { if (!moreSel.active) moreSel.begin(); root.pick(cell.model); }
            }
            Component {
                id: albumCell
                AlbumCell {
                    width: cell.inner
                    imageKey: cell.model.image
                    overline: cell.model.date || ""
                    title: cell.model.title
                    subtitle: cell.model.artist || ""
                    detail: cell.model.format || ""
                    circle: cell.model.kind === "artist"
                    explicitContent: cell.model.explicit === true
                    tidal: cell.model.tidal === true
                    inLibrary: cell.model.inLibrary === true
                    onClicked: root.selecting ? root.pick(cell.model) : cell.model.kind === "artist" ? root.openArtist(cell.model.key) : root.openAlbum(cell.model.key)
                    menuKind: cell.model.kind === "artist" ? "artist" : "album"
                    menuOid: cell.model.oid || ""
                    menuHint: cell.model.kind === "artist" ? ({ title: cell.model.title || "", image: cell.model.image || "", round: true })
                                                           : ({ title: cell.model.title || "", subtitle: cell.model.artist || "", image: cell.model.image || "", albumKey: cell.model.key })
                    playable: cell.model.kind !== "artist"
                    onPlayClicked: Roon.playAlbum(cell.model.key, "now")
                    selectable: true
                    selecting: root.selecting
                    ticked: root.selecting && moreSel.ticked(String(cell.model.oid || ""))
                    onSelectRequested: { if (!moreSel.active) moreSel.begin(); root.pick(cell.model); }
                }
            }
            Component {
                id: playlistCell
                PlaylistCard {
                    width: cell.inner
                    height: Math.round(cell.inner * 0.74)
                    imageKey: cell.model.image
                    title: cell.model.title
                    tidal: cell.model.tidal === true
                    onClicked: root.openPlaylist(cell.model.oid); menuKind: "playlist"; menuOid: cell.model.oid || ""; menuHint: ({ title: cell.model.title || "", subtitle: cell.model.subtitle || "" })
                    onPlayClicked: Roon.playHome("playlist", cell.model.oid)
                }
            }
            Component {
                id: mixCell
                MixCard {
                    width: cell.inner
                    imageKey: cell.model.image
                    title: cell.model.title
                    subtitle: cell.model.subtitle || ""
                    onClicked: root.openPlaylist(cell.model.oid); menuKind: "playlist"; menuOid: cell.model.oid || ""; menuHint: ({ title: cell.model.title || "", subtitle: cell.model.subtitle || "" })
                    onPlayClicked: Roon.playHome("playlist", cell.model.oid)
                }
            }
        }
    }

    // --- track table ------------------------------------------------------------------------
    DListView {
        id: tracksView
        visible: root.kind === "tracks"
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        model: visible ? root.model : null
        header: header
        footer: Item { width: 1; height: Style.spacingXL + Style.spacingS + Ui.pageEndInset }
        spacing: Style.spacingXXS
        // Row content sits inside ListRow's 16 px side padding: cover, title, artist, album,
        // then length and ⋯ anchored right.
        readonly property real innerWidth: width - 2 * Style.spacingL
        readonly property real colWidth: Math.floor(innerWidth * 0.22)
        readonly property real titleWidth: innerWidth - 44 - 2 * colWidth - 3 * Style.spacingM - (56 + Style.spacingS + 40 + Style.spacingM)
        onAtYEndChanged: if (atYEnd) root.loadMore()
        onContentHeightChanged: if (count > 0 && contentHeight <= height) root.loadMore()
        delegate: ListRow {
            id: row
            required property var model
            required property int index
            width: tracksView.width
            height: 60
            first: index === 0
            last: index === tracksView.count - 1
            selectable: true
            selected: root.selecting && moreSel.ticked(String(row.model.oid || ""))
            onSelectRequested: { if (!moreSel.active) moreSel.begin(); root.pick(row.model); }
            // Roon plays the clicked track and queues the ones after it (a view-all list of tracks plays from here).
            onClicked: {
                if (root.selecting) { root.pick(row.model); return; }
                const oids = [];
                for (let i = row.index; i < root.model.count; ++i) {
                    const r = root.model.get(i);
                    if (r && r.oid) oids.push(String(r.oid));
                }
                if (oids.length > 1) Roon.muse("playSelection", { kind: "track", oids: oids, how: "now" });
                else Roon.trackAction(row.model.oid, "now");
            }
            onContextRequested: (x, y) => root.trackMenu(row.model.oid, row.pointerAt(x, y))
            Row {
                anchors.fill: parent
                spacing: Style.spacingM
                CoverArt {
                    width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    imageKey: row.model.image
                    requestSize: 88
                    radius: Style.cornerRadiusS
                    placeholderIcon: "music_note"
                }
                Row {
                    width: tracksView.titleWidth
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingXS
                    LineText {
                        id: tt
                        width: Math.min(implicitWidth, parent.width - 60)
                        text: row.model.title
                        font.weight: Style.fontWeightMedium
                    }
                    ExplicitBadge { visible: row.model.explicit === true; anchors.verticalCenter: tt.verticalCenter }
                    TidalMark { visible: row.model.tidal === true; size: 13; color: Style.onSurfaceVariant; anchors.verticalCenter: tt.verticalCenter }
                    DIcon { visible: row.model.inLibrary === true; name: "library_music"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant; anchors.verticalCenter: tt.verticalCenter }
                }
                Item {
                    width: tracksView.colWidth
                    height: parent.height
                    LinkText {
                        width: Math.min(implicitWidth, parent.width)
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.model.artist
                        color: Style.onSurfaceVariant
                        linkEnabled: !!row.model.artistKey
                        onActivated: root.openArtist(row.model.artistKey)
                    }
                }
                Item {
                    width: tracksView.colWidth
                    height: parent.height
                    LinkText {
                        width: Math.min(implicitWidth, parent.width)
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.model.album
                        color: Style.onSurfaceVariant
                        linkEnabled: !!row.model.albumKey
                        onActivated: root.openAlbum(row.model.albumKey)
                    }
                }
            }
            LineText {
                anchors.right: more.left
                anchors.rightMargin: Style.spacingS
                anchors.verticalCenter: parent.verticalCenter
                width: 56
                horizontalAlignment: Text.AlignRight
                text: row.model.length
                color: Style.onSurfaceVariant
                font.features: { "tnum": 1 }
            }
            LoomIconButton {
                id: more
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                iconName: "more_horiz"
                tooltipText: "More"
                onClicked: root.trackMenu(row.model.oid, more)
            }
        }
    }
}
