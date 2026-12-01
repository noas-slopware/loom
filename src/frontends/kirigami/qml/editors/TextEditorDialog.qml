import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's text editor (dialog_texteditor): a multi-line box with the title the caller gives ("Description"), "Save" (hands the text
// back unless it is unchanged) and "Cancel" (asks first when the text changed).
SheetDialog {
    id: root
    property string original: ""
    property bool asking: false
    signal saved(string text)
    readonly property bool changed: area.text !== original

    function openFor(heading, text) {
        title = heading;
        original = text || "";
        area.text = original;
        asking = false;
        open();
        area.forceActiveFocus();
    }
    function cancel() {
        if (changed) asking = true;
        else close();
    }

    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    closePolicy: root.changed ? Controls.Popup.NoAutoClose : (Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside)
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.cancel() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: root.changed
            onTriggered: { const t = area.text; root.close(); root.saved(t); }
        }
    ]

    ColumnLayout {
    Controls.TextArea {
        id: area
        Layout.fillWidth: true
        Layout.preferredHeight: Kirigami.Units.gridUnit * 12
        wrapMode: TextEdit.Wrap
    }
    }

    Kirigami.PromptDialog {
        title: "Confirm"
        subtitle: "Are you sure you want to leave without saving your changes?"
        visible: root.asking
        standardButtons: Kirigami.Dialog.Yes | Kirigami.Dialog.No
        onAccepted: { root.asking = false; root.close(); }
        onClosed: root.asking = false
    }
}
