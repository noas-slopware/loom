import QtQuick
import Loom

// M3 Expressive segmented list item: its own container, 2 px from its neighbours,
// corners 4 at rest (16 on the group's outer edge), 12 hovered, 16 pressed or selected.
// Put children in it; set first/last for the group's outer corners.
Rectangle {
    id: root
    property bool first: false
    property bool last: false
    property bool selected: false
    property color restColor: Theme.surfaceContainerLow
    // false: a row that only holds content and its own controls (settings rows with a
    // button group, a status chip...). No state layer, no pointing hand, no click.
    property bool interactive: true
    default property alias content: inner.data
    readonly property bool hovered: interactive && mouse.containsMouse
    signal clicked
    signal doubleClicked

    // Shape changes only on press and selection; hover is the state layer alone (no shape motion).
    readonly property real _state: selected || (interactive && mouse.pressed) ? Theme.radius("l") : Theme.radius("xs")
    readonly property real _outer: Theme.radius("l")

    implicitHeight: 56
    color: selected ? Theme.secondaryContainer : restColor
    topLeftRadius: first ? Math.max(_outer, _state) : _state
    topRightRadius: topLeftRadius
    bottomLeftRadius: last ? Math.max(_outer, _state) : _state
    bottomRightRadius: bottomLeftRadius
    Behavior on topLeftRadius { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
    Behavior on bottomLeftRadius { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }

    Rectangle {
        anchors.fill: parent
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomLeftRadius: root.bottomLeftRadius
        bottomRightRadius: root.bottomRightRadius
        color: root.selected ? Theme.onSecondaryContainer : Theme.onSurface
        opacity: mouse.pressed ? Ui.pressOpacity : mouse.containsMouse ? Ui.hoverOpacity : 0
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.interactive
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
        onDoubleClicked: root.doubleClicked()
    }
    Item {
        id: inner
        anchors.fill: parent
        anchors.leftMargin: Ui.spacingL
        anchors.rightMargin: Ui.spacingL
    }
}
