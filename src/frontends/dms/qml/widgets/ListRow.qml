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
    // Right-click / touch long-press asks for the row's menu at the pointer: contextRequested
    // for a page that handles it, or menuKind + menuOid (+ menuHint) for the shared item menu.
    property string menuKind
    property string menuOid
    property var menuHint: ({})
    signal contextRequested(real x, real y)
    // For a page that already opens its ⋯ menu from an anchor item: a 1 px anchor placed where
    // the pointer is, which the item menu reads as "open at this point" (objectName "pointer").
    function pointerAt(x, y) {
        ptrAnchor.x = x;
        ptrAnchor.y = y;
        return ptrAnchor;
    }
    signal clicked
    // Ctrl+click (desktop) starts a selection with this row, where the page lets rows be selected.
    property bool selectable: false
    signal selectRequested
    signal doubleClicked
    // Keyboard: an interactive row takes Tab, Enter and Space press it.
    activeFocusOnTab: interactive
    Keys.onPressed: ev => { if (interactive && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.clicked(); ev.accepted = true; } }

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
        opacity: mouse.pressed ? Ui.pressOpacity : root.activeFocus ? Ui.focusOpacity : mouse.containsMouse ? Ui.hoverOpacity : 0
        Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.interactive
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => { if (!ctx.consumeClick()) { if (root.selectable && (mouse.modifiers & Qt.ControlModifier)) root.selectRequested(); else root.clicked(); } }
        onDoubleClicked: root.doubleClicked()
    }
    ContextTap {
        id: ctx
        onRequested: (x, y) => {
            root.contextRequested(x, y);
            if (root.menuKind !== "")
                Ui.contextMenu(root.menuKind, root.menuOid, root, x, y, root.menuHint);
        }
    }
    Item { id: ptrAnchor; objectName: "pointer"; width: 1; height: 1 }
    Item {
        id: inner
        anchors.fill: parent
        anchors.leftMargin: Ui.spacingL
        anchors.rightMargin: Ui.spacingL
    }
}
