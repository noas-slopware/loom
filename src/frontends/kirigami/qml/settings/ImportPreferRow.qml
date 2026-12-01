import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// One radio group of the Import settings page: the field's name and its choices side by side (they wrap on a phone).
// `current` is the shown value; `chosen(value)` is a click on another choice.
FormCard.AbstractFormDelegate {
    id: row
    property string label
    property var choices: []
    property var current
    signal chosen(var value)
    hoverEnabled: false
    background: null
    contentItem: ColumnLayout {
        spacing: 0
        Controls.Label { Layout.fillWidth: true; text: row.label; wrapMode: Text.Wrap }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Repeater {
                model: row.choices
                delegate: Controls.RadioButton {
                    id: rb
                    required property var modelData
                    text: modelData.text
                    onClicked: row.chosen(modelData.value)
                    // A binding on `checked` itself would be lost on the first click.
                    Binding { target: rb; property: "checked"; value: rb.modelData.value === row.current }
                }
            }
        }
    }
}
