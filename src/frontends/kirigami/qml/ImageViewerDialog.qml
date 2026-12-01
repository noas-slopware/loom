import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's image viewer (dialog_image_viewer, LB-119): a dark 85% overlay over the window, a round close button, previous
// and next arrows with click zones on the left and right edges, and the image fitted to the window.
//   viewer.show(["<url>", ...], index)
Controls.Popup {
    id: root
    property var urls: []
    property int index: 0
    readonly property bool hasMany: urls.length > 1

    function show(list, at) {
        urls = list || [];
        index = Math.max(0, Math.min(urls.length - 1, at || 0));
        open();
    }
    function step(d) { if (urls.length > 0) index = (index + d + urls.length) % urls.length; }

    parent: Controls.Overlay.overlay
    x: 0
    y: 0
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Controls.Popup.CloseOnEscape
    background: Rectangle { color: Qt.rgba(0, 0, 0, 0.85) }
    Keys.onLeftPressed: root.step(-1)
    Keys.onRightPressed: root.step(1)

    contentItem: Item {
        Image {
            id: img
            anchors.fill: parent
            anchors.margins: Kirigami.Units.gridUnit * 3
            fillMode: Image.PreserveAspectFit
            asynchronous: true
            source: root.urls.length > 0 ? root.urls[root.index] : ""
        }
        Kirigami.Icon {
            anchors.centerIn: parent
            visible: img.status !== Image.Ready
            width: Kirigami.Units.iconSizes.huge
            height: width
            source: img.status === Image.Error ? "image-missing" : "image-x-generic"
            color: "white"
            isMask: true
        }
        // The click zones (page_up_zone / page_down_zone) with Roon's white arrows.
        MouseArea {
            visible: root.hasMany
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width * 0.2
            cursorShape: Qt.PointingHandCursor
            onClicked: root.step(-1)
            Kirigami.Icon { anchors.verticalCenter: parent.verticalCenter; x: Kirigami.Units.largeSpacing; width: Kirigami.Units.iconSizes.large; height: width; source: "go-previous"; color: "white"; isMask: true }
        }
        MouseArea {
            visible: root.hasMany
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: parent.width * 0.2
            cursorShape: Qt.PointingHandCursor
            onClicked: root.step(1)
            Kirigami.Icon { anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right; anchors.rightMargin: Kirigami.Units.largeSpacing; width: Kirigami.Units.iconSizes.large; height: width; source: "go-next"; color: "white"; isMask: true }
        }
        Controls.RoundButton {
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: Kirigami.Units.largeSpacing
            icon.name: "window-close-symbolic"
            text: "Close"
            display: Controls.AbstractButton.IconOnly
            onClicked: root.close()
        }
        Controls.Label {
            visible: root.hasMany
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.margins: Kirigami.Units.largeSpacing
            text: (root.index + 1) + " / " + root.urls.length
            color: "white"
        }
    }
}
