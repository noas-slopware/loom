import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// Everything that opens over the window and isn't a menu, on the library's surface, scrim and motion.
// A panel opens at its button, or as a bottom sheet on a compact window (under 600 dp; `sheet: false` for a tip that stays at its button); `dialog: true` sits in the middle.
Popup {
    id: root
    property bool dialog: false
    property bool sheet: !dialog && Ui.compact && !!Overlay.overlay
    property bool placesItself: false   // a panel with its own x and y
    property color surfaceColor: dialog ? Style.hostSurface : Style.cardSurface
    property real surfaceRadius: dialog || sheet ? Style.cornerRadiusXL : Style.cornerRadiusL

    property real rightRadius: surfaceRadius   // 0 for a side sheet: its right edge is the window's

    function placeSheet() {
        if (!sheet || !parent || placesItself)
            return;
        const corner = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = corner.x;
        y = corner.y;
    }
    onHeightChanged: if (visible) placeSheet()
    Binding on width {
        when: root.sheet
        value: root.sheet ? root.Overlay.overlay.width : 0
    }
    margins: dialog || sheet ? 0 : Style.spacingS
    focus: true
    modal: dialog || sheet
    dim: modal
    Overlay.modal: Scrim {}

    // The window keeps the open popups for its --press test hook.
    readonly property var hostWindow: contentItem ? contentItem.Window.window : null
    onAboutToShow: {
        Qt.callLater(placeSheet);
        contentItem.Keys.forwardTo = [tabKeys];
        if (hostWindow && hostWindow.popupOpened) hostWindow.popupOpened(root);
    }
    onClosed: if (hostWindow && hostWindow.popupClosed) hostWindow.popupClosed(root)
    // Tab goes from control to control (a popup of its own accord always lands on the first one).
    readonly property Item tabKeys: Item {
        function move(forward) {
            const focused = root.hostWindow ? root.hostWindow.activeFocusItem : null;
            const next = focused ? focused.nextItemInFocusChain(forward) : null;
            if (next)
                next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason);
        }
        Keys.onTabPressed: move(true)
        Keys.onBacktabPressed: move(false)
    }

    background: ElevationShadow {
        level: root.dialog ? Style.elevationLevel3 : Style.elevationLevel2
        targetRadius: root.surfaceRadius
        topRightRadius: root.rightRadius
        bottomRightRadius: root.sheet ? 0 : root.rightRadius
        bottomLeftRadius: root.sheet ? 0 : root.surfaceRadius
        targetColor: root.surfaceColor
        borderWidth: Style.layerOutlineWidth
        borderColor: Style.outlineMedium
        shadowEnabled: Style.elevationEnabled
    }
    enter: Transition {
        enabled: !Style.reduceMotion
        DAnim { property: "opacity"; from: 0; to: 1; duration: Style.expressiveDurations.expressiveEffects; easing.bezierCurve: Style.expressiveCurves.expressiveEffects }
        DAnim { property: "scale"; from: root.sheet ? 1 : Style.popupEnterScale; to: 1; duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.bezierCurve: Style.expressiveCurves.expressiveDefaultSpatial }
    }
    exit: Transition {
        enabled: !Style.reduceMotion
        DAnim { property: "opacity"; from: 1; to: 0; duration: Style.expressiveDurations.expressiveFastEffects; easing.bezierCurve: Style.expressiveCurves.expressiveFastEffects }
    }
}
