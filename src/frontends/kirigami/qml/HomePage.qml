import QtQuick
import QtCore
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Home, in Roon's order: library tiles, the Discover tile, Recent activity (Played | Added), Listen Later (when
// switched on), Daily Picks, New releases for you (Albums | Singles), Your Daily Mixes, Playlists by Roon, Recent
// listening, What you've been listening to, Radio (Recent | Local), Your recent artists, Recommended artists,
// Genres for you, the featured performer and collaboration, Qobuz and TIDAL playlists.
Kirigami.ScrollablePage {
    id: page
    title: (Roon.home && Roon.home.greeting) ? Roon.home.greeting : "Home"

    // Home always reads Roon.home: loomd reloads it at the next local midnight, so a new day's Daily Picks show up by themselves.
    readonly property var h: Roon.home || ({})
    readonly property var stats: h.stats || ({})
    property int pickIndex: 0
    FeaturedTracksDialog { id: featTracks }
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    // Chart colour: the highlight pulled toward the text colour, so bars stay readable on a pale highlight.
    readonly property color accent: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
    readonly property real cellWidth: compact ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 10.5
    // No music at all: Roon shows its "add music" tiles instead of the shelves.
    readonly property bool emptyLibrary: Object.keys(stats).length > 0 && (Number(stats.tracks) || 0) === 0 && (Number(stats.albums) || 0) === 0

    // Roon keeps the chosen tabs and the sort in client settings.
    Settings {
        id: homePrefs
        category: "home"
        property string recentsTab: "played"
        property string newReleasesSort: "relevance"
        property real scrollY: 0
    }
    property alias recentTab: homePrefs.recentsTab
    property alias releasesSort: homePrefs.newReleasesSort
    property bool singlesTab: false
    property string radioPick: ""

    // Roon's GMS_save / GMS_restore: the scroll position comes back with Back / Forward (reload()).
    function reload() { Roon.loadHome(); continueCard.ask(); restoreTimer.restart(); }
    Timer {
        id: restoreTimer
        interval: 700
        onTriggered: if (homePrefs.scrollY > 0) page.flickable.contentY = Math.min(homePrefs.scrollY, Math.max(0, page.flickable.contentHeight - page.flickable.height))
    }
    function saveScroll() { homePrefs.scrollY = page.flickable.contentY; }
    // Left for another page (the page stays visible in the stack, so this is the moment, not visibility). Only after
    // it has been the current page in the stack: a page being pushed is briefly not current, and saving then would
    // overwrite the scroll an earlier Home kept with this new page's 0.
    property bool wasCurrent: false
    onIsCurrentPageChanged: {
        if (!Kirigami.ColumnView.view)
            return;
        if (isCurrentPage)
            wasCurrent = true;
        else if (wasCurrent)
            saveScroll();
    }
    Component.onDestruction: saveScroll()

    actions: [
        Kirigami.Action {
            text: "Select"
            icon.name: "edit-select-all"
            displayHint: Kirigami.DisplayHint.IconOnly
            tooltip: "Select items (or Ctrl+click)"
            onTriggered: homeSel.active = true
        }
    ]
    function fmtNum(v) {
        if (v === undefined || v === null || v === "")
            return "–";
        const n = Number(v);
        return isNaN(n) ? String(v) : n.toLocaleString(Qt.locale(), "f", 0);
    }
    // Roon writes listening time as "5h 43m", never days.
    function fmtHm(minutes) {
        const m = Math.round(Number(minutes) || 0);
        return m >= 60 ? Math.floor(m / 60) + "h " + (m % 60) + "m" : m + "m";
    }
    // "2 December 2026" as a number, for the Newest sort.
    function dateVal(s) {
        const m = /(\d{1,2}) ([A-Za-z]+) (\d{4})/.exec(String(s || ""));
        if (!m)
            return 0;
        const mi = ["january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december"].indexOf(m[2].toLowerCase());
        return Number(m[3]) * 10000 + (mi + 1) * 100 + Number(m[1]);
    }

    // ------------------------------------------------------------------ selection (Roon's selection bar)
    // Roon's selection holds one type at a time: ticking another kind starts a new selection.
    property string selKind: "album"
    property int pickSeq: 0
    SelectionState {
        id: homeSel
        onActiveChanged: if (!active) page.selKind = "album"
    }
    function pick(kind, oid, key) {
        if (!oid)
            return;
        if (homeSel.has && selKind !== kind)
            homeSel.selectNone();
        selKind = kind;
        homeSel.toggle(oid, ++pickSeq, "", key || "");
    }
    readonly property bool selectionActive: homeSel.active
    function selectNone() { homeSel.selectNone(); }
    function shotBar(n) {
        const rows = page.h.recentPlayed || [];
        homeSel.active = true;
        for (let i = 0; i < (Number(n) || 1) && i < rows.length; i++)
            page.pick("album", rows[i].oid, rows[i].key);
    }

    header: Controls.ToolBar {
        visible: homeSel.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            sel: homeSel
            surface: "home"
            kind: page.selKind
            dropdown: false
            menuContext: "home"
        }
    }

    // ------------------------------------------------------------------ listening details (HM-23 / HM-45)
    Loader {
        id: detailsLoader
        active: false
        sourceComponent: ListeningDetailsDialog {}
    }
    function openDetails(first, last, tab) {
        detailsLoader.active = true;
        detailsLoader.item.openFor(first, last, tab || "Genres");
    }
    // Screenshot hooks ("home@shotListening", "home@shotMovePlays").
    function shotListening(tab) { page.openDetails(0, 6, tab || "Genres"); }
    Loader {
        id: moveLoader
        active: false
        sourceComponent: MovePlaysDialog {}
    }
    function shotMovePlays() { moveLoader.active = true; moveLoader.item.shotOpen(); }

    property var navArgs: ({})
    // Screenshot hook: "period" opens the listening period menu.
    onNavArgsChanged: if (navArgs && navArgs.shot === "period") periodShot.restart()
    Timer {
        id: periodShot
        interval: 3000
        onTriggered: {
            page.flickable.contentY = statsSection.y - Kirigami.Units.gridUnit * 3;
            periodButton.clicked();
        }
    }
    // Screenshot hook ("home@shotScroll@<y>").
    function shotScroll(y) { page.flickable.contentY = Number(y) || 0; }

    property bool laterWasOn: Roon.listenLaterOnHome
    Component.onCompleted: {
        Roon.loadHome();
        if (Roon.listenLaterOnHome)
            Roon.loadList("listenlater");
    }
    Connections {
        target: Roon
        // Only when "Show Listen Later on Home" is switched on, not on every preference update.
        function onPrefsChanged() {
            const on = Roon.listenLaterOnHome;
            if (on && !page.laterWasOn)
                Roon.loadList("listenlater");
            page.laterWasOn = on;
        }
    }

    // A card behind a section: rounded, Kirigami's card colours.
    component Panel: Kirigami.AbstractCard {
        Layout.fillWidth: true
    }

    ColumnLayout {
        width: page.width - Kirigami.Units.largeSpacing * (page.compact ? 4 : 2)
        spacing: Ui.sectionGap

        // ---------------------------------------------------------------- "needs an update" (HM-40)
        UpdateBanner {}

        // ---------------------------------------------------------------- no music yet (HM-39)
        ColumnLayout {
            id: emptyHome
            Layout.fillWidth: true
            visible: page.emptyLibrary
            spacing: Kirigami.Units.largeSpacing
            Kirigami.Heading {
                Layout.fillWidth: true
                level: 1
                wrapMode: Text.WordWrap
                text: "You need to add music to start experiencing Loom!"
            }
            Controls.Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: Kirigami.Theme.disabledTextColor
                text: "Connect your favorite services, discover live shows, or add your own files — it only takes a minute to start listening."
            }
            GridLayout {
                Layout.fillWidth: true
                columns: page.compact ? 1 : 3
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: [
                        { title: "YOUR FILES", icon: "folder-music", action: "Add folder",
                          text: "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way.", go: "storage" },
                        { title: "Add some music", icon: "internet-services", action: "Connect a service",
                          text: "Loom helps you explore your music library like nothing else. To start building your library, add albums from TIDAL or Qobuz to your library, or add your local music to start exploring.", go: "services" },
                        { title: "Play some music", icon: "media-playback-start", action: "Search",
                          text: "As you listen to music, Loom learns what you love and makes recommendations just for you. Your recommendations will appear here, so get started by searching for your favorites now!", go: "search" }
                    ]
                    delegate: Kirigami.AbstractCard {
                        id: emptyCard
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        contentItem: ColumnLayout {
                            spacing: Kirigami.Units.smallSpacing
                            RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                Kirigami.Icon {
                                    source: emptyCard.modelData.icon
                                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                    Layout.preferredHeight: Layout.preferredWidth
                                }
                                Kirigami.Heading { Layout.fillWidth: true; level: 3; text: emptyCard.modelData.title; wrapMode: Text.WordWrap }
                            }
                            Controls.Label { Layout.fillWidth: true; Layout.fillHeight: true; wrapMode: Text.WordWrap; text: emptyCard.modelData.text; color: Kirigami.Theme.disabledTextColor }
                            Controls.Button {
                                text: emptyCard.modelData.action
                                onClicked: {
                                    if (emptyCard.modelData.go === "search") root.showPage("search");
                                    else Router.window.go("settings", { section: emptyCard.modelData.go });
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- library tiles
        GridLayout {
            Layout.fillWidth: true
            visible: !page.emptyLibrary
            columns: page.width < Kirigami.Units.gridUnit * 40 ? 2 : 4
            columnSpacing: Kirigami.Units.largeSpacing
            rowSpacing: Kirigami.Units.largeSpacing
            Repeater {
                model: [
                    { label: "Artists", value: page.stats.artists, page: "artists", icon: "view-media-artist" },
                    { label: "Albums", value: page.stats.albums, page: "albums", icon: "media-optical-audio" },
                    { label: "Tracks", value: page.stats.tracks, page: "tracks", icon: "audio-x-generic" },
                    { label: "Composers", value: page.stats.composers, page: "composers", icon: "view-media-playlist" }
                ]
                delegate: Kirigami.AbstractCard {
                    id: tile
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    showClickFeedback: true
                    onClicked: root.showPage(tile.modelData.page)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Kirigami.Icon {
                            source: tile.modelData.icon
                            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                            Layout.preferredHeight: Layout.preferredWidth
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Kirigami.Heading {
                                Layout.fillWidth: true
                                level: 3
                                text: page.fmtNum(tile.modelData.value)
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: tile.modelData.label
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                            }
                        }
                    }
                }
            }
        }

        ArcContinueCard { id: continueCard; Layout.fillWidth: true; Component.onCompleted: ask() }

        // ---------------------------------------------------------------- Discover tile (HM-03)
        Rectangle {
            id: discoverTile
            Layout.fillWidth: true
            visible: !page.emptyLibrary && Roon.features.discover
            implicitHeight: discoverRow.implicitHeight + Kirigami.Units.largeSpacing * 3
            radius: Kirigami.Units.cornerRadius * 2
            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, discoverTap.pressed ? 0.34 : discoverHover.hovered ? 0.28 : 0.22)
            border.width: 1
            border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.5)
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: "Discover"
            Keys.onReturnPressed: root.showPage("discover")
            Keys.onSpacePressed: root.showPage("discover")
            HoverHandler { id: discoverHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { id: discoverTap; onTapped: root.showPage("discover") }
            RowLayout {
                id: discoverRow
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing * 1.5
                spacing: Kirigami.Units.gridUnit
                Kirigami.Icon {
                    source: "compass"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Layout.preferredWidth
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Ui.textGap
                    Kirigami.Heading { level: 2; text: "Discover" }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: "Loom’s classic way to explore your library and re-discover music you’ve collected."
                    }
                }
                Kirigami.Icon {
                    source: "go-next"
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Layout.preferredWidth
                }
            }
        }

        // ---------------------------------------------------------------- Recent activity
        Shelf {
            id: recent
            Layout.fillWidth: true
            showArrows: !page.compact
            title: "Recent activity"
            showMore: true
            itemWidth: page.cellWidth
            itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 4
            // Every RecentItem kind where loomd has them (home.recents), else the albums and tracks of the older lists.
            readonly property var played: (page.h.recents && page.h.recents.played) ? page.h.recents.played : (page.h.recentPlayed || [])
            readonly property var added: (page.h.recents && page.h.recents.added) ? page.h.recents.added : (page.h.recentAdded || [])
            model: page.recentTab === "added" ? added : played
            // Roon's Continue Listening goes before the first cover of Played.
            readonly property var cl: Roon.continueListening || ({})
            readonly property bool goOn: !Roon.arcMode && cl.supported === true && cl.enabled === true && !!cl.session
            // Hidden when there is nothing in either tab.
            visible: played.length + added.length > 0 || goOn
            lead: goOn && page.recentTab !== "added" ? goOnComp : null
            Component {
                id: goOnComp
                Item {
                    implicitWidth: recent.itemWidth + recent.list.spacing
                    implicitHeight: goOnCell.implicitHeight
                    ContinueCell { id: goOnCell; width: recent.itemWidth; selectMode: homeSel.active }
                }
            }
            onMore: root.openHomeMore(page.recentTab === "added" ? "recentAdded" : "recentPlayed", "Recent activity")
            PageTabs {
                currentId: page.recentTab === "added" ? "added" : "played"
                tabs: [{ id: "played", label: "Played" }, { id: "added", label: "Added" }]
                onSelected: id => page.recentTab = id
            }
            delegate: RecentCell {
                id: rc
                required property var modelData
                row: modelData
                width: recent.itemWidth
                selectMode: homeSel.active
                picked: homeSel.isPicked(selOid)
                onToggled: (kind, oid, key) => page.pick(kind, oid, key)
            }
        }

        // ---------------------------------------------------------------- Listen Later (Settings: Show on Home)
        ColumnLayout {
            id: laterSection
            Layout.fillWidth: true
            visible: Roon.listenLaterOnHome
            spacing: Kirigami.Units.smallSpacing
            readonly property var rows: Roon.list("listenlater")
            readonly property var items: {
                const out = [];
                for (let i = 0; i < rows.count; i++)
                    out.push(rows.get(i));
                return out;
            }
            readonly property var pending: items.filter(r => !r.played)
            // Roon's three states: Empty, NoUnplayed, HasUnplayed.
            readonly property string state: items.length === 0 ? "empty" : pending.length === 0 ? "caught" : "pending"

            Panel {
                visible: laterSection.state !== "pending"
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        source: "chronometer"
                        Layout.preferredWidth: Kirigami.Units.iconSizes.large
                        Layout.preferredHeight: Layout.preferredWidth
                    }
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        level: 2
                        text: laterSection.state === "empty" ? "Listen Later" : "You're all caught up"
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        visible: laterSection.state === "empty"
                        text: "Your musical to do list"
                        font.weight: Font.DemiBold
                    }
                    // "Click the <icon> button on any album, artist or track to add it to your Listen Later".
                    Flow {
                        Layout.fillWidth: true
                        visible: laterSection.state === "empty"
                        spacing: Kirigami.Units.smallSpacing
                        readonly property real pad: (width - childrenRect.width) / 2
                        Controls.Label { text: "Click the"; color: Kirigami.Theme.disabledTextColor }
                        Kirigami.Icon {
                            source: "chronometer"
                            width: Kirigami.Units.iconSizes.small
                            height: width
                            color: Kirigami.Theme.disabledTextColor
                            isMask: true
                        }
                        Controls.Label { text: "button on any album, artist or track to add it to your Listen Later"; color: Kirigami.Theme.disabledTextColor }
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        visible: laterSection.state === "caught"
                        text: "Go find more stuff to add to Listen Later"
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
            // HasUnplayed: a gradient card with the waiting items and View all.
            Rectangle {
                Layout.fillWidth: true
                visible: laterSection.state === "pending"
                radius: Kirigami.Units.cornerRadius * 2
                implicitHeight: laterShelf.implicitHeight + Kirigami.Units.largeSpacing * 3
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.3) }
                    GradientStop { position: 1.0; color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.05) }
                }
                Shelf {
                    id: laterShelf
                    anchors.fill: parent
                    anchors.margins: Kirigami.Units.largeSpacing * 1.5
                    showArrows: !page.compact
                    title: "Listen Later"
                    showMore: true
                    moreText: "View all"
                    onMore: root.showPage("listenlater")
                    itemWidth: page.cellWidth
                    itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 3
                    model: laterSection.pending
                    delegate: AlbumCell {
                        id: llc
                        required property var modelData
                        width: laterShelf.itemWidth
                        circle: modelData.kind === "artist"
                        imageKey: modelData.image || ""
                        title: modelData.title || ""
                        subtitle: modelData.subtitle || ""
                        playable: modelData.kind === "album"
                        menuKind: modelData.kind === "album" || modelData.kind === "artist" || modelData.kind === "track" ? modelData.kind : ""
                        menuOid: modelData.oid || ""
                        menuContext: "home"
                        menuKey: modelData.key || ""
                        selectMode: homeSel.active
                        picked: homeSel.isPicked(modelData.oid || "")
                        onClicked: {
                            if (homeSel.active) page.pick(modelData.kind, modelData.oid, modelData.key);
                            else if (modelData.kind === "album") root.openAlbum(modelData.key);
                            else if (modelData.kind === "artist") root.openArtist(modelData.key);
                            else Roon.activateRow(modelData);
                        }
                        onCtrlClicked: page.pick(modelData.kind, modelData.oid, modelData.key)
                        onPlayClicked: Roon.playAlbum(modelData.key, "now")
                    }
                }
            }
        }

        // ---------------------------------------------------------------- Daily Picks
        Rectangle {
            id: picks
            Layout.fillWidth: true
            readonly property var boxes: (page.h.dailyPicksBoxes && page.h.dailyPicksBoxes.length > 0) ? page.h.dailyPicksBoxes : (page.h.dailyPicks || [])
            readonly property var box: boxes.length > 0 ? boxes[Math.min(page.pickIndex, boxes.length - 1)] : null
            readonly property var seedAlbum: box ? (box.seedAlbum || box.seed || null) : null
            readonly property var seedPerformer: box ? (box.seedPerformer || null) : null
            // The templates with people in the row: performer_with_performers, album_with_performers.
            readonly property bool people: !!box && (box.performers || []).length > 0 && /with_performers$/.test(box.oneBoxType || "")
            readonly property var items: !box ? [] : people ? box.performers : ((box.displayAlbums && box.displayAlbums.length > 0) ? box.displayAlbums : (box.albums || []))
            readonly property real cell: page.compact ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 10
            // The reason line: Roon's "New release N days ago", else "Because you ..." (which reason picks which is inferred).
            readonly property string reasonLine: {
                if (!box)
                    return "";
                if (box.releaseLine)
                    return box.releaseLine;
                const seed = seedAlbum ? (seedAlbum.title || "") : seedPerformer ? (seedPerformer.name || seedPerformer.title || "") : "";
                const r = String(box.reason || "");
                const lead = r === "recent" ? "Because you recently played " : /add/.test(r) ? "Because you added " : "Because you played ";
                return lead + seed;
            }
            visible: box !== null
            radius: Kirigami.Units.cornerRadius * 2
            color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.16)
            implicitHeight: heroLayout.implicitHeight + Kirigami.Units.largeSpacing * 3

            GridLayout {
                id: heroLayout
                anchors.fill: parent
                anchors.margins: Kirigami.Units.largeSpacing * 1.5
                columns: page.compact ? 1 : 2
                columnSpacing: Kirigami.Units.gridUnit * 2
                rowSpacing: Kirigami.Units.largeSpacing

                ColumnLayout {
                    Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 14
                    Layout.fillWidth: page.compact
                    Layout.alignment: Qt.AlignVCenter
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: picks.box && picks.box.date ? Qt.formatDate(new Date(picks.box.date + "T12:00:00"), "MMMM d").toUpperCase() : ""
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Kirigami.Heading { level: 1; text: "Daily Picks" }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: picks.reasonLine
                    }
                    Controls.Button {
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        flat: true
                        text: "View all" + (picks.box && picks.box.albums ? " (" + picks.box.albums.length + ")" : "")
                        icon.name: "view-list-icons"
                        enabled: !!picks.box && !!picks.box.id
                        onClicked: Router.window.go("dailypicks", { boxId: picks.box.id })
                    }
                    RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        visible: picks.boxes.length > 1
                        Controls.ToolButton {
                            icon.name: "go-previous"
                            text: "Previous picks"
                            display: Controls.AbstractButton.IconOnly
                            enabled: page.pickIndex > 0
                            onClicked: page.pickIndex--
                        }
                        Controls.Label {
                            text: (page.pickIndex + 1) + " / " + picks.boxes.length
                            color: Kirigami.Theme.disabledTextColor
                            font.features: { "tnum": 1 }
                        }
                        Controls.ToolButton {
                            icon.name: "go-next"
                            text: "Next picks"
                            display: Controls.AbstractButton.IconOnly
                            enabled: page.pickIndex < picks.boxes.length - 1
                            onClicked: page.pickIndex++
                        }
                    }
                }
                ListView {
                    id: pickList
                    Layout.fillWidth: true
                    Layout.preferredHeight: picks.cell + Kirigami.Units.gridUnit * 3.5
                    orientation: ListView.Horizontal
                    spacing: Kirigami.Units.largeSpacing
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: picks.items
                    delegate: AlbumCell {
                        id: pc
                        required property var modelData
                        width: picks.cell
                        circle: picks.people
                        imageKey: modelData.image || ""
                        title: modelData.title || modelData.name || ""
                        subtitle: picks.people ? (modelData.subtitle || "") : (modelData.artist || "")
                        detail: picks.people ? "" : (modelData.format || "")
                        compilation: !!modelData.compilation
                        rating: modelData.rating === undefined ? -1 : modelData.rating
                        ratingMine: modelData.ratingMine !== false
                        isPick: !!modelData.isPick
                        playable: !picks.people && !!modelData.key
                        menuKind: picks.people ? "artist" : "album"
                        menuOid: modelData.oid || ""
                        menuContext: "home"
                        menuKey: modelData.key
                        selectMode: homeSel.active
                        picked: homeSel.isPicked(modelData.oid || "")
                        onClicked: {
                            if (homeSel.active) page.pick(picks.people ? "artist" : "album", modelData.oid, modelData.key);
                            else if (picks.people) root.openArtist(modelData.key);
                            else root.openAlbum(modelData.key);
                        }
                        onCtrlClicked: page.pick(picks.people ? "artist" : "album", modelData.oid, modelData.key)
                        onPlayClicked: Roon.playAlbum(modelData.key, "now")
                    }
                }
            }
        }

        // ---------------------------------------------------------------- New releases for you
        ColumnLayout {
            id: newRel
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            readonly property var albumRows: page.h.newAlbums || []
            readonly property var singleRows: page.h.newSingles || []
            readonly property var active: page.singlesTab ? singleRows : albumRows
            // Relevance is the Core's order; Newest sorts by release date, newest first.
            readonly property var sorted: {
                const a = active.slice();
                if (page.releasesSort === "newest")
                    a.sort((x, y) => page.dateVal(y.date) - page.dateVal(x.date));
                return a;
            }
            visible: albumRows.length + singleRows.length > 0
            Shelf {
                id: releases
                Layout.fillWidth: true
                showArrows: !page.compact
                title: "New releases for you"
                showMore: newRel.active.length > 0
                keepWhenEmpty: true
                onMore: root.openHomeMore(page.singlesTab ? "newSingles" : "newAlbums", "New releases for you")
                itemWidth: Math.min(Kirigami.Units.gridUnit * 21, page.width - Kirigami.Units.gridUnit * 3)
                itemHeight: newRel.active.length > 0 ? Kirigami.Units.gridUnit * 9.5 : 0
                model: newRel.sorted
                PageTabs {
                    currentId: page.singlesTab ? "singles" : "albums"
                    tabs: [{ id: "albums", label: "Albums" }, { id: "singles", label: "Singles" }]
                    onSelected: id => page.singlesTab = (id === "singles")
                }
                Controls.Label {
                    visible: !page.compact
                    text: "SORT BY"
                    font.weight: Font.DemiBold
                    font.letterSpacing: 1
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.ComboBox {
                    id: sortBox
                    textRole: "text"
                    valueRole: "id"
                    model: [{ id: "relevance", text: "Relevance" }, { id: "newest", text: "Newest" }]
                    currentIndex: page.releasesSort === "newest" ? 1 : 0
                    onActivated: page.releasesSort = currentValue
                    Accessible.name: "Sort by"
                }
                delegate: Controls.ItemDelegate {
                    id: nr
                    required property var modelData
                    width: releases.itemWidth
                    height: releases.itemHeight
                    padding: Kirigami.Units.largeSpacing
                    background: Rectangle {
                        radius: Kirigami.Units.cornerRadius * 2
                        color: nr.hovered || nr.visualFocus
                               ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
                               : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
                    }
                    onClicked: if (!nrMenu.consumed) root.openAlbum(modelData.key)
                    // Right click / long press: the album menu with Roon's "Dismiss from this list".
                    ContextTrigger {
                        id: nrMenu
                        z: 1
                        menuKind: "album"
                        menuOid: nr.modelData.oid || ""
                        menuContext: "home"
                        menuHint: ({ title: nr.modelData.title || "", subtitle: nr.modelData.artist || "", image: nr.modelData.image || "", albumKey: nr.modelData.key || "", dismissList: "NewReleasesForYou" })
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignTop
                            spacing: Ui.textGap
                            Controls.Label {
                                Layout.fillWidth: true
                                text: nr.modelData.artist || ""
                                elide: Text.ElideRight
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                                font.weight: Font.DemiBold
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: nr.modelData.title || ""
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: nr.modelData.date || ""
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                Layout.topMargin: Kirigami.Units.smallSpacing
                                visible: !!nr.modelData.review
                                text: nr.modelData.review || ""
                                wrapMode: Text.WordWrap
                                maximumLineCount: 3
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                        CoverImage {
                            Layout.preferredWidth: nr.height - nr.padding * 2
                            Layout.preferredHeight: Layout.preferredWidth
                            Layout.alignment: Qt.AlignTop
                            imageKey: nr.modelData.image || ""
                            requestSize: 360
                            radius: Kirigami.Units.cornerRadius * 2
                        }
                    }
                }
            }
            // The tab has nothing: Roon says so and points at the other tab.
            Kirigami.PlaceholderMessage {
                Layout.fillWidth: true
                visible: newRel.active.length === 0
                icon.name: "view-media-recent"
                text: page.singlesTab ? "No newly released singles for you" : "No newly released albums for you"
                explanation: page.singlesTab ? "Try switching to album releases" : "Try switching to single releases"
            }
        }

        // ---------------------------------------------------------------- Your Daily Mixes
        Shelf {
            id: mixes
            showArrows: !page.compact
            Layout.fillWidth: true
            title: "Your Daily Mixes"
            itemWidth: page.compact ? Kirigami.Units.gridUnit * 15 : Kirigami.Units.gridUnit * 19
            itemHeight: itemWidth * 0.62
            model: page.h.mixes || []
            delegate: Item {
                id: mix
                required property var modelData
                width: mixes.itemWidth
                height: mixes.itemHeight
                // A click on the card opens the mix page (the round buttons on top keep their own clicks).
                MouseArea {
                    anchors.fill: parent
                    enabled: !!mix.modelData.oid
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Router.window.openMix(mix.modelData.oid)
                }
                ContextTrigger {
                    menuKind: "mix"
                    menuOid: mix.modelData.oid || ""
                    menuContext: "home"
                    menuHint: ({ title: mix.modelData.title || "", subtitle: mix.modelData.subtitle || "", image: mix.modelData.image || "" })
                }
                CoverImage {
                    anchors.fill: parent
                    imageKey: mix.modelData.image || ""
                    requestSize: 600
                    radius: Kirigami.Units.cornerRadius * 2
                    fallbackIcon: "media-playlist-audio"
                }
                Rectangle {
                    anchors.fill: parent
                    radius: Kirigami.Units.cornerRadius * 2
                    gradient: Gradient {
                        GradientStop { position: 0.2; color: "transparent" }
                        GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.82) }
                    }
                }
                ColumnLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Kirigami.Units.largeSpacing
                    spacing: 0
                    Controls.Label { text: "Daily mix"; color: Qt.rgba(1, 1, 1, 0.85); font: Ui.smallFont }
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 2
                        text: mix.modelData.title || ""
                        color: "white"
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: mix.modelData.subtitle || ""
                        color: Qt.rgba(1, 1, 1, 0.9)
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }
                Controls.RoundButton {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.margins: Kirigami.Units.largeSpacing
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    enabled: !!mix.modelData.oid
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Router.window.openContextMenu("mix", mix.modelData.oid, { context: "home", title: mix.modelData.title || "", subtitle: mix.modelData.subtitle || "", image: mix.modelData.image || "" })
                }
                Controls.RoundButton {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: Kirigami.Units.largeSpacing
                    highlighted: true
                    icon.name: "media-playback-start"
                    text: "Play " + (mix.modelData.title || "")
                    display: Controls.AbstractButton.IconOnly
                    enabled: !!mix.modelData.oid
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Roon.playHome("mix", mix.modelData.oid)
                }
            }
        }

        // ---------------------------------------------------------------- Playlists by Roon
        Shelf {
            id: roonLists
            showArrows: !page.compact
            Layout.fillWidth: true
            title: "Playlists by Roon"
            showMore: true
            onMore: root.openHomeMore("roonPlaylists", "Playlists by Roon")
            itemWidth: page.cellWidth
            itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 3
            model: page.h.roonPlaylists || []
            delegate: AlbumCell {
                required property var modelData
                width: roonLists.itemWidth
                imageKey: modelData.image || ""
                title: modelData.title || ""
                subtitle: modelData.subtitle || ""
                playable: !!modelData.oid
                menuKind: "playlist"
                menuOid: modelData.oid || ""
                menuContext: "home"
                selectMode: homeSel.active
                picked: homeSel.isPicked(modelData.oid || "")
                onClicked: homeSel.active ? page.pick("playlist", modelData.oid, "") : root.openPlaylist(modelData.oid)
                onCtrlClicked: page.pick("playlist", modelData.oid, "")
                onPlayClicked: Roon.playHome("playlist", modelData.oid)
            }
        }

        // ---------------------------------------------------------------- Recent listening (HM-22, HM-23)
        Panel {
            id: listeningCard
            readonly property var l: page.h.listening || null
            readonly property var weeks: l ? (l.weeks || []) : []
            // Day positions are indexes into the weeks' days, oldest first (what loomd's listeningDetails takes).
            readonly property var starts: {
                const out = [];
                let n = 0;
                for (let i = 0; i < weeks.length; i++) {
                    out.push(n);
                    n += (weeks[i].days || []).length;
                }
                out.push(n);
                return out;
            }
            readonly property int dayCount: starts.length > 0 ? starts[starts.length - 1] : 0
            readonly property var weekNames: ["This week", "Last week", "2 weeks ago", "Older"]
            readonly property real dot: page.compact ? Kirigami.Units.gridUnit * 1.2 : Kirigami.Units.gridUnit * 1.4
            visible: l !== null && weeks.length > 0 && !(page.h.stats7 && page.h.stats7.isProfileEmpty === true)
            // The day's date: the last day of the calendar is today.
            function dayDate(i) {
                const d = new Date();
                d.setDate(d.getDate() - (dayCount - 1 - i));
                return d;
            }
            contentItem: GridLayout {
                columns: page.compact ? 1 : 2
                columnSpacing: Kirigami.Units.gridUnit * 2
                rowSpacing: Kirigami.Units.largeSpacing
                ColumnLayout {
                    Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 13
                    Layout.fillWidth: page.compact
                    Layout.alignment: Qt.AlignTop
                    spacing: 0
                    Kirigami.Heading { level: 2; text: "Recent listening" }
                    // The total opens the details of the whole calendar.
                    Controls.AbstractButton {
                        id: totalButton
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        contentItem: Kirigami.Heading {
                            level: 1
                            text: page.fmtHm(listeningCard.l ? listeningCard.l.total : 0)
                            color: totalButton.hovered ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                        }
                        onClicked: page.openDetails(0, listeningCard.dayCount - 1, "Genres")
                        Accessible.name: "Listening details, all four weeks"
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "Time listened last 4 weeks"
                        wrapMode: Text.WordWrap
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                ColumnLayout {
                    id: weeksCol
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: "Last 4 weeks"
                        font.weight: Font.DemiBold
                    }
                    // The four weekly bars: this week, last week, two weeks ago, older.
                    Repeater {
                        model: listeningCard.weeks.length
                        delegate: Controls.AbstractButton {
                            id: wk
                            required property int index
                            readonly property int w: listeningCard.weeks.length - 1 - index
                            readonly property var week: listeningCard.weeks[w]
                            Layout.fillWidth: true
                            implicitHeight: Kirigami.Units.gridUnit * 1.6
                            onClicked: page.openDetails(listeningCard.starts[w], listeningCard.starts[w + 1] - 1, "Genres")
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                            Controls.ToolTip.text: listeningCard.weekNames[Math.min(wk.index, 3)] + ": " + page.fmtHm(wk.week.minutes)
                            Accessible.name: Controls.ToolTip.text
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            contentItem: Item {
                                Controls.Label {
                                    id: wkName
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Kirigami.Units.gridUnit * 6
                                    text: listeningCard.weekNames[Math.min(wk.index, 3)]
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                                Rectangle {
                                    id: bar
                                    anchors.left: wkName.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: Kirigami.Units.smallSpacing * 2
                                    radius: height / 2
                                    width: Math.max(height, (parent.width - wkName.width - barText.implicitWidth - Kirigami.Units.largeSpacing) * (Number(wk.week.minutes) || 0) / Math.max(1, Number(listeningCard.l.maxWeek) || 1))
                                    color: wk.hovered ? Kirigami.Theme.highlightColor : page.accent
                                }
                                Controls.Label {
                                    id: barText
                                    anchors.left: bar.right
                                    anchors.leftMargin: Kirigami.Units.smallSpacing
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: page.fmtHm(wk.week.minutes)
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                        }
                    }
                    // The Monday-first calendar: one dot per day, sized by its share of the busiest day.
                    RowLayout {
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        spacing: 0
                        Repeater {
                            model: ["M", "T", "W", "T", "F", "S", "S"]
                            delegate: Controls.Label {
                                required property string modelData
                                required property int index
                                Layout.preferredWidth: listeningCard.dot * 1.5
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                                Accessible.name: ["Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"][index]
                            }
                        }
                    }
                    Repeater {
                        model: listeningCard.weeks
                        delegate: RowLayout {
                            id: calRow
                            required property var modelData
                            required property int index
                            spacing: 0
                            Repeater {
                                model: calRow.modelData.days || []
                                delegate: Controls.AbstractButton {
                                    id: dayBtn
                                    required property var modelData
                                    required property int index
                                    readonly property int dayIndex: listeningCard.starts[calRow.index] + index
                                    readonly property real f: (Number(modelData) || 0) / Math.max(1, Number(listeningCard.l.maxDay) || 1)
                                    // calendar_dot_empty / small / medium / large
                                    readonly property real size: f <= 0 ? Kirigami.Units.smallSpacing : listeningCard.dot * (f < 0.34 ? 0.45 : f < 0.67 ? 0.7 : 0.95)
                                    implicitWidth: listeningCard.dot * 1.5
                                    implicitHeight: listeningCard.dot
                                    onClicked: page.openDetails(dayIndex, dayIndex, "Genres")
                                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    Controls.ToolTip.text: Qt.formatDate(listeningCard.dayDate(dayIndex), "dddd, MMMM d") + ": " + page.fmtHm(modelData)
                                    Accessible.name: Controls.ToolTip.text
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                    contentItem: Item {
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: dayBtn.size
                                            height: width
                                            radius: width / 2
                                            color: dayBtn.f > 0 ? (dayBtn.hovered ? Kirigami.Theme.highlightColor : page.accent) : Kirigami.Theme.disabledTextColor
                                            opacity: dayBtn.f > 0 ? 1 : 0.35
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- What you've been listening to
        ColumnLayout {
            id: statsSection
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            readonly property var s: page.h.stats7 || null
            readonly property var periodNames: ({ week: "Last week", month: "Last month", year: "Last year", alltime: "All time" })
            // Picked but not answered yet; the Core's answer replaces it.
            property string pending: ""
            readonly property string period: pending || (s ? s.period : "")
            onSChanged: pending = ""
            // Roon draws no cards for a profile without stats.
            visible: s !== null && s.isProfileEmpty !== true && ((s.artists || []).length + (s.albums || []).length + (s.genres || []).length) > 0

            RowLayout {
                Layout.fillWidth: true
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 2
                    text: "What you've been listening to"
                    elide: Text.ElideRight
                }
                Controls.ToolButton {
                    id: periodButton
                    text: statsSection.periodNames[statsSection.period] || "Last week"
                    down: periodMenu.visible
                    Accessible.role: Accessible.ButtonMenu
                    onClicked: periodMenu.popup(periodButton, periodButton.width - periodMenu.implicitWidth, periodButton.height)
                    SheetMenu {
                        id: periodMenu
                        Repeater {
                            model: statsSection.s ? (statsSection.s.periods || []) : []
                            delegate: Controls.MenuItem {
                                required property string modelData
                                text: statsSection.periodNames[modelData] || modelData
                                checkable: true
                                checked: modelData === statsSection.period
                                onTriggered: {
                                    if (modelData === statsSection.period)
                                        return;
                                    statsSection.pending = modelData;
                                    Roon.setHomeStatsPeriod(modelData);
                                }
                            }
                        }
                    }
                }
            }

            GridLayout {
                Layout.fillWidth: true
                columns: page.compact ? 1 : 3
                columnSpacing: Kirigami.Units.largeSpacing
                rowSpacing: Kirigami.Units.largeSpacing

                // Genres: a donut of shares with Roon's "Other" slice, tints of the accent in descending steps.
                Kirigami.AbstractCard {
                    id: genreCard
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    readonly property var genres: statsSection.s ? ((statsSection.s.genresDonut && statsSection.s.genresDonut.length > 0) ? statsSection.s.genresDonut : (statsSection.s.genres || [])) : []
                    readonly property var steps: [1.0, 0.76, 0.58, 0.42, 0.3, 0.2]
                    readonly property var tints: steps.map(a => Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, page.accent, a))
                    header: RowLayout {
                        Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Genres" }
                        Controls.ToolButton { text: "More"; onClicked: root.openStatsMore("genres") }
                    }
                    contentItem: ColumnLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Canvas {
                            id: donut
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: Kirigami.Units.gridUnit * 9
                            Layout.preferredHeight: Layout.preferredWidth
                            readonly property var genres: genreCard.genres
                            readonly property var tints: genreCard.tints
                            onGenresChanged: requestPaint()
                            onTintsChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d");
                                ctx.reset();
                                const total = genres.reduce((a, g) => a + (Number(g.minutes) || 0), 0) || 1;
                                const gap = genres.length > 1 ? 0.03 : 0;
                                const r = width * 0.39, lw = width * 0.15;
                                let a0 = -Math.PI / 2;
                                ctx.lineWidth = lw;
                                for (let i = 0; i < genres.length; i++) {
                                    const a1 = a0 + 2 * Math.PI * (Number(genres[i].minutes) || 0) / total;
                                    if (a1 - a0 > gap) {
                                        ctx.beginPath();
                                        ctx.strokeStyle = String(tints[i % tints.length]);
                                        ctx.arc(width / 2, height / 2, r, a0 + gap / 2, a1 - gap / 2);
                                        ctx.stroke();
                                    }
                                    a0 = a1;
                                }
                            }
                        }
                        // Each legend entry is a link: the genre's page, or the top genres for "Other".
                        Flow {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.largeSpacing
                            Repeater {
                                model: genreCard.genres
                                delegate: RowLayout {
                                    id: leg
                                    required property var modelData
                                    required property int index
                                    spacing: Kirigami.Units.smallSpacing
                                    Rectangle {
                                        Layout.preferredWidth: Kirigami.Units.smallSpacing * 2
                                        Layout.preferredHeight: Layout.preferredWidth
                                        radius: 3
                                        color: genreCard.tints[index % genreCard.tints.length]
                                        border.width: 1
                                        border.color: Kirigami.ColorUtils.tintWithAlpha(color, Kirigami.Theme.textColor, 0.25)
                                    }
                                    LinkText {
                                        text: leg.modelData.title || ""
                                        font: Ui.smallFont
                                        baseColor: Kirigami.Theme.disabledTextColor
                                        routed: false
                                        href: "loom://genre/" + encodeURIComponent(leg.modelData.title || "")
                                        onActivated: {
                                            if (leg.modelData.isOther === true || leg.modelData.title === "Other") root.openStatsMore("genres");
                                            else root.openGenre(leg.modelData.title);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Repeater {
                    model: [
                        { title: "Your top artists", rows: statsSection.s ? statsSection.s.artists || [] : [], max: statsSection.s ? statsSection.s.maxArtist : 1, artist: true },
                        { title: "Your top releases", rows: statsSection.s ? statsSection.s.albums || [] : [], max: statsSection.s ? statsSection.s.maxAlbum : 1, artist: false }
                    ]
                    delegate: Kirigami.AbstractCard {
                        id: topCard
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.fillHeight: true
                        header: RowLayout {
                            Kirigami.Heading { Layout.fillWidth: true; level: 4; text: topCard.modelData.title }
                            Controls.ToolButton { text: "More"; onClicked: root.openStatsMore(topCard.modelData.artist ? "artists" : "albums") }
                        }
                        contentItem: ColumnLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Repeater {
                                model: topCard.modelData.rows
                                delegate: Controls.ItemDelegate {
                                    id: tr
                                    required property var modelData
                                    Layout.fillWidth: true
                                    padding: Kirigami.Units.smallSpacing
                                    onClicked: {
                                        if (modelData.key)
                                            Router.go(topCard.modelData.artist ? "artist" : "album", modelData.key);
                                    }
                                    contentItem: RowLayout {
                                        spacing: Kirigami.Units.largeSpacing
                                        PersonAvatar {
                                            visible: topCard.modelData.artist
                                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                            Layout.preferredHeight: Layout.preferredWidth
                                            name: tr.modelData.title || ""
                                            imageKey: tr.modelData.image || ""
                                            requestSize: 120
                                        }
                                        CoverImage {
                                            visible: !topCard.modelData.artist
                                            Layout.preferredWidth: Kirigami.Units.gridUnit * 2.6
                                            Layout.preferredHeight: Layout.preferredWidth
                                            imageKey: tr.modelData.image || ""
                                            requestSize: 120
                                        }
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: Ui.textGap
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: tr.modelData.title || ""
                                                    elide: Text.ElideRight
                                                    font.weight: Font.DemiBold
                                                }
                                                // The library mark of a release that is in your library.
                                                Kirigami.Icon {
                                                    visible: !topCard.modelData.artist && tr.modelData.inLibrary === true
                                                    source: "library-music"
                                                    Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                                    Layout.preferredHeight: Layout.preferredWidth
                                                    color: Kirigami.Theme.disabledTextColor
                                                    isMask: true
                                                }
                                                Controls.Label {
                                                    text: page.fmtHm(tr.modelData.minutes)
                                                    color: Kirigami.Theme.disabledTextColor
                                                    font: Ui.smallFont
                                                }
                                            }
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                visible: !topCard.modelData.artist && !!(tr.modelData.artist || tr.modelData.subtitle)
                                                text: tr.modelData.artist || tr.modelData.subtitle || ""
                                                elide: Text.ElideRight
                                                color: Kirigami.Theme.disabledTextColor
                                                font: Ui.smallFont
                                            }
                                            // "FLAC 44/16"
                                            Controls.Label {
                                                Layout.fillWidth: true
                                                visible: !topCard.modelData.artist && !!tr.modelData.formatLine
                                                text: tr.modelData.formatLine || ""
                                                elide: Text.ElideRight
                                                color: Kirigami.Theme.disabledTextColor
                                                font: Ui.smallFont
                                            }
                                            Rectangle {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: Kirigami.Units.smallSpacing
                                                radius: height / 2
                                                color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
                                                Rectangle {
                                                    height: parent.height
                                                    radius: height / 2
                                                    width: parent.width * Math.min(1, (Number(tr.modelData.minutes) || 0) / Math.max(1, Number(topCard.modelData.max) || 1))
                                                    color: page.accent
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
        }

        // ---------------------------------------------------------------- Radio: Recent | Local (HM-30)
        ColumnLayout {
            id: radioCard
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            readonly property var r: page.h.radio || ({})
            readonly property var recentRows: r.recent || []
            readonly property var localRows: r.local || []
            // Roon opens on Recent when there are recently played stations, else Local.
            readonly property string tab: page.radioPick !== "" ? page.radioPick : (recentRows.length > 0 ? "recent" : "local")
            readonly property var rows: tab === "recent" ? recentRows : localRows
            visible: recentRows.length + localRows.length > 0
            RowLayout {
                Layout.fillWidth: true
                Kirigami.Heading {
                    Layout.fillWidth: true
                    level: 2
                    text: radioCard.tab === "recent" ? (radioCard.r.recentHeading || "Recently played stations") : (radioCard.r.localHeading || "Popular local stations")
                    elide: Text.ElideRight
                }
                PageTabs {
                    currentId: radioCard.tab
                    tabs: [{ id: "recent", label: "Recent" }, { id: "local", label: "Local" }]
                    onSelected: id => page.radioPick = id
                }
                Controls.ToolButton { text: "More live radio"; onClicked: root.showPage("liveradio") }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: radioCard.rows
                    delegate: Controls.ItemDelegate {
                        id: st
                        required property var modelData
                        width: page.compact ? parent.width : Math.min(Kirigami.Units.gridUnit * 18, (parent.width - Kirigami.Units.largeSpacing * 2) / 3)
                        padding: Kirigami.Units.smallSpacing * 1.5
                        background: Rectangle {
                            radius: Kirigami.Units.cornerRadius * 2
                            color: st.hovered || st.visualFocus
                                   ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.1)
                                   : Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
                        }
                        onClicked: Roon.activateRow(modelData)
                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            CoverImage {
                                Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
                                Layout.preferredHeight: Layout.preferredWidth
                                imageKey: st.modelData.image || ""
                                requestSize: 160
                                fallbackIcon: "radio"
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Controls.Label { Layout.fillWidth: true; text: st.modelData.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: [st.modelData.subtitle, st.modelData.detail].filter(s => !!s).join(", ")
                                    elide: Text.ElideRight
                                    color: Kirigami.Theme.disabledTextColor
                                }
                            }
                            Kirigami.Icon {
                                source: "media-playback-start"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Layout.preferredWidth
                                color: page.accent
                                isMask: true
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- Your recent artists
        Shelf {
            id: recentArtists
            showArrows: !page.compact
            Layout.fillWidth: true
            title: "Your recent artists"
            showMore: true
            itemWidth: page.compact ? Kirigami.Units.gridUnit * 7.5 : Kirigami.Units.gridUnit * 9
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 2
            model: page.h.recentArtists || []
            onMore: root.openHomeMore("recentArtists", "Your recent artists")
            delegate: AlbumCell {
                required property var modelData
                width: recentArtists.itemWidth
                circle: true
                imageKey: modelData.image || ""
                title: modelData.title || modelData.name || ""
                menuKind: "artist"
                menuOid: modelData.oid || ""
                menuContext: "home"
                selectMode: homeSel.active
                picked: homeSel.isPicked(modelData.oid || "")
                onClicked: homeSel.active ? page.pick("artist", modelData.oid, modelData.key) : root.openArtist(modelData.key)
                onCtrlClicked: page.pick("artist", modelData.oid, modelData.key)
            }
        }

        // ---------------------------------------------------------------- Recommended artists (HM-35)
        Shelf {
            id: recommended
            showArrows: !page.compact
            Layout.fillWidth: true
            title: "Recommended artists"
            itemWidth: page.compact ? Kirigami.Units.gridUnit * 7.5 : Kirigami.Units.gridUnit * 9
            itemHeight: itemWidth + Kirigami.Units.gridUnit * 5.4
            model: page.h.recommendedArtists || []
            delegate: AlbumCell {
                required property var modelData
                width: recommended.itemWidth
                circle: true
                imageKey: modelData.image || ""
                title: modelData.title || modelData.name || ""
                // "If you like A, B, and C"
                subtitle: modelData.subtitle || ""
                subtitleLines: 3
                menuKind: "artist"
                menuOid: modelData.oid || ""
                menuContext: "home"
                selectMode: homeSel.active
                picked: homeSel.isPicked(modelData.oid || "")
                onClicked: homeSel.active ? page.pick("artist", modelData.oid, modelData.key) : root.openArtist(modelData.key)
                onCtrlClicked: page.pick("artist", modelData.oid, modelData.key)
            }
        }

        // ---------------------------------------------------------------- Genres for you (HM-34)
        ColumnLayout {
            id: genresForYou
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            readonly property var rows: page.h.genresForYou || []
            // The first tile is wide (16 by 7), the others square (7 by 7), in units of one 16th of a wide tile.
            readonly property real unit: (page.compact ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 10.5) / 7
            visible: rows.length > 0
            Kirigami.Heading { level: 2; text: "Genres for you" }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: genresForYou.rows
                    delegate: Item {
                        id: gt
                        required property var modelData
                        required property int index
                        width: (index === 0 ? 16 : 7) * genresForYou.unit
                        height: 7 * genresForYou.unit
                        CoverImage {
                            anchors.fill: parent
                            imageKey: gt.modelData.image || ""
                            requestSize: 480
                            radius: Kirigami.Units.cornerRadius * 2
                            fallbackIcon: "view-media-genre"
                        }
                        Rectangle {
                            anchors.fill: parent
                            radius: Kirigami.Units.cornerRadius * 2
                            gradient: Gradient {
                                GradientStop { position: 0.3; color: "transparent" }
                                GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.78) }
                            }
                            border.width: tileHover.hovered ? 2 : 0
                            border.color: Kirigami.Theme.highlightColor
                        }
                        Kirigami.Heading {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.margins: Kirigami.Units.largeSpacing
                            level: 2
                            color: "white"
                            text: gt.modelData.name || ""
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        HoverHandler { id: tileHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: root.openGenre(gt.modelData.name) }
                        Accessible.role: Accessible.Button
                        Accessible.name: gt.modelData.name || ""
                    }
                }
            }
        }

        // ---------------------------------------------------------------- Featured performer and collaboration (HM-36, HM-37)
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            visible: (page.h.featured || []).length > 0
            Repeater {
                model: page.h.featured || []
                delegate: Rectangle {
                    id: feat
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    implicitHeight: featLayout.implicitHeight + Kirigami.Units.largeSpacing * 3
                    radius: Kirigami.Units.cornerRadius * 2
                    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor,
                              index % 2 === 0 ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.highlightColor, 0.14)
                    GridLayout {
                        id: featLayout
                        anchors.fill: parent
                        anchors.margins: Kirigami.Units.largeSpacing * 1.5
                        columns: page.compact ? 1 : 2
                        columnSpacing: Kirigami.Units.gridUnit * 2
                        rowSpacing: Kirigami.Units.largeSpacing
                        ColumnLayout {
                            Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 16
                            Layout.fillWidth: page.compact
                            Layout.alignment: Qt.AlignVCenter
                            spacing: Kirigami.Units.smallSpacing
                            // "Performing the music of" / "COLLABORATORS"
                            Controls.Label {
                                text: feat.modelData.kind === "collaboration" ? (feat.modelData.label || "Collaborators").toUpperCase() : (feat.modelData.label || "")
                                font.weight: Font.DemiBold
                                font.letterSpacing: feat.modelData.kind === "collaboration" ? 1 : 0
                                color: Kirigami.Theme.disabledTextColor
                            }
                            LinkText {
                                Layout.fillWidth: true
                                text: feat.modelData.title || ""
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                                href: feat.modelData.kind === "covered" && feat.modelData.key ? Router.href("artist", feat.modelData.key) : ""
                            }
                            Controls.Button {
                                highlighted: true
                                icon.name: "media-playback-start"
                                text: "Play tracks"
                                enabled: (feat.modelData.tracks || []).length > 0
                                onClicked: Roon.playHome("tracks", feat.modelData.tracks.join(","))
                            }
                            // Roon's "view all tracks" link (featured_covered_performer_view_all_tracks).
                            Controls.Label {
                                visible: (feat.modelData.trackRows || []).length > 0
                                text: "View all tracks"
                                color: Kirigami.Theme.linkColor
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                                TapHandler { onTapped: featTracks.openFor(feat.modelData.title, feat.modelData.trackRows) }
                                Accessible.role: Accessible.Link
                            }
                        }
                        ListView {
                            Layout.fillWidth: true
                            Layout.preferredHeight: Kirigami.Units.gridUnit * 9.5
                            orientation: ListView.Horizontal
                            spacing: Kirigami.Units.largeSpacing
                            clip: true
                            boundsBehavior: Flickable.StopAtBounds
                            model: feat.modelData.people || []
                            delegate: AlbumCell {
                                required property var modelData
                                width: Kirigami.Units.gridUnit * 7.5
                                circle: true
                                imageKey: modelData.image || ""
                                title: modelData.title || modelData.name || ""
                                subtitle: modelData.subtitle || ""
                                menuKind: "artist"
                                menuOid: modelData.oid || ""
                                menuContext: "home"
                                onClicked: root.openArtist(modelData.key)
                            }
                        }
                    }
                }
            }
        }

        // ---------------------------------------------------------------- Qobuz and TIDAL playlists (HM-31, HM-32)
        // Roon: Qobuz Playlists (GetAllEditorPickPlaylists, 30) while Qobuz is signed in, then TIDAL Playlists.
        Shelf {
            id: qobuzLists
            showArrows: !page.compact
            readonly property var feed: (Roon.services || []).some(s => s.id === "qobuz") ? Roon.shelf("qobuz", "GetAllEditorPickPlaylists", { count: 30 }) : null
            Layout.fillWidth: true
            title: "Qobuz Playlists"
            visible: !!feed && feed.count > 0
            itemWidth: page.cellWidth
            itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 3
            model: feed
            delegate: AlbumCell {
                required property var model
                width: qobuzLists.itemWidth
                imageKey: model.image || ""
                title: model.title || ""
                subtitle: "Qobuz"
                playable: !!model.oid
                menuKind: "playlist"
                menuOid: model.oid || ""
                menuContext: "home"
                onClicked: root.openPlaylist(model.oid)
                onPlayClicked: Roon.playHome("playlist", model.oid)
            }
        }
        Shelf {
            id: tidalLists
            showArrows: !page.compact
            readonly property var feed: (Roon.services || []).some(s => s.id === "tidal") ? Roon.shelf("tidal", "GetRecommendedPlaylists", { count: 30 }) : null
            Layout.fillWidth: true
            title: "TIDAL Playlists"
            visible: !!feed && feed.count > 0
            itemWidth: page.cellWidth
            itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 3
            model: feed
            ServiceMark { service: "tidal"; size: Kirigami.Units.gridUnit * 1.2; color: Kirigami.Theme.disabledTextColor }
            delegate: AlbumCell {
                required property var model
                width: tidalLists.itemWidth
                imageKey: model.image || ""
                title: model.title || ""
                subtitle: "TIDAL"
                playable: !!model.oid
                menuKind: "playlist"
                menuOid: model.oid || ""
                menuContext: "home"
                onClicked: root.openPlaylist(model.oid)
                onPlayClicked: Roon.playHome("playlist", model.oid)
            }
        }
    }
}
