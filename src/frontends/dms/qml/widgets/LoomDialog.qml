import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The library's DDialog in Loom's window: a heading, the body as children, the buttons in `buttons`. A body taller than the
// window scrolls; the buttons stay put.
DialogFrame {
    id: root
    property string heading
    property alias supportingText: dialog.supportingText
    property alias bodySpacing: dialog.contentSpacing
    default property alias body: dialog.content
    property alias buttons: dialog.actions
    property alias headerActions: dialog.headerActions
    // The library's scroller around the body.
    function view() {
        let v = dialog.contentItem;
        while (v && !(v instanceof Flickable))
            v = v.parent;
        return v;
    }
    function scrollTo(item) {
        const v = view();
        v.contentY = Math.max(0, Math.min(v.contentHeight - v.height, item.mapToItem(v.contentItem, 0, 0).y - Style.spacingS));
    }
    // Screenshot hook: the body scrolled to its end, and kept there while the body fills in.
    function scrollToEnd() { const v = view(); v.contentY = Qt.binding(() => Math.max(0, v.contentHeight - v.height)); }

    height: Math.min(implicitHeight, parent ? parent.height - Style.spacingL * 2 : implicitHeight)
    contentItem: DDialog {
        id: dialog
        padding: 0                      // the popup's own, so availableWidth is the body's width
        title: root.heading
        popout: root.heading === ""     // no heading, no header
        closeEnabled: false             // Escape is the popup's
        acceptEnabled: false
        actionSpacing: Style.spacingL
    }
}
