import QtQuick
import Loom

// M3 snackbar: inverse surface, corner XS, 4 s, newest message wins. 16 px padding on both
// sides; a long message wraps inside a box at most 560 wide (or the area it floats over).
// Main puts it in the overlay layer, so it shows above dialogs and their scrim.
Rectangle {
    id: root
    property alias text: label.text
    property real maximumWidth: 560
    function show(message) {
        label.text = message;
        opacity = 1;
        hideTimer.restart();
    }
    readonly property real maxLabel: Math.min(560, maximumWidth) - Ui.spacingL * 2
    width: Math.min(label.implicitWidth, maxLabel) + Ui.spacingL * 2
    height: Math.max(48, label.height + Ui.spacingM * 2)
    radius: Theme.radius("xs")
    color: Theme.inverseSurface
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
    StyledText {
        id: label
        anchors.verticalCenter: parent.verticalCenter
        x: Ui.spacingL
        width: root.width - Ui.spacingL * 2
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Theme.inverseOnSurface
    }
    Timer { id: hideTimer; interval: 4000; onTriggered: root.opacity = 0 }
}
