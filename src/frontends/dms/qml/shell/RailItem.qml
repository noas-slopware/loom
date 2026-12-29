import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// One destination of the rail, after dux-music's DExpandedRail: the icon stays on the narrow rail's centre line while the
// rail widens (`expansion`, 0 to 1), its indicator grows into a pill over the whole row, and the label beside it is
// uncovered by the rail's edge. `labelled`: the narrow rail has room for the label under the icon.
StyledButton {
    id: root
    property string iconName
    property bool active: false
    property bool smart: false
    property real expansion: 1
    property bool labelled: false
    readonly property real plainHeight: Style.buttonHeightM - Style.spacingS
    readonly property real labelledHeight: (plainHeight + Style.navigationIndicatorHeight) / 2 + Style.spacingXS + Math.ceil(underMetrics.height)
    readonly property real iconStart: (Style.navigationRailWidth - Style.iconSize) / 2 - x
    readonly property color tint: active ? Style.onSelectedContainer : Ui.windowText
    function mix(a, b) { return a + (b - a) * expansion; }

    x: mix(0, Style.spacingM)
    width: (parent ? parent.width : Style.navigationRailWidth) - x * 2
    height: mix(labelled ? labelledHeight : plainHeight, plainHeight)
    color: "transparent"
    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.selected: active

    FontMetrics { id: underMetrics; font.family: Style.fontFamily; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium }
    DPressFeedback { control: root; depth: 0 }

    Rectangle {
        id: pill
        x: root.mix((root.width - Style.navigationIndicatorWidth) / 2, 0)
        y: (root.plainHeight - height) / 2
        width: root.mix(Style.navigationIndicatorWidth, root.width)
        height: root.mix(Style.navigationIndicatorHeight, root.plainHeight)
        radius: Style.fullRadius(width, height)
        color: root.active ? Ui.windowSelected : "transparent"
        StateLayer {
            control: root
            stateColor: root.active ? Style.onSelectedContainer : Style.onSurface
            tooltipText: Ui.tooltips && root.expansion === 0 && (!root.labelled || under.truncated) ? root.text : null
            tooltipSide: "right"
        }
        FocusRing { visible: root.visualFocus; radius: Style.fullRadius(width, height) }
    }
    DIcon {
        id: glyph
        x: root.iconStart
        y: (root.plainHeight - height) / 2
        name: root.iconName
        size: Style.iconSize
        filled: root.active
        color: root.tint
    }
    LineText {
        visible: root.expansion > 0
        anchors.left: glyph.right
        anchors.leftMargin: Style.spacingM
        anchors.verticalCenter: pill.verticalCenter
        // Laid out for the wide rail all along, so it neither moves nor elides differently on the way.
        width: Ui.sidebarWidth - Style.spacingM * 2 - Style.spacingL - (Style.navigationRailWidth + Style.iconSize) / 2 - (root.smart ? mark.width : 0)
        text: root.text
        font.weight: Style.fontWeightMedium
        color: root.tint
    }
    DIcon {
        id: mark
        visible: root.smart && root.expansion === 1
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingM
        anchors.verticalCenter: pill.verticalCenter
        name: "auto_awesome"
        size: Style.iconSizeSmall
        color: Ui.windowText
    }
    LineText {
        id: under
        visible: opacity > 0
        opacity: root.labelled && root.expansion === 0 ? 1 : 0
        Behavior on opacity { enabled: !Style.reduceMotion; DAnim { duration: Style.expressiveDurations.expressiveEffects; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }
        x: Style.spacingXS - root.x
        y: (root.plainHeight + Style.navigationIndicatorHeight) / 2 + Style.spacingXS
        width: Style.navigationRailWidth - Style.spacingXS * 2
        horizontalAlignment: Text.AlignHCenter
        text: root.text
        font.pixelSize: Style.fontSizeSmall
        font.weight: Style.fontWeightMedium
        color: Ui.windowText
    }
}
