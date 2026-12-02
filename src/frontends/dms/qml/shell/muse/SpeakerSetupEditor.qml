import QtQuick
import Loom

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
            height: Ui.spacingM + nm.height + Ui.spacingS + spkFlow.height + Ui.spacingM
            interactive: false
            first: index === 0
            restColor: Theme.surfaceContainerLow
            StyledText {
                id: nm
                anchors.top: parent.top
                anchors.topMargin: Ui.spacingM
                text: row.modelData.name || "Speaker"
                font.pixelSize: Ui.fontSizeLarge
                font.weight: Ui.fontWeightMedium
            }
            StyledText {
                anchors.right: parent.right
                anchors.verticalCenter: nm.verticalCenter
                text: root.num(row.modelData.delayMs).toFixed(2) + " ms delay"
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeSmall
            }
            Flow {
                id: spkFlow
                anchors.top: nm.bottom
                anchors.topMargin: Ui.spacingS
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: Ui.spacingM
                Column {
                    spacing: 2
                    StyledText { text: "Distance (cm)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
                    NumberField {
                        from: 0; to: 3000; step: 1; decimals: 0
                        value: root.num(row.modelData.distanceCm)
                        onCommit: v => Roon.muse("dspSet", { oid: row.modelData.oid, prop: "DistanceCm", value: v })
                    }
                }
                Column {
                    spacing: 2
                    StyledText { text: "Gain (dB)"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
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
