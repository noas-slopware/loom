import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's album browser: serif title + count, Play now, then one toolbar of XS pills (Focus,
// the heart, the applied Focus values, Create Smart Playlist | sort, Filter), the Focus panel
// under it when open, and the cover grid.
Item {
    id: root
    signal openAlbum(string key)
    readonly property real margin: Ui.spacingXL
    readonly property var view: Roon.albumsView
    readonly property var applied: view.focus || []
    readonly property bool narrowed: applied.length > 0 || !!view.favorites || !!(view.filter || "").trim()
    property bool filtering: false
    // Roon's selection bar: "Select" ticks covers (a click picks instead of opening). The bar is loomd's `selectionBar` for the
    // `albums` surface; Select all is the whole query (page "albums", all: true), not only the covers that are loaded.
    readonly property alias sel: albumSel
    readonly property bool selecting: albumSel.active
    SelectionState { id: albumSel; surface: "albums"; kind: "album"; page: "albums"; context: "grid" }
    function pick(cell) {
        const o = String(cell.model.oid || "");
        if (o !== "") albumSel.toggle(o, { oid: o, key: cell.key });
    }
    function closeSelection() { albumSel.close(); }
    Keys.onEscapePressed: if (selecting) closeSelection()
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: albumSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: albumSel.selectNone() }
    // Screenshot hook: tick the first n covers.
    function shotPick(n) { albumSel.begin(); for (let i = 0; i < n && i < Roon.albums.count; i++) { const r = Roon.albums.get(i); albumSel.toggle(String(r.oid), { oid: String(r.oid), key: r.key }); } }
    // The shell's "/" shortcut: show the Filter field (it takes the focus when it appears).
    function focusFilter() { filtering = true; }
    // Type to jump (shell/ShellA.qml): the row loomd's browserJump found.
    function jumpToIndex(i) { grid.positionViewAtIndex(i, GridView.Beginning); }

    // Ctrl+G: the Focus panel.
    function toggleFocus() { focusOpen = !focusOpen; }
    property bool focusOpen: false
    // The panel lives in the grid's header: when it opens or closes, keep the header in view
    // (GridView would otherwise hold the first cover still and push the header up).
    onFocusOpenChanged: { Roon.watchFocus(focusOpen); Qt.callLater(() => grid.positionViewAtBeginning()); }
    Component.onDestruction: if (focusOpen) Roon.watchFocus(false)
    // "25 of 777 albums": the whole library's count (Home's stats, or the last unnarrowed total).
    property int libraryTotal: 0
    readonly property int albumsTotal: libraryTotal > 0 ? libraryTotal : (Roon.home.stats || {}).albums || 0
    Connections {
        target: Roon.albums
        function onTotalChanged() { if (!root.narrowed && Roon.albums.total > 0) root.libraryTotal = Roon.albums.total; }
    }
    Component.onCompleted: if (!narrowed) libraryTotal = Roon.albums.total

    function change(delta) {
        const v = Object.assign({}, root.view);
        for (const k in delta)
            v[k] = delta[k];
        Roon.setAlbumsView(v);
    }
    // A value picked in the panel or View more: applied, or taken off again. Columns that hold
    // one value (decade, most played, played/added in the last, star rating) swap it.
    function single(column, id) {
        return ["decade", "mostplayed", "played", "added"].indexOf(column) >= 0 || (column === "rating" && id !== "picks");
    }
    function chipText(column, value) {
        switch (column) {
        case "mostplayed": return value.id + " Most played";
        case "played": return value.id === "7300" ? "Played" : "Played in the last " + value.text.toLowerCase();
        case "added": return "Added in the last " + value.text.toLowerCase();
        default: return value.text;
        }
    }
    function toggleValue(column, value) {
        if (value.kind === "range") {
            const cur = root.applied.find(x => x.column === value.id);
            moreDialog.openRange(value.id, value.id === "disccount" ? "Disc count" : "Track count",
                                 value.rangeMin || 1, value.rangeMax || 50,
                                 cur ? (cur.min || 0) : 0, cur ? (cur.max || 0) : 0);
            return;
        }
        const f = root.applied.slice();
        const at = f.findIndex(x => x.column === column.id && x.id === value.id);
        if (at >= 0) {
            f.splice(at, 1);
        } else {
            if (single(column.id, value.id))
                for (let i = f.length - 1; i >= 0; i--)
                    if (f[i].column === column.id && single(f[i].column, f[i].id))
                        f.splice(i, 1);
            f.push({ column: column.id, id: value.id, text: chipText(column.id, value), exclude: false });
        }
        change({ focus: f });
    }
    function applyRange(columnId, id, text, extra) {
        const f = root.applied.filter(x => x.column !== columnId);
        const item = Object.assign({ column: columnId, id: id, text: text, exclude: false }, extra || {});
        f.push(item);
        change({ focus: f });
    }
    // Duplicates, Hidden, Track count and Disc count have no "leave out" side in Roon's criteria.
    function canExclude(f) {
        if (f.column === "trackcount" || f.column === "disccount") return false;
        return !((f.column === "inspector") && (f.id === "duplicates" || f.id === "hidden"));
    }

    GridView {
        id: grid
        currentIndex: -1   // no current row: new rows would take the focus from the header's search field (see TablePage)
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Ui.spacingXL
        readonly property int columns: Math.max(2, Math.floor((width + 0) / (Ui.coverCell + gap)))
        cellWidth: width / columns
        cellHeight: cellWidth - gap + 72
        clip: true
        model: Roon.albums
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        // The header (toolbar, chips, Focus panel) changes height; GridView would hold the first
        // cover still and push the header up. Keep the top in view unless the user scrolled away.
        // "At the top" is read when the header changes, from where the view sits against the old header (the view
        // holds the first row still, or has already moved to the new top), so a wheel, the scroll bar or the keys
        // count as scrolling away too: only flicks did, and opening the queue (a narrower header that wraps) threw a
        // wheel-scrolled page back to the top (#21).
        property real headerHeight: 0
        // New cell sizes (the queue sliding in, a resize, another column count) keep the first visible cell at the
        // top; the raw offset would land rows away from where the reader was. The anchor comes only from scrolling at a
        // settled width: while the width moves, the view shifts its own offset and that is not the reader's place.
        property int topIndex: -1
        property real anchorWidth: -1
        onContentYChanged: if (width === anchorWidth) topIndex = contentY <= originY + 1 ? -1 : indexAt(cellWidth / 2, contentY + cellHeight / 2)
        onCellHeightChanged: Qt.callLater(reanchor)
        function reanchor() {
            forceLayout();
            if (topIndex >= 0)
                positionViewAtIndex(topIndex, GridView.Beginning);
            anchorWidth = width;
        }
        Connections {
            target: grid.headerItem
            function onHeightChanged() {
                const wasTop = grid.contentY <= -grid.headerHeight + 1 || grid.contentY <= grid.originY + 1;
                grid.headerHeight = grid.headerItem.height;
                if (wasTop)
                    Qt.callLater(() => grid.positionViewAtBeginning());
            }
        }

        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            spacing: Ui.spacingL
            bottomPadding: Ui.spacingL
            PageHeader {
                title: "My Albums"
                subtitle: root.narrowed && root.albumsTotal > 0 ? Ui.countOf(Roon.albums.total, "albums").replace(/ albums?$/, "") + " of " + Ui.countOf(root.albumsTotal, "albums")
                                                                 : Ui.countOf(Roon.albums.total, "albums")
            }
            LibraryEmpty { width: grid.width - grid.gap; noun: "albums"; empty: Roon.albums.count === 0 && !Roon.albums.loading; narrowed: root.narrowed }
            DSplitButton {
                text: "Play now"
                iconName: "play_arrow"
                onClicked: Roon.playAlbumsView("now")
                onMenuTriggered: a => Roon.playAlbumsView(a)
                menuItems: [
                    { text: "Shuffle", icon: "shuffle", action: "shuffle" },
                    { text: "Add next", icon: "playlist_play", action: "next" },
                    { text: "Queue", icon: "queue_music", action: "queue" },
                    { text: "Start radio", icon: "radio", action: "radio" }
                ]
            }
            // One toolbar, one shape language: XS pills (DButton) and chips of the same height.
            Item {
                id: toolbar
                // Under 700 px the chips take a line and the sort and filter buttons the next (the browsers' bar does the same).
                readonly property bool narrow: width < 700
                width: grid.width - grid.gap
                height: narrow ? chips.height + Ui.spacingS + tools.height + (root.filtering ? Ui.spacingS + Ui.buttonHeightXS : 0)
                               : Math.max(Ui.buttonHeightXS, chips.height)
                Flow {
                    id: chips
                    anchors.left: parent.left
                    anchors.right: toolbar.narrow ? parent.right : tools.left
                    anchors.rightMargin: toolbar.narrow ? 0 : Ui.spacingL
                    anchors.top: toolbar.narrow ? parent.top : undefined
                    anchors.verticalCenter: toolbar.narrow ? undefined : parent.verticalCenter
                    spacing: Ui.spacingS
                    DButton {
                        id: focusButton
                        variant: root.focusOpen ? "filled" : "tonal"
                        text: "Focus"
                        iconName: root.focusOpen ? "expand_more" : "chevron_right"
                        buttonHeight: Ui.buttonHeightXS
                        // Roon's small screens: Focus opens the mini-focus dialog (every column in one dialog).
                        onClicked: toolbar.narrow ? miniFocus.open() : root.focusOpen = !root.focusOpen
                    }
                    DButton {
                        variant: root.view.favorites ? "filled" : "tonal"
                        iconName: "favorite"
                        buttonHeight: Ui.buttonHeightXS
                        Accessible.name: "Favorites"
                        onClicked: root.change({ favorites: !root.view.favorites })
                    }
                    Repeater {
                        model: root.applied
                        delegate: FocusChip {
                            required property var modelData
                            required property int index
                            text: modelData.text
                            exclude: !!modelData.exclude
                            canExclude: root.canExclude(modelData)
                            onToggled: {
                                const f = root.applied.slice();
                                f[index] = Object.assign({}, f[index], { exclude: !f[index].exclude });
                                root.change({ focus: f });
                            }
                            onRemoved: {
                                const f = root.applied.slice();
                                f.splice(index, 1);
                                root.change({ focus: f });
                            }
                        }
                    }
                    DButton {
                        visible: root.applied.length > 0 && Roon.features.smartPlaylists
                        variant: "text"
                        text: "Create Smart Playlist"
                        iconName: "playlist_add"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: smartDialog.open()
                    }
                    DButton {
                        visible: !!Window.window.editingSmart && Window.window.editingSmart.page === "albums"
                        variant: "filled"
                        text: "Update smart playlist"
                        iconName: "save"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: {
                            Roon.muse("updateSmartPlaylist", { oid: Window.window.editingSmart.oid, page: "albums" });
                            Window.window.editingSmart = null;
                        }
                    }
                }
                Row {
                    id: tools
                    anchors.right: toolbar.narrow ? undefined : parent.right
                    anchors.left: toolbar.narrow ? parent.left : undefined
                    anchors.top: toolbar.narrow ? chips.bottom : parent.top
                    anchors.topMargin: toolbar.narrow ? Ui.spacingS : 0
                    spacing: Ui.spacingS
                    Rectangle {
                        parent: toolbar.narrow ? toolbar : tools
                        x: 0
                        y: toolbar.narrow ? chips.height + Ui.spacingS + tools.height + Ui.spacingS : 0
                        visible: root.filtering
                        onVisibleChanged: if (visible) filterInput.forceActiveFocus()
                        width: toolbar.narrow ? toolbar.width : 220
                        height: Ui.buttonHeightXS
                        radius: height / 2
                        color: Theme.surfaceContainerHighest
                        TextInput {
                            id: filterInput
                            anchors.fill: parent
                            anchors.leftMargin: Ui.spacingM
                            anchors.rightMargin: Ui.spacingM
                            verticalAlignment: TextInput.AlignVCenter
                            font.family: Theme.fontFamily
                            font.pixelSize: Ui.fontSizeMedium
                            color: Theme.onSurface
                            clip: true
                            onTextEdited: filterDelay.restart()
                            Keys.onEscapePressed: { text = ""; root.filtering = false; root.change({ filter: "" }); }
                        }
                        Timer { id: filterDelay; interval: 300; onTriggered: root.change({ filter: filterInput.text }) }
                    }
                    SortButton { id: sortButton; page: "albums" }
                    DButton {
                        variant: root.selecting ? "filled" : "tonal"
                        text: "Select"
                        iconName: "checklist"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: albumSel.toggleMode()
                    }
                    DButton {
                        variant: root.filtering ? "filled" : "tonal"
                        text: "Filter"
                        iconName: "search"
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: {
                            root.filtering = !root.filtering;
                            if (root.filtering)
                                filterInput.forceActiveFocus();
                            else {
                                filterInput.text = "";
                                root.change({ filter: "" });
                            }
                        }
                    }
                }
            }
            AlbumFocusPanel {
                id: panel
                visible: root.focusOpen
                width: grid.width - grid.gap
                height: visible ? implicitHeight : 0
                columns: Roon.focusPage === "albums" ? Roon.focusColumns : []
                applied: root.applied
                modes: root.view.modes || ({})
                onValueClicked: (column, value) => root.toggleValue(column, value)
                onMoreClicked: column => { moreDialog.column = column; moreDialog.open(); }
                onModeChosen: (column, mode) => {
                    const m = Object.assign({}, root.view.modes || {});
                    m[column] = mode;
                    root.change({ modes: m });
                }
            }
        }

        delegate: Item {
            id: cell
            required property string key
            required property string title
            required property string artist
            required property string image
            // Optional roles (mock and older rows don't carry them): read through the model.
            required property var model
            readonly property bool compilation: !!model.compilation
            readonly property string format: model.format || ""
            readonly property int rating: typeof model.rating === "number" ? model.rating : -1
            readonly property bool isPick: !!model.isPick
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.image
                rating: cell.rating
                row: cell.model
                isPick: cell.isPick
                compilation: cell.compilation
                title: cell.title
                subtitle: cell.artist
                detail: cell.format
                onClicked: root.selecting ? root.pick(cell) : root.openAlbum(cell.key)
                selecting: root.selecting
                ticked: root.selecting && albumSel.ticked(cell.model.oid)
                selectable: true
                onSelectRequested: { if (!albumSel.active) albumSel.begin(); root.pick(cell); }
                menuKind: "album"
                menuOid: cell.model.oid || ""
                menuHint: ({ title: cell.title, subtitle: cell.artist, image: cell.image, albumKey: cell.key })
                playable: true
                onPlayClicked: Roon.playAlbum(cell.key, "now")
            }
        }
    }
    SelectionBar { sel: albumSel; visible: albumSel.active }
    FocusMiniDialog {
        id: miniFocus
        parent: Overlay.overlay
        page: "albums"
        canSmart: Roon.features.smartPlaylists
        columns: Roon.focusPage === "albums" ? Roon.focusColumns : []
        applied: root.applied
        modes: root.view.modes || ({})
        onAboutToShow: Roon.watchFocus(true)
        onClosed: if (!root.focusOpen) Roon.watchFocus(false)
        onValueClicked: (column, value) => root.toggleValue(column, value)
        onMoreClicked: column => { moreDialog.column = column; moreDialog.open(); }
        onModeChosen: (column, mode) => { const m = Object.assign({}, root.view.modes || {}); m[column] = mode; root.change({ modes: m }); }
        onSmartRequested: smartDialog.open()
    }
    FocusMoreDialog {
        id: moreDialog
        parent: Overlay.overlay
        applied: root.applied
        onValueClicked: (column, value) => root.toggleValue(column, value)
        onRangeChosen: (columnId, id, text, extra) => root.applyRange(columnId, id, text, extra)
        onCleared: columnId => root.change({ focus: root.applied.filter(x => x.column !== columnId) })
    }
    SmartPlaylistDialog {
        id: smartDialog
        parent: Overlay.overlay
        applied: root.applied
        onEditFocus: { if (toolbar.narrow) miniFocus.open(); else root.focusOpen = true; }
    }

    // Screenshot hooks (Main.showPage): open the panel, apply a value, open a menu or dialog.
    function shotFocus() { root.focusOpen = true; }
    function shotMini() { miniFocus.open(); }
    function shotApply(columnId, valueId) {
        const c = Roon.focusColumns.find(x => x.id === columnId);
        const v = c ? (c.all || c.values).find(x => x.id === valueId) || c.values[0] : null;
        if (c && v) root.toggleValue(c, v);
    }
    function shotSortMenu() { grid.headerItem && sortButtonRef().openMenu(); }
    function sortButtonRef() { return grid.headerItem ? findChild(grid.headerItem, "SortButton") : null; }
    function findChild(item, typeName) {
        for (let i = 0; i < item.children.length; i++) {
            const c = item.children[i];
            if (c.page !== undefined && c.openMenu !== undefined) return c;
            const r = findChild(c, typeName);
            if (r) return r;
        }
        return null;
    }
    function shotMore(columnId) {
        const c = Roon.focusColumns.find(x => x.id === columnId);
        if (c) { moreDialog.column = c; moreDialog.open(); }
    }
    function shotHeader(columnId) { const p = findPanel(grid.headerItem); if (p) p.openHeaderMenu(columnId); }
    function shotScroll(columnId) { const p = findPanel(grid.headerItem); if (p) p.scrollTo(columnId); }
    function findPanel(item) {
        if (!item) return null;
        for (let i = 0; i < item.children.length; i++) {
            const c = item.children[i];
            if (c.openHeaderMenu !== undefined) return c;
            const r = findPanel(c);
            if (r) return r;
        }
        return null;
    }
    function shotSmart() { smartDialog.open(); }
}
