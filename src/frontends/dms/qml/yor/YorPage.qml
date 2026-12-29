import QtQuick
import Loom
import "Yor.js" as Y
import qs.DCommon.Common

// One page of Year On Record drawn from loomd's data (docs/ipc-protocol.md "Year On Record"): the story's page and, with
// `card`, the picture that is shared. Everything is sized by `u`, so a card is the phone page drawn bigger.
Item {
    id: pg
    property var page: ({})
    property bool card: false
    property bool feed: false         // the 4:5 card: less room, fewer rows
    property bool tall: false         // one column
    property real u: 1
    property real roomW: width
    property real roomH: height           // the room there is; a longer page scrolls in the story and is scaled down on a card
    property int pending: 0           // pictures still loading
    readonly property var c: Y.scheme(page.kind, Theme)
    readonly property var body: loader.item
    // loomd's state of the three actions
    property var state3: ({})
    signal savePlaylist
    signal play
    signal listenLater

    function s(px) { return Math.round(px * u); }
    function f(px) { return Math.round(px * u * (card ? 1 : Style.fontScale * Ui.textScale)); }
    function pick(wide, narrow) { return tall ? narrow : wide; }
    readonly property bool known: !!kinds[page.kind]
    readonly property var kinds: ({
        opening: opening, timeWellSpent: timeWellSpent, topArtist: topArtist, soundedLike: soundedLike, yourComposer: yourComposer,
        creditedPerformer: creditedPerformer, genres: genres, shelf: shelf, startToFinish: startToFinish, biggestMonth: biggestMonth,
        soundOfYourYear: soundOfYourYear, topAlbums: topAlbums, topTracks: topTracks, forNext: forNext, endCredits: endCredits
    })
    implicitHeight: loader.item ? loader.item.implicitHeight : 0
    Loader { id: loader; width: pg.roomW; sourceComponent: pg.kinds[pg.page.kind] || null }

    component Eyebrow: Rectangle {
        property var k
        width: Math.min(label.implicitWidth + k.s(28), k.roomW)
        height: k.s(k.pick(34, 28))
        radius: height / 2
        color: k.c.fill
        YorText { id: label; k: parent.k; anchors.centerIn: parent; px: k.pick(15, 13); strong: true; tint: k.c.accent; value: k.page.eyebrow || ""; wrapMode: Text.NoWrap; lineHeight: 1 }
    }
    // A name with its time at the end of the line.
    component Heading2: Item {
        id: h2
        property var k
        property string name
        property string end
        width: parent ? parent.width : 0
        height: Math.max(l.height, r.height)
        YorText { id: l; k: h2.k; width: parent.width - (r.visible ? r.width + h2.k.s(16) : 0); px: h2.k.pick(20, 16); strong: true; value: h2.name }
        YorText { id: r; k: h2.k; anchors.right: parent.right; px: h2.k.pick(20, 16); strong: true; tint: h2.k.c.accent; value: h2.end; wrapMode: Text.NoWrap }
    }

    Component {
        id: opening
        YorSplit {
            id: sp
            k: pg
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(88, 52); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(26, 18); value: (pg.page.lines || []).join("\n") }
            YorText { k: pg; width: parent.width; px: pg.pick(19, 15); quiet: true; value: pg.page.began || "" }
            art: YorWall { k: pg; w: sp.artW; h: Math.max(sp.artH, pg.tall ? sp.artW * 0.8 : 0); heroes: true; items: pg.page.albums || [] }
        }
    }
    Component {
        id: timeWellSpent
        YorSplit {
            id: sp
            k: pg
            Eyebrow { k: pg }
            Column {
                width: parent.width
                YorText { k: pg; width: parent.width; px: pg.pick(168, 116); display: true; tint: pg.c.accent; value: pg.page.minutesText || ""; wrapMode: Text.NoWrap; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 20 }
                YorText { k: pg; width: parent.width; px: pg.pick(32, 22); strong: true; value: pg.page.unit || "" }
            }
            YorText { k: pg; width: parent.width; px: pg.pick(20, 15); quiet: true; value: pg.page.comparison || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(38, 26); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(18, 14); value: [pg.page.days, pg.page.streak].filter(t => !!t).join("\n") }
            art: YorMonths { k: pg; w: sp.artW; calendar: pg.page.calendar || ({}) }
        }
    }
    Component {
        id: topArtist
        YorSplit {
            id: sp
            k: pg
            Eyebrow { k: pg }
            YorPhoto { visible: pg.tall; k: pg; size: pg.roomW * (pg.feed ? 0.46 : pg.card ? 0.86 : 0.62); image: pg.page.image || ""; name: pg.page.name || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(84, 48); display: true; value: pg.page.name || "" }
            Column {
                width: parent.width
                YorText { k: pg; width: parent.width; px: pg.pick(60, 42); display: true; tint: pg.c.accent; value: pg.page.time || "" }
                YorText { k: pg; width: parent.width; px: pg.pick(20, 15); value: pg.page.share || "" }
            }
            YorText { k: pg; width: parent.width; px: pg.pick(18, 14); quiet: true; value: pg.page.discography || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(18, 14); quiet: true; value: pg.page.also || "" }
            YorWall {
                k: pg
                visible: items.length > 0
                centered: false
                w: parent.width
                h: pg.s(pg.pick(220, 190))
                maxCell: pg.s(pg.pick(112, 70))
                items: (pg.page.albums || []).concat(pg.page.more > 0 ? [{ more: pg.page.more, images: pg.page.moreImages || [] }] : [])
            }
            art: YorPhoto { visible: !pg.tall; k: pg; anchors.horizontalCenter: parent.horizontalCenter; size: Math.min(sp.artW, pg.roomH * 0.86); image: pg.page.image || ""; name: pg.page.name || "" }
        }
    }
    Component {
        id: soundedLike
        Column {
            id: col
            readonly property var albums: pg.page.albums || []
            readonly property int cols: Math.max(1, pg.tall ? Math.min(2, albums.length) : albums.length <= 6 ? albums.length : Math.ceil(albums.length / 2))
            width: pg.roomW
            spacing: pg.s(pg.pick(20, 14))
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(74, 46); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(24, 17); quiet: true; value: pg.page.line || "" }
            Item { width: 1; height: pg.s(pg.pick(20, 6)) }
            Grid {
                id: fan
                columns: col.cols
                columnSpacing: pg.s(pg.pick(44, 24))
                rowSpacing: pg.s(pg.pick(24, 18))
                readonly property real cell: Math.min((pg.roomW - pg.s(12) - columnSpacing * (columns - 1)) / columns, pg.s(pg.pick(300, 220)))
                leftPadding: pg.s(6)
                Repeater {
                    model: col.albums
                    delegate: YorTile { required property var modelData; required property int index; k: pg; album: modelData; size: fan.cell; px: pg.pick(17, 14); tilt: [-3, 2, -1.5, 3][index % 4] }
                }
            }
        }
    }
    Component {
        id: yourComposer
        YorSplit {
            id: sp
            k: pg
            readonly property var others: pg.page.others || ({})
            ratio: 0.42
            Eyebrow { k: pg }
            YorPhoto { k: pg; size: pg.s(pg.pick(210, 120)); lobes: 8; image: pg.page.image || ""; name: pg.page.name || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(72, 46); display: true; value: pg.page.name || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(22, 16); value: pg.page.line || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(18, 14); quiet: true; value: pg.page.hook || "" }
            art: [
                Repeater {
                    model: pg.page.performers || []
                    delegate: Column {
                        id: perf
                        required property var modelData
                        readonly property int n: (modelData.albums || []).length
                        width: sp.artW
                        spacing: pg.s(12)
                        Heading2 { k: pg; name: perf.modelData.name || ""; end: perf.modelData.time || "" }
                        Flow {
                            width: parent.width
                            spacing: pg.s(14)
                            Repeater {
                                model: perf.modelData.albums || []
                                delegate: YorTile {
                                    required property var modelData
                                    k: pg; album: modelData; names: false; extra: modelData.work || ""; px: pg.pick(15, 12)
                                    size: Math.min(pg.s((pg.page.performers || []).length > 2 ? pg.pick(110, 84) : pg.pick(190, 120)), (sp.artW - pg.s(14) * 2) / 3)
                                }
                            }
                        }
                    }
                },
                Column {
                    visible: !!sp.others.name
                    width: sp.artW
                    Heading2 { k: pg; name: sp.others.name || ""; end: sp.others.time || "" }
                    YorText { k: pg; width: parent.width; px: pg.pick(16, 13); quiet: true; value: sp.others.detail || "" }
                }
            ]
        }
    }
    Component {
        id: creditedPerformer
        YorSplit {
            id: sp
            k: pg
            ratio: 0.42
            Eyebrow { k: pg }
            YorPhoto { k: pg; size: pg.s(pg.pick(230, 130)); lobes: 9; image: pg.page.image || ""; name: pg.page.name || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(72, 46); display: true; value: pg.page.name || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(24, 17); value: pg.page.line || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(18, 14); quiet: true; value: pg.page.summary || "" }
            art: Repeater {
                model: pg.page.groups || []
                delegate: Column {
                    id: grp
                    required property var modelData
                    width: sp.artW
                    spacing: pg.s(12)
                    YorText { k: pg; width: parent.width; px: pg.pick(22, 17); strong: true; value: grp.modelData.label || "" }
                    Flow {
                        width: parent.width
                        spacing: pg.s(16)
                        Repeater {
                            model: grp.modelData.albums || []
                            delegate: YorTile { required property var modelData; k: pg; album: modelData; px: pg.pick(15, 12); size: Math.floor(Math.min(pg.s(pg.pick(190, 116)), (sp.artW - pg.s(16) * 2) / 3)) }
                        }
                    }
                }
            }
        }
    }
    component GenreBars: Column {
        id: bars
        property var k
        readonly property var rows: (k.page.rest || []).concat(k.page.othersShare > 0 ? [{ name: "Everything else", share: k.page.othersShare }] : [])
        readonly property real most: Math.max(1, ...rows.map(r => r.share), ...(k.page.top || []).map(r => r.share))
        visible: rows.length > 0
        spacing: k.s(10)
        Repeater {
            model: bars.rows
            delegate: Item {
                id: gb
                required property var modelData
                width: bars.width
                height: Math.max(nm.height, bars.k.s(18))
                YorText { id: nm; k: bars.k; width: parent.width * 0.42; anchors.verticalCenter: parent.verticalCenter; px: bars.k.pick(17, 14); value: gb.modelData.name }
                Rectangle {
                    x: parent.width * 0.45
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.max(height, (parent.width * 0.55 - bars.k.s(52)) * gb.modelData.share / bars.most)
                    height: bars.k.s(bars.k.pick(14, 11))
                    radius: height / 2
                    color: bars.k.c.accent
                    YorText { k: bars.k; anchors.left: parent.right; anchors.leftMargin: bars.k.s(10); anchors.verticalCenter: parent.verticalCenter; px: bars.k.pick(17, 14); strong: true; value: gb.modelData.share + "%"; wrapMode: Text.NoWrap }
                }
            }
        }
    }
    Component {
        id: genres
        YorSplit {
            id: sp
            k: pg
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(60, 34); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(20, 15); quiet: true; value: pg.page.line || "" }
            Item { visible: !pg.tall; width: 1; height: pg.s(6) }
            GenreBars { k: pg; visible: !pg.tall && rows.length > 0; width: parent.width }
            artSpacing: pg.s(pg.pick(18, 12))
            art: [
                Repeater {
                    model: pg.page.top || []
                    delegate: Rectangle {
                        id: gcard
                        required property var modelData
                        required property int index
                        readonly property real pic: pg.s(pg.pick(170, pg.feed ? 72 : 92))
                        width: sp.artW
                        height: Math.max(pic, gt.height) + pg.s(pg.pick(32, 24))
                        radius: Style.cornerRadiusXL * pg.u
                        // Each of the three in the colours of another kind of page.
                        readonly property var own: Y.scheme(["opening", "topArtist", "yourComposer"][index], Theme)
                        color: own.bg
                        readonly property color ink: own.fg
                        YorCover { id: gp; k: pg; x: pg.s(pg.pick(16, 12)); anchors.verticalCenter: parent.verticalCenter; size: gcard.pic; circle: !!gcard.modelData.round; named: true; album: ({ image: gcard.modelData.image, title: gcard.modelData.album || gcard.modelData.name, artist: gcard.modelData.artist }) }
                        Column {
                            id: gt
                            anchors.left: gp.right
                            anchors.leftMargin: pg.s(pg.pick(24, 14))
                            anchors.right: gs.left
                            anchors.rightMargin: pg.s(10)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: pg.s(2)
                            YorText { k: pg; width: parent.width; px: pg.pick(36, 22); display: true; tint: gcard.ink; value: gcard.modelData.name }
                            YorText { k: pg; width: parent.width; px: pg.pick(18, 14); strong: true; tint: gcard.ink; value: gcard.modelData.artist || "" }
                            YorText { k: pg; width: parent.width; px: pg.pick(16, 13); tint: Style.withAlpha(gcard.ink, 0.8); value: gcard.modelData.album || "" }
                        }
                        YorText { id: gs; k: pg; anchors.right: parent.right; anchors.rightMargin: pg.s(pg.pick(28, 16)); anchors.verticalCenter: parent.verticalCenter; px: pg.pick(72, 38); display: true; tint: gcard.ink; value: gcard.modelData.share + "%"; wrapMode: Text.NoWrap }
                    }
                },
                Item { visible: pg.tall; width: 1; height: pg.s(4) },
                GenreBars { k: pg; visible: pg.tall && rows.length > 0; width: sp.artW }
            ]
        }
    }
    Component {
        id: shelf
        YorSplit {
            id: sp
            k: pg
            ratio: 0.36
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(72, 42); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(22, 16); quiet: true; value: pg.page.line || "" }
            art: YorWall { k: pg; w: sp.artW; h: pg.tall && !pg.card ? Math.max(sp.artH, sp.artW * Math.ceil(items.length / 5) / 5) : sp.artH; items: (pg.page.tiles || []).concat(pg.page.more > 0 ? [{ more: pg.page.more }] : []) }
        }
    }
    Component {
        id: startToFinish
        YorSplit {
            id: sp
            k: pg
            ratio: 0.38
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(64, 40); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(22, 16); quiet: true; value: pg.page.line || "" }
            art: YorWall { k: pg; w: sp.artW; h: pg.tall && !pg.card ? Math.max(sp.artH, sp.artW * (items.length + 9) / 36) : sp.artH; heroes: true; items: (pg.page.albums || []).concat(pg.page.more > 0 ? [{ more: pg.page.more }] : []) }
        }
    }
    Component {
        id: biggestMonth
        YorSplit {
            id: sp
            k: pg
            ratio: 0.52
            readonly property var cal: pg.page.calendar || ({})
            readonly property int firstDay: Qt.locale().firstDayOfWeek % 7
            readonly property int blanks: (new Date(cal.year || 2000, (cal.month || 1) - 1, 1).getDay() - firstDay + 7) % 7
            readonly property int days: cal.month ? new Date(cal.year, cal.month, 0).getDate() : 0
            Eyebrow { k: pg }
            Column {
                width: parent.width
                YorText { k: pg; width: parent.width; px: pg.pick(132, 84); display: true; tint: pg.c.accent; value: pg.page.month || "" }
                YorText { k: pg; width: parent.width; px: pg.pick(42, 28); display: true; value: pg.page.headline || "" }
            }
            YorText { k: pg; width: parent.width; px: pg.pick(22, 16); value: pg.page.line || "" }
            Row {
                id: three
                readonly property int n: Math.max(1, (pg.page.albums || []).length)
                visible: (pg.page.albums || []).length > 0
                spacing: pg.s(pg.pick(20, 12))
                Repeater {
                    model: pg.page.albums || []
                    delegate: YorTile { required property var modelData; k: pg; album: modelData; extra: modelData.time || ""; px: pg.pick(15, 12); size: Math.floor(Math.min(pg.s(pg.pick(180, 160)), (sp.leadW - three.spacing * (three.n - 1)) / three.n)) }
                }
            }
            YorText { k: pg; width: parent.width; px: pg.pick(16, 13); quiet: true; value: pg.page.note || "" }
            art: Rectangle {
                visible: sp.days > 0
                width: Math.min(sp.artW, pg.card ? pg.roomW * (pg.feed ? 0.62 : 0.86) : pg.s(560))
                anchors.horizontalCenter: parent.horizontalCenter
                height: calCol.height + pg.s(pg.pick(28, 18)) * 2
                radius: Style.cornerRadiusXL * pg.u
                color: pg.c.fill
                Column {
                    id: calCol
                    readonly property real cell: width / 7
                    x: pg.s(pg.pick(28, 18)); y: x
                    width: parent.width - x * 2
                    spacing: pg.s(6)
                    Row {
                        Repeater {
                            model: 7
                            delegate: Item {
                                required property int index
                                width: calCol.cell; height: pg.s(pg.pick(28, 22))
                                YorText { k: pg; anchors.centerIn: parent; px: pg.pick(15, 12); strong: true; quiet: true; value: "SMTWTFS".charAt((index + sp.firstDay) % 7) }
                            }
                        }
                    }
                    Grid {
                        columns: 7
                        Repeater {
                            model: sp.blanks + sp.days
                            delegate: Item {
                                id: dd
                                required property int index
                                readonly property int day: index - sp.blanks + 1
                                readonly property bool lit: Array.from(sp.cal.played || []).indexOf(day) >= 0
                                width: calCol.cell; height: calCol.cell
                                Rectangle { visible: dd.day > 0 && dd.lit; anchors.centerIn: parent; width: parent.width * 0.84; height: width; radius: width / 2; color: pg.c.accent }
                                YorText { visible: dd.day > 0; k: pg; anchors.centerIn: parent; px: pg.pick(18, 14); strong: dd.lit; tint: dd.lit ? pg.c.onAccent : pg.c.soft; value: String(dd.day) }
                            }
                        }
                    }
                    YorText { k: pg; width: parent.width; horizontalAlignment: Text.AlignHCenter; px: pg.pick(15, 12); quiet: true; value: pg.page.through || "" }
                }
            }
        }
    }
    Component {
        id: soundOfYourYear
        YorSplit {
            id: sp
            k: pg
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(76, 46); display: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(24, 18); value: pg.page.line || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(16, 13); quiet: true; value: pg.page.note || "" }
            artSpacing: pg.s(pg.pick(40, 26))
            art: Repeater {
                model: pg.page.bars || []
                delegate: Column {
                    id: bar
                    required property var modelData
                    readonly property var parts: (modelData.parts || []).filter(p => p.share > 0)
                    width: sp.artW
                    spacing: pg.s(8)
                    Item {
                        width: parent.width
                        height: Math.max(bl.height, bs.height)
                        YorText { id: bl; k: pg; anchors.bottom: parent.bottom; anchors.bottomMargin: pg.s(6); px: pg.pick(24, 18); strong: true; value: bar.modelData.label }
                        YorText { id: bs; k: pg; anchors.right: parent.right; px: pg.pick(72, 48); display: true; tint: pg.c.accent; value: bar.modelData.share + "%" }
                    }
                    Rectangle {
                        id: track
                        width: parent.width
                        height: pg.s(pg.pick(36, 24))
                        radius: height / 2
                        color: pg.c.fill
                        Row {
                            spacing: pg.s(3)
                            Repeater {
                                model: bar.parts
                                delegate: Rectangle {
                                    required property var modelData
                                    required property int index
                                    readonly property bool last: index === bar.parts.length - 1
                                    readonly property real end: track.height / 2
                                    width: Math.max(track.height * 0.6, (track.width - pg.s(3)) * modelData.share / 100)
                                    height: track.height
                                    topLeftRadius: index === 0 ? Math.min(end, width / 2) : pg.s(4)
                                    bottomLeftRadius: topLeftRadius
                                    topRightRadius: last ? Math.min(end, width / 2) : pg.s(4)
                                    bottomRightRadius: topRightRadius
                                    color: modelData.label === (pg.page.sources || [])[0] ? pg.c.accent : Qt.tint(pg.c.bg, Style.withAlpha(pg.c.accent, 0.5))
                                }
                            }
                        }
                    }
                    Flow {
                        width: parent.width
                        spacing: pg.s(20)
                        Repeater {
                            model: bar.parts
                            delegate: Row {
                                id: key
                                required property var modelData
                                spacing: pg.s(8)
                                Rectangle { width: pg.s(12); height: width; radius: width / 2; anchors.verticalCenter: parent.verticalCenter; color: key.modelData.label === (pg.page.sources || [])[0] ? pg.c.accent : Qt.tint(pg.c.bg, Style.withAlpha(pg.c.accent, 0.5)) }
                                YorText { k: pg; px: pg.pick(16, 13); quiet: true; value: key.modelData.label + (bar.parts.length > 1 ? " " + key.modelData.share + "%" : "") }
                            }
                        }
                    }
                }
            }
        }
    }
    Component {
        id: topAlbums
        YorSplit {
            id: sp
            k: pg
            readonly property var albums: pg.page.albums || []
            readonly property var first: albums[0] || ({})
            ratio: 0.44
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(46, 34); display: true; value: pg.page.headline || "" }
            YorCover { k: pg; album: sp.first; named: true; size: Math.min(sp.leadW, pg.s(pg.pick(330, pg.feed ? 170 : 240))) }
            Column {
                width: parent.width
                spacing: pg.s(2)
                YorText { k: pg; width: parent.width; px: pg.pick(36, 26); display: true; value: sp.first.title || "" }
                YorText { k: pg; width: parent.width; px: pg.pick(18, 15); quiet: true; value: sp.first.artist || "" }
                YorText { k: pg; width: parent.width; px: pg.pick(24, 18); strong: true; tint: pg.c.accent; value: sp.first.time || "" }
                YorText { k: pg; width: parent.width; px: pg.pick(16, 13); quiet: true; value: sp.first.note || "" }
            }
            artSpacing: pg.s(pg.pick(20, 12))
            art: Repeater {
                model: sp.albums.slice(1)
                delegate: Item {
                    id: ar
                    required property var modelData
                    required property int index
                    width: sp.artW
                    height: Math.max(ac.height, at.height)
                    YorText { id: an; k: pg; width: pg.s(pg.pick(56, 30)); anchors.verticalCenter: parent.verticalCenter; px: pg.pick(48, 28); display: true; tint: pg.c.accent; value: String(ar.index + 2) }
                    YorCover { id: ac; k: pg; anchors.left: an.right; anchors.verticalCenter: parent.verticalCenter; size: pg.s(pg.pick(140, 72)); album: ar.modelData; named: true }
                    Column {
                        id: at
                        anchors.left: ac.right
                        anchors.leftMargin: pg.s(pg.pick(24, 14))
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        YorText { k: pg; width: parent.width; px: pg.pick(22, 16); strong: true; value: ar.modelData.title || "" }
                        YorText { k: pg; width: parent.width; px: pg.pick(17, 14); quiet: true; value: ar.modelData.artist || "" }
                        YorText { k: pg; width: parent.width; px: pg.pick(17, 14); strong: true; tint: pg.c.accent; value: ar.modelData.time || "" }
                    }
                }
            }
        }
    }
    component TrackRow: Item {
        id: tr
        property var k
        property var track: ({})
        height: tc.height
        YorText { id: rk; k: tr.k; width: tr.k.s(tr.k.pick(34, 30)); px: tr.k.pick(20, 17); display: true; tint: tr.k.c.accent; value: String(tr.track.rank || "") }
        Column {
            id: tc
            anchors.left: rk.right
            anchors.right: pl.left
            anchors.rightMargin: tr.k.s(10)
            YorText { k: tr.k; width: parent.width; px: tr.k.pick(15, 14); strong: true; value: tr.track.title || "" }
            YorText { k: tr.k; width: parent.width; px: tr.k.pick(13, 12); quiet: true; value: tr.track.artist || "" }
        }
        YorText { id: pl; k: tr.k; anchors.right: parent.right; px: tr.k.pick(14, 13); quiet: true; value: tr.track.plays || ""; wrapMode: Text.NoWrap }
    }
    Component {
        id: topTracks
        YorSplit {
            id: sp
            k: pg
            readonly property var tracks: pg.page.tracks || []
            readonly property var first: tracks[0] || ({})
            readonly property var others: pg.card ? tracks.slice(1, pg.feed ? 6 : 10) : tracks.slice(1)
            readonly property int perCol: pg.tall ? others.length : Math.ceil(others.length / 2)
            readonly property var pl: pg.state3.playlist || ({})
            readonly property var play: pg.state3.play || ({})
            ratio: 0.36
            Eyebrow { k: pg }
            YorCover { k: pg; album: sp.first; named: true; size: Math.min(sp.leadW, pg.s(pg.pick(300, pg.feed ? 150 : 200))) }
            Column {
                width: parent.width
                spacing: pg.s(2)
                YorText { k: pg; width: parent.width; px: pg.pick(52, 36); display: true; value: sp.first.title || "" }
                YorText { k: pg; width: parent.width; px: pg.pick(18, 15); quiet: true; value: Ui.titleBy(sp.first.album ? sp.first.album : "", sp.first.artist || "") }
            }
            YorText { k: pg; width: parent.width; px: pg.pick(20, 15); strong: true; tint: pg.c.accent; value: pg.page.line || "" }
            Flow {
                visible: !pg.card
                width: parent.width
                spacing: Style.spacingS
                LoomButton {
                    variant: "filled"; backgroundColor: pg.c.accent; textColor: pg.c.onAccent; iconName: "play_arrow"; text: "Play"
                    enabled: sp.play.state !== "busy" && !!pg.page.canSave
                    visible: !!pg.page.canSave
                    onClicked: pg.play()
                }
                LoomButton {
                    variant: "outlined"; textColor: pg.c.fg; border.color: pg.c.soft
                    visible: !!pg.page.canSave
                    iconName: sp.pl.state === "saved" ? "check" : sp.pl.state === "failed" ? "error" : "playlist_add"
                    text: sp.pl.text || "Save as a playlist"
                    enabled: sp.pl.state !== "busy" && sp.pl.state !== "saved"
                    onClicked: pg.savePlaylist()
                }
            }
            LineText { visible: !pg.card && text !== ""; width: parent.width; text: sp.play.state === "failed" ? sp.play.text || "" : ""; color: Style.error; wrapMode: Text.Wrap; elide: Text.ElideNone }
            art: Row {
                spacing: pg.s(32)
                Repeater {
                    model: pg.tall ? 1 : 2
                    delegate: Column {
                        id: tcol
                        required property int index
                        width: pg.tall ? sp.artW : (sp.artW - pg.s(32)) / 2
                        spacing: pg.s(pg.pick(13, 12))
                        Repeater { model: sp.others.slice(tcol.index * sp.perCol, (tcol.index + 1) * sp.perCol); delegate: TrackRow { required property var modelData; k: pg; track: modelData; width: tcol.width } }
                    }
                }
            }
        }
    }
    Component {
        id: forNext
        YorSplit {
            id: sp
            k: pg
            readonly property var album: pg.page.album || ({})
            readonly property var later: pg.state3.listenLater || ({})
            readonly property real cover: pg.tall ? Math.min(sp.artW * 0.8, pg.card ? sp.artH * 0.86 : pg.s(320)) : Math.min(sp.artW * 0.86, pg.roomH * 0.74)
            Eyebrow { k: pg }
            YorText { k: pg; width: parent.width; px: pg.pick(80, 46); display: true; value: sp.album.title || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(24, 18); strong: true; value: [sp.album.artist, pg.page.year].filter(t => !!t).join(" · ") }
            YorText { k: pg; width: parent.width; px: pg.pick(22, 16); quiet: true; value: pg.page.headline || "" }
            YorText { k: pg; width: parent.width; px: pg.pick(20, 15); quiet: true; value: pg.page.reason || "" }
            LoomButton {
                visible: !pg.card && !!pg.page.canAdd
                variant: "filled"; backgroundColor: pg.c.accent; textColor: pg.c.onAccent
                iconName: sp.later.state === "added" ? "check" : sp.later.state === "failed" ? "error" : "schedule"
                text: sp.later.text || "Add to Listen Later"
                enabled: sp.later.state !== "busy" && sp.later.state !== "added"
                onClicked: pg.listenLater()
            }
            art: Item {
                width: sp.artW
                height: sp.cover * 1.16
                YorShape { anchors.centerIn: parent; width: sp.cover * 1.3; height: width; lobes: 10; depth: 0.035; color: pg.c.fill }
                YorCover { k: pg; anchors.centerIn: parent; size: sp.cover; album: sp.album; named: true; rotation: -4 }
            }
        }
    }
    Component {
        id: endCredits
        YorSplit {
            id: sp
            k: pg
            ratio: 0.44
            readonly property var months: (pg.page.months || []).slice(0, pg.feed ? 0 : 12)
            Eyebrow { k: pg; anchors.horizontalCenter: parent.horizontalCenter }
            YorText { k: pg; width: parent.width; horizontalAlignment: Text.AlignHCenter; px: pg.pick(120, pg.card ? 96 : 76); display: true; tint: pg.c.accent; value: pg.page.headline || "" }
            Repeater {
                model: pg.page.rows || []
                delegate: Row {
                    id: cr
                    required property var modelData
                    width: sp.leadW
                    spacing: pg.s(16)
                    YorText { id: role; k: pg; width: (parent.width - pg.s(16)) * 0.42; horizontalAlignment: Text.AlignRight; px: pg.pick(17, 14); quiet: true; value: cr.modelData.role || ""; topPadding: pg.s(pg.pick(6, 4)) }
                    YorText { k: pg; width: (parent.width - pg.s(16)) * 0.58; px: pg.pick(26, 20); display: true; value: cr.modelData.name || "" }
                }
            }
            art: Grid {
                id: mg
                visible: sp.months.length > 0
                columns: pg.tall ? 2 : sp.months.length > 4 ? 3 : 2
                columnSpacing: pg.s(pg.pick(28, 18))
                rowSpacing: pg.s(pg.pick(24, 18))
                Repeater {
                    model: sp.months
                    delegate: Column {
                        id: mo
                        required property var modelData
                        width: (sp.artW - mg.columnSpacing * (mg.columns - 1)) / mg.columns
                        spacing: pg.s(5)
                        YorText { k: pg; width: parent.width; px: pg.pick(20, 17); display: true; tint: pg.c.accent; value: mo.modelData.month || "" }
                        Repeater {
                            model: (mo.modelData.tracks || []).slice(0, pg.card ? 1 : 99)
                            delegate: Column {
                                id: mt
                                required property var modelData
                                width: mo.width
                                YorText { k: pg; width: parent.width; px: pg.pick(13, 13); strong: true; value: mt.modelData.title || "" }
                                YorText { k: pg; width: parent.width; px: pg.pick(12, 12); quiet: true; value: mt.modelData.artist || "" }
                            }
                        }
                    }
                }
            }
        }
    }
}
