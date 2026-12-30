import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common as DC
import qs.DCommon.Common

// Now Playing (Roon's Ctrl+S overlay), dux-music's full view over the whole window: the player in a column (cover, track,
// seek bar, controls) and, beside it, Roon's pages one at a time on a card, in the order and with the switches of the
// Customize list (Lyrics, Composition, Review, Artist bio, Credits, ...). "Now playing" is the player alone. The strip at the
// top or ←/→ switch pages; ⌄ / Esc / Ctrl+S close it. The queue pane stands at the right (Main), and the page's card goes
// to the player's other side then. A narrow window has the page under a small header with the seek bar at the bottom; a
// low one puts the cover beside the track.
Item {
    id: root
    property real topInset: 64
    property var bar                         // the PlayerBar: its state, popups and calls
    property real queueRoom: 0               // what the queue pane takes at the right
    property bool artHeld: false             // the cover is on its way from the player (Main)
    // On its way everything moves and grows with the cover, as one piece; the background stays where it is.
    property real flyScale: 1
    property point flyTo: Qt.point(0, 0)
    transform: [Scale { xScale: root.flyScale; yScale: root.flyScale }, Translate { x: root.flyTo.x; y: root.flyTo.y }]
    readonly property Item coverItem: cover
    readonly property var controls: fullControls
    signal close
    signal openKaraoke
    signal toggleQueue
    signal openQueue
    property string page: ""                 // the page Main remembers ("" = the first one)
    signal pageChosen(string page)
    signal openAlbum(string key)
    signal openArtist(string key)
    signal trackMenu(string oid, var anchorItem)

    readonly property var np: Roon.nowPlaying
    readonly property var info: Roon.nowPlayingInfo
    readonly property var artist: Roon.nowPlayingArtist
    readonly property var npFile: Roon.nowPlayingFile
    readonly property var npAlbum: npFile.album || ({})
    readonly property var bio: Roon.nowPlayingBio
    readonly property var zone: Roon.currentZone
    // Roon's modes: a live radio channel and an audio input draw their own lines.
    readonly property string mode: zone.mode || "Track"
    readonly property var channel: zone.channel || ({})
    readonly property var audioInput: zone.audioInput || ({})
    readonly property bool channelMode: mode === "Channel" && !!channel.name
    readonly property bool inputMode: mode.indexOf("AudioInput") === 0
    readonly property bool playing: !!np.title || channelMode || inputMode
    signal viewParts(string id)
    AlbumFacts { id: albumFacts }
    // Keys on the fullscreen (Roon): Home / End the first / last page, Page Up / Down step.
    Shortcut { sequence: "Home"; enabled: root.visible; onActivated: root.selectPage(root.pages[0]) }
    Shortcut { sequence: "End"; enabled: root.visible; onActivated: root.selectPage(root.pages[root.pages.length - 1]) }
    Shortcut { sequence: "PgUp"; enabled: root.visible; onActivated: root.step(-1) }
    Shortcut { sequence: "PgDown"; enabled: root.visible; onActivated: root.step(1) }
    // Roon's "Cycle through gallery": the album's images on Roon's timer (nowPlayingRotateArtSpeed ms), until a
    // thumbnail is picked or the page changes.
    readonly property var gallery: (Roon.albumImages.images || [])
    property int galleryIndex: -1
    property bool galleryHeld: false
    readonly property string galleryUrl: galleryIndex >= 0 && galleryIndex < gallery.length ? gallery[galleryIndex].url : ""
    function loadGallery() { galleryIndex = -1; galleryHeld = false; if (npAlbum.oid && Roon.features.metadataEdit) Roon.muse("albumImages", { oid: npAlbum.oid }); }
    onNpAlbumChanged: if (npAlbum.oid && String(Roon.albumImages.oid || "") !== String(npAlbum.oid)) loadGallery()
    Timer {
        interval: Math.max(3000, Number(Roon.prefs.nowPlayingRotateArtSpeed) || 22000)
        repeat: true
        running: root.visible && root.hero && !!Roon.prefs.nowPlayingRotateArt && !root.galleryHeld && root.gallery.length > 1
        onTriggered: root.galleryIndex = (root.galleryIndex + 1) % root.gallery.length
    }

    Component.onCompleted: { Roon.wantNowPlayingDetails(true); refreshFeedbackRow(); }
    // Roon Radio's thumbs for the playing track: only when its queue row came from the radio.
    property var feedbackRow: null
    property var currentRow: null
    readonly property var radio: Roon.radioInfo || ({})
    readonly property bool canFeedback: !!feedbackRow && !!radio.supportsFeedback
    function refreshFeedbackRow() {
        let found = null, cur = null;
        for (let i = 0; i < Roon.queue.count; i++) {
            const q = Roon.queue.get(i);
            if (q.current) { cur = q; found = q.fromRadio ? q : null; break; }
        }
        feedbackRow = found;
        currentRow = cur;
    }
    // "Got it! your feedback helps improve Roon Radio" for a few seconds after a thumbs up.
    property bool thanked: false
    Timer { id: thanks; interval: 3500; onTriggered: root.thanked = false }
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
        Credits: { text: "Credits", icon: "groups" },
        Disc: { text: "Disc art", icon: "album" },
        Clean: { text: "Artist photo", icon: "portrait" }
    })
    readonly property var photos: (npFile.performers || []).filter(p => !!p.photo || !!p.avatar)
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
        case "Credits": return root.creditGroups.length > 0 || (root.npFile.credits || []).length > 0;
        case "Disc": return !!root.npFile.discImage;
        case "Clean": return root.photos.length > 0;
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
    function openCustomize() { customize.get().open(); }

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
    readonly property real gutter: Ui.compact ? Style.spacingL : Style.spacingXL
    readonly property real gap: Style.spacingXL
    readonly property real bodyTop: topInset + (Ui.compact ? Style.spacingS : Style.spacingL)
    readonly property real avail: width - queueRoom - gutter * 2
    readonly property real fullH: height - bodyTop - gutter
    // Roon Radio's card sits beside the player where there is room, or gets a strip of its own under everything.
    readonly property real alertSide: width - queueRoom - Style.spacingXL - colX - colW - Style.spacingL
    readonly property bool alertBeside: !Ui.compact && hero && !low && alertSide >= 300
    readonly property real alertSlot: !alertBeside && npAlerts.implicitHeight > 0 ? npAlerts.implicitHeight + Style.spacingM : 0
    readonly property real bodyH: fullH - alertSlot
    // No height for a cover of a good size over the track, and the width for it beside: it stands there.
    readonly property bool low: fullH < 560 || (hero && fullH < 760 && avail >= 880)
    readonly property real leastCol: Math.max(288, fullControls.leastWidth)
    // The page's card fits beside the player.
    readonly property bool split: !low && avail >= leastCol + gap + 360
    // The player's column shows: on its own, or beside the page.
    readonly property bool column: hero || split
    // As wide as the cover gets with the track and the controls under it, so everything stands on the cover's edges.
    // The track's height hangs on this width (a title in two lines): `infoH` only grows until the next `fit`, which ends it.
    property real infoH: 0
    function fit() { infoH = heroInfo.implicitHeight; Qt.callLater(refit); }
    function refit() { infoH = heroInfo.implicitHeight; }
    onWidthChanged: Qt.callLater(fit)
    onHeightChanged: Qt.callLater(fit)
    onNpChanged: Qt.callLater(fit)
    onInfoChanged: Qt.callLater(fit)
    onNpFileChanged: Qt.callLater(fit)
    readonly property real coverMost: (Ui.compact ? bodyH : fullH) - infoH - fullControls.fullHeight - Style.spacingL * 2
    readonly property real colW: Math.min(avail, clamp(Math.min(coverMost, Ui.compact ? avail : hero ? avail * 0.6 : width * 0.34), leastCol, 720))
    readonly property real artRoom: bodyH - heroInfo.implicitHeight - fullControls.implicitHeight - Style.spacingL * 2
    readonly property real colArt: clamp(Math.min(colW, artRoom), 72, 720)
    readonly property bool hasGallery: hero && !Ui.compact && playing && (gallery.length > 1 || (npAlbum.documents || []).length > 0)
    readonly property real lowGap: Style.spacingXL + (hasGallery && lowCover >= 240 ? 48 : Style.spacingL)
    readonly property real lowCover: clamp(Math.min(bodyH, avail * 0.4), 72, 560)
    readonly property real cardW: Math.min(960, avail - colW - gap)
    readonly property real groupW: hero ? (low ? Math.min(avail, lowCover + lowGap + 760) : colW) : colW + gap + cardW
    readonly property real groupX: gutter + (avail - groupW) / 2
    // With the queue at the right the page goes left of the player, which stays in the middle.
    readonly property bool cardFirst: queueRoom > 0
    readonly property real colX: hero ? groupX : cardFirst ? groupX + cardW + gap : groupX
    readonly property real colH: colArt + Style.spacingL + heroInfo.implicitHeight + Style.spacingL + fullControls.implicitHeight
    readonly property real colY: bodyTop + Math.max(0, (bodyH - colH) / 2)
    readonly property real heroInfoW: low ? groupW - lowCover - lowGap : colW
    readonly property real lowH: heroInfo.implicitHeight + Style.spacingL + fullControls.implicitHeight
    readonly property real lowY: bodyTop + Math.max(0, (bodyH - lowH) / 2)
    // Where the cover and the track stand. What moves there on a page change starts from these and never from another
    // piece's running value, which would start its move again on every frame.
    readonly property real coverW: !column ? 72 : hero && low ? lowCover : colArt
    readonly property real infoX: low ? groupX + lowCover + lowGap : colX
    readonly property real infoY: low ? lowY : colY + colArt + Style.spacingL

    // The page: on its card, or under the header row of a narrow window.
    readonly property bool onCard: split && current !== "Disc" && current !== "Clean"
    readonly property real pad: onCard ? Style.spacingXL : 0
    readonly property real cardX: split ? (cardFirst ? groupX : groupX + colW + gap) : gutter
    readonly property real headerH: 72 + Style.spacingL
    readonly property real contentX: cardX + pad
    readonly property real contentY: bodyTop + (split ? pad : headerH)
    readonly property real contentW: (split ? cardW : avail) - pad * 2
    readonly property real contentH: height - gutter - alertSlot - pad - contentY - (split ? 0 : fullControls.implicitHeight + Style.spacingL)
    // Text pages grow with very wide windows instead of leaving a small column in a big field.
    readonly property real textScale: clamp(contentW / 900, 1, 1.4)

    // Size/position changes animate only when the page changes, not while the window resizes.
    property bool moving: false
    onCurrentChanged: { moving = true; settle.restart(); }
    Timer { id: settle; interval: Style.expressiveDurations.expressiveDefaultSpatial + 50; onTriggered: root.moving = false }

    // --- background ---------------------------------------------------------------------------
    Rectangle {
        anchors.fill: parent
        color: Ui.windowSurface
        transform: [Translate { x: -root.flyTo.x; y: -root.flyTo.y }, Scale { xScale: 1 / root.flyScale; yScale: 1 / root.flyScale }]
    }
    NowPlayingBackdrop {
        anchors.fill: parent
        transform: [Translate { x: -root.flyTo.x; y: -root.flyTo.y }, Scale { xScale: 1 / root.flyScale; yScale: 1 / root.flyScale }]
        radius: 0
        imageKey: root.np.image || ""
        photoKey: root.artistBackground && root.column ? (root.artist.banner || root.artist.image || "") : ""
        textPage: !root.split && ["Lyrics", "Composition", "Review", "Bio", "Credits"].indexOf(root.current) >= 0
        channel: root.channelMode
        clean: root.current === "Clean"
    }

    // The strip's free room moves the window; the page under this one gets nothing.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: w => w.accepted = true }
    MouseArea { width: parent.width; height: root.topInset; onPressed: if (Window.window) Window.window.startSystemMove() }
    LoomIconButton {
        x: (Ui.compact ? Style.spacingM : Style.spacingL)
        y: (root.topInset - height) / 2
        buttonSize: Style.buttonHeightS
        iconName: "keyboard_arrow_down"
        variant: "tonal"
        tooltipText: "Close (Ctrl+S)"
        onClicked: root.close()
    }
    // What the page stands on, dux-music's side panel.
    Rectangle {
        visible: opacity > 0
        opacity: root.playing && !root.hero && root.onCard ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
        x: root.cardX
        y: root.bodyTop
        width: root.cardW
        height: root.bodyH
        radius: Style.cornerRadiusXL
        color: Style.withAlpha(Style.hostChipSurface, 0.72)
    }

    LineText {
        anchors.centerIn: parent
        visible: !root.playing
        text: "Nothing playing."
        font.pixelSize: Style.fontSizeXLarge
        color: Style.onSurfaceVariant
    }

    // --- cover: one item that moves between the hero spot and the compact column --------------
    DC.ElevationShadow {
        anchors.fill: cover
        visible: root.playing
        targetRadius: cover.radius
        targetColor: "transparent"
        opacity: root.artHeld ? 0 : 1
        shadowBlurPx: root.column ? 48 : 24
        shadowOffsetY: root.column ? 16 : 8
        shadowColor: Style.withAlpha(Theme.shadow, Style.isLightMode ? 0.22 : 0.45)
    }
    // Roon's gallery strip right of the cover (fullscreen_nowplaying_documents_panel): previous, the
    // album's images (a tap shows one and stops the rotation), next, and the PDFs button.
    property int stripTop: 0
    Column {
        id: galleryStrip
        readonly property int fit: Math.max(1, Math.floor((cover.height - 2 * 36 - 40) / 56))
        visible: root.hasGallery && (!root.low || root.lowCover >= 240)
        x: cover.x + cover.width + Style.spacingS
        y: cover.y
        width: 48
        spacing: Style.spacingS
        LoomIconButton { visible: root.gallery.length > 1; iconName: "keyboard_arrow_up"; buttonSize: 36; tooltipText: "Previous"; enabled: root.stripTop > 0; onClicked: root.stripTop = Math.max(0, root.stripTop - galleryStrip.fit) }
        Repeater {
            model: root.gallery.slice(root.stripTop, root.stripTop + galleryStrip.fit)
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: 48; height: 48; radius: Style.cornerRadiusS
                color: Style.chipSurfaceNested
                border.width: root.galleryIndex === root.stripTop + index ? 2 : 0
                border.color: Style.primary
                Image { anchors.fill: parent; anchors.margins: 2; source: modelData.url ? modelData.url + (modelData.url.indexOf("?") < 0 ? "?scale=96sq" : "") : ""; fillMode: Image.PreserveAspectCrop; asynchronous: true }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { root.galleryHeld = true; root.galleryIndex = root.stripTop + index; } }
            }
        }
        LoomIconButton { visible: root.gallery.length > 1; iconName: "keyboard_arrow_down"; buttonSize: 36; tooltipText: "Next"; enabled: root.stripTop + galleryStrip.fit < root.gallery.length; onClicked: root.stripTop = Math.min(root.gallery.length - 1, root.stripTop + galleryStrip.fit) }
        Column {
            readonly property int n: (root.npAlbum.documents || []).length
            visible: n > 0
            width: 48
            LoomIconButton { anchors.horizontalCenter: parent.horizontalCenter; iconName: "picture_as_pdf"; variant: "tonal"; tooltipText: parent.n === 1 ? "1 PDF" : parent.n + " PDFs"; onClicked: docPicker.get().openWith(root.npAlbum.documents) }
            LineText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: parent.n === 1 ? "1 PDF" : parent.n + " PDFs"; font.pixelSize: 10; color: Style.onSurfaceVariant }
        }
    }
    Lazy { id: docPicker; DocumentDialog {} }
    CoverArt {
        id: cover
        visible: root.playing
        imageKey: root.channelMode ? (root.channel.image || root.np.image || "") : root.inputMode ? (root.audioInput.image || "") : (root.np.image || "")
        // A gallery image (rotating, or picked from the strip) over the cover on Now playing.
        Image {
            anchors.fill: parent
            visible: root.column && root.galleryUrl !== ""
            source: root.galleryUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize.width: 1000
        }
        requestSize: 1000
        opacity: root.artHeld ? 0 : 1
        radius: root.column ? Style.cornerRadiusXL : Style.cornerRadiusL
        x: !root.column ? root.gutter : root.hero && root.low ? root.groupX : root.colX + (root.colW - root.coverW) / 2
        y: !root.column ? root.bodyTop : root.hero && root.low ? root.bodyTop + (root.bodyH - root.coverW) / 2 : root.colY
        width: root.coverW
        height: width
        Behavior on x { enabled: root.moving; Move {} }
        Behavior on y { enabled: root.moving; Move {} }
        Behavior on width { enabled: root.moving; Move {} }
    }

    // --- Now playing: the info block ----------------------------------------------------------
    Column {
        id: heroInfo
        onImplicitHeightChanged: if (implicitHeight > root.infoH) root.infoH = implicitHeight
        visible: root.playing && opacity > 0
        opacity: root.column ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
        width: root.heroInfoW
        x: root.infoX
        y: root.infoY
        Behavior on x { enabled: root.moving; Move {} }
        Behavior on y { enabled: root.moving; Move {} }
        spacing: Style.spacingS

        // An audio input (Roon Connect, line in): its icon, name and the X that stops the zone.
        Row {
            visible: root.inputMode
            spacing: Style.spacingS
            DIcon { size: Style.iconSize; name: "input"; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            LineText { text: root.audioInput.displayName || ""; font.pixelSize: Style.fontSizeLarge; anchors.verticalCenter: parent.verticalCenter }
            LoomIconButton { iconName: "close"; tooltipText: "Stop"; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.stop() }
        }
        // A live radio channel: the station (and its place), a card that opens the station page.
        // The card (fullscreen_now_playing.radio_station_details) opens the station page; the heart (radio_favorite) adds the
        // station to My Live Radio or takes it out.
        Item {
            visible: root.channelMode
            width: parent.width
            height: stationCard.height
            Column {
                id: stationCard
                width: parent.width - stationHeart.width - Style.spacingS
                LineText { width: parent.width; text: root.channel.name || ""; font.pixelSize: Style.fontSizeXXLarge; wrapMode: Text.WordWrap }
                LineText { visible: text !== ""; text: root.channel.location || ""; color: Style.onSurfaceVariant }
            }
            MouseArea {
                anchors.fill: stationCard
                cursorShape: Qt.PointingHandCursor
                enabled: !!(root.channel.key || root.channel.oid)
                onClicked: Window.window.navigate("radiostation", { key: String(root.channel.key || root.channel.oid) })
            }
            LoomIconButton {
                id: stationHeart
                anchors.right: parent.right
                anchors.rightMargin: (Style.iconSize - width) / 2
                anchors.top: parent.top
                visible: !!(root.channel.oid || root.channel.key)
                iconName: "favorite"
                iconFilled: !!root.channel.inLibrary
                iconColor: root.channel.inLibrary ? Style.error : Style.onSurfaceVariant
                tooltipText: root.channel.inLibrary ? "Remove from library" : "Add to library"
                onClicked: Roon.muse("stationLibrary", { oid: root.channel.oid || root.channel.key, add: !root.channel.inLibrary })
            }
        }
        // Roon's red marks above the title.
        LineText {
            visible: text !== ""
            text: root.currentRow && root.currentRow.available === false ? "Unavailable" : (root.currentRow && root.currentRow.corrupt) || (root.npFile.file || {}).corrupt ? "Corrupt" : ""
            color: Style.error
            font.pixelSize: Style.fontSizeSmall
            font.weight: Style.fontWeightMedium
        }
        // An audio input's three lines.
        Column {
            visible: root.inputMode
            width: parent.width
            LineText { width: parent.width; text: root.audioInput.threeLine1 || ""; font.pixelSize: Style.fontSizeXXLarge; wrapMode: Text.WordWrap }
            LineText { width: parent.width; visible: text !== ""; text: root.audioInput.threeLine2 || ""; font.pixelSize: Style.fontSizeXLarge; wrapMode: Text.WordWrap }
            LineText { width: parent.width; visible: text !== ""; text: root.audioInput.threeLine3 || ""; color: Style.onSurfaceVariant }
        }

        // An interesting performance: Roon shows the work's title as a link to the composition.
        LinkText {
            visible: !root.inputMode && !!(root.info.composition && root.info.composition.key && root.info.composition.title && root.info.composition.title !== root.np.title)
            width: Math.min(implicitWidth, parent.width)
            text: root.info.composition ? root.info.composition.title || "" : ""
            font.pixelSize: Style.fontSizeXLarge
            color: Style.primary
            onActivated: Window.window.openWork(root.info.composition.key)
        }
        // Title (opens the album) and the heart.
        Item {
            visible: !root.inputMode
            width: parent.width
            height: title.height
            LinkText {
                id: title
                width: Math.min(implicitWidth, parent.width - heart.width - Style.spacingS)
                text: root.channelMode ? (root.channel.trackTitle || root.channel.title || root.np.title || "") : (root.np.title || "")
                font.family: Ui.displayFamily(text)
                font.weight: Ui.displayWeight(text)
                font.pixelSize: root.fullH < 560 || root.heroInfoW < 480 ? Style.fontSizeXXLarge * 1.15 : Style.fontSizeDisplay
                // Fixed line pitch: the CJK fallback's taller line box spread mixed titles apart.
                lineHeightMode: Text.FixedHeight
                lineHeight: Math.round(font.pixelSize * 1.18)
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                verticalAlignment: Text.AlignTop
                linkEnabled: !!root.info.albumKey
                onActivated: root.openAlbum(root.info.albumKey)
            }
            TrackHeart {
                id: heart
                row: root.currentRow
                x: root.low ? title.width + Style.spacingS : parent.width - width + (width - Style.iconSize) / 2
                // centred on the first line
                y: Math.max(0, title.font.pixelSize * 0.6 - height / 2)
            }
        }
        // A recording queued as several tracks: "Part x of y", the part title, numbered chips, "N more...".
        Column {
            readonly property int part: root.currentRow ? (root.currentRow.currentPart || 0) : 0
            readonly property int count: root.currentRow ? (root.currentRow.partCount || 0) : 0
            readonly property int maxParts: 12
            visible: !root.inputMode && count > 1
            width: parent.width
            spacing: Style.spacingXS
            LinkText { text: "Part " + parent.part + " of " + parent.count; color: Style.primary; onActivated: root.viewParts(root.currentRow.id) }
            Flow {
                width: parent.width
                spacing: Style.spacingXS
                Repeater {
                    model: Math.min(parent.parent.count, parent.parent.maxParts)
                    delegate: Rectangle {
                        required property int index
                        readonly property bool on: index + 1 === parent.parent.part
                        width: 28; height: 28; radius: 14
                        color: on ? Style.primary : Style.chipSurfaceNested
                        LineText { anchors.centerIn: parent; text: String(index + 1); color: parent.on ? Style.onPrimary : Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.viewParts(root.currentRow.id) }
                    }
                }
                LinkText {
                    visible: parent.parent.count > parent.parent.maxParts
                    text: (parent.parent.count - parent.parent.maxParts) + " more..."
                    color: Style.primary
                    onActivated: root.viewParts(root.currentRow.id)
                }
            }
        }
        // "On <album>", or for a live show "<artist> - <show>" and Roon's date · place line.
        LinkLine {
            width: parent.width
            visible: root.albumTitle !== "" && !root.inputMode
            label: root.npFile.isShow ? "" : "On"
            links: [{ key: root.info.albumKey || "", name: root.npFile.isShow && root.np.artist ? root.np.artist + " - " + root.albumTitle : root.albumTitle }]
            fontSize: Style.fontSizeLarge
            maximumLineCount: 1
            elide: Text.ElideRight
            onActivated: key => root.openAlbum(key)
        }
        LineText {
            visible: !!root.npFile.isShow && text !== ""
            width: parent.width
            text: root.npFile.showLine || ""
            color: Style.onSurfaceVariant
        }
        Column {
            width: parent.width
            spacing: Style.spacingXS
            visible: !root.inputMode
            Repeater {
                model: root.creditGroups
                delegate: CreditLine {
                    required property var modelData
                    width: parent.width
                    label: modelData.label
                    people: modelData.people
                    fontSize: Style.fontSizeMedium
                    // A long cast keeps the block in proportion; Credits has everyone.
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    onOpenArtist: key => root.openArtist(key)
                }
            }
            LineText {
                width: parent.width
                visible: !(root.info.performedBy || []).length && text !== ""
                text: root.channelMode ? [root.channel.mainPerformer || root.channel.subtitle || "", root.channel.albumTitle ? "on " + root.channel.albumTitle : ""].filter(x => !!x).join(" · ") : (root.np.artist || "")
                font.pixelSize: Style.fontSizeLarge
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
            }
            // Roon's "More..." when the performers don't fit: the whole list (queue_performers_menu).
            LinkText {
                visible: (root.info.performedBy || []).length > 3
                text: "More..."
                color: Style.primary
                onActivated: performersList.get().open()
            }
        }
        // Streaming tracks: "Add album to library", or "In my library" once it is.
        LinkText {
            visible: !root.inputMode && !!root.npFile.source && root.npFile.source !== "local" && !root.npFile.isShow && !!root.info.oid
            text: root.npFile.albumInLibrary ? "In my library" : "Add album to library"
            linkEnabled: !root.npFile.albumInLibrary
            color: root.npFile.albumInLibrary ? Style.onSurfaceVariant : Style.primary
            onActivated: Roon.itemAction("track", root.info.oid, "addLibrary")
        }
        // The signal path's light, the format line and dynamic range (Show track format).
        NpFormatLine {
            id: quality
            visible: showFormat || signalShown
            showFormat: Roon.nowPlayingFormat && !root.inputMode && !root.channelMode
            signalShown: !!root.bar && root.bar.signalShown
            onOpenSignalPath: root.bar.openSignalPath()
            width: parent.width
            file: root.npFile.file || ({})
            source: root.npFile.source || ""
            fallback: root.info.format || root.np.format || ""
        }
        // Picked by Roon Radio, with its thumbs (and Roon's thanks after a thumbs up).
        Row {
            visible: root.canFeedback
            spacing: Style.spacingS
            LineText {
                text: root.thanked ? "Got it! your feedback helps improve Roon Radio" : "Picked by Roon Radio"
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
                anchors.verticalCenter: parent.verticalCenter
            }
            LoomIconButton {
                id: thumbUp
                visible: !root.thanked
                anchors.verticalCenter: parent.verticalCenter
                iconName: "thumb_up"
                iconFilled: !!root.feedbackRow && !!root.feedbackRow.thumbsUp
                iconColor: iconFilled ? Style.primary : Style.onSurfaceVariant
                tooltipText: iconFilled ? "Remove thumbs up" : "Thumbs up"
                onClicked: { const up = !root.feedbackRow.thumbsUp; Roon.muse("radioThumb", { id: root.feedbackRow.id, up: up }); if (up) { root.thanked = true; thanks.restart(); } }
            }
            LoomIconButton {
                id: thumbDown
                visible: !root.thanked
                anchors.verticalCenter: parent.verticalCenter
                iconName: "thumb_down"
                iconColor: Style.onSurfaceVariant
                tooltipText: "Thumbs down"
                onClicked: { Roon.muse("radioThumbDown", { id: root.feedbackRow.id }); npAlerts.thumbDown({ id: root.feedbackRow.id, title: root.np.title }); }
            }
        }
    }
    FullControls {
        id: fullControls
        visible: root.playing
        bar: root.bar
        brief: !root.column
        signalAnchor: root.column ? quality.signalLight : headerLight
        shown: root.visible && !root.artHeld
        lyricsOpen: root.current === "Lyrics"
        onToggleLyrics: root.toggleLyrics()
        width: root.column ? root.heroInfoW : root.avail
        x: root.column ? root.infoX : root.gutter
        y: !root.column ? root.height - root.gutter - root.alertSlot - implicitHeight : root.infoY + heroInfo.implicitHeight + Style.spacingL
        Behavior on x { enabled: root.moving; Move {} }
        Behavior on y { enabled: root.moving; Move {} }
        Behavior on width { enabled: root.moving; Move {} }
    }
    function toggleLyrics() { selectPage(current === "Lyrics" ? "Nowplaying" : "Lyrics"); }

    // --- other pages in a narrow window: a header row beside the small cover ------------------
    Column {
        id: compact
        visible: root.playing && opacity > 0
        opacity: root.column ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
        x: root.gutter + 72 + Style.spacingL
        y: root.bodyTop + (72 - implicitHeight) / 2
        width: root.avail - 72 - Style.spacingL - (headerLight.visible ? headerLight.width : 0)
        spacing: Style.spacingXXS
        LinkText {
            width: Math.min(implicitWidth, parent.width)
            text: root.np.title || ""
            font.family: Ui.displayFamily(text)
            font.weight: Ui.displayWeight(text)
            font.pixelSize: Style.fontSizeXLarge
            renderType: Text.QtRendering
            wrapMode: Text.NoWrap
            maximumLineCount: 1
            elide: Text.ElideRight
            linkEnabled: !!root.info.albumKey
            onActivated: root.openAlbum(root.info.albumKey)
        }
        CreditLine {
            width: parent.width
            people: root.info.performedBy || []
            fontSize: Style.fontSizeMedium
            wrapMode: Text.NoWrap
            maximumLineCount: 1
            elide: Text.ElideRight
            onOpenArtist: key => root.openArtist(key)
        }
        LineText {
            width: parent.width
            visible: !(root.info.performedBy || []).length && text !== ""
            text: root.np.artist || ""
            color: Style.onSurfaceVariant
        }
    }

    SignalChip {
        id: headerLight
        visible: compact.visible && !!root.bar && root.bar.signalShown
        opacity: compact.opacity
        dotOnly: true
        x: root.gutter + root.avail - width + (width - 20) / 2
        y: root.bodyTop + (72 - height) / 2
        sp: Roon.signalPath || ({})
        onClicked: root.bar.openSignalPath()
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
            LineText { id: lyricsHeading; text: "Lyrics"; font.pixelSize: Style.fontSizeXXLarge; font.weight: Style.fontWeightMedium }
            LyricsView {
                id: npLyrics
                anchors.fill: parent
                anchors.topMargin: lyricsHeading.height + Style.spacingM
                fontSize: root.clamp(Math.min(parent.height / 12, parent.width / 11), Style.fontSizeXLarge, Style.fontSizeDisplay)
            }
        }
        // Disc art: the disc's own image, large.
        PageSlot {
            type: "Disc"
            CoverArt {
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height)
                height: width
                imageKey: root.npFile.discImage || ""
                requestSize: 1000
                radius: width / 2
            }
        }
        // Artist photo: the performers' photos full-bleed, cycling; a round avatar when there is no photo.
        PageSlot {
            type: "Clean"
            property int shown: 0
            readonly property var who: root.photos.length ? root.photos[shown % root.photos.length] : ({})
            Timer { interval: 12000; repeat: true; running: parent.active && root.photos.length > 1; onTriggered: parent.shown++ }
            CoverArt {
                visible: !!parent.who.photo
                anchors.fill: parent
                imageKey: parent.who.photo || ""
                aspect: parent.width / Math.max(1, parent.height) > 1.8 ? "16by7" : "4by3"
                requestSize: 1600
                radius: Style.cornerRadiusXL
            }
            CoverArt {
                visible: !parent.who.photo
                anchors.centerIn: parent
                width: 240; height: 240
                circle: true
                imageKey: parent.who.avatar || ""
                placeholderIcon: "person"
            }
            LineText {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: Style.spacingL
                text: parent.who.name || ""
                font.pixelSize: Style.fontSizeXXLarge
                color: "white"
                style: Text.Raised
                styleColor: "#80000000"
            }
        }
        PageSlot {
            type: "Composition"
            TextPage {
                anchors.fill: parent
                overline: "Composition"
                about: "About this composition"
                heading: (root.info.composition || {}).title || root.np.title || ""
                texts: (root.info.composition || {}).texts || []
            }
        }
        PageSlot {
            type: "Review"
            TextPage {
                anchors.fill: parent
                overline: "Album review"
                about: "About this album"
                mentionsTitle: "Mentioned in this review"
                heading: root.albumTitle
                texts: root.info.review || []
                // Roon's albummetadata beside the review.
                facts: albumFacts.facts(Object.assign({}, root.npAlbum, { rating: undefined }))
            }
        }
        PageSlot {
            type: "Bio"
            TextPage {
                anchors.fill: parent
                overline: "Artist bio"
                about: "About this artist"
                mentionsTitle: "Mentioned in this biography"
                heading: root.artist.name || ""
                texts: root.artist.bioSources || []
                // Several performers with a biography: Roon's dropdown by the name (menu_performer_bio_selector).
                performers: (root.bio.performers || [])
                performerIndex: root.bio.index || 0
                facts: {
                    const a = root.artist, out = [];
                    const add = (l, v) => { if (v) out.push({ label: l, value: String(v) }); };
                    add(a.isGroup ? "Formed" : "Born", [a.born, a.from].filter(x => !!x).join(", "));
                    add(a.isGroup ? "Disbanded" : "Died", [a.died, a.diedPlace].filter(x => !!x).join(", "));
                    add("Also known as", typeof a.aka === "string" ? a.aka : Array.prototype.map.call(a.aka || [], x => x.name || x).join(", "));
                    for (const r of (a.relatives || [])) add(r.heading, (r.people || []).map(p => p.name).join(", "));
                    add("Around the web", Array.prototype.map.call(a.links || [], l => l.name || l.label || l.url).join(", "));
                    return out;
                }
            }
        }
        PageSlot {
            type: "Credits"
            DFlickable {
                anchors.fill: parent
                contentHeight: creditsCol.height + Style.spacingXL
                clip: true
                Column {
                    id: creditsCol
                    width: Math.min(parent.width, 760 * root.textScale)
                    spacing: Style.spacingL * root.textScale
                    // The role column is as wide as its longest role (at most 35 %), so the roles sit by the
                    // section titles instead of floating mid-page.
                    FontMetrics { id: roleFm; font.family: Style.fontFamily; font.pixelSize: Style.fontSizeLarge * root.textScale }
                    readonly property real roleW: {
                        let m = 0;
                        for (const s of sections) for (const r of s.rows) m = Math.max(m, roleFm.advanceWidth(r.role || ""));
                        return Math.min(width * 0.35, Math.ceil(m) + 1);
                    }
                    // Roon's Credits page: "Track credits", then Release information, Composers and performers,
                    // Production; each row the role (right aligned) and the name (artist link; a Label role
                    // opens the album browser on that label).
                    readonly property var sections: {
                        const out = [];
                        const rel = root.npFile.releaseInformation || [];
                        if (rel.length) out.push({ title: "Release information", rows: rel.map(r => ({ role: r.label, name: r.value, key: "" })) });
                        for (const s of ["Composers and performers", "Production"]) {
                            const rows = (root.npFile.credits || []).filter(c => (c.section || "Composers and performers") === s).map(c => ({ role: c.role, name: c.name, key: c.key }));
                            if (rows.length) out.push({ title: s, rows: rows });
                        }
                        return out;
                    }
                    LineText { text: "Track credits"; font.pixelSize: Style.fontSizeXXLarge * root.textScale; font.weight: Style.fontWeightMedium }
                    Repeater {
                        model: creditsCol.sections
                        delegate: Column {
                            required property var modelData
                            width: creditsCol.width
                            spacing: Style.spacingXS
                            LineText { text: modelData.title; font.pixelSize: Style.fontSizeMedium * root.textScale; font.weight: Style.fontWeightMedium; color: Style.primary }
                            Repeater {
                                model: modelData.rows
                                delegate: Row {
                                    required property var modelData
                                    width: creditsCol.width
                                    spacing: Style.spacingL
                                    LineText { width: creditsCol.roleW; horizontalAlignment: Text.AlignRight; text: modelData.role || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeLarge * root.textScale }
                                    LinkText {
                                        width: Math.min(implicitWidth, parent.width * 0.6)
                                        text: modelData.name || ""
                                        font.pixelSize: Style.fontSizeLarge * root.textScale
                                        linkEnabled: !!modelData.key || modelData.role === "Label"
                                        color: linkEnabled ? Style.primary : Style.onSurface
                                        onActivated: modelData.key ? root.openArtist(modelData.key) : Window.window.openLabel(modelData.name)
                                    }
                                }
                            }
                        }
                    }
                    Repeater {
                        model: creditsCol.sections.length ? [] : root.creditGroups
                        delegate: Column {
                            required property var modelData
                            width: creditsCol.width
                            spacing: Style.spacingXS
                            LineText { text: modelData.label; font.pixelSize: Style.fontSizeMedium * root.textScale; color: Style.onSurfaceVariant }
                            CreditLine {
                                width: parent.width
                                people: modelData.people
                                fontSize: Style.fontSizeXXLarge * root.textScale
                                onOpenArtist: key => root.openArtist(key)
                            }
                        }
                    }
                }
            }
        }
    }

    // --- switcher in the top bar strip: over the player's middle where it fits, else beside the buttons ----------------
    Row {
        id: switcher
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingM
        y: (root.topInset - height) / 2
        spacing: Style.spacingS
        readonly property real middle: (root.width - root.queueRoom - strip.width) / 2
        readonly property real actionsX: root.width - Style.spacingM - (gear.width + spacing) * (1 + (more.visible ? 1 : 0) + (mic.visible ? 1 : 0))
        readonly property bool centred: middle >= Style.spacingL + Style.buttonHeightS + Style.spacingL && middle + strip.width <= actionsX - Style.spacingM
        // ⌄ sits at the left of the strip.
        readonly property real room: root.width - Style.spacingM * 2 - 2 * Style.buttonHeightS - 2 - Style.spacingL - (gear.width + spacing) * (1 + (more.visible ? 1 : 0) + (mic.visible ? 1 : 0))
        // Icons only when even the selected label doesn't fit; if the icons alone are still wider
        // than the strip (a small window with the queue open), they scroll instead of covering ✕.
        Flickable {
            id: strip
            visible: root.pages.length > 1
            anchors.verticalCenter: parent.verticalCenter
            transform: Translate { x: switcher.centred ? switcher.middle - switcher.x - strip.x : 0 }
            width: Math.min(group.implicitWidth, Math.max(0, switcher.room))
            height: group.height
            contentWidth: group.implicitWidth
            contentHeight: group.height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: contentWidth > width
            // Keep the current page in view.
            contentX: contentWidth > width && root.pages.length > 1 ? (contentWidth - width) * root.currentIndex / (root.pages.length - 1) : 0
            Behavior on contentX { NumberAnimation { duration: Style.expressiveDurations.expressiveFastSpatial; easing.type: Easing.OutCubic } }
            ConnectedButtonGroup {
                id: group
                buttonHeight: Ui.compact ? Style.buttonHeightXS : Style.buttonHeightS
                options: root.pages.map(t => ({ text: root.pageInfo[t].text, icon: root.pageInfo[t].icon, value: t }))
                value: root.current
                labelMode: measureAll.implicitWidth <= switcher.room ? "all" : measureSelected.implicitWidth <= switcher.room ? "selected" : "none"
                onSelected: v => root.selectPage(v)
            }
        }
        LoomIconButton {
            id: mic
            visible: !!root.np.title && !!Roon.lyrics.synced
            anchors.verticalCenter: parent.verticalCenter
            iconName: "mic"
            tooltipText: "Karaoke"
            onClicked: root.openKaraoke()
        }
        LoomIconButton {
            id: gear
            anchors.verticalCenter: parent.verticalCenter
            iconName: "tune"
            tooltipText: "Customize"
            onClicked: customize.get().open()
        }
        LoomIconButton {
            id: more
            visible: !!root.info.oid
            anchors.verticalCenter: parent.verticalCenter
            iconName: "more_vert"
            tooltipText: "More"
            onClicked: root.trackMenu(root.info.oid, more)
        }
    }
    // Widths of the switcher with every label / only the selected one, to pick its labelMode.
    ConnectedButtonGroup { id: measureAll; opacity: 0; enabled: false; buttonHeight: group.buttonHeight; options: group.options; value: group.value; labelMode: "all" }
    ConnectedButtonGroup { id: measureSelected; opacity: 0; enabled: false; buttonHeight: group.buttonHeight; options: group.options; value: group.value; labelMode: "selected" }

    Lazy { id: customize; NpCustomizeDialog {} }

    // --- pieces -------------------------------------------------------------------------------
    component Move: NumberAnimation { duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial }
    component PageSlot: Item {
        id: slot
        property string type
        readonly property bool active: root.current === type
        readonly property int order: root.pages.indexOf(type)
        anchors.fill: parent
        visible: opacity > 0
        opacity: active ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
        transform: Translate {
            x: slot.active ? 0 : slot.order < root.currentIndex ? -48 : 48
            Behavior on x { NumberAnimation { duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial } }
        }
    }

    // Roon's performers list (queue_performers_menu): names with an id link to the artist.
    Lazy {
        id: performersList
        LoomDialog {
            id: performersList
            heading: "Performers"
            dialogWidth: 380
            Repeater {
                model: root.info.performedBy || []
                delegate: LinkText {
                    required property var modelData
                    width: parent.width
                    text: modelData.name || ""
                    linkEnabled: !!modelData.key
                    color: modelData.key ? Style.primary : Style.onSurface
                    onActivated: { performersList.close(); root.openArtist(modelData.key); }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: performersList.close() } ]
        }
    }
    RadioAlerts {
        id: npAlerts
        z: 50
        comingUp: true
        suppressBar: Ui.compact && root.queueRoom > 0
        onOpenQueue: root.openQueue()
        readonly property real edge: root.width - root.queueRoom - Style.spacingXL
        width: Math.min(420, root.alertBeside ? root.alertSide : root.width - root.queueRoom - root.gutter * 2)
        x: root.alertBeside ? edge - width : (root.width - root.queueRoom - width) / 2
        y: root.height - root.gutter - height
    }

    // Roon's editorial text pages: an overline, the subject in the display face, the text of the
    // first source in her order, chips for the other sources.
    component TextPage: DFlickable {
        id: tp
        property string overline
        property string heading
        property var texts: []
        property int sourceIndex: 0
        property string about: ""           // Roon's "About this album / composition / artist" language list
        property string mentionsTitle: ""   // "Mentioned in this review / biography"
        property var facts: []              // the metadata / facts column
        property var performers: []         // the Bio page's performers with a biography
        property int performerIndex: 0
        readonly property var shown: texts.length ? texts[Math.min(sourceIndex, texts.length - 1)] : null
        onTextsChanged: sourceIndex = 0
        contentHeight: tpCol.height + Style.spacingXL
        clip: true
        Column {
            id: tpCol
            width: Math.min(tp.width, 760 * root.textScale)
            spacing: Style.spacingM * root.textScale
            LineText { text: tp.overline; font.pixelSize: Style.fontSizeMedium * root.textScale; font.weight: Style.fontWeightMedium; color: Style.primary }
            Row {
                width: parent.width
                spacing: Style.spacingS
                LineText {
                    width: Math.min(implicitWidth, parent.width - (perfPick.visible ? perfPick.width + Style.spacingS : 0))
                    text: tp.heading
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Style.fontSizeDisplay * root.textScale
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                // menu_performer_bio_selector: the track's performers with a biography, the shown one marked.
                LoomIconButton {
                    id: perfPick
                    visible: tp.performers.length >= 2
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "arrow_drop_down"
                    tooltipText: "Artist bio"
                    onClicked: perfMenu.open()
                    ActionMenu {
                        id: perfMenu
                        y: perfPick.height
                        items: tp.performers.map((p, i) => ({ text: p.name, action: String(i), checked: i === tp.performerIndex }))
                        onTriggered: a => Roon.muse("nowPlayingBioIndex", { index: parseInt(a) })
                    }
                }
            }
            LineText { visible: tp.about !== "" && tp.texts.length > 1; text: tp.about; font.pixelSize: Style.fontSizeMedium * root.textScale; color: Style.onSurfaceVariant }
            Flow {
                visible: tp.texts.length > 1
                width: parent.width
                spacing: Style.spacingXS
                Repeater {
                    model: tp.texts
                    delegate: LoomChip {
                        required property var modelData
                        required property int index
                        text: modelData.source + (modelData.language ? " · " + modelData.language : "")
                        selected: index === tp.sourceIndex
                        onClicked: tp.sourceIndex = index
                    }
                }
            }
            LineText {
                id: tpBody
                width: parent.width
                text: tp.shown ? Ui.formatEditorialHtml(tp.shown.text || "", Style.primary) : ""
                textFormat: Text.RichText
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Style.fontSizeLarge * root.textScale
                lineHeight: 1.45
                // Roon links its own artists by bare PerformerId; web links go to the browser.
                onLinkActivated: link => {
                    if (/^\d+$/.test(link))
                        root.openArtist(link);
                    else if (/^https?:\/\//i.test(link))
                        Ui.openExternal(link);
                    else if (/^\/\//.test(link))
                        Ui.openExternal("https:" + link);
                }
                HoverHandler { cursorShape: tpBody.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            LineText {
                visible: !!tp.shown
                text: tp.shown ? "From " + tp.shown.source + (tp.shown.author ? " · " + tp.shown.author : "") : ""
                font.pixelSize: Style.fontSizeSmall * root.textScale
                color: Style.onSurfaceVariant
            }
            // "Mentioned in this review / biography": the albums and artists the text links to.
            LineText {
                visible: tp.mentionsTitle !== "" && !!tp.shown && (tp.shown.mentions || []).length > 0
                text: tp.mentionsTitle
                topPadding: Style.spacingM
                font.pixelSize: Style.fontSizeLarge * root.textScale
                font.weight: Style.fontWeightMedium
            }
            Flow {
                visible: tp.mentionsTitle !== "" && !!tp.shown && (tp.shown.mentions || []).length > 0
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: tp.shown ? tp.shown.mentions || [] : []
                    delegate: LoomChip {
                        required property var modelData
                        iconName: modelData.kind === "album" ? "album" : "person"
                        text: modelData.name
                        onClicked: modelData.kind === "album" ? root.openAlbum(modelData.key) : root.openArtist(modelData.key)
                    }
                }
            }
            // The facts column (Roon's albummetadata / artistmetadata).
            Repeater {
                model: tp.facts
                delegate: Row {
                    required property var modelData
                    width: tpCol.width
                    spacing: Style.spacingL
                    LineText { width: 160 * root.textScale; text: modelData.label; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeMedium * root.textScale }
                    LineText { width: parent.width - 160 * root.textScale - Style.spacingL; text: modelData.value; font.pixelSize: Style.fontSizeMedium * root.textScale; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
            }
        }
    }
}
