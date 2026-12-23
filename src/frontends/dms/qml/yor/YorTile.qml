import QtQuick
import Loom

// A cover with its names under it, and what else is said of it (`extra`: a time, a work).
Column {
    id: root
    property var k
    property var album: ({})
    property real size: 120
    property string extra: ""
    property real tilt: 0
    property bool names: true
    property real px: 15
    width: size
    spacing: k.s(4)
    YorCover { k: root.k; album: root.album; size: root.size; named: root.names; rotation: root.tilt }
    Item { width: 1; height: root.k.s(root.tilt ? 8 : 2) }
    YorText { k: root.k; width: root.width; visible: root.names && plainText !== ""; px: root.px; strong: true; value: root.album.title || "" }
    YorText { k: root.k; width: root.width; visible: root.names && plainText !== ""; px: root.px - 1; quiet: true; value: root.album.artist || "" }
    YorText { k: root.k; width: root.width; px: root.px - 1; tint: root.k.c.accent; strong: true; value: root.extra }
}
