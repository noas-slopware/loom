import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Sample rate conversion's per-input-rate table (Roon: only with SupportsSampleRateConversionRules):
// "<input rate> -> dropdown", the dropdown's first entry "Default" (no change, null).
// A pick is dspSet {oid: rule, prop: "OutputSampleRate", value: int | null}.
Column {
    id: root
    property var rules: []
    spacing: 2
    // loomd sends rates already written ("44.1kHz"); a bare number gets Roon's srate_to_s look.
    function rate(hz) {
        if (hz === null || hz === undefined)
            return "";
        if (typeof hz === "string")
            return hz;
        return (Math.round(hz / 100) / 10) + "kHz";
    }
    function optionsFor(r) {
        const out = [];
        for (const o of (r.options || [])) {
            if (o === null)
                out.push({ value: null, label: "Default" });
            else if (typeof o === "object")
                out.push({ value: o.value === undefined ? null : o.value, label: o.label !== undefined && o.label !== null ? o.label : o.value === null || o.value === undefined ? "Default" : rate(o.value) });
            else
                out.push({ value: o, label: rate(o) });
        }
        if (!out.some(o => o.value === null))
            out.unshift({ value: null, label: "Default" });
        return out;
    }
    visible: (rules || []).length > 0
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
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: Style.spacingS
                LineText { text: root.rate(row.modelData.input); font.pixelSize: Style.fontSizeMedium; anchors.verticalCenter: parent.verticalCenter }
                DIcon { name: "arrow_forward"; size: Style.iconSizeSmall; color: Style.onSurfaceVariant; anchors.verticalCenter: parent.verticalCenter }
            }
            ChoiceField {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                fieldWidth: Math.min(200, row.width - 140)
                options: root.optionsFor(row.modelData)
                value: row.modelData.value === undefined ? null : row.modelData.value
                onChoose: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: "OutputSampleRate", value: v })
            }
        }
    }
}
