import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One page of Year On Record (docs/ipc-protocol.md "Year On Record"), as high as its content. The story shows it in the
// window, a share card draws the same page on its own canvas with `card` set.
Item {
    id: page
    property var data_: ({})
    property bool card: false
    property bool wide: width >= 760
    property real k: 1
    property real maxH: 700                // what the window has room for: walls of covers fit themselves into it
    property alias st: style
    readonly property var kinds: ({
        opening: opening, timeWellSpent: timeWellSpent, topArtist: topArtist, soundedLike: soundedLike, yourComposer: yourComposer,
        creditedPerformer: creditedPerformer, genres: genres, shelf: shelf, startToFinish: startToFinish, biggestMonth: biggestMonth,
        soundOfYourYear: soundOfYourYear, topAlbums: topAlbums, topTracks: topTracks, forNext: forNext, endCredits: endCredits
    })
    readonly property var d: data_ || ({})
    readonly property real gapX: style.px(64)
    readonly property real gapY: style.px(card ? 22 : 26)
    implicitHeight: body.item ? body.item.implicitHeight : 0

    YearStyle {
        id: style
        theme: page
        card: page.card
        wide: page.wide
        k: page.k
        art: {
            const d = page.d, first = l => (l && l.length ? l[0].image : "") || "";
            switch (d.kind) {
            case "opening": case "soundedLike": case "startToFinish": case "biggestMonth": case "topAlbums": return first(d.albums);
            case "topArtist": return d.image || first(d.albums);
            case "yourComposer": return d.image || (d.performers && d.performers.length ? first(d.performers[0].albums) : "");
            case "creditedPerformer": return d.image || (d.groups && d.groups.length ? first(d.groups[0].albums) : "");
            case "genres": return first(d.top);
            case "shelf": return first((d.tiles || []).filter(t => !!t.image));
            case "topTracks": return first(d.tracks);
            case "forNext": return (d.album && d.album.image) || "";
            }
            return "";
        }
    }

    Loader {
        id: body
        width: parent.width
        sourceComponent: page.kinds[page.d.kind] || null
    }

    // ---- shared pieces ------------------------------------------------------------------------------------------------
    component Split: GridLayout {
        property bool wide: true
        columns: wide ? 2 : 1
        uniformCellWidths: wide
    }

    // A button that follows a {state, text} of the prop: busy, done, failed.
    component Act: RowLayout {
        id: act
        property var run: ({})
        property string label: ""
        property string symbol: ""
        property bool finished: false      // done once and for all (saved, added)
        signal go
        readonly property bool busy: run.state === "busy"
        readonly property bool failed: run.state === "failed"
        spacing: Kirigami.Units.smallSpacing
        Controls.Button {
            icon.name: act.finished ? "dialog-ok-apply" : act.symbol
            text: act.label
            enabled: !act.busy && !act.finished
            onClicked: act.go()
        }
        Controls.BusyIndicator {
            visible: act.busy
            running: visible
            implicitWidth: Kirigami.Units.iconSizes.smallMedium
            implicitHeight: implicitWidth
        }
        Kirigami.Icon {
            visible: act.failed
            source: "dialog-error-symbolic"
            color: Kirigami.Theme.negativeTextColor
            implicitWidth: Kirigami.Units.iconSizes.small
            implicitHeight: implicitWidth
        }
    }

    // ================================================================================== 1 opening
    Component {
        id: opening
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(8)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.headline || ""; size: page.st.fit(page.wide ? 78 : 50, page.d.headline, 24); strong: true }
                ColumnLayout {
                    Layout.topMargin: page.st.px(12)
                    spacing: page.st.px(2)
                    Repeater {
                        model: page.d.lines || []
                        delegate: YearText { required property string modelData; st: page.st; runs: modelData; size: page.st.px(page.wide ? 26 : 21) }
                    }
                }
                YearText { st: page.st; Layout.topMargin: page.st.px(14); runs: page.d.began || []; color: page.st.dim }
            }
            YearWall {
                st: page.st
                Layout.fillWidth: true
                Layout.preferredHeight: implicitHeight
                Layout.alignment: Qt.AlignVCenter
                tiles: page.d.albums || []
                bigs: 3
                maxCell: page.st.px(190)
                maxHeight: page.wide ? page.maxH : page.st.px(page.card ? 420 : 380)
            }
        }
    }

    // ================================================================================== 2 time well spent
    Component {
        id: timeWellSpent
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(6)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent }
                YearText {
                    st: page.st
                    runs: page.d.minutesText || ""
                    size: page.st.px(page.wide ? 132 : 88) * Math.min(1, 6 / Math.max(1, String(page.d.minutesText || "").length))
                    strong: true
                    color: page.st.accent
                    Layout.bottomMargin: -page.st.px(6)
                }
                YearText { st: page.st; runs: page.d.unit || ""; size: page.st.title; strong: true }
                YearText { st: page.st; runs: page.d.comparison || "" }
                YearText { st: page.st; Layout.topMargin: page.st.px(16); runs: page.d.headline || ""; size: page.st.px(page.wide ? 24 : 20); strong: true }
                YearText { st: page.st; runs: page.d.streak || "" }
                YearText { st: page.st; runs: page.d.days || ""; color: page.st.dim }
            }
            YearCalendar {
                st: page.st
                calendar: page.d.calendar || ({})
                columns: 4
                Layout.fillWidth: true
                Layout.maximumWidth: page.wide ? Math.max(page.st.px(300), page.maxH * 1.02) : Number.POSITIVE_INFINITY
                Layout.preferredHeight: implicitHeight
                Layout.alignment: Qt.AlignCenter
            }
        }
    }

    // ================================================================================== 3 top artist
    Component {
        id: topArtist
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(4)
                YearHero { st: page.st; who: page.d; Layout.fillWidth: true }
                YearText { st: page.st; Layout.topMargin: page.st.px(12); runs: page.d.time || ""; size: page.st.px(page.wide ? 54 : 40); strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.share || "" }
                YearText { st: page.st; Layout.topMargin: page.st.px(4); runs: page.d.also || ""; color: page.st.dim }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(18)
                YearText { st: page.st; runs: page.d.discography || []; size: page.st.px(page.wide ? 22 : 18) }
                // With their names while there are few, a wall when there are many; what was not played is faint.
                readonly property bool few: (page.d.albums || []).length <= 6 && !page.d.more
                YearRow {
                    st: page.st
                    visible: parent.few && n > 0
                    Layout.fillWidth: true
                    albums: parent.few ? page.d.albums || [] : []
                }
                YearWall {
                    st: page.st
                    visible: !parent.few
                    Layout.fillWidth: true
                    Layout.preferredHeight: implicitHeight
                    tiles: parent.few ? [] : page.d.albums || []
                    more: page.d.more || 0
                    moreImages: page.d.moreImages || []
                    bigs: 0
                    maxHeight: page.wide ? page.maxH - page.st.px(90) : page.st.px(420)
                }
            }
        }
    }

    // ================================================================================== 4 release years
    Component {
        id: soundedLike
        ColumnLayout {
            spacing: page.st.px(page.wide ? 40 : 28)
            ColumnLayout {
                spacing: page.st.px(8)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent; horizontalAlignment: page.wide ? Text.AlignHCenter : Text.AlignLeft }
                YearText {
                    st: page.st
                    runs: page.d.headline || []
                    size: page.st.fit(page.wide ? 64 : 44, page.st.plain(page.d.headline), 38)
                    strong: true
                    horizontalAlignment: page.wide ? Text.AlignHCenter : Text.AlignLeft
                }
                YearText { st: page.st; runs: page.d.line || ""; size: page.st.px(page.wide ? 20 : 17); color: page.st.dim; horizontalAlignment: page.wide ? Text.AlignHCenter : Text.AlignLeft }
            }
            YearRow {
                st: page.st
                Layout.fillWidth: true
                albums: page.d.albums || []
                fan: true
                center: true
                maxSide: Math.min(page.st.px(page.wide ? 240 : 170), page.wide ? page.maxH * 0.42 : 1e6)
                size: page.wide ? page.st.px(15) : page.st.small
            }
        }
    }

    // ================================================================================== 5 composer
    Component {
        id: yourComposer
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(12)
                YearHero { st: page.st; who: page.d; Layout.fillWidth: true }
                YearText { st: page.st; runs: page.d.line || []; size: page.st.px(page.wide ? 21 : 18) }
                YearText { st: page.st; runs: page.d.hook || [] }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(24)
                Repeater {
                    model: page.d.performers || []
                    delegate: ColumnLayout {
                        id: perf
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: page.st.px(10)
                        RowLayout {
                            spacing: page.st.px(14)
                            YearText { st: page.st; runs: perf.modelData.name || ""; size: page.st.px(page.wide ? 19 : 17); strong: true; Layout.alignment: Qt.AlignTop }
                            YearText { st: page.st; runs: perf.modelData.time || ""; size: page.st.px(page.wide ? 19 : 17); strong: true; color: page.st.accent; Layout.fillWidth: false; Layout.alignment: Qt.AlignTop }
                        }
                        YearRow {
                            st: page.st
                            Layout.fillWidth: true
                            // The performer is the heading: a cover's text is the work, else the album.
                            albums: (perf.modelData.albums || []).map(a => ({ title: a.work || a.title, artist: a.work ? a.title : "", image: a.image }))
                            maxSide: page.st.px(page.card ? 110 : 120)
                            minSide: page.st.px(90)
                        }
                    }
                }
                RowLayout {
                    visible: !!(page.d.others && page.d.others.name)
                    spacing: page.st.px(14)
                    ColumnLayout {
                        spacing: page.st.px(2)
                        YearText { st: page.st; runs: (page.d.others && page.d.others.name) || ""; strong: true }
                        YearText { st: page.st; runs: (page.d.others && page.d.others.detail) || ""; color: page.st.dim }
                    }
                    YearText { st: page.st; runs: (page.d.others && page.d.others.time) || ""; strong: true; color: page.st.accent; Layout.fillWidth: false; Layout.alignment: Qt.AlignTop }
                }
            }
        }
    }

    // ================================================================================== 6 in the credits
    Component {
        id: creditedPerformer
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(12)
                YearHero { st: page.st; who: page.d; Layout.fillWidth: true }
                YearText { st: page.st; runs: page.d.line || []; size: page.st.px(page.wide ? 21 : 18) }
                YearText { st: page.st; runs: page.d.summary || ""; color: page.st.dim }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(24)
                Repeater {
                    model: page.d.groups || []
                    delegate: ColumnLayout {
                        id: grp
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: page.st.px(10)
                        YearText { st: page.st; runs: grp.modelData.label || []; size: page.st.px(page.wide ? 19 : 17); strong: true }
                        YearRow { st: page.st; Layout.fillWidth: true; albums: grp.modelData.albums || []; maxSide: page.st.px(page.card ? 110 : 140); minSide: page.st.px(90) }
                    }
                }
            }
        }
    }

    // ================================================================================== 7 genres
    Component {
        id: genres
        ColumnLayout {
            id: gen
            spacing: page.st.px(page.wide ? 34 : 24)
            readonly property var leaders: page.d.top || []
            readonly property var rest: (page.d.rest || []).concat(page.d.othersShare ? [{ name: "Others", share: page.d.othersShare }] : [])
            readonly property real most: Math.max(1, ...leaders.map(g => g.share))
            ColumnLayout {
                spacing: page.st.px(8)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.headline || []; size: page.st.fit(page.wide ? 46 : 32, page.st.plain(page.d.headline), 70); strong: true }
                YearText { st: page.st; runs: page.d.line || []; size: page.st.px(page.wide ? 19 : 17); color: page.st.dim }
            }
            GridLayout {
                Layout.fillWidth: true
                columns: page.wide ? 3 : 1
                uniformCellWidths: page.wide
                columnSpacing: page.st.px(36)
                rowSpacing: page.st.px(16)
                Repeater {
                    model: gen.leaders
                    delegate: RowLayout {
                        id: g
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: page.st.px(18)
                        // The picture's area follows the share.
                        Item {
                            Layout.preferredWidth: page.st.px(page.wide ? 150 : 104)
                            Layout.preferredHeight: pic.side
                            YearCover {
                                id: pic
                                visible: g.modelData.round !== true
                                anchors.centerIn: parent
                                st: page.st
                                album: ({ title: g.modelData.album || g.modelData.name, artist: g.modelData.artist, image: g.modelData.round ? "" : g.modelData.image })
                                side: parent.width * (0.55 + 0.45 * Math.sqrt(g.modelData.share / gen.most))
                                caption: false
                            }
                            YearFace {
                                st: page.st
                                visible: g.modelData.round === true
                                anchors.centerIn: parent
                                width: pic.side
                                height: width
                                name: g.modelData.artist || ""
                                imageKey: g.modelData.round ? g.modelData.image || "" : ""
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: page.st.px(2)
                            YearText { st: page.st; runs: g.modelData.share + "%"; size: page.st.px(page.wide ? 46 : 34); strong: true; color: page.st.accent }
                            YearText { st: page.st; runs: g.modelData.name; size: page.st.px(page.wide ? 21 : 18); strong: true }
                            YearText { st: page.st; runs: g.modelData.artist || ""; size: page.st.small; color: page.st.dim }
                            YearText { st: page.st; runs: g.modelData.album || ""; size: page.st.small; color: page.st.dim }
                        }
                    }
                }
            }
            GridLayout {
                visible: gen.rest.length > 0
                Layout.fillWidth: true
                columns: page.wide ? 2 : 1
                uniformCellWidths: page.wide
                columnSpacing: page.gapX
                rowSpacing: page.st.px(12)
                Repeater {
                    model: gen.rest
                    delegate: ColumnLayout {
                        id: r
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: page.st.px(5)
                        RowLayout {
                            YearText { st: page.st; runs: r.modelData.name }
                            YearText { st: page.st; runs: r.modelData.share + "%"; strong: true; Layout.fillWidth: false }
                        }
                        // On the scale of the top genre, so all the shares on the page compare.
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: page.st.px(6)
                            radius: height / 2
                            color: page.st.faint
                            Rectangle { width: Math.max(height, parent.width * Math.min(1, r.modelData.share / gen.most)); height: parent.height; radius: height / 2; color: page.st.accent }
                        }
                    }
                }
            }
        }
    }

    // ================================================================================== 8 the collection, 9 start to finish
    component WallPage: ColumnLayout {
        id: wp
        required property YearStyle st
        property var d: ({})
        property var tiles: []
        property int bigs: 0
        property bool wide: true
        property real maxH: 700
        spacing: st.px(wide ? 30 : 22)
        ColumnLayout {
            id: head
            spacing: wp.st.px(8)
            YearText { st: wp.st; runs: wp.d.eyebrow || ""; size: wp.st.small; strong: true; color: wp.st.accent }
            YearText { st: wp.st; runs: wp.d.headline || []; size: wp.st.fit(wp.wide ? 46 : 32, wp.st.plain(wp.d.headline), 70); strong: true }
            YearText { st: wp.st; runs: wp.d.line || ""; size: wp.st.px(wp.wide ? 20 : 17); color: wp.st.dim }
        }
        YearWall {
            st: wp.st
            Layout.fillWidth: true
            Layout.preferredHeight: implicitHeight
            tiles: wp.tiles
            more: wp.d.more || 0
            bigs: wp.bigs
            maxHeight: Math.max(wp.st.px(260), wp.maxH - head.implicitHeight - wp.spacing)
            maxCell: wp.st.px(wp.wide ? 170 : 130)
        }
    }
    Component { id: shelf; WallPage { st: page.st; d: page.d; tiles: page.d.tiles || []; wide: page.wide; maxH: page.maxH } }
    Component { id: startToFinish; WallPage { st: page.st; d: page.d; tiles: page.d.albums || []; bigs: 3; wide: page.wide; maxH: page.maxH } }

    // ================================================================================== 10 month by month
    Component {
        id: biggestMonth
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(6)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.month || ""; size: page.st.px(page.wide ? 104 : 66) * Math.min(1, 9 / Math.max(1, String(page.d.month || "").length)); strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.headline || ""; size: page.st.title; strong: true }
                YearText { st: page.st; Layout.topMargin: page.st.px(6); runs: page.d.line || []; size: page.st.px(page.wide ? 20 : 17) }
                YearText { st: page.st; runs: page.d.through || ""; color: page.st.dim }
                YearRow { st: page.st; visible: page.wide && n > 0; Layout.fillWidth: true; Layout.topMargin: page.st.px(20); albums: page.wide ? page.d.albums || [] : []; maxSide: page.st.px(150) }
                YearText { st: page.st; visible: page.wide && text !== ""; runs: page.d.note || ""; color: page.st.dim }
            }
            YearCalendar {
                st: page.st
                calendar: page.d.calendar || ({})
                Layout.fillWidth: true
                Layout.maximumWidth: Math.min(page.st.px(page.card ? 300 : 440), page.maxH * 0.95)
                Layout.preferredHeight: implicitHeight
                Layout.alignment: Qt.AlignCenter
            }
            ColumnLayout {
                visible: !page.wide
                Layout.fillWidth: true
                spacing: page.st.px(8)
                YearRow { st: page.st; Layout.fillWidth: true; albums: page.wide ? [] : page.d.albums || [] }
                YearText { st: page.st; runs: page.d.note || ""; color: page.st.dim }
            }
        }
    }

    // ================================================================================== 11 the sound of your year
    Component {
        id: soundOfYourYear
        Split {
            id: snd
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            readonly property var sources: page.d.sources || []
            function tone(label) { return sources.indexOf(label) === 1 ? page.st.second : page.st.accent; }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(8)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.headline || ""; size: page.st.fit(page.wide ? 68 : 46, page.d.headline, 26); strong: true }
                YearText { st: page.st; runs: page.d.line || ""; size: page.st.px(page.wide ? 22 : 18) }
                YearText { st: page.st; runs: page.d.note || ""; color: page.st.dim }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(26)
                Repeater {
                    model: page.d.bars || []
                    delegate: ColumnLayout {
                        id: bar
                        required property var modelData
                        readonly property var parts: (modelData.parts || []).filter(p => p.share > 0)
                        Layout.fillWidth: true
                        spacing: page.st.px(8)
                        RowLayout {
                            YearText { st: page.st; runs: bar.modelData.label || ""; size: page.st.px(page.wide ? 22 : 19); strong: true; Layout.alignment: Qt.AlignBottom }
                            YearText { st: page.st; runs: bar.modelData.share + "%"; size: page.st.px(page.wide ? 40 : 32); strong: true; color: page.st.accent; Layout.fillWidth: false }
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: page.st.px(20)
                            radius: page.st.radius
                            color: page.st.faint
                            Row {
                                Repeater {
                                    model: bar.parts
                                    delegate: Rectangle {
                                        required property var modelData
                                        width: bar.width * modelData.share / 100
                                        height: page.st.px(20)
                                        radius: Math.min(width / 2, page.st.radius)
                                        color: snd.tone(modelData.label)
                                    }
                                }
                            }
                        }
                        Flow {
                            visible: snd.sources.length > 1 && bar.parts.length > 0
                            Layout.fillWidth: true
                            spacing: page.st.px(16)
                            Repeater {
                                model: snd.sources.length > 1 ? bar.parts : []
                                delegate: Row {
                                    required property var modelData
                                    spacing: page.st.px(6)
                                    Rectangle { width: page.st.px(10); height: width; radius: page.st.px(2); color: snd.tone(parent.modelData.label); anchors.verticalCenter: parent.verticalCenter }
                                    YearText { st: page.st; runs: parent.modelData.label + " " + parent.modelData.share + "%"; size: page.st.small; color: page.st.dim }
                                }
                            }
                        }
                    }
                }
                YearText { st: page.st; visible: snd.sources.length === 1; runs: snd.sources.length === 1 ? snd.sources[0] : ""; size: page.st.small; color: page.st.dim }
            }
        }
    }

    // ================================================================================== 12 on repeat
    Component {
        id: topAlbums
        Split {
            id: tops
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            readonly property var first: (page.d.albums || [])[0] || ({})
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(6)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent }
                YearText { st: page.st; runs: page.d.headline || ""; size: page.st.title; strong: true }
                YearCover {
                    st: page.st
                    Layout.topMargin: page.st.px(16)
                    album: tops.first
                    caption: false
                    side: page.wide ? Math.max(page.st.px(200), Math.min(page.st.px(380), page.maxH - page.st.px(250))) : Math.min(page.width, page.st.px(250))
                }
                YearText { st: page.st; Layout.topMargin: page.st.px(10); runs: tops.first.title || ""; size: page.st.fit(page.wide ? 30 : 25, tops.first.title, 34); strong: true }
                YearText { st: page.st; runs: tops.first.artist || "" }
                YearText { st: page.st; runs: tops.first.time || ""; size: page.st.px(20); strong: true; color: page.st.accent }
                YearText { st: page.st; runs: tops.first.note || ""; color: page.st.dim }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(page.wide ? 22 : 14)
                Repeater {
                    model: (page.d.albums || []).slice(1)
                    delegate: RowLayout {
                        id: ta
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: page.st.px(16)
                        YearText { st: page.st; runs: String(ta.index + 2); size: page.st.px(22); strong: true; color: page.st.accent; Layout.fillWidth: false; Layout.preferredWidth: page.st.px(20) }
                        YearCover { st: page.st; album: ta.modelData; caption: false; side: page.st.px(page.wide ? 96 : 68); shadow: false }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: page.st.px(2)
                            YearText { st: page.st; runs: ta.modelData.title || ""; size: page.st.px(page.wide ? 19 : 16); strong: true }
                            YearText { st: page.st; runs: ta.modelData.artist || ""; size: page.st.px(page.wide ? 15 : 14); color: page.st.dim }
                            YearText { st: page.st; runs: ta.modelData.note || ""; size: page.st.small; color: page.st.dim }
                        }
                        YearText { st: page.st; runs: ta.modelData.time || ""; strong: true; Layout.fillWidth: false }
                    }
                }
            }
        }
    }

    // ================================================================================== 13 top tracks
    Component {
        id: topTracks
        GridLayout {
            id: tt
            readonly property var tracks: page.d.tracks || []
            readonly property var first: tracks[0] || ({})
            readonly property var rest: tracks.slice(1, page.card ? 9 : tracks.length)
            columns: page.wide ? 2 : 1
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(6)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.title; strong: true }
                YearCover { st: page.st; Layout.topMargin: page.st.px(14); album: ({ title: tt.first.title, artist: tt.first.artist, image: tt.first.image }); caption: false; side: page.wide ? Math.min(page.st.px(280), page.maxH * 0.42) : page.st.px(page.card ? 190 : 220) }
                YearText { st: page.st; Layout.topMargin: page.st.px(10); runs: tt.first.title || ""; size: page.st.fit(page.wide ? 34 : 28, tt.first.title, 28); strong: true; color: page.st.accent }
                YearText { st: page.st; runs: tt.first.artist || "" }
                YearText { st: page.st; runs: tt.first.album || ""; color: page.st.dim }
                YearText { st: page.st; Layout.topMargin: page.st.px(4); runs: page.d.line || tt.first.plays || ""; strong: true }
                Flow {
                    visible: !page.card && page.d.canSave === true
                    Layout.fillWidth: true
                    Layout.topMargin: page.st.px(14)
                    spacing: Kirigami.Units.largeSpacing
                    readonly property var rec: Roon.yearOnRecord || ({})
                    Act {
                        run: parent.rec.play || ({})
                        symbol: "media-playback-start"
                        label: "Play"
                        onGo: Roon.muse("yearOnRecordPlay")
                    }
                    Act {
                        run: parent.rec.playlist || ({})
                        finished: run.state === "saved"
                        symbol: "document-save"
                        label: run.text || "Save as a playlist"
                        onGo: Roon.muse("yearOnRecordSavePlaylist")
                    }
                }
                Controls.Label {
                    readonly property var run: (Roon.yearOnRecord || ({})).play || ({})
                    visible: !page.card && run.state === "failed" && !!run.text
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: Kirigami.Theme.negativeTextColor
                    text: run.text || ""
                }
            }
            GridLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: page.wide ? 1.9 : 1
                Layout.alignment: Qt.AlignVCenter
                columns: page.wide ? 2 : 1
                rows: page.wide ? Math.ceil(tt.rest.length / 2) : Math.max(1, tt.rest.length)
                flow: GridLayout.TopToBottom
                uniformCellWidths: true
                columnSpacing: page.st.px(32)
                rowSpacing: page.st.px(page.wide ? 10 : page.card ? 9 : 14)
                Repeater {
                    model: tt.rest
                    delegate: RowLayout {
                        id: tr
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: page.st.px(10)
                        YearText { st: page.st; runs: String(tr.modelData.rank); size: page.st.px(17); strong: true; color: page.st.accent; Layout.fillWidth: false; Layout.preferredWidth: page.st.px(26); Layout.alignment: Qt.AlignTop }
                        YearCover { visible: !!tr.modelData.image; st: page.st; album: ({ title: tr.modelData.album, image: tr.modelData.image }); caption: false; shadow: false; side: page.st.px(40); Layout.alignment: Qt.AlignTop }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            YearText { st: page.st; runs: tr.modelData.title || ""; size: page.st.px(15); strong: true }
                            YearText { st: page.st; runs: [tr.modelData.artist, page.card ? "" : tr.modelData.album].filter(x => !!x).join(" · "); size: page.st.px(12.5); color: page.st.dim }
                        }
                        YearText { st: page.st; runs: tr.modelData.plays || ""; size: page.st.px(13); color: page.st.dim; Layout.fillWidth: false; Layout.alignment: Qt.AlignTop; Layout.topMargin: page.st.px(2) }
                    }
                }
            }
        }
    }

    // ================================================================================== 14 start the next year with
    Component {
        id: forNext
        Split {
            wide: page.wide
            columnSpacing: page.gapX
            rowSpacing: page.gapY
            YearCover {
                st: page.st
                album: page.d.album || ({})
                caption: false
                side: page.wide ? Math.min(page.st.px(440), page.maxH * 0.8) : Math.min(page.width, page.st.px(320))
                Layout.alignment: page.wide ? Qt.AlignRight | Qt.AlignVCenter : Qt.AlignLeft
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignVCenter
                spacing: page.st.px(6)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.px(page.wide ? 24 : 20); strong: true; color: page.st.accent }
                YearText { st: page.st; runs: (page.d.album && page.d.album.title) || ""; size: page.st.fit(page.wide ? 60 : 42, page.d.album && page.d.album.title, 24); strong: true }
                YearText { st: page.st; runs: [page.d.album && page.d.album.artist, page.d.year].filter(x => !!x).join(" · "); size: page.st.px(page.wide ? 21 : 18); color: page.st.dim }
                YearText { st: page.st; Layout.topMargin: page.st.px(14); runs: page.d.headline || ""; size: page.st.px(page.wide ? 22 : 18); strong: true }
                YearText { st: page.st; runs: page.d.reason || [] }
                Act {
                    visible: !page.card && page.d.canAdd === true
                    Layout.topMargin: page.st.px(16)
                    run: (Roon.yearOnRecord || ({})).listenLater || ({})
                    finished: run.state === "added"
                    symbol: "chronometer"
                    label: run.text || "Add to Listen Later"
                    onGo: Roon.muse("yearOnRecordListenLater")
                }
            }
        }
    }

    // ================================================================================== 15 end credits
    Component {
        id: endCredits
        ColumnLayout {
            id: ec
            spacing: page.st.px(page.wide ? 40 : 30)
            readonly property var months: page.card ? [] : page.d.months || []
            ColumnLayout {
                spacing: page.st.px(2)
                YearText { st: page.st; runs: page.d.eyebrow || ""; size: page.st.small; strong: true; color: page.st.accent; horizontalAlignment: Text.AlignHCenter }
                YearText { st: page.st; runs: page.d.headline || ""; size: page.st.px(page.wide ? 96 : 76); strong: true; horizontalAlignment: Text.AlignHCenter }
            }
            // Roles to the left of the middle, names to the right, as at the end of a film.
            GridLayout {
                Layout.alignment: Qt.AlignHCenter
                Layout.fillWidth: true
                Layout.maximumWidth: page.st.px(720)
                columns: 2
                uniformCellWidths: true
                columnSpacing: page.st.px(24)
                rowSpacing: page.st.px(12)
                Repeater {
                    model: (page.d.rows || []).length * 2
                    delegate: YearText {
                        required property int index
                        readonly property var row: page.d.rows[Math.floor(index / 2)] || ({})
                        readonly property bool role: index % 2 === 0
                        st: page.st
                        runs: (role ? row.role : row.name) || ""
                        visible: true
                        size: page.st.px(page.wide ? 21 : 17)
                        strong: !role
                        color: role ? page.st.dim : page.st.fg
                        horizontalAlignment: role ? Text.AlignRight : Text.AlignLeft
                        Layout.alignment: Qt.AlignTop
                    }
                }
            }
            Rectangle {
                visible: ec.months.length > 0
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: page.st.px(60)
                implicitHeight: page.st.px(3)
                radius: height / 2
                color: page.st.accent
            }
            GridLayout {
                visible: ec.months.length > 0
                Layout.fillWidth: true
                columns: page.wide ? 3 : 1
                uniformCellWidths: page.wide
                columnSpacing: page.st.px(48)
                rowSpacing: page.st.px(30)
                Repeater {
                    model: ec.months
                    delegate: ColumnLayout {
                        id: mo
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignTop
                        spacing: page.st.px(8)
                        YearText { st: page.st; runs: mo.modelData.month || ""; size: page.st.px(19); strong: true; color: page.st.accent }
                        Repeater {
                            model: mo.modelData.tracks || []
                            delegate: ColumnLayout {
                                id: mt
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: 0
                                YearText { st: page.st; runs: mt.modelData.title || ""; size: page.st.px(15); strong: true }
                                YearText { st: page.st; runs: mt.modelData.artist || ""; size: page.st.px(13); color: page.st.dim }
                            }
                        }
                    }
                }
            }
        }
    }
}
