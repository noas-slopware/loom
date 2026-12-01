import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import LoomKirigami

// Now Playing (Roon's Ctrl+S; Elisa's look): a blurred copy of the cover (or, per Customize, the
// artist's photo) behind everything; Roon's pages in the order and with the switches of
// Roon.nowPlayingPages (Now playing, Lyrics, Composition, Review, Artist bio, Credits; only those
// with something to show), switched with the tabs on top or ←/→. Now playing: cover, title (opens
// the album) + heart, "On <album>", credit lines per "Show composer credits", the track format
// (Customize "Show track format"), ⋮. On a phone the page also carries the transport and a
// Queue tab (Elisa mobile). Customize lives in the page's actions.
Kirigami.Page {
    id: page
    title: "Now Playing"
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.ToolBar
    readonly property bool compact: Router.window ? Router.window.compact : width < 600

    readonly property var np: Roon.nowPlaying
    readonly property var info: Roon.nowPlayingInfo
    readonly property var artist: Roon.nowPlayingArtist
    readonly property bool hasTrack: !!np.title

    Component.onCompleted: Roon.wantNowPlayingDetails(true)
    Component.onDestruction: Roon.wantNowPlayingDetails(false)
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

    // --- pages ---
    readonly property var pageNames: ({
        Nowplaying: "Now playing", Queue: "Queue", Lyrics: "Lyrics", Composition: "Composition",
        Review: "Review", Bio: "Artist bio", Credits: "Credits"
    })
    readonly property var stored: Roon.nowPlayingPages || []
    readonly property var nowplayingEntry: stored.find(p => p.type === "Nowplaying") || ({})
    readonly property bool artistBackground: nowplayingEntry.bg === "Artist"
    readonly property var creditGroups: Ui.creditGroups(info)
    function hasData(type) {
        switch (type) {
        case "Nowplaying": return true;
        case "Lyrics": return Roon.lyrics.available;
        case "Composition": return !!(info.composition && (info.composition.texts || []).length);
        case "Review": return (info.review || []).length > 0;
        case "Bio": return (artist.bioSources || []).length > 0;
        case "Credits": return creditGroups.length > 0;
        }
        return false;
    }
    readonly property var pages: {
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
    }
    function hasPage(type) { return pages.indexOf(type) >= 0; }
    function step(d) { selectPage(pages[Math.max(0, Math.min(pages.length - 1, currentIndex + d))]); }

    // --- background: the cover blurred, or the artist's photo ---
    Item {
        id: backdrop
        anchors.fill: parent
        clip: true
        readonly property string photoKey: page.current === "Nowplaying" && page.artistBackground ? (page.artist.banner || page.artist.image || "") : ""
        Image {
            id: blurSrc
            width: 256; height: 256
            visible: false
            source: page.np.image ? Roon.artUrl(page.np.image, 256) : ""
            sourceSize: Qt.size(256, 256)
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        MultiEffect {
            readonly property real extent: Math.max(backdrop.width, backdrop.height) * 1.15
            visible: backdrop.photoKey === "" && blurSrc.status === Image.Ready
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
        Image {
            anchors.fill: parent
            visible: backdrop.photoKey !== ""
            source: backdrop.photoKey !== "" ? Roon.artUrl(backdrop.photoKey, 1600, "16by7") : ""
            sourceSize.width: 1600
            fillMode: Image.PreserveAspectCrop
            verticalAlignment: Image.AlignTop
            asynchronous: true
        }
        Rectangle {
            anchors.fill: parent
            color: Kirigami.Theme.backgroundColor
            opacity: backdrop.photoKey !== "" ? 0.5 : 0.68
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: !page.hasTrack
        icon.name: "media-optical-audio"
        text: "Nothing playing."
    }

    ColumnLayout {
        anchors.fill: parent
        visible: page.hasTrack
        spacing: 0

        // Roon's page switcher (top of the page): flat toggle buttons, scrolling when they don't fit.
        Controls.ScrollView {
            id: switcher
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
            visible: page.current !== "Nowplaying" && page.current !== "Queue"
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
            Layout.fillWidth: true
            Layout.fillHeight: true

            // --- Now playing ---
            Item {
                id: hero
                anchors.fill: parent
                visible: page.current === "Nowplaying"
                readonly property bool wide: width > height && width >= Kirigami.Units.gridUnit * 40
                readonly property real margin: page.compact ? Kirigami.Units.gridUnit : Kirigami.Units.gridUnit * 2
                readonly property real coverSize: wide ? Math.min(height - margin * 2, width * 0.42, Kirigami.Units.gridUnit * 34)
                                                       : Math.max(Kirigami.Units.gridUnit * 6, Math.min(width - margin * 2, height - margin * 2 - infoCol.implicitHeight - Kirigami.Units.gridUnit, Kirigami.Units.gridUnit * 28))
                GridLayout {
                    anchors.centerIn: parent
                    width: hero.wide ? Math.min(parent.width - hero.margin * 2, hero.coverSize + Kirigami.Units.gridUnit * 2 + Kirigami.Units.gridUnit * 30)
                                     : Math.min(parent.width - hero.margin * 2, Math.max(hero.coverSize, Kirigami.Units.gridUnit * 20))
                    columns: hero.wide ? 2 : 1
                    columnSpacing: Kirigami.Units.gridUnit * 2
                    rowSpacing: Kirigami.Units.gridUnit
                    CoverImage {
                        Layout.preferredWidth: hero.coverSize
                        Layout.preferredHeight: hero.coverSize
                        Layout.alignment: hero.wide ? Qt.AlignVCenter : Qt.AlignHCenter
                        imageKey: page.np.image || ""
                        requestSize: 1000
                        radius: Kirigami.Units.cornerRadius * 2
                        shadow: true
                    }
                    ColumnLayout {
                        id: infoCol
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        spacing: Kirigami.Units.smallSpacing
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Kirigami.Units.smallSpacing
                            LinkText {
                                Layout.fillWidth: true
                                Layout.maximumWidth: implicitWidth + 1
                                text: page.np.title || ""
                                href: page.info.albumKey ? Router.href("album", page.info.albumKey) : ""
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * (page.compact ? 1.5 : 2.0)
                                font.weight: Font.DemiBold
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                            }
                            Controls.ToolButton {
                                Layout.alignment: Qt.AlignTop
                                visible: !!page.info.oid
                                readonly property bool fav: !!page.info.favorite
                                icon.name: fav ? "emblem-favorite" : "emblem-favorite-symbolic"
                                text: fav ? "Remove from favorites" : "Add to favorites"
                                display: Controls.AbstractButton.IconOnly
                                checked: fav
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: text
                                onClicked: Roon.trackAction(page.info.oid, fav ? "unfavorite" : "favorite")
                            }
                            // Roon Radio feedback on the track that is playing (the queue row's own, same entries as the queue's).
                            Controls.ToolButton {
                                id: npDislike
                                Layout.alignment: Qt.AlignTop
                                readonly property var radioRow: {
                                    const n = Roon.queue.count;
                                    for (let i = 0; i < n; i++) {
                                        const r = Roon.queue.get(i);
                                        if (r.current)
                                            return r.fromRadio ? r : null;
                                    }
                                    return null;
                                }
                                visible: !!radioRow && !!Roon.radioInfo.supportsFeedback
                                icon.name: "dialog-cancel"
                                text: "I don't like this track"
                                display: Controls.AbstractButton.IconOnly
                                down: dislikeMenu.visible
                                Controls.ToolTip.visible: hovered
                                Controls.ToolTip.text: text
                                onClicked: dislikeMenu.popup(npDislike, 0, npDislike.height)
                                SheetMenu {
                                    id: dislikeMenu
                                    Controls.MenuItem { text: "I don't like this track"; icon.name: "dialog-cancel"; onTriggered: Roon.muse("radioFeedback", { id: String(npDislike.radioRow.id), key: "dislike" }) }
                                    Controls.MenuItem { text: "I don't want to hear this right now"; icon.name: "chronometer"; onTriggered: Roon.muse("radioFeedback", { id: String(npDislike.radioRow.id), key: "not_right_now" }) }
                                    Controls.MenuSeparator {}
                                    Controls.MenuItem { text: "This doesn't fit"; enabled: false; font.weight: Font.DemiBold }
                                    Controls.MenuItem { text: "Not related"; onTriggered: Roon.muse("radioFeedback", { id: String(npDislike.radioRow.id), key: "bad_for_seed" }) }
                                    Controls.MenuItem { text: "Bad for radio"; onTriggered: Roon.muse("radioFeedback", { id: String(npDislike.radioRow.id), key: "bad_for_radio" }) }
                                    Controls.MenuItem { text: "Holiday music"; onTriggered: Roon.muse("radioFeedback", { id: String(npDislike.radioRow.id), key: "holiday" }) }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                        LinkLine {
                            Layout.fillWidth: true
                            readonly property string albumTitle: page.info.albumTitle || page.np.album || ""
                            visible: albumTitle !== ""
                            label: "On"
                            kind: "album"
                            links: albumTitle !== "" ? [{ key: page.info.albumKey || "", name: albumTitle }] : []
                            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.15
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }
                        Repeater {
                            model: page.creditGroups
                            delegate: CreditLine {
                                required property var modelData
                                Layout.fillWidth: true
                                label: modelData.label
                                people: modelData.people
                                maximumLineCount: 3
                                elide: Text.ElideRight
                            }
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !(page.info.performedBy || []).length && text !== ""
                            text: page.np.artist || ""
                            wrapMode: Text.Wrap
                            color: Kirigami.Theme.disabledTextColor
                        }
                        RowLayout {
                            spacing: Kirigami.Units.smallSpacing
                            Kirigami.Chip {
                                readonly property string fmt: page.info.format || ""
                                visible: Roon.nowPlayingFormat && fmt !== ""
                                text: fmt
                                closable: false
                                checkable: false
                            }
                            Controls.ToolButton {
                                id: npMore
                                visible: !!page.info.oid
                                icon.name: "overflow-menu"
                                text: "More"
                                display: Controls.AbstractButton.IconOnly
                                onClicked: if (Router.window) Router.window.openContextMenu("track", page.info.oid, { context: "nowPlaying", title: page.np.title, subtitle: page.np.artist, image: page.np.image })
                            }
                        }
                        // Phone: the transport lives here (the bar is hidden on Now Playing).
                        ColumnLayout {
                            visible: page.compact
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
                                Controls.Label { text: Ui.formatTime(page.np.length || 0); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                            }
                            RowLayout {
                                Layout.alignment: Qt.AlignHCenter
                                spacing: Kirigami.Units.smallSpacing
                                readonly property string loopMode: Roon.currentZone.loop || "disabled"
                                SignalDotButton { id: npDot; onOpenPopup: if (Router.window) Router.window.openSignalPath(npDot) }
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
                                    icon.name: parent.loopMode === "loop_one" ? "media-repeat-single" : "media-repeat-all"
                                    text: "Loop"
                                    display: Controls.AbstractButton.IconOnly
                                    checked: parent.loopMode !== "disabled"
                                    onClicked: Roon.setLoop(parent.loopMode === "disabled" ? "loop" : parent.loopMode === "loop" ? "loop_one" : "disabled")
                                }
                                Controls.ToolButton { icon.name: "media-playlist-shuffle"; text: "Shuffle"; display: Controls.AbstractButton.IconOnly; checked: !!Roon.currentZone.shuffle; onClicked: Roon.setShuffle(!Roon.currentZone.shuffle) }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Controls.ToolButton {
                                    id: mZone
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: implicitWidth
                                    icon.name: Roon.currentZone.device === "computer" ? "computer" : "audio-speakers"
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
                }
            }

            QueuePane {
                anchors.fill: parent
                visible: page.current === "Queue"
                showTabs: false
                showClose: false
            }
            LyricsView {
                anchors.fill: parent
                anchors.margins: Kirigami.Units.gridUnit
                visible: page.current === "Lyrics"
                fontSize: Math.max(Kirigami.Units.gridUnit * 1.2, Math.min(Kirigami.Units.gridUnit * 2.4, Math.min(height / 12, width / 16)))
            }
            TextPage {
                visible: page.current === "Composition"
                overline: "Composition"
                heading: (page.info.composition || {}).title || page.np.title || ""
                texts: (page.info.composition || {}).texts || []
            }
            TextPage {
                visible: page.current === "Review"
                overline: "Album review"
                heading: page.info.albumTitle || page.np.album || ""
                texts: page.info.review || []
            }
            TextPage {
                visible: page.current === "Bio"
                overline: "Artist bio"
                heading: page.artist.name || ""
                texts: page.artist.bioSources || []
            }
            Controls.ScrollView {
                anchors.fill: parent
                visible: page.current === "Credits"
                contentWidth: availableWidth
                ColumnLayout {
                    x: Kirigami.Units.gridUnit
                    width: Math.min(parent.width - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 40)
                    spacing: Kirigami.Units.largeSpacing
                    Repeater {
                        model: page.creditGroups
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label { text: modelData.label; color: Kirigami.Theme.disabledTextColor }
                            CreditLine {
                                Layout.fillWidth: true
                                people: modelData.people
                                font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
                            }
                        }
                    }
                }
            }
        }
    }

    // Roon's editorial pages: overline, the subject, the first source's text, chips for the others.
    component TextPage: Controls.ScrollView {
        id: tp
        property string overline
        property string heading
        property var texts: []
        property int sourceIndex: 0
        readonly property var shown: texts.length ? texts[Math.min(sourceIndex, texts.length - 1)] : null
        onTextsChanged: sourceIndex = 0
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            x: Kirigami.Units.gridUnit
            width: Math.min(tp.availableWidth - Kirigami.Units.gridUnit * 2, Kirigami.Units.gridUnit * 42)
            spacing: Kirigami.Units.largeSpacing
            Controls.Label { text: tp.overline; color: Kirigami.Theme.highlightColor; font.weight: Font.DemiBold }
            Kirigami.Heading { Layout.fillWidth: true; level: 1; text: tp.heading; wrapMode: Text.Wrap }
            Flow {
                visible: tp.texts.length > 1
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
        }
    }
}
