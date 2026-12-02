import QtQuick
import QtQuick.Effects
import Loom

// Album/artist art from the Core, rounded, fading in once loaded.
Item {
    id: root
    property string imageKey
    property int requestSize: 300
    property string aspect: "1by1"   // "16by7" for artist banners
    property real radius: Theme.radius("m")
    property bool circle: false
    property string placeholderIcon: "album"
    // Shown instead of the icon when there's no picture (Roon draws artists' initials).
    property string placeholderText: ""

    Rectangle {
        id: placeholder
        anchors.fill: parent
        radius: root.circle ? width / 2 : root.radius
        color: Theme.surfaceContainerHigh
        DIcon {
            anchors.centerIn: parent
            name: root.placeholderIcon
            size: parent.width < 96 ? Math.round(parent.width * 0.55) : Math.min(48, parent.width / 3)
            color: Theme.withAlpha(Theme.onSurfaceVariant, 0.5)
            visible: img.status !== Image.Ready && root.placeholderText === ""
        }
        StyledText {
            anchors.centerIn: parent
            visible: img.status !== Image.Ready && root.placeholderText !== ""
            text: root.placeholderText
            font.family: Ui.displayFamily(text)
            font.weight: Ui.displayWeight(text)
            font.pixelSize: parent.width * 0.32
            renderType: Text.QtRendering
            color: Theme.onSurfaceVariant
        }
    }
    Image {
        id: img
        anchors.fill: parent
        source: Ui.imageSource(Roon.artUrl(root.imageKey, root.requestSize, root.aspect))
        sourceSize: Qt.size(root.requestSize, root.requestSize)
        fillMode: Image.PreserveAspectCrop
        smooth: true
        // Mipmaps for the large art only. Qt keeps small textures (up to 256 px) in its shared atlas, which has no
        // mipmaps: asking for them copies the texture out of the atlas, and when two items show the same small image
        // (the profile avatar in the top bar and the profile menu) the copy has already dropped its pixels
        // ("QSGPlainTexture: Mipmap settings changed without having image data available"). Small art is drawn at
        // about half its requested size, where plain linear filtering is enough.
        mipmap: root.requestSize > 256
        asynchronous: true
        cache: true
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        source: img
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
        opacity: img.status === Image.Ready ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Ui.longDuration } }
    }
    Item {
        id: mask
        anchors.fill: parent
        layer.enabled: true
        layer.smooth: true
        visible: false
        Rectangle {
            anchors.fill: parent
            radius: root.circle ? width / 2 : root.radius
            color: "black"
        }
    }
}
