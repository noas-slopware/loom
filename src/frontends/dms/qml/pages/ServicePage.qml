import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// A signed-in streaming service. TIDAL follows Roon's TIDAL browser (desktoptidal.broo):
// tabs WHAT'S NEW / EXPLORE / PLAYLISTS / MY TIDAL COLLECTION, each a stack of shelves in
// Roon's order with Roon's titles and the Tidal::Get<X> call behind each one; MORE opens
// the whole list, a genre or mood tile opens its page.
DFlickable {
    id: root
    property string service: "tidal"
    property string serviceName: "TIDAL"
    property string section: "new"
    readonly property var login: (Roon.serviceLogins || []).find(s => s.id === service) || ({})
    readonly property string accountText: login.status === "InvalidSubscription" ? "Upgrade your " + login.name + " account."
                                        : login.id && !login.signedIn && login.status !== "AttemptingLogin" ? "You aren't currently signed into " + login.name + "." : ""
    signal sectionSelected(string section)
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openMore(var spec)
    signal openGenre(var spec)
    signal trackMenu(string oid, Item anchor)
    // Pages group A adds (nugs years, ...): shell/ShellA.qml.
    signal openPage(string page, var args)
    function genreIds() {
        const m = root.genreModel, out = [];
        for (let i = 0; m && i < m.count; i++) out.push(String(m.get(i).key));
        return out;
    }
    function genreName(id) {
        const m = root.genreModel;
        for (let i = 0; m && i < m.count; i++) if (String(m.get(i).key) === id) return m.get(i).title;
        return id;
    }
    // Every shelf of the tab answered with nothing (none still loading, none failed).
    property int shelfRev: 0
    // Bumped by the shelves when their state changes (no timer).
    readonly property bool tabEmpty: {
        shelfRev;
        if (shelves.count === 0) return false;
        for (let i = 0; i < shelves.count; i++) {
            const it = shelves.itemAt(i);
            if (!it || !it.model || it.model.loading || it.model.count > 0 || it.failureText !== "") return false;
        }
        return true;
    }
    // Roon's spinner over the tab while any of its shelves still loads (nothing to show yet).
    readonly property bool tabLoading: {
        shelfRev;
        for (let i = 0; i < shelves.count; i++) {
            const it = shelves.itemAt(i);
            if (it && it.model && it.model.loading && it.model.count === 0) return true;
        }
        return false;
    }
    readonly property real margin: Style.spacingXL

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

    // Roon's Qobuz browser (desktopqobuz.broo): New releases, Playlists, Taste of Qobuz, My Qobuz.
    readonly property var qobuzSections: ({
        "new": [
            { title: "Qobuz Grand Selection", method: "GetNewAlbums", kind: "albums", genre: true },
            { title: "Qobuz still trending", method: "GetStillTrendingAlbums", kind: "albums", genre: true },
            { title: "Qobuz press awards", method: "GetPressAwardsAlbums", kind: "albums", genre: true },
            { title: "Qobuz Top albums", method: "GetTopAlbums", kind: "albums", genre: true }
        ],
        "playlists": [
            { title: "Qobuz new releases", method: "GetNewPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz focus", method: "GetFocusPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz listening with", method: "GetListeningWithPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz label stories", method: "GetLabelStoriesPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz moods", method: "GetMoodPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz artists", method: "GetArtistPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz events and media", method: "GetEventPlaylists", kind: "playlists", genre: true },
            { title: "Qobuz Hi-Fi audio partners", method: "GetHiFiAudioPartnerPlaylists", kind: "playlists", genre: true }
        ],
        "taste": [
            { title: "Qobuz ideal discography", method: "GetIdealDiscographyAlbums", kind: "albums", genre: true },
            { title: "Qobuzissimes", method: "GetQobuzissimesAlbums", kind: "albums", genre: true }
        ],
        "collection": [
            { title: "My Qobuz playlists", method: "GetMyPlaylists", kind: "playlists", layout: "grid", emptyText: "You don't have any favorited playlists" },
            { title: "Qobuz favorite artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "You don't have any favorited artists" },
            { title: "Qobuz favorite albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorite albums", loadingText: "Your Roon Server is loading your Qobuz favorites, please wait" },
            { title: "Qobuz favorite tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any Favorite tracks", loadingText: "Loom is loading your Qobuz favorites, please wait" }
        ]
    })
    // Roon's KKBOX browser (desktopkkbox.broo): FOR YOU, PLAYLISTS, MY LIBRARY.
    readonly property var kkboxSections: ({
        "new": [
            { title: "Because you listened to", method: "GetRecommendedSeeds", kind: "playlists" },
            { title: "Daily picks for you", method: "GetRadioCategories", kind: "playlists" }
        ],
        "playlists": [
            { title: "New hits playlists", method: "GetNewHitsPlaylists", kind: "playlists" },
            { title: "Session playlists", method: "GetSessionPlaylists", kind: "playlists" },
            { title: "Featured playlists", method: "GetFeaturedPlaylists", kind: "playlists" },
            { title: "Genre playlists", method: "GetGenres", kind: "playlists" },
            { title: "Mood playlists", method: "GetMoods", kind: "playlists" }
        ],
        "collection": [
            { title: "Favorite playlists", method: "GetCollectedPlaylists", kind: "playlists", layout: "grid", emptyText: "You don't have any favorited playlists" },
            { title: "Favorite albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorited albums" },
            { title: "Favorite tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any favorited tracks" }
        ]
    })
    // Roon's nugs browser (desktopnugs.broo): What's New, Browse, My nugs.
    readonly property var nugsSections: ({
        "new": [
            { title: "Followed Artists", method: "GetFavoriteArtists", kind: "artists" },
            { title: "Recently Added Releases", method: "GetRecentReleases", kind: "albums", emptyText: "No recently added releases available" },
            { title: "Most Popular Releases", method: "GetPopularReleases", kind: "albums", emptyText: "No popular releases available" },
            { title: "Artists You Might Like", method: "GetRecommendedArtists", kind: "artists", emptyText: "No recommended artists available" },
            { title: "Recommended Releases", method: "GetRecommendedReleases", kind: "albums", emptyText: "No recommended releases available" },
            { title: "Featured Artists", method: "GetFeaturedArtists", kind: "artists", emptyText: "No recommended artists available" }
        ],
        "browse": [
            { title: "Browse all nugs Artists", method: "GetAllArtists", kind: "artists", emptyText: "No artists available" },
            { title: "", method: "GetAllPerformanceYears", kind: "years", emptyText: "No years available" }
        ],
        "collection": [
            { title: "Followed Artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "No followed artists available" },
            { title: "Shows", method: "GetFavoriteReleases", kind: "albums", layout: "grid", emptyText: "No favorite shows available" }
        ]
    })
    readonly property var tabsByService: ({
        "tidal": [{ text: "What's new", value: "new" }, { text: "Explore", value: "explore" }, { text: "Playlists", value: "playlists" }, { text: "My TIDAL collection", value: "collection" }],
        "qobuz": [{ text: "New releases", value: "new" }, { text: "Playlists", value: "playlists" }, { text: "Taste of Qobuz", value: "taste" }, { text: "My Qobuz", value: "collection" }],
        "kkbox": [{ text: "For you", value: "new" }, { text: "Playlists", value: "playlists" }, { text: "My library", value: "collection" }],
        "nugs": [{ text: "What's New", value: "new" }, { text: "Browse", value: "browse" }, { text: "My nugs", value: "collection" }]
    })
    readonly property var tabs: tabsByService[service] || tabsByService.tidal
    readonly property string activeSection: tabs.some(t => t.value === section) ? section : tabs[0].value
    readonly property var sections: service === "qobuz" ? qobuzSections : service === "kkbox" ? kkboxSections : service === "nugs" ? nugsSections : tidalSections
    // Qobuz: comma separated genre ids; "" = All genres (the shelf key carries it).
    property string genre: ""
    readonly property var genreModel: service === "qobuz" ? Roon.shelf("qobuz", "GetGenres", {}) : null
    readonly property bool showGenreFilter: service === "qobuz" && activeSection !== "collection"

    onActiveSectionChanged: contentY = 0
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: (Style.spacingXL + Style.spacingS)

        Column {
            width: parent.width
            spacing: Style.spacingL
            topPadding: Style.spacingM
            Row {
                spacing: Style.spacingL
                TidalMark { visible: root.service === "tidal"; size: 42; anchors.verticalCenter: parent.verticalCenter }
                PageHeader { title: root.serviceName }
                LoomIconButton { visible: !Ui.compact; anchors.verticalCenter: parent.verticalCenter; iconName: "settings"; tooltipText: root.serviceName + " Settings"; onClicked: root.openPage("settings", { tab: "services" }) }
            }
            // The account went away or lost its plan while the page is open.
            Row {
                visible: root.accountText !== ""
                spacing: Style.spacingM
                LineText { anchors.verticalCenter: parent.verticalCenter; text: root.accountText; color: Style.onSurfaceVariant }
                LoomButton { variant: "tonal"; text: "Settings"; onClicked: root.openPage("settings", { tab: "services" }) }
            }
            // On a phone the tabs wrap onto a second line (no chip is ever cut off); wider windows keep the connected group.
            Flow {
                visible: Ui.compact
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: Ui.compact ? root.tabs : []
                    delegate: LoomButton {
                        required property var modelData
                        variant: modelData.value === root.activeSection ? "filled" : "tonal"
                        text: modelData.text
                        onClicked: root.sectionSelected(modelData.value)
                    }
                }
                // The title takes a phone's whole width: the button follows the tabs.
                LoomIconButton { iconName: "settings"; tooltipText: root.serviceName + " Settings"; onClicked: root.openPage("settings", { tab: "services" }) }
            }
            // The tabs scroll sideways when the window is narrower than they are.
            Flickable {
                visible: !Ui.compact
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
                spacing: Style.spacingM
                LoomButton {
                    id: genreBtn
                    variant: "tonal"
                    buttonHeight: Style.buttonHeightXS
                    iconName: "filter_list"
                    maximumWidth: 360
                    text: root.genre === "" ? "All genres" : root.genre.split(",").map(id => root.genreName(id)).join(", ")
                    onClicked: genrePop.get().open()
                    Lazy {
                        id: genrePop
                        LoomPopup {
                            y: genreBtn.height + Style.spacingXS
                            width: Math.min(480, root.width - root.margin * 2)
                            padding: Style.spacingL
                            contentItem: Column {
                                spacing: Style.spacingS
                                Row {
                                    spacing: Style.spacingS
                                    LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Select all"; onClicked: root.genre = root.genreIds().join(",") }
                                    LoomButton { variant: "text"; buttonHeight: Style.buttonHeightXS; text: "Select none"; onClicked: root.genre = "" }
                                }
                                Flow {
                                    width: parent.width
                                    spacing: Style.spacingS
                                    Repeater {
                                        model: root.genreIds()
                                        delegate: LoomChip {
                                            required property string modelData
                                            text: root.genreName(modelData)
                                            selected: root.genre.split(",").indexOf(modelData) >= 0
                                            onClicked: {
                                                const on = root.genre === "" ? [] : root.genre.split(",");
                                                const i = on.indexOf(modelData);
                                                root.genre = (i >= 0 ? on.filter(x => x !== modelData) : on.concat([modelData])).join(",");
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        // Roon's "No results" when every shelf of the tab is empty.
        EmptyState { visible: root.tabEmpty; width: col.width; icon: "search_off"; text: "No results" }

        LoadingState { visible: root.tabLoading; width: col.width }
        Repeater {
            id: shelves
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
                loadingText: modelData.loadingText || ""
                onBareChanged: root.shelfRev++
                onLoadingChanged: root.shelfRev++
                onFailureTextChanged: root.shelfRev++
                onOpenYear: year => root.openPage("nugsyear", { year: year })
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
