import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Discover (reached from Home): shelves picked from your library by Library::GetDiscoverData
// (Roon.discover = { loading, failed, birthYear, shelves:{ works, mainPerformers, releasedInThePast,
// recentlyImported, recentlyReleased, blastFromPast, fromMuchPlayedStyle, trackCollaborations, collaborators,
// labels, styleDecades, labelDecades, styles, decades, hotTracks } }). Roon's own headings (ui.broox, explore):
// "Featured Artist" (mainPerformers), "Featured Performer" (collaborators), "Featured Composition" (works),
// "Blast from your past" and "You've been listening to a lot of <style>, try this"; "Hot Track", "Featured
// Collaboration", "Released This Week/Month in <year>" and "Added Today" are captions on each cell, and the other
// shelves have no heading. A shelf builds its covers as it nears the view.
Kirigami.ScrollablePage {
    id: pg
    title: "Discover"
    property var navArgs: ({})
    function reload() { Roon.loadDiscover(); }
    Component.onCompleted: Roon.loadDiscover()
    Component.onDestruction: Roon.clearDiscover()

    readonly property var d: Roon.discover || ({})
    readonly property var sh: d.shelves || ({})
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    readonly property real cellWidth: compact ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 10.5

    // [shelf key, heading, cell kind: album | artist | work | track | genre | decade]. The headings are Roon's
    // (explore.broo): "Featured Artist", "Featured Performer", "Featured Composition",
    // "Blast from your past" and "You've been listening to a lot of <style>, try this". Roon has no
    // heading for the other shelves, so they have none here; their albums carry Roon's own per-album labels
    // ("Released This Month in 2010", "Released <date>", "Added Today") instead.
    readonly property var layout: [
        ["recentlyImported", "", "album"],
        ["recentlyReleased", "", "album"],
        ["releasedInThePast", "", "album"],
        ["blastFromPast", "Blast from your past", "album"],
        ["fromMuchPlayedStyle", "", "album"],
        ["mainPerformers", "Featured Artist", "artist"],
        ["works", "Featured Composition", "work"],
        ["hotTracks", "", "track"],
        ["trackCollaborations", "", "track"],
        ["collaborators", "Featured Performer", "artist"],
        ["labels", "", "album"],
        ["styleDecades", "", "album"],
        ["labelDecades", "", "album"],
        ["styles", "", "genre"],
        ["decades", "", "decade"]
    ]

    // The style shelf's heading names the style of its rows.
    function headingFor(key, dflt) {
        const rows = pg.sh[key] || [];
        if (key === "fromMuchPlayedStyle")
            return rows.length > 0 && rows[0].style ? "You've been listening to a lot of " + rows[0].style + ", try this" : "";
        return dflt;
    }
    // Roon's per-album labels: "Released This Week/Month in <year>" and "Released <date>".
    function overlineFor(key, r) {
        if (key === "releasedInThePast") {
            const y = String(r.date || "").match(/(?:1[89]|20)\d\d/);
            return "Released This " + (r.period === "week" ? "Week" : "Month") + (y ? " in " + y[0] : "");
        }
        if (key === "recentlyImported" && r.importedMs) {
            // Roon's explore has only "Added Today" and "Added Yesterday" (ui.broox explore strings); older imports get no label.
            const day = 86400000, now = new Date(), t0 = new Date(now.getFullYear(), now.getMonth(), now.getDate()).getTime();
            const n = Math.max(0, Math.ceil((t0 - r.importedMs) / day));
            return n === 0 ? "Added Today" : n === 1 ? "Added Yesterday" : "";
        }
        if (key === "hotTracks")
            return "Hot Track";
        if (key === "trackCollaborations")
            return "Featured Collaboration";
        if (key === "recentlyReleased")
            return r.date ? "Released " + r.date : "";
        return "";
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: !!pg.d.loading
            running: visible
        }
        Kirigami.PlaceholderMessage {
            Layout.fillWidth: true
            visible: !pg.d.loading && !pg.d.failed && Object.keys(pg.sh).length === 0
            text: "There isn't enough music in your library."
            explanation: ""
            icon.name: "compass"
        }
        Repeater {
            model: pg.layout
            delegate: Shelf {
                id: shelf
                required property var modelData
                readonly property string kind: modelData[2]
                readonly property bool labelled: modelData[0] === "releasedInThePast" || modelData[0] === "recentlyReleased" || modelData[0] === "recentlyImported" || modelData[0] === "hotTracks" || modelData[0] === "trackCollaborations"
                Layout.fillWidth: true
                showArrows: !pg.compact
                title: pg.headingFor(modelData[0], modelData[1])
                model: pg.sh[modelData[0]] || []
                visible: modelCount > 0
                itemWidth: kind === "artist" && pg.compact ? Kirigami.Units.gridUnit * 7.5 : pg.cellWidth
                itemHeight: itemWidth + Kirigami.Units.gridUnit * (kind === "artist" ? 3 : kind === "genre" || kind === "decade" ? 0.5 : labelled ? 5 : 4)
                delegate: AlbumCell {
                    id: c
                    required property var modelData
                    readonly property string rk: shelf.kind
                    overline: rk === "album" || rk === "track" ? pg.overlineFor(shelf.modelData[0], modelData) : ""
                    width: shelf.itemWidth
                    circle: rk === "artist"
                    imageKey: modelData.image || modelData.genreImage || ""
                    title: modelData.title || modelData.name || ""
                    subtitle: rk === "artist" ? (modelData.biography || modelData.classicalBiography || "")
                            : rk === "track" ? (modelData.subtitle || "")
                            : rk === "genre" || rk === "decade" ? ""
                            : (modelData.artist || modelData.subtitle || "")
                    subtitleLines: rk === "artist" ? 2 : 1
                    detail: rk === "track" ? (modelData.people ? modelData.people.map(p => p.name).join(" · ") : (modelData.detail || ""))
                          : rk === "album" ? (modelData.decade || modelData.label || modelData.genre || modelData.style || modelData.format || "") : ""
                    fallbackIcon: rk === "genre" ? "view-media-genre" : rk === "decade" ? "view-calendar" : "media-optical-audio"
                    rating: rk === "album" && modelData.rating !== undefined ? modelData.rating : -1
                    isPick: rk === "album" && !!modelData.isPick
                    playable: (rk === "album" && !!modelData.key) || (rk === "track" && !!modelData.oid)
                    menuKind: rk === "artist" ? "artist" : rk === "work" ? "work" : rk === "track" ? "track" : rk === "album" ? "album" : ""
                    menuOid: modelData.oid || ""
                    menuKey: rk === "track" ? (modelData.albumKey || "") : (modelData.key || "")
                    onClicked: {
                        if (rk === "artist") root.openArtist(modelData.key);
                        else if (rk === "work") root.openWork(modelData.key);
                        else if (rk === "track") root.openAlbum(modelData.albumKey);
                        else if (rk === "genre") root.openGenre(modelData.genre || modelData.title);
                        else if (rk === "decade") {
                            Roon.setAlbumsView({ focus: [{ column: "decade", id: String(modelData.key).replace(/s$/, ""), text: modelData.title, exclude: false }], favorites: false, filter: "" });
                            root.showPage("albums");
                        } else root.openAlbum(modelData.key);
                    }
                    onPlayClicked: {
                        if (rk === "track") Roon.trackAction(modelData.oid, "now");
                        else Roon.playAlbum(modelData.key, "now");
                    }
                }
            }
        }
    }
}
