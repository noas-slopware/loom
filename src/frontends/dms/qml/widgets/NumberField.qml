import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// A number input with − and + steppers and a unit, clamped to from..to. `value` is what the
// caller says (a binding to the Core's value); commit(v) asks for a change, a typed value goes
// out on Enter or when focus leaves.
LoomTextField {
    id: root
    property real value: 0
    property real from: -1e9
    property real to: 1e9
    property real step: 1
    property int decimals: -1          // -1: as many as `step` needs
    property string unit
    property bool steppers: true
    readonly property int shownDecimals: decimals >= 0 ? decimals : step >= 1 ? 0 : step >= 0.1 ? 1 : step >= 0.01 ? 2 : 3
    signal commit(real v)

    function clamp(v) { return Math.max(from, Math.min(to, v)); }
    function round(v) {
        const f = Math.pow(10, Math.max(shownDecimals, 3));
        return Math.round(v * f) / f;
    }
    function fmt(v) { return Number(v).toFixed(shownDecimals); }
    function submit(v) {
        const c = round(clamp(v));
        if (isFinite(c))
            commit(c);
    }
    function typed() { return parseFloat(text.replace(",", ".")); }

    width: 148
    horizontalAlignment: TextInput.AlignHCenter
    inputMethodHints: Qt.ImhFormattedNumbersOnly
    validator: RegularExpressionValidator { regularExpression: /^-?[0-9]*[.,]?[0-9]*$/ }
    Accessible.role: Accessible.SpinBox
    Component.onCompleted: text = fmt(value)
    onAccepted: { submit(typed()); setFocus(false); }
    onFocusStateChanged: hasFocus => {
        if (hasFocus)
            return;
        const v = typed();
        if (isFinite(v) && Math.abs(v - value) > 1e-9)
            submit(v);
        else
            text = fmt(value);
    }
    // The shown text follows the value unless the user is typing in it.
    onValueChanged: if (!inputFocused) text = fmt(value)

    component Stepper: LoomIconButton {
        visible: root.steppers
        buttonSize: Style.buttonHeightXS
        iconSize: Style.iconSizeMedium
        anchors.verticalCenter: parent.verticalCenter
    }
    leadingContent: root.steppers ? minus : null
    trailingContent: root.steppers || root.unit !== "" ? tail : null
    Component {
        id: minus
        Stepper { iconName: "remove"; Accessible.name: "Decrease"; enabled: root.enabled && root.value > root.from; onClicked: root.submit(root.value - root.step) }
    }
    Component {
        id: tail
        Row {
            LineText {
                visible: root.unit !== ""
                text: root.unit
                color: Style.onSurfaceVariant
                font.pixelSize: Style.fontSizeSmall
                anchors.verticalCenter: parent.verticalCenter
            }
            Stepper { iconName: "add"; Accessible.name: "Increase"; enabled: root.enabled && root.value < root.to; onClicked: root.submit(root.value + root.step) }
        }
    }
}
