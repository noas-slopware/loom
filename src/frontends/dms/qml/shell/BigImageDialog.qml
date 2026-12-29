import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's bigger_image_dialog: a transparent dialog the size of the window's shorter side showing one image, opened from the
// editors' artwork previews (edit_albums.main_image, edit_disc.artwork). A click, Esc or the close button dismisses it.
Popup {
    id: root
    property string imageKey: ""
    function show(key) { imageKey = key || ""; if (imageKey !== "") open(); }
    parent: Overlay.overlay
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.round((parent.height - height) / 2) : 0
    modal: true
    dim: true
    padding: 0
    readonly property real side: parent ? Math.min(parent.width, parent.height) - (Style.spacingXL + Style.spacingS) * 2 : 480
    width: side
    height: side
    background: Item {}
    Overlay.modal: Rectangle { color: Style.withAlpha("#000000", 0.6) }
    contentItem: Item {
        CoverArt { anchors.fill: parent; radius: Style.cornerRadiusL; imageKey: root.imageKey; requestSize: 1200 }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.close() }
        LoomIconButton { anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Style.spacingM; iconName: "close"; variant: "tonal"; tooltipText: "Close"; onClicked: root.close() }
    }
}
