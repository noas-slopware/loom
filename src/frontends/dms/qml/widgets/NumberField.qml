import QtQuick
import Loom

// A number input with − and + steppers and a unit, clamped to from..to. `value` is what the
// caller says (a binding to the Core's value); commit(v) asks for a change, a typed value goes
// out on Enter or when focus leaves.
Rectangle {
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

    implicitWidth: 148
    implicitHeight: 40
    radius: Theme.radius("xs")
    color: Theme.surfaceContainerHighest
    border.width: input.activeFocus ? 2 : 0
    border.color: Theme.primary
    Accessible.role: Accessible.SpinBox

    DIcon {
        id: minus
        visible: root.steppers
        anchors.left: parent.left
        anchors.leftMargin: Ui.spacingXS
        anchors.verticalCenter: parent.verticalCenter
        name: "remove"
        size: Ui.iconSizeMedium
        opacity: root.value > root.from ? 1 : 0.38
        MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: root.submit(root.value - root.step) }
    }
    DIcon {
        id: plus
        visible: root.steppers
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingXS
        anchors.verticalCenter: parent.verticalCenter
        name: "add"
        size: Ui.iconSizeMedium
        opacity: root.value < root.to ? 1 : 0.38
        MouseArea { anchors.fill: parent; anchors.margins: -6; cursorShape: Qt.PointingHandCursor; onClicked: root.submit(root.value + root.step) }
    }
    Row {
        anchors.centerIn: parent
        spacing: 3
        TextInput {
            id: input
            width: Math.max(24, contentWidth + 4)
            text: root.fmt(root.value)
            horizontalAlignment: TextInput.AlignRight
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeMedium
            color: Theme.onSurface
            selectByMouse: true
            inputMethodHints: Qt.ImhFormattedNumbersOnly
            validator: RegularExpressionValidator { regularExpression: /^-?[0-9]*[.,]?[0-9]*$/ }
            onAccepted: { root.submit(parseFloat(text.replace(",", "."))); focus = false; }
            onActiveFocusChanged: if (!activeFocus) { const v = parseFloat(text.replace(",", ".")); if (isFinite(v) && Math.abs(v - root.value) > 1e-9) root.submit(v); else text = root.fmt(root.value); }
        }
        StyledText {
            visible: root.unit !== ""
            text: root.unit
            color: Theme.onSurfaceVariant
            font.pixelSize: Ui.fontSizeSmall
            anchors.verticalCenter: parent.verticalCenter
        }
    }
    // The shown text follows the value unless the user is typing in it.
    onValueChanged: if (!input.activeFocus) input.text = fmt(value)
}
