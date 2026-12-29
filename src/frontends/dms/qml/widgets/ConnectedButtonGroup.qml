import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// The library's DButtonGroup by value instead of by index. options: [{ text, icon, value, name }] (name: what an
// icon-only segment is called). `value` stays the caller's binding: selected() asks, the binding answers.
Item {
    id: root
    property var options: []
    property var value
    property real buttonHeight: Style.buttonHeightS
    // "all": every button shows its text; "selected": only the selected one (the rest icon-only);
    // "none": icons only. Narrow places pick the first that fits instead of collapsing to a menu.
    property string labelMode: "all"
    signal selected(var value)

    implicitWidth: group.implicitWidth
    implicitHeight: buttonHeight

    // Compact windows: a touch just above or below a low group lands on the segment next to it.
    MouseArea {
        anchors.fill: parent
        anchors.topMargin: Math.min(0, (root.buttonHeight - 44) / 2)
        anchors.bottomMargin: anchors.topMargin
        enabled: Ui.compact && root.buttonHeight < 44
        onClicked: mouse => group.childAt(mouse.x, root.buttonHeight / 2)?.click()
    }
    DButtonGroup {
        id: group
        model: root.options.map(o => ({ text: o.text || o.name || "", icon: o.icon || "" }))
        currentIndex: root.options.findIndex(o => o.value === root.value)
        size: root.buttonHeight <= Style.buttonHeightXS ? "small" : "medium"
        buttonHeight: root.buttonHeight
        optionIconSize: Style.iconSizeMedium
        checkEnabled: false
        iconOnly: root.labelMode === "none" || root.options.every(o => !o.text)
        labelOnlySelected: root.labelMode === "selected"
        onSelectionChanged: (index, on) => { if (on) root.selected(root.options[index].value); }
    }
}
