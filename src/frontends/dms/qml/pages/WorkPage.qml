import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Composition (work) page, Roon's [N2]: year, the title, "Composed by", the recording count and
// the work's facts, Play now; the description from her editorial sources; Top performers;
// "Popular <form>s by <composer>"; then All recordings with Roon's controls (library and heart
// filters, VIEW Recordings | Albums, SORT BY, Only complete recordings, Filter), loaded in windows
// as the page scrolls.
DFlickable {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal trackMenu(string oid, var anchorItem)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    readonly property var work: Roon.work
    readonly property var view: work.view || ({})
    readonly property bool albumsView: view.view === "albums"
    readonly property real margin: Style.spacingXL
    readonly property real gap: Style.spacingXL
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

    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingXL

        // Header (Roon: no banner).
        Rectangle {
            id: hero
            width: parent.width
            height: heroCol.height
            color: "transparent"
            Column {
                id: heroCol
                width: parent.width
                spacing: Style.spacingS
                LineText {
                    visible: text !== ""
                    text: root.work.compositionDates || root.work.year || ""
                    color: Style.primary
                    font.pixelSize: Style.fontSizeSmall
                    font.weight: Style.fontWeightMedium
                }
                LineText {
                    width: parent.width
                    text: root.work.title || (root.work.error || "")
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.titleSize
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    maximumLineCount: 4
                    elide: Text.ElideRight
                    // Roon copies the title on a long press (right-click here): "Copied to clipboard".
                    ContextTap { onRequested: { workClip.copy(root.work.title || ""); Roon.message("Copied to clipboard"); } }
                    ClipboardHelper { id: workClip }
                }
                // Roon's load states (work.statusText): loading, not found, network error, deleted.
                LineText {
                    visible: !!root.work.status && root.work.status !== "Loaded" && !!root.work.statusText
                    width: parent.width
                    text: root.work.statusText || ""
                    color: root.work.status === "InProgress" ? Style.onSurfaceVariant : Style.error
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                CreditLine {
                    width: parent.width
                    label: "Composed by"
                    people: root.work.composers || []
                    fontSize: Style.fontSizeLarge
                    onOpenArtist: key => root.openArtist(key)
                }
                // "N recordings" scrolls down to the recordings (work_detail.performances).
                LinkText {
                    visible: (root.work.recordings || 0) > 0
                    text: root.work.recordings + (root.work.recordings === 1 ? " recording" : " recordings")
                    font.pixelSize: Style.fontSizeLarge
                    color: Style.primary
                    onActivated: root.contentY = Math.max(0, Math.min(root.contentHeight - root.height, recordingsAnchor.y))
                }
                // Tags on the composition (work_detail.tag_link): the tag page.
                Flow {
                    visible: (root.work.tags || []).length > 0
                    width: parent.width
                    spacing: Style.spacingS
                    Repeater {
                        model: root.work.tags || []
                        delegate: LoomChip { required property var modelData; iconName: "sell"; text: modelData.name; onClicked: Window.window.openTag(modelData.oid || modelData.key) }
                    }
                }
                // Roon's grey facts line: period, instrumentation, form, length.
                LineText {
                    width: parent.width
                    visible: text !== ""
                    text: [root.work.period || "", root.work.instrumentation || "", root.work.form || "",
                           root.work.minutes ? root.work.minutes + (root.work.minutes === 1 ? " minute" : " minutes") : ""].filter(s => s !== "").join(", ")
                    color: Style.onSurfaceVariant
                    wrapMode: Text.WordWrap
                }
                Item { width: 1; height: Style.spacingS }
                Row {
                    visible: !!root.work.title
                    spacing: Style.spacingS
                    LoomSplitButton {
                        // Settings > Play actions, "Compositions".
                        readonly property var spec: Ui.playButton("compositions")
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !spec.empty
                        text: spec.text
                        iconName: spec.icon
                        hasMenu: spec.hasMenu
                        menuItems: spec.menu
                        onClicked: Roon.playWork(spec.first)
                        onMenuTriggered: a => Roon.playWork(a)
                    }
                    LoomIconButton {
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "favorite"
                        variant: root.work.favorite ? "filled" : "tonal"
                        tooltipText: root.work.favorite ? "Remove from favourites" : "Add to favourites"
                        onClicked: Roon.itemAction("work", "", root.work.favorite ? "unfavorite" : "favorite")
                    }
                    LoomIconButton {
                        id: workMore
                        anchors.verticalCenter: parent.verticalCenter
                        iconName: "more_horiz"
                        variant: "tonal"
                        tooltipText: "More"
                        onClicked: root.itemMenu("work", "", workMore, { context: "workPage", play: false, title: root.work.title || "", subtitle: root.work.year || "", artists: root.work.composers || [] })
                    }
                }
            }
        }

        // Description: her editorial sources in order; Roon's own blurb when none has text.
        EditorialCard {
            id: workDescription
            onOpenAlbum: key => root.openAlbum(key)
            width: parent.width
            texts: (root.work.texts || []).length ? root.work.texts
                   : root.work.blurb ? [{ text: root.work.blurb, source: "Roon", url: "", author: "" }] : []
            onOpenArtist: key => root.openArtist(key)
        }
        // "Mentioned in this description": the albums and performers the shown text links to.
        Column {
            readonly property var mentions: workDescription.shown ? (workDescription.shown.mentions || []) : []
            visible: mentions.length > 0
            width: parent.width
            spacing: Style.spacingS
            LineText { text: "Mentioned in this description"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            Flow {
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: parent.parent.mentions
                    delegate: LoomChip {
                        required property var modelData
                        iconName: modelData.kind === "album" ? "album" : "person"
                        text: modelData.name
                        onClicked: modelData.kind === "album" ? root.openAlbum(modelData.key) : root.openArtist(modelData.key)
                    }
                }
            }
        }

        // Roon's "Parts" of the composition (work.parts): section headings, part title, role, first line.
        Column {
            id: partsCol
            property bool expanded: false
            readonly property var parts: root.work.parts || []
            visible: parts.length > 0
            width: parent.width
            spacing: Style.spacingXS
            LineText { text: "Parts"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
            Repeater {
                model: partsCol.expanded ? partsCol.parts : partsCol.parts.slice(0, 8)
                delegate: Column {
                    required property var modelData
                    required property int index
                    width: partsCol.width
                    LineText {
                        visible: !!modelData.section && (index === 0 || (partsCol.parts[index - 1] || {}).section !== modelData.section)
                        text: modelData.section || ""
                        color: Style.primary
                        font.weight: Style.fontWeightMedium
                        topPadding: Style.spacingS
                    }
                    LineText { width: parent.width; text: modelData.title || ""; wrapMode: Text.WordWrap }
                    LineText { width: parent.width; visible: text !== ""; text: [modelData.role || "", modelData.firstLine ? "“" + modelData.firstLine + "”" : ""].filter(x => !!x).join(" · "); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap }
                }
            }
            LoomButton { visible: partsCol.parts.length > 8; variant: "text"; text: partsCol.expanded ? "Show less" : "Show more"; onClicked: partsCol.expanded = !partsCol.expanded }
        }
        // Top conductors and top ensembles beside Top performers.
        Repeater {
            model: [["Top conductors", root.work.topConductors || []], ["Top ensembles", root.work.topEnsembles || []]]
            delegate: Carousel {
                required property var modelData
                width: col.width
                visible: modelData[1].length > 0
                title: modelData[0]
                itemWidth: 160
                itemHeight: 200
                model: modelData[1]
                delegate: Item {
                    required property var modelData
                    width: 160; height: 200
                    AlbumCell { width: parent.width; circle: true; imageKey: modelData.image || ""; title: modelData.title || modelData.name || ""; onClicked: Window.window.openArtistAt(modelData.key, { tab: "discography", recordings: true, focus: [{ column: "works", id: String(root.work.oid || ""), text: root.work.title || "", exclude: false }] }); menuKind: "artist"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.name || modelData.title || "", image: modelData.image || "", round: true }) }
                }
            }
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
                AlbumCell { width: parent.width; circle: true; imageKey: modelData.image || ""; title: modelData.title || ""; onClicked: Window.window.openArtistAt(modelData.key, { tab: "discography", recordings: true, focus: [{ column: "works", id: String(root.work.oid || ""), text: root.work.title || "", exclude: false }] }); menuKind: "artist"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.name || modelData.title || "", image: modelData.image || "", round: true }) }
            }
        }

        Carousel {
            id: popular
            readonly property var more: root.work.moreForm || ({})
            readonly property string composer: (root.work.composers || []).length ? root.work.composers[0].name : ""
            width: parent.width
            visible: (more.works || []).length > 0
            title: more.form ? "Popular " + root.plural(more.form) + (composer ? " by " + composer : "") : "More by " + composer
            // "view all": the composer's Compositions tab with this form picked.
            showMore: !!more.form && (root.work.composers || []).length > 0
            onMoreClicked: Window.window.openArtistAt(root.work.composers[0].key, { tab: "compositions", worksFocus: [{ column: "form", id: more.form, text: more.form, exclude: false }] })
            itemWidth: Math.min(360, (width - Style.spacingL) / 2)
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
        LineText {
            id: recordingsAnchor
            width: parent.width
            topPadding: Style.spacingL
            horizontalAlignment: Text.AlignHCenter
            text: "All recordings"
            font.family: Ui.displayFamily(text)
            font.weight: Ui.displayWeight(text)
            font.pixelSize: Style.fontSizeXXLarge
            renderType: Text.QtRendering
        }
        Item {
            id: workBar
            // Narrow: the filter and sort take a line under the chips.
            readonly property bool narrow: width < 640
            width: parent.width
            height: narrow ? 40 * 2 + Style.spacingS : 40
            Row {
                y: (40 - height) / 2
                spacing: Style.spacingS
                LoomChip {
                    iconName: "library_music"
                    text: "Library"
                    selected: !!root.view.library
                    onClicked: root.change({ library: !root.view.library })
                }
                LoomChip {
                    iconName: "favorite"
                    selected: !!root.view.favorites
                    onClicked: root.change({ favorites: !root.view.favorites })
                }
            }
            Row {
                id: workTools
                x: workBar.narrow ? 0 : parent.width - width
                y: workBar.narrow ? 40 + Style.spacingS + (40 - height) / 2 : (40 - height) / 2
                spacing: Style.spacingXS
                FilterField {
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.view.text || ""
                    onChanged: t => root.change({ text: t })
                }
                LoomButton {
                    id: sortButton
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "tonal"
                    text: (root.albumsView ? "Albums" : "Recordings") + " by " + root.currentSort.text.toLowerCase()
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    buttonHeight: Style.buttonHeightXS
                    onClicked: {
                        const p = sortButton.mapToItem(root, 0, sortButton.height + Style.spacingXS);
                        viewMenu.x = Math.min(p.x, root.width - viewMenu.width - Style.spacingS);
                        viewMenu.y = p.y;
                        viewMenu.open();
                    }
                }
            }
        }
        // Roon's Focus panel for the recordings / albums (work.focus with its counts).
        DetailFocus {
            width: col.width
            columns: root.work.focus || []
            picks: root.view.focus || []
            modes: root.view.modes || ({})
            onChanged: (f, m) => root.change({ focus: f, modes: m })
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
                    height: (stacked ? Math.max(cover.y + cover.height, whenCol.visible ? whenCol.y + whenCol.implicitHeight : albumCol.y + albumCol.implicitHeight) - Style.spacingM
                                    : Math.max(cover.height, titleCol.implicitHeight, perfCol.implicitHeight, albumCol.implicitHeight, whenCol.implicitHeight)) + Style.spacingM * 2
                    selected: !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                    onClicked: Roon.playRecording(modelData.index, "now")
                    // Roon's recording menu (kind performance): the same at the pointer and on the ⋯. recIndex is the row's place, for its play actions.
                    function menuHintFor() { return { context: "workRecording", title: rr.modelData.title || "", subtitle: rr.modelData.performers || "", image: rr.modelData.image || "", albumKey: rr.modelData.albumKey || "", recIndex: rr.modelData.index }; }
                    menuKind: rr.modelData.oid ? "performance" : ""
                    menuOid: rr.modelData.oid || ""
                    menuHint: rr.menuHintFor()
                    readonly property real colWidth: (width - Style.spacingL * 2 - 56 - Style.spacingM - recs.lead - tail.width - Style.spacingL * 4) / 3
                    // Too narrow for the columns (a phone): the facts go under the title instead.
                    readonly property bool stacked: colWidth < 110
                    readonly property real stackWidth: width - Style.spacingL * 2 - 56 - Style.spacingM * 2 - tail.width
                    CoverArt { id: cover; y: Style.spacingM; width: 56; height: 56; imageKey: rr.modelData.image || ""; requestSize: 120; radius: Style.cornerRadiusS }
                    Column {
                        id: titleCol
                        x: cover.width + Style.spacingM
                        y: Style.spacingM
                        width: rr.stacked ? rr.stackWidth : recs.lead
                        spacing: 2
                        LineText { width: parent.width; visible: text !== ""; text: rr.modelData.released || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        LineText { width: parent.width; text: rr.modelData.title || ""; font.weight: Style.fontWeightMedium; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight }
                        LineText {
                            visible: !rr.modelData.complete
                            text: "Partial recording"
                            color: Style.onSurfaceVariant
                            font.pixelSize: Style.fontSizeSmall
                        }
                    }
                    component Label: LineText { font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; font.letterSpacing: 0.5; color: Style.onSurfaceVariant }
                    Column {
                        id: perfCol
                        x: rr.stacked ? titleCol.x : titleCol.x + titleCol.width + Style.spacingL
                        y: rr.stacked ? titleCol.y + titleCol.implicitHeight + Style.spacingS : Style.spacingM
                        width: rr.stacked ? rr.stackWidth : rr.colWidth
                        spacing: 2
                        Label { text: "PERFORMED BY" }
                        CreditLine {
                            width: parent.width
                            visible: (rr.modelData.performerLinks || []).length > 0
                            people: rr.modelData.performerLinks || []
                            fontSize: Style.fontSizeMedium
                            maximumLineCount: 3
                            onOpenArtist: key => root.openArtist(key)
                        }
                        LineText {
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
                        x: rr.stacked ? titleCol.x : perfCol.x + perfCol.width + Style.spacingL
                        y: rr.stacked ? perfCol.y + perfCol.implicitHeight + Style.spacingS : Style.spacingM
                        width: rr.stacked ? rr.stackWidth : rr.colWidth
                        spacing: 2
                        Label { text: "APPEARS ON" }
                        LinkText {
                            width: Math.min(implicitWidth, parent.width)
                            text: rr.modelData.album || ""
                            linkEnabled: !!rr.modelData.albumKey
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            onActivated: Window.window.openAlbumAt(rr.modelData.albumKey, rr.modelData.oids || [rr.modelData.oid || rr.modelData.trackKey || ""])
                        }
                    }
                    Column {
                        id: whenCol
                        x: rr.stacked ? titleCol.x : albumCol.x + albumCol.width + Style.spacingL
                        y: rr.stacked ? albumCol.y + albumCol.implicitHeight + Style.spacingS : Style.spacingM
                        width: rr.stacked ? rr.stackWidth : rr.colWidth
                        spacing: 2
                        visible: (rr.modelData.performed || "") !== ""
                        Label { text: "PERFORMED" }
                        LineText { width: parent.width; text: rr.modelData.performed || ""; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight }
                    }
                    Row {
                        id: tail
                        anchors.right: parent.right
                        y: Style.spacingM + (56 - height) / 2
                        spacing: Style.spacingS
                        LineText { anchors.verticalCenter: parent.verticalCenter; text: Ui.formatTime(rr.modelData.length); color: Style.onSurfaceVariant; font.features: { "tnum": 1 } }
                        LoomIconButton {
                            id: moreButton
                            anchors.verticalCenter: parent.verticalCenter
                            iconName: "more_horiz"
                            tooltipText: "More"
                            onClicked: root.itemMenu("performance", rr.modelData.oid || "", moreButton, rr.menuHintFor())
                        }
                    }
                }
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
                    compilation: !!modelData.compilation; row: modelData; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick
                    onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key })
                    playable: true
                    onPlayClicked: Roon.playAlbum(modelData.key, "now")
                }
            }
        }
        LoadingState { compact: true; width: parent.width; visible: !!root.work.loading }
        EmptyState { compact: true; width: parent.width; visible: !root.work.loading && root.work.total === 0; icon: "album"; text: root.albumsView ? "No albums match." : "No recordings match." }
    }
    // Roon's pinned title bar (scrolls back to the top).
    PinnedTitle { flick: root; title: root.work.title || "" }
}
