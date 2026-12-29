import QtQuick
import qs.DCommon.Common
import qs.DCommon.Widgets

// A switch row: the whole row flips it, the same as pressing the switch.
SettingRow {
    id: tr
    property bool checked: false
    signal toggled(bool on)
    interactive: true
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
    onClicked: tr.toggled(!tr.checked)
    property alias before: beforeRow.data
    trailing: [
        Row { id: beforeRow; spacing: Style.spacingXS },
        DToggle { checked: tr.checked; enabled: tr.enabled; activeFocusOnTab: false; Accessible.ignored: true; onToggled: on => tr.toggled(on) }
    ]
}
