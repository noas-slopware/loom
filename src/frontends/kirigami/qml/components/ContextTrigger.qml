import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Right click (mouse) and long press (touch) on whatever this sits in. Put it inside a row or a
// cell: it covers its parent and takes only the right button and a held touch, so a left click or
// a tap still does what the row does. With menuKind and menuOid set it opens that item's menu
// where the pointer is (desktop) or as the phone's bottom drawer; without them it only emits
// requested(x, y). `consumed` is true from a hold or right click until the next press, so the
// row's own click handler can ignore the release that follows a long press.
Item {
    id: root
    property string menuKind
    property string menuOid
    property var menuHint: ({})
    // Where the menu opens (Roon's opener): grid cells and shelves by default; a row says its own in menuHint.context.
    property string menuContext: "grid"
    property bool menuEnabled: true
    property bool consumed: false
    // A gesture that something answers: the menu it opens, or a handler of `requested` (alwaysConsume).
    property bool alwaysConsume: false
    readonly property bool claims: alwaysConsume || (menuEnabled && menuKind !== "" && menuOid !== "")
    signal requested(real x, real y)

    anchors.fill: parent

    function fire(x, y) {
        if (!root.claims)
            return;                      // nothing to open here: the press stays an ordinary click
        root.consumed = true;
        // One gesture, one menu: a press that reaches two overlapping handlers must not ask twice.
        const now = Date.now();
        if (now - Router.lastFire < 400)
            return;
        Router.lastFire = now;
        root.requested(x, y);
        if (root.menuEnabled && root.menuKind !== "" && root.menuOid !== "" && Router.window)
            Router.window.openContextMenuAt(root.menuKind, root.menuOid, Object.assign({ context: root.menuContext }, root.menuHint), root.parent, x, y);
    }
    // For screenshot hooks: the same path a right click takes, in the middle of the parent.
    function fireCentre() { fire(root.width / 2, root.height / 2); }

    TapHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        acceptedButtons: Qt.RightButton
        onTapped: (point, button) => root.fire(point.position.x, point.position.y)
    }
    TapHandler {
        acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
        longPressThreshold: 0.6
        onPressedChanged: if (pressed) root.consumed = false
        onLongPressed: root.fire(point.position.x, point.position.y)
    }
}
