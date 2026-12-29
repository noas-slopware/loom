import QtQuick
import Loom
import qs.DCommon.Common

// A cover of a page: the app's own cover art (and its fallback), counted in the page's `pending` while it loads. In the story a
// pointer resting on it says what it is.
Item {
    id: root
    property var k
    property var album: ({})
    property real size: 100
    property bool circle: false
    property bool dim: false
    property bool named: false   // its names are written beside it already
    readonly property string about: album.title ? Ui.titleBy(album.title, album.artist) : ""
    width: size
    height: size
    Accessible.role: Accessible.Graphic
    Accessible.name: about
    // A tilted one goes through a layer with a clear rim: a picture's own edge would come out jagged.
    Item {
        anchors.fill: parent
        anchors.margins: root.rotation ? -2 : 0
        layer.enabled: root.rotation !== 0
        layer.smooth: true
        CoverArt {
            anchors.fill: parent
            anchors.margins: root.rotation ? 2 : 0
            imageKey: root.album.image || ""
            requestSize: root.size > 520 ? 1000 : root.size > 260 ? 600 : 300
            radius: Math.min(root.size * 0.09, Style.cornerRadiusL * root.k.u)
            circle: root.circle
            fade: !root.k.card && !Style.reduceMotion
            opacity: root.dim ? 0.38 : 1
            onLoadingChanged: root.k.pending += loading ? 1 : -1
            Component.onDestruction: if (loading) root.k.pending -= 1
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: !root.k.card && !root.named && root.about !== ""
        hoverEnabled: enabled
        acceptedButtons: Qt.NoButton
    }
    Loader { active: mouse.enabled && mouse.containsMouse; sourceComponent: Item { LoomTooltip { target: root; text: root.about } } }
}
