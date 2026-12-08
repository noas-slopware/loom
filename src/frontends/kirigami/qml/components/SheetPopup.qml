import QtQuick
import QtQuick.Controls as Controls
import LoomKirigami

// Controls.Popup that becomes a bottom sheet on phone widths (window under 600 px): full width,
// docked to the bottom edge, dimmed behind. Wide windows keep the x and y the user of the popup sets.
Controls.Popup {
    id: root
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property bool sheet: overlay !== null && overlay.width < 600
    // Where the window's bottom edge is, in the coordinates of this popup's parent.
    readonly property point sheetPos: (sheet && parent) ? parent.mapFromItem(overlay, 0, overlay.height - height) : Qt.point(0, 0)
    modal: sheet
    dim: sheet
    width: sheet ? overlay.width : implicitWidth
    onAboutToShow: if (sheet) { x = Qt.binding(() => root.sheetPos.x); y = Qt.binding(() => root.sheetPos.y); }
}
