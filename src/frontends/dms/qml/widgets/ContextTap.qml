import QtQuick
import Loom

// Right-click and touch long-press, for any row or cell that has a menu. It is a sibling layer
// of pointer handlers, so a left click goes on to the item's own MouseArea untouched. A long
// press on a touch screen also sets `longFired`, which the item's click handler checks with
// consumeClick() so the finger lifting does not also count as a click. requested(x, y) is in
// the parent's coordinates (the pointer's place, where the menu goes).
Item {
    id: root
    signal requested(real x, real y)
    property bool longFired: false
    function consumeClick() {
        if (!longFired)
            return false;
        longFired = false;
        return true;
    }
    anchors.fill: parent
    z: 1000
    TapHandler {
        acceptedButtons: Qt.RightButton
        gesturePolicy: TapHandler.WithinBounds
        onTapped: (point, button) => root.requested(point.position.x, point.position.y)
    }
    TapHandler {
        acceptedDevices: Ui.touchHook ? PointerDevice.TouchScreen | PointerDevice.Mouse : PointerDevice.TouchScreen
        acceptedButtons: Qt.LeftButton
        longPressThreshold: 0.55
        gesturePolicy: TapHandler.WithinBounds
        onPressedChanged: if (pressed) root.longFired = false
        onLongPressed: { root.longFired = true; root.requested(point.position.x, point.position.y); }
    }
}
