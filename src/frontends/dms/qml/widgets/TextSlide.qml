import QtQuick
import Loom
import qs.DCommon.Common

// A one-line now-playing text that changes with the track, after dux-music's TextSlide: the old text leaves sideways and
// fades, then the new one enters from the other side. `direction` 1 forward, -1 back.
Item {
    id: root
    property string text
    property int direction: 1
    property alias font: now.font
    property alias color: now.color
    property int horizontalAlignment: Text.AlignLeft
    readonly property bool truncated: now.truncated
    readonly property real travel: Style.spacingXL
    implicitWidth: Math.ceil(now.implicitWidth)
    implicitHeight: now.implicitHeight
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    property string _shown: text
    onTextChanged: {
        const old = _shown;
        _shown = text;
        swap.complete();
        if (old === "" || text === "" || !visible || Style.reduceMotion) return;
        before.text = old;
        const d = direction;
        leave.to = -d * travel;
        enter.from = d * travel;
        now.opacity = 0;
        swap.restart();
    }
    LineText {
        id: now
        width: root.width
        text: root._shown
        horizontalAlignment: root.horizontalAlignment
        transform: Translate { id: nowShift }
    }
    LineText {
        id: before
        width: root.width
        visible: opacity > 0
        opacity: 0
        font: now.font
        color: now.color
        horizontalAlignment: root.horizontalAlignment
        transform: Translate { id: beforeShift }
    }
    component Fast: NumberAnimation {
        duration: Style.expressiveDurations.expressiveFastEffects
        easing.type: Easing.BezierSpline
        easing.bezierCurve: Style.expressiveCurves.expressiveFastEffects
    }
    SequentialAnimation {
        id: swap
        ParallelAnimation {
            Fast { target: before; property: "opacity"; from: 1; to: 0 }
            Fast { id: leave; target: beforeShift; property: "x"; from: 0 }
        }
        ParallelAnimation {
            Fast { target: now; property: "opacity"; from: 0; to: 1 }
            Fast { id: enter; target: nowShift; property: "x"; to: 0 }
        }
    }
}
