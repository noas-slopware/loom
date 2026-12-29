import QtQuick
import QtQuick.Templates as T
import qs.DCommon.Widgets

// The library's outlined DTextField plus what Loom's editors need: edited() for the user's own changes only (the
// library's textEdited() also reports text set by the program, which would send the Core edits nobody made), the
// keyboard a phone should show, and centred digits.
DTextField {
    id: root
    property int inputMethodHints: Qt.ImhNone
    property int horizontalAlignment: TextInput.AlignLeft
    readonly property T.TextField input: Array.from(children).find(c => c instanceof T.TextField) ?? null
    signal edited

    function focusAndSelect() { forceActiveFocus(); selectAll(); }

    outlined: true
    showPasswordToggle: echoMode === TextInput.Password
    // A hidden password is typed through the library's own input method field, which reports no edit.
    onTextEdited: if (imeShielded && inputFocused) edited()

    Connections { target: root.input; function onTextEdited() { root.edited(); } }
    Binding { target: root.input; property: "inputMethodHints"; value: root.inputMethodHints }
    Binding { target: root.input; property: "horizontalAlignment"; value: root.horizontalAlignment }
}
