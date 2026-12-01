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

    // { title, method, kind, layout?, hideEmpty?, emptyText?, genre? }; Roon's labels, top to bottom.
    // `genre` marks the Qobuz shelves that take the genre filter (docs: Streaming shelves).
    readonly property var tidalSections: ({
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

    readonly property var qobuzSections: ({
        "new": [
            { title: "New releases", method: "GetNewAlbums", kind: "albums", genre: true },
            { title: "Still trending", method: "GetStillTrendingAlbums", kind: "albums", genre: true },
            { title: "Press awards", method: "GetPressAwardsAlbums", kind: "albums", genre: true },
            { title: "Top albums", method: "GetTopAlbums", kind: "albums", genre: true },
            { title: "Qobuzissimes", method: "GetQobuzissimesAlbums", kind: "albums", genre: true },
            { title: "Ideal discography", method: "GetIdealDiscographyAlbums", kind: "albums", genre: true }
        ],
        "playlists": [
            { title: "Editor picks", method: "GetAllEditorPickPlaylists", kind: "playlists", genre: true },
            { title: "New playlists", method: "GetNewPlaylists", kind: "playlists", genre: true },
            { title: "Focus", method: "GetFocusPlaylists", kind: "playlists", genre: true, hideEmpty: true },
            { title: "Listening with", method: "GetListeningWithPlaylists", kind: "playlists", genre: true, hideEmpty: true },
            { title: "Label stories", method: "GetLabelStoriesPlaylists", kind: "playlists", genre: true, hideEmpty: true },
            { title: "Moods", method: "GetMoodPlaylists", kind: "playlists", genre: true, hideEmpty: true },
            { title: "Artist playlists", method: "GetArtistPlaylists", kind: "playlists", genre: true, hideEmpty: true },
            { title: "Events", method: "GetEventPlaylists", kind: "playlists", genre: true, hideEmpty: true },
            { title: "Hi-Fi audio partners", method: "GetHiFiAudioPartnerPlaylists", kind: "playlists", genre: true, hideEmpty: true }
        ],
        "collection": [
            { title: "My playlists", method: "GetMyPlaylists", kind: "playlists", layout: "grid", emptyText: "You don't have any Qobuz playlists." },
            { title: "Favorite Artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "You don't have any favorited artists." },
            { title: "Favorite Albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorited albums." },
            { title: "Favorite Tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any favorited tracks." }
        ]
    })
    readonly property var kkboxSections: ({
        "new": [
            { title: "New hits", method: "GetNewHitsPlaylists", kind: "playlists" },
            { title: "Featured playlists", method: "GetFeaturedPlaylists", kind: "playlists" },
            { title: "Session playlists", method: "GetSessionPlaylists", kind: "playlists", hideEmpty: true },
            { title: "Recommended for you", method: "GetRecommendedSeeds", kind: "playlists", hideEmpty: true },
            { title: "Genres", method: "GetGenres", kind: "playlists" },
            { title: "Moods", method: "GetMoods", kind: "playlists" },
            { title: "Radio", method: "GetRadioCategories", kind: "playlists", hideEmpty: true }
        ],
        "collection": [
            { title: "Collected playlists", method: "GetCollectedPlaylists", kind: "playlists", layout: "grid", emptyText: "You don't have any collected playlists." },
            { title: "Favorite Albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorited albums." },
            { title: "Favorite Tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any favorited tracks." }
        ]
    })
    readonly property var nugsSections: ({
        "new": [
            { title: "Featured releases", method: "GetFeaturedReleases", kind: "albums" },
            { title: "Recent releases", method: "GetRecentReleases", kind: "albums" },
            { title: "Popular releases", method: "GetPopularReleases", kind: "albums" },
            { title: "Recommended releases", method: "GetRecommendedReleases", kind: "albums", hideEmpty: true }
        ],
        "artists": [
            { title: "Featured artists", method: "GetFeaturedArtists", kind: "artists" },
            { title: "Recommended artists", method: "GetRecommendedArtists", kind: "artists", hideEmpty: true },
            { title: "All artists", method: "GetAllArtists", kind: "artists" }
        ],
        "collection": [
            { title: "Recently played", method: "GetRecentlyPlayedReleases", kind: "albums", hideEmpty: true },
            { title: "Favorite releases", method: "GetFavoriteReleases", kind: "albums", layout: "grid", emptyText: "You don't have any favorited releases." },
            { title: "Favorite Artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "You don't have any favorited artists." }
        ]
    })
    readonly property var tabsByService: ({
        "tidal": [{ text: "What's new", value: "new" }, { text: "Explore", value: "explore" }, { text: "Playlists", value: "playlists" }, { text: "My TIDAL collection", value: "collection" }],
        "qobuz": [{ text: "What's new", value: "new" }, { text: "Playlists", value: "playlists" }, { text: "My Qobuz", value: "collection" }],
        "kkbox": [{ text: "Discover", value: "new" }, { text: "My KKBOX", value: "collection" }],
        "nugs": [{ text: "Releases", value: "new" }, { text: "Artists", value: "artists" }, { text: "My nugs", value: "collection" }]
    })
    readonly property var tabs: tabsByService[service] || tabsByService.tidal
    readonly property string activeSection: tabs.some(t => t.value === section) ? section : tabs[0].value
    readonly property var sections: service === "qobuz" ? qobuzSections : service === "kkbox" ? kkboxSections : service === "nugs" ? nugsSections : tidalSections
    // Qobuz: comma separated genre ids; "" = All genres (the shelf key carries it).
    property string genre: ""
    readonly property var genreModel: service === "qobuz" ? Roon.shelf("qobuz", "GetGenres", {}) : null
    readonly property bool showGenreFilter: service === "qobuz" && activeSection !== "collection"

    onActiveSectionChanged: contentY = 0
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
            // The tabs scroll sideways when the window is narrower than they are.
            Flickable {
                width: parent.width
                height: tabGroup.height
                contentWidth: tabGroup.width
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ConnectedButtonGroup {
                    id: tabGroup
                    value: root.activeSection
                    options: root.tabs
                    onSelected: v => root.sectionSelected(v)
                }
            }
            Row {
                visible: root.showGenreFilter
                spacing: Ui.spacingM
                StyledText { anchors.verticalCenter: parent.verticalCenter; text: "Genre"; color: Theme.onSurfaceVariant }
                ChoiceField {
                    fieldWidth: 240
                    options: {
                        const out = [{ value: "", label: "All genres" }];
                        const m = root.genreModel;
                        for (let i = 0; m && i < m.count; i++) out.push({ value: String(m.get(i).key), label: m.get(i).title });
                        return out;
                    }
                    value: root.genre
                    onChoose: v => root.genre = v
                }
            }
        }

        Repeater {
            model: root.sections[root.activeSection] || []
            delegate: ServiceShelf {
                required property var modelData
                width: col.width
                service: root.service
                method: modelData.method
                shelfArgs: modelData.genre && root.genre !== "" ? { path: root.genre } : ({})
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
    }
}
