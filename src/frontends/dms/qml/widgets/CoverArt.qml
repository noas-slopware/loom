import QtQuick
import QtQuick.Effects
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Album/artist art from the Core, rounded, fading in once loaded.
Item {
    id: root
    property string imageKey
    property int requestSize: 300
    property string aspect: "1by1"   // "16by7" for artist banners
    property real radius: Style.cornerRadiusM
    property bool circle: false
    property string placeholderIcon: "album"
    // Shown instead of the icon when there's no picture (Roon draws artists' initials).
    property string placeholderText: ""
    // The picture has loaded (DIconButton shows its icon until then).
    readonly property bool ready: img.status === Image.Ready
    readonly property bool loading: img.status === Image.Loading
    property bool fade: true

    Rectangle {
        id: placeholder
        anchors.fill: parent
        radius: root.circle ? width / 2 : root.radius
        color: Ui.artSurface
        DIcon {
            anchors.centerIn: parent
            name: root.placeholderIcon
            size: parent.width < 96 ? Math.round(parent.width * 0.55) : Math.min(48, parent.width / 3)
            color: Style.withAlpha(Style.onSurfaceVariant, 0.5)
            visible: img.status !== Image.Ready && root.placeholderText === ""
        }
        LineText {
            anchors.centerIn: parent
            visible: img.status !== Image.Ready && root.placeholderText !== ""
            text: root.placeholderText
            font.family: Ui.displayFamily(text)
            font.weight: Ui.displayWeight(text)
            font.pixelSize: parent.width * 0.32
            renderType: Text.QtRendering
            color: Style.onSurfaceVariant
        }
    }
    Image {
        id: img
        anchors.fill: parent
        // The picture loads only while the art has an area to draw it in. The effect below keeps its source in the scene
        // graph even when the art is hidden with no size (the top bar avatar while the rail shows the profile button):
        // a zero-size Image still makes the picture's texture in Qt's shared atlas but cannot draw it, so Qt uploads it
        // there and drops its pixels, and the next item showing the same picture with mipmaps (the profile menu's
        // avatar) has to copy it out of the atlas without pixels and cannot build its mipmaps ("QSGPlainTexture: Mipmap
        // settings changed without having image data available").
        source: {
            Roon.artBase;   // artUrl() builds on it: a cover shown before the daemon answered, or across its restart, asks again
            if (!(root.width > 0 && root.height > 0)) return "";
            return root.imageKey.startsWith("data:") ? root.imageKey : Ui.imageSource(Roon.artUrl(root.imageKey, root.requestSize, root.aspect));
        }
        sourceSize: Qt.size(root.requestSize, root.requestSize)
        fillMode: Image.PreserveAspectCrop
        smooth: true
        mipmap: true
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
        Behavior on opacity { enabled: root.fade; NumberAnimation { duration: Style.expressiveDurations.expressiveSlowEffects } }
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
