import QtQuick
import Loom

// A switch row: the whole row flips it, the same as pressing the switch.
SettingRow {
    id: tr
    property bool checked: false
    signal toggled(bool on)
    interactive: true
    onClicked: tr.toggled(!tr.checked)
    property alias before: beforeRow.data
    trailing: [
        Row { id: beforeRow; spacing: Ui.spacingXS; anchors.verticalCenter: parent.verticalCenter },
        DToggle { id: sw; anchors.verticalCenter: parent.verticalCenter; checked: tr.checked; onToggled: on => tr.toggled(on) }
    ]
}
