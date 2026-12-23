import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// One playlist, like Roon's: the cover, the name, "181 Tracks | 12 hours", Play now split (Shuffle,
// Add next, Queue), the Improve chip (on your own non-smart playlists) with its dialog, ⋮, then the
// table: ▶ (bars on the playing track), cover, Track, Length, Artist, Album (links) and a gear to
// pick the columns, ⋮ per row (with Remove from playlist). A click plays from that track. On a
// phone rows are two lines. Roon has no playlist reordering for us to call, so there is no drag handle.
Kirigami.ScrollablePage {
    id: page
    property string filterText: ""        // narrows the tracks shown (Roon's Filter on the Track, Artist and Album columns)
    property var navArgs: ({})
    title: info.title || "Playlist"

    readonly property var info: Roon.playlistInfo || ({})
    readonly property var rows: Roon.list("playlist")
    readonly property var imp: Roon.playlistImprover || ({})
    readonly property bool compact: root.compact
    readonly property bool reorderable: !!info.editable && !info.smart
    // playlistExtras (DT-108, DT-110, DT-120, DT-122): the cover, folder, read-only note and the editorial texts of this playlist.
    readonly property string oid: info.oid || ""
    readonly property var extras: (Roon.playlistExtras && Roon.playlistExtras.oid === oid) ? Roon.playlistExtras : ({})
    readonly property bool editorial: !!extras.editorial
    readonly property bool canEditCover: !!extras.supportsCover && !!info.editable && !info.smart && !extras.readOnly
    readonly property var smartFocus: (Roon.smartPlaylistFocus && Roon.smartPlaylistFocus.oid === oid) ? Roon.smartPlaylistFocus : ({})
    property string tab: "tracks"          // the editorial layout's Tracks | Info
    property bool onlyDuplicates: false    // the column menu's "Only show duplicates" (the Core filters: openPlaylist {onlyDuplicates})
    function setOnlyDuplicates(on) {
        onlyDuplicates = on;
        if (oid !== "")
            Roon.muse("openPlaylist", { oid: oid, onlyDuplicates: on });
    }
    // Call-check hook ("playlist@shotOnlyDups"): the column menu's "Only show duplicates" switch pressed once.
    function shotOnlyDups() { setOnlyDuplicates(!onlyDuplicates); }
    // Roon's pinned title bar line (DT-130, editorial_playlist_detail.scroll_to_top): a click glides to the top of the list.
    titleDelegate: Component { PinnedTitle { flickable: list; title: page.info.title || "" } }
    onOidChanged: askExtras()
    Component.onCompleted: askExtras()
    function askExtras() {
        if (oid === "")
            return;
        Roon.muse("playlistExtras", { oid: oid });
        if (info.smart)
            Roon.muse("smartPlaylistFocus", { oid: oid });
    }
    // Roon's "playlist_details_format_length": "1 second" ... "N days" (hours and minutes round up like the Core's row line).
    function lengthWords(seconds) {
        const s = Math.round(seconds || 0);
        if (s <= 0)
            return "";
        if (s < 60)
            return Ui.plural(s, "second");
        if (s < 3600)
            return Ui.plural(Math.ceil(s / 60), "minute");
        if (s < 86400)
            return Ui.plural(Math.ceil(s / 3600), "hour");
        return Ui.plural(Math.ceil(s / 86400), "day");
    }
    // Rows whose track appears more than once (the column menu's "Only show duplicates").
    readonly property var duplicateKeys: {
        const seen = {}, dup = {};
        for (let i = 0; i < rows.count; i++) {
            const k = rows.get(i).trackKey || "";
            if (k === "")
                continue;
            if (seen[k]) dup[k] = true;
            seen[k] = true;
        }
        return dup;
    }
    // The covers of the first four albums (the 2 x 2 mosaic of a playlist without a picture).
    readonly property var mosaicImages: {
        const out = [];
        for (let i = 0; i < rows.count && out.length < 4; i++) {
            const im = rows.get(i).image || "";
            if (im !== "" && out.indexOf(im) < 0)
                out.push(im);
        }
        return out;
    }
    // The playlist as My Playlists knows it (cover, owner...); re-read when the lists change.
    readonly property var meta: { Roon.playlistCount; Roon.playlists.count; return Roon.playlistRow(info.oid || "") || ({}); }
    // Loading and deleted (DT-107): the spinner until the Core's playlist arrives; the deleted message when the Core
    // reports this playlist deleted (playlistDeleted), and playlistInfo's `status` (Error / Deleted) with Roon's own `statusText`
    // ("There was an error loading your playlist (<status>).", "This playlist has been deleted. Please select another.").
    readonly property bool stale: !!navArgs && !!navArgs.oid && info.oid !== String(navArgs.oid) && !(info.status === "Error" || info.status === "Deleted")
    readonly property bool loadFailed: info.status === "Error"
    property bool deletedSignal: false
    readonly property bool gone: deletedSignal || info.status === "Deleted"
    readonly property bool problem: gone || loadFailed
    readonly property string problemText: info.statusText || (gone ? "This playlist has been deleted." : "There was an error loading your playlist.")
    Connections {
        target: Roon
        function onPlaylistDeleted(oid) { if (page.navArgs && String(page.navArgs.oid) === String(oid)) page.deletedSignal = true; }
    }
    property bool descOpen: false
    readonly property string serviceName: extras.type === 12 ? "Qobuz" : extras.type === 1 ? "iTunes" : ""
    readonly property bool canImprove: extras.supportsImprover !== false && !!info.editable && !info.smart && ((imp.total || 0) > 0 || !!imp.loading)
    readonly property int shownCount: {
        let n = 0;
        for (let i = 0; i < rows.count; i++)
            if (rowMatches(rows.get(i)))
                n++;
        return n;
    }
    readonly property int totalCount: info.tracks !== undefined ? info.tracks : rows.count
    // "1 Track" / "N Tracks" ("N of M Tracks" while the Filter narrows it).
    readonly property string trackCountText: (shownCount !== totalCount && rows.count > 0 && (filterText.trim() !== "" || onlyDuplicates) ? shownCount + " of " + totalCount : String(totalCount)) + (totalCount === 1 ? " Track" : " Tracks")
    readonly property string lengthText: lengthWords(info.length)
    function openFolder() {
        if (!extras.folder)
            return;
        Roon.playlistFolderId = String(extras.folder.id || "");
        Router.window.showPage("playlists");
    }
    // The smart playlist's focus as chips: its kind, what the criteria hold ("Not " for leave-outs) and the sort text.
    readonly property var sortTexts: ({ TrackNumber: "track number", Title: "track name", Name: "track name", Length: "length", AlbumArtist: "album artist",
        Album: "album", AlbumTitle: "album title", Artist: "artist", Composer: "composer", ReleaseDate: "release date", Date: "release date",
        DateAdded: "date added", DynamicRange: "dynamic range", PlayCount: "play count", LastPlayed: "last played", Popularity: "popularity",
        Format: "format", Path: "path", MostPlayed: "most played", Relevance: "relevance", Random: "random" })
    readonly property var smartChips: {
        const out = [];
        const c = smartFocus.criteria || ({});
        out.push({ text: smartFocus.kind === "track" ? "Tracks" : "Albums" });
        for (const k of Object.keys(c)) {
            const m = /^(Require|Exclude)(\w+)$/.exec(k);
            if (!m)
                continue;
            const v = c[k];
            const not = m[1] === "Exclude";
            const label = m[2].replace(/([a-z])([A-Z])/g, "$1 $2").replace(/^Is /, "");
            if (v === true)
                out.push({ text: (not ? "Not " : "") + label, not: not });
            else if (v && typeof v === "object" && v.length !== undefined)
                for (const x of v)
                    if (typeof x === "string")
                        out.push({ text: (not ? "Not " : "") + x, not: not });
        }
        const ord = c.Ordering && typeof c.Ordering === "object" ? c.Ordering.Ordering : c.Ordering;
        if (ord && sortTexts[String(ord)])
            out.push({ text: "Sorted by " + sortTexts[String(ord)], sort: true });
        return out;
    }
    readonly property real gu: Kirigami.Units.gridUnit
    readonly property real colGap: Kirigami.Units.largeSpacing
    readonly property real lengthWidth: gu * 3.5
    readonly property real playWidth: Kirigami.Units.iconSizes.smallMedium
    readonly property real coverSize: Kirigami.Units.iconSizes.large
    readonly property real moreWidth: Kirigami.Units.iconSizes.smallMedium + gu
    // Roon's column chooser (playlist_spreadsheet_menu). "have" = loomd's playlist rows carry that value.
    readonly property var columnDefs: [
        { id: "track", text: "Track name", have: true },
        { id: "length", text: "Length", have: true },
        { id: "albumartist", text: "Album artist", have: true },
        { id: "artist", text: "Artist", have: true },
        { id: "composer", text: "Composer", have: true },
        { id: "album", text: "Album", have: true },
        { id: "date", text: "Release date", have: true },
        { id: "dateadded", text: "Date added", have: true },
        { id: "dynamicrange", text: "Dynamic range", have: true },
        { id: "format", text: "Format", have: true },
        { id: "plays", text: "Plays", have: true },
        { id: "lastplayed", text: "Last played", have: true },
        { id: "path", text: "Path", have: true }
    ]
    readonly property string defaultColumns: "length,albumartist,album"
    readonly property var chosen: columnSettings.columns.split(",")
    readonly property var dataCols: columnDefs.filter(d => d.id !== "track" && d.have && chosen.indexOf(d.id) >= 0)
    // Row content sits inside the ItemDelegate's padding (largeSpacing each side).
    readonly property real innerWidth: list.width - probe.leftPadding - probe.rightPadding
    readonly property int flexCols: dataCols.filter(d => d.id !== "length" && d.id !== "date").length
    readonly property real colWidth: Math.floor(innerWidth * (flexCols > 2 ? 0.15 : 0.22))
    function colWidthOf(id) { return id === "length" ? lengthWidth : id === "date" ? gu * 5 : colWidth; }
    readonly property real dataWidth: dataCols.reduce((sum, d) => sum + colWidthOf(d.id), 0)
    readonly property real checkWidth: Kirigami.Units.gridUnit * 1.5
    readonly property real trackWidth: innerWidth - (selState.active ? checkWidth + colGap : 0)
                                     - (reorderable ? playWidth + colGap : 0) - playWidth - coverSize - dataWidth
                                     - moreWidth - colGap * (3 + dataCols.length)
    function cellText(m, id) {
        switch (id) {
        case "length": return m.trailing || "";
        case "albumartist": return artistOf(m);
        case "artist": return m.artist || "";
        case "album": return m.detail || "";
        case "date": return m.date || "";
        case "composer": return m.composer || "";
        case "dateadded": return m.dateAdded || "";
        case "dynamicrange": return m.dynamicRange || "";
        case "format": return m.format || "";
        case "plays": return m.plays !== undefined && m.plays !== null ? String(m.plays) : "";
        case "lastplayed": return m.lastPlayed || "";
        case "path": return m.path || "";
        }
        return "";
    }

    function reload() {
        const oid = navArgs && navArgs.oid ? navArgs.oid : (info.oid || "");
        if (oid)
            Roon.openPlaylist(oid);
    }
    function play(how) { Roon.playPlaylist(how); }
    // Roon's selection bar: Select (or Ctrl+click) ticks rows (keyed by the playlist item; Play and ⋯ act on their tracks);
    // Remove shows when the playlist isn't read-only and the window isn't a phone's.
    SelectionState {
        id: selState
        provider: function () { const out = []; for (let i = 0; i < page.rows.count; i++) { const r = page.rows.get(i); if (page.rowMatches(r)) out.push({ oid: r.key, i: i, alt: r.oid }); } return out; }
    }
    property var headerBar: null
    // The Filter above the table: only the rows it shows are the rows Select all takes.
    function rowMatches(m) {
        const f = filterText.trim().toLowerCase();
        return f === "" || [m.title, artistOf(m), m.detail, m.albumTitle].some(t => String(t || "").toLowerCase().indexOf(f) >= 0);
    }
    function shotBar(n) { selState.active = true; for (let i = 0; i < (Number(n) || 1); i++) { const r = rows.get(i); selState.toggle(r.key, i, r.oid); } }
    function shotMenu() { shotBar(2); Qt.callLater(() => page.headerBar.openMenu(null)); }
    function shotRemove() { shotBar(2); page.headerBar.shotAsk("remove"); }
    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            id: playlistBar
            sel: selState
            surface: "playlist"
            kind: "playlistItem"
            playKind: "track"
            menuContext: "playlistItem"
            Component.onCompleted: page.headerBar = playlistBar
        }
    }
    function openImprover() { improveDialog.open(); }
    function openColumns() { if (list.headerItem) list.headerItem.openColumns(); }
    function openMenu() {
        if (info.oid)
            Router.window.openContextMenu("playlist", info.oid, { header: true, title: info.title || "", subtitle: info.subtitle || "", image: meta.image || "" });
    }
    function toggleColumn(id) {
        const cols = chosen.filter(c => c !== "" && c !== id);
        if (chosen.indexOf(id) < 0)
            cols.push(id);
        columnSettings.columns = cols.join(",");
    }
    // "3. CY8ER": the daemon numbers the artist line; the number belongs to the row, not the name.
    function artistOf(row) { return String(row.subtitle || "").replace(/^\d+\.\s*/, ""); }
    // Screenshot hooks ("playlist@shotImprove", "playlist@shotOverlay", "playlist@shotColumns", "playlist@shotEdit", "playlist@shotFocus").
    function shotImprove() { improveDialog.open(); }
    function shotOverlay(type) { startImprover(type || "MatchUnavailable"); }
    function shotColumns() { if (list.headerItem) list.headerItem.openColumns(); }
    function shotEdit() { root.openEditPlaylist(page.oid); }
    function shotFocus() { editFocus(); }
    function shotInfo() { tab = "info"; }
    function shotDup() { Router.window.checkPlaylistDuplicates(page.oid, "media", ["1"], function () { console.log("ADD GOES AHEAD"); }); }
    function shotGone() { deletedSignal = true; }
    function startImprover(type) { improveDialog.close(); overlay.openFor(page.oid, type); }

    Settings {
        id: columnSettings
        category: "PlaylistTable"
        property string columns: "length,albumartist,album"
    }

    // menu_playlist_improver: "Improve playlist" / "Click to view improvements"; a row is enabled when its count is not zero.
    SheetDialog {
        id: improveDialog
        title: "Improve playlist"
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: 0
        standardButtons: Kirigami.Dialog.Close
        readonly property var categories: [
            { icon: "dialog-warning", type: "MatchUnavailable", title: "Unavailable tracks", count: page.imp.unavailable || 0,
              text: (page.imp.unavailable || 0) === 1 ? "1 missing track found" : (page.imp.unavailable || 0) + " missing tracks found" },
            { icon: "go-up", type: "UpgradeQuality", title: "Upgrade quality", count: page.imp.quality || 0,
              text: (page.imp.quality || 0) === 1 ? "1 quality upgrade found" : (page.imp.quality || 0) + " quality upgrades found" },
            { icon: "edit-copy", type: "RemoveDuplicates", title: "Remove duplicates", count: page.imp.duplicates || 0,
              text: (page.imp.duplicates || 0) === 1 ? "1 duplicate track found" : (page.imp.duplicates || 0) + " duplicate tracks found" },
            { icon: "folder-music", type: "MatchToLibrary", title: "Match to library", count: page.imp.library || 0,
              text: (page.imp.library || 0) === 1 ? "1 track matched to your library" : (page.imp.library || 0) + " tracks matched to your library" }
        ]
        onAboutToShow: if (page.info.oid) Roon.loadPlaylistImprover(page.info.oid)
        ColumnLayout {
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                wrapMode: Text.Wrap
                color: Kirigami.Theme.disabledTextColor
                text: page.imp.loading ? "Checking " + (page.info.title || "the playlist") + "..." : "Click to view improvements"
            }
            Repeater {
                model: improveDialog.categories
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    enabled: modelData.count > 0
                    onClicked: page.startImprover(modelData.type)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            source: modelData.icon
                            color: modelData.count > 0 ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                            isMask: true
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: modelData.title; elide: Text.ElideRight; color: modelData.count > 0 ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: modelData.text
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }
        }
    }
    // The improver overlay (DT-114) and the smart playlist's Edit Focus (DT-112).
    PlaylistImproverOverlay { id: overlay }
    // Roon's "Edit Focus" (playlist_detail.edit_focus): loomd loads the playlist's criteria into the albums or tracks browser
    // (smartPlaylistEdit {oid}); that page then shows "Editing the Focus of ..." with Save (updateSmartPlaylist) and Cancel.
    function editFocus() {
        Roon.muse("smartPlaylistEdit", { oid: oid });
        Router.window.openPage(smartFocus.page === "tracks" || smartFocus.kind === "track" ? "tracks" : "albums", "", { editSmart: { oid: oid, name: info.title || "" } });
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
        property int dragFrom: -1
        property int dropOn: -1
        property real dragDy: 0
        // The header grows while the cover and the folder's details arrive; unless the user has
        // scrolled, keep the view at the top instead of letting the content slide under the toolbar.
        property bool pinTop: true
        onMovementStarted: pinTop = false
        onAtYBeginningChanged: if (atYBeginning) pinTop = true
        model: (page.stale || (page.editorial && page.tab === "info")) ? 0 : page.rows

        header: ColumnLayout {
            width: list.width
            spacing: Kirigami.Units.largeSpacing
            onHeightChanged: Qt.callLater(() => { if (list && list.pinTop) list.positionViewAtBeginning(); })   // Back may have restored a place meanwhile
            function openColumns() { chooser.open(); }

            // loading and deleted (DT-107): the page waits for the Core's playlist; one it never answers for is gone.
            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: page.stale && !page.problem
                running: visible
            }
            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: page.problem
                iconName: "dialog-warning"
                text: page.problemText
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing * 1.5
                visible: !page.stale && !page.problem

                // Cover tile (DT-108): the custom image, else a 2 x 2 mosaic of the first four album covers, else the generic cover.
                Item {
                    id: coverBox
                    readonly property bool custom: !!page.extras.hasCustomCover && !!page.extras.cover
                    Layout.preferredWidth: page.gu * (page.compact ? 6 : 9)
                    Layout.preferredHeight: Layout.preferredWidth
                    Layout.alignment: Qt.AlignTop
                    CoverImage {
                        anchors.fill: parent
                        visible: coverBox.custom || page.mosaicImages.length < 2
                        imageKey: coverBox.custom ? page.extras.cover : (page.mosaicImages[0] || page.meta.image || "")
                        requestSize: 360
                        radius: Kirigami.Units.cornerRadius * 2
                        fallbackIcon: page.info.smart ? "tools-wizard" : "view-media-playlist"
                    }
                    GridLayout {
                        anchors.fill: parent
                        visible: !coverBox.custom && page.mosaicImages.length >= 2
                        columns: 2
                        rowSpacing: Kirigami.Units.smallSpacing / 2
                        columnSpacing: Kirigami.Units.smallSpacing / 2
                        Repeater {
                            model: (!coverBox.custom && page.mosaicImages.length >= 2) ? page.mosaicImages : []
                            delegate: CoverImage {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.preferredWidth: 1
                                Layout.preferredHeight: 1
                                imageKey: modelData
                                requestSize: 200
                                radius: Kirigami.Units.cornerRadius
                            }
                        }
                    }
                    // The Roon wordmark on a curated playlist.
                    Controls.Label {
                        visible: page.editorial
                        anchors.left: parent.left
                        anchors.bottom: parent.bottom
                        anchors.margins: Kirigami.Units.smallSpacing
                        text: "Roon"
                        color: "white"
                        font.weight: Font.Bold
                        style: Text.Outline
                        styleColor: Qt.rgba(0, 0, 0, 0.6)
                    }
                    // playlist_detail.cover_edit: a round edit / add button over the cover opens the playlist editor.
                    Controls.RoundButton {
                        visible: page.canEditCover
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: Kirigami.Units.smallSpacing
                        icon.name: coverBox.custom ? "document-edit" : "list-add"
                        text: coverBox.custom ? "Change image" : "Add image"
                        display: Controls.AbstractButton.IconOnly
                        highlighted: true
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: root.openEditPlaylist(page.oid)
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBottom   // the Play row sits on the cover's bottom edge, as on the album page
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 1
                        text: page.info.title || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                    }
                    // "181 Tracks | 12 hours", the service icon in front (the bar is Roon's vertical bar).
                    RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        ServiceMark {
                            visible: page.extras.type === 10
                            service: "tidal"
                            size: Kirigami.Units.gridUnit
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Controls.Label {
                            visible: page.serviceName !== ""
                            text: page.serviceName
                            color: Kirigami.Theme.disabledTextColor
                            font.weight: Font.DemiBold
                        }
                        Kirigami.Icon {
                            visible: page.serviceName === "" && page.extras.type !== 10 && !!page.meta.owner
                            source: "user-identity"
                            isMask: true
                            color: Kirigami.Theme.disabledTextColor
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Layout.preferredWidth
                        }
                        Controls.Label {
                            text: page.trackCountText
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Controls.Label {
                            visible: page.lengthText !== ""
                            text: "|"
                            color: Kirigami.Theme.disabledTextColor
                        }
                        Controls.Label {
                            visible: page.lengthText !== ""
                            text: page.lengthText
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                    // playlist_detail.folder_row.folder: the playlist's folder (the root shows none).
                    RowLayout {
                        visible: !!page.extras.folder && !!page.extras.folder.name
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            source: "folder"
                            isMask: true
                            color: Kirigami.Theme.disabledTextColor
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Layout.preferredWidth
                        }
                        LinkText {
                            Layout.fillWidth: true
                            text: page.extras.folder ? page.extras.folder.name : ""
                            href: "x"
                            routed: false
                            baseColor: Kirigami.Theme.disabledTextColor
                            onActivated: page.openFolder()
                        }
                    }
                    // Editorial playlists: the description (expandable), "more info" and the genre chips.
                    Controls.Label {
                        id: descText
                        Layout.fillWidth: true
                        visible: page.editorial && !!page.extras.description
                        text: page.extras.description || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: page.descOpen ? 1000 : 3
                        elide: Text.ElideRight
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: page.editorial && !!page.extras.description
                        spacing: Kirigami.Units.smallSpacing
                        Controls.Button {
                            flat: true
                            visible: descText.truncated || page.descOpen
                            text: page.descOpen ? "Show less" : "Read more"
                            icon.name: page.descOpen ? "arrow-up" : "arrow-down"
                            onClicked: page.descOpen = !page.descOpen
                        }
                        Controls.Button {
                            flat: true
                            visible: !!page.extras.externalLink
                            text: "more info"
                            icon.name: "internet-services"
                            onClicked: Router.open(page.extras.externalLink)
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: page.editorial && (page.extras.genres || []).length > 0
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: page.extras.genres || []
                            delegate: Kirigami.Chip {
                                required property string modelData
                                text: modelData
                                closable: false
                                onClicked: Router.go("genre", modelData)
                            }
                        }
                    }
                    // Smart playlist summary (DT-112): the focus as chips and the sort, then "Edit Focus".
                    Flow {
                        Layout.fillWidth: true
                        visible: !!page.info.smart
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: page.info.smart ? page.smartChips : []
                            delegate: Kirigami.Chip {
                                required property var modelData
                                text: modelData.text
                                closable: false
                                checkable: false
                                icon.name: modelData.sort ? "view-sort" : (modelData.not ? "list-remove" : "")
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        PlaySplitButton {
                            kind: "playlist"
                            enabled: page.rows.count > 0
                            onPlay: how => page.play(how)
                        }
                        Controls.Button {
                            visible: !!page.info.smart && !!page.info.editable
                            text: page.compact ? "" : "Edit Focus"
                            icon.name: "view-filter"
                            display: page.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                            Accessible.name: "Edit Focus"
                            Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && page.compact)
                            Controls.ToolTip.text: "Edit Focus"
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.editFocus()
                        }
                        // playlist improver: shown with the Core's badge count (or while it checks).
                        Controls.Button {
                            id: improveButton
                            visible: page.canImprove
                            readonly property string label: "Improve"
                            text: page.compact ? "" : label
                            icon.name: "tools-wizard"
                            display: page.compact ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                            highlighted: improveDialog.visible
                            Accessible.name: label
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: "Click to view improvements"
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.openImprover()
                            Rectangle {
                                visible: (page.imp.total || 0) > 0
                                anchors.top: parent.top
                                anchors.right: parent.right
                                anchors.topMargin: -Kirigami.Units.smallSpacing
                                anchors.rightMargin: -Kirigami.Units.smallSpacing
                                width: Math.max(height, badge.implicitWidth + 8)
                                height: Kirigami.Units.gridUnit * 1.1
                                radius: height / 2
                                color: Kirigami.Theme.highlightColor
                                Controls.Label {
                                    id: badge
                                    anchors.centerIn: parent
                                    text: page.imp.total || 0
                                    color: Kirigami.Theme.highlightedTextColor
                                    font.pixelSize: parent.height * 0.65
                                    font.weight: Font.Bold
                                }
                            }
                            Controls.BusyIndicator {
                                visible: !!page.imp.loading
                                running: visible
                                anchors.top: parent.top
                                anchors.right: parent.right
                                width: Kirigami.Units.gridUnit * 1.2
                                height: width
                            }
                        }
                        Controls.ToolButton {
                            visible: page.rows.count > 0
                            icon.name: "edit-select-all"
                            text: "Select"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: "Select tracks (or Ctrl+click)"
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: selState.active = true
                        }
                        ArcDownloadButton { type: "playlist"; itemId: String(Roon.playlistInfo.oid || Roon.playlistInfo.id || ""); downloadable: !!Roon.playlistInfo.downloadable }
                        Controls.ToolButton {
                            icon.name: "overflow-menu"
                            text: "More"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: page.openMenu()
                        }
                        Kirigami.SearchField {
                            visible: page.rows.count > 0 && !(page.editorial && page.tab === "info")
                            width: Kirigami.Units.gridUnit * (page.compact ? 12 : 12)
                            placeholderText: "Filter"
                            text: page.filterText
                            onTextEdited: page.filterText = text
                        }
                    }
                }
            }

            // The "read-only" note of a service playlist (DT-120) is in its editor; here only the way to a copy.
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                visible: !page.stale && !!page.extras.readOnly && !!page.extras.readOnlyNote
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: page.extras.readOnlyNote || ""
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Button {
                    text: "Save a local copy"
                    icon.name: "edit-copy"
                    onClicked: Roon.muse("clonePlaylistToLocal", { oid: page.oid })
                }
            }

            // Roon's curated playlists: Tracks | Info.
            PageTabs {
                Layout.fillWidth: true
                visible: !page.stale && page.editorial
                tabs: [{ id: "tracks", label: "Tracks" }, { id: "info", label: "Info" }]
                currentId: page.tab
                onSelected: id => page.tab = id
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: page.editorial && page.tab === "info"
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    Layout.fillWidth: true
                    text: page.extras.description || ""
                    wrapMode: Text.Wrap
                    visible: text !== ""
                }
                Controls.Label {
                    visible: !!page.extras.curatedBy
                    text: "Curated by " + (page.extras.curatedBy || "")
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Label {
                    text: page.trackCountText + (page.lengthText !== "" ? " | " + page.lengthText : "")
                    color: Kirigami.Theme.disabledTextColor
                }
            }

            // Table header: Track name and the columns that are on, and the gear.
            Controls.ItemDelegate {
                visible: !page.stale && !page.compact && page.rows.count > 0 && !(page.editorial && page.tab === "info")
                Layout.fillWidth: true
                enabled: true
                hoverEnabled: false
                focusPolicy: Qt.NoFocus
                background: null
                contentItem: RowLayout {
                    spacing: page.colGap
                    Item { visible: selState.active; Layout.preferredWidth: page.checkWidth }
                    Item { visible: page.reorderable && !page.compact; Layout.preferredWidth: page.playWidth }
                    Item { Layout.preferredWidth: page.playWidth }
                    Item { Layout.preferredWidth: page.coverSize }
                    HeadLabel { Layout.preferredWidth: page.trackWidth; text: page.editorial ? "Title" : "Track name" }
                    Repeater {
                        model: page.dataCols
                        delegate: HeadLabel {
                            required property var modelData
                            Layout.preferredWidth: page.colWidthOf(modelData.id)
                            text: modelData.text
                            alignRight: modelData.id === "length"
                        }
                    }
                    Controls.ToolButton {
                        id: gear
                        Layout.preferredWidth: page.moreWidth
                        icon.name: "configure"
                        text: "Columns"
                        display: Controls.AbstractButton.IconOnly
                        checked: chooser.visible
                        Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && !chooser.visible)
                        Controls.ToolTip.text: "Choose columns"
                        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                        onClicked: chooser.visible ? chooser.close() : chooser.open()
                        // playlist_spreadsheet_menu: the columns, then "Restore defaults" and "Only show duplicates".
                        SheetPopup {
                            id: chooser
                            y: gear.height
                            x: gear.width - width
                            padding: Kirigami.Units.smallSpacing
                            closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
                            contentItem: ColumnLayout {
                                spacing: 0
                                Repeater {
                                    model: page.columnDefs
                                    delegate: Controls.CheckDelegate {
                                        required property var modelData
                                        Layout.fillWidth: true
                                        text: modelData.text
                                        checked: modelData.id === "track" || page.chosen.indexOf(modelData.id) >= 0
                                        enabled: modelData.id !== "track" && modelData.have
                                        onClicked: page.toggleColumn(modelData.id)
                                    }
                                }
                                Kirigami.Separator { Layout.fillWidth: true }
                                Controls.ItemDelegate {
                                    Layout.fillWidth: true
                                    text: "Restore defaults"
                                    onClicked: { columnSettings.columns = page.defaultColumns; if (page.onlyDuplicates) page.setOnlyDuplicates(false); chooser.close(); }
                                }
                                Controls.CheckDelegate {
                                    Layout.fillWidth: true
                                    text: "Only show duplicates"
                                    checked: page.onlyDuplicates
                                    onClicked: page.setOnlyDuplicates(!page.onlyDuplicates)
                                }
                            }
                        }
                    }
                }
            }
            Kirigami.Separator { visible: !page.stale && !page.compact && page.rows.count > 0 && !(page.editorial && page.tab === "info"); Layout.fillWidth: true }

            EmptyState {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 2
                visible: !page.stale && !page.problem && page.rows.count === 0 && !page.rows.loading && !(page.editorial && page.tab === "info")
                iconName: "view-media-playlist"
                text: "This playlist is empty."
            }
            Controls.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: !page.stale && page.rows.count === 0 && page.rows.loading
                running: visible
            }
        }

        delegate: Controls.ItemDelegate {
            id: row
            required property int index
            required property var model
            // The Filter above the table: rows that don't match shrink to nothing.
            readonly property bool matches: page.rowMatches(model)
            visible: matches
            height: matches ? implicitHeight : 0
            readonly property bool nowPlaying: !!model.trackKey && model.trackKey === Roon.nowPlayingInfo.trackKey
            readonly property string artist: page.artistOf(model)
            readonly property bool dragging: list.dragFrom === index
            width: list.width
            hoverEnabled: true
            highlighted: nowPlaying || (selState.active && selState.isPicked(model.key)) || (list.dragFrom >= 0 && list.dropOn === index && !dragging)
            z: dragging ? 2 : 0
            opacity: dragging ? 0.88 : 1
            transform: Translate { y: row.dragging ? list.dragDy : 0 }
            onPressed: hold.consumed = false
            onClicked: {
                if (hold.consumed)
                    return;
                if (selState.active) selState.toggle(model.key, index, model.oid);
                else Roon.playPlaylist("now", model.key || "");
            }
            TapHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                acceptedModifiers: Qt.ControlModifier
                onTapped: { hold.consumed = true; selState.toggle(row.model.key, row.index, row.model.oid); }
            }
            ContextTrigger {
                id: hold
                menuKind: "track"
                menuOid: row.model.oid || ""
                menuHint: ({ context: "playlistItem", title: row.model.title || "", subtitle: row.artist, image: row.model.image || "", playlistItem: row.model.key || "" })
            }
            contentItem: RowLayout {
                spacing: page.colGap
                Controls.CheckBox {
                    visible: selState.active
                    checked: selState.isPicked(row.model.key)
                    focusPolicy: Qt.NoFocus
                    onClicked: selState.toggle(row.model.key, row.index, row.model.oid)
                }
                Item {
                    visible: page.reorderable
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    Layout.alignment: Qt.AlignVCenter
                    Kirigami.Icon {
                        anchors.fill: parent
                        source: "handle-sort"
                        isMask: true
                        color: Kirigami.Theme.disabledTextColor
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.OpenHandCursor
                        preventStealing: true
                        property real startY: 0
                        onPressed: mouse => {
                            startY = mapToItem(list.contentItem, 0, mouse.y).y;
                            list.dragFrom = row.index;
                            list.dropOn = row.index;
                            list.dragDy = 0;
                        }
                        onPositionChanged: mouse => {
                            if (list.dragFrom !== row.index)
                                return;
                            const curY = mapToItem(list.contentItem, 0, mouse.y).y;
                            list.dragDy = curY - startY;
                            const idx = list.indexAt(list.width / 2, Math.max(0, Math.min(list.contentHeight - 1, curY)));
                            if (idx >= 0)
                                list.dropOn = idx;
                        }
                        onReleased: {
                            const from = list.dragFrom, to = list.dropOn;
                            list.dragFrom = -1;
                            list.dropOn = -1;
                            list.dragDy = 0;
                            if (from >= 0 && to >= 0 && to !== from)
                                Roon.movePlaylistItem(page.rows.get(from).key || "", page.rows.get(to).key || "");
                        }
                        onCanceled: { list.dragFrom = -1; list.dropOn = -1; list.dragDy = 0; }
                    }
                }
                Item {
                    Layout.preferredWidth: page.playWidth
                    Layout.preferredHeight: page.playWidth
                    Layout.alignment: Qt.AlignVCenter
                    visible: !page.compact
                    NowPlayingBars { anchors.centerIn: parent; visible: row.nowPlaying; color: Kirigami.Theme.highlightedTextColor }
                    Kirigami.Icon {
                        anchors.fill: parent
                        visible: !row.nowPlaying
                        source: "media-playback-start"
                        isMask: true
                        color: Kirigami.Theme.highlightColor
                    }
                }
                CoverImage {
                    Layout.preferredWidth: page.coverSize
                    Layout.preferredHeight: page.coverSize
                    Layout.alignment: Qt.AlignVCenter
                    imageKey: row.model.image || ""
                    requestSize: 120
                    fallbackIcon: "media-optical-audio"
                    NowPlayingBars {
                        anchors.centerIn: parent
                        visible: row.nowPlaying && page.compact
                        color: Kirigami.Theme.highlightedTextColor
                    }
                }
                // Track (and on a phone "artist · album" under it).
                ColumnLayout {
                    Layout.preferredWidth: page.compact ? -1 : page.trackWidth
                    Layout.fillWidth: page.compact
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 0
                    Controls.Label {
                        Layout.fillWidth: true
                        text: row.model.title || ""
                        elide: Text.ElideRight
                        color: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: page.compact
                        text: [row.artist, row.model.detail || ""].filter(s => s !== "").join(" · ")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.Label {
                    visible: page.compact
                    horizontalAlignment: Text.AlignRight
                    text: row.model.trailing || ""
                    color: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }
                Repeater {
                    model: page.compact ? [] : page.dataCols
                    delegate: LinkText {
                        required property var modelData
                        readonly property string cid: modelData.id
                        Layout.preferredWidth: page.colWidthOf(cid)
                        horizontalAlignment: cid === "length" ? Text.AlignRight : Text.AlignLeft
                        text: page.cellText(page.rows.get(row.index), cid)
                        href: (cid === "albumartist" || cid === "artist") && text !== "" ? "x" : (cid === "album" && row.model.albumKey ? Router.href("album", row.model.albumKey) : "")
                        routed: cid === "album"
                        font.features: cid === "length" || cid === "date" ? { "tnum": 1 } : {}
                        baseColor: row.nowPlaying ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
                        onActivated: {
                            if (cid === "albumartist")
                                row.model.artistKey ? Router.window.openArtist(row.model.artistKey) : Router.window.openSearch(text, "");
                            else if (cid === "artist")
                                Router.window.openSearch(text, "");
                        }
                    }
                }
                Controls.ToolButton {
                    Layout.preferredWidth: page.compact ? implicitWidth : page.moreWidth
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Router.window.openContextMenu("track", row.model.oid || "", {
                        context: "playlistItem", playlistItem: row.model.key || "", title: row.model.title || "",
                        subtitle: row.artist, image: row.model.image || "" })
                }
            }
        }
    }

    component HeadLabel: Controls.Label {
        property bool alignRight: false
        horizontalAlignment: alignRight ? Text.AlignRight : Text.AlignLeft
        color: Kirigami.Theme.disabledTextColor
        font: Ui.smallFont
        elide: Text.ElideRight
    }
}
