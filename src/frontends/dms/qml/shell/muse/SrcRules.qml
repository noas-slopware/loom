import QtQuick
import Loom

// Sample rate conversion's per-input-rate table: input rate -> output rate (or no conversion).
// A pick is dspSet {oid: rule, prop: "OutputSampleRate", value: int | null}.
Column {
    id: root
    property var rules: []
    spacing: 2
    function rate(hz) {
        if (hz === null || hz === undefined)
            return "";
        const k = hz / 1000;
        return (Math.round(k * 10) / 10) + " kHz";
    }
    function optionsFor(r) {
        const out = [{ value: null, label: "No conversion" }];
        for (const o of (r.options || [])) {
            if (o === null)
                continue;
            if (typeof o === "object")
                out.push({ value: o.value, label: o.label !== undefined ? o.label : rate(o.value) });
            else
                out.push({ value: o, label: rate(o) });
        }
        return out;
    }
    visible: (rules || []).length > 0
    StyledText { text: "Sample rate conversion"; font.pixelSize: Ui.fontSizeMedium; font.weight: Ui.fontWeightMedium; color: Theme.primary; bottomPadding: Ui.spacingXS }
    Repeater {
        model: root.rules || []
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: root.width
            height: 56
            interactive: false
            first: index === 0
            last: index === root.rules.length - 1
            restColor: Theme.surfaceContainerLow
            StyledText { anchors.verticalCenter: parent.verticalCenter; text: root.rate(row.modelData.input) + " to"; font.pixelSize: Ui.fontSizeMedium }
            ChoiceField {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                fieldWidth: 200
                options: root.optionsFor(row.modelData)
                value: row.modelData.value === undefined ? null : row.modelData.value
                onChoose: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: "OutputSampleRate", value: v })
            }
        }
    }
}
