import QtQuick
import QtQuick.Controls.Basic
import Loom

// Composition (work) page, Roon's [N2]: year, the title, "Composed by", the recording count and
// the work's facts, Play now; the description from her editorial sources; Top performers;
// "Popular <form>s by <composer>"; then All recordings with Roon's controls (library and heart
// filters, VIEW Recordings | Albums, SORT BY, Only complete recordings, Filter), loaded in windows
// as the page scrolls.
Flickable {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal trackMenu(string oid, var anchorItem)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    readonly property var work: Roon.work
    readonly property var view: work.view || ({})
    readonly property bool albumsView: view.view === "albums"
    readonly property real margin: Ui.spacingXL
    readonly property real gap: Ui.spacingXL
    readonly property int columns: Math.max(2, Math.floor((width - margin * 2 + gap) / (Ui.coverCell + gap)))
    readonly property real cell: (width - margin * 2 - gap * (columns - 1)) / columns

    // Roon's orderings (Core TrackOrderingFactory / AlbumOrderingFactory) and their default directions.
    readonly property var recordingSorts: [{ text: "Recording date", value: "Date", asc: false }, { text: "Release date", value: "ReleaseDate", asc: false },
                                          { text: "Popularity", value: "Popularity", asc: false }, { text: "Album", value: "AlbumTitle", asc: true }]
    readonly property var albumSorts: [{ text: "Date", value: "ReleaseDate", asc: false }, { text: "Popularity", value: "Popularity", asc: false },
                                       { text: "Title", value: "Title", asc: true }]
    readonly property var sorts: albumsView ? albumSorts : recordingSorts
    readonly property var currentSort: sorts.find(s => s.value === view.ordering) || sorts.find(s => s.value === "Popularity")
    readonly property bool ascending: view.ascending === undefined || view.ascending === null ? currentSort.asc : !!view.ascending

    function change(delta) {
        const v = Object.assign({}, root.view);
        for (const k in delta) {
            if (delta[k] === undefined)
                delete v[k];
            else
                v[k] = delta[k];
        }
        Roon.setWorkView(v);
    }
    function plural(form) {
        if (/[^aeiou]y$/i.test(form)) return form.slice(0, -1) + "ies";
        if (/(s|x|ch|sh)$/i.test(form)) return form + "es";
        return form + "s";
    }
    // Infinite scroll: the next window when the end comes near (Roon loads as you scroll).
    function maybeMore() {
        if (root.work.more && !root.work.loading && contentY + height > contentHeight - 800)
            Roon.moreWork();
    }
    function openSortMenu() { sortButton.clicked(); }
    onContentYChanged: maybeMore()
    onContentHeightChanged: maybeMore()

    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingXL

        // Header (Roon: no banner).
        Rectangle {
            id: hero
            width: parent.width
            height: heroCol.height + Ui.spacingXL * 2
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            Column {
                id: heroCol
                x: Ui.spacingXL
                y: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingS
                StyledText {
                    visible: text !== ""
                    text: root.work.year || ""
                    color: Theme.onSurfaceVariant
                    font.pixelSize: Ui.fontSizeMedium
                    font.weight: Ui.fontWeightMedium
                }
                StyledText {
                    width: parent.width
                    text: root.work.title || (root.work.error || "")
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: text.length > 48 ? Ui.fontSizeDisplay : Ui.fontSizeDisplayLarge
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                }
                CreditLine {
                    width: parent.width
                    label: "Composed by"
                    people: root.work.composers || []
                    fontSize: Ui.fontSizeLarge
                    onOpenArtist: key => root.openArtist(key)
                }
                StyledText {
                    visible: (root.work.recordings || 0) > 0
                    text: root.work.recordings + (root.work.recordings === 1 ? " recording" : " recordings")
                    font.pixelSize: Ui.fontSizeLarge
                }
                // Roon's grey facts line: period, instrumentation, form, length.
                StyledText {
                    width: parent.width
                    visible: text !== ""
                    text: [root.work.period || "", root.work.instrumentation || "", root.work.form || "",
                           root.work.minutes ? root.work.minutes + (root.work.minutes === 1 ? " minute" : " minutes") : ""].filter(s => s !== "").join(", ")
                    color: Theme.onSurfaceVariant
                    wrapMode: Text.WordWrap
                }
                Item { width: 1; height: Ui.spacingS }
                Row {
                    visible: !!root.work.title
                    spacing: Ui.spacingS
                    DSplitButton {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Play now"
                        iconName: "play_arrow"
                        menuItems: [
                            { text: "Add next", icon: "playlist_play", action: "next" },
                            { text: "Queue", icon: "queue_music", action: "queue" }
                        ]
                        onClicked: Roon.playWork("now")
                        onMenuTriggered: a => Roon.playWork(a)
                    }
                    DIconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "favorite"
                        variant: root.work.favorite ? "filled" : "tonal"
                        tooltip: root.work.favorite ? "Remove from favourites" : "Add to favourites"
                        onClicked: Roon.itemAction("work", "", root.work.favorite ? "unfavorite" : "favorite")
                    }
                    DIconButton {
                        id: workMore
                        anchors.verticalCenter: parent.verticalCenter
                        icon: "more_horiz"
                        variant: "tonal"
                        tooltip: "More"
                        onClicked: root.itemMenu("work", "", workMore, { title: root.work.title || "", subtitle: root.work.year || "" })
                    }
                }
            }
        }

        // Description: her editorial sources in order; Roon's own blurb when none has text.
        EditorialCard {
            width: parent.width
            texts: (root.work.texts || []).length ? root.work.texts
                   : root.work.blurb ? [{ text: root.work.blurb, source: "Roon", url: "", author: "" }] : []
            onOpenArtist: key => root.openArtist(key)
        }

        Carousel {
            width: parent.width
            visible: (root.work.topPerformers || []).length > 0
            title: "Top performers"
            itemWidth: 160
            itemHeight: 160 + 40
            model: root.work.topPerformers || []
            delegate: Item {
                required property var modelData
                width: 160; height: 200
                AlbumCell { width: parent.width; circle: true; imageKey: modelData.image || ""; title: modelData.title || ""; onClicked: root.openArtist(modelData.key); menuKind: "artist"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.name || modelData.title || "", image: modelData.image || "", round: true }) }
            }
        }

        Carousel {
            id: popular
            readonly property var more: root.work.moreForm || ({})
            readonly property string composer: (root.work.composers || []).length ? root.work.composers[0].name : ""
            width: parent.width
            visible: (more.works || []).length > 0
            title: more.form ? "Popular " + root.plural(more.form) + (composer ? " by " + composer : "") : "More by " + composer
            itemWidth: Math.min(360, (width - Ui.spacingL) / 2)
            itemHeight: 104
            model: more.works || []
            delegate: WorkCard {
                required property var modelData
                width: popular.itemWidth
                height: popular.itemHeight
                work: modelData
                onClicked: root.openWork(modelData.key); menuKind: "work"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.year || "" })
            }
        }

        // All recordings.
        StyledText {
            width: parent.width
            topPadding: Ui.spacingL
            horizontalAlignment: Text.AlignHCenter
            text: "All recordings"
            font.family: Ui.displayFamily(text)
            font.weight: Ui.displayWeight(text)
            font.pixelSize: Ui.fontSizeXXLarge
            renderType: Text.QtRendering
        }
        Item {
            id: workBar
            // Narrow: the filter and sort take a line under the chips.
            readonly property bool narrow: width < 640
            width: parent.width
            height: narrow ? 40 * 2 + Ui.spacingS : 40
            Row {
                y: (40 - height) / 2
                spacing: Ui.spacingS
                DChip {
                    iconName: "library_music"
                    text: "Library"
                    selected: !!root.view.library
                    onClicked: root.change({ library: !root.view.library })
                }
                DChip {
                    iconName: "favorite"
                    selected: !!root.view.favorites
                    onClicked: root.change({ favorites: !root.view.favorites })
                }
            }
            Row {
                id: workTools
                x: workBar.narrow ? 0 : parent.width - width
                y: workBar.narrow ? 40 + Ui.spacingS + (40 - height) / 2 : (40 - height) / 2
                spacing: Ui.spacingXS
                FilterField {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.view.text || ""
                    onChanged: t => root.change({ text: t })
                }
                DButton {
                    id: sortButton
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "tonal"
                    text: (root.albumsView ? "Albums" : "Recordings") + " by " + root.currentSort.text.toLowerCase()
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: {
                        const p = sortButton.mapToItem(root, 0, sortButton.height + Ui.spacingXS);
                        viewMenu.x = Math.min(p.x, root.width - viewMenu.width - Ui.spacingS);
                        viewMenu.y = p.y;
                        viewMenu.open();
                    }
                }
            }
        }
        OptionMenu {
            id: viewMenu
            parent: root
            sections: [
                { id: "view", title: "VIEW", options: [{ text: "Albums", value: "albums", selected: root.albumsView },
                                                       { text: "Recordings", value: "recordings", selected: !root.albumsView }] },
                { id: "sort", title: "SORT BY", options: root.sorts.map(s => ({ text: s.text, value: s.value, selected: s.value === root.currentSort.value,
                                                                                ascending: s.value === root.currentSort.value ? root.ascending : undefined })) }
            ]
            toggles: root.albumsView ? [] : [{ text: "Only complete recordings", value: "complete", checked: root.view.complete !== false }]
            onChosen: (section, value) => {
                if (section === "view") {
                    if ((value === "albums") === root.albumsView)
                        return;
                    const other = value === "albums" ? root.albumSorts : root.recordingSorts;
                    root.change({ view: value, ordering: other.some(s => s.value === root.view.ordering) ? root.view.ordering : "Popularity", ascending: undefined });
                } else if (value === root.currentSort.value) {
                    root.change({ ascending: !root.ascending });
                } else {
                    root.change({ ordering: value, ascending: undefined });
                }
            }
            onToggled: value => root.change({ complete: root.view.complete === false })
        }

        // Recordings view: Roon's rows (cover, "Released 1984" over the title, PERFORMED BY,
        // APPEARS ON, PERFORMED, length, ⋯). A click plays the recording.
        Column {
            id: recs
            visible: !root.albumsView
            width: parent.width
            spacing: 2
            readonly property real lead: Math.min(320, width * 0.27)
            Repeater {
                model: root.albumsView ? [] : (root.work.rows || [])
                delegate: ListRow {
                    id: rr
                    required property var modelData
                    required property int index
                    readonly property int count: (root.work.rows || []).length
                    width: recs.width
                    first: index === 0
                    last: index === count - 1
                    height: Math.max(cover.height, titleCol.implicitHeight, perfCol.implicitHeight, albumCol.implicitHeight, whenCol.implicitHeight) + Ui.spacingM * 2
                    selected: !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                    onClicked: Roon.playRecording(modelData.index, "now")
                    readonly property real colWidth: (width - Ui.spacingL * 2 - 56 - Ui.spacingM - recs.lead - tail.width - Ui.spacingL * 4) / 3
                    CoverArt { id: cover; y: Ui.spacingM; width: 56; height: 56; imageKey: rr.modelData.image || ""; requestSize: 120; radius: Theme.radius("s") }
                    Column {
                        id: titleCol
                        x: cover.width + Ui.spacingM
                        y: Ui.spacingM
                        width: recs.lead
                        spacing: 2
                        StyledText { width: parent.width; visible: text !== ""; text: rr.modelData.released || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        StyledText { width: parent.width; text: rr.modelData.title || ""; font.weight: Ui.fontWeightMedium; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
                        StyledText {
                            visible: !rr.modelData.complete
                            text: "Partial recording"
                            color: Theme.onSurfaceVariant
                            font.pixelSize: Ui.fontSizeSmall
                        }
                    }
                    component Label: StyledText { font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; font.letterSpacing: 0.5; color: Theme.onSurfaceVariant }
                    Column {
                        id: perfCol
                        x: titleCol.x + titleCol.width + Ui.spacingL
                        y: Ui.spacingM
                        width: rr.colWidth
                        spacing: 2
                        Label { text: "PERFORMED BY" }
                        CreditLine {
                            width: parent.width
                            visible: (rr.modelData.performerLinks || []).length > 0
                            people: rr.modelData.performerLinks || []
                            fontSize: Ui.fontSizeMedium
                            maximumLineCount: 3
                            onOpenArtist: key => root.openArtist(key)
                        }
                        StyledText {
                            width: parent.width
                            visible: (rr.modelData.performerLinks || []).length === 0
                            text: rr.modelData.performers || ""
                            wrapMode: Text.WordWrap
                            maximumLineCount: 3
                            elide: Text.ElideRight
                        }
                    }
                    Column {
                        id: albumCol
                        x: perfCol.x + perfCol.width + Ui.spacingL
                        y: Ui.spacingM
                        width: rr.colWidth
                        spacing: 2
                        Label { text: "APPEARS ON" }
                        LinkText {
                            width: Math.min(implicitWidth, parent.width)
                            text: rr.modelData.album || ""
                            linkEnabled: !!rr.modelData.albumKey
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            onActivated: root.openAlbum(rr.modelData.albumKey)
                        }
                    }
                    Column {
                        id: whenCol
                        x: albumCol.x + albumCol.width + Ui.spacingL
                        y: Ui.spacingM
                        width: rr.colWidth
                        spacing: 2
                        visible: (rr.modelData.performed || "") !== ""
                        Label { text: "PERFORMED" }
                        StyledText { width: parent.width; text: rr.modelData.performed || ""; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight }
                    }
                    Row {
                        id: tail
                        anchors.right: parent.right
                        y: Ui.spacingM + (56 - height) / 2
                        spacing: Ui.spacingS
                        StyledText { anchors.verticalCenter: parent.verticalCenter; text: Ui.formatTime(rr.modelData.length); color: Theme.onSurfaceVariant; font.features: { "tnum": 1 } }
                        DIconButton {
                            id: moreButton
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "more_horiz"
                            tooltip: "More"
                            onClicked: {
                                recMenu.row = rr.modelData;
                                recMenu.anchor = moreButton;
                                const p = moreButton.mapToItem(root, moreButton.width, moreButton.height);
                                recMenu.x = Math.max(Ui.spacingS, p.x - recMenu.width);
                                recMenu.y = p.y + Ui.spacingXS;
                                recMenu.open();
                            }
                        }
                    }
                }
            }
        }
        DMenu {
            id: recMenu
            parent: root
            property var row: ({})
            property Item anchor: null
            items: [
                { text: "Play now", icon: "play_arrow", action: "now" },
                { text: "Add next", icon: "playlist_play", action: "next" },
                { text: "Queue", icon: "queue_music", action: "queue" },
                { separator: true },
                { text: "Track menu…", icon: "more_horiz", action: "track" }
            ].concat(row.albumKey ? [{ text: "Go to " + (row.album || "album"), icon: "album", action: "album" }] : [])
             .concat((row.performerLinks || []).map(p => ({ text: "Go to " + p.name, icon: "person", action: "artist:" + p.key })))
            onTriggered: action => {
                if (action === "album") root.openAlbum(row.albumKey);
                else if (action === "track") root.trackMenu(row.oid, anchor);
                else if (action.startsWith("artist:")) root.openArtist(action.slice(7));
                else Roon.playRecording(row.index, action);
            }
        }

        // Albums view: cover grid.
        Flow {
            visible: root.albumsView
            width: parent.width
            spacing: root.gap
            Repeater {
                model: root.albumsView ? (root.work.albums || []) : []
                delegate: AlbumCell {
                    required property var modelData
                    width: root.cell
                    imageKey: modelData.image || ""
                    title: modelData.title || ""
                    subtitle: modelData.artist || ""
                    detail: [modelData.year || "", modelData.format || ""].filter(s => s).join(" · ")
                    compilation: !!modelData.compilation; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick
                    onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key })
                    playable: true
                    onPlayClicked: Roon.playAlbum(modelData.key, "now")
                }
            }
        }
        StyledText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: text !== ""
            text: root.work.loading ? "Loading…"
                  : root.work.total === 0 ? (root.albumsView ? "No albums match." : "No recordings match.") : ""
            color: Theme.onSurfaceVariant
        }
    }
}
