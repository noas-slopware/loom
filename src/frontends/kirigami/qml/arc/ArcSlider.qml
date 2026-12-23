import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// A form row with a slider and its value; the value is sent when the slider is let go, or after a step with the keys or the wheel.
FormCard.AbstractFormDelegate {
    id: root
    property string label
    property real from
    property real to
    property real stepSize: 1
    property real value
    property var format: v => String(v)
    signal committed(real v)
    background: null
    focusPolicy: Qt.NoFocus
    contentItem: ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Controls.Label { Layout.fillWidth: true; text: root.label; wrapMode: Text.Wrap }
            Controls.Label { text: root.format(Number(slider.stepped.toFixed(4))); color: Kirigami.Theme.disabledTextColor }
        }
        Controls.Slider {
            id: slider
            Layout.fillWidth: true
            from: root.from
            to: root.to
            // The steps are made here: Breeze draws a tick for every stepSize, which is a hundred of them.
            value: root.value
            Accessible.name: root.label
            readonly property real stepped: Math.max(from, Math.min(to, from + Math.round((value - from) / root.stepSize) * root.stepSize))
            function send() {
                const v = Number(stepped.toFixed(4));
                value = v;
                if (Math.abs(v - root.value) > 1e-9) root.committed(v);
            }
            function nudge(dir) { value = stepped + dir * Math.max(root.stepSize, (to - from) / 100); value = stepped; settle.restart(); }
            Keys.onLeftPressed: nudge(-1)
            Keys.onDownPressed: nudge(-1)
            Keys.onRightPressed: nudge(1)
            Keys.onUpPressed: nudge(1)
            onPressedChanged: if (!pressed) send()
            onMoved: if (!pressed) settle.restart()
            Timer { id: settle; interval: 250; onTriggered: slider.send() }
            Connections {
                target: root
                function onValueChanged() { if (!slider.pressed) slider.value = root.value; }
            }
        }
    }
}
