import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Genre page, Roon's (genre_browser): a 16:7 photo with "Subgenre of <parent>", the name and the
// counts; Play now split (Shuffle, Start radio) and ⋮ (Add to tag, Edit...); the description; Albums /
// Artists in your library (MORE opens the full grids); New releases for fans of <genre>; Recommended
// albums and artists; Subgenres as photo tiles with their own sort.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string genreName: ""
    readonly property string name: genreName !== "" ? genreName : (navArgs && navArgs.name ? String(navArgs.name) : "")

    // Roon.genre is one global: it is this page's once its name is ours.
    readonly property var g: Roon.genre && Roon.genre.name === name ? Roon.genre : ({ name: name, loading: true })
    readonly property bool ready: !g.loading && !g.missing
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property bool photo: !!g.image
    readonly property var libraryAlbums: Roon.library("genreAlbums")
    readonly property var libraryArtists: Roon.library("genreArtists")
    readonly property var subOrder: Roon.subgenreOrder || ({ order: "albums", ascending: false })
    readonly property var sortedSubgenres: (g.subgenres || []).slice().sort((a, b) => {
        const d = subOrder.order === "name" ? a.name.localeCompare(b.name) : (a.albums - b.albums) || a.name.localeCompare(b.name);
        return subOrder.ascending ? d : -d;
    })
    readonly property string counts: g.loading || g.missing ? ""
        : [g.albumCount ? Ui.plural(g.albumCount, "album") : "", g.artistCount ? Ui.plural(g.artistCount, "artist") : ""].filter(s => s).join(" · ")

    title: name || "Genre"

    property string asked: ""
    function load() {
        if (name === "")
            return;
        asked = name;
        Roon.openGenre(name);
        Roon.loadGenreAlbums(name);
        Roon.loadGenreArtists(name);
    }
    function reload() { load(); }
    // Roon's genre_browser_page_up / _page_down: one page of the scroll.
    function pageBy(dir) {
        const f = page.flickable;
        if (f)
            f.contentY = Math.max(0, Math.min(Math.max(0, f.contentHeight - f.height), f.contentY + dir * f.height * 0.9));
    }
    function sync() { if (name !== "" && name !== asked) load(); }
    Component.onCompleted: sync()
    onGenreNameChanged: sync()
    onNavArgsChanged: sync()
    // Opened before the Core link was up (startup, reconnect): ask again once it is.
    readonly property bool linked: Roon.internalLink === "connected"
    onLinkedChanged: if (linked) load()

    component HeroTexts: ColumnLayout {
        property color fg: Kirigami.Theme.textColor
        property color fgDim: Kirigami.Theme.disabledTextColor
        spacing: Kirigami.Units.smallSpacing
        RowLayout {
            Layout.fillWidth: true
            visible: !!page.g.parent
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Subgenre of"; color: parent.parent.fgDim }
            LinkText {
                Layout.fillWidth: true
                text: page.g.parent || ""
                href: page.g.parent ? Router.href("genre", page.g.parent) : ""
                baseColor: parent.parent.fg
                font.weight: Font.DemiBold
            }
        }
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 1
            text: page.name
            color: parent.fg
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: page.counts
            color: parent.fgDim
            elide: Text.ElideRight
        }
    }

    ColumnLayout {
        spacing: Ui.blockGap

        // ------------------------------------------------------------ hero
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(width * 7 / 16, Kirigami.Units.gridUnit * 20)
            visible: page.photo
            CoverImage {
                anchors.fill: parent
                imageKey: page.g.image || ""
                aspect: "16by7"
                requestSize: 1600
                radius: Kirigami.Units.cornerRadius * 2
                fallbackIcon: "view-list-details"
            }
            Rectangle {
                anchors.fill: parent
                radius: Kirigami.Units.cornerRadius * 2
                gradient: Gradient {
                    GradientStop { position: 0.3; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.7) }
                }
            }
            HeroTexts {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: Kirigami.Units.largeSpacing * 1.5
                fg: "white"
                fgDim: Qt.rgba(1, 1, 1, 0.82)
            }
        }
        HeroTexts {
            Layout.fillWidth: true
            visible: !page.photo
        }

        Flow {
            Layout.fillWidth: true
            visible: page.ready
            spacing: Kirigami.Units.smallSpacing
            PlaySplitButton {
                kind: "genre"
                onPlay: how => Roon.playGenre(page.name, how)
            }
            Controls.ToolButton {
                id: moreButton
                icon.name: "overflow-menu"
                text: "More"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Router.window.openContextMenu("genre", page.g.oid || "", { header: true, title: page.name })
            }
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !!page.g.loading
            running: visible
        }
        // genrebrowser_empty_not_found: both of Roon's lines.
        EmptyState {
            Layout.fillWidth: true
            visible: !!page.g.missing
            iconName: "view-list-details"
            text: "The genre \"" + page.name + "\" was not found in your library."
            hint: "It may have existed in the past, but your library no longer has any " + page.name + "."
        }

        // The description clamps long text with a chevron toggle (genre_browser_toggle_description).
        ColumnLayout {
            id: descBox
            property bool open: false
            Layout.fillWidth: true
            visible: !!page.g.description
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                id: descText
                Layout.fillWidth: true
                text: page.g.description || ""
                wrapMode: Text.Wrap
                maximumLineCount: descBox.open ? 1000 : 3
                elide: Text.ElideRight
            }
            Controls.ToolButton {
                visible: descBox.open || descText.truncated
                icon.name: descBox.open ? "arrow-up" : "arrow-down"
                text: descBox.open ? "Show less" : "Show more"
                onClicked: descBox.open = !descBox.open
            }
        }

        // The two library tiles (genre_library): the album Focus and the artist Focus for this genre.
        RowLayout {
            Layout.fillWidth: true
            visible: page.ready
            spacing: Kirigami.Units.largeSpacing
            Controls.Button {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                icon.name: "media-optical-audio"
                text: "Albums in your library" + (page.g.albumCount ? " (" + page.g.albumCount + ")" : "")
                onClicked: {
                    const v = Object.assign({}, Roon.albumsView, { focus: [{ column: "genres", id: page.name, text: page.name, exclude: false }] });
                    Roon.setAlbumsView(v);
                    Router.window.showPage("albums");
                }
            }
            Controls.Button {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                icon.name: "view-media-artist"
                text: "Artists in your library" + (page.g.artistCount ? " (" + page.g.artistCount + ")" : "")
                onClicked: {
                    const cur = (Roon.browserViews || ({})).artists || ({});
                    Roon.setBrowserView("artists", Object.assign({}, cur, { focus: [{ column: "genres", id: page.name, text: page.name, exclude: false }] }));
                    Router.window.showPage("artists");
                }
            }
        }

        // Top composers (genre_composers) and the notable compositions per form (genre_compositions).
        PeopleCarousel {
            Layout.fillWidth: true
            visible: page.ready && (page.g.topComposers || []).length > 0
            title: "Top composers"
            rows: page.g.topComposers || []
        }
        Repeater {
            model: page.ready ? (page.g.worksByForm || []) : []
            delegate: ColumnLayout {
                id: formBlock
                required property var modelData
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                property bool all: false
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 3; text: formBlock.modelData.title || "Notable compositions"; elide: Text.ElideRight }
                    // Roon's "view all" of the form's works (GMS_go_viewall:work) and the genre browser's page up / page down.
                    Controls.ToolButton {
                        visible: (formBlock.modelData.works || []).length > 8
                        text: formBlock.all ? "Show fewer" : "View all"
                        onClicked: formBlock.all = !formBlock.all
                    }
                    Controls.ToolButton {
                        icon.name: "go-up"; text: "Page up"; display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
                        onClicked: page.pageBy(-1)
                    }
                    Controls.ToolButton {
                        icon.name: "go-down"; text: "Page down"; display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered; Controls.ToolTip.text: text
                        onClicked: page.pageBy(1)
                    }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: formBlock.all ? (formBlock.modelData.works || []) : (formBlock.modelData.works || []).slice(0, 8)
                        delegate: CompositionCard {
                            required property var modelData
                            width: Math.min(Kirigami.Units.gridUnit * 16, formBlock.width)
                            work: ({ key: modelData.key, oid: modelData.oid, title: modelData.title, composed: modelData.subtitle || modelData.composed || "" })
                        }
                    }
                }
            }
        }

        // ------------------------------------------------------------ library
        Shelf {
            id: albumsShelf
            Layout.fillWidth: true
            title: "Albums in your library"
            visible: page.ready && count > 0
            showMore: true
            model: page.libraryAlbums
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 4.5
            onMore: Router.window.openGenreItems(page.name, "albums")
            delegate: Item {
                id: albumItem
                required property string key
                required property string title
                required property string artist
                required property string image
                required property string format
                required property string oid
                required property var rating
                required property var isPick
                width: albumsShelf.itemWidth
                height: albumsShelf.itemHeight
                AlbumCell {
                    anchors.fill: parent
                    imageKey: albumItem.image
                    title: albumItem.title
                    subtitle: albumItem.artist
                    detail: albumItem.format
                    rating: albumItem.rating === undefined || albumItem.rating === null ? -1 : albumItem.rating
                    ratingMine: albumItem.ratingMine !== false
                    isPick: !!albumItem.isPick
                    playable: true
                    menuKind: "album"
                    menuOid: albumItem.oid
                    menuKey: albumItem.key
                    onClicked: Router.go("album", albumItem.key)
                    onPlayClicked: Roon.playAlbum(albumItem.key, "now")
                }
            }
        }
        Shelf {
            id: artistsShelf
            Layout.fillWidth: true
            title: "Artists in your library"
            visible: page.ready && count > 0
            showMore: true
            model: page.libraryArtists
            itemWidth: Kirigami.Units.gridUnit * 8
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 2.6
            onMore: Router.window.openGenreItems(page.name, "artists")
            delegate: Item {
                id: artistItem
                required property string key
                required property string name
                required property string image
                required property string oid
                width: artistsShelf.itemWidth
                height: artistsShelf.itemHeight
                AlbumCell {
                    anchors.fill: parent
                    circle: true
                    imageKey: artistItem.image
                    title: artistItem.name
                    menuKind: "artist"
                    menuOid: artistItem.oid
                    onClicked: Router.go("artist", artistItem.key)
                }
            }
        }

        // ------------------------------------------------------------ recommendations
        Shelf {
            id: newShelf
            Layout.fillWidth: true
            title: "New releases for fans of " + page.name
            visible: count > 0
            itemWidth: Math.min(Kirigami.Units.gridUnit * 24, Math.max(Kirigami.Units.gridUnit * 18, page.width - Kirigami.Units.gridUnit * 4))
            itemHeight: Kirigami.Units.gridUnit * 9.5
            model: page.g.newReleases || []
            delegate: GenreReleaseCard {
                required property var modelData
                width: newShelf.itemWidth
                height: newShelf.itemHeight
                release: modelData
                dismissList: "GenreNewReleases"
            }
        }
        Rectangle {
            id: panel
            Layout.fillWidth: true
            visible: (page.g.recommended || []).length > 0 || (page.g.recommendedArtists || []).length > 0
            implicitHeight: panelCol.implicitHeight + Kirigami.Units.largeSpacing * 2
            radius: Kirigami.Units.cornerRadius * 2
            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.09)
            ColumnLayout {
                id: panelCol
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing
                spacing: Kirigami.Units.largeSpacing * 1.5
                Shelf {
                    id: recShelf
                    Layout.fillWidth: true
                    title: "Recommended albums"
                    visible: count > 0
                    itemWidth: Math.min(Kirigami.Units.gridUnit * 24, Math.max(Kirigami.Units.gridUnit * 18, page.width - Kirigami.Units.gridUnit * 6))
                    itemHeight: Kirigami.Units.gridUnit * 9.5
                    model: page.g.recommended || []
                    delegate: GenreReleaseCard {
                        required property var modelData
                        width: recShelf.itemWidth
                        height: recShelf.itemHeight
                        release: modelData
                    }
                }
                PeopleCarousel {
                    Layout.fillWidth: true
                    title: "Recommended artists"
                    rows: page.g.recommendedArtists || []
                }
            }
        }

        // ------------------------------------------------------------ stations
        ColumnLayout {
            Layout.fillWidth: true
            visible: (page.g.stations || []).length > 0
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 2
                text: "Popular stations"
                elide: Text.ElideRight
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: page.g.stations || []
                    delegate: Controls.ItemDelegate {
                        id: gst
                        required property var modelData
                        width: page.narrow ? parent.width : Math.min(Kirigami.Units.gridUnit * 18, (parent.width - Kirigami.Units.largeSpacing * 2) / 3)
                        padding: Kirigami.Units.smallSpacing * 1.5
                        background: Rectangle {
                            radius: Kirigami.Units.cornerRadius * 2
                            color: gst.hovered || gst.visualFocus
                                   ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
                                   : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
                        }
                        onClicked: Roon.activateRow(modelData)
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            CoverImage {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
                                Layout.preferredHeight: Layout.preferredWidth
                                imageKey: gst.modelData.image || ""
                                requestSize: 160
                                fallbackIcon: "radio"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label { Layout.fillWidth: true; text: gst.modelData.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: [gst.modelData.subtitle, gst.modelData.detail].filter(s => !!s).join(", ")
                                    elide: Text.ElideRight
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                        }
                    }
                }
            }
        }

        // ------------------------------------------------------------ subgenres
        ColumnLayout {
            Layout.fillWidth: true
            visible: (page.g.subgenres || []).length > 0
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 2
                    text: "Subgenres"
                    elide: Text.ElideRight
                }
                OptionsMenuButton {
                    text: "By " + (page.subOrder.order === "name" ? "genre name" : "number of albums")
                    showDirection: true
                    ascending: !!page.subOrder.ascending
                    sections: [{ id: "sort", title: "SORT BY", options: [
                        { text: "Number of albums", value: "albums", selected: page.subOrder.order !== "name", ascending: page.subOrder.order !== "name" ? !!page.subOrder.ascending : undefined },
                        { text: "Genre name", value: "name", selected: page.subOrder.order === "name", ascending: page.subOrder.order === "name" ? !!page.subOrder.ascending : undefined }] }]
                    onChosen: (section, value) => Roon.setSubgenreOrder(value, value === page.subOrder.order ? !page.subOrder.ascending : value === "name")
                }
            }
            Flow {
                id: tiles
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                readonly property int columns: Math.max(2, Math.floor((width + spacing) / (Kirigami.Units.gridUnit * 14 + spacing)))
                readonly property real tileWidth: Math.floor((width - spacing * (columns - 1)) / columns)
                Repeater {
                    model: page.sortedSubgenres
                    delegate: Controls.ItemDelegate {
                        id: tile
                        required property var modelData
                        width: tiles.tileWidth
                        height: Math.round(width * 7 / 16)
                        padding: 0
                        onPressed: tileMenu.consumed = false
                        onClicked: if (!tileMenu.consumed) Router.go("genre", modelData.name)
                        ContextTrigger {
                            id: tileMenu
                            menuKind: "genre"
                            menuOid: tile.modelData.oid || ""
                            menuHint: ({ title: tile.modelData.name || "", image: tile.modelData.image || "" })
                        }
                        contentItem: Item {
                            CoverImage {
                                anchors.fill: parent
                                imageKey: tile.modelData.image || ""
                                aspect: "16by7"
                                requestSize: 600
                                radius: Kirigami.Units.cornerRadius * 1.5
                                fallbackIcon: "view-list-details"
                            }
                            Rectangle {
                                anchors.fill: parent
                                radius: Kirigami.Units.cornerRadius * 1.5
                                gradient: Gradient {
                                    GradientStop { position: 0.3; color: "transparent" }
                                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.7) }
                                }
                            }
                            ColumnLayout {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.margins: Kirigami.Units.smallSpacing * 2
                                spacing: 0
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: tile.modelData.name
                                    color: "white"
                                    font.weight: Font.DemiBold
                                    elide: Text.ElideRight
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: Ui.plural(tile.modelData.albums || 0, "album")
                                    color: Qt.rgba(1, 1, 1, 0.82)
                                    font: Ui.smallFont
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
