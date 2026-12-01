import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Loom

// Home. Roon's sections, in Roon's order (read off the real app): greeting and library
// tiles, Recent activity (Played / Added), Daily Picks, New releases for you (Albums /
// Singles), Daily Mixes, Playlists by Roon, Recent listening, What you've been listening
// to, Popular local stations, Your recent artists, Genres for you, TIDAL playlists.
// Laid out with DMS / M3 Expressive parts, not Roon's look.
Flickable {
    id: root
    signal openAlbum(string key)
    signal openArtist(string key)
    signal openPlaylist(string oid)
    signal openMore(string title, var rows)
    signal openGenre(string name)
    signal navigateTo(string page)
    readonly property var h: Roon.home
    readonly property real margin: Ui.spacingXL
    property string recentTab: "played"
    property bool singles: false
    property int pick: 0

    function openStatsMore(kind) { statsMore.openFor(kind); }
    Component.onCompleted: Roon.loadHome()
    contentHeight: col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

    function hm(minutes) {
        const m = Math.round(minutes || 0);
        return m >= 60 ? Math.floor(m / 60) + "h " + (m % 60) + "m" : m + "m";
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
        // What the cover's Play does: albums play, tracks play, playlists play (Roon's Home
        // cards all carry a play button); unset = no Play on this card.
        property var play: null
        // The item menu's kind for right-click / long-press: set by a shelf of one kind (playlists), else from the row.
        property string menuAs: ""
        signal activated
        width: 184
        height: 184 + 72
        AlbumCell {
            width: parent.width
            imageKey: card.row.image || ""
            rating: card.row.rating !== undefined && card.row.kind === "album" ? card.row.rating : -1
            isPick: card.row.kind === "album" && !!card.row.isPick
            title: card.row.title || ""
            // Roon's Recent activity: tracks "on <album>" / "by <artist>", albums artist + format line.
            subtitle: card.row.kind === "track" ? "on " + (card.row.detail || "") : (card.row.artist || card.row.subtitle || "")
            detail: card.row.kind === "track" ? "by " + (card.row.subtitle || "") : (card.row.format || card.row.when || "")
            circle: card.round
            onClicked: card.activated()
            menuKind: !card.row.oid ? "" : card.menuAs !== "" ? card.menuAs : ["album", "track", "artist"].indexOf(card.row.kind) >= 0 ? card.row.kind : ""
            menuOid: card.row.oid || ""
            menuHint: ({ title: card.row.title || "", subtitle: card.row.artist || "", image: card.row.image || "", albumKey: card.row.key || "" })
            playable: !!card.play
            onPlayClicked: card.play()
        }
    }

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Ui.spacingXXL

        // --- Greeting + library tiles ----------------------------------------------------
        Column {
            width: parent.width
            spacing: Ui.spacingL
            topPadding: Ui.spacingM
            StyledText {
                text: root.h.greeting || "Home"
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.fontSizeDisplayLarge
                renderType: Text.QtRendering
            }
            DButton { variant: "tonal"; iconName: "explore"; text: "Discover"; buttonHeight: Ui.buttonHeightS; onClicked: root.navigateTo("discover") }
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

        // --- Recent activity --------------------------------------------------------------
        Carousel {
            width: parent.width
            visible: (root.h.recentPlayed || []).length + (root.h.recentAdded || []).length > 0
            title: "Recent activity"
            itemWidth: 184
            itemHeight: 184 + 72
            headerExtra: ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightXS
                value: root.recentTab
                options: [{ text: "Played", value: "played" }, { text: "Added", value: "added" }]
                onSelected: v => root.recentTab = v
            }
            showMore: true
            onMoreClicked: root.openMore("Recent activity: " + (root.recentTab === "played" ? "Played" : "Added"), root.recentTab === "played" ? (root.h.recentPlayed || []) : (root.h.recentAdded || []))
            model: root.recentTab === "played" ? (root.h.recentPlayed || []) : (root.h.recentAdded || [])
            delegate: CoverCard {
                required property var modelData
                row: modelData
                onActivated: modelData.kind === "track" ? root.openAlbum(modelData.albumKey) : root.openAlbum(modelData.key)
                play: modelData.kind === "track" && modelData.oid ? () => Roon.trackAction(modelData.oid, "now")
                    : modelData.kind === "album" ? () => Roon.playAlbum(modelData.key, "now") : null
            }
        }

        // --- Listen Later (Roon's Home card; Settings: "Show Listen Later on Home") -------------
        Column {
            visible: Roon.listenLaterOnHome
            width: parent.width
            spacing: Ui.spacingM
            readonly property var rows: Roon.list("listenlater")
            // Load when shown, and again when Settings switches it on while Home stays alive.
            readonly property bool wanted: Roon.listenLaterOnHome
            onWantedChanged: if (wanted) Roon.loadList("listenlater")
            Component.onCompleted: if (Roon.listenLaterOnHome) Roon.loadList("listenlater")
            Heading { text: "Listen Later"; DButton { variant: "tonal"; text: "More"; buttonHeight: Ui.buttonHeightXS; onClicked: root.navigateTo("listenlater") } }
            Rectangle {
                visible: parent.rows.count === 0
                width: parent.width
                height: 120
                radius: Theme.radius("xl")
                color: Theme.surfaceContainerLow
                Column {
                    anchors.centerIn: parent
                    spacing: Ui.spacingXS
                    StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: "You're all caught up"; font.pixelSize: Ui.fontSizeXLarge }
                    StyledText { anchors.horizontalCenter: parent.horizontalCenter; text: "Add albums and tracks from their ⋯ menu to hear them later."; color: Theme.onSurfaceVariant }
                }
            }
            Carousel {
                visible: parent.rows.count > 0
                width: parent.width
                itemWidth: 184
                itemHeight: 184 + 72
                model: parent.rows
                delegate: Item {
                    required property string title
                    required property string subtitle
                    required property string image
                    required property string key
                    required property string kind
                    required property string oid
                    width: 184; height: 184 + 72
                    AlbumCell { width: parent.width; imageKey: image; title: parent.title; subtitle: parent.subtitle; menuKind: oid && ["album", "track", "artist"].indexOf(kind) >= 0 ? kind : ""; menuOid: oid; menuHint: ({ title: parent.title, subtitle: parent.subtitle, image: image, albumKey: key }); onClicked: kind === "album" ? root.openAlbum(key) : null; playable: kind === "album"; onPlayClicked: Roon.playAlbum(key, "now") }
                }
            }
        }

        // --- Daily Picks: a hero you page through -------------------------------------------
        Rectangle {
            id: picks
            readonly property var boxes: root.h.dailyPicks || []
            readonly property var box: boxes.length ? boxes[Math.min(root.pick, boxes.length - 1)] : null
            readonly property var album: box && box.albums.length ? box.albums[0] : (box ? box.seed : null)
            visible: boxes.length > 0
            width: parent.width
            height: 320
            radius: Theme.radius("xl")
            color: Theme.primaryContainer
            clip: true
            Row {
                anchors.fill: parent
                anchors.margins: Ui.spacingXL
                spacing: Ui.spacingXL
                Column {
                    width: parent.width - pickCover.width - Ui.spacingXL
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingS
                    StyledText {
                        text: picks.box ? Qt.formatDate(new Date(picks.box.date), "MMMM d") : ""
                        font.weight: Ui.fontWeightMedium
                        color: Theme.onPrimaryContainer
                    }
                    StyledText {
                        text: "Daily Picks"
                        font.family: Ui.displayFamily(text)
                        font.pixelSize: Ui.fontSizeDisplay
                        renderType: Text.QtRendering
                        color: Theme.onPrimaryContainer
                    }
                    StyledText {
                        width: parent.width
                        text: picks.album ? (picks.album.title || "") + (picks.album.artist ? " by " + picks.album.artist : "") : ""
                        font.pixelSize: Ui.fontSizeLarge
                        color: Theme.onPrimaryContainer
                    }
                    StyledText {
                        width: parent.width
                        text: !picks.box ? "" : picks.box.reason === "new_release" ? "New release today"
                              : "Because you played " + ((picks.box.seed || {}).title || "")
                        color: Theme.onPrimaryContainer
                        opacity: 0.8
                    }
                    Row {
                        topPadding: Ui.spacingM
                        spacing: Ui.spacingS
                        DIconButton { icon: "chevron_left"; variant: "tonal"; enabled: root.pick > 0; onClicked: root.pick-- }
                        StyledText { anchors.verticalCenter: parent.verticalCenter; anchors.verticalCenterOffset: parent.topPadding / 2; text: (root.pick + 1) + " / " + picks.boxes.length; color: Theme.onPrimaryContainer }
                        DIconButton { icon: "chevron_right"; variant: "tonal"; enabled: root.pick < picks.boxes.length - 1; onClicked: root.pick++ }
                    }
                }
                CoverArt {
                    id: pickCover
                    width: parent.height
                    height: width
                    imageKey: picks.album ? picks.album.image || "" : ""
                    requestSize: 600
                    radius: Theme.radius("l")
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: if (picks.album) root.openAlbum(picks.album.key) }
                }
            }
        }

        // --- New releases for you -------------------------------------------------------------
        Carousel {
            width: parent.width
            visible: (root.h.newAlbums || []).length + (root.h.newSingles || []).length > 0
            title: "New releases for you"
            itemWidth: 360
            itemHeight: 168
            headerExtra: ConnectedButtonGroup {
                buttonHeight: Ui.buttonHeightXS
                value: root.singles ? "singles" : "albums"
                options: [{ text: "Albums", value: "albums" }, { text: "Singles", value: "singles" }]
                onSelected: v => root.singles = v === "singles"
            }
            showMore: true
            onMoreClicked: root.openMore("New releases for you", root.singles ? (root.h.newSingles || []) : (root.h.newAlbums || []))
            model: root.singles ? (root.h.newSingles || []) : (root.h.newAlbums || [])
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
                // Top-aligned with the cover, so the artist and title sit on the same lines on every
                // card whatever the review below them runs to.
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
                    StyledText {
                        width: parent.width
                        visible: !!nr.modelData.review
                        text: nr.modelData.review || ""
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeSmall
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                    }
                }
                MouseArea { id: nra; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: root.openAlbum(nr.modelData.key) }
            }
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
                // Text uses the card's full width; its block has a fixed height (subtitle kept to
                // two fixed-pitch lines), so "Daily mix" starts on the same line on every card.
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
                // Right-click / long-press and the ⋯: the mix menu (Play now, Add next, Queue, Save daily mix).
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
                // Play sits in the top corner, clear of the text.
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

        // --- Recent listening: total, weekly bars, daily dots --------------------------------
        Rectangle {
            id: listenCard
            readonly property var l: root.h.listening || null
            visible: !!l
            width: parent.width
            height: listenRow.height + Ui.spacingXL * 2
            radius: Theme.radius("xl")
            color: Theme.surfaceContainerLow
            Row {
                id: listenRow
                x: Ui.spacingXL
                y: Ui.spacingXL
                width: parent.width - Ui.spacingXL * 2
                spacing: Ui.spacingXXL
                Column {
                    width: 240
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText { text: "Recent listening"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    StyledText {
                        text: root.hm(listenCard.l ? listenCard.l.total : 0)
                        font.family: Ui.displayFamily(text)
                        font.pixelSize: Ui.fontSizeDisplay
                        renderType: Text.QtRendering
                        color: Theme.primary
                    }
                    StyledText { text: "listened in the last 4 weeks"; color: Theme.onSurfaceVariant }
                }
                Column {
                    width: parent.width - 240 - Ui.spacingXXL
                    spacing: Ui.spacingS
                    Row {
                        x: parent.width - 7 * 28
                        Repeater { model: ["M", "T", "W", "T", "F", "S", "S"]; delegate: StyledText { required property string modelData; width: 28; horizontalAlignment: Text.AlignHCenter; text: modelData; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall } }
                    }
                    Repeater {
                        model: root.h.listening ? root.h.listening.weeks : []
                        delegate: Item {
                            id: wk
                            required property var modelData
                            width: parent.width
                            height: 28
                            Rectangle {
                                id: bar
                                anchors.verticalCenter: parent.verticalCenter
                                height: 12
                                radius: 6
                                width: Math.max(12, (parent.width - 7 * 28 - 80) * wk.modelData.minutes / Math.max(1, root.h.listening.maxWeek))
                                color: Theme.primary
                            }
                            StyledText { anchors.left: bar.right; anchors.leftMargin: Ui.spacingS; anchors.verticalCenter: parent.verticalCenter; text: root.hm(wk.modelData.minutes); color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                            Row {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                Repeater {
                                    model: wk.modelData.days
                                    delegate: Item {
                                        required property int modelData
                                        width: 28; height: 28
                                        Rectangle {
                                            anchors.centerIn: parent
                                            readonly property real f: modelData / Math.max(1, root.h.listening.maxDay)
                                            width: modelData > 0 ? 6 + 16 * f : 4
                                            height: width
                                            radius: width / 2
                                            color: modelData > 0 ? Theme.primary : Theme.outlineVariant
                                        }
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
            // Roon's period dropdown: the Core's period strings and Roon's labels for them.
            readonly property var periodNames: ({ week: "Last week", month: "Last month", year: "Last year", alltime: "All time" })
            // Picked but not answered yet; the Core's answer (its own Period) replaces it.
            property string pending: ""
            readonly property string period: pending || (s ? s.period : "")
            onSChanged: pending = ""
            visible: !!s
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
                // Only the periods the Core says have plays (ProfileStats.ValidPeriods), in its order.
                items: (statsSection.s ? statsSection.s.periods : []).map(k => ({ text: statsSection.periodNames[k] || k, icon: k === statsSection.period ? "check" : "", action: k }))
                onTriggered: action => {
                    if (action === statsSection.period)
                        return;
                    statsSection.pending = action;
                    Roon.setHomeStatsPeriod(action);
                }
            }
            Row {
                width: parent.width
                spacing: Ui.spacingM
                // Genres: a donut of shares. Roon colours it from the accent in descending tints
                // (survey N12), so every slice and its legend square is a distinct step.
                Rectangle {
                    id: genreCard
                    width: (parent.width - Ui.spacingM * 2) / 3
                    height: 360
                    radius: Theme.radius("l")
                    color: Theme.surfaceContainerLow
                    readonly property var genres: root.h.stats7 ? root.h.stats7.genres : []
                    readonly property var steps: [1.0, 0.74, 0.54, 0.38, 0.26, 0.17]
                    readonly property var colors: steps.map(a => Qt.tint(genreCard.color, Theme.withAlpha(Theme.primary, a)))
                    StyledText { id: genreTitle; x: Ui.spacingL; y: Ui.spacingL; text: "Genres"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
                    DButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Ui.spacingM; variant: "text"; buttonHeight: Ui.buttonHeightXS; text: "More"; onClicked: statsMore.openFor("genres") }
                    // Donut and legend as one block, centred in the space under the title.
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
                                // A hairline gap between slices (none for a single genre: a full ring).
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
                        Grid {
                            anchors.horizontalCenter: parent.horizontalCenter
                            columns: 2
                            columnSpacing: Ui.spacingL
                            rowSpacing: Ui.spacingXS
                            Repeater {
                                model: genreCard.genres
                                delegate: Row {
                                    required property var modelData
                                    required property int index
                                    spacing: Ui.spacingS
                                    Rectangle { width: 10; height: 10; radius: 3; anchors.verticalCenter: parent.verticalCenter; color: genreCard.colors[index % genreCard.colors.length] }
                                    StyledText { width: Math.min(implicitWidth, (genreCard.width - Ui.spacingL * 3) / 2 - 18); text: modelData.title; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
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
                        width: (col.width - Ui.spacingM * 2) / 3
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
                                        spacing: 4
                                        Item {
                                            width: parent.width; height: Math.max(nameT.height, timeT.height)
                                            StyledText { id: nameT; width: parent.width - timeT.width - Ui.spacingS; text: tr.modelData.title || ""; font.weight: Ui.fontWeightMedium }
                                            StyledText { id: timeT; anchors.right: parent.right; text: root.hm(tr.modelData.minutes); font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                                        }
                                        Rectangle {
                                            width: parent.width; height: 6; radius: 3; color: Theme.secondaryContainer
                                            Rectangle { width: parent.width * tr.modelData.minutes / Math.max(1, topCard.modelData.max); height: parent.height; radius: 3; color: Theme.primary }
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: topCard.modelData.round ? root.openArtist(tr.modelData.key) : root.openAlbum(tr.modelData.key)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // --- Popular local stations ------------------------------------------------------------
        Column {
            visible: (root.h.stations || []).length > 0
            width: parent.width
            spacing: Ui.spacingM
            Heading { text: "Popular local stations"; DButton { variant: "tonal"; text: "More live radio"; buttonHeight: Ui.buttonHeightXS; onClicked: root.navigateTo("liveradio") } }
            Flow {
                width: parent.width
                spacing: Ui.spacingM
                Repeater {
                    model: root.h.stations || []
                    delegate: ListRow {
                        required property var modelData
                        width: 320
                        height: 88
                        first: true
                        last: true
                        onClicked: Roon.activateRow(modelData)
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

        // --- Genres for you: featured cards ------------------------------------------------
        Column {
            visible: (root.h.featured || []).length > 0
            width: parent.width
            spacing: Ui.spacingM
            Heading { text: "Genres for you"; DButton { variant: "tonal"; text: "More"; buttonHeight: Ui.buttonHeightXS; onClicked: root.navigateTo("genres") } }
            Repeater {
                model: root.h.featured || []
                delegate: Rectangle {
                    id: feat
                    required property var modelData
                    required property int index
                    width: col.width
                    height: 280
                    radius: Theme.radius("xl")
                    color: index % 2 === 0 ? Theme.tertiaryContainer : Theme.secondaryContainer
                    readonly property color ink: index % 2 === 0 ? Theme.onTertiaryContainer : Theme.onSecondaryContainer
                    clip: true
                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: Ui.spacingXL
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width * 0.45
                        spacing: Ui.spacingS
                        StyledText { text: feat.modelData.label; font.weight: Ui.fontWeightMedium; color: feat.ink }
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
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.rightMargin: Ui.spacingXL
                        anchors.verticalCenter: parent.verticalCenter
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
                                // Right-click / long-press: the artist menu (the featured person's oid).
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

        // --- TIDAL playlists (when TIDAL is signed in) -------------------------------------
        Carousel {
            id: tidal
            readonly property var shelf: (Roon.services || []).some(s => s.id === "tidal") ? Roon.shelf("tidal", "GetRecommendedPlaylists") : null
            width: parent.width
            visible: !!shelf && shelf.count > 0
            title: "TIDAL playlists"
            itemWidth: 184
            itemHeight: 184 + 72
            model: shelf
            delegate: Item {
                id: tp
                required property string title
                required property string image
                required property string key
                required property string oid
                width: 184
                height: 184 + 72
                AlbumCell { width: parent.width; imageKey: tp.image; title: tp.title; subtitle: "TIDAL"; onClicked: root.openPlaylist(tp.oid); menuKind: "playlist"; menuOid: tp.oid; menuHint: ({ title: tp.title, subtitle: "TIDAL" }); playable: !!tp.oid; onPlayClicked: Roon.playHome("playlist", tp.oid) }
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
}
