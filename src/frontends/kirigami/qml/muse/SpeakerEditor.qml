import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's speaker setup: per speaker its distance (cm), gain (dB) and invert phase, with the
// delay Roon works out from the distance ("<n> ms delay"). item.speakers [{ oid, name, gainDb,
// distanceCm, delayMs, invertPhase }]; edits are dspSet on the speaker's oid.
ColumnLayout {
    id: root
    property var item: ({})
    spacing: Kirigami.Units.largeSpacing

    Repeater {
        model: root.item.speakers || []
        delegate: FormCard.FormCard {
            maximumWidth: Kirigami.Units.gridUnit * 80
            id: sp
            required property var modelData
            Layout.fillWidth: true
            FormCard.AbstractFormDelegate {
                Layout.fillWidth: true
                hoverEnabled: false
                contentItem: RowLayout {
                    Controls.Label { Layout.fillWidth: true; text: sp.modelData.name || "Speaker"; font.weight: Font.DemiBold; elide: Text.ElideRight }
                    Controls.Label {
                        text: (Math.round(Number(sp.modelData.delayMs || 0) * 100) / 100) + " ms delay"
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
            FormCard.FormDelegateSeparator {}
            DspNumber {
                label: "Distance"
                value: Number(sp.modelData.distanceCm) || 0
                from: 0
                to: 2000
                stepSize: 1
                unit: "cm"
                onCommitted: v => Roon.muse("dspSet", { oid: sp.modelData.oid, prop: "DistanceCm", value: v })
            }
            FormCard.FormDelegateSeparator {}
            DspNumber {
                label: "Gain"
                value: Number(sp.modelData.gainDb) || 0
                from: -24
                to: 24
                stepSize: 0.1
                unit: "dB"
                onCommitted: v => Roon.muse("dspSet", { oid: sp.modelData.oid, prop: "GainDb", value: v })
            }
            FormCard.FormDelegateSeparator {}
            FormCard.FormSwitchDelegate {
                text: "Invert phase"
                checked: !!sp.modelData.invertPhase
                onToggled: Roon.muse("dspSet", { oid: sp.modelData.oid, prop: "InvertPhase", value: checked })
            }
        }
    }
}
