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
    property string activeTab: serviceId === "kkbox" ? "foryou" : "new"
    property int stamp: 0
    title: serviceName

    // Roon's pages per service: tabs, and under each tab its shelves as { title, method, kind, layout?, hideEmpty?,
    // emptyText? } with the Core's method name. TIDAL follows Roon's browser; Qobuz, KKBOX and nugs are built from
    // the pages of Roon's own browsers (desktopqobuz / desktopkkbox / desktopnugs.broo): Roon's titles and tab names.
    readonly property var specs: ({
        "tidal": { tabs: [
        { id: "new", label: "What's new" },
        { id: "explore", label: "Explore" },
        { id: "playlists", label: "Playlists" },
        { id: "collection", label: root.compact ? "Collection" : "My " + serviceName + " collection" }
    ], sections: {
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
    } },
        "qobuz": {
            tabs: [{ id: "new", label: "New releases" }, { id: "playlists", label: "Playlists" }, { id: "taste", label: "Taste of Qobuz" }, { id: "collection", label: "My Qobuz" }],
            sections: {
                "new": [
                    { title: "Qobuz Grand Selection", method: "GetNewAlbums", kind: "albums", filter: true },
                    { title: "Qobuz still trending", method: "GetStillTrendingAlbums", kind: "albums", filter: true },
                    { title: "Qobuz press awards", method: "GetPressAwardsAlbums", kind: "albums", filter: true },
                    { title: "Qobuz Top albums", method: "GetTopAlbums", kind: "albums", filter: true }
                ],
                "playlists": [
                    { title: "Qobuz new releases", method: "GetNewPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz focus", method: "GetFocusPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz listening with", method: "GetListeningWithPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz label stories", method: "GetLabelStoriesPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz moods", method: "GetMoodPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz artists", method: "GetArtistPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz events and media", method: "GetEventPlaylists", kind: "playlists", filter: true },
                    { title: "Qobuz Hi-Fi audio partners", method: "GetHiFiAudioPartnerPlaylists", kind: "playlists", filter: true }
                ],
                "taste": [
                    { title: "Qobuz ideal discography", method: "GetIdealDiscographyAlbums", kind: "albums", filter: true },
                    { title: "Qobuzissimes", method: "GetQobuzissimesAlbums", kind: "albums", filter: true }
                ],
                "collection": [
                    { title: "My Qobuz playlists", method: "GetMyPlaylists", kind: "playlists", emptyText: "You don't have any favorited playlists" },
                    { title: "Qobuz favorite artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "You don't have any favorited artists", errorText: "Failed to load artists" },
                    { title: "Qobuz favorite albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorite albums", loadingText: "Roon is loading your Qobuz favorites, please wait" },
                    { title: "Qobuz favorite tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any Favorite tracks", loadingText: "Roon is loading your Qobuz favorites, please wait" }
                ]
            }
        },
        "kkbox": {
            tabs: [{ id: "foryou", label: "FOR YOU" }, { id: "playlists", label: "PLAYLISTS" }, { id: "library", label: "MY LIBRARY" }],
            sections: {
                "foryou": [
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
                "library": [
                    { title: "Favorite playlists", method: "GetCollectedPlaylists", kind: "playlists", emptyText: "You don't have any favorited playlists" },
                    { title: "Favorite albums", method: "GetFavoriteAlbums", kind: "albums", layout: "grid", emptyText: "You don't have any favorited albums" },
                    { title: "Favorite tracks", method: "GetFavoriteTracks", kind: "tracks", emptyText: "You don't have any favorited tracks" }
                ]
            }
        },
        "nugs": {
            tabs: [{ id: "new", label: "What's New" }, { id: "browse", label: "Browse" }, { id: "my", label: "My nugs" }],
            sections: {
                "new": [
                    { title: "Followed Artists", method: "GetFavoriteArtists", kind: "artists", hideEmpty: true },
                    { title: "Recently Added Releases", method: "GetRecentReleases", kind: "albums", emptyText: "No recently added releases available" },
                    { title: "Most Popular Releases", method: "GetPopularReleases", kind: "albums", emptyText: "No popular releases available" },
                    { title: "Artists You Might Like", method: "GetRecommendedArtists", kind: "artists", emptyText: "No recommended artists available" },
                    { title: "Recommended Releases", method: "GetRecommendedReleases", kind: "albums", emptyText: "No recommended releases available" },
                    { title: "Featured Artists", method: "GetFeaturedArtists", kind: "artists", emptyText: "No recommended artists available" }
                ],
                "browse": [
                    { title: "Browse all nugs Artists", method: "GetAllArtists", kind: "artists", emptyText: "No artists available" },
                    { title: "", method: "GetAllPerformanceYears", kind: "decades", emptyText: "No years available" }
                ],
                "my": [
                    { title: "Followed Artists", method: "GetFavoriteArtists", kind: "artists", layout: "grid", emptyText: "No followed artists available" },
                    { title: "Shows", method: "GetFavoriteReleases", kind: "albums", layout: "grid", emptyText: "No favorite shows available" }
                ]
            }
        }
    })
    readonly property var spec: specs[serviceId] || specs["tidal"]
    readonly property var tabs: spec.tabs
    readonly property var sections: spec.sections
    readonly property var activeSections: sections[activeTab] || []

    // Qobuz's genre filter (SV-27): the chosen genre ids; none = "All genres". The ids go to every filterable shelf as `path`.
    property var genreIds: []
    property var genreNames: ({})
    readonly property bool qobuz: serviceId === "qobuz"
    readonly property bool filterRow: qobuz && activeTab !== "collection"
    readonly property string genrePath: genreIds.join(",")
    readonly property string genreLabel: {
        if (genreIds.length === 0)
            return "All genres";
        const names = genreIds.map(id => genreNames[id] || id);
        return names.length <= 3 ? names.join(", ") : names.slice(0, 3).join(", ") + " +" + (names.length - 3);
    }
    function toggleGenre(id, name) {
        const i = genreIds.indexOf(id);
        const ids = genreIds.slice();
        if (i >= 0)
            ids.splice(i, 1);
        else
            ids.push(id);
        genreNames = Object.assign({}, genreNames, { [id]: name });
        genreIds = ids;
        remember();
    }
    function allGenres() {
        const out = [], names = {};
        const top = Roon.shelf("qobuz", "GetGenres", ({}));
        for (let i = 0; top && i < top.count; ++i) {
            const g = top.get(i);
            out.push(String(g.key));
            names[g.key] = g.title;
            const kids = Roon.shelf("qobuz", "GetGenres", { parent: String(g.key), path: "sub:" + g.key });
            for (let j = 0; kids && j < kids.count; ++j) {
                const c = kids.get(j);
                out.push(String(c.key));
                names[c.key] = g.title + "/" + c.title;
            }
        }
        return { ids: out, names: names };
    }
    function selectAllGenres() {
        const all = allGenres();
        genreNames = Object.assign({}, genreNames, all.names);
        genreIds = all.ids;
        remember();
    }
    function selectNoGenres() { genreIds = []; remember(); }

    // Roon's states per shelf of the open tab (SV-10 to SV-12, SV-29): each shelf reports loading / empty / failed / ready.
    property var states: ({})
    function setState(method, st) {
        const k = activeTab + "/" + method;
        if (states[k] !== st)
            states = Object.assign({}, states, { [k]: st });
    }
    function stateOf(method) { return states[activeTab + "/" + method] || "loading"; }
    readonly property bool tabLoading: { states; return activeSections.some(sec => stateOf(sec.method) === "loading"); }
    readonly property bool tabFailed: { states; return activeSections.some(sec => stateOf(sec.method) === "failed"); }
    readonly property bool tabEmpty: { states; return activeSections.length > 0 && activeSections.every(sec => stateOf(sec.method) === "empty"); }

    // Asks the service again: every shelf re-binds to its (now stale) model, which refetches.
    function refreshNow() {
        Roon.refreshShelves();
        stamp++;
    }
    function reload() { stamp++; restoreScroll(); }
    function selectTab(id) {
        if (id === activeTab)
            return;
        activeTab = id;
        remember();
        if (flickable)
            flickable.contentY = 0;
    }
    // Roon keeps the tab and the scroll position with the history entry (SV-13).
    function remember() {
        if (!isCurrentPage)
            return;
        Router.window.setArgs({ tab: activeTab, y: flickable ? Math.round(flickable.contentY) : 0, genres: genreIds, names: genreNames });
    }
    function restoreScroll() {
        const y = navArgs && navArgs.y ? Number(navArgs.y) : 0;
        if (y > 0)
            scrollTimer.restart();
    }
    Timer {
        id: scrollTimer
        interval: 700
        onTriggered: if (page.flickable) page.flickable.contentY = Math.max(0, Math.min(Number(page.navArgs.y) || 0, page.flickable.contentHeight - page.flickable.height))
    }
    Timer {
        id: saveTimer
        interval: 400
        onTriggered: page.remember()
    }
    Connections {
        target: page.flickable
        function onContentYChanged() { if (!scrollTimer.running) saveTimer.restart(); }
    }
    // Screenshot hooks (Main: "tidal@<function>@<argument>"): they only open things.
    function openMore(method) {
        for (const tab of Object.keys(sections))
            for (const sec of sections[tab])
                if (sec.method === method) {
                    Router.window.openServiceMore({ service: serviceId, method: sec.method, title: sec.title, kind: sec.kind, args: sec.filter && genrePath !== "" ? { path: genrePath } : {} });
                    return;
                }
    }
    function openGenreTile(method) {
        selectTab("explore");
        hookTimer.method = method;
        hookTimer.restart();
    }
    function shotTab(id) { selectTab(id); }
    function shotGenres(tab) { if (tab) selectTab(tab); genreDialog.open(); }
    function shotPick(n) { const all = allGenres(); genreNames = all.names; genreIds = all.ids.slice(0, Number(n) || 2); }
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
        if (navArgs && navArgs.genres) {
            genreIds = navArgs.genres;
            genreNames = navArgs.names || ({});
        }
        restoreScroll();
    }

    actions: [
        Kirigami.Action {
            icon.name: "view-refresh"
            text: "Refresh"
            tooltip: "Refresh (F5)"
            onTriggered: page.refreshNow()
        },
        Kirigami.Action {
            icon.name: "configure"
            text: page.serviceName + " Settings"
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: Router.window.go("settings", { section: "services" })
        }
    ]

    // The account went away or lost its plan while the page is open.
    readonly property var login: (Roon.serviceLogins || []).find(s => s.id === serviceId) || ({})
    readonly property string accountText: login.status === "InvalidSubscription" ? "Upgrade your " + login.name + " account."
                                        : login.id && !login.signedIn && login.status !== "AttemptingLogin" ? "You aren't currently signed into " + login.name + "." : ""

    header: ColumnLayout {
        spacing: 0
        Controls.ToolBar {
            Layout.fillWidth: true
            Kirigami.Theme.colorSet: Kirigami.Theme.Window
            contentItem: PageTabs {
                tabs: page.tabs
                currentId: page.activeTab
                onSelected: id => page.selectTab(id)
            }
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            position: Kirigami.InlineMessage.Position.Header
            type: Kirigami.MessageType.Warning
            visible: page.accountText !== ""
            text: page.accountText
            actions: Kirigami.Action { text: "Settings"; icon.name: "configure"; onTriggered: Router.window.go("settings", { section: "services" }) }
        }
    }

    // Roon's genre menu (`menu_qobuz_genres`): Select all, Select none, then every genre as a name that toggles it.
    SheetDialog {
        id: genreDialog
        title: "Genres"
        preferredWidth: Kirigami.Units.gridUnit * 30
        standardButtons: Kirigami.Dialog.NoButton
        padding: Kirigami.Units.largeSpacing
        property bool genresLoaded: false
        onAboutToShow: genresLoaded = true
        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Controls.Button { flat: true; text: "Select all"; onClicked: page.selectAllGenres() }
                Controls.Button { flat: true; text: "Select none"; onClicked: page.selectNoGenres() }
            }
            Loader {
                Layout.fillWidth: true
                active: genreDialog.genresLoaded
                sourceComponent: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    readonly property var topRows: Roon.shelf("qobuz", "GetGenres", ({}))
                    Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !!topRows && topRows.loading && topRows.count === 0; running: visible }
                    Repeater {
                        model: topRows
                        delegate: Flow {
                            id: grp
                            required property var model
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            readonly property var kids: Roon.shelf("qobuz", "GetGenres", { parent: String(model.key), path: "sub:" + model.key })
                            Kirigami.Chip {
                                text: grp.model.title
                                closable: false
                                checkable: true
                                checked: page.genreIds.indexOf(String(grp.model.key)) >= 0
                                onClicked: page.toggleGenre(String(grp.model.key), grp.model.title)
                            }
                            Repeater {
                                model: grp.kids
                                delegate: Kirigami.Chip {
                                    id: kid
                                    required property var model
                                    text: grp.model.title + "/" + kid.model.title
                                    closable: false
                                    checkable: true
                                    checked: page.genreIds.indexOf(String(kid.model.key)) >= 0
                                    onClicked: page.toggleGenre(String(kid.model.key), grp.model.title + "/" + kid.model.title)
                                }
                            }
                        }
                    }
                }
            }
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

        // Roon's alert bar when a list answered anything but Success (SV-12).
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: page.tabFailed
            type: Kirigami.MessageType.Warning
            text: "Error loading page. Please check your network connection."
            actions: [
                Kirigami.Action { text: "Reload page"; icon.name: "view-refresh"; onTriggered: page.refreshNow() }
            ]
        }

        // "Genres:" (SV-27): the chosen names or "All genres", and the menu behind the arrow.
        RowLayout {
            visible: page.filterRow
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Genres:"; color: Kirigami.Theme.disabledTextColor }
            Controls.ToolButton {
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                text: page.genreLabel
                icon.name: "arrow-down"
                LayoutMirroring.enabled: true
                LayoutMirroring.childrenInherit: true
                onClicked: genreDialog.open()
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: "Choose genres"
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            }
        }

        // The tab's spinner while its lists load (SV-11).
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: page.tabLoading
            running: visible
        }

        // Roon's empty tab (SV-29): all shelves loaded and none has anything.
        Controls.Label {
            visible: page.qobuz && page.tabEmpty && page.activeTab !== "collection"
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.gridUnit * 2
            horizontalAlignment: Text.AlignHCenter
            text: "No results"
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.4
            color: Kirigami.Theme.disabledTextColor
        }

        Repeater {
            model: page.activeSections
            delegate: ServiceShelf {
                required property var modelData
                Layout.fillWidth: true
                service: page.serviceId
                stamp: page.stamp
                method: modelData.method
                title: modelData.title
                kind: modelData.kind
                layout: modelData.layout || "carousel"
                hideEmpty: modelData.hideEmpty === true || (page.qobuz && modelData.filter === true)
                emptyText: modelData.emptyText || ""
                errorText: modelData.errorText || ""
                loadingText: modelData.loadingText || ""
                shelfArgs: modelData.filter === true && page.genrePath !== "" ? { path: page.genrePath } : ({})
                busy: false
                onStateChanged: page.setState(method, state)
                Component.onCompleted: page.setState(method, state)
                onOpenMore: spec => Router.window.openServiceMore(spec)
                onOpenGenre: spec => Router.window.openServiceGenre(spec)
                onOpenYear: year => Router.window.go("nugsyear", { year: year })
            }
        }
    }
}
