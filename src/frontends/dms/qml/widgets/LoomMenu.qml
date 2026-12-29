import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// The library's DMenu in Loom's window: rows are DMenuItem and DMenuDivider. ActionMenu fills it from a list.
DMenu {
    id: root

    // Compact windows (under 600 dp): a bottom sheet over a scrim instead of a popover at its button.
    readonly property bool sheet: Ui.compact && !!Overlay.overlay
    property bool placesItself: false   // a menu with its own x and y bindings
    function placeSheet() {
        if (!sheet || !parent || placesItself)
            return;
        const corner = parent.mapFromItem(Overlay.overlay, 0, Overlay.overlay.height - height);
        x = corner.x;
        y = corner.y;
    }
    onHeightChanged: if (visible) placeSheet()
    margins: sheet ? 0 : Style.spacingS
    Binding on width {
        when: root.sheet
        value: root.sheet ? root.Overlay.overlay.width : 0
    }
    Overlay.modal: Scrim {
        color: root.sheet ? Style.withAlpha(Style.backdropColor, Style.scrimAlpha) : "transparent"
        HoverHandler { blocking: true }
    }

    // The window keeps the open popups for its --press test hook.
    readonly property var hostWindow: contentItem ? contentItem.Window.window : null
    onAboutToShow: {
        Qt.callLater(placeSheet);
        if (hostWindow && hostWindow.popupOpened) hostWindow.popupOpened(root);
    }
    onClosed: if (hostWindow && hostWindow.popupClosed) hostWindow.popupClosed(root)

    // Tab goes from control to control (a popup of its own accord always lands on the first one); the arrows go on with
    // the library's highlight from the row Tab reached.
    readonly property Item menuKeys: Item {
        Keys.onPressed: event => {
            const focused = root.hostWindow ? root.hostWindow.activeFocusItem : null;
            if (!focused)
                return;
            switch (event.key) {
            case Qt.Key_Tab:
            case Qt.Key_Backtab:
                const forward = event.key === Qt.Key_Tab;
                ((root.highlightedItem ?? focused).nextItemInFocusChain(forward) ?? focused).forceActiveFocus(Qt.TabFocusReason);
                root.highlight(null);
                event.accepted = true;
                return;
            case Qt.Key_Up:
            case Qt.Key_Down:
                if (focused === root.contentItem)
                    return;
                root.contentItem.forceActiveFocus();
                if (focused instanceof DMenuItem)
                    root.highlight(focused);
                return;
            }
        }
    }
    Component.onCompleted: contentItem.Keys.forwardTo = [menuKeys]
}
