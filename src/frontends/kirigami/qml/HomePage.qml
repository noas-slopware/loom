import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Home, in Roon's order (survey "Home with Noa's settings"): library tiles, Recent activity
// (Played | Added), Listen Later (when switched on), Daily Picks, New releases for you (Albums |
// Singles), Your Daily Mixes, Playlists by Roon, Recent listening, What you've been listening to,
// Popular local stations, Your recent artists, Genres for you, TIDAL playlists.
Kirigami.ScrollablePage {
    id: page
    title: (Roon.home && Roon.home.greeting) ? Roon.home.greeting : "Home"

    readonly property var h: Roon.home || ({})
    readonly property var stats: h.stats || ({})
    property string recentTab: "played"
    property bool singlesTab: false
    property int pickIndex: 0
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    // Chart colour: the highlight pulled toward the text colour, so bars stay readable on a pale highlight.
    readonly property color accent: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
    readonly property real cellWidth: compact ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 10.5

    function reload() { Roon.loadHome(); }
    actions: [
        Kirigami.Action { text: "Discover"; icon.name: "compass"; displayHint: Kirigami.DisplayHint.KeepVisible; onTriggered: root.showPage("discover") }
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

    Component.onCompleted: {
        Roon.loadHome();
        if (Roon.listenLaterOnHome)
            Roon.loadList("listenlater");
    }
    Connections {
        target: Roon
        function onPrefsChanged() { if (Roon.listenLaterOnHome) Roon.loadList("listenlater"); }
    }

    // A card behind a section: rounded, Kirigami's card colours.
    component Panel: Kirigami.AbstractCard {
        Layout.fillWidth: true
    }

    ColumnLayout {
        width: page.width - Kirigami.Units.largeSpacing * 2
        spacing: Kirigami.Units.gridUnit * 1.5

        // ---------------------------------------------------------------- library tiles
        GridLayout {
            Layout.fillWidth: true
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
                            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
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

        // ---------------------------------------------------------------- Recent activity
        Shelf {
            id: recent
            Layout.fillWidth: true
            showArrows: !page.compact
            title: "Recent activity"
            showMore: true
            itemWidth: page.cellWidth
            itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 4
            model: page.recentTab === "played" ? (page.h.recentPlayed || []) : (page.h.recentAdded || [])
            visible: (page.h.recentPlayed || []).length + (page.h.recentAdded || []).length > 0
            onMore: root.openHomeMore(page.recentTab === "played" ? "recentPlayed" : "recentAdded", "Recent activity")
            PageTabs {
                currentId: page.recentTab
                tabs: [{ id: "played", label: "Played" }, { id: "added", label: "Added" }]
                onSelected: id => page.recentTab = id
            }
            delegate: AlbumCell {
                id: rc
                required property var modelData
                width: recent.itemWidth
                imageKey: modelData.image || ""
                title: modelData.title || ""
                subtitle: modelData.kind === "track" ? "on " + (modelData.detail || "") : (modelData.artist || modelData.subtitle || "")
                // "Played today" / "Added 11 days ago" where Home says when, else the album's format line.
                detail: modelData.kind === "track" ? "by " + (modelData.subtitle || "") : (modelData.when || modelData.format || "")
                compilation: !!modelData.compilation
                rating: modelData.rating === undefined ? -1 : modelData.rating
                isPick: !!modelData.isPick
                playable: (modelData.kind === "track" && !!modelData.oid) || (modelData.kind !== "track" && !!modelData.key)
                menuKind: modelData.kind === "track" ? "track" : "album"
                menuOid: modelData.oid || ""
                menuContext: "home"
                menuKey: modelData.kind === "track" ? (modelData.albumKey || "") : (modelData.key || "")
                onClicked: root.openAlbum(modelData.kind === "track" ? modelData.albumKey : modelData.key)
                onPlayClicked: {
                    if (modelData.kind === "track")
                        Roon.trackAction(modelData.oid, "now");
                    else
                        Roon.playAlbum(modelData.key, "now");
                }
            }
        }

        // ---------------------------------------------------------------- Listen Later (Settings: Show on Home)
        ColumnLayout {
            id: laterSection
            Layout.fillWidth: true
            visible: Roon.listenLaterOnHome
            spacing: Kirigami.Units.smallSpacing
            readonly property var rows: Roon.list("listenlater")
            RowLayout {
                Layout.fillWidth: true
                Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Listen Later" }
                Controls.ToolButton { text: "More"; onClicked: root.showPage("listenlater") }
            }
            Panel {
                visible: laterSection.rows.count === 0
                contentItem: Kirigami.PlaceholderMessage {
                    text: "You're all caught up"
                    explanation: "Go find more stuff to add to Listen Later"
                    icon.name: "chronometer"
                }
            }
            Shelf {
                id: laterShelf
            showArrows: !page.compact
                Layout.fillWidth: true
                title: ""
                visible: laterSection.rows.count > 0
                itemWidth: page.cellWidth
                itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 3
                model: laterSection.rows
                delegate: AlbumCell {
                    required property var model
                    width: laterShelf.itemWidth
                    circle: model.kind === "artist"
                    imageKey: model.image || ""
                    title: model.title || ""
                    subtitle: model.subtitle || ""
                    playable: model.kind === "album"
                    menuKind: model.kind === "album" || model.kind === "artist" ? model.kind : ""
                    menuOid: model.oid || ""
                    menuContext: "home"
                    menuKey: model.key || ""
                    onClicked: Router.go(model.kind === "album" ? "album" : model.kind === "artist" ? "artist" : "", model.key)
                    onPlayClicked: Roon.playAlbum(model.key, "now")
                }
            }
        }

        // ---------------------------------------------------------------- Daily Picks
        Rectangle {
            id: picks
            Layout.fillWidth: true
            readonly property var boxes: page.h.dailyPicks || []
            readonly property var box: boxes.length > 0 ? boxes[Math.min(page.pickIndex, boxes.length - 1)] : null
            readonly property var seed: box && box.seed ? box.seed : ({})
            readonly property real cell: page.compact ? Kirigami.Units.gridUnit * 8.5 : Kirigami.Units.gridUnit * 10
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
                        text: picks.box && picks.box.date ? Qt.formatDate(new Date(picks.box.date), "MMMM d").toUpperCase() : ""
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Kirigami.Heading { level: 1; text: "Daily Picks" }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: !picks.box ? "" : picks.box.reason === "new_release" ? "New release today"
                              : "Because you recently played " + (picks.seed.title || picks.seed.name || "")
                    }
                    RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Layout.topMargin: Kirigami.Units.smallSpacing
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
                    model: picks.box ? (picks.box.albums || []) : []
                    delegate: AlbumCell {
                        required property var modelData
                        width: picks.cell
                        imageKey: modelData.image || ""
                        title: modelData.title || ""
                        subtitle: modelData.artist || ""
                        detail: modelData.format || ""
                        compilation: !!modelData.compilation
                        rating: modelData.rating === undefined ? -1 : modelData.rating
                        isPick: !!modelData.isPick
                        playable: !!modelData.key
                        menuKind: "album"
                        menuOid: modelData.oid || ""
                        menuContext: "home"
                        menuKey: modelData.key
                        onClicked: root.openAlbum(modelData.key)
                        onPlayClicked: Roon.playAlbum(modelData.key, "now")
                    }
                }
            }
        }

        // ---------------------------------------------------------------- New releases for you
        Shelf {
            id: releases
            Layout.fillWidth: true
            showArrows: !page.compact
            title: "New releases for you"
            showMore: true
            onMore: root.openHomeMore(page.singlesTab ? "newSingles" : "newAlbums", "New releases for you")
            itemWidth: Math.min(Kirigami.Units.gridUnit * 21, page.width - Kirigami.Units.gridUnit * 3)
            itemHeight: Kirigami.Units.gridUnit * 9.5
            model: page.singlesTab ? (page.h.newSingles || []) : (page.h.newAlbums || [])
            visible: (page.h.newAlbums || []).length + (page.h.newSingles || []).length > 0
            PageTabs {
                currentId: page.singlesTab ? "singles" : "albums"
                tabs: [{ id: "albums", label: "Albums" }, { id: "singles", label: "Singles" }]
                onSelected: id => page.singlesTab = (id === "singles")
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
                onClicked: root.openAlbum(modelData.key)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: 2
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
                    Controls.ToolTip.visible: hovered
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
                    Controls.ToolTip.visible: hovered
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
                onClicked: root.openPlaylist(modelData.oid)
                onPlayClicked: Roon.playHome("playlist", modelData.oid)
            }
        }

        // ---------------------------------------------------------------- Recent listening
        Panel {
            readonly property var l: page.h.listening || null
            visible: l !== null && (l.weeks || []).length > 0
            contentItem: GridLayout {
                columns: page.compact ? 1 : 2
                columnSpacing: Kirigami.Units.gridUnit * 2
                rowSpacing: Kirigami.Units.largeSpacing
                ColumnLayout {
                    Layout.preferredWidth: page.compact ? -1 : Kirigami.Units.gridUnit * 13
                    Layout.fillWidth: page.compact
                    Layout.alignment: Qt.AlignVCenter
                    spacing: 0
                    Kirigami.Heading { level: 2; text: "Recent listening" }
                    Kirigami.Heading {
                        level: 1
                        text: page.fmtHm(page.h.listening ? page.h.listening.total : 0)
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: "time listened last 4 weeks"
                        wrapMode: Text.WordWrap
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
                ColumnLayout {
                    id: weeksCol
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    readonly property real dot: Kirigami.Units.gridUnit * 1.3
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !page.compact
                        Item { Layout.fillWidth: true }
                        Repeater {
                            model: ["M", "T", "W", "T", "F", "S", "S"]
                            delegate: Controls.Label {
                                required property string modelData
                                Layout.preferredWidth: weeksCol.dot
                                horizontalAlignment: Text.AlignHCenter
                                text: modelData
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                    }
                    Repeater {
                        model: page.h.listening ? (page.h.listening.weeks || []) : []
                        delegate: RowLayout {
                            id: wk
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: weeksCol.dot
                                Rectangle {
                                    id: bar
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: Kirigami.Units.smallSpacing * 2
                                    radius: height / 2
                                    width: Math.max(height, (parent.width - barText.implicitWidth - Kirigami.Units.largeSpacing) * (Number(wk.modelData.minutes) || 0) / Math.max(1, Number(page.h.listening.maxWeek) || 1))
                                    color: page.accent
                                }
                                Controls.Label {
                                    id: barText
                                    anchors.left: bar.right
                                    anchors.leftMargin: Kirigami.Units.smallSpacing
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: page.fmtHm(wk.modelData.minutes)
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                }
                            }
                            Repeater {
                                model: !page.compact ? (wk.modelData.days || []) : []
                                delegate: Item {
                                    required property var modelData
                                    Layout.preferredWidth: weeksCol.dot
                                    Layout.preferredHeight: weeksCol.dot
                                    Rectangle {
                                        readonly property real f: (Number(modelData) || 0) / Math.max(1, Number(page.h.listening.maxDay) || 1)
                                        anchors.centerIn: parent
                                        width: f > 0 ? Math.round(weeksCol.dot * (0.3 + 0.6 * Math.sqrt(f))) : Kirigami.Units.smallSpacing
                                        height: width
                                        radius: width / 2
                                        color: f > 0 ? page.accent : Kirigami.Theme.disabledTextColor
                                        opacity: f > 0 ? 1 : 0.35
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
            visible: s !== null && ((s.artists || []).length + (s.albums || []).length + (s.genres || []).length) > 0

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

                // Genres: a donut of shares, tints of the accent in descending steps.
                Kirigami.AbstractCard {
                    id: genreCard
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    readonly property var genres: statsSection.s ? (statsSection.s.genres || []) : []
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
                        Flow {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.largeSpacing
                            Repeater {
                                model: genreCard.genres
                                delegate: RowLayout {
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
                                    Controls.Label {
                                        text: modelData.title || ""
                                        color: Kirigami.Theme.disabledTextColor
                                        font: Ui.smallFont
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
                                            spacing: 2
                                            RowLayout {
                                                Layout.fillWidth: true
                                                Controls.Label {
                                                    Layout.fillWidth: true
                                                    text: tr.modelData.title || ""
                                                    elide: Text.ElideRight
                                                    font.weight: Font.DemiBold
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

        // ---------------------------------------------------------------- Popular local stations
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            visible: (page.h.stations || []).length > 0
            RowLayout {
                Layout.fillWidth: true
                Kirigami.Heading { Layout.fillWidth: true; level: 2; text: "Popular local stations"; elide: Text.ElideRight }
                Controls.ToolButton { text: "More live radio"; onClicked: root.showPage("liveradio") }
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.largeSpacing
                Repeater {
                    model: page.h.stations || []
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
                onClicked: root.openArtist(modelData.key)
            }
        }

        // ---------------------------------------------------------------- Genres for you
        ColumnLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            visible: (page.h.featured || []).length > 0
            Kirigami.Heading { level: 2; text: "Genres for you" }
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
                            Controls.Label {
                                text: feat.modelData.label || ""
                                font.weight: Font.DemiBold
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
                                circle: feat.modelData.kind === "collaboration"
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

        // ---------------------------------------------------------------- TIDAL playlists
        Shelf {
            id: tidalLists
            showArrows: !page.compact
            readonly property var feed: (Roon.services || []).some(s => s.id === "tidal") ? Roon.shelf("tidal", "GetRecommendedPlaylists") : null
            Layout.fillWidth: true
            title: "TIDAL playlists"
            visible: !!feed && feed.count > 0
            itemWidth: page.cellWidth
            itemHeight: page.cellWidth + Kirigami.Units.gridUnit * 3
            model: feed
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
