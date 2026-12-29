import QtQuick
import Loom
import "Yor.js" as Y
import qs.DCommon.Common

// A wall of covers filling w x h (Yor.js wall()). Items: albums ({played: false} is drawn faint), {month: "Jan"} markers, and
// at the end {more: N, images: [...]} for what no longer fits.
Item {
    id: root
    property var k
    property var items: []
    property real w: 400
    property real h: 400
    property bool heroes: false
    property bool centered: true
    property real maxCell: 0
    readonly property var plan: Y.wall(items.length, w, h, k.s(k.pick(8, 5)), heroes, maxCell)
    width: w
    height: plan.h
    Item {
        x: root.centered ? (root.w - width) / 2 : 0
        width: root.plan.w
        height: root.plan.h
        Repeater {
            model: root.items
            delegate: Item {
                id: tile
                required property var modelData
                required property int index
                readonly property var place: root.plan.tiles[index] || ({ x: 0, y: 0, size: 0 })
                readonly property bool cover: !modelData.month && !modelData.more
                x: place.x
                y: place.y
                width: place.size
                height: place.size
                Loader {
                    active: tile.cover
                    sourceComponent: YorCover { k: root.k; album: tile.modelData; size: tile.width; dim: tile.modelData.played === false }
                }
                Grid {
                    visible: !!tile.modelData.more
                    columns: 2
                    Repeater {
                        model: tile.modelData.images || []
                        delegate: YorCover { required property var modelData; k: root.k; album: ({ image: modelData }); size: tile.width / 2 }
                    }
                }
                Rectangle {
                    visible: !tile.cover
                    anchors.fill: parent
                    radius: Math.min(width * 0.09, Style.cornerRadiusL * root.k.u)
                    // Over the covers behind "+N" the page's own colour, thick enough to read the number on.
                    color: tile.modelData.month ? root.k.c.accent : (tile.modelData.images || []).length ? Style.withAlpha(root.k.c.bg, 0.72) : root.k.c.fill
                    Text {
                        anchors.centerIn: parent
                        text: tile.modelData.month || "+" + tile.modelData.more
                        font.family: Style.displayFontFamily
                        font.pixelSize: Math.max(1, Math.min(tile.width * 0.34, tile.width * 0.9 / Math.max(1, text.length) * 1.7))
                        renderType: Text.QtRendering
                        color: tile.modelData.month ? root.k.c.onAccent : root.k.c.fg
                    }
                }
            }
        }
    }
}
