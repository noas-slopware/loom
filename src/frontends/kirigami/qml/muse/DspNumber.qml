import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// One number from a MUSE filter (Roon's numeric field): label, optional help, a slider and a typed
// value with its unit. `committed(v)` fires when the slider is let go or the field is accepted,
// never while dragging, so each change is one dspSet.
FormCard.AbstractFormDelegate {
    id: root
    property string label
    property string help
    property real value: 0
    property real from: 0
    property real to: 100
    property real stepSize: 1
    property string unit
    property bool showSlider: true
    property bool logScale: false       // the slider is logarithmic (frequencies)
    signal committed(real v)

    readonly property int decimals: stepSize >= 1 ? 0 : Math.min(4, Math.ceil(-Math.log(stepSize) / Math.LN10 - 1e-9))
    function fmt(v) { return Number(v).toFixed(root.decimals); }
    function toSlider(v) { return root.logScale ? Math.log(Math.max(1e-6, v)) : v; }
    function fromSlider(v) { return root.logScale ? Math.exp(v) : v; }
    function clamp(v) { return Math.max(Math.min(root.from, root.to), Math.min(Math.max(root.from, root.to), v)); }

    text: label
    hoverEnabled: false
    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Controls.Label {
                Layout.fillWidth: true
                text: root.label
                wrapMode: Text.Wrap
            }
            Controls.TextField {
                id: field
                Layout.preferredWidth: Kirigami.Units.gridUnit * 6
                horizontalAlignment: Text.AlignRight
                inputMethodHints: Qt.ImhFormattedNumbersOnly
                validator: DoubleValidator { notation: DoubleValidator.StandardNotation; locale: "C" }
                text: root.fmt(slider.pressed ? root.fromSlider(slider.value) : root.value)
                onEditingFinished: {
                    const v = parseFloat(text);
                    if (!isNaN(v))
                        root.committed(root.clamp(v));
                    text = Qt.binding(() => root.fmt(slider.pressed ? root.fromSlider(slider.value) : root.value));
                }
            }
            Controls.Label {
                visible: root.unit !== ""
                Layout.minimumWidth: Kirigami.Units.gridUnit * 1.5
                text: root.unit
                color: Kirigami.Theme.disabledTextColor
            }
        }
        Controls.Slider {
            id: slider
            Layout.fillWidth: true
            visible: root.showSlider
            from: root.toSlider(root.from)
            to: root.toSlider(root.to)
            stepSize: root.logScale ? 0 : root.stepSize
            Binding on value { when: !slider.pressed; value: root.toSlider(root.value); restoreMode: Binding.RestoreNone }
            onPressedChanged: if (!pressed) {
                const v = root.fromSlider(value);
                root.committed(root.clamp(root.logScale ? Number(v.toFixed(root.decimals)) : v));
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.help !== ""
            text: root.help
            wrapMode: Text.Wrap
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
    }
}
