import QtQuick
import Loom

// For a ListView or GridView whose header holds a search field: while the focus is in the header, no row is current.
// A view gives its current row the focus whenever its rows reload, so a row the arrow keys had made current took the
// focus from the field after one letter. (currentIndex: -1 on the view covers the rows that come in on their own.)
QtObject {
    required property Item view
    readonly property Item focusItem: view ? view.Window.activeFocusItem : null
    onFocusItemChanged: {
        const head = view ? view.headerItem : null;
        for (let p = focusItem; head && p && p !== view; p = p.parent) {
            if (p === head) {
                view.currentIndex = -1;
                return;
            }
        }
    }
}
