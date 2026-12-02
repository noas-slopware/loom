import QtQuick
import QtQuick.Controls.Basic
import QtCore
import Loom

// Search (Ctrl+F), Roon's flow: the empty field lists RECENT searches (the Core keeps them per
// profile: past queries and opened items, each removable), typing searches the library and the
// streaming services, Enter records the query and opening a result records the result. Results
// follow Roon's results page: Top result, Artists, Albums, Tracks, Composers, Compositions,
// Playlists, Tags, Genres, Live Radio, each with More (a view-all page in the history). Library
// only filters client-side, like Roon. Laid out with DMS / M3 Expressive parts.
Item {
    id: root
    property string terms: ""      // the history entry's query
    property string section: ""    // view-all: a section id below
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal openPlaylist(string oid)
    signal openGenre(string name)
    signal openTag(string id)
    signal openTags
    signal trackMenu(string oid, var item)
    signal showSection(string terms, string section)
    signal remember(string terms, string section)   // keep the query in the history entry (Back comes back to it)

    readonly property real margin: Ui.spacingXL
    // Roon draws classical results on its classical background (atom-classical-background): a tertiary wash here.
    Rectangle { anchors.fill: parent; z: -1; visible: !!root.view.isClassical && root.typed; color: Theme.withAlpha(Theme.tertiaryContainer, 0.35) }
    readonly property var view: Roon.searchView
    // Autocomplete (docs: Search autocomplete): the dropdown shows while she types, until Enter,
    // "See all results" or a pick. The full search (the results page) runs on those.
    property bool suggesting: false
    readonly property var sug: Roon.searchSuggest || ({})
    // Artist and album rows come as the library's own row maps (name / artist, no kind): shape them like search results.
    function suggestItem(r) {
        const k = r.suggestKind;
        return Object.assign({}, r, { kind: r.kind || k, title: r.title || r.name || "", subtitle: r.subtitle || (k === "album" ? r.artist : "") || "" });
    }
    readonly property var sugRows: sug.terms === input.text.trim() ? (sug.rows || []).map(suggestItem) : []
    // Text filter on the results (Roon: the Filter next to the Library toggle), client side.
    property bool filtering: false
    property string resultFilter: ""
    function passes(x) {
        const f = root.resultFilter.trim().toLowerCase();
        if (!root.filtering || f === "") return true;
        return String(x.title || x.name || "").toLowerCase().indexOf(f) >= 0 || String(x.subtitle || x.artist || "").toLowerCase().indexOf(f) >= 0;
    }
    readonly property bool typed: input.text.trim() !== ""
    // Roon remembers the Library toggle.
    Settings { id: prefs; category: "search"; property bool libraryOnly: false }
    property alias libraryOnly: prefs.libraryOnly

    // The page the search started from is a Live Radio page: Roon puts "Live Radio" first.
    property bool fromRadio: false
    signal openPage(string page, var args)
    readonly property var allSections: ({
        artists: { id: "artists", title: "Artists", noun: "artist", style: "circles", rows: 1 },
        albums: { id: "albums", title: "Albums", noun: "album", style: "rows", rows: 2 },
        tracks: { id: "tracks", title: "Tracks", noun: "track", style: "tracks", rows: 3 },
        composers: { id: "composers", title: "Composers", noun: "composer", style: "circles", rows: 1 },
        works: { id: "works", title: "Compositions", noun: "composition", style: "works", rows: 2 },
        playlists: { id: "playlists", title: "Playlists", noun: "playlist", style: "covers", rows: 1 },
        tags: { id: "tags", title: "Tags", noun: "tag", style: "chips", rows: 1 },
        genres: { id: "genres", title: "Genres", noun: "genre", style: "chips", rows: 1 },
        labels: { id: "labels", title: "Labels", noun: "label", style: "chips", rows: 1 },
        stations: { id: "stations", title: "Live Radio", noun: "live radio", style: "covers", rows: 1 }
    })
    // Roon's order: Composers and Compositions follow Tags, or lead when the results are classical (results.is_classical);
    // Live Radio leads when the search came from a Live Radio page.
    readonly property var sections: {
        let ids = root.view.isClassical ? ["composers", "works", "artists", "albums", "tracks", "playlists", "tags", "genres", "labels", "stations"]
                                        : ["artists", "albums", "tracks", "playlists", "tags", "composers", "works", "genres", "labels", "stations"];
        if (root.fromRadio) ids = ["stations"].concat(ids.filter(i => i !== "stations"));
        return ids.map(i => root.allSections[i]);
    }
    // nugs "Shows": Venues / Songs (component_nugs_carousel_tabs).
    property string nugsTab: "venues"
    readonly property var nugsVenues: (root.view.nugsVenues || []).filter(root.passes)
    readonly property var nugsSongs: (root.view.nugsSongs || []).filter(root.passes)
    // Library only: library items, shown as their library copy.
    function rows(id) {
        const xs = root.view[id] || [];
        return (root.libraryOnly ? xs.filter(x => x.lib).map(x => x.libRow || x) : xs).filter(root.passes);
    }
    readonly property var topHit: (root.libraryOnly ? root.view.libTop : root.view.top) || ({})
    readonly property bool anyResult: root.topHit.title !== undefined || root.sections.some(s => root.rows(s.id).length > 0)
    readonly property bool anyUnfiltered: (root.view.top || {}).title !== undefined || root.sections.some(s => (root.view[s.id] || []).length > 0)
    readonly property var sectionInfo: root.sections.find(s => s.id === root.section) || null

    // Roon's result selection (SV-91): album, track, artist, composer and work cells (unifiedalbum, unifiedtrack, performer,
    // composer, work) join one selection of one kind; Ctrl+A selects every result of that kind, Ctrl+D none, Ctrl+click or a
    // tick starts it, a click ticks while it runs. The shared bar is loomd's selectionBar for that kind's surface.
    property string selKind: ""
    readonly property var kindSurface: ({ album: "albums", track: "tracks", artist: "artists", composer: "composers", work: "works" })
    SelectionState {
        id: srSel
        surface: root.kindSurface[root.selKind] || "albums"
        kind: root.selKind || "album"
        context: root.selKind === "track" ? "tracks" : "grid"
    }
    readonly property alias sel: srSel
    readonly property bool selecting: srSel.active
    function pickable(m) { return !!m && !!m.oid && !!root.kindSurface[m.kind]; }
    function pick(m) {
        if (!root.pickable(m)) return;
        if (srSel.active && root.selKind !== "" && root.selKind !== m.kind) srSel.selectNone();
        root.selKind = m.kind;
        if (!srSel.active) srSel.begin();
        srSel.toggle(String(m.oid), { oid: String(m.oid), key: m.key || "" });
    }
    // A click: ticks while selecting (or with Ctrl), opens otherwise.
    function activate(m) {
        if (root.pickable(m) && (srSel.active || (Qt.application.keyboardModifiers & Qt.ControlModifier))) root.pick(m);
        else root.open(m);
    }
    function isTicked(m) { return srSel.active && !!m && !!m.oid && root.selKind === m.kind && srSel.ticked(String(m.oid)); }
    function closeSelection() { srSel.close(); root.selKind = ""; }
    function selectAll() {
        let kind = root.selKind;
        if (kind === "") for (const s of root.sections) { const r = root.rows(s.id).find(x => root.pickable(x)); if (r) { kind = r.kind; break; } }
        if (kind === "") return;
        root.selKind = kind;
        if (!srSel.active) srSel.begin();
        const p = {};
        for (const s of root.sections) for (const r of root.rows(s.id)) if (r.kind === kind && root.pickable(r)) p[String(r.oid)] = { oid: String(r.oid), key: r.key || "" };
        srSel.all = false; srSel.except = ({}); srSel.picked = p; srSel.bump();
    }
    Shortcut { sequence: "Ctrl+A"; enabled: root.visible && root.typed; onActivated: root.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: srSel.selectNone() }
    SelectionBar { sel: srSel; visible: srSel.active }
    function runSearch(text) { debounce.stop(); Roon.search(text); }
    // "/" (Main.qml): the results Filter.
    function focusFilter() { filtering = true; filterField.forceActiveFocus(); }
    function closeSuggest() { suggesting = false; debounce.stop(); Roon.muse("searchSuggestClear"); }
    function pickSuggestion(r) {
        closeSuggest();
        if (r.suggestKind === "text") {
            input.text = r.title;
            submit();
        } else {
            open(r, true);
        }
    }
    // Enter: search now (unless these results are already up) and record the query.
    function submit() {
        const t = input.text.trim();
        if (t === "")
            return;
        closeSuggest();
        if (root.view.terms !== input.text || root.view.state === "error")
            runSearch(input.text);
        Roon.addRecentSearch({ kind: "query", title: t });
        root.remember(input.text, root.section);
    }
    // Open a result where it lives; record it as a recent search like Roon (record = false for
    // entries that already are recents, and for screenshot hooks).
    // What has somewhere to go.
    function canOpen(item) {
        if (!item)
            return false;
        switch (item.kind) {
        case "artist": case "composer": case "album": case "work": return !!item.key;
        case "track": return !!item.albumKey;
        case "playlist": case "station": return !!item.oid;
        case "genre": case "tag": case "label": case "nugsSong": case "nugsVenue": return !!item.title;
        case "query": return true;
        default: return false;
        }
    }
    function open(item, record) {
        if (!root.canOpen(item) || item.kind === "query")
            return;
        root.remember(input.text, root.section);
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
        case "tag": if (item.key) root.openTag(item.key); else root.openTags(); break;
        case "station": Roon.activateRow(item); break;
        // A label: the album browser focused on it (Roon's label page lists the label's albums).
        case "label": Roon.setAlbumsView({ focus: [{ column: "labels", id: item.oid || item.key, text: item.title, exclude: false }], favorites: false, filter: "" }); root.openPage("albums", {}); break;
        case "nugsSong": root.openPage("nugssong", { song: item.title }); break;
        case "nugsVenue": root.openPage("nugsvenue", { venue: item.id || item.key, name: item.title }); break;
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
    // Screenshot hooks (Main.qml): open a result without recording it; the recents' own
    // handlers (Main only calls this one with --mock).
    function hookOpen(id, n) {
        const item = id === "top" ? root.topHit : root.rows(id)[n];
        if (!item || !item.kind)
            return false;
        root.open(item, false);
        return true;
    }
    // Screenshot hook: type into the field like a user (autocomplete dropdown).
    function hookType(text) { input.text = text; suggesting = true; Roon.muse("searchSuggest", { terms: text.trim() }); }
    function hookRecents(what) {
        if (what === "remove" && Roon.recentSearches.length)
            Roon.removeRecentSearch(Roon.recentSearches[0].id);
        else if (what === "clear")
            Roon.clearRecentSearches();
        else if (what === "submit") {
            input.text = "kessoku band";
            root.submit();
            input.text = "";
            root.runSearch("");
        }
    }
    function sourceLabel(s) { return s === "tidal" ? "Tidal" : s === "qobuz" ? "Qobuz" : s === "kkbox" ? "KKBox" : s === "nugs" ? "nugs" : ""; }
    // A service's badge is hidden when the album badge setting for it (show_album_qobuz / tidal / kkbox, here prefs.albumQobuz /
    // albumTidal / albumKkbox, Settings > Albums) says hide; "library" and nugs always show (SV-92).
    function showSource(s) {
        const p = Roon.prefs;
        return s === "tidal" ? p.albumTidal !== false : s === "qobuz" ? p.albumQobuz !== false : s === "kkbox" ? p.albumKkbox !== false : true;
    }

    Component.onCompleted: {
        input.text = root.terms;
        // A fresh page starts empty (RECENT); an entry from the history gets its results back.
        if (root.terms === "" || root.view.terms !== root.terms)
            runSearch(root.terms);
        Roon.loadRecentSearches();
        input.forceActiveFocus();
    }
    onTermsChanged: {
        if (root.terms !== input.text) {
            input.text = root.terms;
            runSearch(root.terms);
        }
    }
    // Roon's autocomplete waits for a pause in typing too.
    Timer { id: debounce; interval: 250; onTriggered: if (root.suggesting && input.text.trim() !== "") Roon.muse("searchSuggest", { terms: input.text.trim() }) }

    // A baseline-anchored text line: siblings line up whatever font the glyphs fall back to.
    component Line: StyledText {
        property real base: 16
        anchors.baseline: parent.top
        anchors.baselineOffset: base
    }
    component Heading: Item {
        property alias text: label.text
        default property alias extra: right.data
        width: parent ? parent.width : 0
        height: 40
        StyledText { id: label; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium }
        Row { id: right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: Ui.spacingS }
    }
    // Where a result comes from: the library icon, or the service's name.
    component SourceBadges: Row {
        property var sources: []
        spacing: Ui.spacingXS
        Repeater {
            model: parent.sources.filter(x => root.showSource(x))
            delegate: Item {
                required property string modelData
                width: modelData === "library" ? Ui.iconSizeSmall : badge.width
                height: 16
                DIcon { visible: parent.modelData === "library"; name: "library_music"; size: Ui.iconSizeSmall; anchors.centerIn: parent }
                Rectangle {
                    id: badge
                    visible: parent.modelData !== "library"
                    width: badgeText.implicitWidth + Ui.spacingS
                    height: 16
                    radius: Theme.radius("xs")
                    color: Theme.surfaceContainerHighest
                    StyledText {
                        id: badgeText
                        anchors.centerIn: parent
                        text: root.sourceLabel(parent.parent.modelData)
                        font.pixelSize: 10
                        font.weight: Ui.fontWeightBold
                        color: Theme.onSurfaceVariant
                    }
                }
            }
        }
    }
    // Right-click / long-press on a result that isn't a track: the item menu of its kind (Roon's search context).
    function menuKindOf(item) {
        const k = item ? item.kind : "";
        if (!item || !item.oid) return "";
        return ["album", "artist", "playlist", "work", "composer", "tag", "genre", "station"].indexOf(k) >= 0 ? k : "";
    }
    function menuAt(item, source, x, y, round) {
        const k = menuKindOf(item);
        if (k !== "") Ui.contextMenu(k, item.oid || item.key || "", source, x, y, { context: "search", title: item.title || "", subtitle: item.subtitle || "", image: item.image || "",
                                                                                   round: !!round, albumKey: k === "album" ? (item.key || "") : "", key: item.key || "" });
    }
    // A compact result row (Roon's album / track cells): art, two or three lines, trailing bits.
    component ResultRow: Rectangle {
        id: rr
        property var item: ({})
        property real art: 56
        property bool round: false
        property bool menu: false
        property bool detailLine: false
        readonly property bool ticked: root.isTicked(rr.item)
        signal activated
        signal menuRequested(var anchor)
        height: art + Ui.spacingS * 2
        radius: Theme.radius("m")
        color: "transparent"
        border.width: rr.ticked ? 3 : 0
        border.color: Theme.primary
        StateLayer { radius: rr.radius; hovered: rrMouse.containsMouse; pressed: rrMouse.pressed }
        MouseArea { id: rrMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!rrCtx.consumeClick()) rr.activated(); } }
        // Right-click / long-press: the row's ⋯ menu at the pointer.
        Item { id: rrPointer; objectName: "pointer"; width: 1; height: 1 }
        ContextTap {
            id: rrCtx
            onRequested: (x, y) => { if (rr.menu) { rrPointer.x = x; rrPointer.y = y; rr.menuRequested(rrPointer); } else root.menuAt(rr.item, rr, x, y, rr.round); }
        }
        CoverArt {
            id: rrArt
            x: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            width: rr.art
            height: rr.art
            requestSize: 128
            radius: Theme.radius("s")
            circle: rr.round
            imageKey: rr.item.image || ""
            placeholderIcon: rr.item.kind === "track" ? "music_note" : rr.item.kind === "work" ? "piano" : "album"
        }
        Item {
            id: rrText
            anchors.left: rrArt.right
            anchors.leftMargin: Ui.spacingM
            anchors.right: rrTrail.left
            anchors.rightMargin: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            height: rr.detailLine ? 58 : 40
            Line { width: parent.width; base: 15; text: rr.item.title || ""; font.weight: Ui.fontWeightMedium }
            Line {
                width: parent.width
                base: 35
                color: Theme.onSurfaceVariant
                text: rr.item.kind === "track" ? [rr.item.subtitle, rr.item.detail].filter(s => !!s).join(" · ") : (rr.item.subtitle || "")
            }
            Row {
                visible: rr.detailLine
                y: 42
                width: parent.width
                spacing: Ui.spacingS
                SourceBadges { sources: rr.item.sources || []; anchors.verticalCenter: parent.verticalCenter }
                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: rr.item.format || ""
                    visible: text !== ""
                    font.pixelSize: Ui.fontSizeSmall
                    color: Theme.onSurfaceVariant
                }
            }
        }
        Row {
            id: rrTrail
            anchors.right: parent.right
            anchors.rightMargin: Ui.spacingXS
            anchors.verticalCenter: parent.verticalCenter
            spacing: Ui.spacingXS
            SourceBadges { visible: !rr.detailLine; sources: rr.item.sources || []; anchors.verticalCenter: parent.verticalCenter }
            DIconButton { id: rrMenu; visible: rr.menu; icon: "more_horiz"; tooltip: "More"; onClicked: rr.menuRequested(rrMenu) }
        }
    }
    // A cover (or circle) with one or two baseline-aligned lines under it.
    component CoverCell: Item {
        id: cc
        property var item: ({})
        property bool round: false
        readonly property bool ticked: root.isTicked(cc.item)
        signal activated
        height: width + Ui.spacingS + (cc.item.subtitle && !cc.round ? 44 : 24)
        CoverArt {
            id: ccArt
            width: parent.width
            height: width
            circle: cc.round
            imageKey: cc.item.image || ""
            placeholderIcon: cc.round ? "person" : cc.item.kind === "station" ? "podcasts" : cc.item.kind === "playlist" ? "queue_music" : "album"
            placeholderText: cc.round ? Ui.initials(cc.item.title || "") : ""
            Rectangle {
                anchors.fill: parent
                radius: cc.round ? width / 2 : ccArt.radius
                color: Theme.onSurface
                opacity: ccMouse.pressed ? Ui.pressOpacity : ccMouse.containsMouse ? Ui.hoverOpacity : 0
                Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
            }
        }
        Item {
            anchors.top: ccArt.bottom
            anchors.topMargin: Ui.spacingS
            width: parent.width
            height: 44
            Line {
                width: parent.width
                base: 15
                text: cc.item.title || ""
                font.weight: Ui.fontWeightMedium
                horizontalAlignment: cc.round ? Text.AlignHCenter : Text.AlignLeft
            }
            Line {
                visible: !cc.round && !!cc.item.subtitle
                width: parent.width
                base: 35
                text: cc.item.subtitle || ""
                color: Theme.onSurfaceVariant
            }
        }
        Rectangle { visible: cc.ticked; x: 0; y: 0; width: ccArt.width; height: ccArt.height; radius: cc.round ? width / 2 : ccArt.radius; color: "transparent"; border.width: 3; border.color: Theme.primary }
        Rectangle { visible: cc.ticked; x: Ui.spacingS; y: Ui.spacingS; width: 24; height: 24; radius: 12; color: Theme.primary; DIcon { anchors.centerIn: parent; name: "check"; size: Ui.iconSizeSmall; color: Theme.onPrimary } }
        MouseArea { id: ccMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!ccCtx.consumeClick()) cc.activated(); } }
        ContextTap { id: ccCtx; onRequested: (x, y) => root.menuAt(cc.item, cc, x, y, cc.round) }
    }
    // One results section: a heading with More, then a preview (or, as a view-all page, everything).
    component ResultSection: Column {
        id: sec
        property var info: ({})
        property bool all: false
        readonly property var items: root.rows(info.id)
        readonly property real gap: info.style === "circles" || info.style === "covers" ? Ui.spacingXL : Ui.spacingS
        readonly property int cols: info.style === "circles" || info.style === "covers" ? Math.max(2, Math.floor((width + gap) / (160 + gap)))
                                  : info.style === "works" ? 2 : width >= 900 ? 3 : 2
        readonly property int preview: info.style === "chips" ? 12 : cols * (info.rows || 1)
        readonly property var shown: all ? items : items.slice(0, preview)
        readonly property real cellWidth: (width - gap * (cols - 1)) / cols
        width: parent ? parent.width : 0
        spacing: Ui.spacingS
        visible: items.length > 0
        Heading {
            visible: !sec.all
            text: sec.info.title || ""
            DButton {
                visible: sec.items.length > sec.preview
                variant: "tonal"
                text: "More"
                buttonHeight: Ui.buttonHeightXS
                onClicked: root.showSection(input.text, sec.info.id)
            }
        }
        Grid {
            visible: sec.info.style !== "chips"
            columns: sec.cols
            columnSpacing: sec.gap
            rowSpacing: sec.info.style === "circles" || sec.info.style === "covers" ? Ui.spacingL : Ui.spacingXS
            Repeater {
                model: sec.info.style === "circles" || sec.info.style === "covers" ? sec.shown : []
                delegate: CoverCell {
                    required property var modelData
                    width: sec.cellWidth
                    item: modelData
                    round: sec.info.style === "circles"
                    onActivated: root.activate(modelData)
                }
            }
            Repeater {
                model: sec.info.style === "rows" || sec.info.style === "tracks" ? sec.shown : []
                delegate: ResultRow {
                    required property var modelData
                    width: sec.cellWidth
                    item: modelData
                    art: sec.info.style === "rows" ? 64 : 48
                    detailLine: sec.info.style === "rows"
                    menu: sec.info.style === "tracks" && !!modelData.oid
                    onActivated: root.activate(modelData)
                    onMenuRequested: anchor => root.trackMenu(modelData.oid, anchor)
                }
            }
            // Compositions: clicking the card opens the composition; clicking the composer opens them.
            Repeater {
                model: sec.info.style === "works" ? sec.shown : []
                delegate: Rectangle {
                    id: wk
                    required property var modelData
                    width: sec.cellWidth
                    height: 64 + Ui.spacingS * 2
                    radius: Theme.radius("m")
                    color: "transparent"
                    border.width: root.isTicked(wk.modelData) ? 3 : 0
                    border.color: Theme.primary
                    StateLayer { visible: !!wk.modelData.key; radius: wk.radius; hovered: wkArea.containsMouse; pressed: wkArea.pressed }
                    MouseArea { id: wkArea; anchors.fill: parent; enabled: !!wk.modelData.key; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!wkCtx.consumeClick()) root.activate(wk.modelData); } }
                    ContextTap { id: wkCtx; onRequested: (x, y) => root.menuAt(wk.modelData, wk, x, y, false) }
                    CoverArt {
                        id: wkArt
                        x: Ui.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        width: 64
                        height: 64
                        requestSize: 128
                        radius: Theme.radius("s")
                        imageKey: wk.modelData.image || ""
                        placeholderIcon: "piano"
                    }
                    Item {
                        anchors.left: wkArt.right
                        anchors.leftMargin: Ui.spacingM
                        anchors.right: parent.right
                        anchors.rightMargin: Ui.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        height: 40
                        Line { width: parent.width; base: 15; text: wk.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                        Line {
                            id: composedBy
                            visible: !!wk.modelData.subtitle
                            base: 35
                            text: "Composed by "
                            color: Theme.onSurfaceVariant
                        }
                        LinkText {
                            visible: !!wk.modelData.subtitle
                            anchors.left: composedBy.right
                            anchors.right: parent.right
                            anchors.baseline: parent.top
                            anchors.baselineOffset: 35
                            text: wk.modelData.subtitle || ""
                            linkEnabled: !!wk.modelData.composerKey
                            onActivated: { root.remember(input.text, root.section); root.openArtist(wk.modelData.composerKey); }
                        }
                    }
                }
            }
        }
        Flow {
            visible: sec.info.style === "chips"
            width: parent.width
            spacing: Ui.spacingS
            Repeater {
                model: sec.info.style === "chips" ? sec.shown : []
                delegate: DChip {
                    required property var modelData
                    text: modelData.title
                    iconName: modelData.kind === "tag" ? "sell" : "category"
                    onClicked: root.open(modelData)
                }
            }
        }
    }

    // --- The field --------------------------------------------------------------------------
    Rectangle {
        id: field
        x: root.margin
        width: root.width - root.margin * 2
        height: 56
        radius: height / 2
        color: Theme.surfaceContainerHigh
        DIcon { id: fieldIcon; name: "search"; x: Ui.spacingL; anchors.verticalCenter: parent.verticalCenter }
        TextInput {
            id: input
            anchors.left: fieldIcon.right
            anchors.leftMargin: Ui.spacingM
            anchors.right: clearButton.visible ? clearButton.left : filterToggle.left
            anchors.rightMargin: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            color: Theme.onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeLarge
            selectionColor: Theme.primaryContainer
            selectedTextColor: Theme.onPrimaryContainer
            focus: true
            clip: true
            onAccepted: root.submit()
            onTextEdited: {
                if (root.section !== "")
                    root.remember(text, "");   // editing a view-all page goes back to all results
                if (text.trim() === "") {
                    root.closeSuggest();
                    root.runSearch("");
                    root.remember("", "");
                } else {
                    root.suggesting = true;
                    debounce.restart();
                }
            }
            Keys.onEscapePressed: event => { if (root.suggesting) { root.closeSuggest(); event.accepted = true; } else event.accepted = false; }
            Keys.onDownPressed: if (root.suggesting) sugList.forceActiveFocus()
            StyledText {
                anchors.fill: parent
                text: "Artists, albums, tracks, composers…"
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeLarge
                visible: input.text === ""
            }
        }
        DIconButton {
            id: clearButton
            visible: input.text !== ""
            anchors.right: filterToggle.left
            anchors.rightMargin: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            icon: "close"
            tooltip: "Clear"
            onClicked: {
                input.text = "";
                root.closeSuggest();
                root.runSearch("");
                root.remember("", "");
                input.forceActiveFocus();
            }
        }
        DChip {
            id: filterToggle
            anchors.right: libToggle.left
            anchors.rightMargin: Ui.spacingS
            anchors.verticalCenter: parent.verticalCenter
            text: root.width > 720 ? "Filter" : ""
            iconName: "filter_list"
            selected: root.filtering
            onClicked: { root.filtering = !root.filtering; if (!root.filtering) root.resultFilter = ""; else filterField.forceActiveFocus(); }
        }
        DChip {
            id: libToggle
            anchors.right: parent.right
            anchors.rightMargin: Ui.spacingM
            anchors.verticalCenter: parent.verticalCenter
            visible: (Roon.services || []).length > 0
            text: root.width > 720 ? "Library only" : ""
            iconName: "library_music"
            selected: root.libraryOnly
            onClicked: root.libraryOnly = !root.libraryOnly
        }
    }

    Flickable {
        id: scroller
        anchors.top: field.bottom
        anchors.topMargin: Ui.spacingL
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentHeight: body.height + Ui.spacingXXL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}

        Column {
            id: body
            x: root.margin
            width: root.width - root.margin * 2
            spacing: Ui.spacingXL

            // --- RECENT (empty field) ----------------------------------------------------------
            Column {
                visible: !root.typed
                width: parent.width
                spacing: Ui.spacingS
                Heading {
                    visible: Roon.recentSearches.length > 0
                    text: "Recent"
                    DButton { variant: "text"; text: "Clear all"; buttonHeight: Ui.buttonHeightXS; onClicked: Roon.clearRecentSearches() }
                }
                Column {
                    width: parent.width
                    spacing: 2
                    Repeater {
                        id: recentList
                        model: Roon.recentSearches
                        delegate: ListRow {
                            id: rec
                            required property var modelData
                            required property int index
                            width: parent.width
                            implicitHeight: 64
                            first: index === 0
                            last: index === recentList.count - 1
                            onClicked: if (root.canOpen(modelData)) root.openRecent(modelData)
                            // A recent with nowhere to go (a composition) takes no hover or click;
                            // its ✕ (declared later, on top) still works.
                            MouseArea {
                                anchors.fill: parent
                                anchors.leftMargin: -Ui.spacingL
                                anchors.rightMargin: -Ui.spacingL
                                enabled: !root.canOpen(rec.modelData)
                                hoverEnabled: true
                                acceptedButtons: Qt.AllButtons
                            }
                            Rectangle {
                                id: recLead
                                visible: rec.modelData.kind === "query"
                                width: 40; height: 40; radius: 20
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.surfaceContainerHighest
                                DIcon { anchors.centerIn: parent; name: "search"; size: Ui.iconSizeMedium }
                            }
                            CoverArt {
                                visible: rec.modelData.kind !== "query"
                                width: 40; height: 40
                                anchors.verticalCenter: parent.verticalCenter
                                requestSize: 128
                                radius: Theme.radius("xs")
                                circle: rec.modelData.kind === "artist" || rec.modelData.kind === "composer"
                                imageKey: rec.modelData.image || ""
                                placeholderIcon: rec.modelData.kind === "track" ? "music_note" : rec.modelData.kind === "station" ? "podcasts" : rec.modelData.kind === "tag" ? "sell" : "album"
                                placeholderText: circle ? Ui.initials(rec.modelData.title || "") : ""
                            }
                            Item {
                                anchors.left: recLead.right
                                anchors.leftMargin: Ui.spacingL
                                anchors.right: recRemove.left
                                anchors.rightMargin: Ui.spacingS
                                anchors.verticalCenter: parent.verticalCenter
                                height: rec.modelData.kind === "query" ? 20 : 40
                                Line { width: parent.width; base: 15; text: rec.modelData.title || "" }
                                Line {
                                    visible: rec.modelData.kind !== "query"
                                    width: parent.width
                                    base: 35
                                    color: Theme.onSurfaceVariant
                                    text: [rec.modelData.label, rec.modelData.subtitle].filter(s => !!s).join(" · ")
                                }
                            }
                            DIconButton {
                                id: recRemove
                                anchors.right: parent.right
                                anchors.rightMargin: -Ui.spacingS
                                anchors.verticalCenter: parent.verticalCenter
                                icon: "close"
                                tooltip: "Remove"
                                onClicked: Roon.removeRecentSearch(rec.modelData.id)
                            }
                        }
                    }
                }
                Column {
                    visible: Roon.recentSearches.length === 0
                    width: parent.width
                    topPadding: Ui.spacingXXL * 2
                    spacing: Ui.spacingM
                    DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "search"; size: 48; color: Theme.withAlpha(Theme.onSurfaceVariant, 0.6) }
                    StyledText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Search your library and streaming services."
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeLarge
                    }
                }
            }

            // --- Results ------------------------------------------------------------------------
            StyledText {
                visible: root.typed
                width: parent.width
                text: root.sectionInfo ? "All " + root.sectionInfo.noun + " search results for “" + input.text.trim() + "”"
                                       : "Search results for “" + input.text.trim() + "”"
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.compact ? Ui.fontSizeXXLarge : Ui.fontSizeDisplay
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                renderType: Text.QtRendering
            }
            DTextField {
                id: filterField
                visible: root.typed && root.filtering
                width: Math.min(parent.width, 420)
                placeholder: "Filter these results"
                onEdited: root.resultFilter = text
            }
            Rectangle {
                visible: root.typed && root.view.state === "timeout"
                width: parent.width
                height: 48
                radius: Theme.radius("l")
                color: Theme.secondaryContainer
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Ui.spacingL
                    spacing: Ui.spacingM
                    DIcon { name: "cloud_off"; color: Theme.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                    StyledText { text: "Can't connect to Roon Search. Library results only."; color: Theme.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            // Top result: the one the Core picked (its library pick with Library only on).
            Rectangle {
                id: topCard
                visible: root.typed && !root.sectionInfo && root.topHit.title !== undefined
                width: Math.min(parent.width, 520)
                height: 160
                radius: Theme.radius("xl")
                color: Theme.surfaceContainerLow
                readonly property bool round: root.topHit.kind === "artist" || root.topHit.kind === "composer"
                readonly property bool live: root.canOpen(root.topHit)
                StateLayer { radius: topCard.radius; hovered: topCard.live && topMouse.containsMouse; pressed: topCard.live && topMouse.pressed }
                CoverArt {
                    id: topArt
                    x: Ui.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    width: 128
                    height: 128
                    requestSize: 300
                    circle: topCard.round
                    radius: Theme.radius("l")
                    imageKey: root.topHit.image || ""
                    placeholderIcon: topCard.round ? "person" : root.topHit.kind === "track" ? "music_note" : root.topHit.kind === "work" ? "piano" : "album"
                    placeholderText: topCard.round ? Ui.initials(root.topHit.title || "") : ""
                }
                Item {
                    anchors.left: topArt.right
                    anchors.leftMargin: Ui.spacingXL
                    anchors.right: parent.right
                    anchors.rightMargin: Ui.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    height: 100
                    Line { base: 16; text: "Top result"; color: Theme.onSurfaceVariant; font.weight: Ui.fontWeightMedium }
                    Line {
                        width: parent.width
                        base: 54
                        text: root.topHit.title || ""
                        font.pixelSize: Ui.fontSizeXXLarge
                        font.weight: Ui.fontWeightMedium
                    }
                    Rectangle {
                        y: 72
                        width: kindText.implicitWidth + Ui.spacingM * 2
                        height: 28
                        radius: Theme.radius("s")
                        color: Theme.secondaryContainer
                        StyledText {
                            id: kindText
                            anchors.centerIn: parent
                            text: [root.topHit.label, root.topHit.kind === "artist" || root.topHit.kind === "composer" ? "" : root.topHit.subtitle].filter(s => !!s).join(" · ")
                            color: Theme.onSecondaryContainer
                            font.weight: Ui.fontWeightMedium
                        }
                    }
                }
                MouseArea { id: topMouse; anchors.fill: parent; enabled: topCard.live; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.open(root.topHit) }
            }
            Repeater {
                model: root.typed ? (root.sectionInfo ? [root.sectionInfo] : root.sections) : []
                delegate: ResultSection {
                    required property var modelData
                    info: modelData
                    all: !!root.sectionInfo
                }
            }
            // nugs "Shows": the Venues / Songs tabs; a tile opens the venue's or the song's shows; More the view-all.
            Column {
                visible: root.typed && !root.sectionInfo && root.nugsVenues.length + root.nugsSongs.length > 0
                width: parent.width
                spacing: Ui.spacingS
                Item {
                    width: parent.width
                    height: 40
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Ui.spacingL
                        StyledText { anchors.verticalCenter: parent.verticalCenter; text: "Shows"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium }
                        ConnectedButtonGroup {
                            buttonHeight: Ui.buttonHeightXS
                            value: root.nugsTab
                            options: [{ text: "Venues", value: "venues" }, { text: "Songs", value: "songs" }]
                            onSelected: v => root.nugsTab = v
                        }
                    }
                    DButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: "More"; onClicked: root.openPage("nugssearch", { terms: input.text.trim(), tab: root.nugsTab }) }
                }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingS
                    Repeater {
                        model: (root.nugsTab === "venues" ? root.nugsVenues : root.nugsSongs).slice(0, 12)
                        delegate: DChip { required property var modelData; iconName: root.nugsTab === "venues" ? "location_on" : "music_note"; text: modelData.title || ""; onClicked: root.open(modelData) }
                    }
                }
            }

            // Searching / nothing found / failed (Roon's own wording).
            Column {
                visible: root.typed && !root.anyResult
                width: parent.width
                topPadding: Ui.spacingXL
                spacing: Ui.spacingM
                readonly property bool busy: root.view.state === "searching" || root.view.terms !== input.text
                LoadingState { visible: parent.busy; width: parent.width; text: "Searching for “" + input.text.trim() + "”…" }
                EmptyState {
                    visible: !parent.busy
                    width: parent.width
                    icon: root.view.state === "error" ? "error" : "search_off"
                    text: root.view.state === "error" ? "There was a problem with your search"
                        : root.libraryOnly && root.anyUnfiltered ? "No search results match “" + input.text.trim() + "” in your library"
                        : "No results found for “" + input.text.trim() + "”"
                }
                StyledText {
                    visible: root.view.state === "done" && root.view.terms === input.text && !(root.libraryOnly && root.anyUnfiltered)
                    width: parent.width
                    wrapMode: Text.Wrap
                    color: Theme.onSurfaceVariant
                    text: "Please make sure your words are spelled correctly, or use fewer or different keywords."
                }
                DButton {
                    visible: root.view.state === "error" || (root.view.state === "done" && root.libraryOnly && root.anyUnfiltered)
                    variant: "tonal"
                    text: root.view.state === "error" ? "Try again" : "Show all results"
                    onClicked: root.view.state === "error" ? root.runSearch(input.text) : (root.libraryOnly = false)
                }
            }
        }
    }

    // --- Autocomplete dropdown (docs: Search autocomplete) ---------------------------------------
    Rectangle {
        id: suggestPanel
        visible: root.suggesting && root.typed
        z: 20
        x: root.margin
        y: field.y + field.height + Ui.spacingXS
        width: field.width
        height: Math.min(sugCol.implicitHeight + Ui.spacingS * 2, root.height - y - Ui.spacingL)
        radius: Theme.radius("xl")
        color: Theme.surfaceContainerHigh
        border.width: 1
        border.color: Theme.outlineVariant
        clip: true
        Flickable {
            id: sugFlick
            anchors.fill: parent
            anchors.margins: Ui.spacingS
            contentHeight: sugCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            SmoothWheel {}
            Column {
                id: sugCol
                width: sugFlick.width
                StyledText {
                    visible: !!root.sug.notice
                    width: parent.width
                    padding: Ui.spacingM
                    text: root.sug.notice || ""
                    color: Theme.onSurfaceVariant
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                LoadingState { compact: true; visible: root.sugRows.length === 0 && (!!root.sug.loading || root.sug.terms !== input.text.trim()); width: parent.width; text: "Searching…" }
                EmptyState { compact: true; visible: root.sugRows.length === 0 && !root.sug.loading && root.sug.terms === input.text.trim(); width: parent.width; icon: "search_off"; text: "No results found" }
                ListView {
                    id: sugList
                    width: parent.width
                    height: contentHeight
                    interactive: false
                    model: root.sugRows
                    currentIndex: -1
                    keyNavigationEnabled: true
                    Keys.onReturnPressed: if (currentIndex >= 0) root.pickSuggestion(root.sugRows[currentIndex])
                    Keys.onEnterPressed: if (currentIndex >= 0) root.pickSuggestion(root.sugRows[currentIndex])
                    // Up from the first row hands the cursor back to the field (it starts on none, like Roon).
                    Keys.onUpPressed: { if (currentIndex <= 0) { currentIndex = -1; input.forceActiveFocus(); } else decrementCurrentIndex(); }
                    Keys.onEscapePressed: { root.closeSuggest(); input.forceActiveFocus(); }
                    delegate: Item {
                        id: sr
                        required property var modelData
                        required property int index
                        readonly property bool isText: modelData.suggestKind === "text"
                        readonly property bool round: modelData.suggestKind === "artist"
                        width: sugList.width
                        height: 52
                        Rectangle { anchors.fill: parent; radius: Theme.radius("m"); color: sugList.activeFocus && sugList.currentIndex === sr.index ? Theme.secondaryContainer : "transparent" }
                        StateLayer { radius: Theme.radius("m"); hovered: sm.containsMouse; pressed: sm.pressed }
                        Item {
                            id: sLead
                            x: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            width: 36; height: 36
                            DIcon { visible: sr.isText || sr.modelData.suggestKind === "tag" || sr.modelData.suggestKind === "genre"; anchors.centerIn: parent
                                    name: sr.isText ? "search" : sr.modelData.suggestKind === "tag" ? "sell" : "category" }
                            CoverArt {
                                visible: !(sr.isText || sr.modelData.suggestKind === "tag" || sr.modelData.suggestKind === "genre")
                                anchors.fill: parent
                                requestSize: 72
                                circle: sr.round
                                radius: Theme.radius("xs")
                                imageKey: sr.modelData.image || ""
                                placeholderIcon: sr.modelData.suggestKind === "artist" ? "person" : sr.modelData.suggestKind === "work" ? "piano" : sr.modelData.suggestKind === "playlist" ? "queue_music" : "music_note"
                            }
                        }
                        Column {
                            anchors.left: sLead.right
                            anchors.leftMargin: Ui.spacingM
                            anchors.right: parent.right
                            anchors.rightMargin: Ui.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: sr.modelData.title || "" }
                            StyledText { width: parent.width; visible: text !== ""; text: sr.modelData.subtitle || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        }
                        MouseArea { id: sm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.pickSuggestion(sr.modelData) }
                    }
                }
                Item {
                    width: parent.width
                    height: 48
                    Rectangle { anchors.fill: parent; radius: Theme.radius("m"); color: "transparent" }
                    StateLayer { radius: Theme.radius("m"); hovered: allMouse.containsMouse; pressed: allMouse.pressed }
                    StyledText { anchors.centerIn: parent; text: "See all results"; color: Theme.primary; font.weight: Ui.fontWeightMedium }
                    MouseArea { id: allMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.submit() }
                }
            }
        }
    }
}
