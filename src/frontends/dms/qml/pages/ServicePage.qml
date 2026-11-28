import QtQuick
import QtQuick.Controls.Basic
import Loom

// A signed-in streaming service. TIDAL follows Roon's TIDAL browser (desktoptidal.broo):
// tabs WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION, each a stack of shelves in
// Roon's order with Roon's titles and the Tidal::Get<X> call behind each one; MORE opens
// the whole list, a genre or mood tile opens its page.
Flickable {
    id: root
    property string service: "tidal"
    property string serviceName: "TIDAL"
    property string section: "new"
    signal sectionSelected(string section)
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openMore(var spec)
    signal openGenre(var spec)
    signal trackMenu(string oid, Item anchor)
    readonly property real margin: Ui.spacingXL

    // { title, method, kind, layout?, hideEmpty?, emptyText? }; Roon's labels, top to bottom.
    readonly property var sections: ({
        "new": [
            { title: "Mixes for you", method: "GetDailyMixes", kind: "mixes" },
            { title: "Recommended new tracks", method: "GetNewTracks", kind: "tracks" },
            { title: "Suggested new albums", method: "GetNewAlbums", kind: "albums" },
            { title: "Popular playlists on TIDAL", method: "GetPopularPlaylists", kind: "playlists" },
            { title: "Your listening history", method: "GetHistoryMixes", kind: "mixes", hideEmpty: true },
            { title: "Just updated", method: "GetRecentlyUpdatedPlaylists", kind: "playlists", hideEmpty: true }
        ],
        "explore": [
            { title: "Genres", method: "GetGenres", kind: "genres" },
            { title: "HiRes: Headphone Classics", method: "GetHiResHeadphoneClassicsPlaylists", kind: "playlists", hideEmpty: true },
            { title: "Staff Picks: Albums", method: "GetRecommendedAlbums", kind: "albums" },
            { title: "Staff Picks: Playlists", method: "GetRecommendedPlaylists", kind: "playlists" },
            { title: "Staff Picks: Tracks", method: "GetRecommendedTracks", kind: "tracks" },
            { title: "Moods", method: "GetMoods", kind: "moods" },
            { title: "Top albums", method: "GetTopAlbums", kind: "albums" },
            { title: "Top tracks", method: "GetTopTracks", kind: "tracks" },
            { title: "TIDAL rising", method: "GetRisingAlbums", kind: "albums" },
            { title: "Rising tracks", method: "GetRisingTracks", kind: "tracks" }
        ],
        "playlists": [
            { title: "New playlists", method: "GetNewPlaylists", kind: "playlists" },
            { title: "Staff picks", method: "GetRecommendedPlaylists", kind: "playlists" },
            { title: "Popular playlists on TIDAL", method: "GetPopularPlaylists", kind: "playlists" },
            { title: "Essentials to explore", method: "GetEssentialPlaylists", kind: "playlists", hideEmpty: true }
        ],
        "collection": [
            { title: "Favorite Artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "You don't have any favorited artists." },
            { title: "Favorite Albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorited albums." },
            { title: "Favorite Tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any favorited tracks." }
        ]
    })

    onSectionChanged: contentY = 0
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

        Column {
            width: parent.width
            spacing: Ui.spacingL
            topPadding: Ui.spacingM
            Row {
                spacing: Ui.spacingL
                TidalMark { visible: root.service === "tidal"; size: 42; anchors.verticalCenter: parent.verticalCenter }
                PageHeader { title: root.serviceName }
            }
            ConnectedButtonGroup {
                value: root.section
                options: [
                    { text: "What's new", value: "new" },
                    { text: "Explore", value: "explore" },
                    { text: "Playlists", value: "playlists" },
                    { text: "My TIDAL collection", value: "collection" }
                ]
                onSelected: v => root.sectionSelected(v)
            }
        }

        Repeater {
            model: root.service === "tidal" ? root.sections[root.section] || [] : []
            delegate: ServiceShelf {
                required property var modelData
                width: col.width
                service: root.service
                method: modelData.method
                title: modelData.title
                kind: modelData.kind
                layout: modelData.layout || "carousel"
                hideEmpty: modelData.hideEmpty === true
                emptyText: modelData.emptyText || ""
                onOpenAlbum: key => root.openAlbum(key)
                onOpenArtist: key => root.openArtist(key)
                onOpenPlaylist: oid => root.openPlaylist(oid)
                onOpenMore: spec => root.openMore(spec)
                onOpenGenre: spec => root.openGenre(spec)
                onTrackMenu: (oid, anchor) => root.trackMenu(oid, anchor)
            }
        }

        StyledText {
            visible: root.service !== "tidal"
            text: root.serviceName + " browsing isn't built yet."
            color: Theme.onSurfaceVariant
        }
    }
}
