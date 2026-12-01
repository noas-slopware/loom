import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// The generic renderer for a filter's `controls` [{ type: switch | number | choice, oid, prop,
// label, help, value, min, max, step, unit, options [{value, label}] }]: each edit is one
// dspSet {oid, prop, value}. Used by every kind that has controls; a kind with none shows nothing.
ColumnLayout {
    id: root
    property var controls: []
    property string skipProp: ""      // a control the caller draws itself
    spacing: 0

    Repeater {
        model: root.controls || []
        delegate: ColumnLayout {
            id: cell
            required property var modelData
            required property int index
            Layout.fillWidth: true
            visible: modelData.prop !== root.skipProp
            spacing: 0
            FormCard.FormDelegateSeparator { visible: cell.index > 0 }

            Loader {
                Layout.fillWidth: true
                sourceComponent: cell.modelData.type === "switch" ? swComp : cell.modelData.type === "number" ? numComp : cell.modelData.type === "choice" ? chComp : null
            }
            Component {
                id: swComp
                FormCard.FormSwitchDelegate {
                    text: cell.modelData.label || ""
                    description: cell.modelData.help || ""
                    checked: !!cell.modelData.value
                    onToggled: Roon.muse("dspSet", { oid: cell.modelData.oid, prop: cell.modelData.prop, value: checked })
                }
            }
            Component {
                id: numComp
                DspNumber {
                    label: cell.modelData.label || ""
                    help: cell.modelData.help || ""
                    value: Number(cell.modelData.value) || 0
                    from: cell.modelData.min !== undefined ? cell.modelData.min : 0
                    to: cell.modelData.max !== undefined ? cell.modelData.max : 100
                    stepSize: cell.modelData.step || 1
                    unit: cell.modelData.unit || ""
                    onCommitted: v => Roon.muse("dspSet", { oid: cell.modelData.oid, prop: cell.modelData.prop, value: v })
                }
            }
            Component {
                id: chComp
                FormCard.FormComboBoxDelegate {
                    text: cell.modelData.label || ""
                    description: cell.modelData.help || ""
                    model: cell.modelData.options || []
                    textRole: "label"
                    valueRole: "value"
                    currentIndex: Math.max(0, (cell.modelData.options || []).findIndex(o => o.value === cell.modelData.value))
                    onActivated: i => Roon.muse("dspSet", { oid: cell.modelData.oid, prop: cell.modelData.prop, value: cell.modelData.options[i].value })
                }
            }
        }
    }
}
