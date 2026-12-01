import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's role picker (popup_role_picker, "Choose role"): the credit roles with a "Filter" box; a tap chooses.
// editPicker {kind: "roles", filter} fills Roon.editPicker.items ({name, type}); chosen(name).
SheetDialog {
    id: root
    signal chosen(string role)
    readonly property var picker: Roon.editPicker || ({})
    readonly property var roles: picker.kind === "roles" ? (picker.items || []) : []

    function openFor() {
        filter.text = "";
        Roon.muse("editPicker", { kind: "roles", filter: "" });
        open();
    }

    title: "Choose role"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.TextField {
            id: filter
            Layout.fillWidth: true
            placeholderText: "Filter"
            onTextEdited: ask.restart()
            Timer { id: ask; interval: 250; onTriggered: Roon.muse("editPicker", { kind: "roles", filter: filter.text.trim() }) }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 18
            clip: true
            model: root.roles
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                text: modelData.name
                onClicked: { root.close(); root.chosen(modelData.name); }
            }
            Controls.BusyIndicator { anchors.centerIn: parent; visible: root.picker.loading === true && list.count === 0; running: visible }
        }
    }
}
