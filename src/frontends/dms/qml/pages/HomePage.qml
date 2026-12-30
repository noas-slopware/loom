import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import QtCore
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Home. Roon's sections, in Roon's order (component_home, home.broo:1497): greeting and library
// tiles, the Discover tile, Qobuz / TIDAL Playlists, Recent activity (Played / Added), Listen Later,
// Daily Picks, New releases for you (Albums / Singles), Daily Mixes, Playlists by Roon, Recent
// listening, What you've been listening to, Radio (Recent / Local), Your recent artists, Genres
// for you, Recommended artists and the featured cards. Laid out with DMS / M3 Expressive parts,
// not Roon's look.
DFlickable {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openMore(string title, var rows)
    signal openGenre(string name)
    signal navigateTo(string page)
    // Pages group A adds (shell/ShellA.qml): Daily Picks' view all, a station, a work, a tag.
    signal openPage(string page, var args)
    readonly property var h: Roon.home
    readonly property real margin: Style.spacingXL
    // Roon remembers the Recent activity tab (client setting overview_recents_tab) and the new
    // releases sort (newreleasessort).
    Settings { id: homeStore; category: "home"; property string recentsTab: "played"; property string newReleasesSort: "relevance" }
    readonly property string recentTab: homeStore.recentsTab
    property bool singles: false
    property int pick: 0
    // Select Home cells (HM-41): Ctrl+click / long-press, one kind at a time, the shared bar (surface home).
    MixedSelection { id: homeSel }
    readonly property alias sel: homeSel.state
    readonly property bool selecting: homeSel.active
    function closeSelection() { homeSel.close(); }
    Keys.onEscapePressed: if (selecting) closeSelection()
    SelectionBar { parent: root.parent; sel: homeSel.state; visible: homeSel.active }

    function openStatsMore(kind) { statsMore.get().openFor(kind); }
    Component.onCompleted: Roon.loadHome()
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    // Roon's format_profile_stats_time: "5h 43m", "43m" under an hour.
    function hm(minutes) {
        const m = Math.round(minutes || 0);
        return m >= 60 ? Math.floor(m / 60) + "h " + (m % 60) + "m" : m + "m";
    }
    // A RecentItem (home.recents) opens what it is.
    function openRow(r) {
        switch (r.kind) {
        case "album": case "show": root.openAlbum(r.key); break;
        case "track": root.openAlbum(r.albumKey || r.key); break;
        case "artist": root.openArtist(r.key); break;
        case "work": root.openPage("work", { key: r.key }); break;
        case "playlist": root.openPlaylist(r.oid); break;
        case "tag": root.openPage("tag", { id: r.key }); break;
        case "station": root.openPage("radiostation", { key: r.key }); break;
        case "genre": root.openGenre(r.title || r.key); break;
        }
    }

    // A section heading with optional trailing controls.
    component Heading: Item {
        property alias text: label.text
        default property alias extra: right.data
        width: parent ? parent.width : 0
        height: 40
        LineText { id: label; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
        Row { id: right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: Style.spacingS }
    }
    // A cover with title lines below; click opens it.
    component CoverCard: Item {
        id: card
        property var row: ({})
        property bool round: false
        property bool onAccent: false
        property var play: null
        property string menuAs: ""
        property var extraHint: ({})
        property bool showCell: true
        signal activated
        width: 184
        height: 184 + 72
        AlbumCell {
            visible: card.showCell
            width: parent.width
            onAccent: card.onAccent
            imageKey: card.row.image || ""
            row: card.row.kind === "album" ? card.row : null
            rating: card.row.rating !== undefined && card.row.kind === "album" ? card.row.rating : -1
            isPick: card.row.kind === "album" && !!card.row.isPick
            title: card.row.title || ""
            // Roon's Recent activity: tracks "on <album>" / "by <artist>", albums artist + format line.
            subtitle: card.row.kind === "track" ? "on " + (card.row.detail || card.row.album || "") : (card.row.artist || card.row.subtitle || "")
            detail: card.row.kind === "track" ? "by " + (card.row.subtitle || card.row.artist || "") : (card.row.format || card.row.when || "")
            circle: card.round
            selectable: homeSel.pickable(card.row)
            selecting: homeSel.active
            ticked: homeSel.ticked(card.row)
            onSelectRequested: homeSel.pick(card.row)
            onClicked: homeSel.active && homeSel.pickable(card.row) ? homeSel.pick(card.row) : card.activated()
            menuKind: !card.row.oid ? "" : card.menuAs !== "" ? card.menuAs : ["album", "track", "artist", "work", "playlist", "tag", "station"].indexOf(card.row.kind) >= 0 ? card.row.kind : card.row.kind === "show" ? "album" : ""
            menuOid: card.row.oid || ""
            menuHint: Object.assign({ title: card.row.title || "", subtitle: card.row.artist || card.row.subtitle || "", image: card.row.image || "", albumKey: card.row.key || "", key: card.row.key || "", round: card.round }, card.extraHint)
            playable: !!card.play
            onPlayClicked: card.play()
        }
    }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: (Style.spacingXL + Style.spacingS)

        // --- Loom ARC: go on with what played elsewhere
        ArcContinueCard { width: parent.width }

        // --- Greeting + library tiles ----------------------------------------------------
        Column {
            width: parent.width
            spacing: Style.spacingL
            topPadding: Style.spacingM
            LineText {
                text: root.h.greeting || "Home"
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.titleSize
                renderType: Text.QtRendering
            }
            Grid {
                id: statGrid
                width: parent.width
                columns: col.width < 680 ? 2 : 4
                columnSpacing: Style.spacingM
                rowSpacing: Style.spacingM
                Repeater {
                    model: [
                        { icon: "person", n: (root.h.stats || {}).artists, label: "Artists", page: "artists" },
                        { icon: "album", n: (root.h.stats || {}).albums, label: "Albums", page: "albums" },
                        { icon: "music_note", n: (root.h.stats || {}).tracks, label: "Tracks", page: "tracks" },
                        { icon: "piano", n: (root.h.stats || {}).composers, label: "Composers", page: "composers" }
                    ]
                    delegate: Rectangle {
                        id: tile
                        required property var modelData
                        width: (col.width - Style.spacingM * (statGrid.columns - 1)) / statGrid.columns
                        height: 96
                        radius: Style.cornerRadiusL
                        color: Style.hostChipSurface
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: Style.spacingL
                            spacing: Style.spacingM
                            Rectangle {
                                width: 48; height: 48; radius: 24
                                anchors.verticalCenter: parent.verticalCenter
                                color: Style.secondaryContainer
                                DIcon { size: Style.iconSize; anchors.centerIn: parent; name: tile.modelData.icon; color: Style.onSecondaryContainer }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                LineText { text: tile.modelData.n !== undefined ? Number(tile.modelData.n).toLocaleString(Qt.locale(), "f", 0) : "–"; font.pixelSize: Style.fontSizeXXLarge; font.weight: Style.fontWeightMedium }
                                LineText { text: tile.modelData.label; color: Style.onSurfaceVariant }
                            }
                        }
                        StateLayer { id: ta; cornerRadius: tile.radius; anchors.fill: parent; onClicked: root.navigateTo(tile.modelData.page) }
                    }
                }
            }
        }

        // --- Empty library (Roon's Home without music) -------------------------------------
        Rectangle {
            readonly property var st: root.h.stats || ({})
            visible: root.h.stats !== undefined && (st.albums || 0) === 0 && (st.tracks || 0) === 0
            width: parent.width
            height: visible ? emptyCol.height + Style.spacingXL * 2 : 0
            radius: Style.cornerRadiusXL
            color: Style.hostChipSurface
            Column {
                id: emptyCol
                x: Style.spacingXL; y: Style.spacingXL
                width: parent.width - Style.spacingXL * 2
                spacing: Style.spacingM
                LineText { width: parent.width; text: "You need to add music to start experiencing Loom!"; font.family: Style.displayFontFamily; font.pixelSize: Style.fontSizeXXLarge; renderType: Text.QtRendering; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                LineText { width: parent.width; text: "Connect your favorite services, discover live shows, or add your own files — it only takes a minute to start listening."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                Flow {
                    width: parent.width
                    spacing: Style.spacingM
                    Repeater {
                        model: [
                            { title: "Your files", text: "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way.", page: "settings" },
                            { title: "Add some music", text: "Loom helps you explore your music library like nothing else. To start building your library, add albums from TIDAL or Qobuz to your library, or add your local music to start exploring.", page: "settings" },
                            { title: "Play some music", text: "As you listen to music, your Roon Server learns what you love and makes recommendations just for you. Your recommendations will appear here, so get started by searching for your favorites now!", page: "search" }
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            width: Ui.compact ? emptyCol.width : (emptyCol.width - Style.spacingM * 2) / 3
                            height: tileCol.height + Style.spacingL * 2
                            radius: Style.cornerRadiusL
                            color: Style.chipSurfaceNested
                            Column {
                                id: tileCol
                                x: Style.spacingL; y: Style.spacingL
                                width: parent.width - Style.spacingL * 2
                                spacing: Style.spacingXS
                                LineText { width: parent.width; text: modelData.title; font.weight: Style.fontWeightMedium }
                                LineText { width: parent.width; text: modelData.text; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                            }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.openPage(modelData.page, modelData.page === "settings" ? { tab: "storage" } : { terms: "" }) }
                        }
                    }
                }
            }
        }

        // --- Discover tile (Roon's blue tile) ------------------------------------------------
        Rectangle {
            id: discoverTile
            visible: Roon.features.discover
            width: parent.width
            height: discoverCol.height + Style.spacingXL * 2
            radius: Style.cornerRadiusXL
            color: Style.primaryContainer
            Column {
                id: discoverCol
                x: Style.spacingXL; y: Style.spacingXL
                width: parent.width - Style.spacingXL * 2 - discoverArrow.width - Style.spacingL
                spacing: Style.spacingXS
                LineText { text: "Discover"; font.family: Style.displayFontFamily; font.pixelSize: Style.fontSizeDisplay; renderType: Text.QtRendering; color: Style.onPrimaryContainer }
                LineText { width: parent.width; text: "Loom’s classic way to explore your library and re-discover music you’ve collected."; color: Style.onPrimaryContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
            Rectangle {
                id: discoverArrow
                anchors.right: parent.right; anchors.rightMargin: Style.spacingXL
                anchors.verticalCenter: parent.verticalCenter
                width: 48; height: 48; radius: 24
                color: "transparent"
                border.width: 1.5
                border.color: Style.onPrimaryContainer
                DIcon { size: Style.iconSize; anchors.centerIn: parent; name: "arrow_forward"; color: Style.onPrimaryContainer }
            }
            StateLayer { id: discoverArea; stateColor: Style.onPrimaryContainer; cornerRadius: discoverTile.radius; anchors.fill: parent; onClicked: root.navigateTo("discover") }
        }

        // --- Qobuz Playlists and TIDAL Playlists (while signed in; Qobuz first) -------------------
        Repeater {
            model: [
                { service: "qobuz", method: "GetAllEditorPickPlaylists", title: "Qobuz Playlists", sub: "Qobuz" },
                { service: "tidal", method: "GetRecommendedPlaylists", title: "TIDAL Playlists", sub: "TIDAL" }
            ]
            delegate: Carousel {
                id: svc
                required property var modelData
                readonly property var shelf: (Roon.services || []).some(s => s.id === modelData.service) ? Roon.shelf(modelData.service, modelData.method, { count: 30 }) : null
                width: col.width
                visible: !!shelf && shelf.count > 0
                title: modelData.title
                itemWidth: 184
                itemHeight: 184 + 72
                model: shelf
                delegate: Item {
                    id: tp
                    required property string title
                    required property string image
                    required property string oid
                    width: 184
                    height: 184 + 72
                    AlbumCell { width: parent.width; imageKey: tp.image; title: tp.title; subtitle: svc.modelData.sub; onClicked: root.openPlaylist(tp.oid); menuKind: "playlist"; menuOid: tp.oid; menuHint: ({ title: tp.title, subtitle: svc.modelData.sub }); playable: !!tp.oid; onPlayClicked: Roon.playHome("playlist", tp.oid) }
                }
            }
        }

        // --- Recent activity (component_recents_tabs) ----------------------------------------------
        Carousel {
            id: recentCar
            readonly property var rec: root.h.recents || ({})
            readonly property var played: rec.played || root.h.recentPlayed || []
            readonly property var added: rec.added || root.h.recentAdded || []
            width: parent.width
            // Roon's Continue Listening goes first in the Played row.
            readonly property var cl: Roon.continueListening || ({})
            readonly property bool goOn: !Roon.arcMode && cl.supported === true && cl.enabled === true && !!cl.session
            readonly property var playedCells: goOn ? [{ kind: "continue" }].concat(Ui.listOf(played)) : played
            visible: played.length + added.length > 0 || goOn
            title: "Recent activity"
            itemWidth: 184
            itemHeight: 184 + 72
            headerExtra: ConnectedButtonGroup {
                buttonHeight: Style.buttonHeightXS
                value: root.recentTab
                options: [{ text: "Played", value: "played" }, { text: "Added", value: "added" }]
                onSelected: v => homeStore.recentsTab = v
            }
            showMore: true
            onMoreClicked: root.openMore("Recent activity: " + (root.recentTab === "played" ? "Played" : "Added"), root.recentTab === "played" ? played : added)
            model: root.recentTab === "played" ? playedCells : added
            delegate: CoverCard {
                id: recentCell
                required property var modelData
                readonly property bool goOn: modelData.kind === "continue"
                row: modelData
                showCell: !goOn
                Loader { active: recentCell.goOn; width: 184; height: 184 + 72; enabled: !homeSel.active; sourceComponent: ContinueCell {} }
                round: modelData.kind === "artist"
                onActivated: root.openRow(modelData)
                play: modelData.kind === "track" && modelData.oid ? () => Roon.trackAction(modelData.oid, "now")
                    : (modelData.kind === "album" || modelData.kind === "show") ? () => Roon.playAlbum(modelData.key, "now")
                    : modelData.kind === "playlist" && modelData.oid ? () => Roon.playHome("playlist", modelData.oid) : null
            }
        }

        // --- Listen Later (Roon's Home card; Settings: "Show Listen Later on Home") -------------
        Column {
            id: llCard
            visible: Roon.listenLaterOnHome
            width: parent.width
            spacing: Style.spacingM
            readonly property var rows: Roon.list("listenlater")
            // Pending rows come first; played ones carry `played` (Roon's playedline splits them).
            property int pending: 0
            function count() { let n = 0; for (let i = 0; i < rows.count; i++) if (!rows.get(i).played) n++; pending = n; }
            Connections { target: llCard.rows; function onCountChanged() { llCard.count(); } function onDataChanged() { llCard.count(); } }
            readonly property bool wanted: Roon.listenLaterOnHome
            onWantedChanged: if (wanted) Roon.loadList("listenlater")
            Component.onCompleted: { if (Roon.listenLaterOnHome) Roon.loadList("listenlater"); count(); }
            Heading { text: "Listen Later"; LoomButton { visible: llCard.pending > 0; variant: "tonal"; text: "View all"; buttonHeight: Style.buttonHeightXS; onClicked: root.navigateTo("listenlater") } }
            // Empty: "Your musical to do list"; nothing unplayed left: "You're all caught up".
            Rectangle {
                visible: llCard.pending === 0
                width: parent.width
                height: llEmpty.height + Style.spacingXL * 2
                radius: Style.cornerRadiusXL
                color: Style.hostChipSurface
                Column {
                    id: llEmpty
                    anchors.centerIn: parent
                    width: parent.width - Style.spacingXL * 2
                    spacing: Style.spacingXS
                    LineText { anchors.horizontalCenter: parent.horizontalCenter; text: llCard.rows.count === 0 ? "Your musical to do list" : "You're all caught up"; font.family: Style.displayFontFamily; font.pixelSize: Style.fontSizeXXLarge; renderType: Text.QtRendering }
                    Row {
                        visible: llCard.rows.count === 0
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Style.spacingXS
                        LineText { text: "Click the "; color: Style.onSurfaceVariant }
                        DIcon { name: "schedule"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                        LineText { text: " button on any album, artist or track to add it to your Listen Later"; color: Style.onSurfaceVariant; width: Math.min(implicitWidth, llEmpty.width - 120); wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                    LineText { visible: llCard.rows.count > 0; anchors.horizontalCenter: parent.horizontalCenter; text: "Go find more stuff to add to Listen Later"; color: Style.onSurfaceVariant }
                }
            }
            Carousel {
                visible: llCard.pending > 0
                width: parent.width
                itemWidth: 184
                itemHeight: 184 + 72
                model: llCard.rows
                delegate: Item {
                    required property string title
                    required property string subtitle
                    required property string image
                    required property string key
                    required property string kind
                    required property string oid
                    required property var model
                    width: model.played ? 0 : 184; height: 184 + 72
                    visible: !model.played
                    AlbumCell { width: 184; imageKey: image; title: parent.title; subtitle: parent.subtitle; circle: kind === "artist"; menuKind: oid && ["album", "track", "artist"].indexOf(kind) >= 0 ? kind : ""; menuOid: oid; menuHint: ({ title: parent.title, subtitle: parent.subtitle, image: image, albumKey: key }); onClicked: kind === "album" ? root.openAlbum(key) : kind === "artist" ? root.openArtist(key) : null; playable: kind === "album"; onPlayClicked: Roon.playAlbum(key, "now") }
                }
            }
        }

        // --- Daily Picks: a box per day you page through (DailyPicksBox templates) ------------------
        Rectangle {
            id: picks
            readonly property var boxes: root.h.dailyPicksBoxes || []
            readonly property var box: boxes.length ? boxes[Math.min(root.pick, boxes.length - 1)] : null
            readonly property bool performerBox: !!box && (box.itemType === "performer" || (box.performers || []).length > 0 && (box.displayAlbums || []).length === 0)
            readonly property var seed: box ? (box.seedAlbum || box.seedPerformer || null) : null
            // Roon's reason lines ("Because you recently played", "Because you played", "Because you added"; which
            // Core reason picks which is inferred) or the new release line.
            readonly property string reasonLine: !box ? "" : box.releaseLine ? box.releaseLine
                : (box.reason === "recent" ? "Because you recently played " : box.reason === "added" || box.reason === "library" ? "Because you added " : "Because you played ") + (seed ? seed.title || seed.name || "" : "")
            readonly property var cells: !box ? [] : performerBox ? (box.performers || []).slice(0, 6) : (box.displayAlbums || box.albums || []).slice(0, 6)
            visible: boxes.length > 0
            width: parent.width
            height: picksCol.height + Style.spacingXL * 2
            radius: Style.cornerRadiusXL
            color: Style.primaryContainer
            clip: true
            Column {
                id: picksCol
                x: Style.spacingXL; y: Style.spacingXL
                width: parent.width - Style.spacingXL * 2
                spacing: Style.spacingM
                Item {
                    width: parent.width
                    height: picksHead.height
                    Column {
                        id: picksHead
                        width: parent.width - picksNav.width - Style.spacingM
                        spacing: Style.spacingXS
                        LineText { text: picks.box ? Qt.formatDate(new Date(picks.box.date), "MMMM d") : ""; font.weight: Style.fontWeightMedium; color: Style.onPrimaryContainer }
                        LineText { text: "Daily Picks"; font.family: Style.displayFontFamily; font.pixelSize: Style.fontSizeDisplay; renderType: Text.QtRendering; color: Style.onPrimaryContainer }
                        LineText { width: parent.width; text: picks.reasonLine; color: Style.onPrimaryContainer; opacity: 0.85; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                    Row {
                        id: picksNav
                        anchors.right: parent.right
                        spacing: Style.spacingS
                        LoomButton { variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "View all"; visible: !picks.performerBox; onClicked: root.openPage("dailypicks", { id: picks.box.id }) }
                        LoomIconButton { iconName: "chevron_left"; variant: "tonal"; enabled: root.pick > 0; onClicked: root.pick-- }
                        LoomIconButton { iconName: "chevron_right"; variant: "tonal"; enabled: root.pick < picks.boxes.length - 1; onClicked: root.pick++ }
                    }
                }
                ListView {
                    width: parent.width
                    height: 184 + 72
                    orientation: ListView.Horizontal
                    spacing: Style.spacingL
                    // Runs to the card's own edge, which clips it.
                    displayMarginBeginning: Style.spacingXL
                    displayMarginEnd: Style.spacingXL
                    boundsBehavior: Flickable.StopAtBounds
                    model: picks.cells
                    delegate: CoverCard {
                        required property var modelData
                        row: Object.assign({ kind: picks.performerBox ? "artist" : "album" }, modelData)
                        round: picks.performerBox
                        onAccent: true
                        onActivated: picks.performerBox ? root.openArtist(modelData.key) : root.openAlbum(modelData.key)
                        play: picks.performerBox ? null : () => Roon.playAlbum(modelData.key, "now")
                    }
                }
            }
        }

        // --- New releases for you -------------------------------------------------------------
        Carousel {
            id: newRel
            width: parent.width
            visible: (root.h.newAlbums || []).length + (root.h.newSingles || []).length > 0
            title: "New releases for you"
            itemWidth: 360
            itemHeight: 168
            // Roon's "Sort by" Relevance / Newest (client-side order).
            function dateOf(r) { const t = Date.parse(r.date || ""); return isNaN(t) ? 0 : t; }
            readonly property var list: {
                const l = (root.singles ? (root.h.newSingles || []) : (root.h.newAlbums || [])).slice();
                if (homeStore.newReleasesSort === "newest") l.sort((a, b) => dateOf(b) - dateOf(a));
                return l;
            }
            headerExtra: Row {
                spacing: Style.spacingS
                ConnectedButtonGroup {
                    buttonHeight: Style.buttonHeightXS
                    value: root.singles ? "singles" : "albums"
                    options: [{ text: "Albums", value: "albums" }, { text: "Singles", value: "singles" }]
                    onSelected: v => root.singles = v === "singles"
                }
                LineText { anchors.verticalCenter: parent.verticalCenter; text: "SORT BY"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant; leftPadding: Style.spacingS }
                LoomButton {
                    id: sortBtn
                    variant: "text"
                    buttonHeight: Style.buttonHeightXS
                    text: homeStore.newReleasesSort === "newest" ? "Newest" : "Relevance"
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    onClicked: sortMenu.open()
                    ActionMenu {
                        id: sortMenu
                        y: sortBtn.height
                        items: [{ text: "Relevance", action: "relevance", checked: homeStore.newReleasesSort === "relevance" }, { text: "Newest", action: "newest", checked: homeStore.newReleasesSort === "newest" }]
                        onTriggered: a => homeStore.newReleasesSort = a
                    }
                }
            }
            showMore: true
            onMoreClicked: root.openMore("New releases for you", newRel.list)
            model: newRel.list
            delegate: Rectangle {
                id: nr
                required property var modelData
                width: 360
                height: 168
                radius: Style.cornerRadiusL
                color: Style.hostChipSurface
                CoverArt {
                    id: nrCover
                    anchors.right: parent.right
                    anchors.rightMargin: Style.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    width: 128; height: 128
                    imageKey: nr.modelData.image || ""
                    radius: Style.cornerRadiusM
                }
                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: Style.spacingL
                    anchors.right: nrCover.left
                    anchors.rightMargin: Style.spacingL
                    anchors.top: nrCover.top
                    spacing: 2
                    LineText { width: parent.width; text: nr.modelData.artist || ""; font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text); font.pixelSize: Style.fontSizeXLarge; renderType: Text.QtRendering }
                    LineText { width: parent.width; text: nr.modelData.title || ""; font.pixelSize: Style.fontSizeLarge }
                    LineText { width: parent.width; text: nr.modelData.date || ""; color: Style.onSurfaceVariant }
                    LineText { width: parent.width; visible: !!nr.modelData.review; text: nr.modelData.review || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; wrapMode: Text.WordWrap; maximumLineCount: 2 }
                }
                StateLayer { id: nra; cornerRadius: nr.radius; anchors.fill: parent; onClicked: { if (!nrCtx.consumeClick()) root.openAlbum(nr.modelData.key); } }
                // Right-click / long-press: the album menu with Roon's "Dismiss from this list".
                ContextTap {
                    id: nrCtx
                    onRequested: (x, y) => Ui.contextMenu("album", nr.modelData.oid || "", nr, x, y, { title: nr.modelData.title || "", subtitle: nr.modelData.artist || "", image: nr.modelData.image || "", albumKey: nr.modelData.key || "", dismissList: "NewReleasesForYou" })
                }
            }
        }
        // Roon's empty line for the active tab.
        Column {
            visible: newRel.visible && newRel.list.length === 0
            width: parent.width
            topPadding: -Style.spacingXL
            LineText { text: root.singles ? "No newly released singles for you" : "No newly released albums for you"; font.pixelSize: Style.fontSizeLarge }
            LineText { text: root.singles ? "Try switching to album releases" : "Try switching to single releases"; color: Style.onSurfaceVariant }
        }

        // --- Daily Mixes ---------------------------------------------------------------------
        Carousel {
            width: parent.width
            visible: (root.h.mixes || []).length > 0
            title: "Your Daily Mixes"
            itemWidth: 360
            itemHeight: 220
            model: root.h.mixes || []
            delegate: Item {
                id: mix
                required property var modelData
                width: 360
                height: 220
                CoverArt { anchors.fill: parent; imageKey: mix.modelData.image || ""; requestSize: 720; radius: Style.cornerRadiusXL; placeholderIcon: "queue_music" }
                // Roon opens the mix's page (component_mix_details) on a tap.
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Window.window.openMix(mix.modelData.oid || "") }
                // A dark scrim tinted with the accent under the text, in both themes, so white
                // text reads on any cover (a primary-coloured scrim went pale in dark mode).
                Rectangle {
                    id: mixScrim
                    anchors.fill: parent
                    radius: Style.cornerRadiusXL
                    readonly property color ink: Qt.tint("#000000", Style.withAlpha(Style.primary, 0.25))
                    gradient: Gradient {
                        GradientStop { position: 0.15; color: "transparent" }
                        GradientStop { position: 0.55; color: Style.withAlpha(mixScrim.ink, 0.45) }
                        GradientStop { position: 1.0; color: Style.withAlpha(mixScrim.ink, 0.85) }
                    }
                }
                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Style.spacingL
                    LineText { text: "Daily mix"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.withAlpha("#ffffff", 0.85) }
                    LineText { width: parent.width; text: mix.modelData.title; font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text); font.pixelSize: Style.fontSizeXXLarge; renderType: Text.QtRendering; color: "#ffffff" }
                    LineText {
                        width: parent.width
                        height: mixLine.height * 2
                        verticalAlignment: Text.AlignTop
                        text: mix.modelData.subtitle
                        color: Style.withAlpha("#ffffff", 0.9)
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        lineHeightMode: Text.FixedHeight
                        lineHeight: mixLine.height
                        FontMetrics { id: mixLine; font.family: Style.fontFamily; font.pixelSize: Style.fontSizeMedium }
                    }
                }
                ContextTap {
                    onRequested: (x, y) => Ui.contextMenu("mix", mix.modelData.oid || "", mix, x, y, { title: mix.modelData.title || "", subtitle: mix.modelData.subtitle || "", image: mix.modelData.image || "" })
                }
                LoomIconButton {
                    id: mixMore
                    anchors.right: mixPlay.left
                    anchors.top: parent.top
                    anchors.topMargin: Style.spacingL
                    anchors.rightMargin: Style.spacingXS
                    z: 1001
                    iconName: "more_horiz"
                    variant: "tonal"
                    tooltipText: "More"
                    onClicked: Ui.contextMenu("mix", mix.modelData.oid || "", mixMore, 0, mixMore.height, { title: mix.modelData.title || "", subtitle: mix.modelData.subtitle || "", image: mix.modelData.image || "" })
                }
                LoomIconButton {
                    id: mixPlay
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Style.spacingL
                    iconName: "play_arrow"
                    variant: "filled"
                    tooltipText: "Play " + mix.modelData.title
                    onClicked: Roon.playHome("mix", mix.modelData.oid)
                }
            }
        }

        // --- Playlists by Roon ---------------------------------------------------------------
        Carousel {
            width: parent.width
            visible: (root.h.roonPlaylists || []).length > 0
            title: "Playlists by Roon"
            itemWidth: 184
            itemHeight: 184 + 72
            showMore: true
            onMoreClicked: root.openMore("Playlists by Roon", root.h.roonPlaylists || [])
            model: root.h.roonPlaylists || []
            delegate: CoverCard {
                required property var modelData
                row: modelData
                menuAs: "playlist"
                onActivated: root.openPlaylist(modelData.oid)
                play: modelData.oid ? () => Roon.playHome("playlist", modelData.oid) : null
            }
        }

        // --- Recent listening: total, weekly bars, daily dots (a click opens the details) ------
        Rectangle {
            id: listenCard
            readonly property var l: root.h.listening || null
            readonly property var weeks: l ? (l.weeks || []) : []
            // Day index of a week's first day (oldest first, as ProfileListening counts).
            function firstDay(w) { let n = 0; for (let i = 0; i < w; i++) n += (weeks[i].days || []).length; return n; }
            readonly property int dayCount: firstDay(weeks.length)
            visible: !!l
            width: parent.width
            height: listenFlow.height + Style.spacingXL * 2
            radius: Style.cornerRadiusXL
            color: Style.hostChipSurface
            Flow {
                id: listenFlow
                x: Style.spacingXL
                y: Style.spacingXL
                width: parent.width - Style.spacingXL * 2
                spacing: (Style.spacingXL + Style.spacingS)
                Column {
                    width: 240
                    LineText { text: "Recent listening"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                    LineText {
                        text: root.hm(listenCard.l ? listenCard.l.total : 0)
                        font.family: Style.displayFontFamily
                        font.pixelSize: Style.fontSizeDisplay
                        renderType: Text.QtRendering
                        color: Style.primary
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: details.get().show(0, listenCard.dayCount - 1) }
                    }
                    LineText { text: "Time listened last 4 weeks"; color: Style.onSurfaceVariant }
                }
                Column {
                    width: Ui.compact ? listenFlow.width : listenFlow.width - 240 - (Style.spacingXL + Style.spacingS)
                    spacing: Style.spacingS
                    LineText { text: "Last 4 weeks"; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant }
                    Row {
                        x: parent.width - 7 * 28
                        Repeater {
                            model: [["M", "Monday"], ["T", "Tuesday"], ["W", "Wednesday"], ["T", "Thursday"], ["F", "Friday"], ["S", "Saturday"], ["S", "Sunday"]]
                            delegate: LineText { required property var modelData; width: 28; horizontalAlignment: Text.AlignHCenter; text: modelData[0]; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall; Accessible.name: modelData[0] + " (" + modelData[1] + ")" }
                        }
                    }
                    Repeater {
                        model: listenCard.weeks
                        delegate: Item {
                            id: wk
                            required property var modelData
                            required property int index
                            readonly property int startDay: listenCard.firstDay(index)
                            // Roon's four bars: this week, last week, two weeks ago, older.
                            readonly property string weekName: ["Older", "Two weeks ago", "Last week", "This week"][Math.max(0, 4 - listenCard.weeks.length + index)] || ""
                            width: parent.width
                            height: 28
                            Rectangle {
                                id: bar
                                anchors.verticalCenter: parent.verticalCenter
                                height: 12
                                radius: 6
                                width: Math.max(12, (parent.width - 7 * 28 - 80) * wk.modelData.minutes / Math.max(1, root.h.listening.maxWeek))
                                color: barArea.containsMouse ? Style.tertiary : Style.primary
                                MouseArea {
                                    id: barArea
                                    anchors.fill: parent; anchors.margins: -6
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: details.get().show(wk.startDay, wk.startDay + (wk.modelData.days || []).length - 1)
                                }
                                Loader { active: barArea.containsMouse; sourceComponent: Item { LoomTooltip { target: bar; text: wk.weekName + ": " + root.hm(wk.modelData.minutes) } } }
                            }
                            LineText { anchors.left: bar.right; anchors.leftMargin: Style.spacingS; anchors.verticalCenter: parent.verticalCenter; text: root.hm(wk.modelData.minutes); color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                            Row {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                Repeater {
                                    model: wk.modelData.days
                                    delegate: Item {
                                        id: day
                                        required property int modelData
                                        required property int index
                                        width: 28; height: 28
                                        // Roon's calendar_dot_empty / small / medium / large by share of the busiest day.
                                        readonly property real f: modelData / Math.max(1, root.h.listening.maxDay)
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: day.modelData <= 0 ? 4 : day.f < 0.34 ? 8 : day.f < 0.67 ? 14 : 20
                                            height: width
                                            radius: width / 2
                                            color: day.modelData > 0 ? (dayArea.containsMouse ? Style.tertiary : Style.primary) : Style.outlineVariant
                                        }
                                        MouseArea {
                                            id: dayArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: day.modelData > 0
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: details.get().show(wk.startDay + day.index, wk.startDay + day.index)
                                        }
                                        Loader { active: dayArea.containsMouse; sourceComponent: Item { LoomTooltip { target: day; text: root.hm(day.modelData) } } }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // --- What you've been listening to ---------------------------------------------------
        Column {
            id: statsSection
            readonly property var s: root.h.stats7 || null
            readonly property var periodNames: ({ week: "Last week", month: "Last month", year: "Last year", alltime: "All time" })
            property string pending: ""
            readonly property string period: pending || (s ? s.period : "")
            onSChanged: pending = ""
            // Roon draws no stats cards for an empty profile.
            visible: !!s && !s.isProfileEmpty
            width: parent.width
            spacing: Style.spacingM
            Heading {
                text: "What you've been listening to"
                LoomButton {
                    id: periodButton
                    variant: "tonal"
                    text: statsSection.periodNames[statsSection.period] || "Last week"
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    buttonHeight: Style.buttonHeightXS
                    onClicked: {
                        const p = periodButton.mapToItem(root.contentItem, 0, periodButton.height + Style.spacingXS);
                        periodMenu.x = Math.min(p.x, root.width - periodMenu.width - Style.spacingS);
                        periodMenu.y = p.y;
                        periodMenu.open();
                    }
                }
            }
            ActionMenu {
                id: periodMenu
                parent: root.contentItem
                items: (statsSection.s ? statsSection.s.periods : []).map(k => ({ text: statsSection.periodNames[k] || k, icon: k === statsSection.period ? "check" : "", action: k }))
                onTriggered: action => {
                    if (action === statsSection.period)
                        return;
                    statsSection.pending = action;
                    Roon.setHomeStatsPeriod(action);
                }
            }
            Flow {
                width: parent.width
                spacing: Style.spacingM
                readonly property real cardWidth: Ui.compact ? width : (width - Style.spacingM * 2) / 3
                // Genres: Roon's donut with the "Other" slice, in a graph palette of distinct hues.
                Rectangle {
                    id: genreCard
                    width: parent.cardWidth
                    height: 360
                    radius: Style.cornerRadiusL
                    color: Style.hostChipSurface
                    readonly property var genres: root.h.stats7 ? (root.h.stats7.genresDonut || root.h.stats7.genres || []) : []
                    // Distinct hues for the slices (Roon's graph palette is a set of separate colours): the accent turned round the colour wheel.
                    readonly property var colors: [0, 0.16, 0.33, 0.5, 0.66, 0.83].map(d => Qt.hsla((Style.primary.hslHue + d) % 1, Math.max(0.45, Style.primary.hslSaturation), Style.isLightMode ? 0.45 : 0.65, 1))
                    LineText { id: genreTitle; x: Style.spacingL; y: Style.spacingL; text: "Genres"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                    LoomButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Style.spacingM; variant: "text"; buttonHeight: Style.buttonHeightXS; text: "More"; onClicked: statsMore.get().openFor("genres") }
                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: genreTitle.y + genreTitle.height + (parent.height - genreTitle.y - genreTitle.height - height) / 2
                        width: parent.width - Style.spacingL * 2
                        spacing: Style.spacingL
                        Canvas {
                            id: donut
                            readonly property var genres: genreCard.genres
                            readonly property var colors: genreCard.colors
                            width: 180; height: 180
                            anchors.horizontalCenter: parent.horizontalCenter
                            onGenresChanged: requestPaint()
                            onColorsChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d");
                                ctx.reset();
                                const total = genres.reduce((a, g) => a + g.minutes, 0) || 1;
                                const gap = genres.length > 1 ? 0.03 : 0;
                                let a0 = -Math.PI / 2;
                                ctx.lineWidth = 28;
                                for (let i = 0; i < genres.length; i++) {
                                    const a1 = a0 + 2 * Math.PI * genres[i].minutes / total;
                                    if (a1 - a0 > gap) {
                                        ctx.beginPath();
                                        ctx.strokeStyle = colors[i % colors.length];
                                        ctx.arc(90, 90, 70, a0 + gap / 2, a1 - gap / 2);
                                        ctx.stroke();
                                    }
                                    a0 = a1;
                                }
                            }
                        }
                        // Legend: each genre opens its page, "Other" the top genres dialog.
                        Grid {
                            anchors.horizontalCenter: parent.horizontalCenter
                            columns: 2
                            columnSpacing: Style.spacingL
                            rowSpacing: Style.spacingXS
                            Repeater {
                                model: genreCard.genres
                                delegate: Row {
                                    id: leg
                                    required property var modelData
                                    required property int index
                                    spacing: Style.spacingS
                                    Rectangle { width: 10; height: 10; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: genreCard.colors[leg.index % genreCard.colors.length] }
                                    LinkText {
                                        width: Math.min(implicitWidth, (genreCard.width - Style.spacingL * 3) / 2 - 18)
                                        text: leg.modelData.isOther ? "Other" : leg.modelData.title
                                        font.pixelSize: Style.fontSizeSmall
                                        color: Style.onSurfaceVariant
                                        onActivated: leg.modelData.isOther ? statsMore.get().openFor("genres") : root.openGenre(leg.modelData.title)
                                    }
                                }
                            }
                        }
                    }
                }
                // Top artists / top releases with time bars.
                Repeater {
                    model: [
                        { title: "Your top artists", rows: root.h.stats7 ? root.h.stats7.artists : [], max: root.h.stats7 ? root.h.stats7.maxArtist : 1, round: true },
                        { title: "Your top releases", rows: root.h.stats7 ? root.h.stats7.albums : [], max: root.h.stats7 ? root.h.stats7.maxAlbum : 1, round: false }
                    ]
                    delegate: Rectangle {
                        id: topCard
                        required property var modelData
                        width: genreCard.parent.cardWidth
                        height: 360
                        radius: Style.cornerRadiusL
                        color: Style.hostChipSurface
                        LoomButton {
                            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Style.spacingM
                            variant: "text"; buttonHeight: Style.buttonHeightXS; text: "More"
                            onClicked: statsMore.get().openFor(topCard.modelData.round ? "artists" : "albums")
                        }
                        Column {
                            x: Style.spacingL; y: Style.spacingL
                            width: parent.width - Style.spacingL * 2
                            spacing: Style.spacingM
                            LineText { text: topCard.modelData.title; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                            Repeater {
                                model: topCard.modelData.rows
                                delegate: Item {
                                    id: tr
                                    required property var modelData
                                    width: parent.width
                                    height: 64
                                    CoverArt { id: tc; width: 56; height: 56; anchors.verticalCenter: parent.verticalCenter; imageKey: tr.modelData.image || ""; circle: topCard.modelData.round; radius: Style.cornerRadiusS; placeholderText: topCard.modelData.round ? Ui.initials(tr.modelData.title) : ""; requestSize: 112 }
                                    Column {
                                        anchors.left: tc.right
                                        anchors.leftMargin: Style.spacingM
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 2
                                        Item {
                                            width: parent.width; height: Math.max(nameT.height, timeT.height)
                                            LineText { id: nameT; width: parent.width - timeT.width - Style.spacingS; text: tr.modelData.title || ""; font.weight: Style.fontWeightMedium }
                                            LineText { id: timeT; anchors.right: parent.right; text: root.hm(tr.modelData.minutes); font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                                        }
                                        // Releases: artist, format line ("FLAC 44/16") and the in-library mark.
                                        Row {
                                            visible: !topCard.modelData.round
                                            width: parent.width
                                            spacing: Style.spacingXS
                                            DIcon { visible: !!tr.modelData.inLibrary; name: "library_music"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                                            LineText { width: parent.width - (tr.modelData.inLibrary ? Style.iconSizeSmall + Style.spacingXS : 0); text: [tr.modelData.artist || "", tr.modelData.formatLine || ""].filter(x => x).join(" · "); font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                                        }
                                        Rectangle {
                                            width: parent.width; height: 6; radius: 3; color: Style.secondaryContainer
                                            Rectangle { width: parent.width * tr.modelData.minutes / Math.max(1, topCard.modelData.max); height: parent.height; radius: 3; color: Style.primary }
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: { if (!trCtx.consumeClick()) topCard.modelData.round ? root.openArtist(tr.modelData.key) : root.openAlbum(tr.modelData.key); }
                                    }
                                    ContextTap {
                                        id: trCtx
                                        onRequested: (x, y) => { if (tr.modelData.oid) Ui.contextMenu(topCard.modelData.round ? "artist" : "album", String(tr.modelData.oid), tr, x, y, { title: tr.modelData.title || "", subtitle: tr.modelData.artist || "", image: tr.modelData.image || "", albumKey: tr.modelData.key || "", round: topCard.modelData.round }); }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // --- Radio: Recent / Local (Roon's radio card) ---------------------------------------------
        Column {
            id: radioCard
            readonly property var r: root.h.radio || ({ local: root.h.stations || [], recent: [] })
            property string tab: ""
            readonly property string shownTab: tab !== "" ? tab : (r.tab || ((r.recent || []).length ? "Recent" : "Local"))
            readonly property var rows: shownTab === "Recent" ? (r.recent || []) : (r.local || [])
            visible: (r.recent || []).length + (r.local || []).length > 0
            width: parent.width
            spacing: Style.spacingM
            Heading {
                text: radioCard.shownTab === "Recent" ? (radioCard.r.recentHeading || "Recently played stations") : (radioCard.r.localHeading || "Popular local stations")
                ConnectedButtonGroup {
                    buttonHeight: Style.buttonHeightXS
                    value: radioCard.shownTab
                    options: [{ text: "Recent", value: "Recent" }, { text: "Local", value: "Local" }]
                    onSelected: v => radioCard.tab = v
                }
            }
            Flow {
                width: parent.width
                spacing: Style.spacingM
                Repeater {
                    model: radioCard.rows
                    delegate: ListRow {
                        required property var modelData
                        width: Ui.compact ? col.width : 320
                        height: 88
                        first: true
                        last: true
                        onClicked: Roon.activateRow(modelData)
                        menuKind: modelData.oid ? "station" : ""
                        menuOid: modelData.oid || ""
                        menuHint: ({ title: modelData.title || "", subtitle: modelData.subtitle || "", image: modelData.image || "", key: modelData.key || "" })
                        CoverArt { id: sc; width: 64; height: 64; anchors.verticalCenter: parent.verticalCenter; imageKey: modelData.image || ""; radius: Style.cornerRadiusM; placeholderIcon: "radio"; requestSize: 128 }
                        Column {
                            anchors.left: sc.right; anchors.leftMargin: Style.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            LineText { width: parent.width; text: modelData.title; font.weight: Style.fontWeightMedium }
                            LineText { width: parent.width; text: modelData.subtitle || ""; color: Style.onSurfaceVariant }
                        }
                    }
                }
            }
        }

        // --- Your recent artists -------------------------------------------------------------
        Carousel {
            width: parent.width
            visible: (root.h.recentArtists || []).length > 0
            title: "Your recent artists"
            itemWidth: 184
            itemHeight: 184 + 48
            showMore: true
            onMoreClicked: root.openMore("Your recent artists", (root.h.recentArtists || []).map(a => Object.assign({ kind: "artist" }, a)))
            model: root.h.recentArtists || []
            delegate: CoverCard {
                required property var modelData
                row: modelData
                round: true
                menuAs: "artist"
                onActivated: root.openArtist(modelData.key)
            }
        }

        // --- Genres for you: photo tiles (the first wide) -------------------------------------
        Column {
            readonly property var genres: root.h.genresForYou || []
            visible: genres.length > 0
            width: parent.width
            spacing: Style.spacingM
            Heading { text: "Genres for you" }
            Flow {
                id: gfy
                width: parent.width
                spacing: Style.spacingM
                readonly property real unit: Ui.compact ? (width - spacing) / 2 : (width - spacing * 3) / 4
                Repeater {
                    model: parent.parent.genres
                    delegate: Item {
                        id: gt
                        required property var modelData
                        required property int index
                        width: index === 0 ? Math.min(gfy.width, gfy.unit * 2 + gfy.spacing) : gfy.unit
                        height: index === 0 ? width * 7 / 16 : gfy.unit
                        CoverArt { anchors.fill: parent; imageKey: gt.modelData.image || ""; radius: Style.cornerRadiusXL; placeholderIcon: "category"; requestSize: 600 }
                        Rectangle {
                            anchors.fill: parent
                            radius: Style.cornerRadiusXL
                            gradient: Gradient {
                                GradientStop { position: 0.4; color: "transparent" }
                                GradientStop { position: 1.0; color: Style.withAlpha("#000000", 0.6) }
                            }
                        }
                        LineText {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Style.spacingL
                            text: gt.modelData.name || gt.modelData.title || ""
                            color: "#ffffff"
                            font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text)
                            font.pixelSize: gt.index === 0 ? Style.fontSizeDisplay : Style.fontSizeXXLarge
                            renderType: Text.QtRendering
                        }
                        StateLayer { id: gtArea; stateColor: "#ffffff"; cornerRadius: Style.cornerRadiusXL; anchors.fill: parent; onClicked: { if (!gtCtx.consumeClick()) root.openGenre(gt.modelData.name || gt.modelData.title); } }
                        ContextTap { id: gtCtx; onRequested: (x, y) => { if (gt.modelData.oid) Ui.contextMenu("genre", String(gt.modelData.oid), gt, x, y, { title: gt.modelData.name || "", play: false }); } }
                    }
                }
            }
        }

        // --- Recommended artists ("If you like ...") ------------------------------------------
        Carousel {
            width: parent.width
            visible: (root.h.recommendedArtists || []).length > 0
            title: "Recommended artists"
            itemWidth: 184
            itemHeight: 184 + 72
            showMore: true
            onMoreClicked: root.openMore("Recommended artists", (root.h.recommendedArtists || []).map(a => Object.assign({ kind: "artist" }, a)))
            model: root.h.recommendedArtists || []
            delegate: CoverCard {
                required property var modelData
                row: modelData
                round: true
                menuAs: "artist"
                onActivated: root.openArtist(modelData.key)
            }
        }

        // --- Featured: covered performer ("Performing the music of") and collaboration ------------
        Repeater {
            model: root.h.featured || []
            delegate: Rectangle {
                id: feat
                required property var modelData
                required property int index
                width: col.width
                height: Math.max(featLeft.height, featRight.height) + Style.spacingXL * 2
                radius: Style.cornerRadiusXL
                color: index % 2 === 0 ? Style.tertiaryContainer : Style.secondaryContainer
                readonly property color ink: index % 2 === 0 ? Style.onTertiaryContainer : Style.onSecondaryContainer
                clip: true
                Flow {
                    x: Style.spacingXL; y: Style.spacingXL
                    width: parent.width - Style.spacingXL * 2
                    spacing: Style.spacingXL
                    Column {
                        id: featLeft
                        width: Ui.compact ? parent.width : parent.width * 0.42
                        spacing: Style.spacingS
                        // Roon's card header: "Performing the music of" (covered) or the all-caps "Collaborators".
                        LineText { text: feat.modelData.kind === "collaboration" ? String(feat.modelData.label || "").toUpperCase() : feat.modelData.label || ""; font.weight: Style.fontWeightMedium; color: feat.ink; font.letterSpacing: feat.modelData.kind === "collaboration" ? 1 : 0 }
                        LinkText {
                            width: parent.width
                            text: feat.modelData.title || ""
                            font.family: Ui.displayFamily(text)
                            font.weight: Ui.displayWeight(text)
                            font.pixelSize: Style.fontSizeDisplay
                            renderType: Text.QtRendering
                            wrapMode: Text.WordWrap
                            color: feat.ink
                            linkEnabled: feat.modelData.kind === "covered"
                            onActivated: root.openArtist(feat.modelData.key)
                        }
                        LoomButton {
                            variant: "filled"
                            iconName: "play_arrow"
                            text: "Play tracks"
                            enabled: (feat.modelData.tracks || []).length > 0
                            onClicked: Roon.playHome("tracks", feat.modelData.tracks.join(","))
                        }
                        // The card's tracks as rows: Roon's "view all tracks" page (home.featured[].trackRows).
                        LoomButton {
                            variant: "text"
                            iconName: "queue_music"
                            text: "View all tracks"
                            visible: (feat.modelData.trackRows || []).length > 0
                            onClicked: root.openMore(feat.modelData.label || feat.modelData.title || "Tracks", feat.modelData.trackRows.map(r => Object.assign({ kind: "track", detail: r.album || "", subtitle: r.artist || "" }, r)))
                        }
                    }
                    Row {
                        id: featRight
                        spacing: Style.spacingL
                        Repeater {
                            model: feat.modelData.people || []
                            delegate: Item {
                                id: who
                                required property var modelData
                                width: 140
                                height: whoCol.height
                                Column {
                                    id: whoCol
                                    width: 140
                                    spacing: Style.spacingXS
                                    CoverArt { width: 140; height: 140; imageKey: who.modelData.image || ""; circle: feat.modelData.kind === "collaboration"; radius: Style.cornerRadiusL; placeholderText: Ui.initials(who.modelData.title || who.modelData.name); requestSize: 280 }
                                    LinkText { width: 140; text: who.modelData.title || who.modelData.name || ""; font.weight: Style.fontWeightMedium; color: feat.ink; onActivated: { if (!whoCtx.consumeClick()) root.openArtist(who.modelData.key); } }
                                    LineText { width: 140; visible: !!who.modelData.subtitle; text: who.modelData.subtitle || ""; color: feat.ink; opacity: 0.8; font.pixelSize: Style.fontSizeSmall }
                                }
                                ContextTap {
                                    id: whoCtx
                                    onRequested: (x, y) => { if (who.modelData.oid) Ui.contextMenu("artist", String(who.modelData.oid), who, x, y, { title: who.modelData.title || who.modelData.name || "", image: who.modelData.image || "", round: true }); }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    // Roon's MORE on the listening stats: the full top lists, each with its own period.
    Lazy {
        id: statsMore
        StatsMoreDialog {
            onOpenAlbum: key => root.openAlbum(key)
            onOpenArtist: key => root.openArtist(key)
            onOpenGenre: name => root.openGenre(name)
        }
    }
    // A span of the calendar: Roon's listening details.get().
    Lazy {
        id: details
        ListeningDetailsDialog {
            onOpenAlbum: key => root.openAlbum(key)
            onOpenArtist: key => root.openArtist(key)
            onOpenGenre: name => root.openGenre(name)
        }
    }
    // Screenshot hook: the details of the last week.
    function shotDetails() { const w = listenCard.weeks.length; if (w) details.get().show(listenCard.firstDay(w - 1), listenCard.dayCount - 1); }
}
