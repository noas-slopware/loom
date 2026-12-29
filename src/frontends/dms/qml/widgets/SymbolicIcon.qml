import QtQuick
import QtQuick.Effects
import Loom
import qs.DCommon.Common

// One of our own monochrome SVG glyphs (assets/icons/*-symbolic.svg), tinted like the Material symbols around it.
Item {
    id: root
    property alias source: img.source
    property real size: Style.iconSize
    property color color: Style.onSurfaceVariant
    width: size
    height: size
    Image {
        id: img
        anchors.fill: parent
        sourceSize: Qt.size(Math.ceil(root.size * Screen.devicePixelRatio), Math.ceil(root.size * Screen.devicePixelRatio))
        visible: false
    }
    // Whitened first: the tint multiplies the glyph's own colour. It mixes a translucent colour with the white, so the
    // alpha goes on the whole glyph.
    MultiEffect { anchors.fill: parent; source: img; brightness: 1; colorization: 1; colorizationColor: Qt.rgba(root.color.r, root.color.g, root.color.b, 1); opacity: root.color.a }
}
