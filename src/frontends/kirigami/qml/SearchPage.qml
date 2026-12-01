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
        { id: "stations", title: "Live Radio", noun: "live radio", style: "covers", rows: 1 }
    ]
    // Library only: library items, shown as their library copy.
    // Filter (beside Library only): narrows the results on the page by text, on the client.
    property string resultFilter: ""
    function rowsOf(id) {
        let xs = view[id] || [];
        if (libraryOnly)
            xs = xs.filter(x => x.lib).map(x => x.libRow || x);
        const q = resultFilter.trim().toLowerCase();
        return q === "" ? xs : xs.filter(x => [x.title, x.name, x.subtitle, x.detail, x.label].some(f => String(f || "").toLowerCase().indexOf(q) >= 0));
    }
    readonly property var topHit: (libraryOnly ? view.libTop : view.top) || ({})
    readonly property bool anyResult: topHit.title !== undefined || sections.some(s => rowsOf(s.id).length > 0)
    readonly property bool anyUnfiltered: (view.top || {}).title !== undefined || sections.some(s => (view[s.id] || []).length > 0)
    readonly property var sectionInfo: sections.find(s => s.id === section) || null
    readonly property bool fresh: view.terms === input.text    // the results on screen are for what is typed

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
        case "track": if (item.albumKey) root.openAlbum(item.albumKey); break;
        case "playlist": root.openPlaylist(item.oid); break;
        case "genre": root.openGenre(item.title); break;
        case "tag": if (item.key) root.openTag(item.key); else root.showPage("tags"); break;
        case "station": Roon.activateRow(item); break;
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
    function sourceLabel(s) { return s === "tidal" ? "TIDAL" : s === "qobuz" ? "Qobuz" : s === "kkbox" ? "KKBOX" : s === "nugs" ? "nugs.net" : ""; }
    function placeholderFor(kind) {
        return kind === "track" ? "audio-x-generic" : kind === "work" ? "view-media-playlist" : kind === "station" ? "radio"
             : kind === "playlist" ? "media-playlist-audio" : kind === "tag" ? "tag" : "media-optical-audio";
    }

    Component.onCompleted: {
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
            model: parent.sources
            delegate: Item {
                required property string modelData
                width: modelData === "library" ? Kirigami.Units.iconSizes.small : tag.width
                height: Kirigami.Units.iconSizes.small
                Kirigami.Icon {
                    visible: parent.modelData === "library"
                    anchors.fill: parent
                    source: "folder-music"
                    color: Kirigami.Theme.disabledTextColor
                    isMask: true
                }
                Rectangle {
                    id: tag
                    visible: parent.modelData !== "library"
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
        readonly property int preview: info.style === "chips" ? 12 : cols * (info.rows || 1)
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
                onClicked: root.openSearch(input.text, sec.info.id)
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
                    required property var modelData
                    Layout.preferredWidth: sec.cellW
                    Layout.alignment: Qt.AlignTop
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
                    isPick: modelData.kind === "album" && !!modelData.isPick
                    onClicked: pg.open(modelData)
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
                    readonly property bool isTrack: sec.info.style === "tracks"
                    Layout.preferredWidth: sec.cellW
                    Layout.alignment: Qt.AlignTop
                    onPressed: hold.consumed = false
                    onClicked: if (!hold.consumed) pg.open(modelData)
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
                            Controls.ToolTip.visible: hovered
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
                    Layout.preferredWidth: sec.cellW
                    Layout.alignment: Qt.AlignTop
                    enabled: !!modelData.key
                    onClicked: pg.open(modelData)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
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

    header: Controls.ToolBar {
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
                visible: pg.anyResult || pg.resultFilter !== ""
                Layout.preferredWidth: Kirigami.Units.gridUnit * (pg.width < Kirigami.Units.gridUnit * 30 ? 6 : 9)
                placeholderText: "Filter"
                text: pg.resultFilter
                onTextEdited: pg.resultFilter = text
            }
            Controls.ToolButton {
                icon.name: "folder-music"
                text: "Library only"
                display: pg.width < Kirigami.Units.gridUnit * 30 ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                checkable: true
                checked: pg.libraryOnly
                Controls.ToolTip.visible: hovered
                Controls.ToolTip.text: "Only results from your library"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: pg.libraryOnly = !pg.libraryOnly
            }
        }
    }

    ColumnLayout {
        width: pg.width - Kirigami.Units.largeSpacing * 2
        spacing: Kirigami.Units.largeSpacing * 1.5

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
                            Controls.ToolTip.visible: hovered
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
            model: pg.typed ? (pg.sectionInfo ? [pg.sectionInfo] : pg.sections) : []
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
