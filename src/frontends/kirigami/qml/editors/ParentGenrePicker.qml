import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's parent genre picker (dialog_edit_parent_genre): "Filter Roon genres" (placeholder "Genre"), the tree of genres indented by
// level (editPicker {kind: "genres", filter}), a tap sets the parent, "Make top-level genre" clears it. A genre can't be its own
// parent or sit under one of its subgenres: that answers with Roon's error. chosen(oid, name).
SheetDialog {
    id: root
    property string genre: ""             // the genre being edited
    property bool invalid: false
    signal chosen(string oid, string name)
    readonly property var picker: Roon.editPicker || ({})
    readonly property var items: picker.kind === "genres" ? (picker.items || []) : []

    function openFor(name) {
        genre = name;
        filter.text = "";
        invalid = false;
        Roon.muse("editPicker", { kind: "genres", filter: "" });
        open();
    }
    // The genre itself or anything below it (the parent chain of the item reaches the edited genre).
    function underSelf(item) {
        const byOid = {};
        for (const g of items)
            byOid[g.oid] = g;
        let g = item, guard = 0;
        while (g && guard++ < 64) {
            if (g.name === genre)
                return true;
            g = g.parent ? byOid[g.parent] : null;
        }
        return false;
    }
    function pick(item) {
        if (underSelf(item)) {
            invalid = true;
            return;
        }
        close();
        chosen(String(item.oid), item.name);
    }

    title: "Choose genre"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Make top-level genre"; icon.name: "go-top"; onTriggered: { root.close(); root.chosen("", ""); } },
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: "Filter Roon genres"; font.weight: Font.DemiBold }
        Controls.TextField {
            id: filter
            Layout.fillWidth: true
            placeholderText: "Genre"
            onTextEdited: ask.restart()
            Timer { id: ask; interval: 250; onTriggered: Roon.muse("editPicker", { kind: "genres", filter: filter.text.trim() }) }
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 16
            clip: true
            model: root.items
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                text: modelData.name
                leftPadding: Kirigami.Units.largeSpacing + (modelData.level || 0) * Kirigami.Units.gridUnit * 1.2
                font.weight: modelData.level === 0 ? Font.DemiBold : Font.Normal
                onClicked: root.pick(modelData)
            }
            Controls.BusyIndicator { anchors.centerIn: parent; visible: root.picker.loading === true && list.count === 0; running: visible }
        }
    }

    Kirigami.PromptDialog {
        title: "Error"
        subtitle: "A genre's parent can not be set to itself or one of its subgenres."
        visible: root.invalid
        standardButtons: Kirigami.Dialog.Ok
        onClosed: root.invalid = false
    }
}
