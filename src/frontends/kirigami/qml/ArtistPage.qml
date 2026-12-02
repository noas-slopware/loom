import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import QtCore
import LoomKirigami
import "artist/ArtistRows.js" as Rows

// Artist page, Roon's: a 16:7 banner (or a portrait) with the name, native name and where from;
// Play split, heart, Listen Later, ⋮; tabs Overview / Discography / Compositions. Overview: facts,
// bio, Tracks (Popular | My library), library albums, recommendations, composer sections, people.
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string tab: ""
    property string trackTab: ""
    property bool tracksExpanded: false

    readonly property bool current: !navArgs || !navArgs.key || String(Roon.artist.key || "") === String(navArgs.key)
    readonly property var ar: current ? (Roon.artist || ({})) : ({})
    readonly property bool loaded: !!ar.name
    readonly property bool narrow: width < Kirigami.Units.gridUnit * 34
    readonly property bool hasBanner: !!ar.banner && bannerImage.status !== Image.Error   // a banner the Core can't serve falls back to the portrait hero

    title: ar.name || "Artist"
    // Roon's pinned title bar line (DT-130): the name slides in once the header has scrolled away; a click glides to the top.
    titleDelegate: Component { PinnedTitle { flickable: page.flickable; title: page.ar.name || "" } }

    // The first tab shown is chosen from what loaded (Roon's has_overview_data): Overview, else the first tab with content.
    readonly property bool hasOverview: popularTracks.length + libraryTracks.length + libMain.length + libTabs.length
                                        + (ar.recommended || []).length + (ar.latest || []).length + (ar.newReleases || []).length + (ar.similar || []).length > 0
    readonly property bool hasDiscography: (ar.discography || []).length > 0 || !!ar.discographyStatusText || ar.discographyLoading === true
    readonly property bool hasShows: ((ar.shows || {}).rows || []).length > 0
    readonly property string shownTab: tab !== "" ? tab : (hasOverview || !loaded ? "overview" : hasDiscography ? "discography" : ar.hasWorks ? "compositions" : hasShows ? "shows" : "overview")
    readonly property bool statusError: !loaded && !!ar.status && ar.status !== "InProgress" && ar.status !== "Loaded"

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
        if (id === shownTab)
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
                byTitle[title] = { id: title, label: title.replace("&", "and"), albums: [] };
                tabs.push(byTitle[title]);
            }
            byTitle[title].albums = byTitle[title].albums.concat(g.albums || []);
        }
        const order = ["Singles and EPs", "Singles & EPs", "Appearances", "Compilations"];
        return tabs.sort((x, y) => (order.indexOf(x.label) + 1 || 99) - (order.indexOf(y.label) + 1 || 99));
    }

    // The artist's PerformerLite oid, read off its own track rows (the artist prop has no oid of its own).
    readonly property string performerOid: {
        const key = String(ar.key || "");
        for (const t of popularTracks.concat(libraryTracks))
            for (const q of (t.artists || []))
                if (String(q.key) === key && q.oid)
                    return String(q.oid);
        return "";
    }
    // "Sort by" of Overview's library albums (settings.artist_library_albums_sort and its flip). The Core sorts:
    // `artistLibrarySort` reloads libraryGroups in that order, and the rows are shown as given. The checked item is the
    // order loomd keeps (prop artistLibrarySort), the same in every client.
    function libSortOf(m) { return m && m.sort ? m.sort : "Popularity"; }
    function libAscOf(m) { return m && m.ascending !== undefined ? !!m.ascending : false; }
    readonly property string libSortText: libSortOf(Roon.artistLibrarySort) === "ReleaseDate" ? "Release date" : libSortOf(Roon.artistLibrarySort)
    readonly property bool libAscending: libAscOf(Roon.artistLibrarySort)
    // Every person of the related-artists sections once (the one-box strip).
    readonly property var relatedPeople: {
        const seen = {}, out = [];
        for (const sec of (ar.related || []))
            for (const q of (sec.people || []))
                if (!seen[q.key]) { seen[q.key] = true; out.push(q); }
        return out;
    }
    // A top performer / conductor / ensemble of this composer: their Discography's Recordings, filtered to this composer
    // (DT-64; the recordings focus column "composers").
    function openComposerPerson(p) {
        if (!p || !p.key)
            return;
        const it = Router.window.openArtist(String(p.key));
        if (it && it.selectTab)
            it.selectTab("discography");
        Roon.muse("artistRecordingsView", { view: { focus: [{ column: "composers", id: performerOid, text: ar.name || "", exclude: false }], complete: true } });
    }
    function viewAll(kind, group) { Router.window.openArtistViewAll(kind, group === undefined ? "" : group, ar.key); }

    // Screenshot hooks ("artist@shotX@arg").
    function shotTab(id) { selectTab(id || "overview"); }
    property real scrollTarget: 0
    function shotScroll(y) { scrollTarget = Number(y) || 0; scrollTimer.restart(); }
    Timer { id: scrollTimer; interval: 1200; onTriggered: if (page.flickable) page.flickable.contentY = page.scrollTarget }
    function shotDeck(i) { selectTab("overview"); essentials.shotDeck(i); }
    function shotDeckMenu() { selectTab("overview"); essentials.shotDeckMenu(); }
    function shotDeckInfo() { selectTab("overview"); essentials.shotDeckInfo(); }
    function shotDeckLast() { selectTab("overview"); essentials.shotDeckLast(); }
    function shotCreate() { selectTab("overview"); essentials.shotCreate(); }
    function shotViewMenu() { viewAllMenu.openMenu(); }
    function shotDisco(fn, arg) { selectTab("discography"); Qt.callLater(() => { const d = discoLoader.item; if (d && typeof d[fn] === "function") d[fn](arg); }); }
    function shotFocus() { shotDisco("shotFocus"); }
    function shotRecordings() { shotDisco("shotRecordings"); }
    function shotRecFocus() { shotDisco("shotRecordings"); Qt.callLater(() => shotDisco("shotFocus")); }
    function shotSort() { shotDisco("shotSort"); }
    function shotDiscoView() { shotDisco("shotView"); }
    function shotMoreDialog() { shotDisco("shotMoreDialog"); }
    function shotApply() { shotDisco("shotApply"); }
    function shotDeckLater() { selectTab("overview"); essentials.shotDeckLater(); }
    function shotDeckStep() { selectTab("overview"); essentials.shotDeckStep(); }
    // Components other pages mount (the metadata editors' artist picker, Now Playing's bio selector), made here for screenshots only.
    Component { id: pickerComp; ArtistPickerPopup { } }
    function shotPicker() { pickerComp.createObject(page).shotFilter("pet"); }
    function shotShows() { selectTab("shows"); }
    function shotInfoTab() { selectTab("info"); }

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
    function maybeMoreRows() {
        if (!flickable || flickable.contentY + flickable.height < flickable.contentHeight - 800)
            return;
        if (shownTab === "shows" && (ar.shows || {}).more && !(ar.shows || {}).loading)
            Roon.muse("artistShowsMore", {});
        else if (shownTab === "discography" && discoLoader.item && discoLoader.item.recordings && ar.recordingsMore && !ar.recordingsLoading)
            Roon.muse("artistRecordingsMore", {});
    }
    function maybeMoreWorks() {
        if (shownTab === "compositions" && ar.worksMore && !ar.worksLoading && flickable
                && flickable.contentY + flickable.height > flickable.contentHeight - 800)
            Roon.moreArtistWorks();
    }
    Connections {
        target: page.flickable
        function onContentYChanged() { page.maybeMoreWorks(); page.maybeMoreRows(); }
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

    // Roon's genre chips, facts and biography: in the Overview on a wide page, in the Info tab on a small one.
    component ArtistInfoBlock: ColumnLayout {
        Layout.fillWidth: true
        spacing: Kirigami.Units.largeSpacing * 1.5
        Flow {
            Layout.fillWidth: true
            visible: (page.ar.genres || []).length > 0 || (page.ar.tags || []).length > 0 || (page.ar.composerTags || []).length > 0
            spacing: Kirigami.Units.smallSpacing
            // artist_detail.tag_genre_row: the performer's tags (light blue) and composer tags open the tag page, then the genres.
            Repeater {
                model: (page.ar.tags || []).concat(page.ar.composerTags || [])
                delegate: Kirigami.Chip {
                    required property var modelData
                    text: modelData.name || ""
                    closable: false
                    icon.name: "tag"
                    onClicked: Router.go("tag", modelData.key || modelData.oid)
                }
            }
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
        ArtistFacts { Layout.fillWidth: true; ar: page.ar }
        ArtistBio { Layout.fillWidth: true; texts: page.ar.bioSources || (page.ar.bio && page.ar.bio.text ? [page.ar.bio] : []); compact: page.narrow }
    }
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
            text: page.loaded ? page.ar.name : "Loading artist..."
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
        // artist_detail.improve_photo / add_photo / photo_credit: all three open Roon's art director page for the artist
        // (`roonPerformerId`); "Add a photo" shows on a phone when there is no photo.
        RowLayout {
            id: photoLinks
            readonly property string url: page.ar.roonPerformerId ? "https://go.roonlabs.com/Roon/artdirector-artist/" + page.ar.roonPerformerId : ""
            visible: url !== ""
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                text: page.narrow && !page.ar.image ? "Add a photo" : "Improve this photo"
                color: photoHover.hovered ? Kirigami.Theme.linkColor : parent.parent.fgDim
                font: Ui.smallFont
                HoverHandler { id: photoHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: Qt.openUrlExternally(photoLinks.url) }
                Accessible.role: Accessible.Link
            }
            Controls.ToolButton {
                icon.name: "help-about"
                icon.color: parent.parent.fgDim
                text: "Photo credit"
                display: Controls.AbstractButton.IconOnly
                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Qt.openUrlExternally(photoLinks.url)
            }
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

        EmptyState {
            Layout.fillWidth: true
            visible: page.statusError
            iconName: "dialog-warning"
            text: page.ar.statusText || ""
        }
        EssentialsStrip {
            id: essentials
            Layout.fillWidth: true
            enabledSetting: Roon.prefs.showEssentials !== false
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
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Roon.itemAction("artist", "", "listenLater")
            }
            Controls.ToolButton {
                icon.name: "overflow-menu"
                text: "More"
                display: Controls.AbstractButton.IconOnly
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: text
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: Router.window.openContextMenu("artist", "", { context: "artistPage", header: true, title: page.ar.name || "", image: page.ar.image || "", round: true })
            }
            ArtistViewAllMenu {
                id: viewAllMenu
                performerOid: page.performerOid
                performerName: page.ar.name || ""
            }
        }

        PageTabs {
            Layout.fillWidth: true
            currentId: page.shownTab
            tabs: [
                { id: "overview", label: "Overview" },
                { id: "info", label: "Info", visible: page.narrow },
                { id: "discography", label: "Discography", visible: page.hasDiscography },
                { id: "compositions", label: "Compositions", visible: !!page.ar.hasWorks },
                { id: "shows", label: "Shows", visible: page.hasShows }
            ]
            onSelected: id => page.selectTab(id)
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !page.loaded
            running: visible
        }

        // ------------------------------------------------------------ Info (small screens)
        ColumnLayout {
            Layout.fillWidth: true
            visible: page.shownTab === "info" && page.loaded
            spacing: Kirigami.Units.largeSpacing * 1.5
            ArtistInfoBlock { }
        }

        // ------------------------------------------------------------ Overview
        ColumnLayout {
            id: overview
            Layout.fillWidth: true
            visible: page.shownTab === "overview" && page.loaded
            spacing: Kirigami.Units.largeSpacing * 1.5

            ArtistInfoBlock { visible: !page.narrow }

            // Tracks: POPULAR | MY LIBRARY
            ColumnLayout {
                Layout.fillWidth: true
                visible: page.popularTracks.length + page.libraryTracks.length > 0
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.largeSpacing
                    SectionHeading { text: page.popularTracks.length > 0 ? "Tracks" : "My library" }
                    Controls.ToolButton { text: "View all"; onClicked: Router.window.openArtistViewAll("tracks", "", page.ar.key) }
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
                        delegate: ArtistTrackRow {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            track: modelData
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
                RowLayout {
                    Layout.fillWidth: true
                    SectionHeading { text: "Albums in my library" }
                    OptionsMenuButton {
                        text: "Sort by " + page.libSortText.toLowerCase()
                        showDirection: true
                        ascending: page.libAscending
                        sections: [{ id: "sort", title: "SORT BY", options: ["Popularity", "Release date", "Title"].map(t => ({
                            text: t, value: t, selected: t === page.libSortText, ascending: t === page.libSortText ? page.libAscending : undefined })) }]
                        onChosen: (section, value) => {
                            // The same item flips the direction; another one starts with Roon's default for it.
                            const sort = value === "Release date" ? "ReleaseDate" : value;
                            if (value === page.libSortText)
                                Roon.muse("artistLibrarySort", { sort: sort, ascending: !page.libAscending });
                            else
                                Roon.muse("artistLibrarySort", { sort: sort });
                        }
                    }
                }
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
                title: "Albums"
                buttonText: "Discography"
                onButton: page.selectTab("discography")
                dismissLists: ({ recommended: "PerformerRecommendedAlbums", latest: "PerformerLatestAlbums", appearsOn: "PerformerAppearsOnAlbums" })
                tabs: [{ id: "recommended", label: "Recommended", albums: page.ar.recommended || [] },
                       { id: "latest", label: "Latest", albums: page.ar.latest || [] },
                       { id: "appearsOn", label: "Appearances", albums: page.ar.appearsOn || [] }]
            }

            // The one-boxes: In their prime, the featured collaboration, "Performing the music of", shows
            AlbumCarousel {
                Layout.fillWidth: true
                title: (page.ar.heyday || {}).title || "In their prime"
                rows: (page.ar.heyday || {}).albums || []
                showMore: true
                moreText: "View all"
                onMore: page.viewAll("heyday")
                Controls.Label { text: [page.ar.name || "", (page.ar.heyday || {}).subtitle || ""].filter(x => x !== "").join(" · "); color: Kirigami.Theme.disabledTextColor }
            }
            TabCarousel {
                Layout.fillWidth: true
                title: (page.ar.nugsRecent || {}).title || "Shows"
                tabs: [{ id: "latest", label: ((page.ar.nugsRecent || {}).tabs || ["Latest"])[0], albums: (page.ar.nugsRecent || {}).latest || [] },
                       { id: "popular", label: ((page.ar.nugsRecent || {}).tabs || ["", "Popular"])[1], albums: (page.ar.nugsRecent || {}).popular || [] }]
            }
            Shelf {
                id: collabShelf
                Layout.fillWidth: true
                title: ((page.ar.featuredCollaboration || {}).people || []).map(q => q.name).join(" & ")
                visible: count > 0
                showMore: true
                moreText: "View all"
                onMore: page.viewAll("collabTracks")
                itemHeight: itemWidth + Kirigami.Units.gridUnit * 3
                model: (page.ar.featuredCollaboration || {}).tracks || []
                delegate: AlbumCell {
                    required property var modelData
                    width: collabShelf.itemWidth
                    height: collabShelf.itemHeight
                    imageKey: modelData.image || ""
                    title: modelData.title || ""
                    subtitle: modelData.subtitle || modelData.artist || ""
                    playable: true
                    menuKind: "track"
                    menuOid: modelData.oid || ""
                    onClicked: Roon.trackAction(modelData.oid, "now")
                    onPlayClicked: Roon.trackAction(modelData.oid, "now")
                }
            }
            Shelf {
                id: coveredShelf
                Layout.fillWidth: true
                title: (page.ar.coveredPerformer || {}).title || ""
                visible: count > 0
                showMore: true
                moreText: "View all"
                onMore: page.viewAll("performingMusicOf")
                itemHeight: itemWidth + Kirigami.Units.gridUnit * 3
                model: (page.ar.coveredPerformer || {}).tracks || []
                delegate: AlbumCell {
                    required property var modelData
                    width: coveredShelf.itemWidth
                    height: coveredShelf.itemHeight
                    imageKey: modelData.image || ""
                    title: modelData.title || ""
                    subtitle: modelData.subtitle || modelData.artist || ""
                    playable: true
                    menuKind: "track"
                    menuOid: modelData.oid || ""
                    onClicked: Roon.trackAction(modelData.oid, "now")
                    onPlayClicked: Roon.trackAction(modelData.oid, "now")
                }
            }

            Shelf {
                id: artistNewShelf
                Layout.fillWidth: true
                title: "New releases for fans of " + (page.ar.name || "")
                visible: count > 0
                showMore: true
                moreText: "View all"
                onMore: page.viewAll("newReleases")
                itemWidth: Math.min(Kirigami.Units.gridUnit * 24, Math.max(Kirigami.Units.gridUnit * 18, page.width - Kirigami.Units.gridUnit * 4))
                itemHeight: Kirigami.Units.gridUnit * 9.5
                model: page.ar.newReleases || []
                delegate: GenreReleaseCard {
                    required property var modelData
                    width: artistNewShelf.itemWidth
                    height: artistNewShelf.itemHeight
                    release: modelData
                    dismissList: "PerformerNewReleases"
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
            PeopleCarousel { Layout.fillWidth: true; title: "Similar composers"; rows: page.ar.similarComposers || []; showMore: true; moreText: "View all"; onMore: page.viewAll("similarComposers") }
            PeopleCarousel { Layout.fillWidth: true; title: "Top performers"; rows: page.ar.topPerformers || []; showMore: true; moreText: "View all"; onMore: page.viewAll("topPerformers"); custom: page.performerOid !== ""; onPersonClicked: person => page.openComposerPerson(person) }
            PeopleCarousel { Layout.fillWidth: true; title: "Top conductors of " + (page.ar.name || ""); rows: page.ar.topConductors || []; showMore: true; moreText: "View all"; onMore: page.viewAll("topConductors"); custom: page.performerOid !== ""; onPersonClicked: person => page.openComposerPerson(person) }
            PeopleCarousel { Layout.fillWidth: true; title: "Top ensembles of " + (page.ar.name || ""); rows: page.ar.topEnsembles || []; showMore: true; moreText: "View all"; onMore: page.viewAll("topEnsembles"); custom: page.performerOid !== ""; onPersonClicked: person => page.openComposerPerson(person) }
            PeopleCarousel { Layout.fillWidth: true; title: "Key members"; rows: page.ar.members || []; subtitleLines: 1; showMore: true; moreText: "View all"; onMore: page.viewAll("members") }
            PeopleCarousel { Layout.fillWidth: true; title: (page.ar.alsoFrom || {}).title || ""; rows: (page.ar.alsoFrom || {}).people || []; subtitleLines: 1; showMore: true; moreText: "View all"; onMore: page.viewAll("alsoFrom") }
            PeopleCarousel { Layout.fillWidth: true; title: "Related artists"; rows: page.relatedPeople; subtitleLines: 1; showMore: true; moreText: "View all"; onMore: page.viewAll("related") }
            PeopleCarousel { Layout.fillWidth: true; title: "Similar artists"; rows: page.ar.similar || []; showMore: true; moreText: "View all"; onMore: page.viewAll("similar") }
        }

        ConcertsSection {
            Layout.fillWidth: true
            visible: page.shownTab === "overview" && page.loaded && Roon.artistExtras && Roon.artistExtras.concerts !== undefined
        }

        // ------------------------------------------------------------ Discography
        Loader {
            id: discoLoader
            Layout.fillWidth: true
            active: page.shownTab === "discography" && page.loaded
            visible: active
            sourceComponent: ArtistDiscography { ar: page.ar }
        }

        // ------------------------------------------------------------ Shows
        ArtistShows {
            Layout.fillWidth: true
            visible: page.shownTab === "shows" && page.loaded
            ar: page.ar
        }

        // ------------------------------------------------------------ Compositions
        ColumnLayout {
            id: works
            Layout.fillWidth: true
            visible: page.shownTab === "compositions" && page.loaded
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
                model: page.shownTab === "compositions" ? (page.ar.works || []) : []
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
