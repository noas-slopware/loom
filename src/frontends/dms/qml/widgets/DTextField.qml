import QtQuick
import Loom

// A filled text field (M3 filled, corner XS, 48 high), the one the DMS dialogs use.
// `text` is the current value; accepted() on Enter, edited() while typing.
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder
    property string label
    property bool password: false
    property bool error: false
    property alias inputItem: input
    property alias validator: input.validator
    property alias inputMethodHints: input.inputMethodHints
    property int horizontalAlignment: TextInput.AlignLeft
    signal accepted
    signal edited

    function focusAndSelect() { input.forceActiveFocus(); input.selectAll(); }

    implicitWidth: 240
    implicitHeight: 48
    radius: Theme.radius("xs")
    color: Theme.surfaceContainerHighest
    border.width: input.activeFocus || root.error ? 2 : 0
    border.color: root.error ? Theme.error : Theme.primary
    Accessible.role: Accessible.EditableText
    Accessible.name: label || placeholder

    StyledText {
        visible: root.label !== "" && input.text === ""
        anchors.fill: input
        text: root.label || root.placeholder
        color: Theme.onSurfaceVariant
        font.pixelSize: Ui.fontSizeLarge
    }
    StyledText {
        visible: root.label === "" && root.placeholder !== "" && input.text === ""
        anchors.fill: input
        text: root.placeholder
        color: Theme.withAlpha(Theme.onSurfaceVariant, 0.7)
        font.pixelSize: Ui.fontSizeLarge
    }
    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: Ui.spacingL
        anchors.rightMargin: Ui.spacingL
        verticalAlignment: TextInput.AlignVCenter
        horizontalAlignment: root.horizontalAlignment
        echoMode: root.password ? TextInput.Password : TextInput.Normal
        font.family: Theme.fontFamily
        font.pixelSize: Ui.fontSizeLarge
        color: Theme.onSurface
        clip: true
        selectByMouse: true
        selectionColor: Theme.withAlpha(Theme.primary, 0.3)
        selectedTextColor: Theme.onSurface
        onAccepted: root.accepted()
        onTextEdited: root.edited()
    }
}
