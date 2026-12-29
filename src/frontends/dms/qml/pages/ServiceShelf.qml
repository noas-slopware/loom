import QtQuick
import Loom
import qs.DCommon.Common

// One section of a streaming service page (Roon's desktoptidal.broo shelves): a carousel
// with ‹ › and MORE, a three-column block of tracks with MORE, a row of genre/mood
// tiles, or (My TIDAL Collection) a grid of everything with an empty-state sentence.
Column {
    id: root
    property string service: "tidal"
    property string method
    property var shelfArgs: ({})
    property string title
    property string kind: "albums"     // albums, playlists, mixes, tracks, artists, genres, moods
    property string layout: "carousel" // carousel, grid (all items, no MORE)
    property bool hideEmpty: false     // shelves Roon leaves out when the service has nothing
    property string emptyText
    // Roon's line while the list loads (Qobuz favorites: "Roon is loading your Qobuz favorites, please wait").
    property string loadingText: ""
    // The load failure loomd reports for this shelf (modelStatus "shelf:<key>"): "Error loading content", or the
    // service's own words ("Failed to load aritists", sic).
    readonly property string shelfKey: service + "/" + method + (shelfArgs && shelfArgs.path ? "/" + shelfArgs.path : "")
    readonly property var failure: Roon.modelStatus["shelf:" + shelfKey] || null
    readonly property string failureText: failure ? (failure.text || "Error loading content") : ""
    readonly property bool loading: !!model && model.loading
    signal openYear(int year)
    property bool more: kind !== "genres" && kind !== "moods"
    readonly property var model: Roon.shelf(service, method, shelfArgs)
    readonly property bool empty: !!model && !model.loading && model.total === 0
    // Nothing to draw yet: still loading, or answered empty. The carousel shrinks to a line saying which.
    readonly property bool bare: !!model && model.count === 0 && !model.loading
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openMore(var spec)
    signal openGenre(var spec)
    signal trackMenu(string oid, Item anchor)

    spacing: Style.spacingM
    // Roon hides a shelf whose list is empty (unless it has its own empty line); a failed one says so.
    visible: root.failureText !== "" || !(root.bare && root.emptyText === "") || (!!root.model && root.model.loading && root.loadingText !== "")

    function moreSpec() { return { service: root.service, method: root.method, args: root.shelfArgs, title: root.title, kind: root.kind }; }
    function play(row) {
        if (row.kind === "playlist") Roon.playHome("playlist", row.oid);
        else if (row.kind === "album") Roon.playAlbum(row.key, "now");
    }

    // --- carousels ------------------------------------------------------------------------
    // Hidden cells with every text line filled: the carousel's row height is what a full cell needs, so a shelf
    // never leaves a band of empty space under its text (the gap to the next section stays on the scale).
    AlbumCell { id: albumProbe; visible: false; width: Ui.coverCell; overline: "2012"; title: "Title"; subtitle: "Artist"; detail: "FLAC 44/16" }
    AlbumCell { id: artistProbe; visible: false; width: Ui.coverCell; circle: true; title: "Name"; subtitle: "1 Show" }
    MixCard { id: mixProbe; visible: false; width: Ui.coverCell; title: "Mix"; subtitle: "10 tracks" }
    Carousel {
        id: shelfRow
        visible: root.layout === "carousel" && root.kind !== "tracks" && root.kind !== "years"
        width: parent.width
        title: root.title
        showMore: root.more && !!root.model && root.model.total > 0
        onMoreClicked: root.openMore(root.moreSpec())
        itemWidth: root.kind === "playlists" ? Math.floor((width - (Ui.compact ? 1 : 2) * Style.spacingL) * 100 / (Ui.compact ? 2 : 3)) / 100
                 : root.kind === "genres" || root.kind === "moods" ? 168 : Ui.coverCell
        itemHeight: root.bare ? 40
                  : root.kind === "playlists" ? Math.max(148, Math.round(itemWidth * 0.74))
                  : root.kind === "genres" || root.kind === "moods" ? 64
                  : root.kind === "mixes" ? Math.ceil(mixProbe.implicitHeight) + Style.spacingS : root.kind === "artists" ? Math.ceil(artistProbe.implicitHeight) + Style.spacingM : Math.ceil(albumProbe.implicitHeight) + Style.spacingL
        model: visible ? root.model : null
        delegate: root.kind === "playlists" ? playlistDelegate
                : root.kind === "mixes" ? mixDelegate
                : root.kind === "genres" || root.kind === "moods" ? chipDelegate
                : root.kind === "artists" ? artistDelegate : albumDelegate
        // A shelf the service answered with nothing: a line instead of a blank band (Roon's "Nothing to show").
        LineText {
            visible: root.bare && shelfRow.visible
            y: 40 + Style.spacingM + 8
            text: root.failureText !== "" ? root.failureText : root.emptyText
            color: root.failureText !== "" ? Style.error : Style.onSurfaceVariant
        }
        LineText {
            visible: !!root.model && root.model.count === 0 && root.model.loading && shelfRow.visible && root.loadingText !== ""
            y: 40 + Style.spacingM + 8
            text: root.loadingText
            color: Style.onSurfaceVariant
        }
    }
    Component {
        id: albumDelegate
        Item {
            id: cell
            required property var model
            width: shelfRow.itemWidth
            height: shelfRow.itemHeight
            AlbumCell {
                width: parent.width
                imageKey: cell.model.image
                overline: cell.model.date
                title: cell.model.title
                subtitle: cell.model.artist
                detail: cell.model.format
                explicitContent: cell.model.explicit === true
                tidal: cell.model.tidal === true
                inLibrary: cell.model.inLibrary === true
                onClicked: root.openAlbum(cell.model.key); menuKind: "album"; menuOid: cell.model.oid || ""; menuHint: ({ title: cell.model.title || "", subtitle: cell.model.artist || "", image: cell.model.image || "", albumKey: cell.model.key })
                playable: true
                onPlayClicked: Roon.playAlbum(cell.model.key, "now")
            }
        }
    }
    Component {
        id: artistDelegate
        Item {
            id: cell
            required property var model
            required property int index
            width: shelfRow.itemWidth
            height: shelfRow.itemHeight
            AlbumCell {
                width: parent.width
                imageKey: cell.model.image
                title: cell.model.title
                // nugs artists: Roon's "N Shows".
                subtitle: (root.model.get(cell.index) || {}).showsText || ""
                circle: true
                onClicked: root.openArtist(cell.model.key); menuKind: "artist"; menuOid: cell.model.oid || ""; menuHint: ({ title: cell.model.name || cell.model.title || "", image: cell.model.image || "", round: true })
            }
        }
    }
    Component {
        id: playlistDelegate
        PlaylistCard {
            required property var model
            width: shelfRow.itemWidth
            height: shelfRow.itemHeight
            imageKey: model.image
            title: model.title
            tidal: model.tidal === true
            onClicked: root.openPlaylist(model.oid); menuKind: "playlist"; menuOid: model.oid || ""; menuHint: ({ title: model.title || "", subtitle: model.subtitle || "" })
            onPlayClicked: Roon.playHome("playlist", model.oid)
        }
    }
    Component {
        id: mixDelegate
        MixCard {
            required property var model
            width: shelfRow.itemWidth
            imageKey: model.image
            title: model.title
            subtitle: model.subtitle
            onClicked: root.openPlaylist(model.oid); menuKind: "playlist"; menuOid: model.oid || ""; menuHint: ({ title: model.title || "", subtitle: model.subtitle || "" })
            onPlayClicked: Roon.playHome("playlist", model.oid)
        }
    }
    Component {
        id: chipDelegate
        GenreTile {
            required property var model
            width: shelfRow.itemWidth
            height: shelfRow.itemHeight
            text: model.title
            onClicked: root.openGenre({ service: root.service, kind: root.kind === "moods" ? "mood" : "genre", name: model.title, path: model.path })
        }
    }

    // --- nugs years grid (GetAllPerformanceYears): a decade header over a tile per year ------------
    LineText { visible: root.kind === "years" && root.title !== ""; text: root.title; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium; height: visible ? 40 : 0 }
    Repeater {
        model: root.kind === "years" ? root.model : null
        delegate: Column {
            id: dec
            required property int index
            readonly property var row: root.model.get(index) || ({})
            width: root.width
            spacing: Style.spacingS
            LineText { text: dec.row.title || ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: dec.row.years || []
                    delegate: GenreTile { required property var modelData; width: 96; height: 56; text: String(modelData); onClicked: root.openYear(Number(modelData)) }
                }
            }
        }
    }

    // --- three-column tracks (9 cells, MORE) -------------------------------------------------
    Item {
        visible: root.kind === "tracks" && root.layout === "carousel"
        width: parent.width
        height: 40
        LineText {
            anchors.verticalCenter: parent.verticalCenter
            text: root.title
            font.pixelSize: Style.fontSizeXLarge
            font.weight: Style.fontWeightMedium
        }
        LoomButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            visible: root.more && !!root.model && root.model.total > 0
            variant: "tonal"
            text: "More"
            buttonHeight: Style.buttonHeightXS
            onClicked: root.openMore(root.moreSpec())
        }
    }
    Grid {
        id: trackGrid
        visible: root.kind === "tracks" && root.layout === "carousel"
        width: parent.width
        // Roon's three columns, fewer when the page is narrow (a phone gets one) so a track line never squeezes.
        columns: width >= 720 ? 3 : width >= 480 ? 2 : 1
        columnSpacing: Style.spacingL
        rowSpacing: Style.spacingXS
        readonly property real cellWidth: (width - (columns - 1) * columnSpacing) / columns
        Repeater {
            model: trackGrid.visible ? root.model : null
            delegate: TrackCell {
                required property var model
                required property int index
                visible: index < trackGrid.columns * 3
                width: trackGrid.cellWidth
                imageKey: model.image
                title: model.title
                album: model.album
                artist: model.artist
                length: model.length
                explicitContent: model.explicit === true
                tidal: model.tidal === true
                inLibrary: model.inLibrary === true
                onClicked: Roon.trackAction(model.oid, "now")
                onOpenAlbum: if (model.albumKey) root.openAlbum(model.albumKey)
                onOpenArtist: if (model.artistKey) root.openArtist(model.artistKey)
                onMenuRequested: anchor => root.trackMenu(model.oid, anchor)
                menuKind: "track"
                menuOid: model.oid
                menuHint: ({ title: model.title, subtitle: model.artist, image: model.image })
            }
        }
    }

    // --- grids (My TIDAL Collection): every item, no MORE ------------------------------------
    LineText {
        visible: root.layout === "grid"
        text: root.title
        font.pixelSize: Style.fontSizeXLarge
        font.weight: Style.fontWeightMedium
        height: 40
    }
    Flow {
        id: grid
        visible: root.layout === "grid" && !root.empty
        width: parent.width
        spacing: Style.spacingL
        readonly property int columns: Math.max(Ui.compact ? 2 : 1, Math.floor((width + spacing) / (Ui.coverCell + spacing)))
        readonly property real cellWidth: (width - (columns - 1) * spacing) / columns
        Repeater {
            model: grid.visible ? root.model : null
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
                    subtitle: gcell.model.artist || ""
                    detail: gcell.model.format || ""
                    circle: gcell.model.kind === "artist"
                    explicitContent: gcell.model.explicit === true
                    tidal: gcell.model.tidal === true
                    inLibrary: gcell.model.inLibrary === true
                    onClicked: gcell.model.kind === "artist" ? root.openArtist(gcell.model.key) : root.openAlbum(gcell.model.key)
                    menuKind: gcell.model.kind === "artist" ? "artist" : "album"
                    menuOid: gcell.model.oid || ""
                    menuHint: gcell.model.kind === "artist" ? ({ title: gcell.model.title || "", image: gcell.model.image || "", round: true })
                                                            : ({ title: gcell.model.title || "", subtitle: gcell.model.artist || "", image: gcell.model.image || "", albumKey: gcell.model.key })
                    playable: gcell.model.kind !== "artist"
                    onPlayClicked: Roon.playAlbum(gcell.model.key, "now")
                }
            }
        }
    }
    // Grids show the whole list: fetch the next page once this one is in.
    Connections {
        target: root.layout === "grid" ? root.model : null
        function onCountChanged() { if (root.model.count < root.model.total) Roon.shelfMore(root.service, root.method, root.shelfArgs); }
    }
    LineText {
        visible: (root.empty && root.emptyText !== "") || (root.layout === "grid" && root.failureText !== "")
        width: parent.width
        height: 96
        horizontalAlignment: Text.AlignHCenter
        text: root.failureText !== "" ? root.failureText : root.emptyText
        font.weight: Style.fontWeightMedium
        color: Style.onSurfaceVariant
    }
}
