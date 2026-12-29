import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// The library's list row, with Loom's content in it: set first/last for the group's outer corners. An interactive row takes
// the click, the keys and the row's menu; one that only holds content and its own controls is just the card.
DListRow {
    id: root
    property bool first: false
    property bool last: false
    property bool selected: false
    property color restColor: Style.hostChipSurface
    property bool interactive: true
    default property alias content: inner.data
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
    firstInGroup: first
    lastInGroup: last
    focusPolicy: interactive ? Qt.StrongFocus : Qt.NoFocus
    Keys.onPressed: ev => { if (interactive && (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space)) { root.clicked(); ev.accepted = true; } }

    background: Rectangle {
        id: card
        color: root.selected || root.visualFocus ? Style.selectedContainer : root.restColor
        border.width: Style.layerOutlineWidth
        border.color: Style.outlineMedium
        topLeftRadius: root.first ? Style.groupedListOuterRadius : Style.groupedListInnerRadius
        topRightRadius: topLeftRadius
        bottomLeftRadius: root.last ? Style.groupedListOuterRadius : Style.groupedListInnerRadius
        bottomRightRadius: bottomLeftRadius
    }
    StateLayer {
        id: mouse
        disabled: !root.interactive || !root.enabled
        enabled: root.interactive
        focused: root.visualFocus
        stateColor: root.selected ? Style.onSelectedContainer : Style.onSurface
        topLeftRadius: card.topLeftRadius
        topRightRadius: card.topRightRadius
        bottomLeftRadius: card.bottomLeftRadius
        bottomRightRadius: card.bottomRightRadius
        onClicked: ev => { if (!ctx.consumeClick()) { if (root.selectable && (ev.modifiers & Qt.ControlModifier)) root.selectRequested(); else root.clicked(); } }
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
        anchors.leftMargin: Style.spacingL
        anchors.rightMargin: Style.spacingL
    }
}
