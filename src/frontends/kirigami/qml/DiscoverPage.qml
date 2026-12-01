import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Discover (reached from Home): shelves picked from your library by Library::GetDiscoverData
// (Roon.discover = { loading, failed, birthYear, shelves:{ works, mainPerformers, releasedInThePast,
// recentlyImported, recentlyReleased, blastFromPast, fromMuchPlayedStyle, trackCollaborations, collaborators,
// labels, styleDecades, labelDecades, styles, decades, hotTracks } }). Roon's own titles are "Blast from your
// past", "Hot Track" and "Born today"; the other headings are Loom's. A shelf builds its covers as it nears the view.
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
        ["releasedInThePast", "Released in the past month", "album"],
        ["blastFromPast", "Blast from your past", "album"],
        ["fromMuchPlayedStyle", "More from styles you play", "album"],
        ["mainPerformers", "Born today", "artist"],
        ["works", "Compositions for you", "work"],
        ["hotTracks", "Hot Track", "track"],
        ["trackCollaborations", "Featured collaboration", "track"],
        ["collaborators", "Collaborators", "artist"],
        ["labels", "Featured label", "album"],
        ["styleDecades", "Featured genre and decade", "album"],
        ["labelDecades", "Featured label and decade", "album"],
        ["styles", "Featured genre", "genre"],
        ["decades", "Featured decade", "decade"]
    ]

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
                title: modelData[1]
                model: pg.sh[modelData[0]] || []
                visible: modelCount > 0
                itemWidth: kind === "artist" && pg.compact ? Kirigami.Units.gridUnit * 7.5 : pg.cellWidth
                itemHeight: itemWidth + Kirigami.Units.gridUnit * (kind === "artist" ? 3 : kind === "genre" || kind === "decade" ? 0.5 : 4)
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
                          : rk === "album" ? (modelData.decade || modelData.label || modelData.genre || modelData.style || modelData.format || "") : ""
                    fallbackIcon: rk === "genre" ? "view-media-genre" : rk === "decade" ? "view-calendar" : "media-optical-audio"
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
