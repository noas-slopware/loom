import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// The generic renderer for a filter's `controls` [{ type: switch | number | choice, oid, prop,
// label, help, value, min, max, step, unit, options [{value, label}], section?, sectionHelp?,
// sensitive?, rangeHint?, percent?, minLabel?, maxLabel? }]: each edit is one dspSet {oid, prop, value}.
// A control with `section` starts a sub-title with its note (Roon's "Sample rate conversion settings",
// "DSD processing settings"); "Customize" is Roon's expander, closed until opened. `sensitive: false`
// lists a number but greys it out; `rangeHint` is the line under it. A `percent` control is Roon's
// Dry ... Wet mix slider (0..1 shown as percent).
ColumnLayout {
    id: root
    property var controls: []
    property string skipProp: ""      // a control the caller draws itself
    spacing: Kirigami.Units.largeSpacing

    // [{section, help, controls}] in order; the controls before the first section have no title.
    readonly property var groups: {
        const out = [];
        for (const c of (root.controls || [])) {
            if (c.prop === root.skipProp) continue;
            if (out.length === 0 || (c.section && c.section !== out[out.length - 1].section))
                out.push({ section: c.section || "", help: c.sectionHelp || "", controls: [] });
            out[out.length - 1].controls.push(c);
        }
        return out;
    }

    Repeater {
        model: root.groups
        delegate: ColumnLayout {
            id: grp
            required property var modelData
            readonly property bool expander: modelData.section === "Customize"
            property bool open: !expander
            Layout.fillWidth: true
            spacing: 0

            FormCard.FormHeader {
                Layout.fillWidth: true
                maximumWidth: Kirigami.Units.gridUnit * 80
                visible: grp.modelData.section !== "" && !grp.expander
                title: grp.modelData.section
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.largeSpacing
                Layout.bottomMargin: Kirigami.Units.smallSpacing
                visible: grp.modelData.help !== ""
                text: grp.modelData.help
                wrapMode: Text.Wrap
                font: Ui.smallFont
                color: Kirigami.Theme.disabledTextColor
            }
            FormCard.FormCard {
                maximumWidth: Kirigami.Units.gridUnit * 80
                Layout.fillWidth: true
                FormCard.FormButtonDelegate {
                    visible: grp.expander
                    text: grp.modelData.section
                    icon.name: grp.open ? "arrow-up" : "arrow-down"
                    onClicked: grp.open = !grp.open
                }
                FormCard.FormDelegateSeparator { visible: grp.expander && grp.open }
                Repeater {
                    model: grp.open ? grp.modelData.controls : []
                    delegate: ColumnLayout {
                        id: cell
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator { visible: cell.index > 0 }
                        Loader {
                            Layout.fillWidth: true
                            sourceComponent: cell.modelData.type === "switch" ? swComp
                                           : cell.modelData.type === "number" ? (cell.modelData.percent ? mixComp : numComp)
                                           : cell.modelData.type === "choice" ? chComp : null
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
                                help: [cell.modelData.help || "", cell.modelData.rangeHint || ""].filter(s => s !== "").join("\n")
                                enabled: cell.modelData.sensitive !== false
                                value: Number(cell.modelData.value) || 0
                                from: cell.modelData.min !== undefined ? cell.modelData.min : 0
                                to: cell.modelData.max !== undefined ? cell.modelData.max : 100
                                stepSize: cell.modelData.step || 1
                                unit: cell.modelData.unit || ""
                                onCommitted: v => Roon.muse("dspSet", { oid: cell.modelData.oid, prop: cell.modelData.prop, value: v })
                            }
                        }
                        Component {
                            id: mixComp
                            FormCard.AbstractFormDelegate {
                                id: mix
                                hoverEnabled: false
                                enabled: cell.modelData.sensitive !== false
                                contentItem: ColumnLayout {
                                    spacing: Kirigami.Units.smallSpacing
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Controls.Label { Layout.fillWidth: true; text: cell.modelData.label || ""; wrapMode: Text.Wrap }
                                        Controls.Label {
                                            text: Math.round((mixSlider.pressed ? mixSlider.value : Number(cell.modelData.value) || 0) * 100) + "%"
                                            color: Kirigami.Theme.disabledTextColor
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Kirigami.Units.smallSpacing
                                        Controls.Label { text: cell.modelData.minLabel || ""; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                                        Controls.Slider {
                                            id: mixSlider
                                            Layout.fillWidth: true
                                            from: cell.modelData.min !== undefined ? cell.modelData.min : 0
                                            to: cell.modelData.max !== undefined ? cell.modelData.max : 1
                                            stepSize: 0     // continuous (Breeze would draw a tick per step); rounded on release
                                            Binding on value { when: !mixSlider.pressed; value: Number(cell.modelData.value) || 0; restoreMode: Binding.RestoreNone }
                                            onPressedChanged: if (!pressed) Roon.muse("dspSet", { oid: cell.modelData.oid, prop: cell.modelData.prop, value: Number(value.toFixed(2)) })
                                        }
                                        Controls.Label { text: cell.modelData.maxLabel || ""; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                                    }
                                    Controls.Label {
                                        Layout.fillWidth: true
                                        visible: !!cell.modelData.help
                                        text: cell.modelData.help || ""
                                        wrapMode: Text.Wrap
                                        font: Ui.smallFont
                                        color: Kirigami.Theme.disabledTextColor
                                    }
                                }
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
        }
    }
}
