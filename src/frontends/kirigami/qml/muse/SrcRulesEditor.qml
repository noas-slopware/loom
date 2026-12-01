import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Sample rate conversion rules: one row per input rate, with the output it becomes.
// item.rules [{ oid, input, value (null = Roon's choice), options [{ label, value }] }];
// a change is dspSet {oid: rule, prop: "OutputSampleRate", value}.
FormCard.FormCard {
    maximumWidth: Kirigami.Units.gridUnit * 80
    id: root
    property var item: ({})
    visible: (item.rules || []).length > 0

    Repeater {
        model: root.item.rules || []
        delegate: ColumnLayout {
            id: rule
            required property var modelData
            required property int index
            Layout.fillWidth: true
            spacing: 0
            FormCard.FormDelegateSeparator { visible: rule.index > 0 }
            FormCard.FormComboBoxDelegate {
                // Roon's row: "<input rate> -> dropdown", whose first entry "Default" is no change (null).
                text: rule.modelData.input + "  →"
                model: (rule.modelData.options || []).map(o => ({ value: o.value, label: o.value === null || o.value === undefined ? "Default" : o.label }))
                textRole: "label"
                valueRole: "value"
                currentIndex: Math.max(0, (rule.modelData.options || []).findIndex(o => o.value === rule.modelData.value))
                onActivated: i => Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "OutputSampleRate", value: rule.modelData.options[i].value })
            }
        }
    }
}
