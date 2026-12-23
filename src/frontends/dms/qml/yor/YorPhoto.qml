import QtQuick
import QtQuick.Effects
import Loom

// A person's picture cut to a scalloped shape, with their initials while there is none.
Item {
    id: root
    property var k
    property string image
    property string name
    property real size: 200
    property int lobes: 12
    width: size
    height: size
    Accessible.role: Accessible.Graphic
    Accessible.name: name
    YorShape { anchors.fill: parent; lobes: root.lobes; color: root.k.c.accent; visible: img.status !== Image.Ready }
    Text {
        id: initials
        anchors.centerIn: parent
        visible: img.status !== Image.Ready
        text: Ui.initials(root.name)
        font.family: Ui.displayFamily(text)
        font.weight: Ui.displayWeight(text)
        font.pixelSize: Math.max(1, root.size * 0.36)
        renderType: Text.QtRendering
        color: root.k.c.onAccent
    }
    Image {
        id: img
        anchors.fill: parent
        source: root.image.startsWith("data:") ? root.image : Ui.imageSource(Roon.artUrl(root.image, root.size > 300 ? 1000 : 600))
        sourceSize: Qt.size(1000, 1000)
        fillMode: Image.PreserveAspectCrop
        mipmap: true
        asynchronous: true
        visible: false
        readonly property bool busy: status === Image.Loading
        onBusyChanged: root.k.pending += busy ? 1 : -1
        Component.onDestruction: if (busy) root.k.pending -= 1
    }
    MultiEffect {
        anchors.fill: parent
        visible: img.status === Image.Ready
        source: img
        maskEnabled: true
        maskSource: mask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1.0
    }
    Item {
        id: mask
        anchors.fill: parent
        layer.enabled: true
        layer.smooth: true
        visible: false
        YorShape { anchors.fill: parent; lobes: root.lobes; color: "black" }
    }
}
