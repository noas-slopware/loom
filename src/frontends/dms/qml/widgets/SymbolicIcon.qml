import QtQuick
import QtQuick.Effects
import Loom

// One of our own monochrome SVG glyphs (assets/icons/*-symbolic.svg), tinted like the Material symbols around it.
Item {
    id: root
    property alias source: img.source
    property real size: Ui.iconSize
    property color color: Theme.onSurfaceVariant
    width: size
    height: size
    Image {
        id: img
        anchors.fill: parent
        sourceSize: Qt.size(Math.ceil(root.size * Screen.devicePixelRatio), Math.ceil(root.size * Screen.devicePixelRatio))
        visible: false
    }
    // Whitened first: the tint multiplies the glyph's own colour.
    MultiEffect { anchors.fill: parent; source: img; brightness: 1; colorization: 1; colorizationColor: root.color }
}
