import QtQuick
import QtQuick.Controls.Basic
import Loom

// M3 plain tooltip: inverse surface, body small, 24 high, 8 px side padding, corner XS.
// Shown after a short rest of the pointer, 4 px above its target (below it when the target
// is too close to the window top), centred on it and kept inside the window.
ToolTip {
    id: root
    property Item target
    parent: target
    delay: 600
    visible: Ui.tooltips
    margins: Ui.spacingS
    padding: 0
    leftPadding: Ui.spacingS
    rightPadding: Ui.spacingS
    implicitHeight: Math.max(24, label.implicitHeight + Ui.spacingXS * 2)
    x: target ? Math.round((target.width - width) / 2) : 0
    y: !target ? 0 : target.mapToItem(null, 0, 0).y - height - Ui.spacingXS < Ui.spacingS ? target.height + Ui.spacingXS : -height - Ui.spacingXS
    background: Rectangle { color: Theme.inverseSurface; radius: Theme.radius("xs") }
    contentItem: StyledText {
        id: label
        text: root.text
        font.pixelSize: Ui.fontSizeSmall
        color: Theme.inverseOnSurface
        elide: Text.ElideNone
    }
    enter: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects } }
}
