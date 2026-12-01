import QtQuick
import Loom

// Roon's play toast (win_undo_play / alerts_undo_play): after every play action loomd sends
// playFeedback {seq, zone, text, undo}; the toast shows Roon's text and an "Undo" link while the
// action can be undone and the zone says canUndo (`undo {zone}`, Zone::Undo).
Rectangle {
    id: root
    property var fb: ({})
    readonly property var zone: (Roon.zones || []).find(z => z.id === fb.zone) || Roon.currentZone
    readonly property bool canUndo: !!fb.undo && zone.canUndo !== false
    function show(f) { fb = f || ({}); opacity = 1; hideTimer.restart(); }
    width: row.implicitWidth + Ui.spacingL * 2
    height: 48
    radius: Theme.radius("xs")
    color: Theme.inverseSurface
    opacity: 0
    visible: opacity > 0
    z: 100
    Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
    Timer { id: hideTimer; interval: 6000; onTriggered: root.opacity = 0 }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: Ui.spacingL
        StyledText { text: root.fb.text || ""; color: Theme.inverseOnSurface; anchors.verticalCenter: parent.verticalCenter }
        LinkText {
            visible: root.canUndo
            text: "Undo"
            color: Theme.inversePrimary
            font.weight: Ui.fontWeightMedium
            anchors.verticalCenter: parent.verticalCenter
            onActivated: { Roon.muse("undo", { zone: root.fb.zone || Roon.currentZoneId }); root.opacity = 0; }
        }
    }
}
