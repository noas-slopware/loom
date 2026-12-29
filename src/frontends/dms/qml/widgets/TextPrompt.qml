import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Ask for one line of text (a preset name, a folder name, a URL): heading, optional message,
// a field, Cancel and a confirm button. An empty answer shows `emptyError` and stays open.
LoomDialog {
    id: root
    property string message
    property string label
    property string confirmText: "Save"
    property string emptyError
    property string errorText
    property bool allowEmpty: false
    signal accepted(string text)

    function ask(initial) {
        errorText = "";
        field.text = initial || "";
        open();
        field.focusAndSelect();
    }
    function submit() {
        const t = field.text.trim();
        if (t === "" && !allowEmpty) {
            errorText = emptyError || "";
            return;
        }
        close();
        accepted(t);
    }
    onOpened: field.focusAndSelect()

    LineText {
        visible: root.message !== ""
        width: parent.width
        text: root.message
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    LoomTextField {
        id: field
        width: parent.width
        labelText: root.label
        isError: root.errorText !== ""
        supportingText: root.errorText
        onAccepted: root.submit()
        onEdited: root.errorText = ""
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: root.confirmText; onClicked: root.submit() }
    ]
}
