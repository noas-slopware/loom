import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One shelf of a streaming service page (Roon's TIDAL browser): a title with ‹ › and MORE over a
// carousel (albums, artists, wide playlist cards, mix cards, genre and mood tiles), a three-column
// block of tracks (9 cells), or (My TIDAL collection, layout "grid") a grid of everything with
// Roon's sentence when there is none. Fills from Roon.shelf(service, method, shelfArgs);
// `stamp` bumps when the page's refresh button asks the service again.
// hideEmpty: Roon leaves the shelf out when the service has nothing; a shelf with no emptyText is
// left out too (there is nothing to say about it). MORE opens the whole list (openMore(spec)); a
// genre or mood tile opens its page (openGenre(spec)).
ColumnLayout {
    id: root
    property string service: "tidal"
    property string method
    property var shelfArgs: ({})
    property string title
    property string moreTitle
    property string kind: "albums"       // albums, playlists, mixes, tracks, artists, genres, moods
    property string layout: "carousel"   // carousel, grid
    property bool hideEmpty: false
    property string emptyText
    property string errorText            // Roon's text for a failed load of this shelf (the Core's own text when empty)
    property string loadingText          // Roon's line while the shelf loads (Qobuz favorites)
    property bool busy: true             // the shelf's own spinner (a page with a tab-wide one turns it off)
    property int stamp: 0
    property bool more: kind !== "genres" && kind !== "moods" && kind !== "decades"
    signal openMore(var spec)
    signal openGenre(var spec)
    signal openYear(int year)

    readonly property var model: { root.stamp; return Roon.shelf(root.service, root.method, root.shelfArgs); }
    readonly property bool compact: Router.window ? Router.window.compact : false
    readonly property bool loaded: !!model && !model.loading
    readonly property bool isEmpty: loaded && model.count === 0
    // Roon's shelf states (SV-08, SV-10, SV-11): the Core's load failure (prop modelStatus), still loading, nothing there, rows.
    readonly property string shelfId: root.service + "/" + root.method + ((root.shelfArgs && root.shelfArgs.path) ? "/" + root.shelfArgs.path : "")
    readonly property var status: Roon.modelStatus["shelf:" + root.shelfId]
    readonly property bool failed: !!root.status && root.status.failed === true
    readonly property string failText: root.errorText !== "" ? root.errorText : ((root.status && root.status.text) ? String(root.status.text) : "Error loading content")
    readonly property string state: failed ? "failed" : (!!model && model.loading && model.count === 0) ? "loading" : isEmpty ? "empty" : "ready"
    readonly property bool decades: kind === "decades"
    readonly property bool tiles: kind === "genres" || kind === "moods"
    readonly property bool trackBlock: kind === "tracks" && layout === "carousel"
    readonly property bool carousel: layout === "carousel" && kind !== "tracks" && kind !== "decades"
    readonly property real gap: Kirigami.Units.largeSpacing
    readonly property real itemWidth: kind === "playlists" ? (compact ? Math.floor(width * 0.8) : Math.floor((width - 2 * gap) / 3))
                                                           : Kirigami.Units.gridUnit * (compact ? 8 : 10)
    readonly property real itemHeight: kind === "playlists" ? Math.round(itemWidth * 0.62)
                                     : tiles ? Kirigami.Units.gridUnit * 3.5
                                     : kind === "mixes" ? itemWidth + Kirigami.Units.gridUnit * 3.6
                                     : kind === "artists" ? itemWidth + Kirigami.Units.gridUnit * (service === "nugs" ? 3 : 2)
                                     : itemWidth + Kirigami.Units.gridUnit * 4.6
    readonly property int fitCount: Math.max(1, Math.floor((width + gap) / (itemWidth + gap)))
    readonly property int trackColumns: compact ? 1 : (width < Kirigami.Units.gridUnit * 48 ? 2 : 3)

    visible: failed || !(isEmpty && (hideEmpty || emptyText === ""))
    spacing: Kirigami.Units.smallSpacing

    readonly property bool fitCells: kind === "albums" || kind === "artists" || kind === "mixes"
    property real cellsHeight: 0
    function refit() {
        let h = 0;
        const kids = list.contentItem ? list.contentItem.children : [];
        for (let i = 0; i < kids.length; i++) {
            const c = kids[i];
            if (c && c.visible && c.implicitHeight > h)
                h = c.implicitHeight;
        }
        if (h > 0 && Math.abs(h - cellsHeight) >= 0.5)
            cellsHeight = h;
    }
    Timer { id: refitTimer; interval: 0; onTriggered: root.refit() }

    // nugs artist cards say "N Shows" ("1 Show"); the count rides in the row (not a model role).
    function showsText(row) {
        if (root.service !== "nugs" || !row || row.shows === undefined)
            return "";
        return row.shows + (Number(row.shows) === 1 ? " Show" : " Shows");
    }
    function moreSpec() {
        return { service: root.service, method: root.method, args: root.shelfArgs, title: root.moreTitle || root.title, kind: root.kind };
    }
    function openItem(row) {
        const w = Router.window;
        if (!w)
            return;
        if (row.kind === "playlist")
            w.openPlaylist(row.oid);
        else if (row.kind === "artist")
            w.openArtist(row.key);
        else
            w.openAlbum(row.key);
    }
    function playItem(row) {
        if (row.kind === "playlist")
            Roon.playHome("playlist", row.oid);
        else if (row.kind === "album")
            Roon.playAlbum(row.key, "now");
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            visible: root.title !== ""
            level: 2
            text: root.title
            elide: Text.ElideRight
        }
        Item { Layout.fillWidth: true; visible: root.title === "" }
        Controls.ToolButton {
            visible: root.carousel && list.contentWidth > list.width + 1
            enabled: !list.atXBeginning
            icon.name: "go-previous"
            text: "Previous"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(-1)
        }
        Controls.ToolButton {
            visible: root.carousel && list.contentWidth > list.width + 1
            enabled: !list.atXEnd
            icon.name: "go-next"
            text: "Next"
            display: Controls.AbstractButton.IconOnly
            onClicked: list.page(1)
        }
        Controls.ToolButton {
            visible: root.layout === "carousel" && root.more && !!root.model && root.model.total > (root.trackBlock ? 9 : root.fitCount)
            text: "More"
            onClicked: root.openMore(root.moreSpec())
        }
    }

    Controls.BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        visible: root.busy && root.state === "loading" && root.loadingText === ""
        running: visible
    }
    Controls.Label {
        visible: root.state === "loading" && root.loadingText !== ""
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: root.loadingText
        color: Kirigami.Theme.disabledTextColor
    }
    // A shelf whose list failed: Roon puts "Error loading content" in its place.
    Controls.Label {
        visible: root.failed
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: root.failText
        font.weight: Font.DemiBold
        color: Kirigami.Theme.negativeTextColor
    }

    // --- carousels -------------------------------------------------------------------------
    ListView {
        id: list
        visible: root.carousel && root.model !== null && root.model.count > 0 && !root.failed
        Layout.fillWidth: true
        // Album, artist and mix carousels are as tall as their tallest cell (itemHeight is the guess before any cell exists),
        // so a shelf never leaves a blank band under its captions: the visible gap between two shelves is the page's own.
        Layout.preferredHeight: !visible ? 0 : (root.fitCells && root.cellsHeight > 0) ? root.cellsHeight : root.itemHeight
        onCountChanged: refitTimer.restart()
        onContentWidthChanged: refitTimer.restart()
        orientation: ListView.Horizontal
        spacing: root.gap
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: width
        model: root.carousel ? root.model : null
        delegate: root.kind === "playlists" ? playlistDelegate
                : root.kind === "mixes" ? mixDelegate
                : root.tiles ? tileDelegate
                : root.kind === "artists" ? artistDelegate : albumDelegate
        function page(dir) {
            anim.stop();
            anim.from = contentX;
            anim.to = Math.max(originX, Math.min(originX + contentWidth - width, contentX + dir * Math.max(root.itemWidth, width - root.itemWidth)));
            anim.start();
        }
        NumberAnimation { id: anim; target: list; property: "contentX"; duration: Kirigami.Units.longDuration; easing.type: Easing.OutCubic }
    }
    Component {
        id: albumDelegate
        Item {
            id: cell
            required property var model
            width: root.itemWidth
            height: list.height
            implicitHeight: ac.implicitHeight
            AlbumCell {
                id: ac
                width: parent.width
                imageKey: cell.model.image
                overline: cell.model.date || ""
                title: cell.model.title
                subtitle: cell.model.artist || ""
                detail: cell.model.format || ""
                explicitContent: cell.model.explicit === true
                tidal: cell.model.tidal === true
                inLibrary: cell.model.inLibrary === true
                compilation: cell.model.compilation === true
                playable: true
                menuKind: "album"
                menuOid: cell.model.oid || ""
                menuKey: cell.model.key || ""
                onClicked: root.openItem(cell.model)
                onPlayClicked: root.playItem(cell.model)
            }
        }
    }
    Component {
        id: artistDelegate
        Item {
            id: cell
            required property var model
            required property int index
            readonly property var row: { cell.model.title; return root.model.get(cell.index); }
            width: root.itemWidth
            height: list.height
            implicitHeight: ac.implicitHeight
            AlbumCell {
                id: ac
                width: parent.width
                imageKey: cell.model.image
                title: cell.model.title
                subtitle: root.showsText(cell.row)
                circle: true
                menuKind: "artist"
                menuOid: cell.model.oid || ""
                onClicked: root.openItem(cell.model)
            }
        }
    }
    Component {
        id: playlistDelegate
        ServicePlaylistCard {
            required property var model
            width: root.itemWidth
            height: root.itemHeight
            service: root.service
            imageKey: model.image
            title: model.title
            menuOid: model.oid || ""
            onClicked: root.openItem(model)
            onPlayClicked: root.playItem(model)
        }
    }
    Component {
        id: mixDelegate
        ServiceMixCard {
            required property var model
            width: root.itemWidth
            imageKey: model.image
            title: model.title
            subtitle: model.subtitle || ""
            menuOid: model.oid || ""
            onClicked: root.openItem(model)
            onPlayClicked: Roon.playHome("playlist", model.oid)
        }
    }
    Component {
        id: tileDelegate
        Controls.ItemDelegate {
            id: tile
            required property var model
            width: root.itemWidth
            height: root.itemHeight
            text: model.title
            leftPadding: Kirigami.Units.largeSpacing
            rightPadding: Kirigami.Units.largeSpacing
            background: Rectangle {
                radius: Kirigami.Units.cornerRadius * 2
                color: Kirigami.Theme.highlightColor
                Rectangle {
                    anchors.fill: parent
                    radius: parent.radius
                    color: Kirigami.Theme.highlightedTextColor
                    opacity: tile.down ? 0.24 : tile.hovered ? 0.12 : 0
                }
            }
            contentItem: Controls.Label {
                text: tile.text
                color: Kirigami.Theme.highlightedTextColor
                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            onClicked: root.openGenre({ service: root.service, kind: root.kind === "moods" ? "mood" : "genre", name: model.title, path: model.path })
        }
    }

    // --- three-column tracks (9 cells) ------------------------------------------------------
    GridLayout {
        visible: root.trackBlock
        Layout.fillWidth: true
        columns: root.trackColumns
        columnSpacing: root.gap
        rowSpacing: 0
        Repeater {
            model: root.trackBlock ? root.model : null
            delegate: ServiceTrackCell {
                required property var model
                required property int index
                visible: index < 9
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                service: root.service
                imageKey: model.image
                title: model.title
                album: model.album || ""
                albumKey: model.albumKey || ""
                artist: model.artist || ""
                artistKey: model.artistKey || ""
                length: model.length || ""
                oid: model.oid || ""
                explicitContent: model.explicit === true
                tidal: model.tidal === true
                inLibrary: model.inLibrary === true
                onClicked: if (!holdConsumed && model.oid) Roon.trackAction(model.oid, "now")
            }
        }
    }

    // --- nugs Browse tab: the years grid, a group per decade and a tile per year -------------------
    ColumnLayout {
        visible: root.decades && !root.isEmpty
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing
        Repeater {
            model: root.decades ? root.model : null
            delegate: ColumnLayout {
                id: dec
                required property var model
                required property int index
                readonly property var row: { dec.model.title; return root.model.get(dec.index); }
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Heading { level: 3; text: dec.model.title }
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: dec.row.years || []
                        delegate: Controls.Button {
                            required property var modelData
                            text: String(modelData)
                            onClicked: root.openYear(Number(modelData))
                        }
                    }
                }
            }
        }
    }

    // --- grid (My TIDAL collection): every item, no MORE -------------------------------------
    Flow {
        id: grid
        visible: root.layout === "grid" && !root.isEmpty
        Layout.fillWidth: true
        spacing: root.gap
        readonly property int columns: Math.max(2, Math.floor((width + spacing) / (Kirigami.Units.gridUnit * 10 + spacing)))
        readonly property real cellWidth: Math.floor((width - (columns - 1) * spacing) / columns)
        Repeater {
            model: root.layout === "grid" ? root.model : null
            delegate: Item {
                id: gcell
                required property var model
                width: grid.cellWidth
                height: gac.implicitHeight
                AlbumCell {
                    id: gac
                    width: parent.width
                    imageKey: gcell.model.image
                    overline: gcell.model.date || ""
                    title: gcell.model.title
                    subtitle: gcell.model.artist || root.showsText(gcell.row)
                    detail: gcell.model.format || ""
                    circle: gcell.model.kind === "artist" || root.kind === "artists"
                    explicitContent: gcell.model.explicit === true
                    tidal: gcell.model.tidal === true
                    inLibrary: gcell.model.inLibrary === true
                    compilation: gcell.model.compilation === true
                    playable: gcell.model.kind !== "artist" && root.kind !== "artists"
                    menuKind: gcell.model.kind === "artist" || root.kind === "artists" ? "artist" : "album"
                    menuOid: gcell.model.oid || ""
                    menuKey: gcell.model.key || ""
                    onClicked: root.openItem(gcell.model)
                    onPlayClicked: root.playItem(gcell.model)
                }
            }
        }
    }
    // A grid shows the whole list: fetch the next page once this one is in.
    Connections {
        target: root.layout === "grid" ? root.model : null
        function onCountChanged() { if (root.model.count < root.model.total) Roon.shelfMore(root.service, root.method, root.shelfArgs); }
    }

    Controls.Label {
        visible: root.isEmpty && !root.failed && root.emptyText !== ""
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.largeSpacing
        Layout.bottomMargin: Kirigami.Units.largeSpacing
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: root.emptyText
        font.weight: Font.DemiBold
        color: Kirigami.Theme.disabledTextColor
    }
}
