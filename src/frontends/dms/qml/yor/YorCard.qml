import QtQuick
import Loom
import "Yor.js" as Y
import qs.DCommon.Common

// The picture that is shared: a page drawn as a 1080 px wide card, 1920 high (stories) or 1350 (feeds). Drawn at that size;
// the preview scales it, Tools grabs it as it is.
Rectangle {
    id: root
    property var page: ({})
    property int year: 0
    property bool feed: false
    readonly property int pending: pg.pending + (settled ? 0 : 1)
    // The type is as big as the page allows: it starts large and comes down until everything fits.
    property bool settled: false
    function refit() { settled = false; pg.u = 2.9; fitter.calm = 0; fitter.start(); }
    onPageChanged: refit()
    onFeedChanged: refit()
    Timer {
        id: fitter
        interval: 20
        repeat: true
        property int calm: 0
        onTriggered: {
            const over = pg.implicitHeight / Math.max(1, frame.height);
            if (over > 1.005 && pg.u > 1.3) { pg.u = Math.max(1.3, Math.min(pg.u - 0.05, pg.u / Math.sqrt(over))); calm = 0; }
            else if (++calm >= 2) { stop(); root.settled = true; }
        }
    }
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
            u: 2.9
            roomW: frame.width
            roomH: frame.height
            width: frame.width
            height: implicitHeight
            // What still doesn't fit at the smallest type is drawn smaller, whole.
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
        Text { anchors.verticalCenter: parent.verticalCenter; text: "Year On Record " + root.year; font.family: Style.displayFontFamily; font.pixelSize: 38; renderType: Text.QtRendering; color: root.c.fg }
        Text { anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right; text: "Loom"; font.family: Style.displayFontFamily; font.pixelSize: 38; renderType: Text.QtRendering; color: root.c.soft }
    }
}
