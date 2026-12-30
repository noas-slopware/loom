import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One folder, like Roon's folder page: breadcrumbs (All folders › Music › ...), title, "N tracks ·
// size", Play now split (everything under it, subfolders too) and the heart (favorite folder), then
// Roon's folder table: Filter, a gear to pick columns, headers that sort (the Core sorts: the list
// is paged), and the folder's subfolders, tracks and other files. Subfolders open, tracks play.
// On a phone the table is two-line rows and Sort is a menu. The folder comes from the page's args
// {location, path}; back/forward call reload(), which asks the Core for that folder again.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string location: ""
    property string folderPath: ""
    title: info.title || "Folder"

    // loomd has one open folder, so every folder page in the stack shares folderInfo and its rows. Only the current page
    // follows them: a page behind keeps its header and drops its rows (back reloads it). Each of them used to rebuild
    // its rows with the folder in front, which froze the app a few folders deep.
    property var info: ({})
    Binding {
        target: page
        property: "info"
        value: Roon.folderInfo || ({})
        when: page.isCurrentPage
        restoreMode: Binding.RestoreNone
    }
    readonly property var items: Roon.library("folderItems")
    // The rows go a moment after the page does: Main records the page's scroll position while it is being left.
    property bool showRows: true
    onIsCurrentPageChanged: if (isCurrentPage) showRows = true; else Qt.callLater(() => { showRows = isCurrentPage; });
    readonly property bool compact: root.compact
    readonly property bool showArt: Roon.prefs.folderArt === true
    property string filterText: ""
    // Roon's selection in the folder browser: track and folder rows ticked, in view order. loomd expands a folder to the tracks
    // under it (selectionBar: "N tracks selected"; every selection command runs on those tracks).
    SelectionState {
        id: selState
        provider: function () {
            const out = [];
            for (let i = 0; i < page.items.count; ++i) {
                const r = page.items.get(i);
                if (r && (r.kind === "track" || r.kind === "folder") && r.oid) out.push({ oid: String(r.oid), i: i });
            }
            return out;
        }
    }
    readonly property bool selectionActive: selState.active
    // Screenshot hook ("folder@shotBar@2"): the selection bar with n tracks ticked.
    function shotBar(n) {
        selState.active = true;
        let left = Number(n) || 1;
        for (let i = 0; i < page.items.count && left > 0; ++i) {
            const r = page.items.get(i);
            if (r && r.kind === "track" && r.oid) { selState.toggle(String(r.oid), i); --left; }
        }
    }

    // Roon's folder table columns (folderbrowser.broo), by FolderItemOrdering: ord is what a header
    // click sorts by, role the row field it shows. Flexible columns share what is left.
    readonly property var allColumns: [
        { id: "TrackNumber", ord: 0, label: "#", menu: "Track number", role: "number", width: 2, right: true },
        { id: "Name", ord: 1, label: "Name", menu: "Name", role: "name", flex: 4, min: 12 },
        { id: "TrackLength", ord: 2, label: "Length", menu: "Length", role: "length", width: 4, right: true },
        { id: "AlbumPerformedBy", ord: 3, label: "Album Artist", menu: "Album artist", role: "albumArtist", flex: 2, min: 5 },
        { id: "TrackMainPerformer", ord: 4, label: "Artist", menu: "Artist", role: "artist", flex: 2, min: 5, linksRole: "artists" },
        { id: "TrackComposer", ord: 5, label: "Composer", menu: "Composer", role: "composer", flex: 2, min: 5, linksRole: "composers" },
        { id: "AlbumTitle", ord: 6, label: "Album", menu: "Album", role: "album", flex: 2, min: 5, linkKey: "albumKey" },
        { id: "Format", ord: 7, label: "Format", menu: "Format", role: "format", width: 8.5 },
        { id: "Date", ord: 8, label: "Release Date", menu: "Release date", role: "date", width: 6.5 },
        { id: "DateAdded", ord: 9, label: "Date Added", menu: "Date added", role: "added", width: 6 },
        { id: "DateModified", ord: 10, label: "Date Modified", menu: "Date modified", role: "modified", width: 6.5 },
        { id: "Size", ord: 11, label: "Size", menu: "Size", role: "size", width: 5, right: true },
        { id: "PlayCount", ord: 12, label: "Plays", menu: "Plays", role: "plays", width: 3.2, right: true },
        { id: "LastPlayed", ord: 13, label: "Last Played", menu: "Last played", role: "lastPlayed", width: 6 }
    ]
    readonly property var view: Roon.folderView || ({})
    readonly property var shownColumns: allColumns.filter(c => (view.columns || []).indexOf(c.id) >= 0)
    // ComparerFactory.GetFolderItemComparerIsAscending: with no direction set, dates and plays run
    // newest/most first, the rest A-Z.
    readonly property bool ascending: view.direction === 1 || (view.direction === 0 && [9, 10, 12, 13].indexOf(view.sort) < 0)
    readonly property real cellSpacing: Kirigami.Units.largeSpacing
    readonly property real gu: Kirigami.Units.gridUnit
    readonly property real moreWidth: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.gridUnit
    // Row content sits inside the ItemDelegate's padding (largeSpacing each side).
    readonly property real tableWidth: list.width - probe.leftPadding - probe.rightPadding
    readonly property var widths: {
        const avail = tableWidth - moreWidth - cellSpacing * shownColumns.length;
        let fixed = 0, weights = 0;
        for (const c of shownColumns) {
            if (c.flex)
                weights += c.flex;
            else
                fixed += c.width * gu;
        }
        // Flexible columns get their share, at least their minimum; if the minimums don't fit they
        // all shrink together (text elides) so a row never runs past the ⋮ button.
        const space = Math.max(0, avail - fixed);
        const out = {};
        let total = 0;
        for (const c of shownColumns) {
            if (c.flex) {
                out[c.id] = Math.max(c.min * gu, space * c.flex / weights);
                total += out[c.id];
            } else {
                out[c.id] = c.width * gu;
            }
        }
        const scale = total > space && total > 0 ? space / total : 1;
        for (const c of shownColumns)
            if (c.flex)
                out[c.id] = Math.floor(out[c.id] * scale);
        return out;
    }

    function open() {
        if (!location)
            return;
        filterText = "";
        Roon.openFolder(location, folderPath || "");
    }
    function reload() { open(); }
    // Roon's Filter: the folder's rows (and what Play now plays) narrowed to matching names.
    function applyFilter(text) {
        filterText = text;
        Roon.openFolder(info.location || location, info.path !== undefined ? info.path : folderPath, text);
    }
    // A header click: that column, the column's own way first; again flips it.
    function sortBy(ord) {
        if (ord === view.sort)
            Roon.setFolderView({ direction: ascending ? 2 : 1 });
        else
            Roon.setFolderView({ sort: ord, direction: 0 });
    }
    function toggleColumn(id) {
        const cols = (view.columns || []).slice();
        const at = cols.indexOf(id);
        if (at >= 0) {
            if (cols.length === 1)
                return;   // the table keeps one column
            cols.splice(at, 1);
        } else {
            cols.push(id);
        }
        Roon.setFolderView({ columns: cols });
    }
    function play(how) { Roon.playFolder(how); }
    // Screenshot hooks (Main: "folder@openSubfolder@<n>"): the n-th subfolder.
    function openTracksFolder() {
        for (let i = 0; i < items.count; i++)
            if (items.get(i).kind === "folder") {
                const p = Router.window.openFolder(items.get(i).location, items.get(i).path);
                if (p) p.scheduleSubfolder(0);
                return;
            }
    }
    function scheduleChooser() { chooserTimer.restart(); }
    Timer { id: chooserTimer; interval: 3500; onTriggered: page.openChooser() }
    property bool pendingTracks: false
    function scheduleTracks() { pendingTracks = true; runTracks(); }
    function runTracks() {
        if (!pendingTracks || items.count === 0 || !items.get(0).kind)
            return;
        pendingTracks = false;
        openTracksFolder();
    }
    Connections { target: page.items; function onCountChanged() { page.runTracks(); } function onDataChanged() { page.runTracks(); } }
    // LB-117: a track row's artist, composer and album as links (track_browser_track_artists, the composers, the album).
    // Parts: [{ key, name, kind }]; empty when the row has none (the plain text shows then).
    function columnLinks(r, c) {
        if (!r || r.kind !== "track")
            return [];
        if (c.linksRole)
            return (r[c.linksRole] || []).map(p => ({ key: String(p.key || ""), name: p.name || "", kind: "artist" }));
        if (c.linkKey && r[c.linkKey] && r[c.role])
            return [{ key: String(r[c.linkKey]), name: r[c.role], kind: "album" }];
        return [];
    }
    // The phone line: artists, then the album.
    function trackLineLinks(r) {
        const out = [];
        const artists = r.artists || [];
        artists.forEach((p, i) => {
            if (i > 0) out.push({ name: " / " });
            out.push({ key: String(p.key || ""), name: p.name || "", kind: "artist" });
        });
        if (artists.length === 0 && (r.artist || r.albumArtist))
            out.push({ name: r.artist || r.albumArtist });
        if (r.album) {
            if (out.length > 0) out.push({ name: " · " });
            out.push(r.albumKey ? { key: String(r.albumKey), name: r.album, kind: "album" } : { name: r.album });
        }
        return out;
    }

    // Screenshot hook: open the subfolders at these indices, one after the other ("folders@openPlaying" = 429 > its album).
    property var pendingChain: []
    function runChain() {
        if (pendingChain.length === 0 || items.count === 0 || !items.get(0).kind)
            return;
        const n = pendingChain[0], rest = pendingChain.slice(1);
        pendingChain = [];
        let seen = 0;
        for (let i = 0; i < items.count; i++) {
            const r = items.get(i);
            if (r.kind === "folder" && seen++ === n) {
                const p = Router.window.openFolder(r.location, r.path);
                if (p) p.pendingChain = rest;
                return;
            }
        }
    }
    Connections { target: page.items; function onCountChanged() { page.runChain(); } function onDataChanged() { page.runChain(); } }
    property int pendingSub: -1
    function scheduleSubfolder(n) { pendingSub = n; runSub(); }
    function runSub() {
        if (pendingSub < 0 || items.count === 0 || !items.get(0).kind)
            return;
        const n = pendingSub;
        pendingSub = -1;
        openSubfolder(n);
    }
    Connections { target: page.items; function onCountChanged() { page.runSub(); } function onDataChanged() { page.runSub(); } }
    function openSubfolder(n) {
        let seen = 0;
        for (let i = 0; i < items.count; i++) {
            const r = items.get(i);
            if (r.kind === "folder" && seen++ === Number(n || 0)) {
                Router.window.openFolder(r.location, r.path);
                return;
            }
        }
    }
    function openChooser() { if (list.headerItem) list.headerItem.openChooser(); }
    // Page keys (Main.qml): "/" opens the filter, Ctrl+A / Ctrl+D tick every folder and track or none (LB-120). loomd has no
    // selection bar for a folder's rows, so the page keeps the ticks itself.
    property var picked: ({})
    readonly property int pickedCount: Object.keys(picked).length
    function activateFilter() { if (list.headerItem) list.headerItem.focusFilter(); }
    function selectAll() {
        const p = {};
        for (let i = 0; i < items.count; i++) {
            const k = items.get(i).kind;
            if (k === "folder" || k === "track")
                p[i] = true;
        }
        picked = p;
    }
    function selectNone() { picked = ({}); }
    function toggleRow(i) {
        const p = Object.assign({}, picked);
        if (p[i]) delete p[i]; else p[i] = true;
        picked = p;
    }
    // "Open file" and the image viewer (LB-119): documents go to the system, images to the viewer with the folder's other images.
    function auxUrl(r) { return Roon.artBase + "/auxfile/" + r.auxFileId; }
    function openAux(i) {
        const r = items.get(i);
        if (r.auxType === "image") {
            const urls = [];
            let at = 0;
            for (let n = 0; n < items.count; n++) {
                const q = items.get(n);
                if (q.kind === "file" && q.auxType === "image") {
                    if (n === i) at = urls.length;
                    urls.push(auxUrl(q));
                }
            }
            viewer.show(urls, at);
        } else {
            Ui.openDocument(auxUrl(r), r.oid);
        }
    }
    // Screenshot hook: the events of a double click on the first track row (click, double click, click); a synthetic tap has no double click.
    function shotDouble() { dblTimer.start(); }
    Timer {
        id: dblTimer
        interval: 800
        onTriggered: {
            for (let i = 0; i < items.count; i++) {
                const it = items.get(i).kind === "track" ? list.itemAtIndex(i) : null;
                if (it) { it.clicked(); it.doubleClicked(); it.clicked(); return; }
            }
        }
    }
    function shotViewer() { for (let i = 0; i < items.count; i++) if (items.get(i).kind === "file" && items.get(i).auxType === "image") { openAux(i); return; } viewer.show([""], 0); }
    ImageViewerDialog { id: viewer }
    Keys.onEscapePressed: ev => { if (pickedCount > 0) { selectNone(); ev.accepted = true; } else ev.accepted = false; }
    function openSortMenu() { if (list.headerItem) list.headerItem.openSort(); }

    onNavArgsChanged: {
        if (navArgs && navArgs.location) {
            const changed = navArgs.location !== location || (navArgs.path || "") !== folderPath;
            location = navArgs.location;
            folderPath = navArgs.path || "";
            if (changed)
                open();
        }
    }
    Component.onCompleted: { opened = true; open(); }
    property bool opened: false   // `link` also changes while the page is created: that is no second look-up
    // Opened before the Core's session was up, or the session came back: look the folder up again.
    readonly property string link: Roon.internalLink
    onLinkChanged: if (opened && link === "connected") open()

    // A row's leading picture: the folder's cover (Settings > folder art) or a file-type icon; bars
    // replace it on the playing track.
    component FolderLead: Item {
        property var rowItem
        property bool showArt: false
        Layout.preferredWidth: Kirigami.Units.iconSizes.large
        Layout.preferredHeight: Kirigami.Units.iconSizes.large
        Layout.alignment: Qt.AlignVCenter
        CoverImage {
            anchors.fill: parent
            visible: !rowItem.nowPlaying
            imageKey: rowItem.isFolder && showArt ? rowItem.model.image || "" : ""
            requestSize: 120
            fallbackIcon: rowItem.isFolder ? "folder" : rowItem.isTrack ? "audio-x-generic" : rowItem.kind === "skipped" ? "dialog-cancel" : "text-x-generic"
        }
        NowPlayingBars { anchors.centerIn: parent; visible: rowItem.nowPlaying; color: Kirigami.Theme.highlightedTextColor }
    }

    // A row's own padding, so the header lines up with the rows.
    Controls.ItemDelegate { id: probe; visible: false }

    ListView {
        id: list
        currentIndex: -1   // touch first: no row is "current" until the keyboard moves there
        HeaderFocus { view: list }
        // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
        // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
        onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        // The header grows while the cover and the folder's details arrive; unless the user has
        // scrolled, keep the view at the top instead of letting the content slide under the toolbar.
        property bool pinTop: true
        onMovementStarted: pinTop = false
        onAtYBeginningChanged: if (atYBeginning) pinTop = true
        model: page.showRows ? page.items : null

        header: ColumnLayout {
            id: head
            width: list.width
            spacing: Kirigami.Units.largeSpacing
            onHeightChanged: Qt.callLater(() => { if (list && list.pinTop) list.positionViewAtBeginning(); })   // Back may have restored a place meanwhile
            function openChooser() { chooser.open(); }
            function focusFilter() { filterField.forceActiveFocus(); }
            function openSort() { sortMenu.popup(sortButton, sortButton.width - sortMenu.width, sortButton.height); }

            // All folders › <storage> › ... › <this folder>.
            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.topMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing
                LinkText {
                    text: "All folders"
                    href: Router.href("page", "folders")
                    baseColor: Kirigami.Theme.disabledTextColor
                }
                Repeater {
                    model: page.info.crumbs || []
                    delegate: Row {
                        id: crumb
                        required property var modelData
                        required property int index
                        readonly property bool current: index === (page.info.crumbs || []).length - 1
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            width: Kirigami.Units.iconSizes.small
                            height: width
                            source: "go-next"
                            isMask: true
                            color: Kirigami.Theme.disabledTextColor
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        LinkText {
                            text: crumb.modelData.name
                            // A crumb's path is where it opens; the page's own crumb is just a label.
                            href: crumb.current ? "" : "x"
                            routed: false
                            baseColor: crumb.current ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                            onActivated: Router.window.openFolder(page.info.location || page.location, crumb.modelData.path)
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing * 1.5
                CoverImage {
                    visible: page.showArt && !!page.info.image
                    Layout.preferredWidth: Kirigami.Units.gridUnit * (page.compact ? 6 : 9)
                    Layout.preferredHeight: Layout.preferredWidth
                    Layout.alignment: Qt.AlignTop
                    imageKey: page.showArt ? page.info.image || "" : ""
                    requestSize: 320
                    radius: Kirigami.Units.cornerRadius * 2
                    fallbackIcon: "folder"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignVCenter
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        visible: text !== ""   // no empty line between the crumbs and the count while the title is unknown
                        level: 1
                        text: page.info.title || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: page.info.error ? page.info.error : page.info.loading ? "Loading…" : page.pickedCount > 0 ? page.pickedCount + " selected" : page.info.countText || page.info.subtitle || ""
                        color: page.info.error ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                        wrapMode: Text.Wrap
                    }
                    RowLayout {
                        visible: !page.info.error && !page.info.loading
                        spacing: Kirigami.Units.smallSpacing
                        PlaySplitButton {
                            kind: "folder"
                            onPlay: how => page.play(how)
                        }
                        // Bound to the folder's IsFavorite as the Core reports it: never a local toggle.
                        Controls.ToolButton {
                            readonly property bool fav: page.info.favorite === true
                            icon.name: fav ? "emblem-favorite" : "emblem-favorite-symbolic"
                            icon.color: fav ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                            text: fav ? "Remove from favorite folders" : "Add to favorite folders"
                            display: Controls.AbstractButton.IconOnly
                            checked: fav
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: Roon.favoriteFolder(!fav)
                        }
                    }
                }
            }

            // Roon's selection bar for the folder browser ("N tracks selected", Play, ⋯, ✕): the ticked track rows.
            SelectionBar {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: selState.active
                sel: selState
                surface: "folder"
                kind: "track"
                menuContext: "folder"
            }
            // What the folder holds, Filter (Roon's text filter, also what Play now plays), and the
            // gear (which columns the table shows) / Sort (phone).
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                visible: !page.info.error && !selState.active
                Controls.ToolButton {
                    icon.name: "edit-select-all"
                    text: "Select"
                    display: page.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                    enabled: page.items.count > 0
                    onClicked: selState.active = true
                    Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && page.compact)
                    Controls.ToolTip.text: text
                }
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    visible: !page.compact
                    color: Kirigami.Theme.disabledTextColor
                    text: page.items.loading && page.items.count === 0 ? "Loading…" : Ui.plural(page.items.count, "item")
                }
                Kirigami.SearchField {
                    id: filterField
                    Layout.fillWidth: page.compact
                    Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 14
                    placeholderText: "Filter"
                    text: page.filterText
                    onTextChanged: if (text !== page.filterText) filterTimer.restart()
                    Keys.onEscapePressed: text = ""
                    Timer {
                        id: filterTimer
                        interval: 300
                        onTriggered: if (filterField.text !== page.filterText) page.applyFilter(filterField.text)
                    }
                }
                Controls.ToolButton {
                    id: sortButton
                    visible: page.compact
                    icon.name: page.ascending ? "view-sort-ascending" : "view-sort-descending"
                    text: "Sort"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: sortMenu.popup(sortButton, sortButton.width - sortMenu.width, sortButton.height)
                    SheetMenu {
                        id: sortMenu
                        Controls.MenuItem { text: "Sort by"; enabled: false }
                        Controls.MenuSeparator {}
                        Repeater {
                            model: page.allColumns.filter(c => c.id !== "TrackNumber")
                            delegate: Controls.MenuItem {
                                required property var modelData
                                readonly property bool current: page.view.sort === modelData.ord
                                text: modelData.menu
                                checkable: true
                                checked: current
                                icon.name: current ? (page.ascending ? "view-sort-ascending" : "view-sort-descending") : ""
                                onTriggered: page.sortBy(modelData.ord)
                            }
                        }
                    }
                }
                Controls.ToolButton {
                    id: gearButton
                    visible: !page.compact
                    icon.name: "configure"
                    text: "Columns"
                    display: Controls.AbstractButton.IconOnly
                    checked: chooser.visible
                    Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && !chooser.visible)
                    Controls.ToolTip.text: "Choose columns"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: chooser.visible ? chooser.close() : chooser.open()
                    // Roon's folderbrowser_spreadsheet_menu: one toggle per column + Restore defaults.
                    // A popup, not a menu: it stays open while columns are toggled.
                    SheetPopup {
                        id: chooser
                        y: gearButton.height
                        x: gearButton.width - width
                        padding: Kirigami.Units.smallSpacing
                        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
                        contentItem: ColumnLayout {
                            spacing: 0
                            GridLayout {
                                columns: 2
                                columnSpacing: 0
                                rowSpacing: 0
                                Repeater {
                                    model: page.allColumns
                                    delegate: Controls.CheckDelegate {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: Kirigami.Units.gridUnit * 9
                                        text: modelData.menu
                                        checked: (page.view.columns || []).indexOf(modelData.id) >= 0
                                        enabled: page.view.sort !== modelData.ord
                                        onClicked: page.toggleColumn(modelData.id)
                                    }
                                }
                            }
                            Kirigami.Separator { Layout.fillWidth: true }
                            Controls.ItemDelegate {
                                Layout.fillWidth: true
                                icon.name: "edit-undo"
                                text: "Restore defaults"
                                onClicked: Roon.setFolderView({ columns: page.view.defaultColumns })
                            }
                        }
                    }
                }
            }

            // Column headers: a click sorts by that column (again: the other way).
            Controls.ItemDelegate {
                visible: !page.compact && !page.info.error
                Layout.fillWidth: true
                hoverEnabled: false
                focusPolicy: Qt.NoFocus
                background: null
                contentItem: RowLayout {
                spacing: page.cellSpacing
                Repeater {
                    model: page.shownColumns
                    delegate: Controls.AbstractButton {
                        id: hcell
                        required property var modelData
                        readonly property bool sorted: page.view.sort === modelData.ord
                        Layout.preferredWidth: page.widths[modelData.id] || 0
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 1.8
                        text: modelData.label
                        hoverEnabled: true
                        contentItem: RowLayout {
                            layoutDirection: hcell.modelData.right ? Qt.RightToLeft : Qt.LeftToRight
                            spacing: Ui.textGap
                            Item { visible: hcell.modelData.id === "Name"; Layout.preferredWidth: Kirigami.Units.iconSizes.large + Kirigami.Units.largeSpacing - hcell.leftPadding }
                            Controls.Label {
                                Layout.fillWidth: !!hcell.modelData.right
                                Layout.maximumWidth: hcell.width - (hcell.sorted ? Kirigami.Units.iconSizes.small + 2 : 0)
                                horizontalAlignment: hcell.modelData.right ? Text.AlignRight : Text.AlignLeft
                                text: hcell.text
                                elide: Text.ElideRight
                                font.pointSize: Ui.smallFont.pointSize
                                font.bold: hcell.sorted
                                color: hcell.sorted || hcell.hovered ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                            }
                            Kirigami.Icon {
                                visible: hcell.sorted
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                                source: page.ascending ? "arrow-up" : "arrow-down"
                                isMask: true
                                color: Kirigami.Theme.textColor
                            }
                            Item { Layout.fillWidth: !hcell.modelData.right }
                        }
                        background: null
                        Accessible.role: Accessible.Button
                        onClicked: page.sortBy(modelData.ord)
                    }
                }
                Item { Layout.preferredWidth: page.moreWidth }
                }
            }
            Kirigami.Separator { visible: !page.compact && !page.info.error; Layout.fillWidth: true }

            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: !page.info.error && !page.info.loading && !page.items.loading && page.items.count === 0
                iconName: "folder"
                text: page.filterText !== "" ? "No items match \"" + page.filterText + "\"." : "This folder is empty."
            }
        }

        delegate: Controls.ItemDelegate {
            id: row
            required property int index
            required property var model
            readonly property string kind: row.model.kind || ""
            readonly property bool isFolder: kind === "folder"
            readonly property bool isTrack: kind === "track"
            readonly property bool nowPlaying: isTrack && !!row.model.trackKey && row.model.trackKey === Roon.nowPlayingInfo.trackKey
            width: list.width
            hoverEnabled: true
            // Booklets, scans and skipped files: listed like Roon does, nothing to open or play.
            readonly property bool isAux: kind === "file"
            readonly property var rd: { void row.model.name; void row.model.kind; return page.items.get(row.index) || ({}); }
            readonly property bool openable: isAux && !!rd.auxFileId
            // loomd's folder track rows carry `service` and `listenLater`; the source icon says Local while `service` is empty.
            readonly property var markData: Object.assign({ service: "" }, rd)
            enabled: isFolder || isTrack || openable
            highlighted: nowPlaying || !!page.picked[index]
            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; if (row.isFolder || row.isTrack) page.toggleRow(row.index); }
            }
            onPressed: hold.consumed = false
            ContextTrigger {
                id: hold
                menuKind: row.isTrack ? "track" : ""
                menuOid: row.model.oid || ""
                menuHint: ({ context: "folder", title: row.model.name || "", subtitle: row.model.artist || "" })
            }
            // Roon's track rows: a click selects (browser.select_toggle), a double click plays; a folder opens on a click.
            property bool dbl: false
            onClicked: {
                if (hold.consumed)
                    return;
                if (dbl) {
                    dbl = false;
                    return;
                }
                const r = page.items.get(index);
                if (selState.active) {
                    if ((isTrack || isFolder) && r.oid) selState.toggle(String(r.oid), index);
                    return;
                }
                if (page.pickedCount > 0 && isFolder)
                    page.toggleRow(index);
                else if (isTrack)
                    page.toggleRow(index);
                else if (openable)
                    page.openAux(index);
                else if (isFolder)
                    Router.window.openFolder(r.location, r.path);
            }
            onDoubleClicked: {
                if (hold.consumed || !isTrack)
                    return;
                // The first click ticked the row: take the tick back, then play.
                dbl = true;
                page.toggleRow(index);
                Roon.trackAction(page.items.get(index).oid, "now");
            }
            contentItem: RowLayout {
                spacing: page.compact ? Kirigami.Units.largeSpacing : page.cellSpacing
                Controls.CheckBox {
                    visible: selState.active
                    enabled: (row.isTrack || row.isFolder) && !!row.model.oid
                    opacity: (row.isTrack || row.isFolder) && !!row.model.oid ? 1 : 0
                    checked: (row.isTrack || row.isFolder) && selState.isPicked(row.model.oid || "")
                    onToggled: selState.toggle(String(row.model.oid || ""), row.index)
                }
                // Phone: lead, two lines, length. Desktop: the chosen columns.
                RowLayout {
                    visible: page.compact
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    FolderLead { rowItem: row; showArt: page.showArt }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        TrackMarks {
                            Layout.fillWidth: true
                            visible: row.isTrack
                            title: row.model.name || ""
                            rowData: row.markData
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !row.isTrack
                            text: row.model.name || ""
                            elide: Text.ElideRight
                        }
                        LinkLine {
                            Layout.fillWidth: true
                            visible: row.isTrack && links.length > 0
                            links: row.isTrack ? page.trackLineLinks(row.rd) : []
                            secondary: true
                            font: Ui.smallFont
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !row.isTrack && text !== ""
                            text: row.model.subtitle || ""
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                        }
                    }
                    Controls.Label {
                        text: [row.model.length || "", row.model.size || ""].filter(s => s !== "").join(" · ")
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Repeater {
                    model: page.compact ? [] : page.shownColumns
                    delegate: Item {
                        id: cell
                        required property var modelData
                        Layout.preferredWidth: page.widths[modelData.id] || 0
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2.6
                        // Name: the folder's cover / file icon, the name, and what it holds.
                        RowLayout {
                            visible: cell.modelData.id === "Name"
                            anchors.fill: parent
                            spacing: Kirigami.Units.largeSpacing
                            FolderLead { rowItem: row; showArt: page.showArt }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                // A track: Roon's red tags and the lyrics, source and heart icons (LB-117).
                                TrackMarks {
                                    Layout.fillWidth: true
                                    visible: row.isTrack
                                    title: row.model.name || ""
                                    titleColor: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                    rowData: row.markData
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: !row.isTrack
                                    text: row.model.name || ""
                                    elide: Text.ElideRight
                                    color: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    text: row.isTrack ? "" : row.kind === "skipped" ? (row.rd.reasonText || row.model.subtitle || "") : row.model.subtitle || ""
                                    elide: Text.ElideRight
                                    color: row.kind === "skipped" ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                        }
                        readonly property var linkParts: page.columnLinks(row.rd, cell.modelData)
                        LinkLine {
                            visible: cell.linkParts.length > 0
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            links: cell.linkParts
                            separator: " / "
                            secondary: true
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            visible: cell.modelData.id !== "Name" && cell.linkParts.length === 0
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            horizontalAlignment: cell.modelData.right ? Text.AlignRight : Text.AlignLeft
                            text: cell.modelData.id === "Name" ? "" : row.model[cell.modelData.role] || ""
                            elide: Text.ElideRight
                            color: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                            font.features: { "tnum": 1 }
                        }
                    }
                }
                Controls.ToolButton {
                    visible: row.isTrack
                    Layout.preferredWidth: page.compact ? implicitWidth : page.moreWidth
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: {
                        const r = page.items.get(row.index);
                        Router.window.openContextMenu("track", r.oid, { context: "folder", title: r.name || "", subtitle: r.artist || "" });
                    }
                }
                // "Open file" on a document (folder_browser_open_file), the image viewer on a picture.
                // The table has room for an icon there, like the tracks' ⋮.
                Controls.Button {
                    visible: row.openable
                    Layout.preferredWidth: page.compact ? implicitWidth : page.moreWidth
                    flat: !page.compact
                    icon.name: page.compact ? "" : row.rd.auxType === "image" ? "view-preview" : "document-open"
                    display: page.compact ? Controls.AbstractButton.TextOnly : Controls.AbstractButton.IconOnly
                    text: row.rd.auxType === "image" ? "View" : "Open file"
                    Controls.ToolTip.visible: !page.compact && ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: page.openAux(row.index)
                }
                Item { visible: !row.isTrack && !row.openable; Layout.preferredWidth: page.compact ? 0 : page.moreWidth }
            }
        }
    }
}
