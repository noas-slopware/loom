import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `bigger_image_dialog`: a transparent dialog sized to min(window width, window height) showing one image, opened
// from the editors' artwork previews (edit_albums.main_image, edit_disc.artwork). Any click closes it.
// Open it with open(imageKey).
Controls.Popup {
    id: root
    property string imageKey: ""
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property real side: overlay ? Math.min(overlay.width, overlay.height) * 0.9 : 0

    function show(key) { imageKey = String(key || ""); open(); }

    parent: overlay
    modal: true
    dim: true
    padding: 0
    width: side
    height: side
    x: overlay ? (overlay.width - side) / 2 : 0
    y: overlay ? (overlay.height - side) / 2 : 0
    closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
    background: Item {}
    contentItem: CoverImage {
        imageKey: root.imageKey
        requestSize: 1200
        radius: Kirigami.Units.cornerRadius
        shadow: true
        TapHandler { onTapped: root.close() }
    }
}
