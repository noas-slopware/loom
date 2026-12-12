import QtQuick
import QtQuick.Controls.Basic
import Loom

// One folder, like Roon's folder page: breadcrumbs (All folders › Music › ...), title,
// counts, Play now (everything under it, subfolders too) + heart, then Roon's folder table:
// Filter, a gear to pick columns, headers that sort (the Core sorts: the list is paged),
// and the folder's subfolders, tracks and other files. Subfolders open, tracks play.
// The folder comes from the page's args {location, path}: back/forward reuse this page
// with new args, and each change asks the Core for that folder again.
Item {
    id: root
    SelectionState { id: folderSel; surface: "folder"; kind: "track"; context: "list" }
    property var args: ({})
    signal openFolder(string location, string path)
    signal openFolders
    signal trackMenu(string oid, var anchorItem)
    readonly property var info: Roon.folderInfo
    readonly property var items: Roon.library("folderItems")
    readonly property real margin: Ui.spacingXL
    readonly property bool showArt: Roon.prefs.folderArt === true
    property bool filtering: false
    // The shell's "/" shortcut: show the Filter field (it takes the focus when it appears).
    function focusFilter() { filtering = true; }
    // Type to jump (shell/ShellA.qml): the row loomd's browserJump found.
    function jumpToIndex(i) { list.positionViewAtIndex(i, ListView.Beginning); }

    property string filterText: ""
    property string opened: ""

    // Roon's folder table columns (folderbrowser.broo), by FolderItemOrdering: ord is what a
    // header click sorts by, role the row field it shows. flex columns share what is left.
    readonly property var allColumns: [
        { id: "TrackNumber", ord: 0, label: "#", menu: "Track number", role: "number", width: 36, right: true },
        { id: "Name", ord: 1, label: "Name", menu: "Name", role: "name", flex: 4, min: 200 },
        { id: "TrackLength", ord: 2, label: "Length", menu: "Length", role: "length", width: 64, right: true },
        { id: "AlbumPerformedBy", ord: 3, label: "Album Artist", menu: "Album artist", role: "albumArtist", flex: 2, min: 80 },
        { id: "TrackMainPerformer", ord: 4, label: "Artist", menu: "Artist", role: "artist", flex: 2, min: 80, linksRole: "artists" },
        { id: "TrackComposer", ord: 5, label: "Composer", menu: "Composer", role: "composer", flex: 2, min: 80, linksRole: "composers" },
        { id: "AlbumTitle", ord: 6, label: "Album", menu: "Album", role: "album", flex: 2, min: 80, linkKey: "albumKey" },
        { id: "Format", ord: 7, label: "Format", menu: "Format", role: "format", width: 150 },
        { id: "Date", ord: 8, label: "Release Date", menu: "Release date", role: "date", width: 116 },
        { id: "DateAdded", ord: 9, label: "Date Added", menu: "Date added", role: "added", width: 104 },
        { id: "DateModified", ord: 10, label: "Date Modified", menu: "Date modified", role: "modified", width: 116 },
        { id: "Size", ord: 11, label: "Size", menu: "Size", role: "size", width: 84, right: true },
        { id: "PlayCount", ord: 12, label: "Plays", menu: "Plays", role: "plays", width: 56, right: true },
        { id: "LastPlayed", ord: 13, label: "Last Played", menu: "Last played", role: "lastPlayed", width: 104 }
    ]
    readonly property var view: Roon.folderView
    readonly property var chosenColumns: allColumns.filter(c => (view.columns || []).indexOf(c.id) >= 0)
    // Compact windows keep Name (at least its minimum) and as many of the other chosen columns as then fit;
    // the gear menu still lists all of them.
    readonly property var shownColumns: {
        if (!Ui.compact) return chosenColumns;
        let room = list.width - Ui.spacingL * 2 - 40 - cellSpacing * 2 - 160;
        return chosenColumns.filter(c => {
            if (c.id === "Name") return true;
            const w = c.flex ? c.min : c.width;
            if (room - w - cellSpacing < 0) return false;
            room -= w + cellSpacing;
            return true;
        });
    }
    // ComparerFactory.GetFolderItemComparerIsAscending: with no direction set, dates and plays
    // run newest/most first, the rest A-Z.
    readonly property bool ascending: view.direction === 1
                                      || (view.direction === 0 && [9, 10, 12, 13].indexOf(view.sort) < 0)
    readonly property real cellSpacing: Ui.spacingM
    readonly property real moreWidth: 40
    // ListRow keeps spacingL inside on both sides; header cells line up with the rows'.
    readonly property real tableWidth: list.width - Ui.spacingL * 2
    readonly property var widths: {
        const avail = tableWidth - moreWidth - cellSpacing * shownColumns.length;
        let fixed = 0, weights = 0;
        for (const c of shownColumns) {
            if (c.flex) weights += c.flex;
            else fixed += c.width;
        }
        // Flexible columns get their share, at least their minimum; if the minimums don't fit,
        // they all shrink together (text elides) so the row never runs past the ⋯ button.
        const space = Math.max(0, avail - fixed);
        const out = {};
        let total = 0;
        for (const c of shownColumns)
            if (c.flex) {
                out[c.id] = Math.max(c.min, space * c.flex / weights);
                total += out[c.id];
            } else {
                out[c.id] = c.width;
            }
        const scale = total > space && total > 0 ? space / total : 1;
        for (const c of shownColumns)
            if (c.flex)
                out[c.id] = Math.floor(out[c.id] * scale);
        return out;
    }

    function open() {
        const key = (args.location || "") + "/" + (args.path || "");
        if (!args.location || key === opened)
            return;
        opened = key;
        filtering = false;
        filterText = "";
        Roon.openFolder(args.location, args.path || "");
    }
    // Roon's Filter: the folder's rows (and what Play now plays) narrowed to matching names.
    function applyFilter(text) {
        filtering = text !== "" || filtering;
        filterText = text;
        Roon.openFolder(info.location, info.path, text);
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
    function openColumnsMenu() {
        const b = list.headerItem ? list.headerItem.gear : null;
        if (!b)
            return;
        const p = b.mapToItem(root, b.width - columnsMenu.width, b.height + Ui.spacingXS);
        columnsMenu.x = p.x;
        columnsMenu.y = p.y;
        columnsMenu.open();
    }
    onArgsChanged: open()
    Component.onCompleted: open()
    // Opened before the Core's session was up, or the session came back: look the folder up again.
    readonly property string link: Roon.internalLink
    onLinkChanged: {
        if (link === "connected") {
            opened = "";
            open();
        }
    }

    ListView {
        id: list
        currentIndex: -1   // no current row: new rows would take the focus from the header's search field (see TablePage)
        HeaderFocus { view: list }
        anchors.fill: parent
        anchors.leftMargin: root.margin
        anchors.rightMargin: root.margin
        clip: true
        spacing: 2
        model: root.items
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}

        header: Column {
            id: head
            property alias gear: gearButton
            width: list.width
            spacing: Ui.spacingL
            bottomPadding: Ui.spacingS

            // All folders › <storage> › ... › <this folder>. Every crumb is one height and
            // centred, so a CJK name (sans fallback, taller line) sits on the Latin crumbs' line.
            Flow {
                id: crumbs
                readonly property real crumbHeight: 24
                width: parent.width
                spacing: Ui.spacingXS
                LinkText {
                    height: crumbs.crumbHeight
                    text: "All folders"
                    color: Theme.onSurfaceVariant
                    onActivated: root.openFolders()
                }
                Repeater {
                    model: root.info.crumbs || []
                    delegate: Row {
                        id: crumb
                        required property var modelData
                        required property int index
                        readonly property bool current: index === (root.info.crumbs || []).length - 1
                        height: crumbs.crumbHeight
                        spacing: Ui.spacingXS
                        DIcon { name: "chevron_right"; size: 18; anchors.verticalCenter: parent.verticalCenter }
                        LinkText {
                            height: crumbs.crumbHeight
                            text: crumb.modelData.name
                            linkEnabled: !crumb.current
                            color: crumb.current ? Theme.onSurface : Theme.onSurfaceVariant
                            onActivated: root.openFolder(root.info.location, crumb.modelData.path)
                        }
                    }
                }
            }

            Row {
                width: parent.width
                spacing: Ui.spacingXL
                CoverArt {
                    id: headerArt
                    width: 160; height: 160
                    radius: Theme.radius("l")
                    requestSize: 320
                    imageKey: root.showArt ? root.info.image || "" : ""
                    placeholderIcon: "folder"
                }
                Column {
                    width: parent.width - headerArt.width - parent.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingL
                    // Title line probes, never shown: the serif (Latin) and sans (CJK, with its
                    // fallback font) faces at the title size; the header keeps the taller line.
                    StyledText {
                        id: latinTitleProbe
                        visible: false
                        text: "Ag"
                        font.family: Ui.displayFamily(text)
                        font.weight: Ui.displayWeight(text)
                        font.pixelSize: Ui.fontSizeDisplayLarge
                        renderType: Text.QtRendering
                    }
                    StyledText {
                        id: cjkTitleProbe
                        visible: false
                        text: "あ漢한"
                        font.family: Ui.displayFamily(text)
                        font.weight: Ui.displayWeight(text)
                        font.pixelSize: Ui.fontSizeDisplayLarge
                        renderType: Text.QtRendering
                    }
                    PageHeader {
                        width: parent.width
                        titleHeight: Math.ceil(Math.max(latinTitleProbe.implicitHeight, cjkTitleProbe.implicitHeight))
                        title: root.info.title || ""
                        subtitle: root.info.error ? root.info.error
                                : root.info.loading ? ""
                                : [root.info.countText || "", root.info.subtitle || ""].filter(x => x).join("   ")
                    }
                    Row {
                        visible: !root.info.error && !root.info.loading
                        spacing: Ui.spacingS
                        DSplitButton {
                            text: "Play now"
                            iconName: "play_arrow"
                            menuItems: [
                                { text: "Shuffle", icon: "shuffle", action: "shuffle" },
                                { text: "Add next", icon: "playlist_play", action: "next" },
                                { text: "Queue", icon: "queue_music", action: "queue" }
                            ]
                            onClicked: Roon.playFolder("now")
                            onMenuTriggered: a => Roon.playFolder(a)
                        }
                        // Bound to the folder's IsFavorite as the Core reports it: never a local toggle.
                        DIconButton {
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "favorite"
                            variant: root.info.favorite === true ? "filled" : "tonal"
                            tooltip: root.info.favorite === true ? "Remove from favorite folders" : "Add to favorite folders"
                            onClicked: Roon.favoriteFolder(root.info.favorite !== true)
                        }
                    }
                }
            }

            LoadingState { visible: !!root.items && !!root.items.loading && root.items.count === 0; width: parent.width }

            // Focus row: what the folder holds, Filter (Roon's text filter, also what Play now
            // plays) and the gear (which columns the table shows).
            Item {
                width: parent.width
                height: Ui.buttonHeightXS
                visible: !root.info.error
                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.onSurfaceVariant
                    text: root.items.loading && root.items.count === 0 ? ""
                        : root.items.count === 1 ? "1 item" : root.items.count + " items"
                }
                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingXS
                    Rectangle {
                        visible: root.filtering
                        onVisibleChanged: if (visible) filterInput.forceActiveFocus()
                        width: 220
                        height: Ui.buttonHeightXS
                        radius: height / 2
                        color: Theme.surfaceContainerHighest
                        anchors.verticalCenter: parent.verticalCenter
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
                            text: root.filterText
                            onTextEdited: filterDelay.restart()
                            Keys.onEscapePressed: { root.filtering = false; root.applyFilter(""); }
                        }
                        Timer { id: filterDelay; interval: 300; onTriggered: root.applyFilter(filterInput.text) }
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
                            else
                                root.applyFilter("");
                        }
                    }
                    DIconButton {
                        id: gearButton
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "settings"
                        variant: "tonal"
                        buttonSize: Ui.buttonHeightXS
                        iconSize: Ui.iconSizeSmall + 2
                        tooltip: "Columns"
                        onClicked: root.openColumnsMenu()
                    }
                }
            }

            // Column headers: a click sorts by that column (again: the other way).
            Item {
                width: parent.width
                height: 32
                visible: !root.info.error
                Row {
                    x: Ui.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: root.cellSpacing
                    Repeater {
                        model: root.shownColumns
                        delegate: Item {
                            id: hcell
                            required property var modelData
                            readonly property bool sorted: root.view.sort === modelData.ord
                            width: root.widths[modelData.id] || 0
                            height: 32
                            Row {
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.right: hcell.modelData.right ? parent.right : undefined
                                spacing: 2
                                layoutDirection: hcell.modelData.right ? Qt.RightToLeft : Qt.LeftToRight
                                StyledText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.min(implicitWidth, hcell.width - (hcell.sorted ? 18 : 0))
                                    text: hcell.modelData.label
                                    font.pixelSize: Ui.fontSizeSmall
                                    font.weight: Ui.fontWeightMedium
                                    color: hcell.sorted ? Theme.primary : headMouse.containsMouse ? Theme.onSurface : Theme.onSurfaceVariant
                                }
                                DIcon {
                                    visible: hcell.sorted
                                    anchors.verticalCenter: parent.verticalCenter
                                    name: root.ascending ? "arrow_upward" : "arrow_downward"
                                    size: 16
                                    color: Theme.primary
                                }
                            }
                            MouseArea {
                                id: headMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.sortBy(hcell.modelData.ord)
                            }
                        }
                    }
                }
            }
        }

        delegate: ListRow {
            id: row
            required property int index
            required property var model
            readonly property string kind: row.model.kind || ""
            readonly property bool isFolder: kind === "folder"
            readonly property bool isTrack: kind === "track"
            readonly property bool nowPlaying: isTrack && !!row.model.trackKey && row.model.trackKey === Roon.nowPlayingInfo.trackKey
            width: list.width
            height: 64
            first: index === 0
            last: index === list.count - 1
            selected: nowPlaying || (folderSel.active && folderSel.ticked(String(row.model.oid || "")))
            // Roon's folder browser selection (surface folder: "N tracks selected"): Ctrl+click starts it, a click then picks.
            selectable: isFolder || isTrack
            onSelectRequested: { if (!folderSel.active) folderSel.begin(); folderSel.toggle(String(row.model.oid || ""), { oid: String(row.model.oid || "") }); }
            // Booklets, scans and skipped files: listed like Roon does, nothing to open or play.
            readonly property var full: root.items.get(index) || ({})
            readonly property bool isAux: !!full.auxFileId
            enabled: isFolder || isTrack || isAux
            onContextRequested: (x, y) => { if (isTrack) root.trackMenu(root.items.get(index).oid, row.pointerAt(x, y)); }
            onClicked: {
                if (folderSel.active) { folderSel.toggle(String(row.model.oid || ""), { oid: String(row.model.oid || "") }); return; }
                const r = root.items.get(index);
                if (isFolder)
                    root.openFolder(r.location, r.path);
                else if (isTrack)
                    Roon.trackAction(r.oid, "now");
                else if (row.isAux && r.auxType === "image")
                    imageViewer.openAt(r.auxFileId);
            }
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: root.cellSpacing
                Repeater {
                    model: root.shownColumns
                    delegate: Item {
                        id: cell
                        required property var modelData
                        width: root.widths[modelData.id] || 0
                        height: 48
                        // Name: the folder's cover / file icon, the name, and what it holds.
                        Item {
                            visible: cell.modelData.id === "Name"
                            anchors.fill: parent
                            Item {
                                id: lead
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                width: 44; height: 44
                                CoverArt {
                                    anchors.fill: parent
                                    visible: !row.nowPlaying
                                    radius: Theme.radius("s")
                                    requestSize: 88
                                    imageKey: row.isFolder && root.showArt ? row.model.image || "" : ""
                                    placeholderIcon: row.isFolder ? "folder" : row.isTrack ? "music_note" : row.kind === "skipped" ? "block" : "draft"
                                }
                                Rectangle { anchors.fill: parent; visible: row.nowPlaying; radius: Theme.radius("s"); color: Theme.withAlpha(Theme.secondaryContainer, 0.85) }
                                NowPlayingBars { anchors.centerIn: parent; visible: row.nowPlaying; color: Theme.onSecondaryContainer }
                            }
                            // Roon's favorite / ban heart on a track row (set_favorite:common-track-browser).
                            DIconButton {
                                id: rowHeart
                                visible: row.isTrack && (row.full.favorite !== undefined || row.full.banned !== undefined)
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                buttonSize: 36; iconSize: Ui.iconSizeMedium
                                icon: row.full.banned ? "block" : "favorite"
                                iconFilled: !!row.full.favorite
                                iconColor: row.full.favorite ? Theme.error : Theme.onSurfaceVariant
                                tooltip: row.full.banned ? "Banned" : row.full.favorite ? "Remove from favorites" : "Add to favorites"
                                onClicked: Roon.trackAction(row.full.oid, row.full.favorite ? "unfavorite" : "favorite")
                            }
                            Column {
                                anchors.left: lead.right
                                anchors.leftMargin: Ui.spacingM
                                anchors.right: rowHeart.visible ? rowHeart.left : parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                StyledText {
                                    width: parent.width
                                    text: row.model.name || ""
                                    font.pixelSize: Ui.fontSizeLarge
                                    color: row.enabled ? Theme.onSurface : Theme.onSurfaceVariant
                                }
                                StyledText {
                                    width: parent.width
                                    visible: text !== ""
                                    text: row.isTrack ? "" : row.kind === "skipped" && row.full.reasonText ? row.full.reasonText : row.model.subtitle || ""
                                    color: row.kind === "skipped" && row.full.reasonText ? Theme.error : Theme.onSurfaceVariant
                                }
                                // A track's marks: red "Unavailable" / "Corrupt" / "Live", the lyrics marks and its source.
                                StyledText {
                                    readonly property var marks: [].concat(row.full.available === false ? ["Unavailable"] : [], row.full.corrupt ? ["Corrupt"] : [], row.full.isLive ? ["Live"] : [])
                                    readonly property var info: [].concat(row.full.hasLrc ? ["LRC"] : row.full.hasLyrics ? ["Lyrics"] : [], row.full.service !== undefined ? [row.full.service || "Local"] : [])
                                    visible: row.isTrack && marks.length + info.length > 0
                                    width: parent.width
                                    textFormat: Text.StyledText
                                    text: marks.map(m => "<font color=\"" + Theme.error + "\">" + m + "</font>").concat(info).join("  ")
                                    font.pixelSize: Ui.fontSizeSmall
                                    color: Theme.onSurfaceVariant
                                }
                                // Artist and album as links (track_browser_track_artists, the album link).
                                LinkLine {
                                    readonly property var people: (row.full.artists || [])
                                    visible: row.isTrack && people.length > 0
                                    width: parent.width
                                    links: people
                                    separator: " / "
                                    fontSize: Ui.fontSizeSmall
                                    elide: Text.ElideRight
                                    onActivated: key => Window.window.openArtist(key, "")
                                }
                            }
                            DButton {
                                visible: row.isAux && row.full.auxType === "document"
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                variant: "tonal"; buttonHeight: Ui.buttonHeightXS; iconName: "open_in_new"
                                text: "Open file"
                                onClicked: Ui.openExternal(Roon.artBase + "/auxfile/" + row.full.auxFileId)
                            }
                        }
                        // LB-117: a track's artist, composer and album are links (track_browser_track_artists, the composers, the album).
                        readonly property var linkList: row.isTrack && cell.modelData.linksRole ? (row.full[cell.modelData.linksRole] || []) : []
                        readonly property bool hasLinks: linkList.length > 0
                        readonly property bool albumLink: row.isTrack && !!cell.modelData.linkKey && !!row.full[cell.modelData.linkKey] && !!row.model[cell.modelData.role]
                        LinkLine {
                            visible: cell.hasLinks
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            links: cell.linkList
                            separator: " / "
                            fontSize: Ui.fontSizeMedium
                            nameColor: Theme.onSurfaceVariant
                            elide: Text.ElideRight
                            onActivated: key => Window.window.openArtist(key, "")
                        }
                        LinkText {
                            visible: cell.albumLink && !cell.hasLinks
                            width: parent.width
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.model[cell.modelData.role] || ""
                            color: font.underline ? Theme.primary : Theme.onSurfaceVariant
                            elide: Text.ElideRight
                            onActivated: Window.window.openAlbum(String(row.full[cell.modelData.linkKey]))
                        }
                        StyledText {
                            visible: cell.modelData.id !== "Name" && !cell.hasLinks && !cell.albumLink
                            anchors.fill: parent
                            horizontalAlignment: cell.modelData.right ? Text.AlignRight : Text.AlignLeft
                            text: cell.modelData.id === "Name" ? "" : row.model[cell.modelData.role] || ""
                            color: Theme.onSurfaceVariant
                            font.features: { "tnum": 1 }
                        }
                    }
                }
            }
            DIconButton {
                id: moreButton
                visible: row.isTrack
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "more_horiz"
                tooltip: "More"
                onClicked: root.trackMenu(root.items.get(row.index).oid, moreButton)
            }
        }
    }

    // The gear: Roon's folderbrowser_spreadsheet_menu, one toggle per column + Restore defaults.
    DMenu {
        id: columnsMenu
        items: root.allColumns.map(c => ({
            text: c.menu,
            icon: (root.view.columns || []).indexOf(c.id) >= 0 ? "check_box" : "check_box_outline_blank",
            action: c.id,
            keepOpen: true
        })).concat([{ separator: true }, { text: "Restore defaults", icon: "restart_alt", action: "restore" }])
        onTriggered: action => {
            if (action === "restore")
                Roon.setFolderView({ columns: root.view.defaultColumns });
            else
                root.toggleColumn(action);
        }
    }
    // Roon's image viewer (dialog_image_viewer): the folder's images over a dark scrim, previous / next, close.
    Popup {
        id: imageViewer
        property var images: []
        property int at: 0
        function openAt(id) {
            const out = [];
            for (let i = 0; i < root.items.count; i++) { const r = root.items.get(i); if (r.auxFileId && r.auxType === "image") out.push(r.auxFileId); }
            images = out;
            at = Math.max(0, out.indexOf(id));
            open();
        }
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        width: parent ? parent.width : 800
        height: parent ? parent.height : 600
        modal: true
        padding: 0
        background: Rectangle { color: Theme.withAlpha("#000000", 0.85) }
        Image {
            anchors.fill: parent
            anchors.margins: Ui.spacingXXL * 2
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            source: imageViewer.images.length ? Roon.artBase + "/auxfile/" + imageViewer.images[imageViewer.at] : ""
        }
        MouseArea { anchors.left: parent.left; anchors.top: parent.top; anchors.bottom: parent.bottom; width: parent.width / 3; enabled: imageViewer.at > 0; onClicked: imageViewer.at-- }
        MouseArea { anchors.right: parent.right; anchors.top: parent.top; anchors.bottom: parent.bottom; width: parent.width / 3; enabled: imageViewer.at < imageViewer.images.length - 1; onClicked: imageViewer.at++ }
        DIconButton { anchors.left: parent.left; anchors.leftMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; visible: imageViewer.at > 0; icon: "arrow_back"; iconColor: "#ffffff"; tooltip: "Previous"; onClicked: imageViewer.at-- }
        DIconButton { anchors.right: parent.right; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; visible: imageViewer.at < imageViewer.images.length - 1; icon: "arrow_forward"; iconColor: "#ffffff"; tooltip: "Next"; onClicked: imageViewer.at++ }
        DIconButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Ui.spacingL; icon: "close"; variant: "tonal"; tooltip: "Close"; onClicked: imageViewer.close() }
    }
    SelectionBar { sel: folderSel; visible: folderSel.active }
}
