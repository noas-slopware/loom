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
// "Featured Collaboration", "Hot Track", "Blast from your past", "Released This Week/Month", and "You've been listening
// to a lot of <style>, try this"; the rest are Loom's. A shelf builds its covers as it nears the view.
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

    // [shelf key, heading, cell kind: album | artist | work | track | genre | decade]
    readonly property var layout: [
        ["recentlyImported", "Recently added", "album"],
        ["recentlyReleased", "Recently released", "album"],
        ["releasedInThePast", "Released This Month", "album"],
        ["blastFromPast", "Blast from your past", "album"],
        ["fromMuchPlayedStyle", "More from styles you play", "album"],
        ["mainPerformers", "Featured Artist", "artist"],
        ["works", "Featured Composition", "work"],
        ["hotTracks", "Hot Track", "track"],
        ["trackCollaborations", "Featured Collaboration", "track"],
        ["collaborators", "Featured Performer", "artist"],
        ["labels", "Featured label", "album"],
        ["styleDecades", "Featured genre and decade", "album"],
        ["labelDecades", "Featured label and decade", "album"],
        ["styles", "Featured genre", "genre"],
        ["decades", "Featured decade", "decade"]
    ]

    // A heading that depends on the rows: the week or month of "Released ...", the style of "You've been listening ...".
    function headingFor(key, dflt) {
        const rows = pg.sh[key] || [];
        if (key === "releasedInThePast")
            return rows.length > 0 && rows[0].period === "week" ? "Released This Week" : dflt;
        if (key === "fromMuchPlayedStyle")
            return rows.length > 0 && rows[0].style ? "You've been listening to a lot of " + rows[0].style + ", try this" : dflt;
        return dflt;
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
            visible: !pg.d.loading && Object.keys(pg.sh).length === 0
            text: pg.d.failed ? "Couldn't load Discover." : "Nothing to discover yet."
            explanation: pg.d.failed ? "Try again in a moment." : ""
            icon.name: "compass"
        }
        Repeater {
            model: pg.layout
            delegate: Shelf {
                id: shelf
                required property var modelData
                readonly property string kind: modelData[2]
                Layout.fillWidth: true
                showArrows: !pg.compact
                title: pg.headingFor(modelData[0], modelData[1])
                model: pg.sh[modelData[0]] || []
                visible: modelCount > 0
                itemWidth: kind === "artist" && pg.compact ? Kirigami.Units.gridUnit * 7.5 : pg.cellWidth
                itemHeight: itemWidth + Kirigami.Units.gridUnit * (kind === "artist" ? 4.2 : kind === "genre" || kind === "decade" ? 0.5 : 4)
                delegate: AlbumCell {
                    id: c
                    required property var modelData
                    readonly property string rk: shelf.kind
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
                          : rk === "artist" ? (modelData.year ? "Born " + modelData.year : "")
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
