import QtQuick
import Loom
import qs.DCommon.Common

// Roon's speaker setup: per speaker its distance (cm), gain (dB), invert phase and the delay
// Roon computes from the distance ("<n> ms delay"). The footer switch inverts every speaker.
Column {
    id: root
    property var item
    readonly property var speakers: item ? item.speakers || [] : []
    spacing: 2
    function num(v) { return v === null || v === undefined ? 0 : v; }
    Repeater {
        model: root.speakers
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: root.width
            // as tall as its fields: on a phone they wrap onto more lines (a fixed 124 cut them off)
            height: Style.spacingM + nm.height + Style.spacingS + spkFlow.height + Style.spacingM
            interactive: false
            first: index === 0
            LineText {
                id: nm
                anchors.top: parent.top
                anchors.topMargin: Style.spacingM
                text: row.modelData.name || "Speaker"
                font.pixelSize: Style.fontSizeLarge
                font.weight: Style.fontWeightMedium
            }
            LineText {
                anchors.right: parent.right
                anchors.verticalCenter: nm.verticalCenter
                text: root.num(row.modelData.delayMs).toFixed(2) + " ms delay"
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
            }
            Flow {
                id: spkFlow
                anchors.top: nm.bottom
                anchors.topMargin: Style.spacingS
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: Style.spacingM
                Column {
                    spacing: 2
                    LineText { text: "Distance (cm)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    NumberField {
                        from: 0; to: 3000; step: 1; decimals: 0
                        value: root.num(row.modelData.distanceCm)
                        onCommit: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: "DistanceCm", value: v })
                    }
                }
                Column {
                    spacing: 2
                    LineText { text: "Gain (dB)"; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    NumberField {
                        from: -30; to: 12; step: 0.5; decimals: 1
                        value: root.num(row.modelData.gainDb)
                        onCommit: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: "GainDb", value: v })
                    }
                }
                DCheck {
                    width: 150
                    text: "Invert phase"
                    checked: !!row.modelData.invertPhase
                    onToggled: on => Roon.muse("dspSet", { oid: row.modelData.oid, prop: "InvertPhase", value: on })
                }
            }
        }
    }
    // Roon's "Invert phase" heading and the item's own switch (SpeakerSetup.InvertPhase, its control from loomd).
    MuseControls {
        width: root.width
        controls: ((root.item && root.item.controls) || []).filter(c => c.prop === "InvertPhase").map(c => Object.assign({ section: "Invert phase" }, c))
    }
}
