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
    property string localPath: ""     // a picked file the editor has not saved yet (the editors' previews)
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property real side: overlay ? Math.min(overlay.width, overlay.height) * 0.9 : 0

    function show(key, path) { imageKey = String(key || ""); localPath = String(path || ""); open(); }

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
    contentItem: Item {
        CoverImage {
            anchors.fill: parent
            visible: root.localPath === ""
            imageKey: root.imageKey
            requestSize: 1200
            radius: Kirigami.Units.cornerRadius
            shadow: true
        }
        Image {
            anchors.fill: parent
            visible: root.localPath !== ""
            source: root.localPath !== "" ? "file://" + root.localPath : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }
        TapHandler { onTapped: root.close() }
    }
}
