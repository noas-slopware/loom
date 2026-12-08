import QtQuick
import Loom

// M3 snackbar: inverse surface, corner XS, 4 s, newest message wins. 16 px padding on both
// sides; a long message wraps inside a box at most 560 wide (or the area it floats over).
// Main puts it in the overlay layer, so it shows above dialogs and their scrim.
// show(message, actionText, action, sticky, ms): an optional text button (Roon's "Undo" on the play
// toast), a sticky mode that stays until clicked (Roon's playlist sync errors) and how long it stays
// (4 s unless given).
Rectangle {
    id: root
    property alias text: label.text
    property real maximumWidth: 560
    property string actionText: ""
    property var action: null
    property bool sticky: false
    function show(message, actionLabel, actionFn, stay, ms) {
        label.text = message;
        root.actionText = actionLabel || "";
        root.action = actionFn || null;
        root.sticky = !!stay;
        opacity = 1;
        hideTimer.interval = ms > 0 ? ms : 4000;
        if (root.sticky)
            hideTimer.stop();
        else
            hideTimer.restart();
    }
    function hide() { hideTimer.stop(); opacity = 0; }
    readonly property real actionWidth: actionBtn.visible ? actionBtn.implicitWidth + Ui.spacingS : 0
    readonly property real maxLabel: Math.min(560, maximumWidth) - Ui.spacingL * 2 - actionWidth
    width: Math.min(label.implicitWidth, maxLabel) + Ui.spacingL * 2 + actionWidth
    height: Math.max(48, label.height + Ui.spacingM * 2)
    radius: Theme.radius("xs")
    color: Theme.inverseSurface
    opacity: 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
    // A sticky one goes away when clicked.
    MouseArea { anchors.fill: parent; enabled: root.sticky; onClicked: root.hide() }
    StyledText {
        id: label
        anchors.verticalCenter: parent.verticalCenter
        x: Ui.spacingL
        width: root.width - Ui.spacingL * 2 - root.actionWidth
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        color: Theme.inverseOnSurface
    }
    StyledText {
        id: actionBtn
        visible: root.actionText !== ""
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingL
        anchors.verticalCenter: parent.verticalCenter
        text: root.actionText
        font.weight: Ui.fontWeightMedium
        color: Theme.inversePrimary
        MouseArea {
            anchors.fill: parent
            anchors.margins: -Ui.spacingS
            cursorShape: Qt.PointingHandCursor
            onClicked: { const f = root.action; root.hide(); if (f) f(); }
        }
    }
    Timer { id: hideTimer; interval: 4000; onTriggered: root.opacity = 0 }
}
