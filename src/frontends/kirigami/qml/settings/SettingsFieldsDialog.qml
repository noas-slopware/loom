import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A small form dialog for Settings: one or two text fields, an accept button, Cancel, and an
// optional extra button on the side (Clear, Disable, Delete profile).
Kirigami.Dialog {
    id: root
    property string message
    property string label1
    property alias value1: field1.text
    property bool second: false
    property string label2
    property alias value2: field2.text
    property bool secret2: false
    property string acceptText: "Save"
    property string acceptIcon: "dialog-ok"
    property bool needFirst: true
    property string extraText
    property string extraIcon: "edit-clear"
    property bool extraVisible: extraText !== ""
    signal submitted(string first, string second)
    signal extra

    function submit() {
        if (root.needFirst && field1.text.trim() === "")
            return;
        root.submitted(field1.text.trim(), field2.text.trim());
        root.close();
    }

    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            visible: root.extraVisible
            text: root.extraText
            icon.name: root.extraIcon
            onTriggered: { root.extra(); root.close(); }
        },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: root.acceptText
            icon.name: root.acceptIcon
            enabled: !root.needFirst || field1.text.trim() !== ""
            onTriggered: root.submit()
        }
    ]
    onOpened: { field1.forceActiveFocus(); field1.selectAll(); }

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label {
            visible: root.message !== ""
            Layout.fillWidth: true
            Layout.maximumWidth: Kirigami.Units.gridUnit * 22
            text: root.message
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label { text: root.label1; visible: root.label1 !== ""; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField { id: field1; Layout.fillWidth: true; onAccepted: root.submit() }
        Controls.Label { text: root.label2; visible: root.second; Layout.topMargin: Kirigami.Units.smallSpacing; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
        Controls.TextField {
            id: field2
            visible: root.second
            Layout.fillWidth: true
            echoMode: root.secret2 ? TextInput.Password : TextInput.Normal
            onAccepted: root.submit()
        }
    }
}
