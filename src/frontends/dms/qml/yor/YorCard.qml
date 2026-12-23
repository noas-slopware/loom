import QtQuick
import Loom
import "Yor.js" as Y

// The picture that is shared: a page drawn as a 1080 px wide card, 1920 high (stories) or 1350 (feeds). Drawn at that size;
// the preview scales it, Tools grabs it as it is.
Rectangle {
    id: root
    property var page: ({})
    property int year: 0
    property bool feed: false
    readonly property alias pending: pg.pending
    readonly property var c: Y.scheme(page.kind, Theme)
    width: 1080
    height: feed ? 1350 : 1920
    color: c.bg
    clip: true
    YorShape { x: 1080 * 0.42; y: -1080 * 0.3; width: 1080 * 0.95; height: width; lobes: 12; depth: 0.028; color: root.c.deco }
    YorShape { x: -1080 * 0.35; y: root.height - 1080 * 0.45; width: 1080 * 0.8; height: width; lobes: 8; depth: 0.045; color: root.c.deco }
    Item {
        id: frame
        x: 76
        y: root.feed ? 72 : 120
        width: root.width - x * 2
        height: foot.y - y - (root.feed ? 36 : 60)
        YorPage {
            id: pg
            card: true
            tall: true
            feed: root.feed
            page: root.page
            u: 2.36
            roomW: frame.width
            roomH: frame.height
            width: frame.width
            height: implicitHeight
            // A page with more on it than fits is drawn a little smaller, whole.
            readonly property real fit: Math.min(1, frame.height / Math.max(1, implicitHeight))
            scale: fit
            transformOrigin: Item.Top
            y: (frame.height - implicitHeight * fit) / 2
        }
    }
    Item {
        id: foot
        x: 76
        width: root.width - x * 2
        height: 48
        y: root.height - height - (root.feed ? 56 : 110)
        Text { anchors.verticalCenter: parent.verticalCenter; text: "Year On Record " + root.year; font.family: Theme.displayFontFamily; font.pixelSize: 38; renderType: Text.QtRendering; color: root.c.fg }
        Text { anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right; text: "Loom"; font.family: Theme.displayFontFamily; font.pixelSize: 38; renderType: Text.QtRendering; color: root.c.soft }
    }
}
