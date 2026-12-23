import QtQuick
import Loom

// A pref with a few short choices: an M3 Expressive connected button group.
SettingRow {
    id: cr
    property var options: []
    property var value
    signal chosen(var value)
    trailing: ConnectedButtonGroup {
        id: group
        anchors.verticalCenter: parent.verticalCenter
        buttonHeight: Ui.buttonHeightXS
        value: cr.value
        options: cr.options
        onSelected: v => cr.chosen(v)
    }
}
