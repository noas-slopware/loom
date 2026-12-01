import QtQuick
import QtQuick.Shapes
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's signal path light. tone (from Roon.signalPath): purple = Lossless and blue = Enhanced are
// a four-point sparkle with a white core and the colour at the tips; green (High quality), yellow
// (Lossy), red (clipping) and off are a filled circle. Colours are Roon's, the same in light and
// dark; "off" is #2C2C2E at 40 % on light and white at 10 % on dark. `hideOff` draws nothing for
// off (the dots inside the popup are blank when a stage has no quality).
Item {
    id: root
    property string tone: "off"
    property real size: Kirigami.Units.iconSizes.smallMedium
    property bool hideOff: false
    readonly property bool sparkle: tone === "purple" || tone === "blue"
    readonly property bool dark: Kirigami.ColorUtils.brightnessForColor(Kirigami.Theme.backgroundColor) === Kirigami.ColorUtils.Dark
    readonly property color edge: ({ purple: "#9D88EE", blue: "#5D9CE1", green: "#57C6B9", yellow: "#E6BB72", red: "#E02954" })[tone]
        || (dark ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(0x2C / 255, 0x2C / 255, 0x2E / 255, 0.40))
    readonly property color glow: tone === "purple" ? "#B19FF4" : "#8BBDEE"

    implicitWidth: size
    implicitHeight: size
    visible: !(hideOff && tone === "off")

    // The one-shot pop-in Roon plays when the colour changes.
    onToneChanged: pop.restart()
    SequentialAnimation {
        id: pop
        NumberAnimation { target: art; property: "scale"; from: 0.55; to: 1.12; duration: 110; easing.type: Easing.OutQuad }
        NumberAnimation { target: art; property: "scale"; to: 1.0; duration: 90; easing.type: Easing.InOutQuad }
    }

    Item {
        id: art
        anchors.centerIn: parent
        width: root.size
        height: root.size

        Rectangle {
            visible: !root.sparkle
            anchors.centerIn: parent
            width: root.size * 0.7
            height: width
            radius: width / 2
            color: root.edge
        }
        Shape {
            id: star
            visible: root.sparkle
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            // Blue's arms are longer and thinner than purple's.
            readonly property real r: width / 2
            readonly property real pinch: root.tone === "blue" ? 0.05 : 0.09
            readonly property real c: r * pinch
            ShapePath {
                strokeWidth: 0
                strokeColor: "transparent"
                fillGradient: RadialGradient {
                    centerX: star.r; centerY: star.r; focalX: star.r; focalY: star.r
                    centerRadius: star.r
                    GradientStop { position: 0.0; color: "#FFFFFF" }
                    GradientStop { position: 0.16; color: "#FFFFFF" }
                    GradientStop { position: 0.46; color: root.glow }
                    GradientStop { position: 1.0; color: root.edge }
                }
                startX: star.r; startY: 0
                PathQuad { x: star.r * 2; y: star.r; controlX: star.r + star.c; controlY: star.r - star.c }
                PathQuad { x: star.r; y: star.r * 2; controlX: star.r + star.c; controlY: star.r + star.c }
                PathQuad { x: 0; y: star.r; controlX: star.r - star.c; controlY: star.r + star.c }
                PathQuad { x: star.r; y: 0; controlX: star.r - star.c; controlY: star.r - star.c }
            }
        }
    }
}
