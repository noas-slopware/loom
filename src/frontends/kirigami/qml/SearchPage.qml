import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtCore
import org.kde.kirigami as Kirigami
import LoomKirigami

// Search (Ctrl+F), Roon's flow: the empty field lists RECENT searches (the Core keeps them per
// profile: past queries and opened items, each removable), typing searches the library and the
// streaming services after a pause, Enter records the query and opening a result records the result.
// Results follow Roon's results page: Top result, Artists, Albums, Tracks, Composers, Compositions,
// Playlists, Tags, Genres, Live Radio, each with More (a view-all page in the history). Library only
// filters on the client, like Roon, and is remembered.
Kirigami.ScrollablePage {
    id: pg
    title: "Search"

    property var navArgs: ({})
    property string terms: ""        // the history entry's query
    property string section: ""      // view-all: a section id below
    function reload() {
        if (terms !== "" && view.terms !== terms)
            Roon.search(terms);
    }
    onNavArgsChanged: {
        const a = navArgs || {};
        terms = a.terms || "";
        section = a.section || "";
        if (input.text !== terms) {
            input.text = terms;
            if (terms === "")
                Roon.search("");
        }
    }

    readonly property var view: Roon.searchView || ({})
    // Roon's atom-classical-background: a classical result tints the page.
    background: Rectangle {
        color: Kirigami.Theme.backgroundColor
        Rectangle {
            anchors.fill: parent
            visible: pg.view.isClassical === true && pg.typed
            color: Kirigami.Theme.highlightColor
            opacity: 0.07
        }
    }
    // Roon's autocomplete: while you type, a dropdown of suggestions (searchSuggest) takes the place of
    // the results; Enter, "See all results" or opening a suggestion ends it.
    property bool suggestOn: false
    readonly property bool suggesting: suggestOn && input.text.trim() !== ""
    readonly property var sug: Roon.searchSuggest || ({})
    readonly property bool typed: input.text.trim() !== "" && !suggesting
    readonly property bool wide: width >= Kirigami.Units.gridUnit * 50

    // Roon remembers the Library toggle.
    Settings {
        id: prefs
        category: "search"
        property bool libraryOnly: false
    }
    property alias libraryOnly: prefs.libraryOnly

    readonly property var sections: [
        { id: "artists", title: "Artists", noun: "artist", style: "circles", rows: 1 },
        { id: "albums", title: "Albums", noun: "album", style: "rows", rows: 2 },
        { id: "tracks", title: "Tracks", noun: "track", style: "tracks", rows: 3 },
        { id: "composers", title: "Composers", noun: "composer", style: "circles", rows: 1 },
        { id: "works", title: "Compositions", noun: "composition", style: "works", rows: 2 },
        { id: "playlists", title: "Playlists", noun: "playlist", style: "covers", rows: 1 },
        { id: "tags", title: "Tags", noun: "tag", style: "chips", rows: 1 },
        { id: "genres", title: "Genres", noun: "genre", style: "chips", rows: 1 },
        { id: "labels", title: "Labels", noun: "label", style: "labels", rows: 1 },
        { id: "shows", title: "Shows", noun: "show", style: "nugs", rows: 1 },
        { id: "stations", title: "Live Radio", noun: "live radio", style: "covers", rows: 1 }
    ]
    // Roon's order (SV-83, SV-84): Live Radio, Artists, Albums, ... Tags, then Composers and Compositions; a classical
    // result (isClassical) puts Composers and Compositions first; a search started on a Live Radio page puts Live Radio first.
    property bool fromRadio: false
    readonly property var orderedSections: {
        const byId = {};
        sections.forEach(s => { byId[s.id] = s; });
        let ids = view.isClassical === true
            ? ["composers", "works", "stations", "artists", "albums", "tracks", "shows", "playlists", "tags", "genres", "labels"]
            : ["stations", "artists", "albums", "tracks", "shows", "playlists", "tags", "composers", "works", "genres", "labels"];
        if (fromRadio)
            ids = ["stations"].concat(ids.filter(i => i !== "stations"));
        return ids.map(i => byId[i]);
    }
    // The page the search was started from (Roon's `searchfrom`).
    function noteOrigin() {
        const meta = Router.window ? Router.window.navMeta : [];
        const prev = meta.length > 1 ? meta[meta.length - 2] : null;
        fromRadio = !!prev && ["liveradio", "myliveradio", "radiostations", "station"].indexOf(prev.page) >= 0;
    }
    // Library only: library items, shown as their library copy.
    // Filter (beside Library only): narrows the results on the page by text, on the client.
    property string resultFilter: ""
    // The nugs "Shows" section: venues and songs from the same search.
    function nugsRows(tab) { return libraryOnly ? [] : (tab === "songs" ? (view.nugsSongs || []) : (view.nugsVenues || [])); }
    function rawRows(id) { return id === "shows" ? (view.nugsVenues || []).concat(view.nugsSongs || []) : (view[id] || []); }
    function rowsOf(id) {
        if (id === "shows")
            return nugsRows("venues").concat(nugsRows("songs")).filter(x => resultFilter.trim() === "" || String(x.title || "").toLowerCase().indexOf(resultFilter.trim().toLowerCase()) >= 0);
        let xs = view[id] || [];
        if (libraryOnly)
            xs = xs.filter(x => x.lib).map(x => x.libRow || x);
        const q = resultFilter.trim().toLowerCase();
        return q === "" ? xs : xs.filter(x => [x.title, x.name, x.subtitle, x.detail, x.label].some(f => String(f || "").toLowerCase().indexOf(q) >= 0));
    }
    readonly property var topHit: (libraryOnly ? view.libTop : view.top) || ({})
    readonly property bool anyResult: topHit.title !== undefined || sections.some(s => rowsOf(s.id).length > 0)
    readonly property bool anyUnfiltered: (view.top || {}).title !== undefined || sections.some(s => rawRows(s.id).length > 0)
    readonly property var sectionInfo: sections.find(s => s.id === section) || null
    readonly property bool fresh: view.terms === input.text    // the results on screen are for what is typed

    // Roon's selection (SV-91): album, track, artist, composer and work results tick; one kind at a time.
    SelectionState {
        id: selState
        provider: function () {
            const out = [];
            const sec = pg.orderedSections.find(x => pg.selectable(x.id) && pg.rowsOf(x.id).length > 0);
            const xs = sec ? pg.rowsOf(sec.id) : [];
            for (let n = 0; n < xs.length; n++)
                if (pg.pickable(xs[n]))
                    out.push({ oid: xs[n].oid, i: n, alt: xs[n].oid, extra: xs[n].key || "" });
            if (sec)
                pg.selKind = xs.length > 0 ? xs[0].kind : pg.selKind;
            return out;
        }
    }
    readonly property bool selectionActive: selState.active
    property string selKind: ""
    readonly property string barSurface: selKind === "album" ? "albums" : selKind === "artist" ? "artists" : selKind === "composer" ? "composers"
                                       : selKind === "work" ? "works" : "tracks"
    function selectable(id) { return id === "artists" || id === "albums" || id === "tracks" || id === "composers" || id === "works"; }
    function pickable(m) { return !!m && !!m.oid && ["artist", "album", "track", "composer", "work"].indexOf(m.kind) >= 0; }
    function pick(m, index) {
        if (!pickable(m))
            return;
        if (selState.active && selKind !== "" && selKind !== m.kind)
            selState.selectNone();
        selKind = m.kind;
        selState.toggle(m.oid, index, "", m.key || "");
    }
    // A click: ticks while selecting (or with Ctrl), opens otherwise.
    function activate(m, index) {
        if (pickable(m) && (selState.active || (Qt.application.keyboardModifiers & Qt.ControlModifier)))
            pick(m, index);
        else
            open(m);
    }
    // ^A, ^D and / (Main's page key hooks).
    function selectAll() { selState.selectAll(); }
    function selectNone() { selState.selectNone(); }
    function activateFilter() { if (filterField.visible) filterField.forceActiveFocus(); else input.forceActiveFocus(); }
    // Screenshot hook ("search@shotTerms@Beethoven"): results for these terms, optionally "terms|section".
    function shotTerms(t) {
        const parts = String(t).split("|");
        input.text = parts[0];
        suggestOn = false;
        remember(parts[0], parts[1] || "");
    }
    // Screenshot hook ("search@shotBar@2"): the first two tracks ticked.
    function shotBar(n) {
        const xs = rowsOf("tracks");
        selKind = "track";
        selState.active = true;
        for (let i = 0; i < Math.min(xs.length, Number(n) || 2); i++)
            selState.toggle(xs[i].oid, i, "", xs[i].key || "");
    }
    readonly property bool streamingSignedIn: Roon.services.some(x => ["tidal", "qobuz", "kkbox"].indexOf(x.id) >= 0)

    function remember(t, sec) { root.setArgs({ terms: t, section: sec }); pg.terms = t; pg.section = sec; }
    function runSearch(text) { debounce.stop(); Roon.search(text); }
    // Enter: search now (unless these results are already up) and record the query.
    function submit() {
        const t = input.text.trim();
        suggestOn = false;
        debounce.stop();
        if (t === "")
            return;
        if (view.terms !== input.text || view.state === "error")
            runSearch(input.text);
        Roon.addRecentSearch({ kind: "query", title: t });
        remember(input.text, section);
    }
    // What has somewhere to go.
    function canOpen(item) {
        if (!item)
            return false;
        switch (item.kind) {
        case "artist": case "composer": case "album": case "work": return !!item.key;
        case "track": return !!item.albumKey;
        case "playlist": case "station": return !!item.oid;
        case "genre": case "tag": return !!item.title;
        case "nugsSong": case "nugsVenue": return true;
        case "query": return true;
        default: return false;
        }
    }
    // Open a result where it lives; record it as a recent search like Roon (record = false for
    // entries that already are recents).
    function open(item, record) {
        if (!canOpen(item) || item.kind === "query")
            return;
        suggestOn = false;
        remember(input.text, section);
        if (record !== false)
            Roon.addRecentSearch(item);
        switch (item.kind) {
        case "artist":
        case "composer": root.openArtist(item.key); break;
        case "album": root.openAlbum(item.key); break;
        case "work": root.openWork(item.key); break;
        case "track": if (item.albumKey) root.openAlbum(item.albumKey, item.key); break;
        case "playlist": root.openPlaylist(item.oid); break;
        case "genre": root.openGenre(item.title); break;
        case "tag": if (item.key) root.openTag(item.key); else root.showPage("tags"); break;
        case "station": Router.window.go("station", { key: item.key || "", oid: item.oid || "" }); break;
        case "nugsVenue": Router.window.go("nugsreleases", { kind: "venue", id: item.id !== undefined ? item.id : Number(item.key), name: item.title }); break;
        case "nugsSong": Router.window.go("nugsreleases", { kind: "song", song: item.title }); break;
        }
    }
    function openRecent(r) {
        if (r.kind === "query") {
            input.text = r.title;
            submit();
        } else {
            open(r, false);
        }
    }
    // Roon's badges: "Qobuz", "Tidal", "KKBox", nugs' own, "Local" for a library copy; a service's badge is hidden when the
    // album setting show_album_<service> says hide (Settings > Albums: prefs.albumTidal / albumQobuz / albumKkbox / albumNugs).
    function sourceLabel(s) { return s === "tidal" ? "Tidal" : s === "qobuz" ? "Qobuz" : s === "kkbox" ? "KKBox" : s === "nugs" ? "nugs.net" : s === "library" ? "Local" : ""; }
    function showSource(s) {
        const p = Roon.prefs || ({});
        return s === "tidal" ? p.albumTidal !== false : s === "qobuz" ? p.albumQobuz !== false : s === "kkbox" ? p.albumKkbox !== false
             : s === "nugs" ? p.albumNugs !== false : true;
    }
    function placeholderFor(kind) {
        return kind === "track" ? "audio-x-generic" : kind === "work" ? "view-media-playlist" : kind === "station" ? "radio"
             : kind === "playlist" ? "media-playlist-audio" : kind === "tag" ? "tag" : "media-optical-audio";
    }

    Component.onCompleted: {
        noteOrigin();
        Roon.loadRecentSearches();
        const a = navArgs || {};
        terms = a.terms || terms;
        section = a.section || section;
        input.text = terms;
        // A fresh page starts empty (RECENT); an entry from the history gets its results back.
        if (terms === "" || view.terms !== terms)
            Roon.search(terms);
        input.forceActiveFocus();
    }

    // Screenshot hook ("search@shotSuggest@kes"): type something and show the autocomplete.
    function shotSuggest(t) { input.text = t; suggestOn = true; Roon.muse("searchSuggest", { terms: t }); }
    // Roon's autocomplete waits for a pause in typing too.
    Timer { id: debounce; interval: 250; onTriggered: Roon.muse("searchSuggest", { terms: input.text.trim() }) }

    // Where a result comes from: the library icon, or the service's name.
    component SourceBadges: Row {
        property var sources: []
        spacing: Kirigami.Units.smallSpacing
        Repeater {
            model: parent.sources.filter(s => pg.showSource(s))
            delegate: Item {
                required property string modelData
                width: tag.width
                height: Kirigami.Units.iconSizes.small
                Rectangle {
                    id: tag
                    width: tagText.implicitWidth + Kirigami.Units.smallSpacing * 2
                    height: parent.height
                    radius: Kirigami.Units.cornerRadius
                    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.12)
                    Controls.Label {
                        id: tagText
                        anchors.centerIn: parent
                        text: pg.sourceLabel(parent.parent.modelData)
                        font.pixelSize: Kirigami.Units.iconSizes.small * 0.7
                        font.weight: Font.Bold
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }

    // One results section: heading with More, then a preview (or, on a view-all page, everything).
    component ResultSection: ColumnLayout {
        id: sec
        property var info: ({})
        property bool all: false
        readonly property var items: pg.rowsOf(info.id)
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property bool tiles: info.style === "circles" || info.style === "covers"
        readonly property int cols: tiles ? Math.max(2, Math.floor((width + gap) / (Kirigami.Units.gridUnit * 9 + gap)))
                                  : pg.wide ? 2 : 1
        readonly property int preview: (info.style === "chips" || info.style === "labels" || info.style === "nugs") ? 12 : cols * (info.rows || 1)
        property string nugsTab: "venues"
        readonly property var nugsShown: {
            const xs = pg.rowsOf("shows").filter(x => nugsTab === "songs" ? x.kind === "nugsSong" : x.kind === "nugsVenue");
            return all ? xs : xs.slice(0, preview);
        }
        readonly property var shown: all ? items : items.slice(0, preview)
        // Every cell has the same width, so a lone result doesn't stretch over the row.
        readonly property real cellW: Math.max(Kirigami.Units.gridUnit * 6, (width - gap * (cols - 1)) / cols)
        visible: items.length > 0
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            visible: !sec.all
            Layout.fillWidth: true
            Kirigami.Heading { Layout.fillWidth: true; level: 2; text: sec.info.title || "" }
            Controls.ToolButton {
                visible: sec.items.length > sec.preview
                text: "More"
                onClicked: sec.info.id === "shows" ? Router.window.go("nugssearch", { terms: input.text, tab: sec.nugsTab }) : root.openSearch(input.text, sec.info.id)
            }
        }

        GridLayout {
            visible: sec.tiles
            Layout.fillWidth: true
            columns: sec.cols
            columnSpacing: sec.gap
            rowSpacing: sec.gap
            Repeater {
                model: sec.tiles ? sec.shown : []
                delegate: AlbumCell {
                    id: tcell
                    required property var modelData
                    required property int index
                    Layout.preferredWidth: sec.cellW
                    Layout.alignment: Qt.AlignTop
                    selectMode: selState.active && pg.pickable(modelData)
                    picked: selState.isPicked(modelData.oid || "")
                    onCtrlClicked: pg.pick(modelData, index)
                    circle: sec.info.style === "circles"
                    imageKey: modelData.image || ""
                    title: modelData.title || ""
                    subtitle: sec.info.style === "circles" ? "" : (modelData.subtitle || "")
                    fallbackIcon: pg.placeholderFor(modelData.kind)
                    menuKind: ["album", "artist", "work", "playlist"].indexOf(modelData.kind) >= 0 ? modelData.kind : ""
                    menuOid: modelData.oid || ""
                    menuKey: modelData.key || ""
                    menuContext: "search"
                    rating: modelData.kind === "album" && modelData.rating !== undefined ? modelData.rating : -1
                    ratingMine: modelData.ratingMine !== false
                    isPick: modelData.kind === "album" && !!modelData.isPick
                    onClicked: pg.activate(modelData, index)
                }
            }
        }

        // Albums and tracks: compact result rows (Roon's album / track cells).
        GridLayout {
            visible: sec.info.style === "rows" || sec.info.style === "tracks"
            Layout.fillWidth: true
            columns: sec.cols
            columnSpacing: sec.gap
            rowSpacing: 0
            Repeater {
                model: sec.info.style === "rows" || sec.info.style === "tracks" ? sec.shown : []
                delegate: Controls.ItemDelegate {
                    id: rr
                    required property var modelData
                    required property int index
                    readonly property bool isTrack: sec.info.style === "tracks"
                    Layout.preferredWidth: sec.cellW
                    Layout.alignment: Qt.AlignTop
                    onPressed: hold.consumed = false
                    onClicked: if (!hold.consumed) pg.activate(modelData, index)
                    ContextTrigger {
                        id: hold
                        readonly property string k: rr.isTrack ? "track" : (["album", "artist", "work", "playlist"].indexOf(rr.modelData.kind) >= 0 ? rr.modelData.kind : "")
                        menuKind: k
                        menuOid: rr.modelData.oid || ""
                        menuContext: "search"
                        menuHint: ({ title: rr.modelData.title, subtitle: rr.modelData.subtitle, image: rr.modelData.image, albumKey: k === "album" ? (rr.modelData.key || "") : "" })
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.CheckBox {
                            visible: selState.active && pg.pickable(rr.modelData)
                            checked: selState.isPicked(rr.modelData.oid || "")
                            onToggled: pg.pick(rr.modelData, rr.index)
                        }
                        CoverImage {
                            Layout.preferredWidth: rr.isTrack ? Kirigami.Units.gridUnit * 3 : Kirigami.Units.gridUnit * 4
                            Layout.preferredHeight: Layout.preferredWidth
                            imageKey: rr.modelData.image || ""
                            requestSize: 160
                            fallbackIcon: pg.placeholderFor(rr.modelData.kind)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: rr.modelData.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: rr.isTrack ? [rr.modelData.subtitle, rr.modelData.detail].filter(s => !!s).join(" · ") : (rr.modelData.subtitle || "")
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                            }
                            RowLayout {
                                visible: !rr.isTrack
                                spacing: Kirigami.Units.smallSpacing
                                SourceBadges { sources: rr.modelData.sources || [] }
                                Controls.Label {
                                    visible: !!rr.modelData.format
                                    text: rr.modelData.format || ""
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                        }
                        SourceBadges { visible: rr.isTrack; sources: rr.modelData.sources || [] }
                        Controls.ToolButton {
                            visible: rr.isTrack && !!rr.modelData.oid
                            icon.name: "overflow-menu"
                            text: "More"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: root.openContextMenu("track", rr.modelData.oid, { context: "search", title: rr.modelData.title, subtitle: rr.modelData.subtitle, image: rr.modelData.image })
                        }
                    }
                }
            }
        }

        // Compositions: the card opens the composition, the composer's name opens them.
        GridLayout {
            visible: sec.info.style === "works"
            Layout.fillWidth: true
            columns: sec.cols
            columnSpacing: sec.gap
            rowSpacing: 0
            Repeater {
                model: sec.info.style === "works" ? sec.shown : []
                delegate: Controls.ItemDelegate {
                    id: wk
                    required property var modelData
                    required property int index
                    Layout.preferredWidth: sec.cellW
                    Layout.alignment: Qt.AlignTop
                    enabled: !!modelData.key
                    onClicked: pg.activate(modelData, index)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Controls.CheckBox {
                            visible: selState.active && pg.pickable(wk.modelData)
                            checked: selState.isPicked(wk.modelData.oid || "")
                            onToggled: pg.pick(wk.modelData, wk.index)
                        }
                        CoverImage {
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 3.6
                            Layout.preferredHeight: Layout.preferredWidth
                            imageKey: wk.modelData.image || ""
                            requestSize: 160
                            fallbackIcon: "view-media-playlist"
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: wk.modelData.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                            RowLayout {
                                visible: !!wk.modelData.subtitle
                                spacing: 0
                                Controls.Label { text: "Composed by "; color: Kirigami.Theme.disabledTextColor }
                                LinkText {
                                    Layout.fillWidth: true
                                    text: wk.modelData.subtitle || ""
                                    baseColor: Kirigami.Theme.disabledTextColor
                                    href: wk.modelData.composerKey ? Router.href("artist", wk.modelData.composerKey) : ""
                                    onActivated: pg.remember(input.text, pg.section)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Labels (SV-82): the label names as tags.
        Flow {
            visible: sec.info.style === "labels"
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: sec.info.style === "labels" ? sec.shown : []
                delegate: Rectangle {
                    id: lab
                    required property var modelData
                    width: Math.min(labText.implicitWidth + Kirigami.Units.largeSpacing * 2, sec.width)
                    height: labText.implicitHeight + Kirigami.Units.smallSpacing * 2
                    radius: Kirigami.Units.cornerRadius * 2
                    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08)
                    Controls.Label {
                        id: labText
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.largeSpacing * 2
                        text: lab.modelData.title || ""
                        elide: Text.ElideRight
                    }
                    // A label opens its page (the label focus), as the album page's label links do.
                    TapHandler { onTapped: Router.go("label", lab.modelData.title || "") }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }

        // nugs shows (SV-90): a Venues / Songs tab pair; a tile opens the venue's or the song's shows.
        ColumnLayout {
            visible: sec.info.style === "nugs"
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Button {
                    text: "Venues"
                    flat: sec.nugsTab !== "venues"
                    highlighted: sec.nugsTab === "venues"
                    onClicked: sec.nugsTab = "venues"
                }
                Controls.Button {
                    text: "Songs"
                    flat: sec.nugsTab !== "songs"
                    highlighted: sec.nugsTab === "songs"
                    onClicked: sec.nugsTab = "songs"
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: sec.info.style === "nugs" ? sec.nugsShown : []
                    delegate: Controls.ItemDelegate {
                        id: nt
                        required property var modelData
                        width: Math.min(implicitWidth, sec.width)
                        background: Rectangle {
                            radius: Kirigami.Units.cornerRadius * 2
                            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, nt.hovered ? 0.16 : 0.08)
                        }
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Kirigami.Icon {
                                source: nt.modelData.kind === "nugsVenue" ? "mark-location" : "audio-x-generic"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Layout.preferredWidth
                                color: Kirigami.Theme.disabledTextColor
                                isMask: true
                            }
                            HighlightLabel {
                                Layout.fillWidth: true
                                plain: nt.modelData.title || ""
                                filter: pg.resultFilter
                                elide: Text.ElideRight
                            }
                        }
                        onClicked: pg.open(nt.modelData)
                    }
                }
            }
        }

        Flow {
            visible: sec.info.style === "chips"
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: sec.info.style === "chips" ? sec.shown : []
                delegate: Kirigami.Chip {
                    required property var modelData
                    text: modelData.title || ""
                    icon.name: modelData.kind === "tag" ? "tag" : "view-media-genre"
                    closable: false
                    onClicked: pg.open(modelData)
                }
            }
        }
    }

    header: ColumnLayout {
        spacing: 0
        Controls.ToolBar {
            Layout.fillWidth: true
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            Kirigami.Theme.inherit: false
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Kirigami.SearchField {
                    id: input
                    Layout.fillWidth: true
                    autoAccept: false          // Enter (or See all results) searches; typing only asks for suggestions
                    placeholderText: "Artists, albums, tracks, composers…"
                    onAccepted: pg.submit()
                    Keys.onEscapePressed: pg.suggestOn = false
                    onTextEdited: {
                        if (pg.section !== "")
                            pg.remember(text, "");   // editing a view-all page goes back to all results
                        if (text.trim() === "") {
                            pg.suggestOn = false;
                            debounce.stop();
                            Roon.muse("searchSuggestClear");
                            pg.runSearch("");
                            pg.remember("", "");
                        } else {
                            pg.suggestOn = true;
                            debounce.restart();
                        }
                    }
                }
                Kirigami.SearchField {
                    id: filterField
                    visible: pg.anyResult || pg.resultFilter !== ""
                    Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.width < Kirigami.Units.gridUnit * 30 ? 6 : 9)
                    placeholderText: "Filter"
                    text: pg.resultFilter
                    onTextEdited: pg.resultFilter = text
                }
                // Roon's library-only toggle (SV-87): icon only, shown while TIDAL, Qobuz or KKBOX is signed in; when the
                // streaming part of the search timed out it runs the search again instead.
                Controls.ToolButton {
                    visible: pg.streamingSignedIn
                    icon.name: pg.view.state === "timeout" ? "view-refresh" : "folder-music"
                    text: pg.view.state === "timeout" ? "Search again" : "Library only"
                    display: Controls.AbstractButton.IconOnly
                    checkable: pg.view.state !== "timeout"
                    checked: pg.libraryOnly && pg.view.state !== "timeout"
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: pg.view.state === "timeout" ? "Search again" : "Only results from your library"
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: pg.view.state === "timeout" ? pg.runSearch(input.text) : (pg.libraryOnly = !pg.libraryOnly)
                }
            }
        }
        Controls.ToolBar {
            Layout.fillWidth: true
            visible: selState.active
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            Kirigami.Theme.inherit: false
            contentItem: SelectionBar {
                sel: selState
                surface: pg.barSurface
                kind: pg.selKind !== "" ? pg.selKind : "track"
                menuContext: "search"
            }
        }
    }

    ColumnLayout {
        width: pg.width - Kirigami.Units.largeSpacing * 2
        spacing: Ui.blockGap

        // ---- autocomplete
        ColumnLayout {
            id: suggest
            visible: pg.suggesting
            Layout.fillWidth: true
            spacing: 0
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                visible: pg.sug.state === "Timeout" || pg.sug.state === "Error"
                type: Kirigami.MessageType.Warning
                text: pg.sug.notice || (pg.sug.state === "Timeout" ? "Can't connect to Roon Search. Library results only." : "Can't connect to Roon Search.")
            }
            Repeater {
                model: pg.sug.rows || []
                delegate: Controls.ItemDelegate {
                    id: sg
                    required property var modelData
                    readonly property string skind: modelData.suggestKind || modelData.kind || "text"
                    Layout.fillWidth: true
                    onClicked: {
                        if (skind === "text") {
                            input.text = modelData.title || "";
                            pg.submit();
                        } else {
                            pg.open(Object.assign({}, modelData, { kind: modelData.kind || skind }));
                        }
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            visible: sg.skind === "text"
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            source: "edit-find"
                            color: Kirigami.Theme.disabledTextColor
                        }
                        PersonAvatar {
                            visible: sg.skind === "artist"
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                            Layout.preferredHeight: Layout.preferredWidth
                            name: sg.modelData.title || ""
                            imageKey: sg.modelData.image || ""
                            requestSize: 96
                        }
                        CoverImage {
                            visible: sg.skind !== "text" && sg.skind !== "artist"
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                            Layout.preferredHeight: Layout.preferredWidth
                            imageKey: sg.modelData.image || ""
                            requestSize: 96
                            fallbackIcon: pg.placeholderFor(sg.skind)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: sg.modelData.title || ""; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: sg.skind === "text" ? "" : [sg.skind.charAt(0).toUpperCase() + sg.skind.slice(1), sg.modelData.subtitle].filter(x => !!x).join(" · ")
                                elide: Text.ElideRight
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                visible: !pg.sug.loading && (pg.sug.rows || []).length === 0 && pg.sug.terms === input.text.trim()
                text: "No results found"
                color: Kirigami.Theme.disabledTextColor
            }
            Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !!pg.sug.loading; running: visible }
            Controls.ItemDelegate {
                Layout.fillWidth: true
                icon.name: "edit-find"
                text: "See all results"
                font.weight: Font.DemiBold
                onClicked: pg.submit()
            }
        }

        // ---- RECENT (empty field)
        ColumnLayout {
            visible: !pg.typed && !pg.suggesting
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                visible: Roon.recentSearches.length > 0
                Layout.fillWidth: true
                Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Recent" }
                Controls.ToolButton { text: "Clear all"; icon.name: "edit-clear-history"; onClicked: Roon.clearRecentSearches() }
            }
            Repeater {
                model: Roon.recentSearches
                delegate: Controls.ItemDelegate {
                    id: rec
                    required property var modelData
                    Layout.fillWidth: true
                    // A recent with nowhere to go (a composition) takes no click; its ✕ still works.
                    enabled: true
                    hoverEnabled: pg.canOpen(modelData)
                    onClicked: if (pg.canOpen(modelData)) pg.openRecent(modelData)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Rectangle {
                            visible: rec.modelData.kind === "query"
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                            Layout.preferredHeight: Layout.preferredWidth
                            radius: width / 2
                            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08)
                            Kirigami.Icon {
                                anchors.centerIn: parent
                                width: Kirigami.Units.iconSizes.smallMedium
                                height: width
                                source: "edit-find"
                                color: Kirigami.Theme.textColor
                                isMask: true
                            }
                        }
                        PersonAvatar {
                            visible: rec.modelData.kind === "artist" || rec.modelData.kind === "composer"
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                            Layout.preferredHeight: Layout.preferredWidth
                            name: rec.modelData.title || ""
                            imageKey: rec.modelData.image || ""
                            requestSize: 120
                        }
                        CoverImage {
                            visible: rec.modelData.kind !== "query" && rec.modelData.kind !== "artist" && rec.modelData.kind !== "composer"
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                            Layout.preferredHeight: Layout.preferredWidth
                            imageKey: rec.modelData.image || ""
                            requestSize: 120
                            fallbackIcon: pg.placeholderFor(rec.modelData.kind)
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { Layout.fillWidth: true; text: rec.modelData.title || ""; elide: Text.ElideRight }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: rec.modelData.kind !== "query" && text !== ""
                                text: [rec.modelData.label, rec.modelData.subtitle].filter(s => !!s).join(" · ")
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                        Controls.ToolButton {
                            icon.name: "window-close-symbolic"
                            text: "Remove"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            onClicked: Roon.removeRecentSearch(rec.modelData.id)
                        }
                    }
                }
            }
            EmptyState {
                visible: Roon.recentSearches.length === 0
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.gridUnit * 3
                iconName: "edit-find"
                text: "Search your library and streaming services."
            }
        }

        // ---- results
        Kirigami.Heading {
            visible: pg.typed
            Layout.fillWidth: true
            level: 1
            wrapMode: Text.Wrap
            text: pg.sectionInfo ? "All " + pg.sectionInfo.noun + " search results for “" + input.text.trim() + "”"
                                 : "Search results for “" + input.text.trim() + "”"
        }
        Kirigami.InlineMessage {
            visible: pg.typed && pg.view.state === "timeout"
            Layout.fillWidth: true
            type: Kirigami.MessageType.Warning
            text: "Can't connect to Roon Search. Library results only."
        }

        // Top result: the one the Core picked (its library pick with Library only on).
        Controls.ItemDelegate {
            id: topCard
            visible: pg.typed && !pg.sectionInfo && pg.topHit.title !== undefined
            Layout.preferredWidth: Math.min(parent.width, Kirigami.Units.gridUnit * 30)
            readonly property bool round: pg.topHit.kind === "artist" || pg.topHit.kind === "composer"
            enabled: pg.canOpen(pg.topHit)
            padding: Kirigami.Units.largeSpacing
            background: Rectangle {
                radius: Kirigami.Units.cornerRadius * 2
                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, topCard.hovered ? 0.2 : 0.12)
            }
            onClicked: pg.open(pg.topHit)
            contentItem: RowLayout {
                spacing: Kirigami.Units.gridUnit
                PersonAvatar {
                    visible: topCard.round
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 7
                    Layout.preferredHeight: Layout.preferredWidth
                    name: pg.topHit.title || ""
                    imageKey: pg.topHit.image || ""
                    requestSize: 300
                }
                CoverImage {
                    visible: !topCard.round
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 7
                    Layout.preferredHeight: Layout.preferredWidth
                    imageKey: pg.topHit.image || ""
                    requestSize: 300
                    radius: Kirigami.Units.cornerRadius * 2
                    fallbackIcon: pg.placeholderFor(pg.topHit.kind)
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Top result"; color: Kirigami.Theme.disabledTextColor; font.weight: Font.DemiBold }
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 2
                        text: pg.topHit.title || ""
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: [pg.topHit.label, topCard.round ? "" : pg.topHit.subtitle].filter(s => !!s).join(" · ")
                        elide: Text.ElideRight
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }

        Repeater {
            model: pg.typed ? (pg.sectionInfo ? [pg.sectionInfo] : pg.orderedSections) : []
            delegate: ResultSection {
                required property var modelData
                Layout.fillWidth: true
                info: modelData
                all: !!pg.sectionInfo
            }
        }

        // Searching / nothing found / failed (Roon's own wording).
        ColumnLayout {
            visible: pg.typed && !pg.anyResult
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit
            spacing: Kirigami.Units.largeSpacing
            Controls.BusyIndicator {
                visible: pg.view.state === "searching" || !pg.fresh
                running: visible
                Layout.alignment: Qt.AlignHCenter
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 3
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                text: pg.view.state === "searching" || !pg.fresh ? "Searching for “" + input.text.trim() + "”…"
                    : pg.view.state === "error" ? "There was a problem with your search"
                    : pg.libraryOnly && pg.anyUnfiltered ? "No search results match “" + input.text.trim() + "” in your library"
                    : "No results found for “" + input.text.trim() + "”"
            }
            Controls.Label {
                visible: pg.view.state === "done" && pg.fresh && !(pg.libraryOnly && pg.anyUnfiltered)
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                color: Kirigami.Theme.disabledTextColor
                text: "Please make sure your words are spelled correctly, or use fewer or different keywords."
            }
            Controls.Button {
                visible: pg.view.state === "error" || (pg.view.state === "done" && pg.libraryOnly && pg.anyUnfiltered)
                Layout.alignment: Qt.AlignHCenter
                text: pg.view.state === "error" ? "Try again" : "Show all results"
                icon.name: pg.view.state === "error" ? "view-refresh" : "edit-find"
                onClicked: pg.view.state === "error" ? pg.runSearch(input.text) : (pg.libraryOnly = false)
            }
        }
    }
}
