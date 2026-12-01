import QtQuick
import Loom

// Roon's pinned title bar on the detail pages: once the page's header has scrolled away, its name slides in
// at the top of the page (small caps `overline` first, as the mix page's "Daily Mix"); a tap smooth-scrolls
// back to the top. Put it inside the page's Flickable with `flick` set: it parents itself to the Flickable,
// outside the scrolling content.
Rectangle {
    id: root
    property Flickable flick
    property string title
    property string overline: ""
    property real threshold: 240
    readonly property bool shown: !!flick && flick.contentY > threshold && title !== ""
    parent: flick
    z: 50
    width: flick ? flick.width : 0
    height: 48
    y: shown ? 0 : -height
    opacity: shown ? 1 : 0
    Behavior on y { NumberAnimation { duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects } }
    Behavior on opacity { NumberAnimation { duration: Ui.defaultEffects } }
    color: Theme.surfaceContainer
    Row {
        anchors.verticalCenter: parent.verticalCenter
        x: Ui.spacingXL
        spacing: Ui.spacingS
        StyledText { visible: root.overline !== ""; text: root.overline.toUpperCase(); font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter }
        StyledText { text: root.title; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
    }
    StateLayer { hovered: tap.containsMouse; pressed: tap.pressed }
    NumberAnimation { id: up; target: root.flick; property: "contentY"; to: 0; duration: Ui.defaultSpatial; easing.type: Easing.OutCubic }
    MouseArea { id: tap; anchors.fill: parent; enabled: root.shown; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: up.start() }
    Accessible.role: Accessible.Button
    Accessible.name: "Scroll to top: " + title
}
