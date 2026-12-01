import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects
import Loom

// Now Playing (Roon's Ctrl+S overlay). Roon's pages, one at a time, in the order and with the
// switches of her Customize list (Now playing, Lyrics, Composition, Review, Artist bio, Credits),
// switched from the top bar strip or with ←/→; ✕ / Esc / Ctrl+S close it.
// Layout (M3E): full-bleed over a blurred copy of the cover. Wide: cover and info as one centred
// group; narrow: cover on top, info under its left edge. Other pages move the cover into a
// compact column on the left (or an 88 px header row when narrow) and show their content beside it.
Item {
    id: root
    readonly property bool fullBleed: true   // Main: starts under the top bar
    property real topInset: 64
    property string page: ""                 // the page Main remembers ("" = the first one)
    signal pageChosen(string page)
    signal openAlbum(string key)
    signal openArtist(string key)
    signal trackMenu(string oid, var anchorItem)

    readonly property var np: Roon.nowPlaying
    readonly property var info: Roon.nowPlayingInfo
    readonly property var artist: Roon.nowPlayingArtist
    readonly property bool playing: !!np.title

    Component.onCompleted: { Roon.wantNowPlayingDetails(true); refreshFeedbackRow(); }
    // Roon Radio's thumbs for the playing track: only when its queue row came from the radio.
    property var feedbackRow: null
    readonly property var radio: Roon.radioInfo || ({})
    readonly property bool canFeedback: !!feedbackRow && !!radio.supportsFeedback
    function refreshFeedbackRow() {
        let found = null;
        for (let i = 0; i < Roon.queue.count; i++) {
            const q = Roon.queue.get(i);
            if (q.current) { found = q.fromRadio ? q : null; break; }
        }
        feedbackRow = found;
    }
    Connections {
        target: Roon.queue
        function onModelReset() { Qt.callLater(root.refreshFeedbackRow); }
        function onRowsInserted() { Qt.callLater(root.refreshFeedbackRow); }
        function onRowsRemoved() { Qt.callLater(root.refreshFeedbackRow); }
        function onDataChanged() { Qt.callLater(root.refreshFeedbackRow); }
    }
    RadioFeedbackMenu { id: feedbackMenu }
    Component.onDestruction: Roon.wantNowPlayingDetails(false)

    // --- pages ------------------------------------------------------------------------------
    readonly property var pageInfo: ({
        Nowplaying: { text: "Now playing", icon: "album" },
        Lyrics: { text: "Lyrics", icon: "lyrics" },
        Composition: { text: "Composition", icon: "music_note" },
        Review: { text: "Review", icon: "rate_review" },
        Bio: { text: "Artist bio", icon: "person" },
        Credits: { text: "Credits", icon: "groups" }
    })
    readonly property var stored: Roon.nowPlayingPages
    readonly property var nowplayingEntry: stored.find(p => p.type === "Nowplaying") || ({})
    readonly property bool artistBackground: nowplayingEntry.bg === "Artist"
    // Pages without anything to show are left out (no lyrics, no review, ...).
    function hasData(type) {
        switch (type) {
        case "Nowplaying": return true;
        case "Lyrics": return Roon.lyrics.available;
        case "Composition": return !!(root.info.composition && (root.info.composition.texts || []).length);
        case "Review": return (root.info.review || []).length > 0;
        case "Bio": return (root.artist.bioSources || []).length > 0;
        case "Credits": return root.creditGroups.length > 0;
        }
        return false;
    }
    readonly property var pages: {
        const out = root.stored.filter(p => p.checked && root.pageInfo[p.type] && root.hasData(p.type)).map(p => p.type);
        return out.length ? out : ["Nowplaying"];
    }
    readonly property string current: pages.indexOf(page) >= 0 ? page : pages[0]
    readonly property int currentIndex: pages.indexOf(current)
    readonly property bool hero: current === "Nowplaying"
    function hasPage(type) { return pages.indexOf(type) >= 0; }
    function selectPage(type) { root.pageChosen(type); }
    function step(d) { root.selectPage(pages[Math.max(0, Math.min(pages.length - 1, currentIndex + d))]); }
    function openCustomize() { customize.open(); }

    // Credit lines with Roon's "Show composer credits" (lab, 2026-11-26): Less/Default show
    // "Performed by" only; More/Always add Composed, Arranged and Lyrics (Lyrics left out when
    // the lyricists are the composers).
    function sameKeys(a, b) {
        const ka = (a || []).map(p => String(p.key)).sort().join("|");
        return ka !== "" && ka === (b || []).map(p => String(p.key)).sort().join("|");
    }
    readonly property var creditGroups: {
        const out = [];
        const add = (label, people) => { if ((people || []).length) out.push({ label: label, people: people }); };
        add("Performed by", root.info.performedBy);
        if (Roon.composerCredits === "more" || Roon.composerCredits === "always") {
            add("Composed by", root.info.composedBy);
            add("Arranged by", root.info.arrangedBy);
            if (!root.sameKeys(root.info.lyricsBy, root.info.composedBy))
                add("Lyrics by", root.info.lyricsBy);
        }
        return out;
    }
    readonly property string albumTitle: root.info.albumTitle || root.np.album || ""

    // --- geometry -----------------------------------------------------------------------------
    function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)); }
    readonly property real gutter: Ui.spacingXXL
    readonly property real gap: Ui.spacingXXL * 2
    readonly property real bodyTop: topInset
    readonly property real bodyW: width - gutter * 2
    readonly property real bodyH: height - topInset - gutter
    readonly property bool split: bodyW >= 880 && width > height

    // Now playing, wide: cover + info column centred as one group.
    readonly property real splitCover: clamp(Math.min(bodyH, (width - 64) * 0.52), 240, 760)
    readonly property real splitInfoW: Math.min(600, bodyW - splitCover - gap)
    // Now playing, narrow and tall (her narrow window): cover on top, info under its left edge.
    readonly property real stackInfoW: Math.min(600, bodyW)
    readonly property real stackRoom: Math.min(bodyW, bodyH - heroInfo.implicitHeight - Ui.spacingXL)
    readonly property real stackCover: clamp(stackRoom, 0, 640)
    // Now playing, narrow but wider than tall (a small window): there is no height for a cover
    // above the info, so a smaller cover sits beside it, both centred as one group.
    readonly property bool side: !split && width > height
    readonly property real sideCover: clamp(Math.min(bodyH, bodyW * 0.4), 96, 360)
    readonly property real sideInfoW: Math.min(600, bodyW - sideCover - Ui.spacingXL)
    readonly property real sideH: Math.max(sideCover, heroInfo.implicitHeight)
    readonly property real sideTop: bodyTop + Math.max(0, (bodyH - sideH) / 2)
    readonly property real heroInfoW: split ? splitInfoW : side ? sideInfoW : stackInfoW
    readonly property real heroCover: split ? splitCover : side ? sideCover : stackCover
    readonly property real heroGap: split ? gap : Ui.spacingXL
    readonly property real heroGroupW: split || side ? heroCover + heroGap + heroInfoW : Math.max(stackCover, stackInfoW)
    readonly property real heroX: (width - heroGroupW) / 2
    readonly property real heroY: split ? bodyTop + (bodyH - splitCover) / 2
                                : side ? sideTop + (sideH - sideCover) / 2
                                : bodyTop + Math.max(0, (bodyH - stackCover - Ui.spacingXL - heroInfo.implicitHeight) / 2)
    // Other pages: compact column (wide) or a header row (narrow).
    readonly property real colW: clamp(width * 0.22, 280, 360)
    readonly property real headerH: 88
    readonly property real contentX: split ? gutter + colW + gap : gutter
    readonly property real contentY: split ? bodyTop : bodyTop + headerH + Ui.spacingL
    readonly property real contentW: width - contentX - gutter
    readonly property real contentH: height - contentY - gutter
    // Text pages grow with very wide windows instead of leaving a small column in a big field.
    readonly property real textScale: clamp(contentW / 1200, 1, 1.4)

    // Size/position changes animate only when the page changes, not while the window resizes.
    property bool moving: false
    onCurrentChanged: { moving = true; settle.restart(); }
    Timer { id: settle; interval: Ui.defaultSpatial + 50; onTriggered: root.moving = false }

    // --- background ---------------------------------------------------------------------------
    NowPlayingBackdrop {
        anchors.fill: parent
        imageKey: root.np.image || ""
        photoKey: root.hero && root.artistBackground ? (root.artist.banner || root.artist.image || "") : ""
    }

    StyledText {
        anchors.centerIn: parent
        visible: !root.playing
        text: "Nothing playing."
        font.pixelSize: Ui.fontSizeXLarge
        color: Theme.onSurfaceVariant
    }

    // --- cover: one item that moves between the hero spot and the compact column --------------
    RectangularShadow {
        anchors.fill: cover
        visible: root.playing
        radius: cover.radius
        blur: root.hero ? 48 : 24
        offset.y: root.hero ? 16 : 8
        color: Theme.withAlpha(Theme.shadow, Theme.isLight ? 0.22 : 0.45)
    }
    CoverArt {
        id: cover
        visible: root.playing
        imageKey: root.np.image || ""
        requestSize: 1000
        radius: Theme.radius(root.hero ? "xl" : "l")
        x: root.hero ? root.heroX : root.gutter
        y: root.hero ? root.heroY : root.bodyTop + Ui.spacingS
        width: root.hero ? root.heroCover : root.split ? root.colW : 72
        height: width
        Behavior on x { enabled: root.moving; NumberAnimation { duration: Ui.defaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultSpatial } }
        Behavior on y { enabled: root.moving; NumberAnimation { duration: Ui.defaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultSpatial } }
        Behavior on width { enabled: root.moving; NumberAnimation { duration: Ui.defaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultSpatial } }
    }

    // --- Now playing: the info block ----------------------------------------------------------
    Column {
        id: heroInfo
        visible: root.playing && opacity > 0
        opacity: root.hero ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
        width: root.heroInfoW
        x: root.split || root.side ? root.heroX + root.heroCover + root.heroGap : root.heroX
        y: root.split ? Math.max(root.bodyTop, root.heroY + (root.splitCover - implicitHeight) / 2)
                      : root.side ? root.sideTop + (root.sideH - implicitHeight) / 2
                      : root.heroY + root.stackCover + Ui.spacingXL
        spacing: Ui.spacingM

        // Title (opens the album) and the heart.
        Item {
            width: parent.width
            height: title.height
            LinkText {
                id: title
                width: Math.min(implicitWidth, parent.width - heart.width - Ui.spacingS)
                text: root.np.title || ""
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: !root.split && root.bodyH < 480 ? Ui.fontSizeXXLarge
                              : root.heroInfoW < 480 ? Ui.fontSizeDisplay : Ui.fontSizeDisplayMedium
                // Fixed line pitch: the CJK fallback's taller line box spread mixed titles apart.
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.round(font.pixelSize * 1.18)
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
                verticalAlignment: Text.AlignTop
                linkEnabled: !!root.info.albumKey
                onActivated: root.openAlbum(root.info.albumKey)
            }
            HeartButton {
                id: heart
                x: title.width + Ui.spacingS
                // centred on the first line
                y: Math.max(0, title.font.pixelSize * 0.6 - height / 2)
            }
        }
        LinkLine {
            width: parent.width
            visible: root.albumTitle !== ""
            label: "On"
            links: [{ key: root.info.albumKey || "", name: root.albumTitle }]
            fontSize: Ui.fontSizeXLarge
            maximumLineCount: 2
            elide: Text.ElideRight
            onActivated: key => root.openAlbum(key)
        }
        Column {
            width: parent.width
            spacing: Ui.spacingXS
            Repeater {
                model: root.creditGroups
                delegate: CreditLine {
                    required property var modelData
                    width: parent.width
                    label: modelData.label
                    people: modelData.people
                    fontSize: Ui.fontSizeLarge
                    // A long cast keeps the block in proportion; Credits has everyone.
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    onOpenArtist: key => root.openArtist(key)
                }
            }
            StyledText {
                width: parent.width
                visible: !(root.info.performedBy || []).length && text !== ""
                text: root.np.artist || ""
                font.pixelSize: Ui.fontSizeLarge
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
            }
        }
        Row {
            spacing: Ui.spacingS
            DChip {
                readonly property string fmt: root.info.format || root.np.format || ""
                visible: Roon.nowPlayingFormat && fmt !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: fmt
                selected: true
            }
            DIconButton {
                id: thumbUp
                visible: root.canFeedback
                anchors.verticalCenter: parent.verticalCenter
                icon: "thumb_up"
                iconFilled: !!root.feedbackRow && !!root.feedbackRow.thumbsUp
                iconColor: iconFilled ? Theme.primary : Theme.onSurfaceVariant
                tooltip: iconFilled ? "Remove thumbs up" : "Thumbs up"
                onClicked: Roon.muse("radioThumb", { id: root.feedbackRow.id, up: !root.feedbackRow.thumbsUp })
            }
            DIconButton {
                id: thumbDown
                visible: root.canFeedback
                anchors.verticalCenter: parent.verticalCenter
                icon: "thumb_down"
                iconColor: Theme.onSurfaceVariant
                tooltip: "Thumbs down"
                onClicked: { feedbackMenu.itemId = root.feedbackRow.id; feedbackMenu.parent = thumbDown; feedbackMenu.x = 0; feedbackMenu.y = thumbDown.height + 2; feedbackMenu.open(); }
            }
            DIconButton {
                id: more
                visible: !!root.info.oid
                anchors.verticalCenter: parent.verticalCenter
                icon: "more_vert"
                tooltip: "More"
                onClicked: root.trackMenu(root.info.oid, more)
            }
        }
    }

    // --- other pages: compact title column (wide) / header row (narrow) -----------------------
    Column {
        id: compact
        visible: root.playing && opacity > 0
        opacity: root.hero ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
        x: root.split ? root.gutter : root.gutter + 72 + Ui.spacingL
        y: root.split ? root.bodyTop + Ui.spacingS + root.colW + Ui.spacingL : root.bodyTop + Ui.spacingS + (72 - implicitHeight) / 2
        width: root.split ? root.colW : root.bodyW - 72 - Ui.spacingL
        spacing: root.split ? Ui.spacingS : 2
        Item {
            width: parent.width
            height: smallTitle.height
            LinkText {
                id: smallTitle
                width: Math.min(implicitWidth, parent.width - (root.split ? smallHeart.width + Ui.spacingXS : 0))
                text: root.np.title || ""
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: root.split ? Ui.fontSizeXXLarge : Ui.fontSizeXLarge
                renderType: Text.QtRendering
                wrapMode: root.split ? Text.WordWrap : Text.NoWrap
                maximumLineCount: root.split ? 3 : 1
                elide: Text.ElideRight
                linkEnabled: !!root.info.albumKey
                onActivated: root.openAlbum(root.info.albumKey)
            }
            HeartButton {
                id: smallHeart
                visible: root.split
                buttonSize: Ui.buttonHeightXS
                iconSize: Ui.iconSizeMedium
                x: smallTitle.width + Ui.spacingXS
                y: Math.max(0, smallTitle.font.pixelSize * 0.62 - height / 2)
            }
        }
        LinkLine {
            width: parent.width
            visible: root.albumTitle !== "" && root.split
            label: "On"
            links: [{ key: root.info.albumKey || "", name: root.albumTitle }]
            fontSize: Ui.fontSizeMedium
            onActivated: key => root.openAlbum(key)
        }
        CreditLine {
            width: parent.width
            label: root.split ? "Performed by" : ""
            people: root.info.performedBy || []
            fontSize: Ui.fontSizeMedium
            wrapMode: root.split ? Text.WordWrap : Text.NoWrap
            maximumLineCount: root.split ? 3 : 1
            elide: Text.ElideRight
            onOpenArtist: key => root.openArtist(key)
        }
        StyledText {
            width: parent.width
            visible: !(root.info.performedBy || []).length && text !== ""
            text: root.np.artist || ""
            color: Theme.onSurfaceVariant
        }
    }

    // --- page contents: cross-fade + a 48 px slide in the direction of travel -----------------
    Item {
        id: contentArea
        x: root.contentX
        y: root.contentY
        width: root.contentW
        height: root.contentH
        visible: root.playing

        PageSlot {
            type: "Lyrics"
            LyricsView {
                anchors.fill: parent
                fontSize: root.clamp(Math.min(parent.height / 12, parent.width / 11), Ui.fontSizeXLarge, Ui.fontSizeDisplay)
            }
        }
        PageSlot {
            type: "Composition"
            TextPage {
                anchors.fill: parent
                overline: "Composition"
                heading: (root.info.composition || {}).title || root.np.title || ""
                texts: (root.info.composition || {}).texts || []
            }
        }
        PageSlot {
            type: "Review"
            TextPage {
                anchors.fill: parent
                overline: "Album review"
                heading: root.albumTitle
                texts: root.info.review || []
            }
        }
        PageSlot {
            type: "Bio"
            TextPage {
                anchors.fill: parent
                overline: "Artist bio"
                heading: root.artist.name || ""
                texts: root.artist.bioSources || []
            }
        }
        PageSlot {
            type: "Credits"
            Flickable {
                anchors.fill: parent
                contentHeight: creditsCol.height + Ui.spacingXL
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                SmoothWheel {}
                Column {
                    id: creditsCol
                    width: Math.min(parent.width, 760 * root.textScale)
                    spacing: Ui.spacingL * root.textScale
                    StyledText { text: "Credits"; font.pixelSize: Ui.fontSizeMedium * root.textScale; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                    Repeater {
                        model: root.creditGroups
                        delegate: Column {
                            required property var modelData
                            width: creditsCol.width
                            spacing: Ui.spacingXS
                            StyledText { text: modelData.label; font.pixelSize: Ui.fontSizeMedium * root.textScale; color: Theme.onSurfaceVariant }
                            CreditLine {
                                width: parent.width
                                people: modelData.people
                                fontSize: Ui.fontSizeXXLarge * root.textScale
                                onOpenArtist: key => root.openArtist(key)
                            }
                        }
                    }
                }
            }
        }
    }

    // --- switcher in the top bar strip (Roon: top right) ---------------------------------------
    Row {
        id: switcher
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingM
        y: (root.topInset - height) / 2
        spacing: Ui.spacingS
        // ✕ and refresh sit at the left of the strip.
        readonly property real room: root.width - Ui.spacingM * 2 - 2 * Ui.buttonHeightS - 2 - Ui.spacingL - gear.width - spacing
        // Icons only when even the selected label doesn't fit; if the icons alone are still wider
        // than the strip (a small window with the queue open), they scroll instead of covering ✕.
        Flickable {
            id: strip
            visible: root.pages.length > 1
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(group.implicitWidth, Math.max(0, switcher.room))
            height: group.height
            contentWidth: group.implicitWidth
            contentHeight: group.height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: contentWidth > width
            // Keep the current page in view.
            contentX: contentWidth > width && root.pages.length > 1 ? (contentWidth - width) * root.currentIndex / (root.pages.length - 1) : 0
            Behavior on contentX { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.OutCubic } }
            ConnectedButtonGroup {
                id: group
                buttonHeight: root.split ? Ui.buttonHeightS : Ui.buttonHeightXS
                options: root.pages.map(t => ({ text: root.pageInfo[t].text, icon: root.pageInfo[t].icon, value: t }))
                value: root.current
                labelMode: measureAll.implicitWidth <= switcher.room ? "all" : measureSelected.implicitWidth <= switcher.room ? "selected" : "none"
                onSelected: v => root.selectPage(v)
            }
        }
        DIconButton {
            id: gear
            anchors.verticalCenter: parent.verticalCenter
            icon: "tune"
            tooltip: "Customize"
            onClicked: customize.open()
        }
    }
    // Widths of the switcher with every label / only the selected one, to pick its labelMode.
    ConnectedButtonGroup { id: measureAll; opacity: 0; enabled: false; buttonHeight: group.buttonHeight; options: group.options; value: group.value; labelMode: "all" }
    ConnectedButtonGroup { id: measureSelected; opacity: 0; enabled: false; buttonHeight: group.buttonHeight; options: group.options; value: group.value; labelMode: "selected" }

    NpCustomizeDialog { id: customize }

    // --- pieces -------------------------------------------------------------------------------
    component PageSlot: Item {
        id: slot
        property string type
        readonly property bool active: root.current === type
        readonly property int order: root.pages.indexOf(type)
        anchors.fill: parent
        visible: opacity > 0
        opacity: active ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
        transform: Translate {
            x: slot.active ? 0 : slot.order < root.currentIndex ? -48 : 48
            Behavior on x { NumberAnimation { duration: Ui.defaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultSpatial } }
        }
    }

    component HeartButton: DIconButton {
        readonly property bool fav: !!root.info.favorite
        visible: !!root.info.oid
        icon: "favorite"
        iconFilled: fav
        checked: fav
        tooltip: fav ? "Remove from favourites" : "Favourite"
        onClicked: Roon.trackAction(root.info.oid, fav ? "unfavorite" : "favorite")
    }

    // Roon's editorial text pages: an overline, the subject in the display face, the text of the
    // first source in her order, chips for the other sources.
    component TextPage: Flickable {
        id: tp
        property string overline
        property string heading
        property var texts: []
        property int sourceIndex: 0
        readonly property var shown: texts.length ? texts[Math.min(sourceIndex, texts.length - 1)] : null
        onTextsChanged: sourceIndex = 0
        contentHeight: tpCol.height + Ui.spacingXL
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        Column {
            id: tpCol
            width: Math.min(tp.width, 760 * root.textScale)
            spacing: Ui.spacingM * root.textScale
            StyledText { text: tp.overline; font.pixelSize: Ui.fontSizeMedium * root.textScale; font.weight: Ui.fontWeightMedium; color: Theme.primary }
            StyledText {
                width: parent.width
                text: tp.heading
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: Ui.fontSizeDisplay * root.textScale
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Flow {
                visible: tp.texts.length > 1
                width: parent.width
                spacing: Ui.spacingXS
                Repeater {
                    model: tp.texts
                    delegate: DChip {
                        required property var modelData
                        required property int index
                        text: modelData.source
                        selected: index === tp.sourceIndex
                        onClicked: tp.sourceIndex = index
                    }
                }
            }
            StyledText {
                id: tpBody
                width: parent.width
                text: tp.shown ? Ui.formatEditorialHtml(tp.shown.text || "", Theme.primary) : ""
                textFormat: Text.RichText
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Ui.fontSizeLarge * root.textScale
                lineHeight: 1.45
                // Roon links its own artists by bare PerformerId; web links go to the browser.
                onLinkActivated: link => {
                    if (/^\d+$/.test(link))
                        root.openArtist(link);
                    else if (/^https?:\/\//i.test(link))
                        Qt.openUrlExternally(link);
                    else if (/^\/\//.test(link))
                        Qt.openUrlExternally("https:" + link);
                }
                HoverHandler { cursorShape: tpBody.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            StyledText {
                visible: !!tp.shown
                text: tp.shown ? "From " + tp.shown.source + (tp.shown.author ? " · " + tp.shown.author : "") : ""
                font.pixelSize: Ui.fontSizeSmall * root.textScale
                color: Theme.onSurfaceVariant
            }
        }
    }
}
