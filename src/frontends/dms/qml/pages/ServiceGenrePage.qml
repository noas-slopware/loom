import QtQuick
import QtQuick.Controls.Basic
import Loom

// A TIDAL genre or mood opened from its tile (Roon's component_tidal_view_genre): the name
// as the title, then New playlists, New albums and New tracks for a genre
// (Tidal::GetGenrePlaylists/GetGenreAlbums/GetGenreTracks(TidalGenre, ...)), or the mood's
// playlists (GetMoodPlaylists(TidalMood, ...)). Each shelf has MORE.
Flickable {
    id: root
    property var spec: ({})   // { service, kind: "genre"|"mood", name, path }
    readonly property var shelfArgs: ({ kind: spec.kind || "genre", name: spec.name || "", path: spec.path || "" })
    readonly property real margin: Ui.spacingXL
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openMore(var spec)
    signal trackMenu(string oid, Item anchor)

    readonly property var shelves: spec.kind === "mood"
        ? [{ title: "Playlists", method: "GetMoodPlaylists", kind: "playlists" }]
        : [{ title: "New playlists", method: "GetGenrePlaylists", kind: "playlists" },
           { title: "New albums", method: "GetGenreAlbums", kind: "albums" },
           { title: "New tracks", method: "GetGenreTracks", kind: "tracks" }]

    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingXXL

        Row {
            topPadding: Ui.spacingM
            spacing: Ui.spacingL
            TidalMark { size: 42; anchors.verticalCenter: parent.verticalCenter }
            PageHeader { title: root.spec.name || "" }
        }
        Repeater {
            model: root.shelves
            delegate: ServiceShelf {
                required property var modelData
                width: col.width
                service: root.spec.service || "tidal"
                method: modelData.method
                shelfArgs: root.shelfArgs
                title: modelData.title
                kind: modelData.kind
                onOpenAlbum: key => root.openAlbum(key)
                onOpenArtist: key => root.openArtist(key)
                onOpenPlaylist: oid => root.openPlaylist(oid)
                onOpenMore: more => { more.title = (root.spec.name || "") + ": " + more.title; root.openMore(more); }
                onTrackMenu: (oid, anchor) => root.trackMenu(oid, anchor)
            }
        }
    }
}
