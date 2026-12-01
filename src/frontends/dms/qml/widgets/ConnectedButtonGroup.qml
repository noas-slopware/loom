import QtQuick
import Loom

// M3 Expressive connected button group (S): buttons 2 px apart, outer corners
// full, inner corners 8 (4 while pressed), the selected button becomes a full pill.
// Replaces segmented buttons. options: [{ text, icon, value, name }] (name: accessible name
// for an icon-only segment).
Row {
    id: root
    property var options: []
    property var value
    property real buttonHeight: Ui.buttonHeightS
    // "all": every button shows its text; "selected": only the selected one (the rest icon-only);
    // "none": icons only. Narrow places pick the first that fits instead of collapsing to a menu.
    property string labelMode: "all"
    signal selected(var value)

    spacing: 2

    Repeater {
        model: root.options
        delegate: Rectangle {
            id: seg
            required property var modelData
            required property int index
            readonly property bool isFirst: index === 0
            readonly property bool isLast: index === root.options.length - 1
            readonly property bool isSelected: root.value === modelData.value
            readonly property real full: height / 2
            readonly property real inner: isSelected ? full : mouse.pressed ? Theme.radius("xs") : Theme.radius("s")

            height: root.buttonHeight
            readonly property bool showText: !!modelData.text && (root.labelMode === "all" || (root.labelMode === "selected" && isSelected) || !modelData.icon)
            width: Math.max(Ui.compact ? 40 : 48, content.implicitWidth + (showText ? (Ui.compact ? Ui.spacingM : Ui.spacingL) : Ui.spacingM) * 2)
            Behavior on width { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
            color: isSelected ? Theme.secondary : Theme.secondaryContainer
            topLeftRadius: isFirst ? full : inner
            bottomLeftRadius: topLeftRadius
            topRightRadius: isLast ? full : inner
            bottomRightRadius: topRightRadius
            Behavior on topLeftRadius { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
            Behavior on topRightRadius { NumberAnimation { duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastSpatial } }
            // Only the newly selected segment animates; the old one changes at once (no double highlight).
            Behavior on color { enabled: isSelected; ColorAnimation { duration: Ui.defaultEffects } }
            Accessible.role: Accessible.RadioButton
            Accessible.checked: isSelected
            Accessible.name: modelData.name || modelData.text || modelData.icon

            Row {
                id: content
                anchors.centerIn: parent
                spacing: Ui.spacingS
                DIcon {
                    visible: !!seg.modelData.icon
                    name: seg.modelData.icon || ""
                    size: Ui.iconSizeMedium
                    filled: seg.isSelected
                    color: seg.isSelected ? Theme.onSecondary : Theme.onSecondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                }
                StyledText {
                    visible: seg.showText
                    text: seg.modelData.text || ""
                    font.weight: Ui.fontWeightMedium
                    color: seg.isSelected ? Theme.onSecondary : Theme.onSecondaryContainer
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            StateLayer { stateColor: seg.isSelected ? Theme.onSecondary : Theme.onSecondaryContainer; hovered: mouse.containsMouse; pressed: mouse.pressed }
            MouseArea {
                id: mouse
                anchors.fill: parent
                anchors.topMargin: Ui.compact ? Math.min(0, (44 - seg.height) / 2) : 0
                anchors.bottomMargin: anchors.topMargin
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                // `value` stays the caller's binding: selected() asks, the binding answers.
                onClicked: root.selected(seg.modelData.value)
            }
        }
    }
}
