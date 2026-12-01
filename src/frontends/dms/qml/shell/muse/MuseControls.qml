import QtQuick
import Loom

// The generic MUSE control renderer: every `controls` entry of a filter (switch, number with
// min/max/step/unit, choice) as a labelled row with its help text. Edits go out as
// dspSet {oid, prop, value}; the value shown is the Core's (the prop), never a local copy.
Column {
    id: root
    property var controls: []
    property var skipProps: []
    spacing: 2
    Repeater {
        model: (root.controls || []).filter(c => root.skipProps.indexOf(c.prop) < 0)
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            readonly property bool wide: modelData.type === "choice"
            width: root.width
            interactive: modelData.type === "switch"
            height: Math.max(56, texts.implicitHeight + Ui.spacingM * 2)
            first: index === 0
            last: index === root.controls.length - 1
            restColor: Theme.surfaceContainerLow
            onClicked: if (modelData.type === "switch") Roon.muse("dspSet", { oid: modelData.oid, prop: modelData.prop, value: !modelData.value })
            Column {
                id: texts
                anchors.left: parent.left
                anchors.right: ctl.left
                anchors.rightMargin: Ui.spacingL
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: row.modelData.label || row.modelData.prop || ""; font.pixelSize: Ui.fontSizeMedium; elide: Text.ElideNone; wrapMode: Text.WordWrap }
                StyledText {
                    width: parent.width
                    visible: !!row.modelData.help
                    text: row.modelData.help || ""
                    color: Theme.onSurfaceVariant
                    font.pixelSize: Ui.fontSizeSmall
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
            }
            Loader {
                id: ctl
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                sourceComponent: row.modelData.type === "switch" ? swComp : row.modelData.type === "number" ? numComp : row.modelData.type === "choice" ? choiceComp : null
            }
            Component {
                id: swComp
                DToggle {
                    checked: !!row.modelData.value
                    onToggled: on => Roon.muse("dspSet", { oid: row.modelData.oid, prop: row.modelData.prop, value: on })
                }
            }
            Component {
                id: numComp
                NumberField {
                    value: row.modelData.value === null || row.modelData.value === undefined ? 0 : row.modelData.value
                    from: row.modelData.min !== undefined ? row.modelData.min : -1e9
                    to: row.modelData.max !== undefined ? row.modelData.max : 1e9
                    step: row.modelData.step || 1
                    unit: row.modelData.unit || ""
                    onCommit: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: row.modelData.prop, value: v })
                }
            }
            Component {
                id: choiceComp
                ChoiceField {
                    fieldWidth: 240
                    options: row.modelData.options || []
                    value: row.modelData.value
                    onChoose: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: row.modelData.prop, value: v })
                }
            }
        }
    }
}
