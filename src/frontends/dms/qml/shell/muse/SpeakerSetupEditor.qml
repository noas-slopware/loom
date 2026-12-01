import QtQuick
import Loom

// Roon's speaker setup: per speaker its distance (cm), gain (dB), invert phase and the delay
// Roon computes from the distance ("<n> ms delay"). The footer switch inverts every speaker.
Column {
    id: root
    property var item
    readonly property var speakers: item ? item.speakers || [] : []
    readonly property bool allInverted: speakers.length > 0 && speakers.every(s => !!s.invertPhase)
    spacing: 2
    function num(v) { return v === null || v === undefined ? 0 : v; }
    Repeater {
        model: root.speakers
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            width: root.width
            height: 124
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
    ListRow {
        width: root.width
        height: 72
        last: true
        restColor: Theme.surfaceContainerLow
        visible: root.speakers.length > 0
        onClicked: { for (const s of root.speakers) Roon.muse("dspSet", { oid: s.oid, prop: "InvertPhase", value: !root.allInverted }); }
        Column {
            anchors.left: parent.left
            anchors.right: allSw.left
            anchors.rightMargin: Ui.spacingL
            anchors.verticalCenter: parent.verticalCenter
            StyledText { width: parent.width; text: "Invert phase for all channels"; font.pixelSize: Ui.fontSizeMedium }
            StyledText { width: parent.width; text: "This should only be used if your system requires it."; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        }
        DToggle {
            id: allSw
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            checked: root.allInverted
            onToggled: on => { for (const s of root.speakers) Roon.muse("dspSet", { oid: s.oid, prop: "InvertPhase", value: on }); }
        }
    }
}
