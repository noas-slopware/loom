import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets
import Loom

// One chip in the library's look (its DFilterChips only comes as a whole row): an icon, a dropdown arrow or a ✕ that takes
// the chip away, each where the caller asks for it.
StyledButton {
    id: root
    property string iconName
    property bool selected: false
    property bool removable: false
    property string trailingIconName
    signal removed
    readonly property color contentColor: !enabled ? Style.onSurface_38 : selected ? Style.onSecondaryContainer : Style.onSurfaceVariant

    implicitHeight: Style.buttonHeightXS
    implicitWidth: row.implicitWidth + (text ? Style.spacingM * 2 : Style.spacingS * 2)
    radius: Style.cornerRadiusS
    color: selected ? (enabled ? Style.secondaryContainer : Style.onSurface_12) : "transparent"
    border.width: selected ? 0 : Style.outlineWidth
    border.color: enabled ? Style.outlineVariant : Style.onSurface_38
    Accessible.name: text
    Behavior on color { DColorAnim { duration: Style.expressiveDurations.expressiveEffects; easing.bezierCurve: Style.expressiveCurves.expressiveEffects } }

    TouchArea { button: root }
    FocusRing { visible: root.visualFocus }
    StateLayer { control: root; disabled: !root.enabled; stateColor: root.contentColor }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: Style.spacingS
        DIcon { visible: name !== ""; name: root.iconName; size: Style.chipIconSize; filled: root.selected; color: root.contentColor; anchors.verticalCenter: parent.verticalCenter }
        LineText { visible: text !== ""; text: root.text; font.weight: Style.fontWeightMedium; color: root.contentColor; anchors.verticalCenter: parent.verticalCenter }
        DIcon { visible: name !== ""; name: root.trailingIconName; size: Style.chipIconSize; color: root.contentColor; anchors.verticalCenter: parent.verticalCenter }
        DIcon {
            visible: root.removable
            name: "close"
            size: Style.chipIconSize
            color: root.contentColor
            anchors.verticalCenter: parent.verticalCenter
            MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: root.removed() }
        }
    }
}
