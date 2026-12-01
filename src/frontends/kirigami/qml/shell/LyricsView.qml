import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's lyrics for what plays (port of DMS LyricsView minus its own lyrics engine and word sync).
// Synced: the current line (Roon.lyrics.current) is emphasized and glides to a fixed spot, lines
// fade with their distance from it, a click on a line seeks there (lines carry `ms`, float-precise).
// Scrolling by hand pauses the following until "Jump to current time" is pressed (or ten seconds pass).
// Unsynced: plain scrolling text. The top and bottom edges fade out.
//
// Roon's two lyrics surfaces: heading "Lyrics" is the Now Playing page's; windowMode is Roon's lyrics window
// (queue_lyrics): "Lyrics for" the track, "on <album>" as a link, the text size menu, " - <author> (<publisher>)"
// and "Lyrics Licensed & Provided by LyricFind" with its link; "No lyrics found for this track" when empty.
Item {
    id: root
    property real fontSize: Kirigami.Units.gridUnit * 1.4
    property bool centred: false
    property string heading: ""
    property bool windowMode: false
    property int textSize: 0                       // 0 Normal, 1 Large, 2 Extra-large
    readonly property real sizeScale: [1, 1.25, 1.55][textSize]
    readonly property real size: fontSize * sizeScale
    property color accent: Kirigami.Theme.textColor
    property color dim: Kirigami.Theme.textColor
    readonly property var lyrics: Roon.lyrics
    readonly property real fade: Kirigami.Units.gridUnit * 2
    readonly property var np: Roon.nowPlaying
    readonly property var info: Roon.nowPlayingInfo || ({})
    readonly property var lcredit: Roon.lyricsCredit || ({})
    // Roon's own lyrics (LyricFind) carry the credit prop of the playing track.
    readonly property bool licensed: !!lcredit.trackOid && String(lcredit.trackOid) === String(info.oid || "") && lyrics.available
    readonly property string byline: licensed && (lcredit.author || lcredit.publisher)
                                     ? " - " + (lcredit.author || "") + (lcredit.publisher ? " (" + lcredit.publisher + ")" : "") : ""
    function scrollBy(dy) {
        if (lyrics.synced) {
            list.userScrolling = true;
            userScrollTimer.restart();
            list.contentY = Math.max(list.originY, Math.min(list.originY + list.contentHeight - list.height, list.contentY + dy));
        } else {
            plain.contentY = Math.max(-plain.topMargin, Math.min(plain.contentHeight - plain.height + plain.bottomMargin, plain.contentY + dy));
        }
    }

    // ---- the heading / the window's header
    ColumnLayout {
        id: head
        anchors.top: parent.top
        width: parent.width
        spacing: Kirigami.Units.smallSpacing
        visible: root.heading !== "" || root.windowMode
        height: visible ? implicitHeight + Kirigami.Units.smallSpacing : 0
        Kirigami.Heading {
            Layout.fillWidth: true
            visible: root.heading !== ""
            level: 2
            text: root.heading
            horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.windowMode
            spacing: Kirigami.Units.smallSpacing
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { text: "Lyrics for"; color: Kirigami.Theme.disabledTextColor }
                Controls.Label {
                    Layout.fillWidth: true
                    text: root.np.title || ""
                    font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.2
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                LinkText {
                    Layout.fillWidth: true
                    visible: !!(root.info.albumTitle || root.np.album)
                    text: "on " + (root.info.albumTitle || root.np.album || "")
                    href: root.info.albumKey ? Router.href("album", root.info.albumKey) : ""
                    color: linked ? Kirigami.Theme.linkColor : Kirigami.Theme.disabledTextColor
                }
            }
            Controls.ComboBox {
                model: ["Normal text size", "Large text size", "Extra-large text size"]
                currentIndex: root.textSize
                onActivated: index => root.textSize = index
            }
        }
    }

    Item {
        id: scroller
        anchors.top: head.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: credit.visible ? credit.height + Kirigami.Units.smallSpacing : 0
        layer.enabled: true
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: fadeMask
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
        }

        ListView {
            id: list
            anchors.fill: parent
            visible: root.lyrics.synced
            model: root.lyrics.lines
            spacing: Kirigami.Units.smallSpacing
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            cacheBuffer: Math.max(800, height * 2)
            header: Item { width: 1; height: list.height * 0.36 }
            footer: Item { width: 1; height: list.height * 0.55 }

            property bool userScrolling: false
            property int lastScrolledLine: -1
            Timer { id: userScrollTimer; interval: 10000; onTriggered: list.userScrolling = false }
            onMovementStarted: { scrollAnim.stop(); userScrolling = true; userScrollTimer.restart(); }
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: { scrollAnim.stop(); list.userScrolling = true; userScrollTimer.restart(); }
            }
            NumberAnimation {
                id: scrollAnim
                target: list
                property: "contentY"
                duration: 380
                easing.type: Easing.OutCubic
            }
            function scrollToCurrent(animate) {
                if (!root.lyrics.synced || list.count === 0)
                    return;
                const idx = Math.max(0, Math.min(list.count - 1, root.lyrics.current));
                list.lastScrolledLine = idx;
                const item = list.itemAtIndex(idx);
                if (!item) {
                    scrollAnim.stop();
                    list.positionViewAtIndex(idx, ListView.Center);
                    return;
                }
                const minY = list.originY;
                const maxY = Math.max(minY, list.originY + list.contentHeight - list.height);
                const target = Math.max(minY, Math.min(maxY, item.y - list.height * 0.36 + item.height / 2));
                scrollAnim.stop();
                if (!animate || Math.abs(target - list.contentY) < 2) {
                    list.contentY = target;
                } else {
                    scrollAnim.from = list.contentY;
                    scrollAnim.to = target;
                    scrollAnim.start();
                }
            }
            Component.onCompleted: Qt.callLater(() => list.scrollToCurrent(false))
            onCountChanged: Qt.callLater(() => list.scrollToCurrent(false))
            onHeightChanged: if (!userScrolling) Qt.callLater(() => list.scrollToCurrent(false))
            onVisibleChanged: if (visible) Qt.callLater(() => list.scrollToCurrent(false))
            Connections {
                target: root.lyrics
                function onCurrentChanged() {
                    if (!list.userScrolling && root.lyrics.current !== list.lastScrolledLine)
                        Qt.callLater(() => list.scrollToCurrent(true));
                }
                function onChanged() {
                    list.userScrolling = false;
                    list.lastScrolledLine = -1;
                    Qt.callLater(() => list.scrollToCurrent(false));
                }
            }

            delegate: Item {
                id: line
                required property var modelData
                required property int index
                readonly property int distance: Math.abs(index - root.lyrics.current)
                readonly property bool isCurrent: distance === 0
                readonly property int alignment: root.centred ? Text.AlignHCenter : (modelData.voice % 2 === 1 ? Text.AlignRight : Text.AlignLeft)
                width: list.width
                height: Math.ceil(textItem.implicitHeight) + Kirigami.Units.largeSpacing
                opacity: isCurrent ? 1.0 : Math.max(0.18, 0.5 - 0.08 * (distance - 1))
                Behavior on opacity { NumberAnimation { duration: Kirigami.Units.longDuration } }

                Text {
                    id: textItem
                    width: parent.width
                    y: (parent.height - height) / 2
                    text: line.modelData.text === "" ? "♪" : line.modelData.text
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    horizontalAlignment: line.alignment
                    font.family: Kirigami.Theme.defaultFont.family
                    font.pixelSize: line.modelData.background ? root.size * 0.75 : root.size
                    font.italic: !!line.modelData.background
                    font.weight: line.modelData.background ? Font.Medium : Font.Bold
                    lineHeight: 1.2
                    color: line.isCurrent ? root.accent : root.dim
                    Behavior on color { ColorAnimation { duration: Kirigami.Units.longDuration } }
                    scale: line.isCurrent ? 1.0 : 0.96
                    transformOrigin: line.alignment === Text.AlignHCenter ? Item.Center : line.alignment === Text.AlignRight ? Item.Right : Item.Left
                    Behavior on scale { NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        list.userScrolling = false;
                        list.lastScrolledLine = -1;
                        Roon.seekMs(Math.max(0, Math.round(Number(line.modelData.ms))));
                    }
                }
            }
        }

        Flickable {
            id: plain
            anchors.fill: parent
            visible: !root.lyrics.synced && root.lyrics.plain !== ""
            topMargin: root.fade
            bottomMargin: root.fade
            contentHeight: plainText.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Text {
                id: plainText
                width: parent.width
                text: root.lyrics.plain
                wrapMode: Text.WordWrap
                font.family: Kirigami.Theme.defaultFont.family
                font.pixelSize: root.size * 0.8
                lineHeight: 1.4
                color: root.dim
                horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
            }
        }
    }
    Item {
        id: fadeMask
        width: scroller.width
        height: scroller.height
        visible: false
        layer.enabled: true
        Rectangle {
            id: fadeRect
            anchors.fill: parent
            readonly property real f: height > 0 ? Math.min(0.25, root.fade / height) : 0
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: fadeRect.f; color: "black" }
                GradientStop { position: 1 - fadeRect.f; color: "black" }
                GradientStop { position: 1; color: "transparent" }
            }
        }
    }

    // Roon's "jump_to_current_time": back to the line that plays after the reader scrolled away.
    Controls.Button {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: credit.visible ? credit.top : parent.bottom
        anchors.bottomMargin: Kirigami.Units.largeSpacing
        visible: root.lyrics.synced && list.userScrolling
        icon.name: "go-jump"
        text: "Jump to current time"
        onClicked: { list.userScrolling = false; list.lastScrolledLine = -1; list.scrollToCurrent(true); }
    }

    // Credits: Roon's lyrics say who wrote them and who licensed them; other sources say where they came from.
    ColumnLayout {
        id: credit
        anchors.bottom: parent.bottom
        width: parent.width
        spacing: 0
        visible: root.lyrics.available && (root.licensed || root.lyrics.source !== "")
        readonly property real h: implicitHeight
        Controls.Label {
            Layout.fillWidth: true
            visible: root.byline !== ""
            text: root.byline
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
            horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
            wrapMode: Text.Wrap
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.licensed
            text: "Lyrics Licensed & Provided by LyricFind"
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
            horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.licensed
            text: "http://www.lyricfind.com"
            font: Ui.smallFont
            color: Kirigami.Theme.linkColor
            horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
            TapHandler { onTapped: Qt.openUrlExternally("http://www.lyricfind.com") }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !root.licensed
            text: "Lyrics from " + root.lyrics.source
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
            horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
            elide: Text.ElideRight
        }
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 2
        visible: !root.lyrics.synced && root.lyrics.plain === ""
        icon.name: root.lyrics.instrumental ? "audio-x-generic" : "view-media-lyrics"
        text: root.lyrics.loading ? "Looking for lyrics…" : root.lyrics.instrumental ? "Instrumental." : "No lyrics found for this track"
    }
}
