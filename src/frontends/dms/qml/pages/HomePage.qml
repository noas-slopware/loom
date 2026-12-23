import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import QtCore
import Loom

// Home. Roon's sections, in Roon's order (component_home, home.broo:1497): greeting and library
// tiles, the Discover tile, Qobuz / TIDAL Playlists, Recent activity (Played / Added), Listen Later,
// Daily Picks, New releases for you (Albums / Singles), Daily Mixes, Playlists by Roon, Recent
// listening, What you've been listening to, Radio (Recent / Local), Your recent artists, Genres
// for you, Recommended artists and the featured cards. Laid out with DMS / M3 Expressive parts,
// not Roon's look.
Flickable {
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
    readonly property real margin: Ui.spacingXL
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

    function openStatsMore(kind) { statsMore.openFor(kind); }
    Component.onCompleted: Roon.loadHome()
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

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
        StyledText { id: label; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium }
        Row { id: right; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; spacing: Ui.spacingS }
    }
    // A cover with title lines below; click opens it.
    component CoverCard: Item {
        id: card
        property var row: ({})
        property bool round: false
        property var play: null
        property string menuAs: ""
        property var extraHint: ({})
        signal activated
        width: 184
        height: 184 + 72
        AlbumCell {
            width: parent.width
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
        spacing: Ui.spacingXXL

        // --- Loom ARC: go on with what played elsewhere
        ArcContinueCard { width: parent.width }

        // --- Greeting + library tiles ----------------------------------------------------
        Column {
            width: parent.width
            spacing: Ui.spacingM   // the greeting's line box is tall: 12 here reads as the 24 under every other page title
            topPadding: Ui.spacingM
            StyledText {
                text: root.h.greeting || "Home"
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.fontSizeDisplayLarge
                renderType: Text.QtRendering
            }
            Grid {
                id: statGrid
                width: parent.width
                columns: col.width < 680 ? 2 : 4
                columnSpacing: Ui.spacingM
                rowSpacing: Ui.spacingM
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
                        width: (col.width - Ui.spacingM * (statGrid.columns - 1)) / statGrid.columns
                        height: 96
                        radius: Theme.radius("l")
                        color: Theme.surfaceContainerLow
                        StateLayer { radius: tile.radius; hovered: ta.containsMouse; pressed: ta.pressed }
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: Ui.spacingL
                            spacing: Ui.spacingM
                            Rectangle {
                                width: 48; height: 48; radius: 24
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.secondaryContainer
                                DIcon { anchors.centerIn: parent; name: tile.modelData.icon; color: Theme.onSecondaryContainer }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                StyledText { text: tile.modelData.n !== undefined ? Number(tile.modelData.n).toLocaleString(Qt.locale(), "f", 0) : "–"; font.pixelSize: Ui.fontSizeXXLarge; font.weight: Ui.fontWeightMedium }
                                StyledText { text: tile.modelData.label; color: Theme.onSurfaceVariant }
                            }
                        }
                        MouseArea { id: ta; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.navigateTo(tile.modelData.page) }
                    }
                }
            }
        }

        // --- Empty library (Roon's Home without music) -------------------------------------
        Rectangle {
            readonly property var st: root.h.stats || ({})
            visible: root.h.stats !== undefined && (st.albums || 0) === 0 && (st.tracks || 0) === 0
            width: parent.width
            height: visible ? emptyCol.height + Ui.spacingXL * 2 : 0
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            Column {
                id: emptyCol
                x: Ui.spacingXL; y: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingM
                StyledText { width: parent.width; text: "You need to add music to start experiencing Loom!"; font.family: Theme.displayFontFamily; font.pixelSize: Ui.fontSizeXXLarge; renderType: Text.QtRendering; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                StyledText { width: parent.width; text: "Connect your favorite services, discover live shows, or add your own files — it only takes a minute to start listening."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                Flow {
                    width: parent.width
                    spacing: Ui.spacingM
                    Repeater {
                        model: [
                            { title: "Your files", text: "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way.", page: "settings" },
                            { title: "Add some music", text: "Loom helps you explore your music library like nothing else. To start building your library, add albums from TIDAL or Qobuz to your library, or add your local music to start exploring.", page: "settings" },
                            { title: "Play some music", text: "As you listen to music, your Roon Server learns what you love and makes recommendations just for you. Your recommendations will appear here, so get started by searching for your favorites now!", page: "search" }
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            width: Ui.compact ? emptyCol.width : (emptyCol.width - Ui.spacingM * 2) / 3
                            height: tileCol.height + Ui.spacingL * 2
                            radius: Theme.radius("l")
                            color: Theme.surfaceContainerHigh
                            Column {
                                id: tileCol
                                x: Ui.spacingL; y: Ui.spacingL
                                width: parent.width - Ui.spacingL * 2
                                spacing: Ui.spacingXS
                                StyledText { width: parent.width; text: modelData.title; font.weight: Ui.fontWeightMedium }
                                StyledText { width: parent.width; text: modelData.text; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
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
            height: discoverCol.height + Ui.spacingXL * 2
            radius: Theme.radius("xl")
            color: Theme.primaryContainer
            StateLayer { radius: discoverTile.radius; stateColor: Theme.onPrimaryContainer; hovered: discoverArea.containsMouse; pressed: discoverArea.pressed }
            Column {
                id: discoverCol
                x: Ui.spacingXL; y: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2 - discoverArrow.width - Ui.spacingL
                spacing: Ui.spacingXS
                StyledText { text: "Discover"; font.family: Theme.displayFontFamily; font.pixelSize: Ui.fontSizeDisplay; renderType: Text.QtRendering; color: Theme.onPrimaryContainer }
                StyledText { width: parent.width; text: "Loom’s classic way to explore your library and re-discover music you’ve collected."; color: Theme.onPrimaryContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            }
            Rectangle {
                id: discoverArrow
                anchors.right: parent.right; anchors.rightMargin: Ui.spacingXL
                anchors.verticalCenter: parent.verticalCenter
                width: 48; height: 48; radius: 24
                color: "transparent"
                border.width: 1.5
                border.color: Theme.onPrimaryContainer
                DIcon { anchors.centerIn: parent; name: "arrow_forward"; color: Theme.onPrimaryContainer }
            }
            MouseArea { id: discoverArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.navigateTo("discover") }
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
            visible: played.length + added.length > 0
            title: "Recent activity"
            itemWidth: 184
            itemHeight: 184 + 72
            headerExtra: ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightXS
                value: root.recentTab
                options: [{ text: "Played", value: "played" }, { text: "Added", value: "added" }]
                onSelected: v => homeStore.recentsTab = v
            }
            showMore: true
            onMoreClicked: root.openMore("Recent activity: " + (root.recentTab === "played" ? "Played" : "Added"), root.recentTab === "played" ? played : added)
            model: root.recentTab === "played" ? played : added
            delegate: CoverCard {
                required property var modelData
                row: modelData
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
            spacing: Ui.spacingM
            readonly property var rows: Roon.list("listenlater")
            // Pending rows come first; played ones carry `played` (Roon's playedline splits them).
            property int pending: 0
            function count() { let n = 0; for (let i = 0; i < rows.count; i++) if (!rows.get(i).played) n++; pending = n; }
            Connections { target: llCard.rows; function onCountChanged() { llCard.count(); } function onDataChanged() { llCard.count(); } }
            readonly property bool wanted: Roon.listenLaterOnHome
            onWantedChanged: if (wanted) Roon.loadList("listenlater")
            Component.onCompleted: { if (Roon.listenLaterOnHome) Roon.loadList("listenlater"); count(); }
            Heading { text: "Listen Later"; DButton { visible: llCard.pending > 0; variant: "tonal"; text: "View all"; buttonHeight: Ui.buttonHeightXS; onClicked: root.navigateTo("listenlater") } }
            // Empty: "Your musical to do list"; nothing unplayed left: "You're all caught up".
            Rectangle {
                visible: llCard.pending === 0
                width: parent.width
                height: llEmpty.height + Ui.spacingXL * 2
                radius: Theme.radius("xl")
                color: Theme.surfaceContainerLow
                Column {
                    id: llEmpty
                    anchors.centerIn: parent
                    width: parent.width - Ui.spacingXL * 2
                    spacing: Ui.spacingXS
                    StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: llCard.rows.count === 0 ? "Your musical to do list" : "You're all caught up"; font.family: Theme.displayFontFamily; font.pixelSize: Ui.fontSizeXXLarge; renderType: Text.QtRendering }
                    Row {
                        visible: llCard.rows.count === 0
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: Ui.spacingXS
                        StyledText { text: "Click the "; color: Theme.onSurfaceVariant }
                        DIcon { name: "schedule"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                        StyledText { text: " button on any album, artist or track to add it to your Listen Later"; color: Theme.onSurfaceVariant; width: Math.min(implicitWidth, llEmpty.width - 120); wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                    StyledText { visible: llCard.rows.count > 0; anchors.horizontalCenter: parent.horizontalCenter; text: "Go find more stuff to add to Listen Later"; color: Theme.onSurfaceVariant }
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
            height: picksCol.height + Ui.spacingXL * 2
            radius: Theme.radius("xl")
            color: Theme.primaryContainer
            clip: true
            Column {
                id: picksCol
                x: Ui.spacingXL; y: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingM
                Item {
                    width: parent.width
                    height: picksHead.height
                    Column {
                        id: picksHead
                        width: parent.width - picksNav.width - Ui.spacingM
                        spacing: Ui.spacingXS
                        StyledText { text: picks.box ? Qt.formatDate(new Date(picks.box.date), "MMMM d") : ""; font.weight: Ui.fontWeightMedium; color: Theme.onPrimaryContainer }
                        StyledText { text: "Daily Picks"; font.family: Theme.displayFontFamily; font.pixelSize: Ui.fontSizeDisplay; renderType: Text.QtRendering; color: Theme.onPrimaryContainer }
                        StyledText { width: parent.width; text: picks.reasonLine; color: Theme.onPrimaryContainer; opacity: 0.85; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                    }
                    Row {
                        id: picksNav
                        anchors.right: parent.right
                        spacing: Ui.spacingS
                        DButton { variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: "View all"; visible: !picks.performerBox; onClicked: root.openPage("dailypicks", { id: picks.box.id }) }
                        DIconButton { icon: "chevron_left"; variant: "tonal"; enabled: root.pick > 0; onClicked: root.pick-- }
                        DIconButton { icon: "chevron_right"; variant: "tonal"; enabled: root.pick < picks.boxes.length - 1; onClicked: root.pick++ }
                    }
                }
                ListView {
                    width: parent.width
                    height: 184 + 72
                    orientation: ListView.Horizontal
                    spacing: Ui.spacingM
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: picks.cells
                    delegate: CoverCard {
                        required property var modelData
                        row: Object.assign({ kind: picks.performerBox ? "artist" : "album" }, modelData)
                        round: picks.performerBox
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
                spacing: Ui.spacingS
                ConnectedButtonGroup {
                    buttonHeight: Ui.buttonHeightXS
                    value: root.singles ? "singles" : "albums"
                    options: [{ text: "Albums", value: "albums" }, { text: "Singles", value: "singles" }]
                    onSelected: v => root.singles = v === "singles"
                }
                StyledText { anchors.verticalCenter: parent.verticalCenter; text: "SORT BY"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant; leftPadding: Ui.spacingS }
                DButton {
                    id: sortBtn
                    variant: "text"
                    buttonHeight: Ui.buttonHeightXS
                    text: homeStore.newReleasesSort === "newest" ? "Newest" : "Relevance"
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    onClicked: sortMenu.open()
                    DMenu {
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
                radius: Theme.radius("l")
                color: Theme.surfaceContainerLow
                StateLayer { radius: nr.radius; hovered: nra.containsMouse; pressed: nra.pressed }
                CoverArt {
                    id: nrCover
                    anchors.right: parent.right
                    anchors.rightMargin: Ui.spacingL
                    anchors.verticalCenter: parent.verticalCenter
                    width: 128; height: 128
                    imageKey: nr.modelData.image || ""
                    radius: Theme.radius("m")
                }
                Column {
                    anchors.left: parent.left
                    anchors.leftMargin: Ui.spacingL
                    anchors.right: nrCover.left
                    anchors.rightMargin: Ui.spacingL
                    anchors.top: nrCover.top
                    spacing: 2
                    StyledText { width: parent.width; text: nr.modelData.artist || ""; font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text); font.pixelSize: Ui.fontSizeXLarge; renderType: Text.QtRendering }
                    StyledText { width: parent.width; text: nr.modelData.title || ""; font.pixelSize: Ui.fontSizeLarge }
                    StyledText { width: parent.width; text: nr.modelData.date || ""; color: Theme.onSurfaceVariant }
                    StyledText { width: parent.width; visible: !!nr.modelData.review; text: nr.modelData.review || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; maximumLineCount: 2 }
                }
                MouseArea { id: nra; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!nrCtx.consumeClick()) root.openAlbum(nr.modelData.key); } }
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
            topPadding: -Ui.spacingXL
            StyledText { text: root.singles ? "No newly released singles for you" : "No newly released albums for you"; font.pixelSize: Ui.fontSizeLarge }
            StyledText { text: root.singles ? "Try switching to album releases" : "Try switching to single releases"; color: Theme.onSurfaceVariant }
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
                CoverArt { anchors.fill: parent; imageKey: mix.modelData.image || ""; requestSize: 720; radius: Theme.radius("xl"); placeholderIcon: "queue_music" }
                // Roon opens the mix's page (component_mix_details) on a tap.
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: Window.window.openMix(mix.modelData.oid || "") }
                // A dark scrim tinted with the accent under the text, in both themes, so white
                // text reads on any cover (a primary-coloured scrim went pale in dark mode).
                Rectangle {
                    id: mixScrim
                    anchors.fill: parent
                    radius: Theme.radius("xl")
                    readonly property color ink: Qt.tint("#000000", Theme.withAlpha(Theme.primary, 0.25))
                    gradient: Gradient {
                        GradientStop { position: 0.15; color: "transparent" }
                        GradientStop { position: 0.55; color: Theme.withAlpha(mixScrim.ink, 0.45) }
                        GradientStop { position: 1.0; color: Theme.withAlpha(mixScrim.ink, 0.85) }
                    }
                }
                Column {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: Ui.spacingL
                    StyledText { text: "Daily mix"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.withAlpha("#ffffff", 0.85) }
                    StyledText { width: parent.width; text: mix.modelData.title; font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text); font.pixelSize: Ui.fontSizeXXLarge; renderType: Text.QtRendering; color: "#ffffff" }
                    StyledText {
                        width: parent.width
                        height: mixLine.height * 2
                        verticalAlignment: Text.AlignTop
                        text: mix.modelData.subtitle
                        color: Theme.withAlpha("#ffffff", 0.9)
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        lineHeightMode: Text.FixedHeight
                        lineHeight: mixLine.height
                        FontMetrics { id: mixLine; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium }
                    }
                }
                ContextTap {
                    onRequested: (x, y) => Ui.contextMenu("mix", mix.modelData.oid || "", mix, x, y, { title: mix.modelData.title || "", subtitle: mix.modelData.subtitle || "", image: mix.modelData.image || "" })
                }
                DIconButton {
                    id: mixMore
                    anchors.right: mixPlay.left
                    anchors.top: parent.top
                    anchors.topMargin: Ui.spacingL
                    anchors.rightMargin: Ui.spacingXS
                    z: 1001
                    icon: "more_horiz"
                    variant: "tonal"
                    tooltip: "More"
                    onClicked: Ui.contextMenu("mix", mix.modelData.oid || "", mixMore, 0, mixMore.height, { title: mix.modelData.title || "", subtitle: mix.modelData.subtitle || "", image: mix.modelData.image || "" })
                }
                DIconButton {
                    id: mixPlay
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Ui.spacingL
                    icon: "play_arrow"
                    variant: "filled"
                    tooltip: "Play " + mix.modelData.title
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
            height: listenFlow.height + Ui.spacingXL * 2
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            Flow {
                id: listenFlow
                x: Ui.spacingXL
                y: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingXXL
                Column {
                    width: 240
                    StyledText { text: "Recent listening"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    StyledText {
                        text: root.hm(listenCard.l ? listenCard.l.total : 0)
                        font.family: Theme.displayFontFamily
                        font.pixelSize: Ui.fontSizeDisplay
                        renderType: Text.QtRendering
                        color: Theme.primary
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: details.show(0, listenCard.dayCount - 1) }
                    }
                    StyledText { text: "Time listened last 4 weeks"; color: Theme.onSurfaceVariant }
                }
                Column {
                    width: Ui.compact ? listenFlow.width : listenFlow.width - 240 - Ui.spacingXXL
                    spacing: Ui.spacingS
                    StyledText { text: "Last 4 weeks"; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant }
                    Row {
                        x: parent.width - 7 * 28
                        Repeater {
                            model: [["M", "Monday"], ["T", "Tuesday"], ["W", "Wednesday"], ["T", "Thursday"], ["F", "Friday"], ["S", "Saturday"], ["S", "Sunday"]]
                            delegate: StyledText { required property var modelData; width: 28; horizontalAlignment: Text.AlignHCenter; text: modelData[0]; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; Accessible.name: modelData[0] + " (" + modelData[1] + ")" }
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
                                color: barArea.containsMouse ? Theme.tertiary : Theme.primary
                                MouseArea {
                                    id: barArea
                                    anchors.fill: parent; anchors.margins: -6
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: details.show(wk.startDay, wk.startDay + (wk.modelData.days || []).length - 1)
                                }
                                Loader { active: barArea.containsMouse; sourceComponent: Item { DTooltip { target: bar; text: wk.weekName + ": " + root.hm(wk.modelData.minutes) } } }
                            }
                            StyledText { anchors.left: bar.right; anchors.leftMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; text: root.hm(wk.modelData.minutes); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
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
                                            color: day.modelData > 0 ? (dayArea.containsMouse ? Theme.tertiary : Theme.primary) : Theme.outlineVariant
                                        }
                                        MouseArea {
                                            id: dayArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: day.modelData > 0
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: details.show(wk.startDay + day.index, wk.startDay + day.index)
                                        }
                                        Loader { active: dayArea.containsMouse; sourceComponent: Item { DTooltip { target: day; text: root.hm(day.modelData) } } }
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
            spacing: Ui.spacingM
            Heading {
                text: "What you've been listening to"
                DButton {
                    id: periodButton
                    variant: "tonal"
                    text: statsSection.periodNames[statsSection.period] || "Last week"
                    iconName: "arrow_drop_down"
                    iconTrailing: true
                    buttonHeight: Ui.buttonHeightXS
                    onClicked: {
                        const p = periodButton.mapToItem(root.contentItem, 0, periodButton.height + Ui.spacingXS);
                        periodMenu.x = Math.min(p.x, root.width - periodMenu.width - Ui.spacingS);
                        periodMenu.y = p.y;
                        periodMenu.open();
                    }
                }
            }
            DMenu {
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
                spacing: Ui.spacingM
                readonly property real cardWidth: Ui.compact ? width : (width - Ui.spacingM * 2) / 3
                // Genres: Roon's donut with the "Other" slice, in a graph palette of distinct hues.
                Rectangle {
                    id: genreCard
                    width: parent.cardWidth
                    height: 360
                    radius: Theme.radius("l")
                    color: Theme.surfaceContainerLow
                    readonly property var genres: root.h.stats7 ? (root.h.stats7.genresDonut || root.h.stats7.genres || []) : []
                    // Distinct hues for the slices (Roon's graph palette is a set of separate colours): the accent turned round the colour wheel.
                    readonly property var colors: [0, 0.16, 0.33, 0.5, 0.66, 0.83].map(d => Qt.hsla((Theme.primary.hslHue + d) % 1, Math.max(0.45, Theme.primary.hslSaturation), Theme.isLight ? 0.45 : 0.65, 1))
                    StyledText { id: genreTitle; x: Ui.spacingL; y: Ui.spacingL; text: "Genres"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    DButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Ui.spacingM; variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "More"; onClicked: statsMore.openFor("genres") }
                    Column {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: genreTitle.y + genreTitle.height + (parent.height - genreTitle.y - genreTitle.height - height) / 2
                        width: parent.width - Ui.spacingL * 2
                        spacing: Ui.spacingL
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
                            columnSpacing: Ui.spacingL
                            rowSpacing: Ui.spacingXS
                            Repeater {
                                model: genreCard.genres
                                delegate: Row {
                                    id: leg
                                    required property var modelData
                                    required property int index
                                    spacing: Ui.spacingS
                                    Rectangle { width: 10; height: 10; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: genreCard.colors[leg.index % genreCard.colors.length] }
                                    LinkText {
                                        width: Math.min(implicitWidth, (genreCard.width - Ui.spacingL * 3) / 2 - 18)
                                        text: leg.modelData.isOther ? "Other" : leg.modelData.title
                                        font.pixelSize: Ui.fontSizeSmall
                                        color: Theme.onSurfaceVariant
                                        onActivated: leg.modelData.isOther ? statsMore.openFor("genres") : root.openGenre(leg.modelData.title)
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
                        radius: Theme.radius("l")
                        color: Theme.surfaceContainerLow
                        DButton {
                            anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Ui.spacingM
                            variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "More"
                            onClicked: statsMore.openFor(topCard.modelData.round ? "artists" : "albums")
                        }
                        Column {
                            x: Ui.spacingL; y: Ui.spacingL
                            width: parent.width - Ui.spacingL * 2
                            spacing: Ui.spacingM
                            StyledText { text: topCard.modelData.title; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                            Repeater {
                                model: topCard.modelData.rows
                                delegate: Item {
                                    id: tr
                                    required property var modelData
                                    width: parent.width
                                    height: 64
                                    CoverArt { id: tc; width: 56; height: 56; anchors.verticalCenter: parent.verticalCenter; imageKey: tr.modelData.image || ""; circle: topCard.modelData.round; radius: Theme.radius("s"); placeholderText: topCard.modelData.round ? Ui.initials(tr.modelData.title) : ""; requestSize: 112 }
                                    Column {
                                        anchors.left: tc.right
                                        anchors.leftMargin: Ui.spacingM
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 2
                                        Item {
                                            width: parent.width; height: Math.max(nameT.height, timeT.height)
                                            StyledText { id: nameT; width: parent.width - timeT.width - Ui.spacingS; text: tr.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                                            StyledText { id: timeT; anchors.right: parent.right; text: root.hm(tr.modelData.minutes); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                                        }
                                        // Releases: artist, format line ("FLAC 44/16") and the in-library mark.
                                        Row {
                                            visible: !topCard.modelData.round
                                            width: parent.width
                                            spacing: Ui.spacingXS
                                            DIcon { visible: !!tr.modelData.inLibrary; name: "library_music"; size: Ui.iconSizeSmall; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
                                            StyledText { width: parent.width - (tr.modelData.inLibrary ? Ui.iconSizeSmall + Ui.spacingXS : 0); text: [tr.modelData.artist || "", tr.modelData.formatLine || ""].filter(x => x).join(" · "); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                                        }
                                        Rectangle {
                                            width: parent.width; height: 6; radius: 3; color: Theme.secondaryContainer
                                            Rectangle { width: parent.width * tr.modelData.minutes / Math.max(1, topCard.modelData.max); height: parent.height; radius: 3; color: Theme.primary }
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
            spacing: Ui.spacingM
            Heading {
                text: radioCard.shownTab === "Recent" ? (radioCard.r.recentHeading || "Recently played stations") : (radioCard.r.localHeading || "Popular local stations")
                ConnectedButtonGroup {
                    buttonHeight: Ui.buttonHeightXS
                    value: radioCard.shownTab
                    options: [{ text: "Recent", value: "Recent" }, { text: "Local", value: "Local" }]
                    onSelected: v => radioCard.tab = v
                }
            }
            Flow {
                width: parent.width
                spacing: Ui.spacingM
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
                        CoverArt { id: sc; width: 64; height: 64; anchors.verticalCenter: parent.verticalCenter; imageKey: modelData.image || ""; radius: Theme.radius("m"); placeholderIcon: "radio"; requestSize: 128 }
                        Column {
                            anchors.left: sc.right; anchors.leftMargin: Ui.spacingM; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                            StyledText { width: parent.width; text: modelData.title; font.weight: Ui.fontWeightMedium }
                            StyledText { width: parent.width; text: modelData.subtitle || ""; color: Theme.onSurfaceVariant }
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
            spacing: Ui.spacingM
            Heading { text: "Genres for you" }
            Flow {
                id: gfy
                width: parent.width
                spacing: Ui.spacingM
                readonly property real unit: Ui.compact ? (width - spacing) / 2 : (width - spacing * 3) / 4
                Repeater {
                    model: parent.parent.genres
                    delegate: Item {
                        id: gt
                        required property var modelData
                        required property int index
                        width: index === 0 ? Math.min(gfy.width, gfy.unit * 2 + gfy.spacing) : gfy.unit
                        height: index === 0 ? width * 7 / 16 : gfy.unit
                        CoverArt { anchors.fill: parent; imageKey: gt.modelData.image || ""; radius: Theme.radius("xl"); placeholderIcon: "category"; requestSize: 600 }
                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radius("xl")
                            gradient: Gradient {
                                GradientStop { position: 0.4; color: "transparent" }
                                GradientStop { position: 1.0; color: Theme.withAlpha("#000000", 0.6) }
                            }
                        }
                        StyledText {
                            anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Ui.spacingL
                            text: gt.modelData.name || gt.modelData.title || ""
                            color: "#ffffff"
                            font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text)
                            font.pixelSize: gt.index === 0 ? Ui.fontSizeDisplay : Ui.fontSizeXXLarge
                            renderType: Text.QtRendering
                        }
                        StateLayer { radius: Theme.radius("xl"); stateColor: "#ffffff"; hovered: gtArea.containsMouse; pressed: gtArea.pressed }
                        MouseArea { id: gtArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!gtCtx.consumeClick()) root.openGenre(gt.modelData.name || gt.modelData.title); } }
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
                height: Math.max(featLeft.height, featRight.height) + Ui.spacingXL * 2
                radius: Theme.radius("xl")
                color: index % 2 === 0 ? Theme.tertiaryContainer : Theme.secondaryContainer
                readonly property color ink: index % 2 === 0 ? Theme.onTertiaryContainer : Theme.onSecondaryContainer
                clip: true
                Flow {
                    x: Ui.spacingXL; y: Ui.spacingXL
                    width: parent.width - Ui.spacingXL * 2
                    spacing: Ui.spacingXL
                    Column {
                        id: featLeft
                        width: Ui.compact ? parent.width : parent.width * 0.42
                        spacing: Ui.spacingS
                        // Roon's card header: "Performing the music of" (covered) or the all-caps "Collaborators".
                        StyledText { text: feat.modelData.kind === "collaboration" ? String(feat.modelData.label || "").toUpperCase() : feat.modelData.label || ""; font.weight: Ui.fontWeightMedium; color: feat.ink; font.letterSpacing: feat.modelData.kind === "collaboration" ? 1 : 0 }
                        LinkText {
                            width: parent.width
                            text: feat.modelData.title || ""
                            font.family: Ui.displayFamily(text)
                            font.weight: Ui.displayWeight(text)
                            font.pixelSize: Ui.fontSizeDisplay
                            renderType: Text.QtRendering
                            wrapMode: Text.WordWrap
                            color: feat.ink
                            linkEnabled: feat.modelData.kind === "covered"
                            onActivated: root.openArtist(feat.modelData.key)
                        }
                        DButton {
                            variant: "filled"
                            iconName: "play_arrow"
                            text: "Play tracks"
                            enabled: (feat.modelData.tracks || []).length > 0
                            onClicked: Roon.playHome("tracks", feat.modelData.tracks.join(","))
                        }
                        // The card's tracks as rows: Roon's "view all tracks" page (home.featured[].trackRows).
                        DButton {
                            variant: "text"
                            iconName: "queue_music"
                            text: "View all tracks"
                            visible: (feat.modelData.trackRows || []).length > 0
                            onClicked: root.openMore(feat.modelData.label || feat.modelData.title || "Tracks", feat.modelData.trackRows.map(r => Object.assign({ kind: "track", detail: r.album || "", subtitle: r.artist || "" }, r)))
                        }
                    }
                    Row {
                        id: featRight
                        spacing: Ui.spacingL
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
                                    spacing: Ui.spacingXS
                                    CoverArt { width: 140; height: 140; imageKey: who.modelData.image || ""; circle: feat.modelData.kind === "collaboration"; radius: Theme.radius("l"); placeholderText: Ui.initials(who.modelData.title || who.modelData.name); requestSize: 280 }
                                    LinkText { width: 140; text: who.modelData.title || who.modelData.name || ""; font.weight: Ui.fontWeightMedium; color: feat.ink; onActivated: { if (!whoCtx.consumeClick()) root.openArtist(who.modelData.key); } }
                                    StyledText { width: 140; visible: !!who.modelData.subtitle; text: who.modelData.subtitle || ""; color: feat.ink; opacity: 0.8; font.pixelSize: Ui.fontSizeSmall }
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
    StatsMoreDialog {
        id: statsMore
        onOpenAlbum: key => root.openAlbum(key)
        onOpenArtist: key => root.openArtist(key)
        onOpenGenre: name => root.openGenre(name)
    }
    // A span of the calendar: Roon's listening details.
    ListeningDetailsDialog {
        id: details
        onOpenAlbum: key => root.openAlbum(key)
        onOpenArtist: key => root.openArtist(key)
        onOpenGenre: name => root.openGenre(name)
    }
    // Screenshot hook: the details of the last week.
    function shotDetails() { const w = listenCard.weeks.length; if (w) details.show(listenCard.firstDay(w - 1), listenCard.dayCount - 1); }
}
