import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Effects
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's lyrics for what plays (port of DMS LyricsView minus its own lyrics engine and word sync).
// Synced: the current line (Roon.lyrics.current) is emphasized and glides to a fixed spot, lines
// fade with their distance from it, a click on a line seeks there (lines carry `ms`, float-precise).
// Scrolling by hand pauses the following for 3 s. Unsynced: plain scrolling text. The top and
// bottom edges fade out. "Lyrics from <source>" under them; loading / instrumental / none states.
Item {
    id: root
    property real fontSize: Kirigami.Units.gridUnit * 1.4
    property bool centred: false
    property color accent: Kirigami.Theme.textColor
    property color dim: Kirigami.Theme.textColor
    readonly property var lyrics: Roon.lyrics
    readonly property real fade: Kirigami.Units.gridUnit * 2

    Item {
        id: scroller
        anchors.fill: parent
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
            Timer { id: userScrollTimer; interval: 3000; onTriggered: list.userScrolling = false }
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
                    font.pixelSize: line.modelData.background ? root.fontSize * 0.75 : root.fontSize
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
                font.pixelSize: root.fontSize * 0.8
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

    Controls.Label {
        id: credit
        anchors.bottom: parent.bottom
        width: parent.width
        visible: root.lyrics.available && root.lyrics.source !== ""
        text: "Lyrics from " + root.lyrics.source
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
        horizontalAlignment: root.centred ? Text.AlignHCenter : Text.AlignLeft
        elide: Text.ElideRight
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 2
        visible: !root.lyrics.synced && root.lyrics.plain === ""
        icon.name: root.lyrics.instrumental ? "audio-x-generic" : "view-media-lyrics"
        text: root.lyrics.loading ? "Looking for lyrics…" : root.lyrics.instrumental ? "Instrumental." : "No lyrics for this track."
    }
}
