import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import LoomKirigami

// Now Playing (Roon's Ctrl+S; Elisa's look): a blurred copy of the cover (the disc, a station's or an input's
// picture on their pages) behind everything; Roon's pages in the order and with the switches of
// Roon.nowPlayingPages (Now playing, Disc, Lyrics, Composition, Review, Artist bio, Credits, Artist photo; only
// those with something to show), switched with the tabs on top, ←/→, PageUp/PageDown, Home/End (or a swipe).
// Now playing: cover (with Roon's gallery strip and PDFs beside it, and its rotation), "Unavailable" / "Corrupt",
// title (the work as a link for a recording of a work) + heart (favorite, ban where the Core has bans), "Picked by
// Roon Radio" with thumbs, "On <album>" (a show: "<artist> - <album>" with its date and place), "Add album to
// library", credit lines with "More...", "Part x of y" with chips, the format line and "Dynamic range", ⋮. A zone
// on a Live Radio channel or an audio input shows that instead. On a phone the page also carries the transport
// and a Queue tab. Customize lives in the page's actions.
Kirigami.Page {
    id: page
    title: "Now Playing"
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar
    readonly property bool compact: Router.window ? Router.window.compact : width < 600

    readonly property var np: Roon.nowPlaying
    readonly property var info: Roon.nowPlayingInfo
    readonly property var artist: Roon.nowPlayingArtist
    readonly property var file: Roon.nowPlayingFile || ({})
    readonly property var fi: file.file || ({})
    readonly property var alb: file.album || ({})
    readonly property var zone: Roon.currentZone || ({})
    readonly property string mode: zone.mode || ""
    readonly property bool isChannel: mode === "Channel"
    readonly property bool isInput: mode.indexOf("AudioInput") === 0
    readonly property bool special: isChannel || isInput
    readonly property var channel: zone.channel || ({})
    readonly property var audioInput: zone.audioInput || ({})
    readonly property bool hasTrack: special || !!np.title

    Component.onCompleted: { Roon.wantNowPlayingDetails(true); refreshRow(); }
    Component.onDestruction: {
        Roon.wantNowPlayingDetails(false);
        if (galleryOid !== "") Roon.muse("albumImagesClear");
    }
    function reload() { Roon.wantNowPlayingDetails(true); }

    actions: [
        Kirigami.Action {
            icon.name: "configure"
            text: "Customize"
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: page.openCustomize()
        }
    ]
    function openCustomize() { if (Router.window) Router.window.openNpCustomize(); }

    // ---------------------------------------------------------------- the playing queue row
    // Roon's page reads the queue item for "Unavailable" / "Corrupt", Roon Radio's pick and the parts of a work.
    property var curRow: ({})
    function refreshRow() {
        const m = Roon.queue, n = m ? m.count : 0;
        for (let i = 0; i < n; i++) {
            const r = m.get(i);
            if (r.current) {
                curRow = r;
                return;
            }
        }
        curRow = ({});
    }
    Timer { id: rowTimer; interval: 0; onTriggered: page.refreshRow() }
    Connections {
        target: Roon.queue
        function onModelReset() { rowTimer.restart(); }
        function onRowsInserted() { rowTimer.restart(); }
        function onRowsRemoved() { rowTimer.restart(); }
        function onDataChanged() { rowTimer.restart(); }
        function onLayoutChanged() { rowTimer.restart(); }
        function onCountChanged() { rowTimer.restart(); }
    }
    readonly property var radioRow: curRow.fromRadio ? curRow : null
    readonly property int partCount: Number(curRow.partCount) || 1
    readonly property int currentPart: Number(curRow.currentPart) || 0
    readonly property bool multi: partCount > 1 && currentPart > 0
    readonly property bool corrupt: !!curRow.corrupt || !!fi.corrupt
    readonly property bool unavailable: curRow.available === false

    // Parts of a recording of a work ("Part x of y", the chips): Roon.queueParts for the playing item.
    readonly property string rowId: curRow.id !== undefined ? String(curRow.id) : ""
    readonly property var qparts: Roon.queueParts || ({})
    readonly property var partsList: String(qparts.id) === rowId ? (qparts.parts || []) : []
    onRowIdChanged: askParts()
    onMultiChanged: askParts()
    function askParts() { if (multi && rowId !== "" && String(qparts.id) !== rowId) Roon.muse("queueParts", { id: rowId }); }
    Connections { target: Roon; function onQueuePartsChanged() { partsTimer.restart(); } }
    Timer { id: partsTimer; interval: 300; onTriggered: page.askParts() }

    // The playing track's menu, asked once per track for what the page needs from it: the composition's key
    // (the title of a recording of a work links to it), "banned" and whether the Core has bans at all.
    property string menuFor: ""
    property string workKey: ""
    property bool banned: false
    property bool canBan: false
    function askMenu() {
        if (!info.oid || !hasTrack || special)
            return;
        menuFor = String(info.oid);
        Roon.itemMenu("track", menuFor, {});
    }
    Connections {
        target: Roon
        function onTrackMenuChanged() {
            const t = Roon.trackMenu || ({});
            if (page.menuFor === "" || String(t.oid) !== page.menuFor)
                return;
            const es = (t.menu && t.menu.entries) || [];
            const w = es.find(e => e.id === "goWork");
            page.workKey = w && w.open ? String(w.open.key) : "";
            page.banned = !!t.banned;
            page.canBan = es.some(e => e.id === "ban" || e.id === "unban");
        }
    }
    readonly property string oidKey: info.oid ? String(info.oid) : ""
    onOidKeyChanged: { workKey = ""; banned = false; canBan = false; menuFor = ""; Qt.callLater(askMenu); }
    readonly property bool workTitleShown: workKey !== "" && !!(info.composition && info.composition.title)

    // ---------------------------------------------------------------- pages
    readonly property var pageNames: ({
        Nowplaying: "Now playing", Disc: "Disc art", Queue: "Queue", Lyrics: "Lyrics", Composition: "Composition",
        Review: "Review", Bio: "Artist bio", Credits: "Credits", Clean: "Artist photo"
    })
    readonly property var stored: Roon.nowPlayingPages || []
    readonly property var nowplayingEntry: stored.find(p => p.type === "Nowplaying") || ({})
    readonly property bool artistBackground: nowplayingEntry.bg === "Artist"
    readonly property var creditGroups: Ui.creditGroups(info)
    readonly property var bioPeople: { const b = Roon.nowPlayingBio; return b && b.performers ? b.performers : []; }
    readonly property string discImageKey: file.discImage ? String(file.discImage) : ""
    readonly property var fileCredits: file.credits ? file.credits : []
    readonly property var filePerformers: file.performers ? file.performers : []
    function hasData(type) {
        switch (type) {
        case "Nowplaying": return true;
        case "Disc": return discImageKey !== "";
        case "Lyrics": return Roon.lyrics.available;
        case "Composition": return !!(info.composition && (info.composition.texts || []).length);
        case "Review": return (info.review || []).length > 0;
        case "Bio": return (artist.bioSources || []).length > 0;
        case "Credits": return creditGroups.length > 0 || fileCredits.length > 0;
        case "Clean": return filePerformers.length > 0;
        }
        return false;
    }
    readonly property var pages: {
        if (special)
            return compact ? ["Nowplaying", "Queue"] : ["Nowplaying"];
        let out = stored.filter(p => p.checked && pageNames[p.type] && p.type !== "Queue" && hasData(p.type)).map(p => p.type);
        if (out.length === 0 || out[0] !== "Nowplaying" && out.indexOf("Nowplaying") < 0)
            out = ["Nowplaying"].concat(out);
        if (compact)
            out.splice(out.indexOf("Nowplaying") + 1, 0, "Queue");
        return out;
    }
    property string chosen: Router.window ? Router.window.npPage : ""
    readonly property string current: pages.indexOf(chosen) >= 0 ? chosen : pages[0]
    readonly property int currentIndex: pages.indexOf(current)
    function selectPage(type) {
        chosen = type;
        if (Router.window)
            Router.window.npPage = type;
        if (type !== "Nowplaying")
            rotateOff = false;
    }
    function hasPage(type) { return pages.indexOf(type) >= 0; }
    function step(d) { selectPage(pages[Math.max(0, Math.min(pages.length - 1, currentIndex + d))]); }
    // Roon's keys: PageDown next, PageUp previous, Home first, End last (←/→ and Esc live in Main); ↑/↓ scroll a text page.
    readonly property bool keysOn: !!Router.window && Router.window.npKeys && page.isCurrentPage
    Shortcut { sequence: "PgDown"; enabled: page.keysOn; onActivated: page.step(1) }
    Shortcut { sequence: "PgUp"; enabled: page.keysOn; onActivated: page.step(-1) }
    Shortcut { sequence: "Home"; enabled: page.keysOn; onActivated: page.selectPage(page.pages[0]) }
    Shortcut { sequence: "End"; enabled: page.keysOn; onActivated: page.selectPage(page.pages[page.pages.length - 1]) }
    readonly property bool scrollKeys: keysOn && ["Lyrics", "Composition", "Review", "Bio", "Credits"].indexOf(current) >= 0
    Shortcut { sequence: "Up"; enabled: page.scrollKeys; onActivated: page.scrollText(-1) }
    Shortcut { sequence: "Down"; enabled: page.scrollKeys; onActivated: page.scrollText(1) }
    function scrollText(dir) {
        const dy = dir * Kirigami.Units.gridUnit * 4;
        if (current === "Lyrics") { lyricsPage.scrollBy(dy); return; }
        const sv = current === "Composition" ? compPage : current === "Review" ? reviewPage : current === "Bio" ? bioPage : credPage;
        const f = sv ? sv.contentItem : null;
        if (f) f.contentY = Math.max(0, Math.min(f.contentHeight - f.height, f.contentY + dy));
    }

    // ---------------------------------------------------------------- gallery (the strip, the rotation)
    readonly property string albumOid: alb.oid ? String(alb.oid) : ""
    property string galleryOid: ""
    onAlbumOidChanged: {
        if (albumOid === "" || !Roon.features.metadataEdit)   // the gallery belongs to the album editor (docs/arc-ipc.md)
            return;
        galleryOid = albumOid;
        shownImage = -1;
        Roon.muse("albumImages", { oid: albumOid });
    }
    readonly property var gal: Roon.albumImages || ({})
    readonly property var images: albumOid !== "" && String(gal.oid) === albumOid && gal.images ? gal.images : []
    readonly property var docs: alb.documents || []
    property int shownImage: -1
    property bool rotateOff: false
    readonly property bool rotating: !!Roon.prefs.nowPlayingRotateArt && images.length > 1 && !rotateOff && current === "Nowplaying" && !special
    Timer {
        interval: Math.max(3000, Number(Roon.prefs.nowPlayingRotateArtSpeed) || 22000)
        running: page.rotating && page.isCurrentPage
        repeat: true
        onTriggered: page.shownImage = (page.shownImage + 1) % page.images.length
    }
    function pickImage(i) { rotateOff = true; shownImage = i; }
    readonly property string shownUrl: shownImage >= 0 && shownImage < images.length ? (images[shownImage].url || "") : ""

    // ---------------------------------------------------------------- Artist photo page
    property int cleanIndex: 0
    readonly property var cleanPeople: file.performers || []
    Timer {
        interval: 9000
        running: page.current === "Clean" && page.cleanPeople.length > 1 && page.isCurrentPage
        repeat: true
        onTriggered: page.cleanIndex = (page.cleanIndex + 1) % page.cleanPeople.length
    }

    // ---------------------------------------------------------------- format line
    function srateText(sr) { return sr ? (Number((sr / 1000).toFixed(1)) + " kHz") : ""; }
    readonly property var formatChips: {
        const f = fi, out = [];
        if (f.format === undefined || f.format === "") {
            if (info.format) out.push({ text: info.format });
            return out;
        }
        const src = String(f.source || file.source || "local");
        if (src === "tidal") out.push({ service: "tidal" });
        else if (src !== "local" && src !== "") out.push({ text: src === "qobuz" ? "Qobuz" : src === "kkbox" ? "KKBOX" : src === "nugs" ? "nugs" : src });
        if (f.format) out.push({ text: f.format });
        if (f.sampleRate) out.push({ text: srateText(f.sampleRate) });
        if (f.lossless && f.bitsPerSample) out.push({ text: f.bitsPerSample + " bit" });
        if (f.channels) out.push({ text: f.channels + " ch" });
        if (f.mqaSampleRate) out.push({ text: "MQA " + srateText(f.mqaSampleRate) });
        if (!f.lossless && f.bitrate) out.push({ text: f.bitrate + " kbps" });
        if (f.corrupt) out.push({ text: "CORRUPT", bad: true });
        return out;
    }
    readonly property string dynamicRange: {
        const v = Number(fi.loudnessRange);
        return (isNaN(v) ? 0 : v).toFixed(1) + " LU";
    }

    // ---------------------------------------------------------------- background
    readonly property bool textPage: ["Lyrics", "Composition", "Review", "Bio", "Credits"].indexOf(current) >= 0
    readonly property string bgKey: isChannel ? (channel.image || channel.trackImage || "")
                                    : isInput ? (audioInput.image || "")
                                    : current === "Disc" && file.discImage ? file.discImage
                                    : current === "Nowplaying" && artistBackground && (artist.banner || artist.image) ? (artist.banner || artist.image)
                                    : (np.image || "")
    Item {
        id: backdrop
        anchors.fill: parent
        clip: true
        Image {
            id: blurSrc
            width: 256; height: 256
            visible: false
            source: page.bgKey ? Roon.artUrl(page.bgKey, 256) : ""
            sourceSize: Qt.size(256, 256)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        MultiEffect {
            readonly property real extent: Math.max(backdrop.width, backdrop.height) * 1.15
            visible: page.current !== "Clean" && blurSrc.status === Image.Ready
            width: 256; height: 256
            x: (backdrop.width - extent) / 2
            y: (backdrop.height - extent) / 2
            transformOrigin: Item.TopLeft
            scale: extent / 256
            source: blurSrc
            autoPaddingEnabled: false
            blurEnabled: true
            blurMax: 48
            blur: 1.0
            saturation: 0.15
        }
        Rectangle {
            anchors.fill: parent
            color: page.current === "Clean" ? "black" : Kirigami.Theme.backgroundColor
            opacity: page.current === "Clean" ? 1 : page.textPage ? 0.86 : 0.68
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !page.hasTrack
        icon.name: "media-optical-audio"
        text: "Nothing playing"
    }

    ColumnLayout {
        anchors.fill: parent
        visible: page.hasTrack
        spacing: 0

        // Roon's page switcher (top of the page): flat toggle buttons, scrolling when they don't fit.
        Controls.ScrollView {
            id: switcher
            // The Artist photo page is black behind its tabs: they take the dark colours there.
            Kirigami.Theme.colorSet: page.current === "Clean" ? Kirigami.Theme.Complementary : Kirigami.Theme.Window
            Kirigami.Theme.inherit: false
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: parent.width - Kirigami.Units.largeSpacing * 2
            Layout.preferredWidth: switchRow.implicitWidth
            Layout.topMargin: Kirigami.Units.smallSpacing
            visible: page.pages.length > 1
            contentWidth: switchRow.implicitWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            Controls.ScrollBar.vertical.policy: Controls.ScrollBar.AlwaysOff
            RowLayout {
                id: switchRow
                spacing: Kirigami.Units.smallSpacing
                Repeater {
                    model: page.pages
                    delegate: Controls.ToolButton {
                        required property string modelData
                        text: page.pageNames[modelData] || modelData
                        checkable: true
                        checked: page.current === modelData
                        onClicked: page.selectPage(modelData)
                    }
                }
            }
        }

        // Compact header for the other pages: small cover + title + who.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: page.current !== "Nowplaying" && page.current !== "Queue" && page.current !== "Disc" && page.current !== "Clean" && !page.special
            spacing: Kirigami.Units.largeSpacing
            CoverImage {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
                Layout.preferredHeight: Kirigami.Units.gridUnit * 3.5
                imageKey: page.np.image || ""
                requestSize: 200
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                LinkText {
                    Layout.fillWidth: true
                    text: page.np.title || ""
                    href: page.info.albumKey ? Router.href("album", page.info.albumKey) : ""
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                    font.weight: Font.DemiBold
                }
                CreditLine {
                    Layout.fillWidth: true
                    people: page.info.performedBy || []
                    secondary: true
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
        }

        Item {
            id: area
            Layout.fillWidth: true
            Layout.fillHeight: true

            // A swipe between pages (Roon's PageGridWidget); a finger only, so the mouse never fights the text.
            DragHandler {
                target: null
                acceptedDevices: PointerDevice.TouchScreen
                yAxis.enabled: false
                grabPermissions: PointerHandler.CanTakeOverFromItems
                onActiveChanged: if (!active) {
                    if (translation.x < -Kirigami.Units.gridUnit * 4) page.step(1);
                    else if (translation.x > Kirigami.Units.gridUnit * 4) page.step(-1);
                }
            }

            // --- Now playing
            Item {
                id: hero
                anchors.fill: parent
                visible: page.current === "Nowplaying" && !page.special
                readonly property bool wide: width > height && width >= Kirigami.Units.gridUnit * 40
                readonly property real margin: page.compact ? Kirigami.Units.gridUnit : Kirigami.Units.gridUnit * 2
                // The gallery strip sits beside the cover, on a phone under it (only its PDF button there): the cover leaves it room
                // either way, so the cover, the strip and the info column all stay inside the page.
                readonly property real stripW: gallery.visible && !page.compact ? gallery.implicitWidth + Kirigami.Units.largeSpacing : 0
                readonly property real stripH: gallery.visible && page.compact ? gallery.implicitHeight + Kirigami.Units.smallSpacing : 0
                readonly property real coverSize: wide ? Math.min(height - margin * 2, width * 0.42, Kirigami.Units.gridUnit * 34)
                                                       : Math.max(Kirigami.Units.gridUnit * 6, Math.min(width - margin * 2 - stripW, height - margin * 2 - infoCol.implicitHeight - Kirigami.Units.gridUnit - stripH, Kirigami.Units.gridUnit * 28))
                GridLayout {
                    anchors.centerIn: parent
                    width: hero.wide ? Math.min(parent.width - hero.margin * 2, hero.coverSize + Kirigami.Units.gridUnit * 2 + Kirigami.Units.gridUnit * 30)
                                     : Math.min(parent.width - hero.margin * 2, Math.max(hero.coverSize + hero.stripW, Kirigami.Units.gridUnit * 20))
                    columns: hero.wide ? 2 : 1
                    columnSpacing: Kirigami.Units.gridUnit * 2
                    rowSpacing: Kirigami.Units.gridUnit
                    GridLayout {
                        Layout.alignment: hero.wide ? Qt.AlignVCenter : Qt.AlignHCenter
                        columns: page.compact ? 1 : 2
                        columnSpacing: Kirigami.Units.largeSpacing
                        rowSpacing: Kirigami.Units.smallSpacing
                        Item {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: hero.coverSize
                            Layout.preferredHeight: hero.coverSize
                            CoverImage {
                                anchors.fill: parent
                                imageKey: page.np.image || ""
                                requestSize: 1000
                                radius: Kirigami.Units.cornerRadius * 2
                                shadow: true
                            }
                            // Roon's gallery: the picked (or rotating) image over the cover.
                            Image {
                                anchors.fill: parent
                                visible: page.shownUrl !== "" && status === Image.Ready
                                source: page.shownUrl !== "" ? page.shownUrl + "?scale=1000sq" : ""
                                asynchronous: true
                                fillMode: Image.PreserveAspectCrop
                                sourceSize.width: 1000
                                sourceSize.height: 1000
                            }
                        }
                        NpGalleryStrip {
                            id: gallery
                            Layout.alignment: page.compact ? Qt.AlignHCenter : Qt.AlignVCenter
                            thumbs: !page.compact
                            visible: (page.images.length > 1 && !page.compact) || page.docs.length > 0
                            images: page.images
                            documents: page.docs
                            current: page.shownImage
                            onPicked: i => page.pickImage(i)
                            onOpenDocuments: { docPicker.documents = page.docs; docPicker.open(); }
                        }
                    }
                    ColumnLayout {
                        id: infoCol
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Kirigami.Units.smallSpacing

                        // "Unavailable" / "Corrupt" (Roon's red alert text above the title)
                        Controls.Label {
                            visible: page.unavailable || page.corrupt
                            text: page.unavailable ? "Unavailable" : "Corrupt"
                            color: Kirigami.Theme.negativeTextColor
                            font: Ui.smallFont
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            LinkText {
                                Layout.fillWidth: true
                                Layout.maximumWidth: implicitWidth + 1
                                text: page.workTitleShown ? page.info.composition.title : (page.np.title || "")
                                href: page.workTitleShown ? Router.href("work", page.workKey) : (page.info.albumKey ? Router.href("album", page.info.albumKey) : "")
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * (page.compact ? 1.5 : 2.0)
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                            }
                            // The heart: favorite, then (where the Core has bans) banned, then plain again.
                            Controls.ToolButton {
                                id: heart
                                Layout.alignment: Qt.AlignTop
                                visible: !!page.info.oid
                                readonly property bool fav: !!page.info.favorite
                                readonly property bool ban: page.canBan && page.banned
                                icon.name: ban ? "dialog-cancel" : fav ? "emblem-favorite" : "emblem-favorite-symbolic"
                                icon.color: ban ? Kirigami.Theme.negativeTextColor : undefined
                                text: ban ? "Banned. Click to unban" : fav ? (page.canBan ? "Favorite. Click to ban" : "Remove from favorites") : "Add to favorites"
                                display: Controls.AbstractButton.IconOnly
                                checked: fav
                                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                Controls.ToolTip.text: text
                                onClicked: {
                                    const oid = String(page.info.oid);
                                    if (ban) Roon.itemAction("track", oid, "unban", {});
                                    else if (fav && page.canBan) Roon.itemAction("track", oid, "ban", {});
                                    else Roon.trackAction(oid, fav ? "unfavorite" : "favorite");
                                    askAgain.restart();
                                }
                                Timer { id: askAgain; interval: 700; onTriggered: page.askMenu() }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        // "Picked by Roon Radio" with thumbs; a thumbs up turns it into Roon's thank-you for a few seconds.
                        RowLayout {
                            id: pickRow
                            Layout.fillWidth: true
                            visible: !!page.radioRow && !!Roon.radioInfo.supportsFeedback
                            property bool thanks: false
                            spacing: Kirigami.Units.smallSpacing
                            Kirigami.Icon {
                                visible: pickRow.thanks
                                source: "emblem-ok-symbolic"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                                Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                            }
                            Controls.Label {
                                text: pickRow.thanks ? "Got it! your feedback helps improve Roon Radio" : "Picked by Roon Radio"
                                font: Ui.smallFont
                            }
                            Controls.ToolButton {
                                visible: !pickRow.thanks
                                icon.name: page.radioRow && page.radioRow.thumbsUp ? "rating" : "rating-unrated"
                                text: "Thumbs up"
                                display: Controls.AbstractButton.IconOnly
                                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                Controls.ToolTip.text: text
                                onClicked: {
                                    const up = !page.radioRow.thumbsUp;
                                    Roon.muse("radioThumb", { id: String(page.radioRow.id), up: up });
                                    if (up) { pickRow.thanks = true; thanksTimer.restart(); }
                                }
                            }
                            Controls.ToolButton {
                                visible: !pickRow.thanks
                                icon.name: "dialog-cancel"
                                text: "Thumbs down"
                                display: Controls.AbstractButton.IconOnly
                                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                Controls.ToolTip.text: text
                                onClicked: page.thumbDown()
                            }
                            Timer { id: thanksTimer; interval: 4000; onTriggered: pickRow.thanks = false }
                        }

                        // "On <album>", or for a show "<artist> - <album>" and its date and place.
                        LinkLine {
                            Layout.fillWidth: true
                            visible: links.length > 0
                            label: page.file.isShow ? "" : "On"
                            kind: "album"
                            links: page.albumLinks
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!page.file.isShow && text !== ""
                            text: page.file.showLine || [page.file.showDate || "", page.file.showLocation || ""].filter(x => x).join(" · ")
                            color: Kirigami.Theme.disabledTextColor
                            wrapMode: Text.Wrap
                        }
                        // "Add album to library" for a streaming album (a check once it is in).
                        RowLayout {
                            id: libRow
                            Layout.fillWidth: true
                            visible: page.file.albumKey !== undefined && String(page.file.source || "local") !== "local" && !page.file.isShow
                            property bool adding: false
                            readonly property bool inLib: !!page.file.albumInLibrary
                            onInLibChanged: if (inLib) adding = false
                            spacing: Kirigami.Units.smallSpacing
                            Controls.BusyIndicator {
                                visible: libRow.adding && !libRow.inLib
                                running: visible
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            }
                            Kirigami.Icon {
                                visible: libRow.inLib
                                source: "emblem-ok-symbolic"
                                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            }
                            Controls.Label {
                                text: libRow.inLib ? "In my library" : "Add album to library"
                                color: libRow.inLib ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.linkColor
                                TapHandler {
                                    enabled: !libRow.inLib && !libRow.adding && page.albumOid !== ""
                                    onTapped: { libRow.adding = true; Roon.itemAction("album", page.albumOid, "addLibrary", {}); libTimer.restart(); }
                                }
                                HoverHandler { cursorShape: libRow.inLib ? Qt.ArrowCursor : Qt.PointingHandCursor }
                            }
                            Timer { id: libTimer; interval: 10000; onTriggered: libRow.adding = false }
                        }

                        Repeater {
                            model: page.creditGroups
                            delegate: ColumnLayout {
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                spacing: 0
                                CreditLine {
                                    id: cl
                                    Layout.fillWidth: true
                                    label: modelData.label
                                    people: modelData.people
                                    maximumLineCount: 3
                                    elide: Text.ElideRight
                                }
                                // Roon's "More..." when the performers do not fit: the whole list.
                                Controls.Label {
                                    visible: index === 0 && cl.fitted < cl.links.length
                                    text: "More..."
                                    color: Kirigami.Theme.linkColor
                                    TapHandler { onTapped: { performers.people = modelData.people; performers.open(); } }
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                }
                            }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !(page.info.performedBy || []).length && text !== ""
                            text: page.np.artist || ""
                            wrapMode: Text.Wrap
                            color: Kirigami.Theme.disabledTextColor
                        }

                        // "Part x of y", the part's name, numbered chips and "<n> more...".
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: page.multi
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Label {
                                text: "Part " + page.currentPart + " of " + page.partCount
                                color: Kirigami.Theme.linkColor
                                TapHandler { onTapped: if (page.rowId !== "") npParts.openFor(page.rowId) }
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                readonly property var part: page.partsList[page.currentPart - 1]
                                visible: !!part && !!part.title
                                text: part ? part.title : ""
                                color: Kirigami.Theme.linkColor
                                wrapMode: Text.Wrap
                                TapHandler { onTapped: if (page.rowId !== "") npParts.openFor(page.rowId) }
                            }
                            Flow {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing
                                Repeater {
                                    model: Math.min(page.partCount, 12)
                                    delegate: Controls.Button {
                                        id: chip
                                        required property int index
                                        readonly property bool now: index + 1 === page.currentPart
                                        implicitWidth: Math.max(implicitHeight, implicitContentWidth + leftPadding + rightPadding)
                                        text: String(index + 1)
                                        highlighted: now
                                        down: now || pressed
                                        onClicked: {
                                            const p = page.partsList[index];
                                            if (!p) { npParts.openFor(page.rowId); return; }
                                            partMenu.pid = String(p.id);
                                            partMenu.playing = !!p.playing || now;
                                            partMenu.available = p.available !== false;
                                            partMenu.popup(chip, 0, chip.height);
                                        }
                                    }
                                }
                                Controls.Label {
                                    visible: page.partCount > 12
                                    text: (page.partCount - 12) + " more..."
                                    color: Kirigami.Theme.linkColor
                                    TapHandler { onTapped: if (page.rowId !== "") npParts.openFor(page.rowId) }
                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                }
                            }
                        }

                        // The format line (Customize "Show track format") and "Dynamic range".
                        Flow {
                            Layout.fillWidth: true
                            visible: Roon.nowPlayingFormat && page.formatChips.length > 0
                            spacing: Kirigami.Units.smallSpacing
                            Repeater {
                                model: page.formatChips
                                delegate: Rectangle {
                                    required property var modelData
                                    implicitWidth: lab.implicitWidth + Kirigami.Units.largeSpacing * 1.5
                                    implicitHeight: lab.implicitHeight + Kirigami.Units.smallSpacing
                                    radius: Kirigami.Units.cornerRadius
                                    color: "transparent"
                                    border.width: 1
                                    border.color: modelData.bad ? Kirigami.Theme.negativeTextColor : Qt.alpha(Kirigami.Theme.textColor, 0.35)
                                    ServiceMark {
                                        anchors.centerIn: parent
                                        visible: modelData.service === "tidal"
                                        service: "tidal"
                                        size: Kirigami.Units.gridUnit * 1.2
                                        color: Kirigami.Theme.textColor
                                    }
                                    Controls.Label {
                                        id: lab
                                        anchors.centerIn: parent
                                        visible: !modelData.service
                                        text: modelData.text || ""
                                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                                        font.capitalization: Font.AllUppercase
                                        font.weight: Font.DemiBold
                                        color: modelData.bad ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                                    }
                                }
                            }
                        }
                        RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            visible: Roon.nowPlayingFormat && page.formatChips.length > 0
                            Controls.Label { text: "Dynamic range"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                            Controls.Label {
                                text: page.dynamicRange
                                font: Ui.smallFont
                                color: Kirigami.Theme.linkColor
                                TapHandler { onTapped: loudness.open() }
                                HoverHandler { cursorShape: Qt.PointingHandCursor }
                            }
                        }
                        RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Controls.ToolButton {
                                id: npMore
                                visible: !!page.info.oid
                                icon.name: "overflow-menu"
                                text: "More"
                                display: Controls.AbstractButton.IconOnly
                                onClicked: if (Router.window) Router.window.openContextMenu("track", page.info.oid, { context: "nowPlaying", title: page.np.title, subtitle: page.np.artist, image: page.np.image })
                            }
                        }
                        Loader {
                            Layout.fillWidth: true
                            active: page.compact
                            visible: active
                            sourceComponent: phoneTransport
                        }
                    }
                }
            }

            // --- a Live Radio channel (zone mode Channel)
            Item {
                anchors.fill: parent
                visible: page.current === "Nowplaying" && page.isChannel
                readonly property real margin: page.compact ? Kirigami.Units.gridUnit : Kirigami.Units.gridUnit * 2
                readonly property bool wide: width > height && width >= Kirigami.Units.gridUnit * 40
                readonly property real coverSize: wide ? Math.min(height - margin * 2, width * 0.4, Kirigami.Units.gridUnit * 30)
                                                       : Math.max(Kirigami.Units.gridUnit * 6, Math.min(width - margin * 2, height * 0.42, Kirigami.Units.gridUnit * 22))
                GridLayout {
                    anchors.centerIn: parent
                    width: parent.wide ? Math.min(parent.width - parent.margin * 2, parent.coverSize + Kirigami.Units.gridUnit * 34) : parent.width - parent.margin * 2
                    columns: parent.wide ? 2 : 1
                    columnSpacing: Kirigami.Units.gridUnit * 2
                    rowSpacing: Kirigami.Units.gridUnit
                    CoverImage {
                        Layout.preferredWidth: parent.parent.coverSize
                        Layout.preferredHeight: parent.parent.coverSize
                        Layout.alignment: parent.parent.wide ? Qt.AlignVCenter : Qt.AlignHCenter
                        imageKey: page.channel.trackImage || page.channel.image || ""
                        requestSize: 1000
                        radius: Kirigami.Units.cornerRadius * 2
                        shadow: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Kirigami.Units.smallSpacing
                        // the station card: opens the station's page
                        Controls.ItemDelegate {
                            Layout.fillWidth: true
                            enabled: !!page.channel.key
                            onClicked: Router.go("station", String(page.channel.key))
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.largeSpacing
                                CoverImage {
                                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
                                    Layout.preferredHeight: Kirigami.Units.gridUnit * 3.5
                                    imageKey: page.channel.image || ""
                                    requestSize: 200
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    Kirigami.Heading { Layout.fillWidth: true; level: 2; text: page.channel.name || ""; wrapMode: Text.Wrap }
                                    Controls.Label { Layout.fillWidth: true; visible: !!page.channel.location; text: page.channel.location || ""; color: Kirigami.Theme.disabledTextColor; elide: Text.ElideRight }
                                }
                                // Roon's radio_favorite heart: the station is in My Live Radio (channel.inLibrary); a tap adds or removes it.
                                Controls.ToolButton {
                                    visible: !!(page.channel.oid || page.channel.key)
                                    icon.name: page.channel.inLibrary ? "emblem-favorite" : "emblem-favorite-symbolic"
                                    icon.color: page.channel.inLibrary ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                                    text: page.channel.inLibrary ? "Remove from library" : "Add to library"
                                    display: Controls.AbstractButton.IconOnly
                                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                    Controls.ToolTip.text: text
                                    onClicked: Roon.muse("stationLibrary", { oid: page.channel.oid || page.channel.key, add: !page.channel.inLibrary })
                                }
                            }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: page.channel.trackTitle || page.channel.title || ""
                            visible: text !== ""
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * (page.compact ? 1.5 : 2.0)
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!page.channel.subtitle && !page.channel.trackTitle
                            text: page.channel.subtitle || ""
                            color: Kirigami.Theme.disabledTextColor
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!page.channel.albumTitle
                            text: "on " + (page.channel.albumTitle || "")
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!page.channel.mainPerformer
                            text: "by " + (page.channel.mainPerformer || "")
                            color: Kirigami.Theme.disabledTextColor
                            wrapMode: Text.Wrap
                        }
                        Loader {
                            Layout.fillWidth: true
                            active: page.compact
                            visible: active
                            sourceComponent: phoneTransport
                        }
                    }
                }
            }

            // --- an audio input (Roon Connect, a line input)
            Item {
                anchors.fill: parent
                visible: page.current === "Nowplaying" && page.isInput
                readonly property real margin: page.compact ? Kirigami.Units.gridUnit : Kirigami.Units.gridUnit * 2
                readonly property bool wide: width > height && width >= Kirigami.Units.gridUnit * 40
                readonly property real coverSize: wide ? Math.min(height - margin * 2 - Kirigami.Units.gridUnit * 3, width * 0.4, Kirigami.Units.gridUnit * 28)
                                                       : Math.max(Kirigami.Units.gridUnit * 6, Math.min(width - margin * 2, height * 0.4, Kirigami.Units.gridUnit * 20))
                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.wide ? Math.min(parent.width - parent.margin * 2, parent.coverSize + Kirigami.Units.gridUnit * 34) : parent.width - parent.margin * 2
                    spacing: Kirigami.Units.gridUnit
                    // header row: the input's icon, its name and an X that stops the zone
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            source: page.audioInput.icon || "audio-input-line"
                            fallback: "audio-input-line"
                            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        }
                        Controls.Label { Layout.fillWidth: true; text: page.audioInput.displayName || ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Controls.ToolButton {
                            icon.name: "window-close"
                            text: "Stop"
                            display: Controls.AbstractButton.IconOnly
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: Roon.stop()
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: parent.parent.wide ? 2 : 1
                        columnSpacing: Kirigami.Units.gridUnit * 2
                        rowSpacing: Kirigami.Units.gridUnit
                        CoverImage {
                            Layout.preferredWidth: parent.parent.parent.coverSize
                            Layout.preferredHeight: parent.parent.parent.coverSize
                            Layout.alignment: parent.parent.parent.wide ? Qt.AlignVCenter : Qt.AlignHCenter
                            imageKey: page.audioInput.image || ""
                            requestSize: 1000
                            radius: Kirigami.Units.cornerRadius * 2
                            shadow: true
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: Kirigami.Units.smallSpacing
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: page.audioInput.threeLine1 || ""
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * (page.compact ? 1.5 : 2.0)
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: page.audioInput.threeLine2 || ""
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
                                wrapMode: Text.Wrap
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: text !== ""
                                text: page.audioInput.threeLine3 || ""
                                color: Kirigami.Theme.disabledTextColor
                                wrapMode: Text.Wrap
                            }
                            Loader {
                                Layout.fillWidth: true
                                active: page.compact
                                visible: active
                                sourceComponent: phoneTransport
                            }
                        }
                    }
                }
            }

            // --- Disc art: the album's disc
            Item {
                anchors.fill: parent
                visible: page.current === "Disc"
                CoverImage {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, parent.height) - Kirigami.Units.gridUnit * 3
                    height: width
                    imageKey: page.file.discImage || ""
                    requestSize: 1000
                    radius: width / 2
                    shadow: true
                }
            }

            // --- Artist photo: a full-bleed photo of the performers, one after another
            Item {
                id: clean
                anchors.fill: parent
                visible: page.current === "Clean"
                clip: true
                readonly property var who: page.cleanPeople.length ? page.cleanPeople[page.cleanIndex % page.cleanPeople.length] : ({})
                Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
                Kirigami.Theme.inherit: false
                Image {
                    anchors.fill: parent
                    visible: !!clean.who.photo && status === Image.Ready
                    source: clean.who.photo ? Roon.artUrl(clean.who.photo, 1600, width >= height * 1.8 ? "16by7" : "4by3") : ""
                    sourceSize.width: 1600
                    fillMode: Image.PreserveAspectCrop
                    verticalAlignment: Image.AlignTop
                    asynchronous: true
                }
                CoverImage {
                    anchors.centerIn: parent
                    visible: !clean.who.photo
                    width: Math.min(Kirigami.Units.gridUnit * 15, parent.height * 0.5)
                    height: width
                    imageKey: clean.who.avatar || ""
                    requestSize: 480
                    radius: width / 2
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: parent.height * 0.35
                    gradient: Gradient {
                        GradientStop { position: 0; color: "transparent" }
                        GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.8) }
                    }
                }
                Controls.Label {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: Kirigami.Units.gridUnit * 1.5
                    text: clean.who.name || ""
                    color: Kirigami.Theme.textColor
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 2
                    font.weight: Font.DemiBold
                }
            }

            QueuePane {
                anchors.fill: parent
                visible: page.current === "Queue"
                showTabs: false
                showClose: false
            }
            LyricsView {
                id: lyricsPage
                anchors.fill: parent
                anchors.margins: Kirigami.Units.gridUnit
                visible: page.current === "Lyrics"
                heading: "Lyrics"
                centred: true
                fontSize: Math.max(Kirigami.Units.gridUnit * 1.2, Math.min(Kirigami.Units.gridUnit * 2.4, Math.min(height / 12, width / 16)))
            }
            TextPage {
                id: compPage
                visible: page.current === "Composition"
                overline: "Composition"
                heading: (page.info.composition || {}).title || page.np.title || ""
                texts: (page.info.composition || {}).texts || []
                aboutTitle: "About this composition"
            }
            TextPage {
                id: reviewPage
                visible: page.current === "Review"
                overline: "Album review"
                heading: page.info.albumTitle || page.np.album || ""
                texts: page.info.review || []
                aboutTitle: "About this album"
                mentionsTitle: "Mentioned in this review"
                sideAlbum: true
            }
            TextPage {
                id: bioPage
                visible: page.current === "Bio"
                subtitle: "Artist bio"
                heading: page.artist.name || ""
                texts: page.artist.bioSources || []
                aboutTitle: "About this artist"
                mentionsTitle: "Mentioned in this biography"
                selector: page.bioPeople.length > 1
                sideArtist: true
            }
            Controls.ScrollView {
                id: credPage
                anchors.fill: parent
                visible: page.current === "Credits"
                contentWidth: availableWidth
                NpCredits {
                    x: Kirigami.Units.gridUnit
                    width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 40)
                    credits: page.file.credits || []
                    release: page.file.releaseInformation || []
                    groups: page.creditGroups
                }
            }
        }
    }

    // The transport a phone carries on the Now playing page (the bar is hidden there): seek, signal path dot,
    // previous / play / next, loop, shuffle, zone and volume.
    Component {
        id: phoneTransport
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.smallSpacing
            spacing: 0
            SeekSlider {
                id: mseek
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, Number(page.np.length) || 0)
                enabled: !!page.np.length && Roon.currentZone.canSeek !== false
                Binding on value { when: !mseek.pressed; value: Roon.position; restoreMode: Binding.RestoreNone }
                onPressedChanged: if (!pressed && page.np.length) Roon.seekMs(Math.round(value * 1000))
            }
            RowLayout {
                Layout.fillWidth: true
                Controls.Label { text: Ui.formatTime(mseek.pressed ? mseek.value : Roon.position); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Item { Layout.fillWidth: true }
                // The signal path light between the times, with its quality.
                SignalDotButton {
                    id: npDot
                    Layout.alignment: Qt.AlignVCenter
                    visible: clickable || (sp.tone || "off") !== "off"
                    showLabel: true
                    onOpenPopup: if (Router.window) Router.window.openSignalPath(npDot)
                }
                Item { Layout.fillWidth: true }
                Controls.Label { text: Ui.formatTime(page.np.length || 0); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: Kirigami.Units.smallSpacing
                readonly property string loopMode: Roon.currentZone.loop || "disabled"
                Controls.ToolButton { icon.name: "media-skip-backward"; text: "Previous"; display: Controls.AbstractButton.IconOnly; onClicked: Roon.previous() }
                Controls.RoundButton {
                    icon.name: Roon.playing ? "media-playback-pause" : "media-playback-start"
                    icon.width: Kirigami.Units.iconSizes.medium
                    icon.height: Kirigami.Units.iconSizes.medium
                    text: Roon.playing ? "Pause" : "Play"
                    display: Controls.AbstractButton.IconOnly
                    highlighted: true
                    onClicked: Roon.playPause()
                }
                Controls.ToolButton { icon.name: "media-skip-forward"; text: "Next"; display: Controls.AbstractButton.IconOnly; onClicked: Roon.next() }
                Controls.ToolButton {
                    visible: !page.isChannel
                    icon.name: parent.loopMode === "loop_one" ? "media-repeat-single" : "media-repeat-all"
                    text: "Loop"
                    display: Controls.AbstractButton.IconOnly
                    checked: parent.loopMode !== "disabled"
                    onClicked: Roon.setLoop(parent.loopMode === "disabled" ? "loop" : parent.loopMode === "loop" ? "loop_one" : "disabled")
                }
                Controls.ToolButton { visible: !page.isChannel; icon.name: "media-playlist-shuffle"; text: "Shuffle"; display: Controls.AbstractButton.IconOnly; checked: !!Roon.currentZone.shuffle; onClicked: Roon.setShuffle(!Roon.currentZone.shuffle) }
            }
            RowLayout {
                Layout.fillWidth: true
                Controls.ToolButton {
                    id: mZone
                    Layout.fillWidth: true
                    Layout.maximumWidth: implicitWidth
                    icon.name: Roon.currentZone.device === "computer" ? "computer-symbolic" : "loom-speaker-symbolic"
                    text: Roon.currentZone.name || "No zone"
                    display: Controls.AbstractButton.TextBesideIcon
                    onClicked: if (Router.window) Router.window.openZones(mZone)
                }
                Item { Layout.fillWidth: true }
                Controls.ToolButton {
                    id: mVol
                    readonly property var output: (Roon.currentZone.outputs || [])[0] || null
                    visible: !!output
                    icon.name: Ui.volumeIcon(output)
                    text: Ui.volumeText(output)
                    display: Controls.AbstractButton.TextBesideIcon
                    onClicked: if (Router.window) Router.window.openVolume(mVol)
                }
            }
        }
    }

    // "On <album>" links, or for a show "<artist> - <album>".
    readonly property var albumLinks: {
        const t = info.albumTitle || np.album || "";
        if (t === "")
            return [];
        if (!file.isShow)
            return [{ key: info.albumKey || "", name: t }];
        const out = [], mp = info.mainPerformers || [];
        for (let i = 0; i < mp.length; i++) {
            if (i > 0) out.push({ name: ", " });
            out.push({ key: mp[i].key, name: mp[i].name, kind: "artist" });
        }
        if (out.length) out.push({ name: " - " });
        out.push({ key: info.albumKey || "", name: t, kind: "album" });
        return out;
    }

    // Roon's thumbs down on the playing radio pick: the Core drops it, then the "Skipped <title>. Tell us why:" popup.
    function thumbDown() {
        if (!radioRow)
            return;
        Roon.muse("radioThumbDown", { id: String(radioRow.id) });
        if (Router.radioAlerts)
            Router.radioAlerts.showFeedback(radioRow.id, radioRow.title);
    }

    NpPerformersMenu { id: performers }
    NpLoudnessDialog { id: loudness }
    DocumentPickerDialog { id: docPicker }
    QueuePartsDialog { id: npParts }
    SheetMenu {
        id: partMenu
        property string pid: ""
        property bool playing: false
        property bool available: true
        Controls.MenuItem {
            text: "Play this now"
            icon.name: "media-playback-start"
            enabled: partMenu.available
            visible: !partMenu.playing
            height: visible ? implicitHeight : 0
            onTriggered: Roon.itemAction("queuePart", partMenu.pid, "playNow", {})
        }
        Controls.MenuItem {
            text: "Play from here"
            icon.name: "media-seek-forward"
            enabled: partMenu.available
            onTriggered: Roon.itemAction("queuePart", partMenu.pid, "playFromHere", {})
        }
    }

    // Screenshot hooks ("nowplaying@shotLoudness", ...): open one of the page's popups or the radio notices.
    function shotLoudness() { loudness.open(); }
    function shotDocuments() { docPicker.documents = page.docs; docPicker.open(); }
    function shotPerformers() { performers.people = page.info.performedBy || []; performers.open(); }
    function shotParts() { if (rowId !== "") npParts.openFor(rowId); }
    function shotPartMenu() { partMenu.pid = String((partsList[1] || {}).id || ""); partMenu.playing = false; partMenu.popup(page, page.width * 0.5, page.height * 0.5); }
    function shotFeedback() { if (Router.radioAlerts) Router.radioAlerts.showFeedback(radioRow ? radioRow.id : "1", radioRow ? radioRow.title : "this track"); }
    function shotAdded() { if (Router.radioAlerts) Router.radioAlerts.showAdded(page.np.title || "this track"); }
    function shotBar() { if (Router.radioAlerts) Router.radioAlerts.shotBar(); }
    function shotBioMenu() { selectPage("Bio"); Qt.callLater(() => bioPage.openSelector()); }
    function shotDj() { djShot.open(); }
    BeTheDjDialog { id: djShot }
    function shotThanks() { pickRow.thanks = true; }

    // Roon's editorial pages: overline, the subject, the first source's text, chips for the others, the languages
    // ("About this ..."), "Mentioned in this ..." and a side column (the album's metadata, the artist's facts).
    component TextPage: Controls.ScrollView {
        id: tp
        property string overline
        property string subtitle
        property string heading
        property var texts: []
        property int sourceIndex: 0
        property string aboutTitle
        property string mentionsTitle
        property bool selector: false
        property bool sideAlbum: false
        property bool sideArtist: false
        readonly property var shown: texts.length ? texts[Math.min(sourceIndex, texts.length - 1)] : null
        readonly property var langs: {
            const seen = {}, out = [];
            for (let i = 0; i < texts.length; i++) { const l = texts[i].language || ""; if (l !== "" && !(l in seen)) { seen[l] = true; out.push({ code: l, index: i }); } }
            return out;
        }
        readonly property bool byLanguage: langs.length > 1
        onTextsChanged: sourceIndex = 0
        function openSelector() { bioSel.popup(headBtn, 0, headBtn.height); }
        function langName(code) {
            const n = Qt.locale(String(code).replace("-", "_")).nativeLanguageName;
            return n ? n.charAt(0).toUpperCase() + n.slice(1) : code;
        }
        anchors.fill: parent
        contentWidth: availableWidth
        NpBioSelector { id: bioSel }
        GridLayout {
            id: grid
            x: Kirigami.Units.gridUnit
            width: Math.min(tp.availableWidth - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * ((tp.sideAlbum || tp.sideArtist) && !page.compact ? 58 : 42))
            columns: (tp.sideAlbum || tp.sideArtist) && !page.compact ? 2 : 1
            columnSpacing: Kirigami.Units.gridUnit * 2
            rowSpacing: Kirigami.Units.largeSpacing
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: Kirigami.Units.largeSpacing
                Controls.Label { visible: tp.overline !== ""; text: tp.overline; font.weight: Font.DemiBold }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 1; text: tp.heading; wrapMode: Text.Wrap }
                    Controls.ToolButton {
                        id: headBtn
                        visible: tp.selector
                        icon.name: "arrow-down"
                        text: "Choose a performer"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: tp.openSelector()
                    }
                }
                Controls.Label { visible: tp.subtitle !== ""; text: tp.subtitle; color: Kirigami.Theme.disabledTextColor }
                // "About this album" and its kin: one language a row, the one on show in bold.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: tp.byLanguage
                    spacing: 0
                    Controls.Label { text: tp.aboutTitle; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    Repeater {
                        model: tp.langs
                        delegate: Controls.Label {
                            required property var modelData
                            readonly property bool on: (tp.shown && tp.shown.language === modelData.code)
                            text: tp.langName(modelData.code)
                            font.weight: on ? Font.Bold : Font.Normal
                            color: on ? Kirigami.Theme.textColor : Kirigami.Theme.linkColor
                            TapHandler { onTapped: tp.sourceIndex = modelData.index }
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                        }
                    }
                }
                Flow {
                    visible: tp.texts.length > 1 && !tp.byLanguage
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: tp.texts
                        delegate: Kirigami.Chip {
                            required property var modelData
                            required property int index
                            text: modelData.source || ""
                            closable: false
                            checkable: true
                            checked: index === tp.sourceIndex
                            onClicked: tp.sourceIndex = index
                        }
                    }
                }
                Controls.Label {
                    id: tpBody
                    Layout.fillWidth: true
                    text: tp.shown ? Ui.formatEditorialHtml(tp.shown.text || "", Kirigami.Theme.linkColor.toString()) : ""
                    textFormat: Text.RichText
                    wrapMode: Text.WordWrap
                    lineHeight: 1.4
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
                    onLinkActivated: link => Router.open(link)
                    HoverHandler { cursorShape: tpBody.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
                Controls.Label {
                    visible: !!tp.shown
                    text: tp.shown ? "From " + tp.shown.source + (tp.shown.author ? " · " + tp.shown.author : "") : ""
                    font: Ui.smallFont
                    color: Kirigami.Theme.disabledTextColor
                }
                // "Mentioned in this review" / "Mentioned in this biography": the albums and performers the text links to.
                ColumnLayout {
                    Layout.fillWidth: true
                    readonly property var list: tp.shown && tp.shown.mentions ? tp.shown.mentions : []
                    visible: tp.mentionsTitle !== "" && list.length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: tp.mentionsTitle; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: parent.parent.list
                            delegate: Kirigami.Chip {
                                required property var modelData
                                text: modelData.name || ""
                                icon.name: modelData.kind === "album" ? "media-optical-audio" : "user-identity"
                                closable: false
                                onClicked: Router.go(modelData.kind === "album" ? "album" : "artist", String(modelData.key))
                            }
                        }
                    }
                }
            }
            NpAlbumMeta {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                Layout.alignment: Qt.AlignTop
                visible: tp.sideAlbum
                album: page.alb
                fileInfo: page.fi
            }
            NpArtistFacts {
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                Layout.alignment: Qt.AlignTop
                visible: tp.sideArtist
                ar: page.artist
            }
        }
    }
}
