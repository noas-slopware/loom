import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A signed-in streaming service. TIDAL follows Roon's TIDAL browser: tabs WHAT'S NEW / EXPLORE /
// PLAYLISTS / MY TIDAL COLLECTION, each a stack of shelves in Roon's order with Roon's titles and
// the Tidal::Get<X> call behind each one. MORE opens the whole list, a genre or mood tile its page.
// The refresh action lives on the streaming pages only (it calls Roon.refreshShelves).
Kirigami.ScrollablePage {
    id: page
    property var navArgs: ({})
    property string serviceId: "tidal"
    property string serviceName: "TIDAL"
    property string activeTab: "new"
    property int stamp: 0
    title: serviceName

    readonly property var tabs: [
        { id: "new", label: "What's new" },
        { id: "explore", label: "Explore" },
        { id: "playlists", label: "Playlists" },
        { id: "collection", label: root.compact ? "Collection" : "My " + serviceName + " collection" }
    ]
    // { title, method, kind, layout?, hideEmpty?, emptyText? }: Roon's labels, top to bottom.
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

    // Asks the service again: every shelf re-binds to its (now stale) model, which refetches.
    function refreshNow() {
        Roon.refreshShelves();
        stamp++;
    }
    function reload() { stamp++; }
    function selectTab(id) {
        if (id === activeTab)
            return;
        activeTab = id;
        Router.window.setArgs({ tab: id });
        if (flickable)
            flickable.contentY = 0;
    }
    // Screenshot hooks (Main: "tidal@<function>@<argument>"): they only open things.
    function openMore(method) {
        for (const tab of Object.keys(sections))
            for (const sec of sections[tab])
                if (sec.method === method) {
                    Router.window.openServiceMore({ service: serviceId, method: sec.method, title: sec.title, kind: sec.kind, args: {} });
                    return;
                }
    }
    function openGenreTile(method) {
        selectTab("explore");
        hookTimer.method = method;
        hookTimer.restart();
    }
    Timer {
        id: hookTimer
        property string method
        interval: 1200
        onTriggered: {
            const m = Roon.shelf(page.serviceId, method, ({}));
            if (m && m.count > 0)
                Router.window.openServiceGenre({ service: page.serviceId, kind: method === "GetMoods" ? "mood" : "genre", name: m.get(0).title, path: m.get(0).path });
        }
    }
    onNavArgsChanged: {
        const t = navArgs && navArgs.tab ? String(navArgs.tab) : "";
        if (t !== "" && sections[t] !== undefined)
            activeTab = t;
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: "Refresh"
            tooltip: "Refresh (F5)"
            onTriggered: page.refreshNow()
        }
    ]

    header: Controls.ToolBar {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        contentItem: PageTabs {
            tabs: page.tabs
            currentId: page.activeTab
            onSelected: id => page.selectTab(id)
        }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing * 2

        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            ServiceMark { service: page.serviceId; size: Kirigami.Units.gridUnit * 2.4; Layout.alignment: Qt.AlignVCenter }
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                text: page.serviceName
                elide: Text.ElideRight
            }
        }

        Repeater {
            model: page.serviceId === "tidal" ? (page.sections[page.activeTab] || []) : []
            delegate: ServiceShelf {
                required property var modelData
                Layout.fillWidth: true
                service: page.serviceId
                stamp: page.stamp
                method: modelData.method
                title: modelData.title
                kind: modelData.kind
                layout: modelData.layout || "carousel"
                hideEmpty: modelData.hideEmpty === true
                emptyText: modelData.emptyText || ""
                onOpenMore: spec => Router.window.openServiceMore(spec)
                onOpenGenre: spec => Router.window.openServiceGenre(spec)
            }
        }

        Kirigami.PlaceholderMessage {
            visible: page.serviceId !== "tidal"
            Layout.fillWidth: true
            icon.name: "internet-services"
            text: page.serviceName + " browsing isn't built yet."
        }
    }
}
