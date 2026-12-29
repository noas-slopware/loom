import QtQuick
import QtQuick.Shapes
import Loom
import qs.DCommon.Common

// Roon's signal path dot, drawn by `tone` (Signal path IPC doc): purple (Lossless) and blue
// (Enhanced) are a 4-point sparkle with a white core and the tone's edge colour; green, yellow
// and red are a filled circle; off is a grey circle (transparent with showOff: false, as Roon
// draws the dots inside the popup). Roon's colours are the same in light and dark.
Item {
    id: root
    property string tone: "off"
    property real size: 24
    property bool showOff: true
    readonly property bool sparkle: tone === "purple" || tone === "blue"
    readonly property color edge: tone === "purple" ? "#9D88EE" : "#5D9CE1"
    readonly property color glow: tone === "purple" ? "#B19FF4" : "#8BBDEE"
    readonly property color fill: tone === "green" ? "#57C6B9"
                                : tone === "yellow" ? "#E6BB72"
                                : tone === "red" ? "#E02954"
                                : !showOff ? "transparent"
                                : Style.isLightMode ? Qt.rgba(0x2C / 255, 0x2C / 255, 0x2E / 255, 0.4) : Qt.rgba(1, 1, 1, 0.1)

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    // Circle: Roon's finished dot is 17 px in a 24 px box.
    Rectangle {
        visible: !root.sparkle
        anchors.centerIn: parent
        width: Math.round(root.size * 0.7)
        height: width
        radius: width / 2
        color: root.fill
    }

    // Sparkle: a concave 4-point star. Blue has the longer, thinner arms.
    Shape {
        id: star
        visible: root.sparkle
        anchors.centerIn: parent
        width: root.size * (root.tone === "blue" ? 1.2 : 1)
        height: width
        preferredRendererType: Shape.CurveRenderer
        readonly property real c: width / 2
        readonly property real r: width / 2
        readonly property real k: r * (root.tone === "blue" ? 0.1 : 0.17)
        ShapePath {
            strokeWidth: -1
            strokeColor: "transparent"
            fillGradient: RadialGradient {
                centerX: star.c; centerY: star.c; centerRadius: star.r * 0.62
                focalX: star.c; focalY: star.c; focalRadius: 0
                GradientStop { position: 0.0; color: "#FFFFFF" }
                GradientStop { position: 0.3; color: "#FFFFFF" }
                GradientStop { position: 0.62; color: root.glow }
                GradientStop { position: 1.0; color: root.edge }
            }
            startX: star.c; startY: 0
            PathQuad { x: star.width; y: star.c; controlX: star.c + star.k; controlY: star.c - star.k }
            PathQuad { x: star.c; y: star.height; controlX: star.c + star.k; controlY: star.c + star.k }
            PathQuad { x: 0; y: star.c; controlX: star.c - star.k; controlY: star.c + star.k }
            PathQuad { x: star.c; y: 0; controlX: star.c - star.k; controlY: star.c - star.k }
        }
    }
    Accessible.role: Accessible.Graphic
    Accessible.name: tone
}
