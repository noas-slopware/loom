import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    Behavior on y { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
    Behavior on opacity { NumberAnimation { duration: Style.expressiveDurations.expressiveEffects } }
    color: Ui.paneSurface
    Row {
        anchors.verticalCenter: parent.verticalCenter
        x: Style.spacingXL
        spacing: Style.spacingS
        LineText { visible: root.overline !== ""; text: root.overline.toUpperCase(); font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
        LineText { text: root.title; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium; anchors.verticalCenter: parent.verticalCenter }
    }
    NumberAnimation { id: up; target: root.flick; property: "contentY"; to: 0; duration: Style.expressiveDurations.expressiveDefaultSpatial; easing.type: Easing.OutCubic }
    StateLayer { id: tap; anchors.fill: parent; enabled: root.shown; onClicked: up.start() }
    Accessible.role: Accessible.Button
    Accessible.name: "Scroll to top: " + title
}
