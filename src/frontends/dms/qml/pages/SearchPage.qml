import QtQuick
import QtQuick.Controls.Basic
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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

    readonly property real margin: Style.spacingXL
    // Roon draws classical results on its classical background (atom-classical-background): a tertiary wash here.
    Rectangle { anchors.fill: parent; z: -1; visible: !!root.view.isClassical && root.typed; color: Style.withAlpha(Style.tertiaryContainer, 0.35) }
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
    component Line: LineText {
        property real base: 16
        anchors.baseline: parent.top
        anchors.baselineOffset: base
    }
    component Heading: Item {
        property alias text: label.text
        default property alias extra: right.data
        width: parent ? parent.width : 0
        height: 40
        LineText { id: label; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
        Row { id: right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: Style.spacingS }
    }
    // Where a result comes from: the library icon, or the service's name.
    component SourceBadges: Row {
        property var sources: []
        spacing: Style.spacingXS
        Repeater {
            model: parent.sources.filter(x => root.showSource(x))
            delegate: Item {
                required property string modelData
                width: modelData === "library" ? Style.iconSizeSmall : badge.width
                height: 16
                DIcon { color: Style.onSurfaceVariant; visible: parent.modelData === "library"; name: "library_music"; size: Style.iconSizeSmall; anchors.centerIn: parent }
                Rectangle {
                    id: badge
                    visible: parent.modelData !== "library"
                    width: badgeText.implicitWidth + Style.spacingS
                    height: 16
                    radius: Style.cornerRadiusXS
                    color: Style.chipSurfaceNested
                    LineText {
                        id: badgeText
                        anchors.centerIn: parent
                        text: root.sourceLabel(parent.parent.modelData)
                        font.pixelSize: 10
                        font.weight: Style.fontWeightBold
                        color: Style.onSurfaceVariant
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
        height: art + Style.spacingS * 2
        radius: Style.cornerRadiusM
        color: "transparent"
        border.width: rr.ticked ? 3 : 0
        border.color: Style.primary
        StateLayer { id: rrMouse; cornerRadius: rr.radius; anchors.fill: parent; onClicked: { if (!rrCtx.consumeClick()) rr.activated(); } }
        // Right-click / long-press: the row's ⋯ menu at the pointer.
        Item { id: rrPointer; objectName: "pointer"; width: 1; height: 1 }
        ContextTap {
            id: rrCtx
            onRequested: (x, y) => { if (rr.menu) { rrPointer.x = x; rrPointer.y = y; rr.menuRequested(rrPointer); } else root.menuAt(rr.item, rr, x, y, rr.round); }
        }
        CoverArt {
            id: rrArt
            x: Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            width: rr.art
            height: rr.art
            requestSize: 128
            radius: Style.cornerRadiusS
            circle: rr.round
            imageKey: rr.item.image || ""
            placeholderIcon: rr.item.kind === "track" ? "music_note" : rr.item.kind === "work" ? "piano" : "album"
        }
        Item {
            id: rrText
            anchors.left: rrArt.right
            anchors.leftMargin: Style.spacingM
            anchors.right: rrTrail.left
            anchors.rightMargin: Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            height: rr.detailLine ? 58 : 40
            Line { width: parent.width; base: 15; text: rr.item.title || ""; font.weight: Style.fontWeightMedium }
            Line {
                width: parent.width
                base: 35
                color: Style.onSurfaceVariant
                text: rr.item.kind === "track" ? [rr.item.subtitle, rr.item.detail].filter(s => !!s).join(" · ") : (rr.item.subtitle || "")
            }
            Row {
                visible: rr.detailLine
                y: 42
                width: parent.width
                spacing: Style.spacingS
                SourceBadges { sources: rr.item.sources || []; anchors.verticalCenter: parent.verticalCenter }
                LineText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: rr.item.format || ""
                    visible: text !== ""
                    font.pixelSize: Style.fontSizeSmall
                    color: Style.onSurfaceVariant
                }
            }
        }
        Row {
            id: rrTrail
            anchors.right: parent.right
            anchors.rightMargin: Style.spacingXS
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.spacingXS
            SourceBadges { visible: !rr.detailLine; sources: rr.item.sources || []; anchors.verticalCenter: parent.verticalCenter }
            LoomIconButton { id: rrMenu; visible: rr.menu; iconName: "more_horiz"; tooltipText: "More"; onClicked: rr.menuRequested(rrMenu) }
        }
    }
    // A cover (or circle) with one or two baseline-aligned lines under it.
    component CoverCell: Item {
        id: cc
        property var item: ({})
        property bool round: false
        readonly property bool ticked: root.isTicked(cc.item)
        signal activated
        height: width + Style.spacingS + (cc.item.subtitle && !cc.round ? 44 : 24)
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
                color: Style.onSurface
                opacity: ccMouse.pressed ? Style.stateLayerPressed : ccMouse.containsMouse ? Style.stateLayerHover : 0
                Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects } }
            }
        }
        Item {
            anchors.top: ccArt.bottom
            anchors.topMargin: Style.spacingS
            width: parent.width
            height: 44
            Line {
                width: parent.width
                base: 15
                text: cc.item.title || ""
                font.weight: Style.fontWeightMedium
                horizontalAlignment: cc.round ? Text.AlignHCenter : Text.AlignLeft
            }
            Line {
                visible: !cc.round && !!cc.item.subtitle
                width: parent.width
                base: 35
                text: cc.item.subtitle || ""
                color: Style.onSurfaceVariant
            }
        }
        Rectangle { visible: cc.ticked; x: 0; y: 0; width: ccArt.width; height: ccArt.height; radius: cc.round ? width / 2 : ccArt.radius; color: "transparent"; border.width: 3; border.color: Style.primary }
        Rectangle { visible: cc.ticked; x: Style.spacingS; y: Style.spacingS; width: 24; height: 24; radius: 12; color: Style.primary; DIcon { anchors.centerIn: parent; name: "check"; size: Style.iconSizeSmall; color: Style.onPrimary } }
        MouseArea { id: ccMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!ccCtx.consumeClick()) cc.activated(); } }
        ContextTap { id: ccCtx; onRequested: (x, y) => root.menuAt(cc.item, cc, x, y, cc.round) }
    }
    // One results section: a heading with More, then a preview (or, as a view-all page, everything).
    component ResultSection: Column {
        id: sec
        property var info: ({})
        property bool all: false
        readonly property var items: root.rows(info.id)
        readonly property real gap: info.style === "circles" || info.style === "covers" ? Style.spacingXL : Style.spacingS
        readonly property int cols: info.style === "circles" || info.style === "covers" ? Math.max(2, Math.floor((width + gap) / (160 + gap)))
                                  : info.style === "works" ? 2 : width >= 900 ? 3 : 2
        readonly property int preview: info.style === "chips" ? 12 : cols * (info.rows || 1)
        readonly property var shown: all ? items : items.slice(0, preview)
        readonly property real cellWidth: (width - gap * (cols - 1)) / cols
        width: parent ? parent.width : 0
        spacing: Style.spacingS
        visible: items.length > 0
        Heading {
            visible: !sec.all
            text: sec.info.title || ""
            LoomButton {
                visible: sec.items.length > sec.preview
                variant: "tonal"
                text: "More"
                buttonHeight: Style.buttonHeightXS
                onClicked: root.showSection(input.text, sec.info.id)
            }
        }
        Grid {
            visible: sec.info.style !== "chips"
            columns: sec.cols
            columnSpacing: sec.gap
            rowSpacing: sec.info.style === "circles" || sec.info.style === "covers" ? Style.spacingL : Style.spacingXS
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
                    height: 64 + Style.spacingS * 2
                    radius: Style.cornerRadiusM
                    color: "transparent"
                    border.width: root.isTicked(wk.modelData) ? 3 : 0
                    border.color: Style.primary
                    StateLayer { id: wkArea; cornerRadius: wk.radius; disabled: !(!!wk.modelData.key); anchors.fill: parent; enabled: !!wk.modelData.key; onClicked: { if (!wkCtx.consumeClick()) root.activate(wk.modelData); } }
                    ContextTap { id: wkCtx; onRequested: (x, y) => root.menuAt(wk.modelData, wk, x, y, false) }
                    CoverArt {
                        id: wkArt
                        x: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        width: 64
                        height: 64
                        requestSize: 128
                        radius: Style.cornerRadiusS
                        imageKey: wk.modelData.image || ""
                        placeholderIcon: "piano"
                    }
                    Item {
                        anchors.left: wkArt.right
                        anchors.leftMargin: Style.spacingM
                        anchors.right: parent.right
                        anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        height: 40
                        Line { width: parent.width; base: 15; text: wk.modelData.title || ""; font.weight: Style.fontWeightMedium }
                        Line {
                            id: composedBy
                            visible: !!wk.modelData.subtitle
                            base: 35
                            text: "Composed by "
                            color: Style.onSurfaceVariant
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
            spacing: Style.spacingS
            Repeater {
                model: sec.info.style === "chips" ? sec.shown : []
                delegate: LoomChip {
                    required property var modelData
                    text: modelData.title
                    iconName: modelData.kind === "tag" ? "sell" : "category"
                    onClicked: root.open(modelData)
                }
            }
        }
    }

    // --- The field --------------------------------------------------------------------------
    // In the window header's place for it where there is one, over the results otherwise.
    property Item fieldSlot: null
    FilterInput {
        id: input
        parent: root.fieldSlot || root
        x: root.fieldSlot ? 0 : root.margin
        y: root.fieldSlot ? 0 : Style.spacingS
        width: root.fieldSlot ? root.fieldSlot.width : root.width - root.margin * 2 - toggles.width - Style.spacingS
        fieldHeight: Style.buttonHeightS
        height: Style.buttonHeightS
        leftIconSize: Style.iconSize
        focus: true
        placeholderText: "Artists, albums, tracks, composers…"
        Accessible.name: "Search"
        onAccepted: root.submit()
        onEdited: {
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
    }
    Row {
        id: toggles
        anchors.right: parent.right
        anchors.rightMargin: root.margin
        y: Style.spacingS + (Style.buttonHeightS - height) / 2
        z: 1
        spacing: Style.spacingS
        LoomChip {
            id: filterToggle
            text: root.width > 720 ? "Filter" : ""
            iconName: "filter_list"
            selected: root.filtering
            onClicked: { root.filtering = !root.filtering; if (!root.filtering) root.resultFilter = ""; else filterField.forceActiveFocus(); }
        }
        LoomChip {
            id: libToggle
            visible: (Roon.services || []).length > 0
            text: root.width > 720 ? "Library only" : ""
            iconName: "library_music"
            selected: root.libraryOnly
            onClicked: root.libraryOnly = !root.libraryOnly
        }
    }

    DFlickable {
        id: scroller
        anchors.top: toggles.bottom
        anchors.topMargin: Style.spacingM
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        contentHeight: body.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
        clip: true

        Column {
            id: body
            x: root.margin
            width: root.width - root.margin * 2
            spacing: Style.spacingXL

            // --- RECENT (empty field) ----------------------------------------------------------
            Column {
                visible: !root.typed
                width: parent.width
                spacing: Style.spacingS
                Heading {
                    visible: Roon.recentSearches.length > 0
                    text: "Recent"
                    LoomButton { variant: "text"; text: "Clear all"; buttonHeight: Style.buttonHeightXS; onClicked: Roon.clearRecentSearches() }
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
                                anchors.leftMargin: -Style.spacingL
                                anchors.rightMargin: -Style.spacingL
                                enabled: !root.canOpen(rec.modelData)
                                hoverEnabled: true
                                acceptedButtons: Qt.AllButtons
                            }
                            Rectangle {
                                id: recLead
                                visible: rec.modelData.kind === "query"
                                width: 40; height: 40; radius: 20
                                anchors.verticalCenter: parent.verticalCenter
                                color: Style.chipSurfaceNested
                                DIcon { color: Style.onSurfaceVariant; anchors.centerIn: parent; name: "search"; size: Style.iconSizeMedium }
                            }
                            CoverArt {
                                visible: rec.modelData.kind !== "query"
                                width: 40; height: 40
                                anchors.verticalCenter: parent.verticalCenter
                                requestSize: 128
                                radius: Style.cornerRadiusXS
                                circle: rec.modelData.kind === "artist" || rec.modelData.kind === "composer"
                                imageKey: rec.modelData.image || ""
                                placeholderIcon: rec.modelData.kind === "track" ? "music_note" : rec.modelData.kind === "station" ? "podcasts" : rec.modelData.kind === "tag" ? "sell" : "album"
                                placeholderText: circle ? Ui.initials(rec.modelData.title || "") : ""
                            }
                            Column {
                                anchors.left: recLead.right
                                anchors.leftMargin: Style.spacingL
                                anchors.right: recRemove.left
                                anchors.rightMargin: Style.spacingS
                                anchors.verticalCenter: parent.verticalCenter
                                LineText { width: parent.width; text: rec.modelData.title || "" }
                                LineText {
                                    visible: text !== ""
                                    width: parent.width
                                    font.pixelSize: Style.fontSizeSmall
                                    color: Style.onSurfaceVariant
                                    text: [rec.modelData.label, rec.modelData.subtitle].filter(s => !!s).join(" · ")
                                }
                            }
                            LoomIconButton {
                                id: recRemove
                                anchors.right: parent.right
                                anchors.rightMargin: -Style.spacingS
                                anchors.verticalCenter: parent.verticalCenter
                                iconName: "close"
                                tooltipText: "Remove"
                                onClicked: Roon.removeRecentSearch(rec.modelData.id)
                            }
                        }
                    }
                }
                Column {
                    visible: Roon.recentSearches.length === 0
                    width: parent.width
                    topPadding: (Style.spacingXL + Style.spacingS) * 2
                    spacing: Style.spacingM
                    DIcon { anchors.horizontalCenter: parent.horizontalCenter; name: "search"; size: 48; color: Style.withAlpha(Style.onSurfaceVariant, 0.6) }
                    LineText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Search your library and streaming services."
                        color: Style.onSurfaceVariant
                        font.pixelSize: Style.fontSizeLarge
                    }
                }
            }

            // --- Results ------------------------------------------------------------------------
            LineText {
                visible: root.typed
                width: parent.width
                text: root.sectionInfo ? "All " + root.sectionInfo.noun + " search results for “" + input.text.trim() + "”"
                                       : "Search results for “" + input.text.trim() + "”"
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.compact ? Style.fontSizeXXLarge : Style.fontSizeDisplay
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                renderType: Text.QtRendering
            }
            DSearchField {
                id: filterField
                visible: root.typed && root.filtering
                width: Math.min(parent.width, 420)
                placeholderText: "Filter these results"
                onTextEdited: root.resultFilter = text
            }
            Rectangle {
                visible: root.typed && root.view.state === "timeout"
                width: parent.width
                height: 48
                radius: Style.cornerRadiusL
                color: Style.secondaryContainer
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    x: Style.spacingL
                    spacing: Style.spacingM
                    DIcon { size: Style.iconSize; name: "cloud_off"; color: Style.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                    LineText { text: "Can't connect to Roon Search. Library results only."; color: Style.onSecondaryContainer; anchors.verticalCenter: parent.verticalCenter }
                }
            }
            // Top result: the one the Core picked (its library pick with Library only on).
            Rectangle {
                id: topCard
                visible: root.typed && !root.sectionInfo && root.topHit.title !== undefined
                width: Math.min(parent.width, 520)
                height: 160
                radius: Style.cornerRadiusXL
                color: Style.hostChipSurface
                readonly property bool round: root.topHit.kind === "artist" || root.topHit.kind === "composer"
                readonly property bool live: root.canOpen(root.topHit)
                CoverArt {
                    id: topArt
                    x: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    width: 128
                    height: 128
                    requestSize: 300
                    circle: topCard.round
                    radius: Style.cornerRadiusL
                    imageKey: root.topHit.image || ""
                    placeholderIcon: topCard.round ? "person" : root.topHit.kind === "track" ? "music_note" : root.topHit.kind === "work" ? "piano" : "album"
                    placeholderText: topCard.round ? Ui.initials(root.topHit.title || "") : ""
                }
                Item {
                    anchors.left: topArt.right
                    anchors.leftMargin: Style.spacingXL
                    anchors.right: parent.right
                    anchors.rightMargin: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    height: 100
                    Line { base: 16; text: "Top result"; color: Style.onSurfaceVariant; font.weight: Style.fontWeightMedium }
                    Line {
                        width: parent.width
                        base: 54
                        text: root.topHit.title || ""
                        font.pixelSize: Style.fontSizeXXLarge
                        font.weight: Style.fontWeightMedium
                    }
                    Rectangle {
                        y: 72
                        width: kindText.implicitWidth + Style.spacingM * 2
                        height: 28
                        radius: Style.cornerRadiusS
                        color: Style.secondaryContainer
                        LineText {
                            id: kindText
                            anchors.centerIn: parent
                            text: [root.topHit.label, root.topHit.kind === "artist" || root.topHit.kind === "composer" ? "" : root.topHit.subtitle].filter(s => !!s).join(" · ")
                            color: Style.onSecondaryContainer
                            font.weight: Style.fontWeightMedium
                        }
                    }
                }
                StateLayer { id: topMouse; cornerRadius: topCard.radius; disabled: !topCard.live; enabled: topCard.live; onClicked: root.open(root.topHit) }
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
                spacing: Style.spacingS
                Item {
                    width: parent.width
                    height: 40
                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Style.spacingL
                        LineText { anchors.verticalCenter: parent.verticalCenter; text: "Shows"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
                        ConnectedButtonGroup {
                            buttonHeight: Style.buttonHeightXS
                            value: root.nugsTab
                            options: [{ text: "Venues", value: "venues" }, { text: "Songs", value: "songs" }]
                            onSelected: v => root.nugsTab = v
                        }
                    }
                    LoomButton { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "More"; onClicked: root.openPage("nugssearch", { terms: input.text.trim(), tab: root.nugsTab }) }
                }
                Flow {
                    width: parent.width
                    spacing: Style.spacingS
                    Repeater {
                        model: (root.nugsTab === "venues" ? root.nugsVenues : root.nugsSongs).slice(0, 12)
                        delegate: LoomChip { required property var modelData; iconName: root.nugsTab === "venues" ? "location_on" : "music_note"; text: modelData.title || ""; onClicked: root.open(modelData) }
                    }
                }
            }

            // Searching / nothing found / failed (Roon's own wording).
            Column {
                visible: root.typed && !root.anyResult
                width: parent.width
                topPadding: Style.spacingXL
                spacing: Style.spacingM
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
                LineText {
                    visible: root.view.state === "done" && root.view.terms === input.text && !(root.libraryOnly && root.anyUnfiltered)
                    width: parent.width
                    wrapMode: Text.Wrap
                    color: Style.onSurfaceVariant
                    text: "Please make sure your words are spelled correctly, or use fewer or different keywords."
                }
                LoomButton {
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
        // Under the field, wherever it is.
        readonly property real fieldX: { void [visible, root.width, input.x, input.width, root.fieldSlot ? root.fieldSlot.x : 0]; return input.mapToItem(root, 0, 0).x; }
        width: Math.min(root.width - root.margin * 2, Math.max(400, input.width))
        x: Math.max(root.margin, Math.min(root.width - root.margin - width, fieldX + (input.width - width) / 2))
        y: root.fieldSlot ? Style.spacingXS : input.y + input.height + Style.spacingXS
        height: Math.min(sugCol.implicitHeight + Style.spacingS * 2, root.height - y - Style.spacingL)
        radius: Style.cornerRadiusXL
        color: Style.cardSurface
        border.width: Style.layerOutlineWidth
        border.color: Style.outlineMedium
        clip: true
        DFlickable {
            id: sugFlick
            anchors.fill: parent
            anchors.margins: Style.spacingS
            contentHeight: sugCol.implicitHeight
            clip: true
            Column {
                id: sugCol
                width: sugFlick.width
                LineText {
                    visible: !!root.sug.notice
                    width: parent.width
                    padding: Style.spacingM
                    text: root.sug.notice || ""
                    color: Style.onSurfaceVariant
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
                        Rectangle { anchors.fill: parent; radius: Style.cornerRadiusM; color: sugList.activeFocus && sugList.currentIndex === sr.index ? Style.secondaryContainer : "transparent" }
                        Item {
                            id: sLead
                            x: Style.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            width: 36; height: 36
                            DIcon {
                                    size: Style.iconSize
                                    color: Style.onSurfaceVariant
                                    visible: sr.isText || sr.modelData.suggestKind === "tag" || sr.modelData.suggestKind === "genre"; anchors.centerIn: parent
                                    name: sr.isText ? "search" : sr.modelData.suggestKind === "tag" ? "sell" : "category" }
                            CoverArt {
                                visible: !(sr.isText || sr.modelData.suggestKind === "tag" || sr.modelData.suggestKind === "genre")
                                anchors.fill: parent
                                requestSize: 72
                                circle: sr.round
                                radius: Style.cornerRadiusXS
                                imageKey: sr.modelData.image || ""
                                placeholderIcon: sr.modelData.suggestKind === "artist" ? "person" : sr.modelData.suggestKind === "work" ? "piano" : sr.modelData.suggestKind === "playlist" ? "queue_music" : "music_note"
                            }
                        }
                        Column {
                            anchors.left: sLead.right
                            anchors.leftMargin: Style.spacingM
                            anchors.right: parent.right
                            anchors.rightMargin: Style.spacingM
                            anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; text: sr.modelData.title || "" }
                            LineText { width: parent.width; visible: text !== ""; text: sr.modelData.subtitle || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        }
                        StateLayer { id: sm; cornerRadius: Style.cornerRadiusM; anchors.fill: parent; onClicked: root.pickSuggestion(sr.modelData) }
                    }
                }
                Item {
                    width: parent.width
                    height: 48
                    Rectangle { anchors.fill: parent; radius: Style.cornerRadiusM; color: "transparent" }
                    LineText { anchors.centerIn: parent; text: "See all results"; color: Style.primary; font.weight: Style.fontWeightMedium }
                    StateLayer { id: allMouse; cornerRadius: Style.cornerRadiusM; anchors.fill: parent; onClicked: root.submit() }
                }
            }
        }
    }
}
