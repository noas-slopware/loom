import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "EditUtil.js" as U

// Roon's artist picker (popup_artist_picker, "Choose artist"): the people browser ordered by name with a text filter
// (editPicker {kind: "artists", filter} fills the model library:editPickerArtists), and "Create artist" for someone Roon
// doesn't have. chosen({id, name, oid, image}) is the pick; createRequested() asks the host for the create dialog.
SheetDialog {
    id: root
    signal chosen(var performer)
    signal createRequested()
    // Roon.library() is an invokable: it is asked again when the models change and when the picker opens.
    property var people: Roon.library("editPickerArtists")
    Connections { target: Roon; function onModelsChanged() { root.people = Roon.library("editPickerArtists"); } }

    function openFor() {
        filter.text = "";
        Roon.muse("editPicker", { kind: "artists", filter: "" });
        people = Roon.library("editPickerArtists");
        open();
    }

    title: "Choose artist"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Create artist"; icon.name: "list-add"; onTriggered: { root.close(); root.createRequested(); } },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.TextField {
            id: filter
            Layout.fillWidth: true
            placeholderText: "Filter"
            onTextEdited: ask.restart()
            Timer { id: ask; interval: 250; onTriggered: Roon.muse("editPicker", { kind: "artists", filter: filter.text.trim() }) }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 18
            clip: true
            model: root.people
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property int index
                required property string key
                required property string oid
                required property string name
                required property string image
                required property var subtitle
                width: ListView.view.width
                implicitHeight: Kirigami.Units.gridUnit * 3
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    PersonAvatar {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2
                        Layout.preferredHeight: Kirigami.Units.gridUnit * 2
                        name: row.name
                        imageKey: row.image
                        requestSize: 96
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: row.name; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: !!row.subtitle
                            text: row.subtitle || ""
                            elide: Text.ElideRight
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                        }
                    }
                }
                onClicked: { root.close(); root.chosen(U.performerOf({ key: row.key, name: row.name, oid: row.oid, image: row.image })); }
            }
            Controls.Label {
                anchors.centerIn: parent
                visible: list.count === 0
                text: root.people && root.people.loading ? "Loading…" : "No artists found."
                color: Kirigami.Theme.disabledTextColor
            }
        }
    }
}
