import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Roon's Discover (docs: Discover): shelves loomd builds from Library::GetDiscoverData, in the order the Core's data has them.
// Titles beyond the ones the docs quote ("Blast from your past", "Featured Artist", "Featured Performer", "Featured Composition") are plain descriptions of what each shelf holds.
DFlickable {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal openGenre(string name)
    signal addMusic
    // Roon's genre view-all (component_view_all_explore_genre): header, title and the box's albums.
    signal openViewAll(string header, string title, var albums)
    readonly property var d: Roon.discover || ({})
    readonly property var shelves: d.shelves || ({})
    readonly property real margin: Style.spacingXL
    // Discover boxes are selectable (HM-51): the same multi-select as Home's cells (surface home).
    MixedSelection { id: boxSel }
    readonly property alias sel: boxSel.state
    readonly property bool selecting: boxSel.active
    function closeSelection() { boxSel.close(); }
    Keys.onEscapePressed: if (selecting) closeSelection()
    SelectionBar { parent: root.parent; sel: boxSel.state; visible: boxSel.active }
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Component.onCompleted: Roon.loadDiscover()
    Component.onDestruction: Roon.clearDiscover()

    // [key, heading, kind] in the order the page shows them; a shelf with no rows is not drawn. Headings are the
    // captions of Roon's explore boxes (explore.broo); shelves Roon gives no caption of their own have no heading.
    readonly property var order: [
        ["blastFromPast", "Blast from your past", "album"],
        ["releasedInThePast", "", "album"],
        ["mainPerformers", "Featured Artist", "artist"],
        ["recentlyReleased", "", "album"],
        ["recentlyImported", "", "album"],
        ["hotTracks", "", "track"],
        ["fromMuchPlayedStyle", "", "album"],
        ["trackCollaborations", "", "track"],
        ["collaborators", "Featured Performer", "artist"],
        ["works", "Featured Composition", "work"],
        ["labels", "", "album"],
        ["styles", "", "album"],
        ["styleDecades", "", "album"],
        ["labelDecades", "", "album"],
        ["decades", "", "album"]
    ]
    function yearOf(r) { const m = /(\d{4})/.exec(String(r.date || r.year || "")); return m ? m[1] : ""; }
    // The line under a card: Roon's own wording where the explore box has one, else the shelf's own member.
    function caption(key, r) {
        switch (key) {
        case "releasedInThePast": return (r.period === "month" ? "Released This Month in " : "Released This Week in ") + yearOf(r);
        case "fromMuchPlayedStyle": return "You've been listening to a lot of " + (r.style || "") + ", try this";
        case "recentlyImported": {
            // Roon's two labels, by the import day (loomd's `importedMs`); an older import has none.
            if (!r.importedMs) return "";
            const day = ms => { const d = new Date(ms); return new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime(); };
            const diff = Math.round((day(Date.now()) - day(r.importedMs)) / 86400000);
            return diff === 0 ? "Added Today" : diff === 1 ? "Added Yesterday" : "";
        }
        case "recentlyReleased": return r.date ? "Released " + r.date : "";
        case "labels": return r.label || "";
        case "styles": return r.genre || "";
        case "styleDecades": return (r.genre || "") + (r.decade ? ", " + r.decade + "s" : "");
        case "labelDecades": return (r.label || "") + (r.decade ? ", " + r.decade + "s" : "");
        case "decades": return r.decade ? r.decade + "s" : "";
        case "mainPerformers": case "collaborators": return r.biography || r.classicalBiography || "";
        // Hot Track and Featured Collaboration are the caption on each track row, not shelf headings.
        case "hotTracks": return "Hot Track";
        case "trackCollaborations": return "Featured Collaboration";
        default: return r.review ? r.review : "";
        }
    }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingXL
        PageHeader {
            title: "Discover"
        }
        LoadingState { visible: !!root.d.loading; width: parent.width }
        Repeater {
            model: root.order
            delegate: Carousel {
                id: shelf
                required property var modelData
                readonly property string key: modelData[0]
                readonly property string kind: modelData[2]
                readonly property var rows: root.shelves[key] || []
                width: col.width
                visible: rows.length > 0
                height: visible ? implicitHeight : 0
                title: modelData[1]
                // Roon's view-all of the albums a box shows (the decade and genre boxes).
                showMore: ["decades", "styles", "styleDecades", "labels", "labelDecades"].indexOf(key) >= 0
                onMoreClicked: root.openViewAll("Discover", rows[0] ? (rows[0].genreTitle || rows[0].caption || rows[0].label || "") : "", rows)
                itemWidth: Ui.coverCell
                itemHeight: 270
                model: rows
                delegate: AlbumCell {
                    id: c
                    required property var modelData
                    width: Ui.coverCell
                    circle: shelf.kind === "artist"
                    imageKey: modelData.image || ""
                    rating: modelData.rating !== undefined ? modelData.rating : -1
                    row: modelData
                    isPick: !!modelData.isPick
                    title: modelData.title || modelData.name || ""
                    subtitle: shelf.kind === "track" ? "by " + (modelData.subtitle || modelData.artist || "") : (modelData.artist || modelData.subtitle || "")
                    // loomd's `caption` is Roon's line for the box ("Added N days ago", "Genre", ...).
                    detail: modelData.caption || (modelData.genreTitle ? "Genre" : "") || root.caption(shelf.key, modelData)
                    playable: shelf.kind === "album" || (shelf.kind === "track" && !!modelData.oid) || shelf.kind === "work"
                    selectable: boxSel.pickable(modelData, shelf.kind)
                    selecting: boxSel.active
                    ticked: boxSel.ticked(modelData, shelf.kind)
                    onSelectRequested: boxSel.pick(modelData, shelf.kind)
                    onClicked: {
                        if (boxSel.active && boxSel.pickable(modelData, shelf.kind)) { boxSel.pick(modelData, shelf.kind); return; }
                        // Genre boxes (styles, style decades) open the genre; decades the decade's albums.
                        if (modelData.genre && (shelf.key === "styles" || shelf.key === "styleDecades")) root.openGenre(modelData.genre);
                        else if (shelf.key === "decades" && modelData.decade) root.openViewAll("Discover", modelData.decade + "s", root.shelves.decades.filter(r => r.decade === modelData.decade));
                        else if (shelf.kind === "artist") root.openArtist(modelData.key);
                        else if (shelf.kind === "work") root.openWork(modelData.key);
                        else if (shelf.kind === "track") root.openAlbum(modelData.albumKey);
                        else root.openAlbum(modelData.key);
                    }
                    onPlayClicked: {
                        if (shelf.kind === "track") Roon.trackAction(modelData.oid, "now");
                        else if (shelf.kind === "work") Roon.playWork("now", modelData.oid || "");
                        else Roon.playAlbum(modelData.key, "now");
                    }
                    menuKind: !modelData.oid ? "" : shelf.kind
                    menuOid: modelData.oid || ""
                    menuHint: ({ title: modelData.title || modelData.name || "", subtitle: modelData.artist || modelData.subtitle || "", image: modelData.image || "",
                                 albumKey: shelf.kind === "album" ? (modelData.key || "") : (modelData.albumKey || ""), round: shelf.kind === "artist" })
                }
            }
        }
        // Roon's empty explore page: its sentence and the Add Music button (explore.add_music, to the Storage settings).
        Column {
            visible: !root.d.loading && Object.keys(root.shelves).length === 0
            spacing: Style.spacingM
            LineText { text: "There isn't enough music in your library."; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeLarge }
            LoomButton { variant: "tonal"; text: "Add Music"; onClicked: root.addMusic() }
        }
    }
}
