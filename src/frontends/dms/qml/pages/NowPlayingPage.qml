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
    readonly property real heroY: split ? Math.max(bodyTop, (height - splitCover) / 2)   // centred in the page, not in what is left under the top bar
                                : side ? sideTop + (sideH - sideCover) / 2
                                : bodyTop + Math.max(0, (bodyH - stackCover - Ui.spacingXL - heroInfo.implicitHeight) / 2)
    // Other pages: compact column (wide) or a header row (narrow).
    readonly property real colW: clamp(width * 0.22, 280, 360)
    readonly property real headerH: 88
    readonly property real contentX: split ? gutter + colW + gap : gutter
    // The page's content starts level with the cover beside it (bodyTop + 8), not 8 px above it.
    readonly property real contentY: split ? bodyTop + Ui.spacingS : bodyTop + headerH + Ui.spacingL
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
        textPage: ["Lyrics", "Composition", "Review", "Bio", "Credits"].indexOf(root.current) >= 0
        channel: root.channelMode
        clean: root.current === "Clean"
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
    // Roon's gallery strip right of the cover (fullscreen_nowplaying_documents_panel): previous, the
    // album's images (a tap shows one and stops the rotation), next, and the PDFs button.
    property int stripTop: 0
    Column {
        id: galleryStrip
        readonly property int fit: Math.max(1, Math.floor((cover.height - 2 * 36 - 40) / 56))
        visible: root.hero && root.split && root.playing && (root.gallery.length > 1 || (root.npAlbum.documents || []).length > 0)
        x: cover.x + cover.width + Ui.spacingS
        y: cover.y
        width: 48
        spacing: Ui.spacingS
        DIconButton { visible: root.gallery.length > 1; icon: "keyboard_arrow_up"; buttonSize: 36; tooltip: "Previous"; enabled: root.stripTop > 0; onClicked: root.stripTop = Math.max(0, root.stripTop - galleryStrip.fit) }
        Repeater {
            model: root.gallery.slice(root.stripTop, root.stripTop + galleryStrip.fit)
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: 48; height: 48; radius: Theme.radius("s")
                color: Theme.surfaceContainerHigh
                border.width: root.galleryIndex === root.stripTop + index ? 2 : 0
                border.color: Theme.primary
                Image { anchors.fill: parent; anchors.margins: 2; source: modelData.url ? modelData.url + (modelData.url.indexOf("?") < 0 ? "?scale=96sq" : "") : ""; fillMode: Image.PreserveAspectCrop; asynchronous: true }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { root.galleryHeld = true; root.galleryIndex = root.stripTop + index; } }
            }
        }
        DIconButton { visible: root.gallery.length > 1; icon: "keyboard_arrow_down"; buttonSize: 36; tooltip: "Next"; enabled: root.stripTop + galleryStrip.fit < root.gallery.length; onClicked: root.stripTop = Math.min(root.gallery.length - 1, root.stripTop + galleryStrip.fit) }
        Column {
            readonly property int n: (root.npAlbum.documents || []).length
            visible: n > 0
            width: 48
            DIconButton { anchors.horizontalCenter: parent.horizontalCenter; icon: "picture_as_pdf"; variant: "tonal"; tooltip: parent.n === 1 ? "1 PDF" : parent.n + " PDFs"; onClicked: docPicker.openWith(root.npAlbum.documents) }
            StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: parent.n === 1 ? "1 PDF" : parent.n + " PDFs"; font.pixelSize: 10; color: Theme.onSurfaceVariant }
        }
    }
    DocumentDialog { id: docPicker }
    CoverArt {
        id: cover
        visible: root.playing
        imageKey: root.channelMode ? (root.channel.image || root.np.image || "") : root.inputMode ? (root.audioInput.image || "") : (root.np.image || "")
        // A gallery image (rotating, or picked from the strip) over the cover on Now playing.
        Image {
            anchors.fill: parent
            visible: root.hero && root.galleryUrl !== ""
            source: root.galleryUrl
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            sourceSize.width: 1000
        }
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

        // An audio input (Roon Connect, line in): its icon, name and the X that stops the zone.
        Row {
            visible: root.inputMode
            spacing: Ui.spacingS
            DIcon { name: "input"; color: Theme.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            StyledText { text: root.audioInput.displayName || ""; font.pixelSize: Ui.fontSizeLarge; anchors.verticalCenter: parent.verticalCenter }
            DIconButton { icon: "close"; tooltip: "Stop"; anchors.verticalCenter: parent.verticalCenter; onClicked: Roon.stop() }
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
                width: parent.width - stationHeart.width - Ui.spacingS
                StyledText { width: parent.width; text: root.channel.name || ""; font.pixelSize: Ui.fontSizeXXLarge; wrapMode: Text.WordWrap }
                StyledText { visible: text !== ""; text: root.channel.location || ""; color: Theme.onSurfaceVariant }
            }
            MouseArea {
                anchors.fill: stationCard
                cursorShape: Qt.PointingHandCursor
                enabled: !!(root.channel.key || root.channel.oid)
                onClicked: Window.window.navigate("radiostation", { key: String(root.channel.key || root.channel.oid) })
            }
            DIconButton {
                id: stationHeart
                anchors.right: parent.right
                anchors.top: parent.top
                visible: !!(root.channel.oid || root.channel.key)
                icon: "favorite"
                iconFilled: !!root.channel.inLibrary
                iconColor: root.channel.inLibrary ? Theme.error : Theme.onSurfaceVariant
                tooltip: root.channel.inLibrary ? "Remove from library" : "Add to library"
                onClicked: Roon.muse("stationLibrary", { oid: root.channel.oid || root.channel.key, add: !root.channel.inLibrary })
            }
        }
        // Roon's red marks above the title.
        StyledText {
            visible: text !== ""
            text: root.currentRow && root.currentRow.available === false ? "Unavailable" : (root.currentRow && root.currentRow.corrupt) || (root.npFile.file || {}).corrupt ? "Corrupt" : ""
            color: Theme.error
            font.pixelSize: Ui.fontSizeSmall
            font.weight: Ui.fontWeightMedium
        }
        // An audio input's three lines.
        Column {
            visible: root.inputMode
            width: parent.width
            StyledText { width: parent.width; text: root.audioInput.threeLine1 || ""; font.pixelSize: Ui.fontSizeXXLarge; wrapMode: Text.WordWrap }
            StyledText { width: parent.width; visible: text !== ""; text: root.audioInput.threeLine2 || ""; font.pixelSize: Ui.fontSizeXLarge; wrapMode: Text.WordWrap }
            StyledText { width: parent.width; visible: text !== ""; text: root.audioInput.threeLine3 || ""; color: Theme.onSurfaceVariant }
        }

        // An interesting performance: Roon shows the work's title as a link to the composition.
        LinkText {
            visible: !root.inputMode && !!(root.info.composition && root.info.composition.key && root.info.composition.title && root.info.composition.title !== root.np.title)
            width: Math.min(implicitWidth, parent.width)
            text: root.info.composition ? root.info.composition.title || "" : ""
            font.pixelSize: Ui.fontSizeXLarge
            color: Theme.primary
            onActivated: Window.window.openWork(root.info.composition.key)
        }
        // Title (opens the album) and the heart.
        Item {
            visible: !root.inputMode
            width: parent.width
            height: title.height
            LinkText {
                id: title
                width: Math.min(implicitWidth, parent.width - heart.width - Ui.spacingS)
                text: root.channelMode ? (root.channel.trackTitle || root.channel.title || root.np.title || "") : (root.np.title || "")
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
        // A recording queued as several tracks: "Part x of y", the part title, numbered chips, "N more...".
        Column {
            readonly property int part: root.currentRow ? (root.currentRow.currentPart || 0) : 0
            readonly property int count: root.currentRow ? (root.currentRow.partCount || 0) : 0
            readonly property int maxParts: 12
            visible: !root.inputMode && count > 1
            width: parent.width
            spacing: Ui.spacingXS
            LinkText { text: "Part " + parent.part + " of " + parent.count; color: Theme.primary; onActivated: root.viewParts(root.currentRow.id) }
            Flow {
                width: parent.width
                spacing: Ui.spacingXS
                Repeater {
                    model: Math.min(parent.parent.count, parent.parent.maxParts)
                    delegate: Rectangle {
                        required property int index
                        readonly property bool on: index + 1 === parent.parent.part
                        width: 28; height: 28; radius: 14
                        color: on ? Theme.primary : Theme.surfaceContainerHighest
                        StyledText { anchors.centerIn: parent; text: String(index + 1); color: parent.on ? Theme.onPrimary : Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.viewParts(root.currentRow.id) }
                    }
                }
                LinkText {
                    visible: parent.parent.count > parent.parent.maxParts
                    text: (parent.parent.count - parent.parent.maxParts) + " more..."
                    color: Theme.primary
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
            fontSize: Ui.fontSizeXLarge
            maximumLineCount: 2
            elide: Text.ElideRight
            onActivated: key => root.openAlbum(key)
        }
        StyledText {
            visible: !!root.npFile.isShow && text !== ""
            width: parent.width
            text: root.npFile.showLine || ""
            color: Theme.onSurfaceVariant
        }
        Column {
            width: parent.width
            spacing: Ui.spacingXS
            visible: !root.inputMode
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
                text: root.channelMode ? [root.channel.mainPerformer || root.channel.subtitle || "", root.channel.albumTitle ? "on " + root.channel.albumTitle : ""].filter(x => !!x).join(" · ") : (root.np.artist || "")
                font.pixelSize: Ui.fontSizeLarge
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
            }
            // Roon's "More..." when the performers don't fit: the whole list (queue_performers_menu).
            LinkText {
                visible: (root.info.performedBy || []).length > 3
                text: "More..."
                color: Theme.primary
                onActivated: performersList.open()
            }
        }
        // Streaming tracks: "Add album to library", or "In my library" once it is.
        LinkText {
            visible: !root.inputMode && !!root.npFile.source && root.npFile.source !== "local" && !root.npFile.isShow && !!root.info.oid
            text: root.npFile.albumInLibrary ? "In my library" : "Add album to library"
            linkEnabled: !root.npFile.albumInLibrary
            color: root.npFile.albumInLibrary ? Theme.onSurfaceVariant : Theme.primary
            onActivated: Roon.itemAction("track", root.info.oid, "addLibrary")
        }
        // The format line and dynamic range (Show track format).
        NpFormatLine {
            visible: Roon.nowPlayingFormat && !root.inputMode && !root.channelMode
            width: parent.width
            file: root.npFile.file || ({})
            source: root.npFile.source || ""
            fallback: root.info.format || root.np.format || ""
        }
        // Picked by Roon Radio, with its thumbs (and Roon's thanks after a thumbs up).
        Row {
            visible: root.canFeedback
            spacing: Ui.spacingS
            StyledText {
                text: root.thanked ? "Got it! your feedback helps improve Roon Radio" : "Picked by Roon Radio"
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeSmall
                anchors.verticalCenter: parent.verticalCenter
            }
            DIconButton {
                id: thumbUp
                visible: !root.thanked
                anchors.verticalCenter: parent.verticalCenter
                icon: "thumb_up"
                iconFilled: !!root.feedbackRow && !!root.feedbackRow.thumbsUp
                iconColor: iconFilled ? Theme.primary : Theme.onSurfaceVariant
                tooltip: iconFilled ? "Remove thumbs up" : "Thumbs up"
                onClicked: { const up = !root.feedbackRow.thumbsUp; Roon.muse("radioThumb", { id: root.feedbackRow.id, up: up }); if (up) { root.thanked = true; thanks.restart(); } }
            }
            DIconButton {
                id: thumbDown
                visible: !root.thanked
                anchors.verticalCenter: parent.verticalCenter
                icon: "thumb_down"
                iconColor: Theme.onSurfaceVariant
                tooltip: "Thumbs down"
                onClicked: { Roon.muse("radioThumbDown", { id: root.feedbackRow.id }); npAlerts.thumbDown({ id: root.feedbackRow.id, title: root.np.title }); }
            }
        }
        Row {
            spacing: Ui.spacingS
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
            StyledText { id: lyricsHeading; text: "Lyrics"; font.pixelSize: Ui.fontSizeXXLarge; font.weight: Ui.fontWeightMedium }
            LyricsView {
                id: npLyrics
                anchors.fill: parent
                anchors.topMargin: lyricsHeading.height + Ui.spacingM
                fontSize: root.clamp(Math.min(parent.height / 12, parent.width / 11), Ui.fontSizeXLarge, Ui.fontSizeDisplay)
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
                radius: Theme.radius("xl")
            }
            CoverArt {
                visible: !parent.who.photo
                anchors.centerIn: parent
                width: 240; height: 240
                circle: true
                imageKey: parent.who.avatar || ""
                placeholderIcon: "person"
            }
            StyledText {
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: Ui.spacingL
                text: parent.who.name || ""
                font.pixelSize: Ui.fontSizeXXLarge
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
                    // The role column is as wide as its longest role (at most 35 %), so the roles sit by the
                    // section titles instead of floating mid-page.
                    FontMetrics { id: roleFm; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge * root.textScale }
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
                    StyledText { text: "Track credits"; font.pixelSize: Ui.fontSizeXXLarge * root.textScale; font.weight: Ui.fontWeightMedium }
                    Repeater {
                        model: creditsCol.sections
                        delegate: Column {
                            required property var modelData
                            width: creditsCol.width
                            spacing: Ui.spacingXS
                            StyledText { text: modelData.title; font.pixelSize: Ui.fontSizeMedium * root.textScale; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                            Repeater {
                                model: modelData.rows
                                delegate: Row {
                                    required property var modelData
                                    width: creditsCol.width
                                    spacing: Ui.spacingL
                                    StyledText { width: creditsCol.roleW; horizontalAlignment: Text.AlignRight; text: modelData.role || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeLarge * root.textScale }
                                    LinkText {
                                        width: Math.min(implicitWidth, parent.width * 0.6)
                                        text: modelData.name || ""
                                        font.pixelSize: Ui.fontSizeLarge * root.textScale
                                        linkEnabled: !!modelData.key || modelData.role === "Label"
                                        color: linkEnabled ? Theme.primary : Theme.onSurface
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

    // Roon's heart cycles favorite -> banned -> none (bans where the library supports them).
    component HeartButton: DIconButton {
        readonly property bool fav: !!root.info.favorite
        readonly property bool banned: !!root.info.banned || (!!root.currentRow && !!root.currentRow.banned)
        visible: !!root.info.oid
        icon: banned ? "heart_broken" : "favorite"
        iconFilled: fav || banned
        checked: fav
        iconColor: banned ? Theme.error : fav ? Theme.primary : Theme.onSurfaceVariant
        tooltip: banned ? "Banned" : fav ? "Favorite" : "Not a favorite"
        onClicked: {
            if (banned) Roon.itemAction("track", root.info.oid, "unban");
            else if (fav) Roon.itemAction("track", root.info.oid, "ban");
            else Roon.trackAction(root.info.oid, "favorite");
        }
    }
    // Roon's performers list (queue_performers_menu): names with an id link to the artist.
    DDialog {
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
                color: modelData.key ? Theme.primary : Theme.onSurface
                onActivated: { performersList.close(); root.openArtist(modelData.key); }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: performersList.close() } ]
    }
    RadioAlerts {
        id: npAlerts
        z: 50
        width: Math.min(420, root.width - Ui.spacingXL * 2)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Ui.spacingXL
    }

    // Roon's editorial text pages: an overline, the subject in the display face, the text of the
    // first source in her order, chips for the other sources.
    component TextPage: Flickable {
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
            Row {
                width: parent.width
                spacing: Ui.spacingS
                StyledText {
                    width: Math.min(implicitWidth, parent.width - (perfPick.visible ? perfPick.width + Ui.spacingS : 0))
                    text: tp.heading
                    font.family: Ui.displayFamily(text)
                    font.weight: Ui.displayWeight(text)
                    font.pixelSize: Ui.fontSizeDisplay * root.textScale
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                // menu_performer_bio_selector: the track's performers with a biography, the shown one marked.
                DIconButton {
                    id: perfPick
                    visible: tp.performers.length >= 2
                    anchors.verticalCenter: parent.verticalCenter
                    icon: "arrow_drop_down"
                    tooltip: "Artist bio"
                    onClicked: perfMenu.open()
                    DMenu {
                        id: perfMenu
                        y: perfPick.height
                        items: tp.performers.map((p, i) => ({ text: p.name, action: String(i), checked: i === tp.performerIndex }))
                        onTriggered: a => Roon.muse("nowPlayingBioIndex", { index: parseInt(a) })
                    }
                }
            }
            StyledText { visible: tp.about !== "" && tp.texts.length > 1; text: tp.about; font.pixelSize: Ui.fontSizeMedium * root.textScale; color: Theme.onSurfaceVariant }
            Flow {
                visible: tp.texts.length > 1
                width: parent.width
                spacing: Ui.spacingXS
                Repeater {
                    model: tp.texts
                    delegate: DChip {
                        required property var modelData
                        required property int index
                        text: modelData.source + (modelData.language ? " · " + modelData.language : "")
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
                        Ui.openExternal(link);
                    else if (/^\/\//.test(link))
                        Ui.openExternal("https:" + link);
                }
                HoverHandler { cursorShape: tpBody.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
            }
            StyledText {
                visible: !!tp.shown
                text: tp.shown ? "From " + tp.shown.source + (tp.shown.author ? " · " + tp.shown.author : "") : ""
                font.pixelSize: Ui.fontSizeSmall * root.textScale
                color: Theme.onSurfaceVariant
            }
            // "Mentioned in this review / biography": the albums and artists the text links to.
            StyledText {
                visible: tp.mentionsTitle !== "" && !!tp.shown && (tp.shown.mentions || []).length > 0
                text: tp.mentionsTitle
                topPadding: Ui.spacingM
                font.pixelSize: Ui.fontSizeLarge * root.textScale
                font.weight: Ui.fontWeightMedium
            }
            Flow {
                visible: tp.mentionsTitle !== "" && !!tp.shown && (tp.shown.mentions || []).length > 0
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: tp.shown ? tp.shown.mentions || [] : []
                    delegate: DChip {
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
                    spacing: Ui.spacingL
                    StyledText { width: 160 * root.textScale; text: modelData.label; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeMedium * root.textScale }
                    StyledText { width: parent.width - 160 * root.textScale - Ui.spacingL; text: modelData.value; font.pixelSize: Ui.fontSizeMedium * root.textScale; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
            }
        }
    }
}
