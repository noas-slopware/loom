import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's procedural EQ: a list of operations (parametric EQ, generic IIR filter, volume, delay,
// mixing rules, mute, invert phase), "Add operation" from addFilterTypes, and per operation
// enable / move / remove, the channels it applies to (hidden ones only with "Show all channels"),
// and its own parameters. item = the peq item { subOid, filters, addFilterTypes, controls }.
ColumnLayout {
    id: root
    property var item: ({})
    property var dlg: null
    property var eqPresets: []
    readonly property var filters: item.filters || []
    readonly property bool showAll: !!((item.controls || []).find(c => c.prop === "ShowAllChannels") || {}).value
    property int addRuleFor: -1
    spacing: Kirigami.Units.largeSpacing

    MuseControls { Layout.fillWidth: true; controls: root.item.controls || [] }

    RowLayout {
        Layout.fillWidth: true
        Kirigami.Heading { Layout.fillWidth: true; level: 4; text: "Operations" }
        Controls.Button {
            id: addBtn
            text: "Add operation"
            icon.name: "list-add"
            onClicked: addMenu.popup(addBtn, 0, addBtn.height)
            SheetMenu {
                id: addMenu
                Repeater {
                    model: root.item.addFilterTypes || []
                    delegate: Controls.MenuItem {
                        required property var modelData
                        text: modelData.label || modelData.value
                        onTriggered: Roon.muse("dspPeqAddFilter", { oid: root.item.subOid, type: modelData.value })
                    }
                }
            }
        }
    }
    Controls.Label {
        Layout.fillWidth: true
        visible: root.filters.length === 0
        text: "You have no filters. Add filters by tapping below."
        wrapMode: Text.Wrap
        color: Kirigami.Theme.disabledTextColor
    }

    Repeater {
        model: root.filters
        delegate: FormCard.FormCard {
            maximumWidth: Kirigami.Units.gridUnit * 80
            id: op
            required property var modelData
            required property int index
            readonly property var f: modelData
            readonly property bool hasChannels: (f.channels || []).length > 0
            property bool expanded: true
            // Roon's drag handle: dropping moves the operation as many rows as it was dragged (one dspPeqMoveFilter per row).
            property real dragY: 0
            Layout.fillWidth: true
            z: opHandle.pressed ? 10 : 0
            transform: Translate { y: op.dragY }

            FormCard.AbstractFormDelegate {
                Layout.fillWidth: true
                highlighted: opHandle.pressed
                onClicked: op.expanded = !op.expanded
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        visible: root.filters.length > 1
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Layout.preferredWidth
                        source: "handle-sort"
                        color: Kirigami.Theme.disabledTextColor
                        Controls.ToolTip.visible: ClientOptions.tooltips && (opHandle.containsMouse && !opHandle.pressed)
                        Controls.ToolTip.text: "Drag to reorder"
                        MouseArea {
                            id: opHandle
                            anchors.fill: parent
                            anchors.margins: -Kirigami.Units.smallSpacing
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                            property real startY: 0
                            // Rows are as high as their content: count the neighbours' heights the drag passed.
                            function steps() {
                                const kids = Array.from(root.children).filter(c => c.f !== undefined && c.visible);
                                const me = kids.indexOf(op);
                                let n = 0, left = op.dragY;
                                if (left > 0) for (let k = me + 1; k < kids.length && left > kids[k].height / 2; ++k) { left -= kids[k].height + root.spacing; ++n; }
                                else for (let k = me - 1; k >= 0 && -left > kids[k].height / 2; --k) { left += kids[k].height + root.spacing; --n; }
                                return n;
                            }
                            onPressed: m => startY = mapToItem(root, m.x, m.y).y
                            onPositionChanged: m => { if (pressed) op.dragY = mapToItem(root, m.x, m.y).y - startY; }
                            onReleased: {
                                const n = steps();
                                op.dragY = 0;
                                for (let k = 0; k < Math.abs(n); ++k)
                                    Roon.muse("dspPeqMoveFilter", { oid: root.item.subOid, filter: op.f.oid, dir: n < 0 ? "up" : "down" });
                            }
                            onCanceled: op.dragY = 0
                        }
                    }
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: op.expanded ? "arrow-down" : "arrow-right"
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: op.f.title || op.f.kind
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Controls.Switch {
                        checked: !!op.f.enabled
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: checked ? "Disable operation" : "Enable operation"
                        onToggled: Roon.muse("dspSet", { oid: op.f.oid, prop: "IsEnabled", value: checked })
                    }
                    Controls.ToolButton {
                        id: opMenuBtn
                        icon.name: "overflow-menu"
                        text: "Operation actions"
                        display: Controls.AbstractButton.IconOnly
                        onClicked: opMenu.popup(opMenuBtn, 0, opMenuBtn.height)
                        SheetMenu {
                            id: opMenu
                            Controls.MenuItem {
                                text: "Move up"; icon.name: "go-up"; enabled: op.index > 0
                                onTriggered: Roon.muse("dspPeqMoveFilter", { oid: root.item.subOid, filter: op.f.oid, dir: "up" })
                            }
                            Controls.MenuItem {
                                text: "Move down"; icon.name: "go-down"; enabled: op.index < root.filters.length - 1
                                onTriggered: Roon.muse("dspPeqMoveFilter", { oid: root.item.subOid, filter: op.f.oid, dir: "down" })
                            }
                            Controls.MenuItem {
                                text: "Remove filter"; icon.name: "edit-delete"
                                onTriggered: root.dlg.confirm("Remove filter?", "Remove \"" + (op.f.title || op.f.kind) + "\" from this EQ?", "Remove",
                                    () => Roon.muse("dspPeqRemoveFilter", { oid: root.item.subOid, filter: op.f.oid }))
                            }
                        }
                    }
                }
            }

            // Channels this operation applies to.
            FormCard.FormDelegateSeparator { visible: op.expanded && op.hasChannels }
            FormCard.AbstractFormDelegate {
                visible: op.expanded && op.hasChannels
                Layout.fillWidth: true
                hoverEnabled: false
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label { text: "Apply to channels:"; color: Kirigami.Theme.disabledTextColor }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        Repeater {
                            model: (op.f.channels || []).filter(c => !c.hidden || root.showAll)
                            delegate: Controls.CheckBox {
                                required property var modelData
                                text: modelData.name || ("Channel " + (modelData.channel + 1))
                                checked: !!modelData.enabled
                                onToggled: Roon.muse("dspSet", { oid: modelData.oid, prop: "IsEnabled", value: checked })
                            }
                        }
                    }
                }
            }

            // Per-kind parameters.
            Loader {
                Layout.fillWidth: true
                active: op.expanded
                visible: active
                sourceComponent: op.f.kind === "parametricEq" ? eqComp : op.f.kind === "sos" ? sosComp : op.f.kind === "gain" ? gainComp
                               : op.f.kind === "delay" ? delayComp : op.f.kind === "remix" ? remixComp : null
            }
            Component {
                id: eqComp
                ParametricEqEditor {
                    spec: op.f.spec || ({ bands: [] })
                    specOid: op.f.subOid
                    eqPresets: root.eqPresets
                    dlg: root.dlg
                    Layout.margins: Kirigami.Units.largeSpacing
                }
            }
            Component {
                id: sosComp
                ColumnLayout {
                    spacing: 0
                    Repeater {
                        model: ["A1", "A2", "B0", "B1", "B2"]
                        delegate: ColumnLayout {
                            required property string modelData
                            Layout.fillWidth: true
                            spacing: 0
                            FormCard.FormDelegateSeparator {}
                            DspNumber {
                                Layout.fillWidth: true
                                label: modelData
                                value: Number(op.f[modelData]) || 0
                                from: -1000
                                to: 1000
                                stepSize: 0.0001
                                showSlider: false
                                onCommitted: v => Roon.muse("dspSet", { oid: op.f.subOid, prop: modelData, value: v })
                            }
                        }
                    }
                }
            }
            Component {
                id: gainComp
                ColumnLayout {
                    spacing: 0
                    FormCard.FormDelegateSeparator {}
                    DspNumber {
                        Layout.fillWidth: true
                        label: "Volume"
                        value: Number(op.f.gainDb) || 0
                        from: -60
                        to: 24
                        stepSize: 0.1
                        unit: "dB"
                        onCommitted: v => Roon.muse("dspSet", { oid: op.f.subOid, prop: "GainDb", value: v })
                    }
                }
            }
            Component {
                id: delayComp
                ColumnLayout {
                    spacing: 0
                    Repeater {
                        model: (op.f.rules || []).filter(r => !r.hidden || root.showAll)
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 0
                            FormCard.FormDelegateSeparator {}
                            DspNumber {
                                Layout.fillWidth: true
                                label: (modelData.name || "Channel") + " delay"
                                value: Number(modelData.delayMs) || 0
                                from: 0
                                to: 500
                                stepSize: 0.01
                                unit: "ms"
                                showSlider: false
                                onCommitted: v => Roon.muse("dspSet", { oid: modelData.oid, prop: "DelayMs", value: v })
                            }
                        }
                    }
                }
            }
            Component {
                id: remixComp
                ColumnLayout {
                    spacing: 0
                    Repeater {
                        model: op.f.rules || []
                        delegate: ColumnLayout {
                            id: rule
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 0
                            FormCard.FormDelegateSeparator {}
                            // Roon's rule row: "Input channel", "Output channel" ("1: Left" ...), "Gain (dB)",
                            // "Invert phase", and the ⋮ menu with "Remove". Channels are set by value from allChannels.
                            FormCard.AbstractFormDelegate {
                                id: ruleRow
                                Layout.fillWidth: true
                                hoverEnabled: false
                                readonly property var chans: op.f.allChannels || []
                                function chanLabel(c, i) { return (i + 1) + ": " + c.name; }
                                function idxOf(ch, name) {
                                    const n = ch ? ch.name : name;
                                    return Math.max(0, chans.findIndex(c => c.name === n));
                                }
                                contentItem: GridLayout {
                                    columns: width > Kirigami.Units.gridUnit * 30 ? 6 : 2
                                    columnSpacing: Kirigami.Units.largeSpacing
                                    rowSpacing: Kirigami.Units.smallSpacing
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Controls.Label { text: "Input channel"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                                        Controls.ComboBox {
                                            Layout.fillWidth: true
                                            model: ruleRow.chans.map((c, i) => ruleRow.chanLabel(c, i))
                                            currentIndex: ruleRow.idxOf(rule.modelData.inputChannel, rule.modelData.input)
                                            onActivated: i => { const c = ruleRow.chans[i]; Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "InputChannel", value: { name: c.name, channel: c.channel } }); }
                                        }
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        Controls.Label { text: "Output channel"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                                        Controls.ComboBox {
                                            Layout.fillWidth: true
                                            model: ruleRow.chans.map((c, i) => ruleRow.chanLabel(c, i))
                                            currentIndex: ruleRow.idxOf(rule.modelData.outputChannel, rule.modelData.output)
                                            onActivated: i => { const c = ruleRow.chans[i]; Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "OutputChannel", value: { name: c.name, channel: c.channel } }); }
                                        }
                                    }
                                    ColumnLayout {
                                        spacing: 0
                                        Controls.Label { text: "Gain (dB)"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                                        Controls.TextField {
                                            Layout.preferredWidth: Kirigami.Units.gridUnit * 5
                                            horizontalAlignment: Text.AlignRight
                                            validator: DoubleValidator { notation: DoubleValidator.StandardNotation; locale: "C" }
                                            text: Number(rule.modelData.gainDb || 0).toFixed(1)
                                            onEditingFinished: {
                                                const v = parseFloat(text);
                                                if (!isNaN(v)) Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "GainDb", value: v });
                                            }
                                        }
                                    }
                                    Controls.Switch {
                                        text: "Invert phase"
                                        checked: !!rule.modelData.invertPhase
                                        onToggled: Roon.muse("dspSet", { oid: rule.modelData.oid, prop: "InvertPhase", value: checked })
                                    }
                                    Controls.ToolButton {
                                        id: ruleMenuBtn
                                        icon.name: "overflow-menu"
                                        text: "Rule actions"
                                        display: Controls.AbstractButton.IconOnly
                                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                                        Controls.ToolTip.text: text
                                        onClicked: ruleMenu.popup(ruleMenuBtn, 0, ruleMenuBtn.height)
                                        SheetMenu {
                                            id: ruleMenu
                                            Controls.MenuItem {
                                                text: "Remove"
                                                icon.name: "edit-delete"
                                                onTriggered: Roon.muse("dspRemixRemoveRule", { oid: op.f.subOid, rule: rule.modelData.oid })
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    FormCard.FormDelegateSeparator {}
                    FormCard.FormButtonDelegate {
                        text: "Add mixing rule"
                        icon.name: "list-add"
                        onClicked: { root.addRuleFor = op.index; ruleDialog.open(); }
                    }
                }
            }
        }
    }

    // "Add mixing rule": input channel, output channel, gain.
    SheetDialog {
        id: ruleDialog
        readonly property var f: root.filters[root.addRuleFor] || ({})
        readonly property var chans: f.allChannels || []
        title: "Add mixing rule"
        preferredWidth: Kirigami.Units.gridUnit * 22
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: ruleDialog.close() },
            Kirigami.Action {
                text: "Add"
                icon.name: "list-add"
                enabled: ruleDialog.chans.length > 0
                onTriggered: {
                    const a = ruleDialog.chans[inCombo.currentIndex], b = ruleDialog.chans[outCombo.currentIndex];
                    Roon.muse("dspRemixAddRule", { oid: ruleDialog.f.subOid, input: { name: a.name, channel: a.channel },
                              output: { name: b.name, channel: b.channel }, gainDb: parseFloat(gainField.text) || 0 });
                    ruleDialog.close();
                }
            }
        ]
        onAboutToShow: { inCombo.currentIndex = 0; outCombo.currentIndex = 0; gainField.text = "0"; }
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Controls.Label { text: "Input channel" }
            Controls.ComboBox { id: inCombo; Layout.fillWidth: true; model: ruleDialog.chans; textRole: "name" }
            Controls.Label { text: "Output channel" }
            Controls.ComboBox { id: outCombo; Layout.fillWidth: true; model: ruleDialog.chans; textRole: "name" }
            Controls.Label { text: "Gain (dB)" }
            Controls.TextField {
                id: gainField
                Layout.fillWidth: true
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                validator: DoubleValidator { notation: DoubleValidator.StandardNotation; locale: "C" }
            }
        }
    }
}
