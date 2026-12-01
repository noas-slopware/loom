import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Artist page, Roon's: a 16:7 banner (or a portrait) with the name, native name and where from;
// Play split, heart, Listen Later, ⋮; tabs Overview / Discography / Compositions. Overview: facts,
// bio, Tracks (Popular | My library), library albums, recommendations, composer sections, people.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string tab: "overview"
    property string trackTab: ""
    property bool tracksExpanded: false

    readonly property bool current: !navArgs || !navArgs.key || String(Roon.artist.key || "") === String(navArgs.key)
    readonly property var ar: current ? (Roon.artist || ({})) : ({})
    readonly property bool loaded: !!ar.name
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property bool hasBanner: !!ar.banner && bannerImage.status !== Image.Error   // a banner the Core can't serve falls back to the portrait hero

    title: ar.name || "Artist"

    function reload() {
        if (navArgs && navArgs.key)
            Roon.openArtist(String(navArgs.key));
        else if (navArgs && navArgs.oid)
            Roon.openArtist("", String(navArgs.oid));
    }
    // A page opened by object id learns its PerformerId once the artist lands, so coming back to it asks for the same artist.
    property string startKey: ""
    Connections {
        target: Roon
        function onArtistChanged() {
            const k = String(Roon.artist.key || "");
            if (navArgs && navArgs.oid && !navArgs.key && k !== "" && k !== page.startKey && Router.window)
                Router.window.setArgs({ key: k, oid: navArgs.oid, tab: page.tab });
        }
    }
    function selectTab(id) {
        if (id === tab)
            return;
        tab = id;
        Router.window.setArgs({ key: navArgs ? navArgs.key : "", tab: id });
        if (flickable)
            flickable.contentY = 0;
    }
    onNavArgsChanged: {
        const t = navArgs && navArgs.tab ? String(navArgs.tab) : "";
        if (t !== "")
            tab = t;
    }

    // ---------------------------------------------------------------- data
    // The Notable <form> shelves rebuild only when their content changes (the artist map is replaced on every section that lands).
    readonly property string formsKey: JSON.stringify((ar.worksByForm || []).map(f => [f.form, (f.works || []).length, ((f.works || [])[0] || {}).key]))
    property var forms: []
    onFormsKeyChanged: forms = ar.worksByForm || []
    Component.onCompleted: { forms = ar.worksByForm || []; startKey = String(Roon.artist.key || ""); }
    // Screenshot hook ("artist@shotWorksBar@2"): the Compositions tab with n compositions ticked.
    function shotWorksBar(n) {
        tab = "compositions";
        worksSel.active = true;
        const w = ar.works || [];
        for (let i = 0; i < Math.min(Number(n) || 2, w.length); ++i) worksSel.toggle(String(w[i].oid || ""), i);
    }
    readonly property var popularTracks: ar.popularTracks || []
    readonly property var libraryTracks: ar.libraryTracks || []
    readonly property string shownTrackTab: trackTab !== "" ? trackTab : (popularTracks.length > 0 ? "popular" : "library")
    readonly property var trackRows: shownTrackTab === "popular" ? popularTracks : libraryTracks

    // Roon's Overview library sections: "Albums in my library" (the MainAlbums group) and
    // "More from my library" with one tab per other group (Singles & EPs / Appearances / Compilations).
    readonly property var libGroups: ar.libraryGroups || []
    readonly property var libMain: { for (const g of libGroups) if (g.type === "MainAlbums") return g.albums || []; return []; }
    readonly property var libTabs: {
        const byTitle = {}, tabs = [];
        for (const g of libGroups) {
            if (g.type === "MainAlbums")
                continue;
            const title = g.type === "WithCollaboratorAlbums" ? "Appearances" : g.title;
            if (!byTitle[title]) {
                byTitle[title] = { id: title, label: title, albums: [] };
                tabs.push(byTitle[title]);
            }
            byTitle[title].albums = byTitle[title].albums.concat(g.albums || []);
        }
        const order = ["Singles & EPs", "Appearances", "Compilations"];
        return tabs.sort((x, y) => (order.indexOf(x.label) + 1 || 99) - (order.indexOf(y.label) + 1 || 99));
    }

    // Compositions: Roon's orderings (WorkOrderingFactory) and their default directions, plus the
    // catalogue numbers this performer's works carry ("HWV number").
    readonly property var worksView: ar.worksView || ({})
    readonly property var workSorts: [{ text: "Composition date", value: "CompositionDate", asc: true },
                                      { text: "Popularity", value: "Popularity", asc: false },
                                      { text: "Title", value: "Title", asc: true }]
        .concat((ar.catalogSystems || []).map(c => ({ text: c + " number", value: "CatalogNumber:" + c, asc: true })))
    readonly property string workSortValue: worksView.ordering === "CatalogNumber" ? "CatalogNumber:" + worksView.catalog : (worksView.ordering || "Popularity")
    readonly property var workSort: workSorts.find(s => s.value === workSortValue) || workSorts[1]
    readonly property bool worksAscending: worksView.ascending === undefined || worksView.ascending === null ? workSort.asc : !!worksView.ascending
    function changeWorks(delta) {
        const v = Object.assign({}, worksView);
        for (const k in delta) {
            if (delta[k] === undefined)
                delete v[k];
            else
                v[k] = delta[k];
        }
        Roon.setArtistWorksView(v);
    }
    function maybeMoreWorks() {
        if (tab === "compositions" && ar.worksMore && !ar.worksLoading && flickable
                && flickable.contentY + flickable.height > flickable.contentHeight - 800)
            Roon.moreArtistWorks();
    }
    Connections {
        target: page.flickable
        function onContentYChanged() { page.maybeMoreWorks(); }
        function onContentHeightChanged() { page.maybeMoreWorks(); }
    }
    function plural(form) {
        if (/[^aeiou]y$/i.test(form)) return form.slice(0, -1) + "ies";
        if (/(s|x|ch|sh)$/i.test(form)) return form + "es";
        return form + "s";
    }
    function people(list) {
        return (list || []).map(p => typeof p === "string" ? { name: p } : p);
    }
    readonly property var siteNames: [
        ["wikipedia.org", "Wikipedia", "accessories-dictionary"], ["youtube.com", "YouTube", "video-x-generic"],
        ["youtu.be", "YouTube", "video-x-generic"], ["nicovideo.jp", "niconico", "video-x-generic"],
        ["tiktok.com", "TikTok", "video-x-generic"], ["x.com", "X", "user-group-properties"],
        ["twitter.com", "X", "user-group-properties"], ["instagram.com", "Instagram", "user-group-properties"],
        ["facebook.com", "Facebook", "user-group-properties"], ["bsky.app", "Bluesky", "user-group-properties"],
        ["soundcloud.com", "SoundCloud", "folder-music"], ["bandcamp.com", "Bandcamp", "folder-music"],
        ["spotify.com", "Spotify", "folder-music"], ["apple.com", "Apple Music", "folder-music"],
        ["qobuz.com", "Qobuz", "folder-music"], ["tidal.com", "TIDAL", "folder-music"],
        ["discogs.com", "Discogs", "media-optical"], ["musicbrainz.org", "MusicBrainz", "media-optical"],
        ["allmusic.com", "AllMusic", "media-optical"], ["pixiv.net", "pixiv", "applications-graphics"],
        ["linktr.ee", "Linktree", "globe"]]

    component SectionHeading: Kirigami.Heading {
        Layout.fillWidth: true
        level: 2
        elide: Text.ElideRight
    }
    component Fact: ColumnLayout {
        property string label
        property string value
        visible: value !== ""
        spacing: 0
        Controls.Label { text: parent.label; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
        Controls.Label { Layout.maximumWidth: Kirigami.Units.gridUnit * 20; text: parent.value; wrapMode: Text.Wrap }
    }
    component HeroTexts: ColumnLayout {
        property color fg: Kirigami.Theme.textColor
        property color fgDim: Kirigami.Theme.disabledTextColor
        spacing: Kirigami.Units.smallSpacing
        Kirigami.Heading {
            Layout.fillWidth: true
            level: 1
            text: page.loaded ? page.ar.name : "Loading the artist…"
            color: parent.fg
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !!page.ar.nativeName && page.ar.nativeName !== page.ar.name
            text: page.ar.nativeName || ""
            color: parent.fgDim
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: text !== ""
            text: [page.ar.from || "", page.ar.country || ""].filter((s, i, all) => s !== "" && !(i === 1 && all[0].indexOf(s) >= 0)).join(" · ")
            color: parent.fgDim
            elide: Text.ElideRight
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 1.5

        // ------------------------------------------------------------ hero
        Item {
            id: banner
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(width * 7 / 16, Kirigami.Units.gridUnit * 22)
            visible: page.hasBanner
            CoverImage {
                id: bannerImage
                anchors.fill: parent
                imageKey: page.ar.banner || ""
                aspect: "16by7"
                requestSize: 1600
                radius: Kirigami.Units.cornerRadius * 2
                fallbackIcon: "view-media-artist"
            }
            Rectangle {
                anchors.fill: parent
                radius: Kirigami.Units.cornerRadius * 2
                gradient: Gradient {
                    GradientStop { position: 0.35; color: "transparent" }
                    GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.74) }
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
        GridLayout {
            Layout.fillWidth: true
            visible: !page.hasBanner
            columns: page.narrow ? 1 : 2
            columnSpacing: Kirigami.Units.gridUnit * 1.5
            rowSpacing: Kirigami.Units.largeSpacing
            PersonAvatar {
                Layout.alignment: page.narrow ? Qt.AlignHCenter : Qt.AlignVCenter
                Layout.preferredWidth: Kirigami.Units.gridUnit * (page.narrow ? 9 : 11)
                Layout.preferredHeight: Layout.preferredWidth
                name: page.ar.name || ""
                imageKey: page.ar.image || ""
                requestSize: 480
            }
            HeroTexts {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: page.loaded
            spacing: Kirigami.Units.smallSpacing
            PlaySplitButton {
                kind: "artist"
                hows: ["now", "shuffle", "next", "queue", "radio"]
                onPlay: how => Roon.playArtist(how)
            }
            HeroHeart {
                on: !!page.ar.favorite
                onClicked: Roon.itemAction("artist", "", on ? "unfavorite" : "favorite")
            }
            Controls.ToolButton {
                icon.name: "chronometer"
                text: "Listen Later"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Roon.itemAction("artist", "", "listenLater")
            }
            Controls.ToolButton {
                icon.name: "overflow-menu"
                text: "More"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Router.window.openContextMenu("artist", "", { context: "artistPage", header: true, title: page.ar.name || "", image: page.ar.image || "", round: true })
            }
        }

        PageTabs {
            Layout.fillWidth: true
            currentId: page.tab
            tabs: [
                { id: "overview", label: "Overview" },
                { id: "discography", label: "Discography" },
                { id: "compositions", label: "Compositions", visible: !!page.ar.hasWorks }
            ]
            onSelected: id => page.selectTab(id)
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !page.loaded
            running: visible
        }

        // ------------------------------------------------------------ Overview
        ColumnLayout {
            id: overview
            Layout.fillWidth: true
            visible: page.tab === "overview" && page.loaded
            spacing: Kirigami.Units.largeSpacing * 1.5

            Flow {
                Layout.fillWidth: true
                visible: (page.ar.genres || []).length > 0
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.ar.genres || []
                    delegate: Kirigami.Chip {
                        required property string modelData
                        text: modelData
                        closable: false
                        onClicked: Router.go("genre", modelData)
                    }
                }
            }

            EssentialsStrip {
                Layout.fillWidth: true
                enabledSetting: Roon.prefs.showEssentials !== false
            }

            Flow {
                id: facts
                Layout.fillWidth: true
                spacing: Kirigami.Units.gridUnit * 1.5
                visible: !!(page.ar.born || page.ar.from || page.ar.died || page.ar.aka
                            || (page.ar.memberOf || []).length || (page.ar.members || []).length || (page.ar.links || []).length)
                Fact { label: page.ar.isGroup ? "Formed" : "Born"; value: [page.ar.born || "", page.ar.from || ""].filter(x => x).join(" · ") }
                Fact { label: "Died"; value: [page.ar.died || "", page.ar.diedPlace || ""].filter(x => x).join(" · ") }
                Fact { label: "Also known as"; value: page.ar.aka || "" }
                ColumnLayout {
                    visible: (page.ar.memberOf || []).length > 0
                    width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 24, facts.width)
                    spacing: 0
                    Controls.Label { text: "Member of"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    LinkLine {
                        Layout.fillWidth: true
                        links: page.people(page.ar.memberOf)
                        color: Kirigami.Theme.textColor
                    }
                }
                ColumnLayout {
                    visible: !!page.ar.isGroup && (page.ar.members || []).length > 0
                    width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 24, facts.width)
                    spacing: 0
                    Controls.Label { text: "Members"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    LinkLine {
                        Layout.fillWidth: true
                        links: page.people(page.ar.members)
                        color: Kirigami.Theme.textColor
                    }
                }
                ColumnLayout {
                    visible: (page.ar.links || []).length > 0
                    width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 24, facts.width)
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Around the web"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    Flow {
                        Layout.preferredWidth: Math.min(Kirigami.Units.gridUnit * 36, facts.width)
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: page.ar.links || []
                            delegate: Kirigami.Chip {
                                required property string modelData
                                readonly property string host: modelData.replace(/^https?:\/\/(www\.)?/, "").split("/")[0].toLowerCase()
                                readonly property var site: page.siteNames.find(s => host === s[0] || host.endsWith("." + s[0])) || [host, host, "globe"]
                                text: site[1]
                                icon.name: site[2]
                                closable: false
                                onClicked: Qt.openUrlExternally(modelData)
                            }
                        }
                    }
                }
            }

            EditorialCard {
                Layout.fillWidth: true
                texts: page.ar.bioSources || []
            }

            // Tracks: POPULAR | MY LIBRARY
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.popularTracks.length + page.libraryTracks.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    SectionHeading { text: page.popularTracks.length > 0 ? "Tracks" : "My library" }
                    PageTabs {
                        visible: page.popularTracks.length > 0 && page.libraryTracks.length > 0
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 16
                        currentId: page.shownTrackTab
                        tabs: [{ id: "popular", label: "Popular" }, { id: "library", label: "My library" }]
                        onSelected: id => { page.trackTab = id; page.tracksExpanded = false; }
                    }
                }
                GridLayout {
                    id: trackGrid
                    Layout.fillWidth: true
                    columns: width > Kirigami.Units.gridUnit * 46 ? 2 : 1
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: 0
                    Repeater {
                        model: page.tracksExpanded ? page.trackRows : page.trackRows.slice(0, 6)
                        delegate: Controls.ItemDelegate {
                            id: trackItem
                            required property var modelData
                            readonly property bool playing: !!modelData.trackKey && modelData.trackKey === Roon.nowPlayingInfo.trackKey
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            onPressed: hold.consumed = false
                            onClicked: if (!hold.consumed) Roon.trackAction(modelData.oid, "now")
                            ContextTrigger {
                                id: hold
                                menuKind: "track"
                                menuOid: trackItem.modelData.oid || ""
                                menuContext: "search"
                                menuHint: ({ title: trackItem.modelData.title || "", subtitle: trackItem.modelData.subtitle || "", image: trackItem.modelData.image || "" })
                            }
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Item {
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                                    NowPlayingBars { anchors.centerIn: parent; visible: trackItem.playing }
                                    Kirigami.Icon {
                                        anchors.fill: parent
                                        visible: !trackItem.playing
                                        source: "media-playback-start"
                                        color: Kirigami.Theme.highlightColor
                                        isMask: true
                                    }
                                }
                                CoverImage {
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                    Layout.preferredHeight: Kirigami.Units.gridUnit * 2.6
                                    imageKey: trackItem.modelData.image || ""
                                    requestSize: 120
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        text: trackItem.modelData.title || ""
                                        elide: Text.ElideRight
                                        color: trackItem.playing ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                                    }
                                    LinkLine {
                                        Layout.fillWidth: true
                                        label: "on"
                                        kind: "album"
                                        links: trackItem.modelData.albumKey ? [{ key: trackItem.modelData.albumKey, name: trackItem.modelData.albumTitle || trackItem.modelData.detail || "" }] : []
                                        font: Ui.smallFont
                                        wrapMode: Text.NoWrap
                                        elide: Text.ElideRight
                                        maximumLineCount: 1
                                    }
                                }
                                Controls.Label {
                                    text: Ui.formatTime(trackItem.modelData.length)
                                    color: Kirigami.Theme.disabledTextColor
                                    font.features: { "tnum": 1 }
                                }
                                Controls.ToolButton {
                                    icon.name: "overflow-menu"
                                    text: "More"
                                    display: Controls.AbstractButton.IconOnly
                                    Controls.ToolTip.visible: hovered
                                    Controls.ToolTip.text: text
                                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    onClicked: Router.window.openContextMenu("track", trackItem.modelData.oid, {
                                        context: "search", title: trackItem.modelData.title || "", subtitle: trackItem.modelData.subtitle || "", image: trackItem.modelData.image || "" })
                                }
                            }
                        }
                    }
                }
                Controls.Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: page.trackRows.length > 6
                    flat: true
                    text: page.tracksExpanded ? "Show less" : "Show more"
                    icon.name: page.tracksExpanded ? "arrow-up" : "arrow-down"
                    onClicked: page.tracksExpanded = !page.tracksExpanded
                }
            }

            // Albums in my library, then the rest of the library by kind
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.libMain.length > 0
                spacing: Kirigami.Units.smallSpacing
                SectionHeading { text: "Albums in my library" }
                AlbumFlowGrid {
                    Layout.fillWidth: true
                    rows: page.libMain
                    limitRows: 2
                }
            }
            TabCarousel {
                Layout.fillWidth: true
                title: page.libMain.length > 0 ? "More from my library" : "From my library"
                tabs: page.libTabs
            }

            // Composer: compositions in the library
            ColumnLayout {
                Layout.fillWidth: true
                visible: (page.ar.libraryWorks || []).length > 0
                spacing: Kirigami.Units.smallSpacing
                property bool expanded: false
                SectionHeading { text: "Compositions in your library" }
                GridLayout {
                    Layout.fillWidth: true
                    columns: width > Kirigami.Units.gridUnit * 40 ? 2 : 1
                    columnSpacing: Kirigami.Units.largeSpacing
                    rowSpacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: parent.parent.expanded ? (page.ar.libraryWorks || []) : (page.ar.libraryWorks || []).slice(0, 8)
                        delegate: CompositionCard {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            work: modelData
                        }
                    }
                }
                Controls.Button {
                    Layout.alignment: Qt.AlignHCenter
                    visible: (page.ar.libraryWorks || []).length > 8
                    flat: true
                    text: parent.expanded ? "Show less" : "Show more"
                    icon.name: parent.expanded ? "arrow-up" : "arrow-down"
                    onClicked: parent.expanded = !parent.expanded
                }
            }

            TabCarousel {
                Layout.fillWidth: true
                title: (page.ar.recommended || []).length > 0 ? "Recommended albums" : "Latest releases"
                buttonText: "Discography"
                onButton: page.selectTab("discography")
                tabs: [{ id: "recommended", label: "Albums", albums: page.ar.recommended || [] },
                       { id: "latest", label: "Latest", albums: page.ar.latest || [] }]
            }

            Shelf {
                id: artistNewShelf
                Layout.fillWidth: true
                title: "New releases for fans of " + (page.ar.name || "")
                visible: count > 0
                itemWidth: Math.min(Kirigami.Units.gridUnit * 24, Math.max(Kirigami.Units.gridUnit * 18, page.width - Kirigami.Units.gridUnit * 4))
                itemHeight: Kirigami.Units.gridUnit * 9.5
                model: page.ar.newReleases || []
                delegate: GenreReleaseCard {
                    required property var modelData
                    width: artistNewShelf.itemWidth
                    height: artistNewShelf.itemHeight
                    release: modelData
                }
            }

            Repeater {
                model: page.forms
                delegate: Shelf {
                    id: formShelf
                    required property var modelData
                    Layout.fillWidth: true
                    title: "Notable " + page.plural(modelData.form || "composition").toLowerCase()
                    itemWidth: Math.min(Kirigami.Units.gridUnit * 18, Math.max(Kirigami.Units.gridUnit * 12, (width - Kirigami.Units.largeSpacing) / 2))
                    itemHeight: Kirigami.Units.gridUnit * 6.5
                    model: modelData.works || []
                    delegate: CompositionCard {
                        required property var modelData
                        width: formShelf.itemWidth
                        height: formShelf.itemHeight
                        work: modelData
                        detailed: true
                    }
                }
            }
            PeopleCarousel { Layout.fillWidth: true; title: "Similar composers"; rows: page.ar.similarComposers || [] }
            PeopleCarousel { Layout.fillWidth: true; title: "Top conductors"; rows: page.ar.topConductors || [] }
            PeopleCarousel { Layout.fillWidth: true; title: "Top performers"; rows: page.ar.topPerformers || [] }
            AlbumCarousel { Layout.fillWidth: true; title: "Appears on"; rows: page.ar.appearsOn || [] }
            PeopleCarousel { Layout.fillWidth: true; title: "Key members"; rows: page.ar.members || []; subtitleLines: 1 }
            PeopleCarousel { Layout.fillWidth: true; title: "Similar artists"; rows: page.ar.similar || [] }
        }

        ConcertsSection {
            Layout.fillWidth: true
            visible: page.tab === "overview" && page.loaded && Roon.artistExtras && Roon.artistExtras.concerts !== undefined
        }

        // ------------------------------------------------------------ Discography
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.tab === "discography" && page.loaded
            spacing: Kirigami.Units.largeSpacing * 1.5
            EmptyState {
                Layout.fillWidth: true
                visible: (page.ar.discography || []).length === 0
                iconName: "media-optical-audio"
                text: page.ar.discography === undefined ? "Loading the discography…" : "Roon has no discography for this artist."
            }
            Repeater {
                model: page.ar.discography || []
                delegate: ColumnLayout {
                    id: group
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    SectionHeading { text: group.modelData.title + " · " + (group.modelData.albums || []).length }
                    AlbumFlowGrid {
                        Layout.fillWidth: true
                        rows: group.modelData.albums || []
                        limitRows: 2
                    }
                }
            }
        }

        // ------------------------------------------------------------ Compositions
        ColumnLayout {
            id: works
            Layout.fillWidth: true
            visible: page.tab === "compositions" && page.loaded
            spacing: Kirigami.Units.smallSpacing

            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Chip {
                    text: "Library"
                    icon.name: "folder-music"
                    closable: false
                    checkable: true
                    checked: !!page.worksView.library
                    onToggled: page.changeWorks({ library: checked })
                }
                Kirigami.Chip {
                    text: "Favorites"
                    icon.name: "emblem-favorite-symbolic"
                    closable: false
                    checkable: true
                    checked: !!page.worksView.favorites
                    onToggled: page.changeWorks({ favorites: checked })
                }
                Controls.Label {
                    height: Kirigami.Units.gridUnit * 1.8
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: Kirigami.Units.smallSpacing
                    visible: (page.ar.worksTotal || 0) > 0
                    text: Ui.plural(page.ar.worksTotal || 0, "composition")
                    color: Kirigami.Theme.disabledTextColor
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Kirigami.SearchField {
                    id: worksFilter
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 20
                    placeholderText: "Filter"
                    text: page.worksView.text || ""
                    onTextEdited: filterTimer.restart()
                    onAccepted: { filterTimer.stop(); page.changeWorks({ text: text }); }
                    Timer {
                        id: filterTimer
                        interval: 300
                        onTriggered: page.changeWorks({ text: worksFilter.text })
                    }
                }
                Item { Layout.fillWidth: true }
                OptionsMenuButton {
                    text: "By " + page.workSort.text.toLowerCase()
                    showDirection: true
                    ascending: page.worksAscending
                    sections: [{ id: "sort", title: "SORT BY", options: page.workSorts.map(s => ({
                        text: s.text, value: s.value, selected: s.value === page.workSort.value,
                        ascending: s.value === page.workSort.value ? page.worksAscending : undefined })) }]
                    onChosen: (section, value) => {
                        if (value === page.workSort.value)
                            page.changeWorks({ ascending: !page.worksAscending });
                        else if (String(value).startsWith("CatalogNumber:"))
                            page.changeWorks({ ordering: "CatalogNumber", catalog: String(value).slice(14), ascending: undefined });
                        else
                            page.changeWorks({ ordering: value, catalog: undefined, ascending: undefined });
                    }
                }
            }
            // Roon's selection bar on a composer page's compositions (surface composer: Play, ⋯, "Merge compositions").
            SelectionState {
                id: worksSel
                provider: function () { return (page.ar.works || []).map((w, i) => ({ oid: String(w.oid || ""), i: i })).filter(x => x.oid !== ""); }
            }
            SelectionBar {
                Layout.fillWidth: true
                visible: worksSel.active
                sel: worksSel
                surface: "composer"
                kind: "work"
                dropdown: false
            }
            Controls.ToolButton {
                visible: !worksSel.active && (page.ar.works || []).length > 1
                icon.name: "edit-select-all"
                text: "Select"
                onClicked: worksSel.active = true
            }
            Repeater {
                model: page.tab === "compositions" ? (page.ar.works || []) : []
                delegate: RowLayout {
                    id: workRow
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.CheckBox {
                        visible: worksSel.active
                        checked: worksSel.isPicked(workRow.modelData.oid || "")
                        onToggled: worksSel.toggle(String(workRow.modelData.oid || ""), workRow.index)
                    }
                    CompositionCard {
                        Layout.fillWidth: true
                        work: workRow.modelData
                        detailed: true
                        showComposers: (workRow.modelData.composers || []).length > 1
                        MouseArea {
                            anchors.fill: parent
                            visible: worksSel.active
                            onClicked: worksSel.toggle(String(workRow.modelData.oid || ""), workRow.index)
                        }
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.largeSpacing
                visible: text !== ""
                horizontalAlignment: Text.AlignHCenter
                color: Kirigami.Theme.disabledTextColor
                text: page.ar.worksLoading ? "Loading…" : ((page.ar.worksTotal === 0 || (page.ar.works || []).length === 0) && page.ar.worksTotal !== undefined ? "No compositions match." : "")
            }
        }
    }
}
