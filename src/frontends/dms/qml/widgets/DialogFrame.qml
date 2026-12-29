import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Common
import Loom

// A dialog with a layout of its own: the middle of the window, as wide as dialogWidth where there is room.
LoomPopup {
    property real dialogWidth: 440
    dialog: true
    parent: Overlay.overlay
    // The middle, in whole pixels: on half a pixel the text blurs.
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    width: Math.min(dialogWidth, parent ? parent.width - Style.spacingXL * 2 : dialogWidth)
    padding: Style.spacingL
}
