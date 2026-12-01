import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Discover (docs: Discover): shelves loomd builds from Library::GetDiscoverData, in the order the Core's data has them.
// Titles beyond the ones the docs quote ("Blast from your past", "Hot Track", "Featured Artist", "Featured Performer") are plain descriptions of what each shelf holds.
Flickable {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openWork(string key)
    signal openGenre(string name)
    readonly property var d: Roon.discover || ({})
    readonly property var shelves: d.shelves || ({})
    readonly property real margin: Ui.spacingXL
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

    Component.onCompleted: Roon.loadDiscover()
    Component.onDestruction: Roon.clearDiscover()

    // [key, title, kind] in the order the page shows them; a shelf with no rows is not drawn.
    readonly property var order: [
        ["blastFromPast", "Blast from your past", "album"],
        ["releasedInThePast", "Released in the past", "album"],
        ["mainPerformers", "Featured Artist", "artist"],
        ["recentlyReleased", "Recently released", "album"],
        ["recentlyImported", "Recently added to your library", "album"],
        ["hotTracks", "Hot Track", "track"],
        ["fromMuchPlayedStyle", "From styles you play a lot", "album"],
        ["trackCollaborations", "Collaborations", "track"],
        ["collaborators", "Featured Performer", "artist"],
        ["works", "Compositions", "work"],
        ["labels", "Labels", "album"],
        ["styles", "Styles", "album"],
        ["styleDecades", "Styles by decade", "album"],
        ["labelDecades", "Labels by decade", "album"],
        ["decades", "Decades", "album"]
    ]
    // The line under a card, from the shelf's own member.
    function caption(key, r) {
        switch (key) {
        case "releasedInThePast": return r.period === "month" ? "Released in the past month" : "Released in the past week";
        case "fromMuchPlayedStyle": return r.style || "";
        case "labels": return r.label || "";
        case "styles": return r.genre || "";
        case "styleDecades": return (r.genre || "") + (r.decade ? ", " + r.decade + "s" : "");
        case "labelDecades": return (r.label || "") + (r.decade ? ", " + r.decade + "s" : "");
        case "decades": return r.decade ? r.decade + "s" : "";
        // The performer's birth year when the Core has one, then the biography.
        case "mainPerformers": case "collaborators": return [r.year ? "Born " + r.year : "", r.biography || r.classicalBiography || ""].filter(s => s !== "").join(" · ");
        case "trackCollaborations": return (r.people || []).map(p => p.name).join(", ");
        default: return r.review ? r.review : "";
        }
    }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingXL
        PageHeader {
            title: "Discover"
            subtitle: root.d.failed ? "Roon couldn't load Discover." : root.d.loading ? "Loading…" : ""
        }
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
                    isPick: !!modelData.isPick
                    title: modelData.title || modelData.name || ""
                    subtitle: shelf.kind === "track" ? "by " + (modelData.subtitle || modelData.artist || "") : (modelData.artist || modelData.subtitle || "")
                    detail: root.caption(shelf.key, modelData)
                    playable: shelf.kind === "album" || (shelf.kind === "track" && !!modelData.oid) || shelf.kind === "work"
                    onClicked: {
                        if (shelf.kind === "artist") root.openArtist(modelData.key);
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
        StyledText {
            visible: !root.d.loading && !root.d.failed && Object.keys(root.shelves).length === 0
            text: "Nothing to discover yet."
            color: Theme.onSurfaceVariant
        }
    }
}
