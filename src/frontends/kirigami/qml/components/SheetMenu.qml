import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Controls.Menu that opens as a bottom sheet on phone widths (window under 600 px): full width,
// docked to the bottom edge, dimmed behind, scrolling past 70 % of the window. Wide windows get the
// ordinary popup menu at the position given to popup().
Controls.Menu {
    id: root
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property bool sheet: overlay !== null && overlay.width < 600
    modal: sheet
    dim: sheet
    // popup(item, x, y) sets x and y itself, so the sheet position is taken once it is about to show.
    property var touched: []
    // 44 px rows for fingers: pad any entry that is lower than that, once.
    function touchSizes() {
        for (let i = 0; i < count; ++i) {
            const it = itemAt(i);
            if (!it || touched.indexOf(it) >= 0 || it instanceof Controls.MenuSeparator)
                continue;
            touched.push(it);
            const extra = Math.max(0, (Kirigami.Units.gridUnit * 2.5 - it.implicitHeight) / 2);
            it.topPadding += extra;
            it.bottomPadding += extra;
        }
    }
    onAboutToShow: {
        if (!sheet || !parent)
            return;
        touchSizes();
        width = Qt.binding(() => root.overlay.width);
        height = Qt.binding(() => Math.min(root.implicitHeight, root.overlay.height * 0.7));
        x = Qt.binding(() => root.parent ? root.parent.mapFromItem(root.overlay, 0, 0).x : 0);
        y = Qt.binding(() => root.parent ? root.parent.mapFromItem(root.overlay, 0, root.overlay.height - root.height).y : 0);
    }
}
