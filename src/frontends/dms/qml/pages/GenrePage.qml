import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Genre page, Roon's sections (genre_browser): 16:7 genre photo with the name, "Subgenre of"
// link and Play; the description (expandable); Albums / Artists in your library (MORE opens the
// full grids); New releases for fans of <genre>; Recommended albums and artists; Subgenres.
// Laid out the DMS/M3E way: hero card, carousels, photo tiles.
DFlickable {
    id: root
    property string name
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openGenre(string name)
    signal showAlbums(string name)
    signal showArtists(string name)
    signal openWork(string key)
    signal openMore(string title, var rows)
    readonly property var genre: Roon.genre.name === name ? Roon.genre : ({ name: name, loading: true })
    readonly property real margin: Style.spacingXL
    property bool descriptionOpen: false
    readonly property var subOrder: Roon.subgenreOrder
    readonly property var sortedSubgenres: (genre.subgenres || []).slice().sort((a, b) => {
        const d = subOrder.order === "name" ? a.name.localeCompare(b.name) : (a.albums - b.albums) || a.name.localeCompare(b.name);
        return subOrder.ascending ? d : -d;
    })

    // Albums / Artists in your library: the same library queries as the MORE grids (Genre.SamplePerformers
    // mixes in artists the library doesn't have; House: 7 samples, 1 library artist).
    readonly property var libraryAlbums: Roon.library("genreAlbums")
    readonly property var libraryArtists: Roon.library("genreArtists")
    function load() {
        Roon.openGenre(name);
        Roon.loadGenreAlbums(name);
        Roon.loadGenreArtists(name);
    }
    // One load per shown genre: on creation, then when the same page switches genre.
    property bool shown: false
    onNameChanged: if (shown) { descriptionOpen = false; contentY = 0; load(); }
    Component.onCompleted: { shown = true; load(); }
    // Opened before the Core link was up (startup, reconnect): the Core couldn't be asked yet.
    readonly property bool linked: Roon.internalLink === "connected"
    onLinkedChanged: if (shown && linked) load()

    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingXL

        Rectangle {
            id: hero
            width: parent.width
            readonly property bool photo: !!root.genre.image
            height: photo ? Math.min(width * 7 / 16, 440) : heroText.height
            radius: Style.cornerRadiusXL
            color: "transparent"
            clip: photo

            CoverArt {
                visible: hero.photo
                anchors.fill: parent
                radius: hero.radius
                aspect: "16by7"
                requestSize: 2048
                imageKey: root.genre.image || ""
                placeholderIcon: "category"
            }
            Rectangle {
                visible: hero.photo
                anchors.fill: parent
                radius: hero.radius
                gradient: Gradient {
                    GradientStop { position: 0.3; color: "transparent" }
                    GradientStop { position: 1.0; color: Style.withAlpha("#000000", 0.66) }
                }
            }
            Column {
                id: heroText
                readonly property color fg: hero.photo ? "#ffffff" : Style.onSurface
                readonly property color fgDim: hero.photo ? Style.withAlpha("#ffffff", 0.82) : Style.onSurfaceVariant
                x: hero.photo ? Style.spacingXL : 0
                width: parent.width - x * 2
                y: hero.photo ? hero.height - height - Style.spacingL : 0
                spacing: Style.spacingS
                // Roon: "Subgenre of <parent>" above the name, a link to the parent genre.
                Row {
                    visible: !!root.genre.parent
                    spacing: Style.spacingXS
                    LineText { text: "Subgenre of"; color: heroText.fgDim }
                    LinkText {
                        text: root.genre.parent || ""
                        font.weight: Style.fontWeightMedium
                        color: heroText.fg
                        onActivated: root.openGenre(root.genre.parent)
                    }
                }
                LineText {
                    width: parent.width
                    text: root.name
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: hero.photo && !Ui.compact ? Style.fontSizeDisplayLarge : Ui.titleSize
                    color: heroText.fg
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                LineText {
                    visible: text !== ""
                    text: root.genre.loading || root.genre.missing ? ""
                        : [root.genre.albumCount ? root.genre.albumCount + (root.genre.albumCount === 1 ? " album" : " albums") : "",
                           root.genre.artistCount ? root.genre.artistCount + (root.genre.artistCount === 1 ? " artist" : " artists") : ""]
                              .filter(s => s).join(" · ")
                    color: heroText.fgDim
                }
                // Roon's Play now ▾ for a genre: play_genres only varies seed/library limits
                // (PlaySwim), so the options are Shuffle and Start radio. Then ⋯ (Add to tag, Edit...).
                // Shown once the Core has answered for this genre: nothing to play before that.
                Row {
                    visible: root.linked && !root.genre.loading && !root.genre.missing
                    spacing: Style.spacingS
                    LoomSplitButton {
                        objectName: "genrePlay"
                        text: "Play now"
                        iconName: "play_arrow"
                        menuItems: [
                            { text: "Shuffle", icon: "shuffle", action: "shuffle" },
                            { text: "Start radio", icon: "radio", action: "radio" }
                        ]
                        onClicked: Roon.playGenre(root.name, "now")
                        onMenuTriggered: a => Roon.playGenre(root.name, a)
                    }
                    LoomIconButton {
                        id: genreMore
                        objectName: "genreMore"
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "more_horiz"
                        variant: "tonal"
                        tooltipText: "More"
                        onClicked: Ui.itemMenu("genre", root.genre.oid || "", genreMore, { context: "grid", play: false, title: root.name })
                    }
                }
            }
        }

        // Description: clamped to three lines, ⌄ opens the rest (genre_browser.toggle_description).
        Rectangle {
            visible: !!root.genre.description
            width: parent.width
            height: descCol.height + Style.spacingL * 2
            radius: Style.cornerRadiusXL
            color: Style.hostChipSurface
            Column {
                id: descCol
                x: Style.spacingL; y: Style.spacingL
                width: parent.width - Style.spacingL * 2
                spacing: Style.spacingXS
                LineText {
                    id: desc
                    width: parent.width
                    text: root.genre.description || ""
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    maximumLineCount: root.descriptionOpen ? 1000 : 3
                    elide: Text.ElideRight
                    font.pixelSize: Style.fontSizeLarge
                    lineHeight: 1.35
                }
                LoomIconButton {
                    visible: desc.truncated || root.descriptionOpen
                    iconName: root.descriptionOpen ? "expand_less" : "expand_more"
                    tooltipText: root.descriptionOpen ? "Show less" : "Show more"
                    onClicked: root.descriptionOpen = !root.descriptionOpen
                }
            }
        }

        component MoreButton: LoomButton {
            variant: "text"
            text: "More"
            iconName: "chevron_right"
            iconTrailing: true
            buttonHeight: Style.buttonHeightXS
        }
        component PeopleShelf: Carousel {
            property var rows: []
            width: parent ? parent.width : 0
            visible: rows.length > 0
            itemWidth: 160
            itemHeight: 160 + 60
            model: rows
            delegate: Item {
                required property var modelData
                width: 160; height: 160 + 60
                AlbumCell {
                    width: parent.width
                    circle: true
                    imageKey: modelData.image || ""
                    title: modelData.title || modelData.name || ""
                    subtitle: modelData.subtitle || ""
                    onClicked: root.openArtist(modelData.key); menuKind: "artist"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.name || modelData.title || "", image: modelData.image || "", round: true })
                }
            }
        }
        // Release cards like Home's New releases: artist (serif), title, date, cover.
        component ReleaseShelf: Carousel {
            id: rs
            property var rows: []
            width: parent ? parent.width : 0
            visible: rows.length > 0
            itemWidth: 360
            itemHeight: 168
            model: rows
            delegate: Rectangle {
                id: card
                required property var modelData
                width: 360
                height: 168
                radius: Style.cornerRadiusL
                color: Style.hostChipSurface
                CoverArt {
                    id: cardCover
                    anchors.right: parent.right
                    anchors.rightMargin: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    width: 128; height: 128
                    imageKey: card.modelData.image || ""
                    radius: Style.cornerRadiusM
                }
                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: Style.spacingL
                    anchors.right: cardCover.left
                    anchors.rightMargin: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    LineText { width: parent.width; text: card.modelData.artist || ""; font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text); font.pixelSize: Style.fontSizeXLarge; renderType: Text.QtRendering }
                    LineText { width: parent.width; text: card.modelData.title || ""; font.pixelSize: Style.fontSizeLarge }
                    LineText { width: parent.width; text: card.modelData.date || ""; color: Style.onSurfaceVariant }
                    // Roon's source badge (TIDAL / Qobuz) on streaming releases.
                    Rectangle {
                        visible: card.modelData.source === "tidal" || card.modelData.source === "qobuz"
                        width: badge.implicitWidth + Style.spacingS * 2
                        height: badge.implicitHeight + 4
                        radius: height / 2
                        color: Style.secondaryContainer
                        LineText {
                            id: badge
                            anchors.centerIn: parent
                            text: card.modelData.source === "qobuz" ? "Qobuz" : "TIDAL"
                            font.pixelSize: Style.fontSizeSmall
                            font.weight: Style.fontWeightMedium
                            color: Style.onSecondaryContainer
                        }
                    }
                    LineText {
                        width: parent.width
                        visible: !!card.modelData.review
                        text: card.modelData.review || ""
                        color: Style.onSurfaceVariant
                        font.pixelSize: Style.fontSizeSmall
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                    }
                }
                StateLayer { id: ca; cornerRadius: card.radius; anchors.fill: parent; onClicked: root.openAlbum(card.modelData.key) }
            }
        }

        // The two library tiles (genre_library): the album Focus and the artist Focus for this genre, in the browsers.
        Grid {
            width: parent.width
            columns: Ui.compact ? 1 : 2
            spacing: Style.spacingM
            visible: !root.genre.loading
            Repeater {
                model: [{ page: "albums", icon: "album", text: "Albums in your library", n: root.genre.albumCount || 0 },
                        { page: "artists", icon: "person", text: "Artists in your library", n: root.genre.artistCount || 0 }]
                delegate: ListRow {
                    id: tile
                    required property var modelData
                    width: Ui.compact ? parent.width : (parent.width - Style.spacingM) / 2
                    height: 72
                    first: true; last: true
                    restColor: Style.secondaryContainer
                    onClicked: {
                        const f = [{ column: "genres", id: root.name, text: root.name, exclude: false }];
                        if (tile.modelData.page === "albums") Roon.setAlbumsView(Object.assign({}, Roon.albumsView, { focus: f }));
                        else Roon.setBrowserView("artists", Object.assign({}, (Roon.browserViews || ({})).artists || ({}), { focus: f }));
                        Window.window.navigate(tile.modelData.page, {});
                    }
                    DIcon { id: tIcon; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: tile.modelData.icon; color: Style.onSecondaryContainer }
                    Column {
                        anchors.left: tIcon.right; anchors.leftMargin: Style.spacingM
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: tile.modelData.text; font.weight: Style.fontWeightMedium; color: Style.onSecondaryContainer }
                        LineText { visible: tile.modelData.n > 0; width: parent.width; text: Ui.countOf(tile.modelData.n, tile.modelData.page); color: Style.onSecondaryContainer }
                    }
                }
            }
        }
        Carousel {
            width: parent.width
            visible: root.libraryAlbums.count > 0
            title: "Albums in your library"
            headerExtra: MoreButton { onClicked: root.showAlbums(root.name) }
            itemWidth: Ui.coverCell
            itemHeight: Ui.coverCell + 72
            model: root.libraryAlbums
            delegate: Item {
                id: la
                required property string key
                required property string title
                required property string artist
                required property string image
                required property string format
                required property var model
                width: Ui.coverCell; height: Ui.coverCell + 72
                AlbumCell { width: parent.width; imageKey: la.image; row: la.model; rating: typeof la.model.rating === "number" ? la.model.rating : -1; isPick: !!la.model.isPick; title: la.title; subtitle: la.artist; detail: la.format; onClicked: root.openAlbum(la.key); menuKind: "album"; menuOid: la.model.oid || ""; menuHint: ({ title: la.title, subtitle: la.artist, image: la.image, albumKey: la.key }); playable: true; onPlayClicked: Roon.playAlbum(la.key, "now") }
            }
        }
        Carousel {
            width: parent.width
            visible: root.libraryArtists.count > 0
            title: "Artists in your library"
            headerExtra: MoreButton { onClicked: root.showArtists(root.name) }
            itemWidth: 160
            itemHeight: 160 + 60
            model: root.libraryArtists
            delegate: Item {
                id: lp
                required property string key
                required property string name
                required property string image
                required property var model
                width: 160; height: 160 + 60
                AlbumCell { width: parent.width; circle: true; imageKey: lp.image; title: lp.name; onClicked: root.openArtist(lp.key); menuKind: "artist"; menuOid: lp.model.oid || ""; menuHint: ({ title: lp.name, image: lp.image, round: true }) }
            }
        }
        PeopleShelf { title: "Composers"; rows: root.genre.topComposers || [] }
        Repeater {
            model: root.genre.worksByForm || []
            delegate: Carousel {
                id: forms
                required property var modelData
                width: parent ? parent.width : 0
                visible: (modelData.works || []).length > 0
                title: modelData.title || "Notable compositions"
                showMore: true
                onMoreClicked: root.openMore(forms.modelData.title || "Notable compositions", (forms.modelData.works || []).map(w => Object.assign({ kind: "work" }, w)))
                itemWidth: 280
                itemHeight: 132
                model: modelData.works || []
                delegate: WorkCard {
                    required property var modelData
                    width: 280
                    work: modelData
                    onClicked: root.openWork(modelData.key)
                    menuKind: modelData.oid ? "work" : ""
                    menuOid: modelData.oid || ""
                    menuHint: ({ title: modelData.title || "", subtitle: modelData.subtitle || "" })
                }
            }
        }
        ReleaseShelf { title: "New releases for fans of " + root.name; rows: root.genre.newReleases || [] }
        ReleaseShelf { title: "Recommended albums"; rows: root.genre.recommended || [] }
        PeopleShelf { title: "Recommended artists"; rows: root.genre.recommendedArtists || [] }

        Column {
            visible: (root.genre.stations || []).length > 0
            width: parent.width
            spacing: Style.spacingM
            LineText { text: "Popular stations"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
            Flow {
                width: parent.width
                spacing: Style.spacingM
                Repeater {
                    model: root.genre.stations || []
                    delegate: ListRow {
                        required property var modelData
                        width: 320
                        height: 88
                        first: true
                        last: true
                        onClicked: Roon.activateRow(modelData)
                        CoverArt { id: gsc; width: 64; height: 64; anchors.verticalCenter: parent.verticalCenter; imageKey: modelData.image || ""; radius: Style.cornerRadiusM; placeholderIcon: "radio"; requestSize: 128 }
                        Column {
                            anchors.left: gsc.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; text: modelData.title; font.weight: Style.fontWeightMedium }
                            LineText { width: parent.width; text: modelData.subtitle || ""; color: Style.onSurfaceVariant }
                        }
                    }
                }
            }
        }

        // Subgenres the library has albums in: photo tiles that open the subgenre, in Roon's
        // genre_browser.sort order (Number of albums | Genre name, either direction; remembered).
        Column {
            visible: (root.genre.subgenres || []).length > 0
            width: parent.width
            spacing: Style.spacingM
            Item {
                width: parent.width
                height: sortButton.height
                LineText { anchors.verticalCenter: parent.verticalCenter; text: "Subgenres"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
                LoomButton {
                    id: sortButton
                    objectName: "subgenreSort"
                    anchors.right: parent.right
                    variant: "text"
                    buttonHeight: Style.buttonHeightXS
                    text: (root.subOrder.order === "name" ? "By genre name" : "By number of albums")
                    iconName: root.subOrder.ascending ? "arrow_upward" : "arrow_downward"
                    iconTrailing: true
                    onClicked: {
                        const p = sortButton.mapToItem(root, 0, sortButton.height + Style.spacingXS);
                        sortMenu.x = Math.min(p.x, root.width - sortMenu.implicitWidth - Style.spacingS);
                        sortMenu.y = p.y;
                        sortMenu.open();
                    }
                }
                // Picking the current order again flips its direction (Roon's arrow).
                ActionMenu {
                    id: sortMenu
                    parent: root
                    // The current order shows its direction; the other one a neutral sort icon.
                    readonly property string arrow: root.subOrder.ascending ? "arrow_upward" : "arrow_downward"
                    items: [
                        { text: "Number of albums", icon: root.subOrder.order === "albums" ? arrow : "sort", action: "albums" },
                        { text: "Genre name", icon: root.subOrder.order === "name" ? arrow : "sort", action: "name" }
                    ]
                    onTriggered: action => Roon.setSubgenreOrder(action, action === root.subOrder.order ? !root.subOrder.ascending : action === "name")
                }
            }
            Flow {
                id: tiles
                width: parent.width
                spacing: Style.spacingL
                readonly property int columns: Math.max(2, Math.floor((width + spacing) / (280 + spacing)))
                readonly property real tileWidth: (width - spacing * (columns - 1)) / columns
                Repeater {
                    model: root.sortedSubgenres
                    delegate: Rectangle {
                        id: tile
                        required property var modelData
                        width: tiles.tileWidth
                        height: width * 7 / 16
                        radius: Style.cornerRadiusL
                        color: Style.chipSurfaceNested
                        clip: true
                        CoverArt {
                            anchors.fill: parent
                            radius: tile.radius
                            aspect: "16by7"
                            requestSize: 600
                            imageKey: tile.modelData.image || ""
                            placeholderIcon: "category"
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: tile.radius
                            gradient: Gradient {
                                GradientStop { position: 0.25; color: "transparent" }
                                GradientStop { position: 1.0; color: Style.withAlpha("#000000", 0.66) }
                            }
                        }
                        Column {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: Style.spacingM
                            LineText {
                                width: parent.width
                                text: tile.modelData.name
                                font.family: Ui.displayFamily(text)
                                font.weight: Ui.displayWeight(text)
                                font.pixelSize: Style.fontSizeXLarge
                                renderType: Text.QtRendering
                                color: "#ffffff"
                            }
                            LineText {
                                text: tile.modelData.albums + (tile.modelData.albums === 1 ? " album" : " albums")
                                font.pixelSize: Style.fontSizeSmall
                                color: Style.withAlpha("#ffffff", 0.82)
                            }
                        }
                        StateLayer { id: ta; cornerRadius: tile.radius; anchors.fill: parent; onClicked: { if (!tctx.consumeClick()) root.openGenre(tile.modelData.name); } }
                        // Right-click / long-press: the subgenre's own menu, by its object id.
                        ContextTap { id: tctx; onRequested: (x, y) => { if (tile.modelData.oid) Ui.contextMenu("genre", String(tile.modelData.oid), tile, x, y, { context: "grid", play: false, title: tile.modelData.name }); } }
                    }
                }
            }
        }

        LineText {
            visible: !!root.genre.missing
            width: parent.width
            wrapMode: Text.WordWrap
            text: "The genre \"" + root.name + "\" was not found in your library."
            color: Style.onSurfaceVariant
        }
        LineText {
            visible: !!root.genre.missing
            width: parent.width
            wrapMode: Text.WordWrap
            text: "It may have existed in the past, but your library no longer has any " + root.name + "."
            color: Style.onSurfaceVariant
        }
    }

}
