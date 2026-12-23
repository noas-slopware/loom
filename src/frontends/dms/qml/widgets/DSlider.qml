import QtQuick
import Loom

// Slider with DMS's DSlider geometry (Style.qml slider* tokens), which follows
// M3 Expressive except for the handle height (DMS 28, M3E 44):
// track 16, outer corner 8 (scaled by the shell's radius strength), inner corner 2,
// handle 4 wide (2 while pressed), 6 gap on each side, optional stop dot at the end.
Item {
    id: root
    property real from: 0
    property real to: 100
    property real value: 0
    property real trackHeight: 16
    property real handleHeight: 28
    property bool showStop: true
    property bool live: true
    property bool keepDrag: false   // on a page that is swiped sideways: a drag that starts here stays here
    property color accent: Theme.primary
    property color track: Theme.secondaryContainer
    readonly property bool dragging: mouse.pressed
    property real _dragValue: value
    readonly property real shownValue: dragging ? _dragValue : value
    readonly property real ratio: to > from ? Math.max(0, Math.min(1, (shownValue - from) / (to - from))) : 0
    signal moved(real value)
    signal released(real value)

    implicitHeight: Math.max(handleHeight, 32)
    implicitWidth: 200
    Accessible.role: Accessible.Slider

    property real handleWidth: dragging ? 2 : 4
    readonly property real gap: 6
    readonly property real outerRadius: Math.min(trackHeight / 2, Theme.radius("s"))
    readonly property real handleX: ratio * (width - 4) + (4 - handleWidth) / 2

    Behavior on handleWidth { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }

    Rectangle {
        // active track
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, root.handleX - root.gap)
        height: root.trackHeight
        topLeftRadius: root.outerRadius
        bottomLeftRadius: root.outerRadius
        topRightRadius: 2
        bottomRightRadius: 2
        color: root.enabled ? root.accent : Theme.withAlpha(Theme.onSurface, 0.38)
        visible: width > 0
    }
    Rectangle {
        // inactive track
        anchors.verticalCenter: parent.verticalCenter
        x: root.handleX + root.handleWidth + root.gap
        width: Math.max(0, root.width - x)
        height: root.trackHeight
        topLeftRadius: 2
        bottomLeftRadius: 2
        topRightRadius: root.outerRadius
        bottomRightRadius: root.outerRadius
        color: root.track
        visible: width > 0

        Rectangle {
            // stop indicator: 4 px dot, inset so it sits in the rounded end
            visible: root.showStop && parent.width > 4 + 12
            width: 4
            height: 4
            radius: 2
            anchors.verticalCenter: parent.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: (root.trackHeight - 4) / 2
            color: root.accent
        }
    }
    Rectangle {
        // handle
        x: root.handleX
        anchors.verticalCenter: parent.verticalCenter
        width: root.handleWidth
        height: root.handleHeight
        radius: width / 2
        color: root.enabled ? root.accent : Theme.withAlpha(Theme.onSurface, 0.38)
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.margins: -6
        hoverEnabled: true
        preventStealing: root.keepDrag
        cursorShape: Qt.PointingHandCursor
        function valueAt(x) {
            const r = Math.max(0, Math.min(1, (x - 6 - 2) / (root.width - 4)));
            return root.from + r * (root.to - root.from);
        }
        onPressed: e => {
            root._dragValue = valueAt(e.x);
            if (root.live) root.moved(root._dragValue);
        }
        onPositionChanged: e => {
            if (!pressed) return;
            root._dragValue = valueAt(e.x);
            if (root.live) root.moved(root._dragValue);
        }
        onReleased: root.released(root._dragValue)
        onWheel: w => {
            const step = (root.to - root.from) / 50;
            const v = Math.max(root.from, Math.min(root.to, root.value + (w.angleDelta.y > 0 ? step : -step)));
            root.moved(v);
            root.released(v);
        }
    }
}
