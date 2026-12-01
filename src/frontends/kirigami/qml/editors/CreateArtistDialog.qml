import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Create artist" (popup_create_artist): a name, "Create" / "Cancel". The artist is made in the editor (a PerformerEdit
// with a temporary id in the same save); created(name) hands the name back. An empty name is "Invalid artist name".
SheetDialog {
    id: root
    signal created(string name)
    property bool bad: false

    function openFor() {
        field.text = "";
        bad = false;
        open();
        field.forceActiveFocus();
    }
    function create() {
        const n = field.text.trim();
        if (n === "") {
            bad = true;
            return;
        }
        close();
        created(n);
    }

    title: "Create artist"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Create"; icon.name: "list-add"; onTriggered: root.create() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: "Name"; font.weight: Font.DemiBold }
        Controls.TextField {
            id: field
            Layout.fillWidth: true
            onTextEdited: root.bad = false
            onAccepted: root.create()
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.bad
            text: "Invalid artist name"
            color: Kirigami.Theme.negativeTextColor
        }
    }
}
