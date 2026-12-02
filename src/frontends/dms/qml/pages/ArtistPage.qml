import QtQuick
import QtQuick.Controls.Basic
import QtCore
import Loom

// Artist page: Roon's content (play the artist, Roon Radio from them, their albums in
// the library) in the same M3E hero card as the album page, round portrait, then a grid.
Flickable {
    id: root
    objectName: "artistPage"
    // The death date with Roon's " (aged N)" (artist.agedText: floor of the days between birth and death over 365.25) in place
    // of the calendar-count one `died` carries.
    function diedText(a) {
        const d = String(a.died || "");
        return d === "" ? "" : d.replace(/\s*\(aged \d+\)\s*$/, "") + (a.agedText ? a.agedText : "");
    }
    function openDeckHook() { essentialsDeck.openAt(0); }
    function openFocusPickerHook() { discoFocus.openFirst(); }
    SelectionState { id: worksSel; surface: "composer"; kind: "work"; context: "list" }
    SelectionBar { parent: root.parent; sel: worksSel; visible: worksSel.active }
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal openGenre(string name)
    signal itemMenu(string kind, string oid, var anchorItem, var hint)
    signal openSearch(string terms)
    // Roon's banner pages for a composer's Top conductors / Top performers: every person in a grid.
    signal openPeople(string title, var rows)
    readonly property var artist: Roon.artist
    property string tab: "overview"
    onArtistChanged: { if (artist.key !== shownKey) { shownKey = artist.key || ""; tab = "overview"; } Qt.callLater(applyEntry); }
    property string shownKey: ""
    // Essentials and concerts (docs: Artist extras). The extras belong to the open artist only when their key matches.
    readonly property var extras: String(Roon.artistExtras.key || "") === String(artist.key || "") && artist.key ? Roon.artistExtras : ({})
    readonly property var essentials: extras.essentials || ({})
    readonly property var essentialItems: essentials.items || []
    readonly property var concerts: extras.concerts || ({})
    // "Show Essentials on artist pages" (client setting) and the per-artist hide (essentialsHide).
    Settings { id: artistPrefs; category: "artist"; property bool showEssentials: true }
    // Hidden for this artist: the Core's flag (artist.essentialsHidden, kept up to date by essentialsHide).
    readonly property bool coreHidden: !!artist.essentialsHidden || !!extras.essentialsHidden
    readonly property bool essentialsHidden: !artistPrefs.showEssentials || coreHidden
    readonly property real margin: Ui.spacingXL
    readonly property real gap: Ui.spacingXL
    readonly property int columns: Math.max(2, Math.floor((width - margin * 2 + gap) / (Ui.coverCell + gap)))
    readonly property real cell: (width - margin * 2 - gap * (columns - 1)) / columns

    // COMPOSITIONS tab: Roon's orderings (Core WorkOrderingFactory) and default directions; the
    // catalogue numbers this performer's works carry ("HWV number") come from the browser.
    readonly property var worksView: artist.worksView || ({})
    readonly property var workSorts: [{ text: "Composition date", value: "CompositionDate", asc: true }, { text: "Popularity", value: "Popularity", asc: false },
                                      { text: "Title", value: "Title", asc: true }]
        .concat((artist.catalogSystems || []).map(c => ({ text: c + " number", value: "CatalogNumber:" + c, asc: true })))
    readonly property string workSortValue: worksView.ordering === "CatalogNumber" ? "CatalogNumber:" + worksView.catalog : (worksView.ordering || "Popularity")
    readonly property var workSort: workSorts.find(s => s.value === workSortValue) || workSorts[1]
    readonly property bool worksAscending: worksView.ascending === undefined || worksView.ascending === null ? workSort.asc : !!worksView.ascending
    // Entry argument (Main.openArtistAt): open on a tab with a filter, as Roon does from a composer's or a
    // composition's people: {tab: "discography", recordings: true, focus: [...]} or {tab: "compositions", worksFocus: [...]}.
    property var entry: ({})
    property bool entryDone: false
    function applyEntry() {
        if (entryDone || !entry || !entry.tab || !artist.key) return;
        entryDone = true;
        tab = entry.tab;
        if (entry.tab === "discography" && entry.recordings) {
            discoBar.discoMode = "recordings";
            Roon.muse("artistRecordingsView", { view: { sort: "Popularity", text: "", library: false, favorites: false, modes: ({}), focus: entry.focus || [],
                                                         complete: !!Roon.prefs.onlyCompletePerformances } });
        } else if (entry.tab === "compositions" && entry.worksFocus) {
            changeWorks({ focus: entry.worksFocus });
        }
    }
    onEntryChanged: { entryDone = false; Qt.callLater(applyEntry); }
    signal openArtistAt(string key, var entry)
    function changeWorks(delta) {
        const v = Object.assign({}, root.worksView);
        for (const k in delta) {
            if (delta[k] === undefined)
                delete v[k];
            else
                v[k] = delta[k];
        }
        Roon.setArtistWorksView(v);
    }
    function plural(form) {
        if (/[^aeiou]y$/i.test(form)) return form.slice(0, -1) + "ies";
        if (/(s|x|ch|sh)$/i.test(form)) return form + "es";
        return form + "s";
    }
    // Infinite scroll on the COMPOSITIONS tab.
    function maybeMoreWorks() {
        if (tab === "compositions" && artist.worksMore && !artist.worksLoading && contentY + height > contentHeight - 800)
            Roon.moreArtistWorks();
    }
    function openSortMenu() { if (tab === "compositions") worksSortButton.clicked(); }
    onContentYChanged: maybeMoreWorks()
    onContentHeightChanged: maybeMoreWorks()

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

        Rectangle {
            id: hero
            width: parent.width
            // Roon shows the 16:7 Photo as a banner when the artist has one; otherwise the round
            // portrait sits in a plain tonal card.
            readonly property bool banner: !!root.artist.banner
            readonly property bool showPortrait: !banner   // Roon draws no avatar over a banner
            // Compact windows stack the card: the photo or portrait on top, the text under it.
            readonly property bool stacked: Ui.compact
            readonly property real bannerHeight: Math.min(width * 7 / 16, 480)
            height: stacked ? heroText.y + heroText.height + Ui.spacingL
                            : banner ? bannerHeight : portrait.height + Ui.spacingL * 2
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            clip: true

            CoverArt {
                visible: hero.banner
                width: parent.width
                height: hero.stacked ? hero.bannerHeight : hero.height
                radius: hero.radius
                aspect: "16by7"
                requestSize: 2048
                imageKey: root.artist.banner || ""
            }
            // Scrim so the name and buttons stay legible on any photo.
            Rectangle {
                visible: hero.banner && !hero.stacked
                anchors.fill: parent
                radius: hero.radius
                gradient: Gradient {
                    GradientStop { position: 0.3; color: "transparent" }
                    GradientStop { position: 1.0; color: Theme.withAlpha("#000000", 0.7) }
                }
            }
            // The card's edge: a pale photo otherwise runs straight into the page background.
            Rectangle {
                visible: hero.banner
                width: parent.width
                height: hero.stacked ? hero.bannerHeight : hero.height
                radius: hero.radius
                color: "transparent"
                border.width: 1
                border.color: Theme.outlineVariant
                z: 1
            }

            CoverArt {
                id: portrait
                visible: hero.showPortrait
                x: Ui.spacingL
                y: hero.banner && !hero.stacked ? hero.height - height - Ui.spacingL : Ui.spacingL
                width: hero.stacked ? Math.min(160, hero.width * 0.4) : hero.banner ? Math.min(160, hero.width * 0.16) : Math.min(240, hero.width * 0.28)
                height: width
                circle: true
                requestSize: 480
                imageKey: hero.banner ? (root.artist.avatar || "") : (root.artist.image || "")
                placeholderIcon: "person"
                placeholderText: Ui.initials(root.artist.name)
            }
            // artist_detail.improve_photo / add_photo: Roon's artdirector page for this performer (artist.roonPerformerId).
            Row {
                visible: hero.showPortrait && !!root.artist.roonPerformerId
                x: portrait.x
                y: portrait.y + portrait.height + Ui.spacingXS
                spacing: Ui.spacingXS
                LinkText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: (root.artist.image || root.artist.avatar) ? "Improve this photo" : "Add a photo"
                    font.pixelSize: Ui.fontSizeSmall
                    color: Theme.primary
                    onActivated: Ui.openWeb("https://go.roonlabs.com/Roon/artdirector-artist/" + root.artist.roonPerformerId)
                }
                // artist_detail.photo_credit: the same page names who made the photo.
                DIconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "info"
                    buttonSize: 28
                    tooltip: "Photo credit"
                    onClicked: Ui.openWeb("https://go.roonlabs.com/Roon/artdirector-artist/" + root.artist.roonPerformerId)
                }
            }
            Column {
                id: heroText
                readonly property color fg: hero.banner && !hero.stacked ? "#ffffff" : Theme.onSurface
                readonly property color fgDim: hero.banner && !hero.stacked ? Theme.withAlpha("#ffffff", 0.82) : Theme.onSurfaceVariant
                x: hero.stacked ? Ui.spacingL : hero.showPortrait ? portrait.x + portrait.width + Ui.spacingXL : Ui.spacingXL
                width: hero.width - x - Ui.spacingL
                y: hero.stacked ? (hero.banner ? hero.bannerHeight : portrait.y + portrait.height) + Ui.spacingL
                   : hero.banner ? hero.height - height - Ui.spacingL : portrait.y + (portrait.height - height) / 2
                spacing: Ui.spacingM
                StyledText {
                    width: parent.width
                    text: root.artist.name || ""
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.compact ? Ui.fontSizeDisplay : Ui.fontSizeDisplayLarge
                    color: heroText.fg
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                // The native name when another language's name is shown (Roon: "Mitsukiyo" / "ミツキヨ").
                StyledText {
                    width: parent.width
                    visible: !!root.artist.nativeName
                    text: root.artist.nativeName || ""
                    font.pixelSize: Ui.fontSizeXLarge
                    color: heroText.fgDim
                }
                // Roon's load states (artist.statusText): "Loading artist...", not found, deleted, errors.
                StyledText {
                    width: parent.width
                    visible: !!root.artist.status && root.artist.status !== "Loaded" && !!root.artist.statusText
                    text: root.artist.statusText || ""
                    color: root.artist.status === "InProgress" ? heroText.fgDim : Theme.error
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                StyledText {
                    width: parent.width
                    visible: text !== ""
                    text: [root.artist.from || "", root.artist.country || ""].filter((s, i, all) => s !== "" && !(i === 1 && all[0].indexOf(s) >= 0)).join(" · ")
                    color: heroText.fgDim
                }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    topPadding: Ui.spacingS
                    DSplitButton {
                        // Settings > Play actions, "Composers and artists" (radio is its own button here).
                        readonly property var spec: Ui.playButton("composers_artists", ["radio"])
                        visible: !spec.empty
                        text: spec.first === "now" ? "Play" : spec.text
                        iconName: spec.icon
                        hasMenu: spec.hasMenu
                        menuItems: spec.menu
                        onClicked: Roon.playArtist(spec.first)
                        onMenuTriggered: a => Roon.playArtist(a)
                    }
                    DButton { variant: "tonal"; iconName: "radio"; text: "Start radio"; onClicked: Roon.playArtist("radio") }
                    // Roon's hero heart and Listen Later (the daemon resolves the open artist).
                    DIconButton {
                        id: artistHeart
                        icon: "favorite"
                        variant: root.artist.favorite ? "filled" : "tonal"
                        tooltip: root.artist.favorite ? "Remove from favourites" : "Add to favourites"
                        onClicked: Roon.itemAction("artist", "", root.artist.favorite ? "unfavorite" : "favorite")
                    }
                    DIconButton {
                        id: artistLater
                        icon: "schedule"
                        variant: "tonal"
                        tooltip: "Listen Later"
                        onClicked: Roon.itemAction("artist", "", "listenLater")
                    }
                    // Roon's artist ⋯ (survey [N9b]); same height as the pills, centred on them.
                    DIconButton {
                        id: artistMore
                        icon: "more_horiz"
                        variant: "tonal"
                        tooltip: "More"
                        onClicked: root.itemMenu("artist", "", artistMore, { context: "artistPage", play: false, title: root.artist.name, image: root.artist.image, round: true })
                    }
                }
            }
        }

        // M3 primary tabs: Overview / Discography (Roon's OVERVIEW | DISCOGRAPHY), plus Compositions
        // when the artist is a composer. Start-aligned so nothing shifts while the page fills in.
        Item {
            width: parent.width
            height: 48
            Row {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                Repeater {
                    model: [{ id: "overview", text: "Overview" }].concat(Ui.compact ? [{ id: "info", text: "Info" }] : []).concat([{ id: "discography", text: "Discography" }])
                               .concat(root.artist.hasWorks ? [{ id: "compositions", text: "Compositions" }] : [])
                               .concat(root.artist.shows ? [{ id: "shows", text: "Shows" }] : [])
                    delegate: Item {
                        id: tab
                        required property var modelData
                        readonly property bool on: root.tab === modelData.id
                        width: Math.max(120, label.implicitWidth + Ui.spacingXL * 2)
                        height: 48
                        StateLayer { radius: 0; hovered: ta.containsMouse; pressed: ta.pressed }
                        StyledText { id: label; anchors.centerIn: parent; text: tab.modelData.text; font.weight: Ui.fontWeightMedium; color: tab.on ? Theme.primary : Theme.onSurfaceVariant }
                        Rectangle { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter; width: label.implicitWidth; height: 3; topLeftRadius: 3; topRightRadius: 3; color: Theme.primary; visible: tab.on }
                        MouseArea { id: ta; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.tab = tab.modelData.id }
                    }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.outlineVariant }
        }

        // Discography while it loads, or when Roon has none for this artist.
        Rectangle {
            visible: root.tab === "discography" && !(root.artist.discography || []).length
            width: parent.width
            height: 120
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            Column {
                anchors.centerIn: parent
                spacing: Ui.spacingS
                DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "album"; size: Ui.iconSizeLarge; color: Theme.onSurfaceVariant }
                StyledText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.artist.discography === undefined ? "Loading the discography…" : "Roon has no discography for this artist."
                    color: Theme.onSurfaceVariant
                }
            }
        }
        // Discography: Roon's groups (Main albums, Singles & EPs, Appears on, ...), library and streaming.
        // Roon's "Shows" tab (nugs releases): the shows by year, "Loading shows...", "No nugs releases found".
        Column {
            readonly property var sh: root.artist.shows || ({})
            visible: root.tab === "shows"
            width: parent.width
            spacing: Ui.spacingM
            StyledText { visible: !!parent.sh.loading; text: parent.sh.loadingText || "Loading shows..."; color: Theme.onSurfaceVariant }
            StyledText { visible: !parent.sh.loading && (parent.sh.rows || []).length === 0; text: parent.sh.empty || "No nugs releases found"; color: Theme.onSurfaceVariant }
            Flow {
                width: parent.width
                spacing: root.gap
                Repeater {
                    model: parent.parent.sh.rows || []
                    delegate: AlbumCell {
                        required property var modelData
                        width: root.cell
                        imageKey: modelData.image || ""
                        title: modelData.title || ""
                        subtitle: modelData.showDate || modelData.year || ""
                        onClicked: root.openAlbum(modelData.key)
                        menuKind: "album"; menuOid: modelData.oid || ""
                    }
                }
            }
            DButton { visible: !!parent.sh.more; variant: "text"; text: "Show more"; onClicked: Roon.muse("artistShowsMore") }
        }
        // Roon's Info tab on small screens: the biography, genres and the facts.
        Column {
            visible: root.tab === "info"
            width: parent.width
            spacing: Ui.spacingL
            EditorialCard { width: parent.width; texts: root.artist.bioSources || []; onOpenArtist: key => root.openArtist(key); onOpenAlbum: key => root.openAlbum(key) }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater { model: root.artist.genres || []; delegate: DChip { required property var modelData; text: modelData.name || modelData; onClicked: root.openGenre(modelData.name || modelData) } }
            }
            Repeater {
                model: {
                    const a = root.artist, out = [];
                    const add = (l, v) => { if (v) out.push([l, String(v)]); };
                    add(a.isGroup ? "Formed" : "Born", [a.born, a.from].filter(x => !!x).join(", "));
                    add(a.isGroup ? "Disbanded" : "Died", [root.diedText(a), a.diedPlace].filter(x => !!x).join(", "));
                    add("Also known as", typeof a.aka === "string" ? a.aka : Array.prototype.map.call(a.aka || [], x => x.name || x).join(", "));
                    for (const r of Array.prototype.slice.call(a.relatives || [])) add(r.heading, Array.prototype.map.call(r.people || [], p => p.name).join(", "));
                    return out;
                }
                delegate: Column {
                    required property var modelData
                    StyledText { text: modelData[0]; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                    StyledText { text: modelData[1] }
                }
            }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater { model: root.artist.links || []; delegate: DChip { required property var modelData; iconName: "open_in_new"; text: modelData.name || modelData.label || "Link"; onClicked: Ui.openWeb(modelData.url || "") } }
            }
        }
        // Discography toolbar (Roon's discography header): View Albums / Recordings, Sort by, the direction,
        // Only complete performances (recordings), Library, the heart filter and Filter.
        Flow {
            id: discoBar
            visible: root.tab === "discography"
            width: parent.width
            spacing: Ui.spacingS
            readonly property bool recordings: discoMode === "recordings"
            property string discoMode: "albums"
            readonly property var dv: (recordings ? root.artist.recordingsView : root.artist.discographyView) || ({})
            readonly property var sorts: recordings ? [["Popularity", "Popularity"], ["ReleaseDate", "Release date"], ["Date", "Recording date"], ["Title", "Title"]]
                                                    : [["Popularity", "Popularity"], ["Date", "Date"], ["Title", "Title"]]
            function send(change) {
                const s0 = String(dv.sort || "Popularity");
                const v = Object.assign({ sort: s0.charAt(0).toUpperCase() + s0.slice(1), text: dv.text || "", library: !!dv.library, favorites: !!dv.favorites, focus: dv.focus || [], modes: dv.modes || ({}) },
                                        dv.ascending !== undefined ? { ascending: dv.ascending } : {}, recordings ? { complete: dv.complete !== undefined ? !!dv.complete : !!Roon.prefs.onlyCompletePerformances } : {}, change);
                Roon.muse(recordings ? "artistRecordingsView" : "artistDiscographyView", { view: v });
            }
            ConnectedButtonGroup {
                visible: (root.artist.discographyViews || []).indexOf("recordings") >= 0
                buttonHeight: Ui.buttonHeightXS
                value: discoBar.discoMode
                options: [{ text: "Albums", value: "albums" }, { text: "Recordings", value: "recordings" }]
                onSelected: v => { discoBar.discoMode = v; if (v === "recordings" && !root.artist.recordingsView) discoBar.send({}); }
            }
            ChoiceField {
                fieldWidth: 170
                placeholder: "Sort by"
                value: String(discoBar.dv.sort || "Popularity").replace(/^date$/, "Date").replace(/^popularity$/, "Popularity").replace(/^title$/, "Title")
                options: discoBar.sorts.map(s => ({ value: s[0], label: s[1] }))
                onChoose: v => discoBar.send({ sort: v, ascending: v !== "Popularity" })
            }
            DIconButton {
                icon: discoBar.dv.ascending ? "arrow_upward" : "arrow_downward"
                tooltip: discoBar.dv.ascending ? "Ascending" : "Descending"
                onClicked: discoBar.send({ ascending: !discoBar.dv.ascending })
            }
            DChip {
                visible: discoBar.recordings
                text: "Only complete performances"
                selected: discoBar.dv.complete !== undefined ? !!discoBar.dv.complete : !!Roon.prefs.onlyCompletePerformances
                onClicked: discoBar.send({ complete: !selected })
            }
            DChip { text: "Library"; iconName: "library_music"; selected: !!discoBar.dv.library; onClicked: discoBar.send({ library: !selected }) }
            DChip { iconName: "favorite"; text: "Favorites"; selected: !!discoBar.dv.favorites; onClicked: discoBar.send({ favorites: !selected }) }
            DTextField {
                width: 200
                placeholder: "Filter"
                text: discoBar.dv.text || ""
                onAccepted: discoBar.send({ text: text.trim() })
            }
            // Roon's Focus panel (discography_focus_row): the columns of discographyFocus / recordingsFocus.
            DetailFocus {
                id: discoFocus
                width: discoBar.width
                columns: (discoBar.recordings ? root.artist.recordingsFocus : root.artist.discographyFocus) || []
                picks: discoBar.dv.focus || []
                modes: discoBar.dv.modes || ({})
                onChanged: (f, m) => discoBar.send({ focus: f, modes: m })
            }
        }
        StyledText {
            visible: root.tab === "discography" && !discoBar.recordings && !!root.artist.discographyStatusText
            width: parent.width
            text: (root.artist.discographyStatusText || "") + (root.artist.discographyStatusDetail ? "\n" + root.artist.discographyStatusDetail : "")
            color: Theme.error
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        // The recordings view: one row per performance with Roon's lines.
        Column {
            visible: root.tab === "discography" && discoBar.recordings
            width: parent.width
            spacing: 2
            StyledText { visible: !!root.artist.recordingsStatusText; text: root.artist.recordingsStatusText || ""; color: Theme.error }
            Repeater {
                model: discoBar.recordings ? (root.artist.recordings || []) : []
                delegate: ListRow {
                    id: rec
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: recCol.implicitHeight + Ui.spacingM * 2
                    first: index === 0
                    last: index === (root.artist.recordings || []).length - 1
                    onClicked: Roon.muse("playSelection", { kind: "track", oids: rec.modelData.oids || [rec.modelData.oid], how: "now" })
                    menuKind: "track"; menuOid: rec.modelData.oid || ""
                    CoverArt { id: recCov; width: 56; height: 56; imageKey: rec.modelData.image || ""; radius: Theme.radius("s"); anchors.top: parent.top; anchors.topMargin: Ui.spacingM }
                    Column {
                        id: recCol
                        anchors.left: recCov.right; anchors.leftMargin: Ui.spacingM
                        anchors.right: recLen.left; anchors.rightMargin: Ui.spacingM
                        y: Ui.spacingM
                        StyledText { width: parent.width; text: rec.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                        CreditLine { width: parent.width; label: "Performed by"; people: (rec.modelData.performedByPeople || []).length ? rec.modelData.performedByPeople : []; visible: people.length > 0; fontSize: Ui.fontSizeSmall; onOpenArtist: key => root.openArtist(key) }
                        StyledText { width: parent.width; visible: !(rec.modelData.performedByPeople || []).length && !!rec.modelData.performedBy; text: "Performed by " + (rec.modelData.performedBy || ""); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                        CreditLine { width: parent.width; label: "Composed by"; people: rec.modelData.composedBy || []; visible: people.length > 0; fontSize: Ui.fontSizeSmall; onOpenArtist: key => root.openArtist(key) }
                        CreditLine { width: parent.width; label: "Conducted by"; people: rec.modelData.conductedBy || []; visible: people.length > 0; fontSize: Ui.fontSizeSmall; onOpenArtist: key => root.openArtist(key) }
                        CreditLine { width: parent.width; label: "Featuring"; people: rec.modelData.featuring || []; visible: people.length > 0; fontSize: Ui.fontSizeSmall; onOpenArtist: key => root.openArtist(key) }
                        StyledText { width: parent.width; visible: !!rec.modelData.performedText; text: (rec.modelData.performedLabel || "Performed") + " " + (rec.modelData.performedText || ""); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                        LinkLine { width: parent.width; visible: !!rec.modelData.album; label: "Appears on"; links: [{ key: rec.modelData.albumKey || "", name: rec.modelData.album || "" }]; fontSize: Ui.fontSizeSmall; onActivated: key => Window.window.openAlbumAt(key, rec.modelData.oids || [rec.modelData.oid]) }
                        StyledText { width: parent.width; visible: !!rec.modelData.dateText; text: rec.modelData.dateText || ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    }
                    StyledText { id: recLen; anchors.right: recMore.left; anchors.verticalCenter: parent.verticalCenter; text: rec.modelData.length ? Ui.formatTime(rec.modelData.length) : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    DIconButton { id: recMore; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; icon: "more_horiz"; tooltip: "More"; onClicked: Ui.itemMenu("track", rec.modelData.oid || "", recMore, { title: rec.modelData.title || "" }) }
                }
            }
            DButton { visible: !!root.artist.recordingsMore; variant: "text"; text: "Show more"; onClicked: Roon.muse("artistRecordingsMore") }
        }
        Column {
            visible: root.tab === "discography" && !discoBar.recordings
            width: parent.width
            spacing: Ui.spacingXL
            Repeater {
                model: root.artist.discography || []
                delegate: Column {
                    id: dgroup
                    required property var modelData
                    width: parent.width
                    spacing: Ui.spacingM
                    Row {
                        spacing: Ui.spacingL
                        StyledText { text: dgroup.modelData.title + " · " + dgroup.modelData.albums.length; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                        // component_all_albums: "All Main albums", "All singles and EPs", ...
                        DButton {
                            visible: !!dgroup.modelData.viewAllTitle
                            anchors.verticalCenter: parent.verticalCenter
                            variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "View all"
                            onClicked: root.openPeople(dgroup.modelData.viewAllTitle, dgroup.modelData.albums.map(a => Object.assign({ kind: "album" }, a)))
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: root.gap
                        Repeater {
                            model: dgroup.modelData.albums
                            delegate: AlbumCell {
                                required property var modelData
                                width: root.cell
                                imageKey: modelData.image || ""
                                title: modelData.title || ""
                                subtitle: modelData.artist || ""
                                detail: modelData.format || ""
                                compilation: !!modelData.compilation; row: modelData; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick
                                onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key })
                                playable: true
                                onPlayClicked: Roon.playAlbum(modelData.key, "now")
                            }
                        }
                    }
                }
            }
        }

        // COMPOSITIONS: Roon's toolbar (Library filter, heart, sort, Filter) over one card per work
        // (title, form, "Composed 1741", Roon's blurb). A click opens the work.
        Column {
            visible: root.tab === "compositions"
            width: parent.width
            spacing: Ui.spacingM
            Item {
                width: parent.width
                height: 40
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingS
                    DChip {
                        iconName: "library_music"
                        text: "Library"
                        selected: !!root.worksView.library
                        onClicked: root.changeWorks({ library: !root.worksView.library })
                    }
                    DChip {
                        iconName: "favorite"
                        selected: !!root.worksView.favorites
                        onClicked: root.changeWorks({ favorites: !root.worksView.favorites })
                    }
                    StyledText {
                        anchors.verticalCenter: parent.verticalCenter
                        leftPadding: Ui.spacingS
                        visible: (root.artist.worksTotal || 0) > 0
                        text: root.artist.worksTotal + (root.artist.worksTotal === 1 ? " composition" : " compositions")
                        color: Theme.onSurfaceVariant
                    }
                }
                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingXS
                    // Roon's selection on a composer page's compositions (surface composer): Merge compositions on the bar.
                    DIconButton { anchors.verticalCenter: parent.verticalCenter; icon: worksSel.active ? "close" : "checklist"; tooltip: worksSel.active ? "Done" : "Select"; onClicked: worksSel.toggleMode() }
                    FilterField {
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.worksView.text || ""
                        onChanged: t => root.changeWorks({ text: t })
                    }
                    DButton {
                        id: worksSortButton
                        anchors.verticalCenter: parent.verticalCenter
                        variant: "tonal"
                        text: "By " + root.workSort.text.toLowerCase()
                        iconName: "arrow_drop_down"
                        iconTrailing: true
                        buttonHeight: Ui.buttonHeightXS
                        onClicked: {
                            const p = worksSortButton.mapToItem(root, 0, worksSortButton.height + Ui.spacingXS);
                            worksSortMenu.x = Math.min(p.x, root.width - worksSortMenu.width - Ui.spacingS);
                            worksSortMenu.y = p.y;
                            worksSortMenu.open();
                        }
                    }
                }
            }
            OptionMenu {
                id: worksSortMenu
                parent: root
                sections: [{ id: "sort", title: "SORT BY", options: root.workSorts.map(s => ({ text: s.text, value: s.value, selected: s.value === root.workSort.value,
                                                                                               ascending: s.value === root.workSort.value ? root.worksAscending : undefined })) }]
                onChosen: (section, value) => {
                    if (value === root.workSort.value)
                        root.changeWorks({ ascending: !root.worksAscending });
                    else if (value.startsWith("CatalogNumber:"))
                        root.changeWorks({ ordering: "CatalogNumber", catalog: value.slice(14), ascending: undefined });
                    else
                        root.changeWorks({ ordering: value, catalog: undefined, ascending: undefined });
                }
            }
            Column {
                width: parent.width
                spacing: 2
                Repeater {
                    model: root.tab === "compositions" ? (root.artist.works || []) : []
                    delegate: WorkCard {
                        required property var modelData
                        required property int index
                        width: parent.width
                        detailed: true
                        work: modelData
                        radius: index === 0 || index === (root.artist.works || []).length - 1 ? Theme.radius("l") : Theme.radius("xs")
                        onClicked: worksSel.active ? worksSel.toggle(String(modelData.oid || ""), { oid: String(modelData.oid || "") }) : root.openWork(modelData.key); menuKind: "work"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.year || "" })
                        color: worksSel.active && worksSel.ticked(String(modelData.oid || "")) ? Theme.secondaryContainer : Theme.surfaceContainerLow
                    }
                }
            }
            StyledText {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                visible: text !== ""
                text: root.artist.worksLoading ? "Loading…" : (root.artist.worksTotal === 0 ? "No compositions match." : "")
                color: Theme.onSurfaceVariant
            }
        }

        Column {
            id: overview
            visible: root.tab === "overview"
            width: parent.width
            spacing: Ui.spacingXL
        // Essentials: Roon's strip of short clips picked for this artist; a card opens the deck at it (EssentialsDeck,
        // the clips play on this device), and the "For you" nudge asks her to share her favorite parts.
        Column {
            id: essentialsStrip
            visible: (root.essentials.supported === true && root.essentialItems.length > 0) || root.coreHidden
            width: parent.width
            spacing: Ui.spacingM
            DMenu {
                id: essentialsMenu
                function openAt(item) {
                    const p = item.mapToItem(root, item.width, item.height + Ui.spacingXS);
                    x = Math.max(Ui.spacingS, p.x - implicitWidth);
                    y = p.y;
                    open();
                }
                parent: root
                items: [
                    { text: root.coreHidden ? "Show Essentials for this artist" : "Hide Essentials for this artist", icon: root.coreHidden ? "visibility" : "visibility_off", action: "artist" },
                    { text: "Show Essentials for all artists", icon: "visibility", action: "everyone" },
                    { text: "Show Essentials on artist pages", toggle: true, checked: artistPrefs.showEssentials, action: "all", keepOpen: true }
                ]
                onTriggered: a => {
                    if (a === "artist") {
                        Roon.muse("essentialsHide", { hidden: !root.coreHidden });
                    } else if (a === "everyone") {
                        Roon.showEssentialsForAllArtists();
                    } else if (a === "all") {
                        artistPrefs.showEssentials = !artistPrefs.showEssentials;
                    }
                }
            }
            Carousel {
                width: parent.width
                title: "Discover the Essentials"
                showArrows: !root.essentialsHidden
                headerExtra: DIconButton {
                    id: essentialsMore
                    icon: "more_vert"
                    variant: "tonal"
                    tooltip: "More"
                    onClicked: essentialsMenu.openAt(essentialsMore)
                }
                itemWidth: 320
                itemHeight: root.essentialsHidden ? 0 : 92
                model: root.essentialsHidden ? [] : root.essentialItems
                delegate: Rectangle {
                    id: ecard
                    required property var modelData
                    required property int index
                    width: 320; height: 92
                    radius: Theme.radius("l")
                    color: Theme.surfaceContainerLow
                    StateLayer { radius: ecard.radius; hovered: ema.containsMouse; pressed: ema.pressed }
                    CoverArt {
                        id: ecover
                        x: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter
                        width: 68; height: 68
                        imageKey: ecard.modelData.image || ""
                        requestSize: 160
                        radius: Theme.radius("m")
                        placeholderIcon: "music_note"
                    }
                    Column {
                        anchors.left: ecover.right; anchors.leftMargin: Ui.spacingM
                        anchors.right: parent.right; anchors.rightMargin: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        StyledText { width: parent.width; text: ecard.modelData.track || ""; font.weight: Ui.fontWeightMedium }
                        StyledText { width: parent.width; text: [ecard.modelData.album || "", ecard.modelData.year ? String(ecard.modelData.year) : ""].filter(x => x).join(" · "); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        StyledText { width: parent.width; visible: !!(ecard.modelData.sharer && ecard.modelData.sharer.name); text: ecard.modelData.sharer ? "Shared by " + ecard.modelData.sharer.name : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    }
                    MouseArea {
                        id: ema
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: essentialsDeck.openAt(ecard.index)
                    }
                }
            }
            StyledText {
                visible: root.essentialsHidden
                text: "Essentials are hidden. Use the menu to show them."
                color: Theme.onSurfaceVariant
            }
            // Roon's "For you" call to action (strip_foryou_cta): what she hasn't shared yet.
            Row {
                readonly property var fy: root.essentials.forYou || ({})
                visible: !root.essentialsHidden && (fy.count || 0) > 0
                spacing: Ui.spacingM
                StyledText { text: parent.fy.headline || ""; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                LinkText { text: "Share your favorite parts \u2192"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter; onActivated: { Roon.muse("dropsCreateLoad", { dark: !Theme.isLight, compact: Ui.compact }); essentialsDrops.open(); } }
            }
            EssentialsDeck { id: essentialsDeck; onOpenAlbum: key => root.openAlbum(key) }
            DropsInfoDialog { id: essentialsDrops }
        }

        // Upcoming concerts (Songkick events through the Core): each row opens the event page.
        Column {
            id: concertsBox
            readonly property var rows: root.concerts.all && root.concerts.all.length ? root.concerts.all : (root.concerts.featured || [])
            readonly property var featuredIds: (root.concerts.featured || []).map(c => c.id)
            property bool showAll: false
            visible: root.concerts.loading === false && !root.concerts.failed
            width: parent.width
            spacing: Ui.spacingS
            StyledText { text: "Upcoming Concerts"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium }
            StyledText { visible: concertsBox.rows.length === 0; text: "No upcoming concerts"; color: Theme.onSurfaceVariant }
            Repeater {
                model: concertsBox.showAll ? concertsBox.rows : concertsBox.rows.slice(0, 4)
                delegate: ListRow {
                    id: crow
                    required property var modelData
                    width: concertsBox.width
                    height: 64
                    first: true; last: true
                    onClicked: if (modelData.url) Ui.openExternal(modelData.url)
                    Rectangle {
                        id: dateBadge
                        x: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter
                        width: 48; height: 48; radius: Theme.radius("m")
                        color: Theme.secondaryContainer
                        Column {
                            anchors.centerIn: parent
                            StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: Qt.formatDate(new Date(crow.modelData.date), "MMM").toUpperCase(); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSecondaryContainer }
                            StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: Qt.formatDate(new Date(crow.modelData.date), "d"); font.weight: Ui.fontWeightMedium; color: Theme.onSecondaryContainer }
                        }
                    }
                    Column {
                        anchors.left: dateBadge.right; anchors.leftMargin: Ui.spacingM
                        anchors.right: tags.left; anchors.rightMargin: Ui.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: crow.modelData.name || ""; font.weight: Ui.fontWeightMedium; font.strikeout: !!crow.modelData.canceled }
                        StyledText { width: parent.width; text: [crow.modelData.venue || "", crow.modelData.location || ""].filter(x => x).join(" · "); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    }
                    Row {
                        id: tags
                        anchors.right: parent.right; anchors.rightMargin: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Ui.spacingS
                        DChip { visible: !!crow.modelData.canceled; text: "Canceled" }
                        DChip { visible: concertsBox.featuredIds.indexOf(crow.modelData.id) >= 0; text: "Featured" }
                    }
                }
            }
            DButton {
                visible: concertsBox.rows.length > 4
                variant: "text"
                text: concertsBox.showAll ? "Show fewer" : "Show all " + concertsBox.rows.length
                onClicked: concertsBox.showAll = !concertsBox.showAll
            }
        }

        // Genre chips (Roon's artist genres: POP/ROCK, etc., each opens its genre page).
        Flow {
            width: parent.width
            spacing: Ui.spacingS
            visible: (root.artist.genres || []).length > 0 || (root.artist.tags || []).length > 0 || (root.artist.composerTags || []).length > 0
            Repeater {
                model: root.artist.genres || []
                delegate: DChip { required property string modelData; text: modelData; onClicked: root.openGenre(modelData) }
            }
            // The artist's tags and, on a composer, the composer tags (artist.tags, composerTags).
            Repeater {
                model: (root.artist.tags || []).concat(root.artist.composerTags || [])
                delegate: DChip { required property var modelData; text: modelData.name || ""; onClicked: Window.window.openTag(modelData.key) }
            }
        }
        // Facts (Roon's Overview row): Born/Formed, Also known as, Member of, Around the web.
        // On a phone they live in the Info tab.
        Flow {
            width: parent.width
            spacing: Ui.spacingXL
            visible: !Ui.compact && !!(root.artist.born || root.artist.died || root.artist.aka || (root.artist.memberOf || []).length || (root.artist.links || []).length)
            component Fact: Column {
                property string label
                property string value
                visible: value !== ""
                StyledText { text: parent.label; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                StyledText { text: parent.value; font.pixelSize: Ui.fontSizeMedium }
            }
            Fact { label: root.artist.isGroup ? "Formed" : "Born"; value: [root.artist.born || "", root.artist.from || ""].filter(x => x).join(" · ") }
            Fact { label: root.artist.isGroup ? "Disbanded" : "Died"; value: [root.diedText(root.artist), root.artist.diedPlace || ""].filter(x => x).join(" · ") }
            // Roon's relatives: Married to, Parent of, Child of, Sibling of, Studied with, Members of ...
            Repeater {
                model: (root.artist.relatives || []).filter(r => r.heading !== "Member of")
                delegate: Column {
                    required property var modelData
                    StyledText { text: modelData.heading; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                    CreditLine { width: Math.min(implicitWidth, 360); wrapMode: Text.NoWrap; people: modelData.people || []; fontSize: Ui.fontSizeMedium; onOpenArtist: key => root.openArtist(key) }
                }
            }
            Fact { label: "Also known as"; value: root.artist.aka || "" }
            Column {
                visible: (root.artist.memberOf || []).length > 0
                StyledText { text: "Member of"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                CreditLine { width: Math.min(implicitWidth, 360); wrapMode: Text.NoWrap; people: root.artist.memberOf || []; fontSize: Ui.fontSizeMedium; onOpenArtist: key => root.openArtist(key) }
            }
            Column {
                visible: (root.artist.links || []).length > 0
                spacing: Ui.spacingXS
                StyledText { text: "Around the web"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                // Each link says where it goes: Material Symbols has no brand marks, so a bare
                // icon left most links as the same globe. The site's name is the label.
                Flow {
                    // A Flow's implicit width is its widest row, so give it the room it may use.
                    width: Math.min(560, overview.width)
                    spacing: Ui.spacingXS
                    Repeater {
                        model: root.artist.links || []
                        delegate: DChip {
                            required property string modelData
                            readonly property string host: modelData.replace(/^https?:\/\/(www\.)?/, "").split("/")[0].toLowerCase()
                            readonly property var site: {
                                const known = [["wikipedia.org", "Wikipedia", "menu_book"], ["youtube.com", "YouTube", "smart_display"],
                                               ["youtu.be", "YouTube", "smart_display"], ["x.com", "X", "alternate_email"],
                                               ["twitter.com", "X", "alternate_email"], ["instagram.com", "Instagram", "photo_camera"],
                                               ["facebook.com", "Facebook", "groups"], ["tiktok.com", "TikTok", "music_video"],
                                               ["soundcloud.com", "SoundCloud", "graphic_eq"], ["bandcamp.com", "Bandcamp", "album"],
                                               ["nicovideo.jp", "niconico", "smart_display"], ["spotify.com", "Spotify", "music_note"],
                                               ["apple.com", "Apple Music", "music_note"], ["discogs.com", "Discogs", "album"],
                                               ["musicbrainz.org", "MusicBrainz", "database"], ["allmusic.com", "AllMusic", "library_music"],
                                               ["linktr.ee", "Linktree", "link"], ["qobuz.com", "Qobuz", "music_note"], ["tidal.com", "TIDAL", "music_note"], ["pixiv.net", "pixiv", "brush"], ["bsky.app", "Bluesky", "alternate_email"]];
                                const k = known.find(s => host === s[0] || host.endsWith("." + s[0]));
                                return k ? { name: k[1], icon: k[2] } : { name: host, icon: "public" };
                            }
                            text: site.name
                            iconName: site.icon
                            onClicked: Ui.openExternal(modelData)
                        }
                    }
                }
            }
        }

        // Bio: the user's editorial sources in order (Roon's Overview; the Info tab on a phone).
        EditorialCard {
            visible: !Ui.compact
            onOpenAlbum: key => root.openAlbum(key)
            width: parent.width
            texts: root.artist.bioSources || []
            onOpenArtist: key => root.openArtist(key)
        }
        // "Mentioned in this biography": the artists and albums the biography links to.
        Column {
            readonly property var firstBio: (root.artist.bioSources || [])[0]
            readonly property var mentions: firstBio ? (firstBio.mentions || []) : []
            visible: mentions.length > 0
            width: parent.width
            spacing: Ui.spacingS
            StyledText { text: "Mentioned in this biography"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
            Flow {
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: parent.parent.mentions
                    delegate: DChip {
                        required property var modelData
                        iconName: modelData.kind === "album" ? "album" : "person"
                        text: modelData.name
                        onClicked: modelData.kind === "album" ? root.openAlbum(modelData.key) : root.openArtist(modelData.key)
                    }
                }
            }
        }

        // Roon's "Tracks · Popular": the artist's most played recordings, library and streaming.
        Column {
            visible: (root.artist.popularTracks || []).length + (root.artist.libraryTracks || []).length > 0
            width: parent.width
            spacing: Ui.spacingS
            id: topTracks
            property string which: "popular"
            readonly property var rows: which === "popular" ? (root.artist.popularTracks || []) : (root.artist.libraryTracks || [])
            Row {
                spacing: Ui.spacingL
                StyledText { text: "Tracks"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                ConnectedButtonGroup {
                    anchors.verticalCenter: parent.verticalCenter
                    buttonHeight: Ui.buttonHeightXS
                    value: topTracks.which
                    options: [{ text: "Popular", value: "popular" }].concat((root.artist.libraryTracks || []).length ? [{ text: "My library", value: "library" }] : [])
                    onSelected: v => topTracks.which = v
                }
                // component_artist_toptracks: the whole list ("Popular tracks by" / "Top tracks in my library by").
                DButton {
                    visible: topTracks.rows.length > 6
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "View all"
                    onClicked: root.openPeople((topTracks.which === "popular" ? "Popular tracks by " : "Top tracks in my library by ") + (root.artist.name || ""),
                                               topTracks.rows.map(r => Object.assign({ kind: "track", subtitle: r.artist || "", detail: r.album || "" }, r)))
                }
                // menu_artist_view_all: the Tracks / My Albums browsers with this performer as their Focus.
                DButton {
                    id: viewAllBtn
                    visible: !!root.artist.oid
                    anchors.verticalCenter: parent.verticalCenter
                    variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: "View all"; iconName: "arrow_drop_down"; iconTrailing: true
                    onClicked: viewAllMenu.open()
                    DMenu {
                        id: viewAllMenu
                        y: viewAllBtn.height
                        items: [{ text: "View all tracks", icon: "music_note", action: "tracks" }, { text: "View all albums", icon: "album", action: "albums" }]
                        onTriggered: a => {
                            const f = [{ column: "performers", id: String(root.artist.oid), text: root.artist.name || "", exclude: false }];
                            if (a === "albums") Roon.setAlbumsView({ focus: f, favorites: false, filter: "" });
                            else Roon.setBrowserView("tracks", { focus: f, favorites: false, filter: "" });
                            Window.window.navigate(a, {});
                        }
                    }
                }
            }
            Grid {
                id: popGrid
                width: parent.width
                columns: width > 1100 ? 3 : width > 700 ? 2 : 1
                columnSpacing: Ui.spacingS
                rowSpacing: 2
                Repeater {
                    model: topTracks.rows.slice(0, 6)
                    delegate: ListRow {
                        id: pt
                        required property var modelData
                        required property int index
                        width: (popGrid.width - popGrid.columnSpacing * (popGrid.columns - 1)) / popGrid.columns
                        height: 64
                        first: true; last: true
                        selected: !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                        onClicked: Roon.trackAction(modelData.oid, "now")
                        menuKind: "track"
                        menuOid: modelData.oid || ""
                        menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "" })
                        CoverArt { id: ptc; width: 44; height: 44; anchors.verticalCenter: parent.verticalCenter; imageKey: pt.modelData.image || ""; requestSize: 100; radius: Theme.radius("s") }
                        Column {
                            anchors.left: ptc.right; anchors.leftMargin: Ui.spacingM
                            anchors.right: ptl.left; anchors.rightMargin: Ui.spacingS
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: pt.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                            StyledText { width: parent.width; text: pt.modelData.detail ? "on " + pt.modelData.detail : ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                        StyledText { id: ptl; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: Ui.formatTime(pt.modelData.length); color: Theme.onSurfaceVariant; font.features: { "tnum": 1 } }
                    }
                }
            }
        }

        // Roon's Overview library sections: "Albums in my library" (the MainAlbums group) and
        // "More from my library" ("From my library" without main albums) with one tab per other
        // group. Both come from BrowsePerformerAlbums(RequireInLibrary, no equivalence dedup), so
        // they show the library copies ("Neko Hacker Ⅲ: あたらしい") where DISCOGRAPHY may show
        // the streaming one. Roon's tabs are Singles & EPs / Appearances / Compilations: albums
        // grouped "with <collaborator>" go under Appearances (the Core moves them out of it).
        readonly property var libGroups: root.artist.libraryGroups || []
        readonly property var libMain: { for (const g of libGroups) if (g.type === "MainAlbums") return g.albums; return []; }
        readonly property var libTabs: {
            const tabs = [];
            const byTitle = {};
            for (const g of libGroups) {
                if (g.type === "MainAlbums")
                    continue;
                const title = g.type === "WithCollaboratorAlbums" ? "Appearances" : g.title;
                if (!byTitle[title]) { byTitle[title] = { text: title, value: title, albums: [] }; tabs.push(byTitle[title]); }
                byTitle[title].albums = byTitle[title].albums.concat(g.albums);
            }
            const order = ["Singles & EPs", "Appearances", "Compilations"];
            return tabs.sort((a, b) => (order.indexOf(a.text) + 1 || 99) - (order.indexOf(b.text) + 1 || 99));
        }
        // Roon's "Sort by" (Popularity, Release date, Title) with its direction, and Show more / Show less. The Core
        // sorts (artistLibrarySort reloads libraryGroups in that order): the rows below are shown as given.
        // Defaults as loomd's: Popularity descending, the others ascending.
        // The order loomd keeps (prop artistLibrarySort), so every client shows the same choice.
        function libSortOf(m) { return m && m.sort ? m.sort : "Popularity"; }
        function libAscOf(m) { return m && m.ascending !== undefined ? !!m.ascending : false; }
        readonly property string libSort: libSortOf(Roon.artistLibrarySort)
        readonly property bool libAsc: libAscOf(Roon.artistLibrarySort)
        property bool libOpen: false
        function setLibSort(sort, asc) {
            Roon.muse("artistLibrarySort", { sort: sort, ascending: asc });
        }
        Column {
            visible: overview.libMain.length > 0
            width: parent.width
            spacing: Ui.spacingM
            Row {
                spacing: Ui.spacingM
                StyledText { text: "Albums in my library"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                ChoiceField {
                    fieldWidth: 160
                    value: overview.libSort
                    options: [{ value: "Popularity", label: "Popularity" }, { value: "ReleaseDate", label: "Release date" }, { value: "Title", label: "Title" }]
                    onChoose: v => overview.setLibSort(v, v !== "Popularity")
                }
                DIconButton { icon: overview.libAsc ? "arrow_upward" : "arrow_downward"; tooltip: "Direction"; onClicked: overview.setLibSort(overview.libSort, !overview.libAsc) }
                DButton {
                    visible: overview.libMain.length > 12
                    variant: "text"; buttonHeight: Ui.buttonHeightXS
                    text: overview.libOpen ? "Show less" : "Show more"
                    onClicked: overview.libOpen = !overview.libOpen
                }
            }
            Flow {
                width: parent.width
                spacing: root.gap
                Repeater {
                    model: overview.libMain.slice(0, overview.libOpen ? 100000 : 12)
                    delegate: AlbumCell {
                        required property var modelData
                        width: root.cell
                        imageKey: modelData.image || ""
                        title: modelData.title || ""
                        subtitle: modelData.artist || ""
                        detail: modelData.format || ""
                        compilation: !!modelData.compilation; row: modelData; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick
                        onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key })
                        playable: true
                        onPlayClicked: Roon.playAlbum(modelData.key, "now")
                    }
                }
            }
        }
        Carousel {
            id: moreLib
            property string which: ""
            readonly property var current: { for (const t of overview.libTabs) if (t.value === which) return t; return overview.libTabs[0] || { albums: [] }; }
            width: parent.width
            visible: overview.libTabs.length > 0
            title: overview.libMain.length > 0 ? "More from my library" : "From my library"
            itemWidth: 184
            itemHeight: 184 + 72
            headerExtra: ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightXS
                options: overview.libTabs
                value: moreLib.current.value
                onSelected: v => moreLib.which = v
            }
            model: moreLib.current.albums
            delegate: Item {
                required property var modelData
                width: 184; height: 184 + 72
                AlbumCell { width: parent.width; imageKey: modelData.image || ""; title: modelData.title || ""; subtitle: modelData.artist || ""; detail: modelData.format || ""; compilation: !!modelData.compilation; row: modelData; rating: modelData.rating !== undefined ? modelData.rating : -1; isPick: !!modelData.isPick; onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key }); playable: true; onPlayClicked: Roon.playAlbum(modelData.key, "now") }
            }
        }

        // Composer: "Compositions in my library" (Roon: cards in a 2-col grid, title + "Composed 1742").
        Column {
            visible: (root.artist.libraryWorks || []).length > 0
            width: parent.width
            spacing: Ui.spacingM
            StyledText { text: "Compositions in your library"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium }
            Grid {
                id: libWorks
                width: parent.width
                columns: width > 700 ? 2 : 1
                columnSpacing: Ui.spacingL
                rowSpacing: Ui.spacingL
                Repeater {
                    model: root.artist.libraryWorks || []
                    delegate: WorkCard {
                        required property var modelData
                        width: (libWorks.width - libWorks.columnSpacing * (libWorks.columns - 1)) / libWorks.columns
                        work: modelData
                        onClicked: worksSel.active ? worksSel.toggle(String(modelData.oid || ""), { oid: String(modelData.oid || "") }) : root.openWork(modelData.key); menuKind: "work"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.year || "" })
                        color: worksSel.active && worksSel.ticked(String(modelData.oid || "")) ? Theme.secondaryContainer : Theme.surfaceContainerLow
                    }
                }
            }
        }

        // Overview sections (Roon's Recommended albums / Latest / Key members / Similar artists).
        component AlbumShelf: Carousel {
            id: shelf
            property var rows: []
            property string moreTitle: ""
            showMore: moreTitle !== "" && rows.length > 0
            onMoreClicked: root.openPeople(moreTitle, rows.map(r => Object.assign({ kind: "album" }, r)))
            width: parent ? parent.width : 0
            visible: rows.length > 0
            itemWidth: 184
            itemHeight: 184 + 72
            model: rows
            delegate: Item {
                required property var modelData
                width: 184; height: 184 + 72
                AlbumCell { width: parent.width; imageKey: modelData.image || ""; title: modelData.title || ""; subtitle: modelData.artist || ""; detail: modelData.format || ""; onClicked: root.openAlbum(modelData.key); menuKind: "album"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key }); playable: true; onPlayClicked: Roon.playAlbum(modelData.key, "now") }
            }
        }
        component PeopleShelf: Carousel {
            id: pshelf
            property var rows: []
            property string moreTitle: ""
            property bool composerFilter: false
            showMore: moreTitle !== "" && rows.length > 0
            onMoreClicked: root.openPeople(moreTitle, rows.map(r => Object.assign({ kind: "artist" }, r)))
            width: parent ? parent.width : 0
            visible: rows.length > 0
            itemWidth: 160
            itemHeight: 160 + 60
            model: rows
            delegate: Item {
                required property var modelData
                width: 160; height: 160 + 60
                AlbumCell { width: parent.width; circle: true; imageKey: modelData.image || ""; title: modelData.title || modelData.name || ""; subtitle: modelData.subtitle || ""; onClicked: pshelf.composerFilter ? root.openArtistAt(modelData.key, { tab: "discography", recordings: true, focus: [{ column: "composers", id: String(root.artist.oid || ""), text: root.artist.name || "", exclude: false }] }) : root.openArtist(modelData.key); menuKind: "artist"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.name || modelData.title || "", image: modelData.image || "", round: true }) }
            }
        }
        component ReleaseShelf: Carousel {
            property var rows: []
            width: parent ? parent.width : 0
            visible: rows.length > 0
            itemWidth: 360
            itemHeight: 168
            model: rows
            delegate: Rectangle {
                id: rcard
                required property var modelData
                width: 360; height: 168
                radius: Theme.radius("l")
                color: Theme.surfaceContainerLow
                StateLayer { radius: rcard.radius; hovered: rca.containsMouse; pressed: rca.pressed }
                CoverArt {
                    id: rcardCover
                    anchors.right: parent.right; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter
                    width: 128; height: 128; imageKey: rcard.modelData.image || ""; radius: Theme.radius("m")
                }
                Column {
                    anchors.left: parent.left; anchors.leftMargin: Ui.spacingL
                    anchors.right: rcardCover.left; anchors.rightMargin: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    StyledText { width: parent.width; text: rcard.modelData.artist || ""; font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text); font.pixelSize: Ui.fontSizeXLarge; renderType: Text.QtRendering }
                    StyledText { width: parent.width; text: rcard.modelData.title || ""; font.pixelSize: Ui.fontSizeLarge }
                    StyledText { width: parent.width; text: rcard.modelData.date || ""; color: Theme.onSurfaceVariant }
                    StyledText { width: parent.width; visible: !!rcard.modelData.review; text: rcard.modelData.review || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; maximumLineCount: 2 }
                }
                MouseArea { id: rca; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.openAlbum(rcard.modelData.key) }
            }
        }

        ReleaseShelf { title: "New releases for fans of " + (root.artist.name || ""); rows: root.artist.newReleases || [] }
        // performer_recommended_albums: tabs Recommended / Latest / Appearances (when they have items) and "Discography".
        Column {
            id: recTabs
            readonly property var tabs: [["Recommended", root.artist.recommended || []], ["Latest", root.artist.latest || []], ["Appearances", root.artist.appearsOn || []]].filter(t => t[1].length > 0)
            property string pick: ""
            readonly property var cur: tabs.find(t => t[0] === pick) || tabs[0] || ["", []]
            visible: tabs.length > 0
            width: overview.width
            spacing: Ui.spacingS
            Row {
                spacing: Ui.spacingM
                ConnectedButtonGroup {
                    buttonHeight: Ui.buttonHeightXS
                    value: recTabs.cur[0]
                    options: recTabs.tabs.map(t => ({ text: t[0], value: t[0] }))
                    onSelected: v => recTabs.pick = v
                }
                DButton { variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "Discography"; onClicked: root.tab = "discography" }
            }
            AlbumShelf { title: ""; rows: recTabs.cur[1] }
        }
        // Composer overview (Roon's composer page): Notable compositions by form, then the people.
        Repeater {
            model: root.artist.worksByForm || []
            delegate: Carousel {
                id: formShelf
                required property var modelData
                width: overview.width
                title: "Notable " + root.plural(modelData.form || "composition").toLowerCase()
                itemWidth: Math.min(360, (width - Ui.spacingL) / 2)
                itemHeight: 104
                model: modelData.works
                delegate: WorkCard {
                    required property var modelData
                    width: formShelf.itemWidth
                    height: formShelf.itemHeight
                    work: modelData
                    onClicked: root.openWork(modelData.key); menuKind: "work"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.year || "" })
                }
            }
        }
        PeopleShelf { title: "Similar composers"; rows: root.artist.similarComposers || [] }
        // A composer's top people open at their Recordings, filtered to this composer.
        PeopleShelf { title: "Top conductors"; moreTitle: "Top conductors of " + (root.artist.name || ""); rows: root.artist.topConductors || []; composerFilter: true }
        PeopleShelf { title: "Top performers"; moreTitle: "Top performers of " + (root.artist.name || ""); rows: root.artist.topPerformers || []; composerFilter: true }

        PeopleShelf { title: "Members"; rows: root.artist.members || [] }
        PeopleShelf { title: "Similar artists"; rows: root.artist.similar || [] }
        // "In their prime" (heyday_albums): the start - end years, the albums, a view-all by year.
        AlbumShelf {
            readonly property var h: root.artist.heyday || ({})
            title: (h.title || "In their prime") + " " + (root.artist.name || "") + (h.startYear ? " (" + h.startYear + "-" + (h.endYear || "") + ")" : "")
            moreTitle: (h.title || "In their prime") + " " + (root.artist.name || "")
            rows: h.albums || []
        }
        // "Groups formed in" / "Artists born in" + the place (performer_also_from).
        PeopleShelf {
            readonly property var a: root.artist.alsoFrom || ({})
            title: a.title || ""
            moreTitle: a.title || ""
            rows: (a.people || []).map(p => Object.assign({ subtitle: p.dateText || "" }, p))
        }
        // Featured collaboration and "Performing the music of" (one-box strips of people and tracks).
        PeopleShelf {
            readonly property var f: root.artist.featuredCollaboration || ({})
            title: "Featured collaboration"
            moreTitle: (f.tracks || []).length ? "" : "Featured collaboration"
            rows: f.people || []
        }
        Repeater {
            model: [["Featured collaboration", (root.artist.featuredCollaboration || {}).tracks || []],
                    [(root.artist.coveredPerformer || {}).title || "", (root.artist.coveredPerformer || {}).tracks || []]]
            delegate: Column {
                required property var modelData
                visible: modelData[1].length > 0 && modelData[0] !== ""
                width: overview.width
                spacing: Ui.spacingS
                Row {
                    spacing: Ui.spacingL
                    StyledText { text: modelData[0]; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
                    DButton {
                        variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "View all"
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: root.openPeople(modelData[0], modelData[1].map(r => Object.assign({ kind: "track", subtitle: r.artist || "", detail: r.album || "" }, r)))
                    }
                }
                Repeater {
                    model: modelData[1].slice(0, 4)
                    delegate: ListRow {
                        required property var modelData
                        required property int index
                        width: overview.width
                        height: 56
                        first: true; last: true
                        onClicked: Roon.trackAction(modelData.oid, "now")
                        menuKind: "track"; menuOid: modelData.oid || ""; menuHint: ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "" })
                        CoverArt { id: ftc; width: 40; height: 40; anchors.verticalCenter: parent.verticalCenter; imageKey: modelData.image || ""; radius: Theme.radius("s") }
                        Column {
                            anchors.left: ftc.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: modelData.title || ""; font.weight: Ui.fontWeightMedium }
                            StyledText { width: parent.width; text: modelData.artist || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                    }
                }
            }
        }
        // Related artists (onebox_related and its view-all sections: Influences, Followers, Collaborated with, ...).
        Repeater {
            model: root.artist.related || []
            delegate: PeopleShelf {
                required property var modelData
                width: overview.width
                title: modelData.heading || ""
                moreTitle: modelData.heading || ""
                rows: modelData.people || []
            }
        }
        }
    }
    // Roon's pinned title bar (scrolls back to the top).
    PinnedTitle { flick: root; title: root.artist.name || ""; threshold: 420 }
}
