import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ArtistRows.js" as Rows

// Roon's "view all" pages of the artist page, one page for all of them (navArgs {kind, key, group}):
//   tracks            component_artist_toptracks: "Popular tracks by" / "Top tracks in my library by" + the name
//   group             component_all_albums: a discography group ("All Main albums", "All singles and EPs", ...)
//   newReleases       component_view_all_generic over the artist's one-box list
//   heyday            component_view_all_in_their_prime: the albums by year
//   related           component_view_all_related_artists: Influences, Followers, Collaborated with ...
//   alsoFrom          component_view_all_also_from: "Groups formed in" / "Artists born in" + the place
//   people            component_view_all_artists_with_works (top performers and conductors, similar artists, members)
//   collabTracks / performingMusicOf    component_view_all_collaboration_tracks / _performing_music_of
//   albumCollaborators / albumVersions  component_view_all_collaboration_albums / component_all_albumversions: they
//                     read the open album's moreFromCollaborators and versions (the album page opens them).
// A filter box ("/" focuses it), Ctrl+A / Ctrl+D select and clear on the track and album lists, a tap scrolls to the top.
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    property string trackTab: ""
    property string filterText: ""
    property string genreFilter: ""

    readonly property string kind: navArgs && navArgs.kind ? String(navArgs.kind) : ""
    readonly property bool onAlbum: ["albumCollaborators", "albumVersions", "albumMoreFromArtist", "albumTimeline", "albumRecommended", "albumSimilar", "albumPerformers"].indexOf(kind) >= 0
    readonly property bool current: onAlbum || !navArgs || !navArgs.key || String(Roon.artist.key || "") === String(navArgs.key)
    // While the global holds another artist (Back to this page from another one), the page keeps what it showed: emptied,
    // it was built again from nothing when its own artist came back, a full refresh of the page on every Back.
    property var kept: ({})
    readonly property var ar: current ? (Roon.artist || ({})) : kept
    // Only this page's own item: a page just made is `current` for a moment (before its navArgs arrive) while the
    // global still holds the previous item.
    onArChanged: if (current && navArgs && navArgs.key && String(ar.key || "") === String(navArgs.key)) kept = ar
    readonly property string name: ar.name || ""
    readonly property bool phone: width < Kirigami.Units.gridUnit * 34

    function reload() {
        if (!onAlbum && navArgs && navArgs.key)
            Roon.openArtist(String(navArgs.key));
    }

    // ---------------------------------------------------------------- what this page lists
    readonly property var spec: {
        const a = ar, n = name, k = kind;
        const group = (a.discography || []).find((g, i) => String(i) === String(navArgs.group));
        const pop = a.popularTracks || [], lib = a.libraryTracks || [];
        const which = trackTab !== "" ? trackTab : (pop.length > 0 ? "popular" : "library");
        const people = { similarComposers: "Similar composers", similar: "Similar artists", topPerformers: "Top performers",
                         topConductors: "Top conductors of " + n, topEnsembles: "Top ensembles of " + n, members: "Key members" };
        if (k === "tracks")
            return { overline: which === "popular" ? "Popular tracks by" : "Top tracks in my library by", title: n, items: "tracks",
                     rows: which === "popular" ? pop : lib, tabs: pop.length > 0 && lib.length > 0 };
        if (k === "group")
            return { title: group ? (group.viewAllTitle || group.title || "") : "", items: "albums", rows: group ? (group.albums || []) : [] };
        if (k === "newReleases")
            return { title: "New releases for fans of " + n, items: "releases", rows: a.newReleases || [] };
        if (k === "heyday")
            return { overline: n, title: (a.heyday || {}).title || "In their prime", subtitle: (a.heyday || {}).subtitle || "", items: "heyday", rows: (a.heyday || {}).albums || [] };
        if (k === "related")
            return { overline: n, title: "Related artists", items: "related", rows: a.related || [] };
        if (k === "alsoFrom")
            return { title: (a.alsoFrom || {}).title || "", items: "dated", rows: (a.alsoFrom || {}).people || [] };
        if (people[k] !== undefined)
            return { title: people[k], items: "people", rows: a[k] || [] };
        if (k === "collabTracks")
            return { overline: n, title: "Featured collaboration", subtitle: ((a.featuredCollaboration || {}).people || []).map(p => p.name).join(", "), items: "tracks", rows: (a.featuredCollaboration || {}).tracks || [] };
        if (k === "performingMusicOf")
            return { overline: n, title: (a.coveredPerformer || {}).title || "", items: "tracks", rows: (a.coveredPerformer || {}).tracks || [] };
        if (k === "albumCollaborators") {
            const mc = (Roon.album || {}).moreFromCollaborators || ({});
            return { title: "More from " + (mc.people || []).map(p => p.name).join(", "), items: "albums", rows: mc.albums || [] };
        }
        if (k === "albumMoreFromArtist") {
            const al = Roon.album || ({});
            return { overline: al.title || "", title: "More from " + (al.artist || "this artist") + " in your library", items: "albums", rows: (al.moreFromArtist || []).filter(x => x.key !== al.key) };
        }
        if (k === "albumTimeline") {
            const al = Roon.album || ({});
            return { overline: al.title || "", title: al.moreFromArtistTimelineTitle || "Popular releases", items: "albums", rows: al.moreFromArtistTimeline || [] };
        }
        if (k === "albumRecommended")
            return { overline: (Roon.album || {}).title || "", title: "Recommended for you", items: "albums", rows: (Roon.album || {}).recommended || [] };
        if (k === "albumSimilar")
            return { overline: (Roon.album || {}).title || "", title: "Similar albums", items: "albums", rows: (Roon.album || {}).similar || [] };
        if (k === "albumPerformers")
            return { overline: (Roon.album || {}).title || "", title: "Similar performers", items: "people", rows: (Roon.album || {}).similarPerformers || [] };
        if (k === "albumVersions")
            return { overline: (Roon.album || {}).title || "", title: "Versions", items: "albums", rows: (Roon.album || {}).versions || [], service: true };
        return { title: "", items: "albums", rows: [] };
    }
    title: spec.title || "Artist"

    readonly property var genres: {
        const seen = [];
        for (const r of (spec.items === "albums" ? spec.rows : []))
            for (const g of (r.genres || (r.genre ? [r.genre] : [])))
                if (seen.indexOf(g) < 0)
                    seen.push(g);
        return seen;
    }
    function shown(rows) {
        return (rows || []).filter(r => Rows.matches(r, filterText) && (genreFilter === "" || (r.genres || [r.genre]).indexOf(genreFilter) >= 0));
    }
    readonly property var rows: shown(spec.rows)
    readonly property bool selectable: spec.items === "tracks" || spec.items === "albums"
    readonly property bool empty: spec.items === "related" ? (spec.rows || []).length === 0 : rows.length === 0

    // The artist's PerformerLite oid, read off the artist's own track rows (artist.oid is not in the prop).
    readonly property string performerOid: {
        const key = String(ar.key || "");
        for (const t of (ar.popularTracks || []).concat(ar.libraryTracks || []))
            for (const p of (t.artists || []))
                if (String(p.key) === key && p.oid)
                    return String(p.oid);
        return "";
    }

    // ---------------------------------------------------------------- selection (Ctrl+A / Ctrl+D)
    SelectionState {
        id: sel
        page: ""
        provider: () => pg.rows.map((r, i) => ({ oid: r.oid, i: i, alt: r.oid, extra: r.key })).filter(x => !!x.oid)
    }
    Shortcut { sequence: "Ctrl+A"; enabled: pg.selectable && pg.isCurrentPage && !filter.activeFocus; onActivated: sel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: pg.selectable && pg.isCurrentPage && sel.active; onActivated: sel.end() }
    Shortcut { sequence: "/"; enabled: pg.isCurrentPage && !filter.activeFocus; onActivated: filter.forceActiveFocus() }
    function playAll(how) {
        const oids = rows.map(r => r.oid).filter(x => !!x);
        if (oids.length > 0)
            Roon.muse("playSelection", { kind: spec.items === "tracks" ? "track" : "album", oids: oids, how: how });
    }
    // Screenshot hooks.
    function shotSelect(n) { sel.active = true; for (let i = 0; i < (Number(n) || 2) && i < rows.length; i++) sel.toggle(rows[i].oid, i, "", rows[i].key); }
    function shotPlay(how) { playAll(how || "shuffle"); }
    function shotFilter(text) { filter.text = text; pg.filterText = text; }
    function shotViewAll() { viewAll.openMenu(); }

    header: Controls.ToolBar {
        visible: sel.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            sel: sel
            surface: pg.spec.items === "tracks" ? "album" : "albums"
            kind: pg.spec.items === "tracks" ? "track" : "album"
            menuContext: pg.spec.items === "tracks" ? "search" : "grid"
        }
    }

    // ---------------------------------------------------------------- cells
    component CellGrid: Flow {
        id: grid
        property var cells: []
        property bool people: false
        property bool dated: false
        property real minCell: people ? Kirigami.Units.gridUnit * 7.5 : Kirigami.Units.gridUnit * 9.5
        readonly property int columns: Math.max(2, Math.floor((width + spacing) / (minCell + spacing)))
        readonly property real cell: Math.floor((width - spacing * (columns - 1)) / columns)
        spacing: Kirigami.Units.largeSpacing
        Repeater {
            model: grid.cells
            delegate: AlbumCell {
                id: cellItem
                required property var modelData
                required property int index
                width: grid.cell
                imageKey: modelData.image || ""
                title: modelData.title || modelData.name || ""
                subtitle: grid.dated ? (modelData.dateText || "") : (grid.people ? (modelData.subtitle || "") : (modelData.artist || ""))
                detail: grid.dated ? [modelData.birthPlace || "", modelData.favorite ? "Favorite" : "", modelData.banned ? "Banned" : ""].filter(x => x !== "").join(" · ")
                                   : grid.people ? "" : Rows.cellDetail(modelData, true) + (pg.spec.service && modelData.service ? (modelData.format ? " · " : "") + modelData.service : "")
                overline: grid.people ? "" : (modelData.date || modelData.year || "")
                subtitleLines: grid.dated ? 2 : 1
                compilation: !!modelData.compilation
                isPick: !!modelData.isPick
                explicitContent: !!modelData.explicit
                inLibrary: !!modelData.inLibrary
                rating: modelData.rating === undefined ? -1 : modelData.rating
                ratingMine: modelData.ratingMine !== false
                circle: grid.people
                playable: !grid.people
                menuKind: grid.people ? "artist" : "album"
                menuOid: modelData.oid || ""
                menuKey: modelData.key
                selectMode: !grid.people && sel.active
                picked: !grid.people && sel.isPicked(modelData.oid || "")
                onClicked: {
                    if (!grid.people && sel.active)
                        sel.toggle(modelData.oid || "", index, "", modelData.key);
                    else
                        Router.go(grid.people ? "artist" : "album", modelData.key);
                }
                onCtrlClicked: if (!grid.people) sel.toggle(modelData.oid || "", index, "", modelData.key)
                onPlayClicked: Roon.playAlbum(modelData.key, "now")
            }
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        // ------------------------------------------------------------ title lines
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            Controls.Label {
                Layout.fillWidth: true
                visible: !!pg.spec.overline
                text: pg.spec.overline || ""
                color: Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                text: pg.spec.title || ""
                wrapMode: Text.Wrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Controls.Label {
                Layout.fillWidth: true
                visible: !!pg.spec.subtitle
                text: pg.spec.subtitle || ""
                color: Kirigami.Theme.disabledTextColor
                wrapMode: Text.Wrap
            }
        }

        // ------------------------------------------------------------ toolbar
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            visible: !sel.active
            PlaySplitButton {
                visible: pg.selectable && pg.rows.length > 0
                kind: "album"
                hows: ["now", "shuffle", "next", "queue"]
                onPlay: how => pg.playAll(how)
            }
            ArtistViewAllMenu {
                id: viewAll
                visible: pg.kind === "tracks"
                performerOid: pg.performerOid
                performerName: pg.name
            }
            Controls.ToolButton {
                visible: pg.selectable
                icon.name: "edit-select-all"
                text: "Select"
                display: pg.phone ? Controls.AbstractButton.IconOnly : Controls.AbstractButton.TextBesideIcon
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Select (Ctrl+A selects all)"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: sel.active = true
            }
            Kirigami.SearchField {
                id: filter
                width: pg.phone ? pg.width - Kirigami.Units.gridUnit * 2 : Kirigami.Units.gridUnit * 14
                placeholderText: "Filter"
                onTextChanged: pg.filterText = text
                Keys.onEscapePressed: { text = ""; focus = false; }
            }
        }
        PageTabs {
            Layout.fillWidth: true
            visible: !!pg.spec.tabs
            currentId: pg.trackTab !== "" ? pg.trackTab : ((pg.ar.popularTracks || []).length > 0 ? "popular" : "library")
            tabs: [{ id: "popular", label: "Popular" }, { id: "library", label: "My library" }]
            onSelected: id => { pg.trackTab = id; sel.end(); }
        }
        Flow {
            Layout.fillWidth: true
            visible: pg.genres.length > 1
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Chip {
                text: "All " + (pg.spec.rows || []).length + " Albums"
                closable: false
                checkable: true
                checked: pg.genreFilter === ""
                onClicked: pg.genreFilter = ""
            }
            Repeater {
                model: pg.genres
                delegate: Kirigami.Chip {
                    required property string modelData
                    text: modelData
                    closable: false
                    checkable: true
                    checked: pg.genreFilter === modelData
                    onClicked: pg.genreFilter = modelData
                }
            }
        }

        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !pg.current || (pg.name === "" && !pg.onAlbum)
            running: visible
        }
        EmptyState {
            Layout.fillWidth: true
            visible: pg.empty && pg.name !== "" && pg.current
            iconName: pg.filterText !== "" ? "view-filter" : "folder-open"
            text: pg.filterText !== "" || pg.genreFilter !== "" ? "Nothing matches the filter." : "There is nothing to show here."
        }

        // ------------------------------------------------------------ tracks
        ColumnLayout {
            Layout.fillWidth: true
            visible: pg.spec.items === "tracks"
            spacing: 0
            Repeater {
                model: pg.spec.items === "tracks" ? pg.rows : []
                delegate: ArtistTrackRow {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    track: modelData
                    selectMode: sel.active
                    picked: sel.isPicked(modelData.oid || "")
                    onTicked: sel.toggle(modelData.oid || "", index)
                }
            }
        }

        // ------------------------------------------------------------ albums, people
        CellGrid {
            Layout.fillWidth: true
            visible: pg.spec.items === "albums"
            cells: pg.spec.items === "albums" ? pg.rows : []
        }
        CellGrid {
            Layout.fillWidth: true
            visible: pg.spec.items === "people" || pg.spec.items === "dated"
            people: true
            dated: pg.spec.items === "dated"
            cells: pg.spec.items === "people" || pg.spec.items === "dated" ? pg.rows : []
        }

        // ------------------------------------------------------------ one-box release cards
        ColumnLayout {
            Layout.fillWidth: true
            visible: pg.spec.items === "releases"
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: pg.spec.items === "releases" ? pg.rows : []
                delegate: GenreReleaseCard {
                    required property var modelData
                    Layout.fillWidth: true
                    release: modelData
                    wide: pg.width > Kirigami.Units.gridUnit * 28
                }
            }
        }

        // ------------------------------------------------------------ In their prime: the albums by year
        ColumnLayout {
            Layout.fillWidth: true
            visible: pg.spec.items === "heyday"
            spacing: Kirigami.Units.largeSpacing
            Repeater {
                model: {
                    if (pg.spec.items !== "heyday")
                        return [];
                    const by = {}, years = [];
                    for (const r of pg.rows) {
                        const y = String(r.year || (Rows.dateOf(r) > 0 ? new Date(Rows.dateOf(r)).getUTCFullYear() : "")) || "";
                        if (!by[y]) { by[y] = []; years.push(y); }
                        by[y].push(r);
                    }
                    years.sort();
                    return years.map(y => ({ year: y, albums: by[y] }));
                }
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 1; text: modelData.year; font.family: Kirigami.Theme.defaultFont.family }
                    CellGrid { Layout.fillWidth: true; cells: modelData.albums }
                }
            }
        }

        // ------------------------------------------------------------ Related artists
        ColumnLayout {
            Layout.fillWidth: true
            visible: pg.spec.items === "related"
            spacing: Kirigami.Units.largeSpacing
            Repeater {
                model: pg.spec.items === "related" ? pg.spec.rows : []
                delegate: ColumnLayout {
                    id: sectionItem
                    required property var modelData
                    readonly property var people: pg.shown(modelData.people)
                    Layout.fillWidth: true
                    visible: people.length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: sectionItem.modelData.heading || ""; elide: Text.ElideRight }
                    CellGrid { Layout.fillWidth: true; people: true; cells: sectionItem.people }
                }
            }
        }
    }
}
