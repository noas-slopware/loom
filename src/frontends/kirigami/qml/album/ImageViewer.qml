import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's black full-window image dialogs on one base:
//   dialog_album_fullscreen (`album_detail.fullscreen_close`): opaque black, the image scaled to fit with a large spinner
//     while it loads, closed by the close circle (or Esc).
//   dialog_disc_cover (`album_cover.close`): the disc's image, tapping it opens the fullscreen one.
// Either an imageKey (a Core art key) or a url (a file of the album's gallery) is shown. Colours come from the
// Complementary colour set, which is dark in the light theme too.
Controls.Popup {
    id: root
    property string imageKey: ""
    property string url: ""
    property bool opensFullscreen: false      // the disc cover: a tap on the image opens the fullscreen dialog
    property string closeLabel: "Close"
    readonly property Item overlay: Controls.Overlay.overlay
    readonly property string imageSource: imageKey !== "" ? Roon.artUrl(imageKey, 1600, "1by1") : url
    signal fullscreenRequested

    parent: overlay
    x: 0
    y: 0
    width: overlay ? overlay.width : 0
    height: overlay ? overlay.height : 0
    modal: true
    dim: false
    padding: 0
    closePolicy: Controls.Popup.CloseOnEscape
    Kirigami.Theme.colorSet: Kirigami.Theme.Complementary
    Kirigami.Theme.inherit: false

    background: Rectangle { color: "black" }   // Roon's black dialogs (#85%atom-black)

    contentItem: Item {
        Image {
            id: img
            anchors.fill: parent
            anchors.margins: Kirigami.Units.gridUnit * 2
            source: root.imageSource
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            mipmap: true
            TapHandler { enabled: root.opensFullscreen; onTapped: root.fullscreenRequested() }
            HoverHandler { cursorShape: root.opensFullscreen ? Qt.PointingHandCursor : Qt.ArrowCursor }
        }
        Controls.BusyIndicator {
            anchors.centerIn: parent
            width: Kirigami.Units.gridUnit * 3
            height: width
            visible: img.status === Image.Loading
            running: visible && root.opened   // stops before the popup leaves the window, see SheetDialog
        }
        Controls.RoundButton {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: Kirigami.Units.largeSpacing
            icon.name: "window-close"
            text: root.closeLabel
            display: Controls.AbstractButton.IconOnly
            onClicked: root.close()
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
}
