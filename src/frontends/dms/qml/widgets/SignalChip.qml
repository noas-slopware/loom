import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The signal path quality as an M3 assist chip: Roon's light (SignalDot, coloured by the path's
// quality) and its label ("Lossless", "Enhanced", ...). Click opens the stage chain; the
// tooltip is Roon's. `dotOnly` is the compact form (a 40 px tap target round the light); `line`
// stands in a line of small text (`dotOnly` leaves the light alone there), `badge` among
// Now Playing's format labels.
Item {
    id: root
    property var sp: ({})
    property bool dotOnly: false
    property bool line: false
    property bool badge: false
    property color ink: live ? Style.onSurface : Style.onSurfaceVariant
    signal clicked

    readonly property bool live: !!sp.clickable
    readonly property string tone: sp.tone || "off"
    readonly property string caption: sp.label || (tone === "off" ? "" : "Signal path")
    implicitWidth: chip.width
    implicitHeight: chip.height
    width: implicitWidth
    height: implicitHeight
    Accessible.role: Accessible.Button
    Accessible.name: "Signal path" + (sp.label ? ": " + sp.label : "")

    Rectangle {
        id: chip
        width: root.line ? dot.width + (label.visible ? Style.spacingXS + label.implicitWidth : 0)
             : root.dotOnly ? 40 : dot.x + dot.width + (label.visible ? Style.spacingXS + label.implicitWidth : 0) + Style.spacingM
        height: root.line ? Math.max(dot.height, label.implicitHeight) : root.badge ? 24 : root.dotOnly ? 40 : 32
        radius: root.badge ? Style.cornerRadiusS : height / 2
        color: root.badge ? Style.withAlpha(Style.secondaryContainer, 0.85) : "transparent"
        border.width: root.dotOnly || root.line || root.badge ? 0 : 1
        border.color: root.live ? Style.outlineVariant : Style.withAlpha(Style.outlineVariant, 0.5)
        SignalDot {
            id: dot
            x: root.line ? 0 : root.dotOnly ? (parent.width - width) / 2 : Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            tone: root.tone
            size: root.line ? 14 : root.badge ? 16 : 20
        }
        LineText {
            id: label
            visible: !root.dotOnly && root.caption !== ""
            anchors.left: dot.right
            anchors.leftMargin: Style.spacingXS
            anchors.verticalCenter: parent.verticalCenter
            text: root.caption
            font.pixelSize: Style.fontSizeSmall
            font.weight: Style.fontWeightMedium
            color: root.badge ? Style.onSecondaryContainer : root.ink
        }
    }
    StateLayer {
        id: mouse
        disabled: !root.live
        cornerRadius: root.line ? height / 2 : chip.radius
        anchors.fill: parent
        // In a line of text the light is small: the target reaches past it.
        anchors.margins: root.line ? -Style.spacingS : 0
        // The tooltip goes with the click: what opens says the same and more.
        property bool answered: false
        onContainsMouseChanged: if (!containsMouse) answered = false
        onClicked: if (root.live) { answered = true; root.clicked(); }
    }
    Loader {
        active: !!root.sp.tooltip && mouse.containsMouse && !mouse.pressed && !mouse.answered
        sourceComponent: Item { LoomTooltip { target: root; text: root.sp.tooltip } }
    }
}
