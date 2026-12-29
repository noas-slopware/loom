import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A dropdown in the look of the library's DDropdown, whose own menu is a window of the shell and which writes its value
// itself: here the menu is Loom's ActionMenu (the library's DMenu), and the value stays the caller's.
// options: [{value, label}]; choose(value) when one is picked. `value` is the caller's state.
Item {
    id: root
    property var options: []
    property var value
    property string placeholder: ""
    property real fieldWidth: 220
    // > 0: the field in a row of buttons (a page toolbar): that height, full corners, the label size.
    property real toolbarHeight: 0
    signal choose(var value)
    readonly property string shownLabel: {
        for (let i = 0; i < options.length; i++)
            if (options[i].value === value)
                return options[i].label !== undefined ? String(options[i].label) : String(options[i].value);
        return placeholder;
    }
    implicitWidth: fieldWidth
    implicitHeight: toolbarHeight > 0 ? toolbarHeight : Ui.compact ? 44 : 40
    StyledButton {
        id: trigger
        anchors.fill: parent
        enabled: root.enabled
        radius: root.toolbarHeight > 0 ? Style.fullRadius(width, height) : Style.cornerRadiusXS
        color: Style.chipSurfaceNested
        border.width: visualFocus || menu.shown ? Style.outlineWidthFocused : Style.outlineWidth
        border.color: visualFocus || menu.shown ? Style.primary : Style.outlineVariant
        opacity: enabled ? 1 : 0.38
        Accessible.role: Accessible.ComboBox
        Accessible.name: root.shownLabel
        onClicked: menu.get().open()
        Keys.onDownPressed: menu.get().open()
        StateLayer { control: trigger; disabled: !trigger.enabled }
        LineText {
            anchors.left: parent.left
            anchors.leftMargin: root.toolbarHeight > 0 ? Style.spacingL : Style.spacingM
            anchors.right: arrow.left
            anchors.rightMargin: Style.spacingXS
            anchors.verticalCenter: parent.verticalCenter
            text: root.shownLabel
            font.weight: root.toolbarHeight > 0 ? Style.fontWeightMedium : Style.fontWeight
        }
        DIcon {
            id: arrow
            anchors.right: parent.right
            anchors.rightMargin: Style.spacingS
            anchors.verticalCenter: parent.verticalCenter
            name: "arrow_drop_down"
            color: Style.onSurfaceVariant
            rotation: menu.shown ? 180 : 0
        }
    }
    Lazy {
        id: menu
        ActionMenu {
            y: root.height + 2
            items: root.options.map((o, i) => ({ text: o.label !== undefined ? String(o.label) : String(o.value), action: String(i), checked: o.value === root.value }))
            onTriggered: a => root.choose(root.options[parseInt(a)].value)
        }
    }
}
