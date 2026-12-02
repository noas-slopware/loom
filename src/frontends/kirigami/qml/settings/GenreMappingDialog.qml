import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Edit genre mapping" (dialog_edit_genre_mapping) for one genre from the files: "Hide", "Set to default" (when
// the row is edited), "Filter Roon genres" over the genre tree (editPicker kind genres, each subgenre under its parent),
// "Select genre above" until one is chosen, "Save" and "Cancel". Calls: genreMappingSet {fileGenre, genre},
// genreMappingHide {fileGenre}, genreMappingReset {fileGenre, genre}; loomd then sends the mappings again.
SheetDialog {
    id: root
    // A libraryMappings.genres row: {fileGenre, genre: {oid, name, isDefault, level} | null, hidden, edited}.
    property var row: ({})
    property string chosen: ""
    // "", "Removing" (Hide, Set to default) or "Saving": until loomd answers with the new mappings.
    property string busyText: ""
    readonly property bool genrePicker: Roon.editPicker.kind === "genres"
    readonly property var tree: genrePicker ? (Roon.editPicker.items || []) : []
    readonly property bool loading: genrePicker && !!Roon.editPicker.loading

    function openFor(r) {
        row = r;
        chosen = "";
        busyText = "";
        filterField.text = "";
        Roon.muse("editPicker", { kind: "genres", filter: "" });
        open();
    }
    function send(op, extra) {
        busyText = op === "genreMappingSet" ? "Saving" : "Removing";
        const args = Object.assign({ fileGenre: row.fileGenre }, extra || {});
        Roon.muse(op, args);
        failSafe.restart();
    }

    title: "Edit genre mapping"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; enabled: root.busyText === ""; onTriggered: root.close() },
        Kirigami.Action { text: "Save"; icon.name: "document-save"; enabled: root.busyText === "" && root.chosen !== ""; onTriggered: root.send("genreMappingSet", { genre: root.chosen }) }
    ]
    onClosed: Roon.muse("editPickerClear")

    Connections {
        target: Roon
        function onLibraryMappingsChanged() { if (root.busyText !== "") { failSafe.stop(); root.busyText = ""; root.close(); } }
    }
    // loomd reports a failed call as a message and sends no new list: do not leave the dialog busy for good.
    Timer { id: failSafe; interval: 10000; onTriggered: root.busyText = "" }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Layout.preferredWidth: Kirigami.Units.gridUnit * 24
        Controls.Label {
            Layout.fillWidth: true
            text: root.row.fileGenre || ""
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Kirigami.Units.largeSpacing
            Controls.Button {
                text: "Hide"
                icon.name: "view-hidden"
                enabled: root.busyText === "" && !root.row.hidden
                onClicked: root.send("genreMappingHide")
            }
            Controls.Button {
                visible: !!root.row.edited
                flat: true
                text: "Set to default"
                icon.name: "edit-undo"
                enabled: root.busyText === ""
                onClicked: root.send("genreMappingReset", { genre: root.row.genre ? root.row.genre.name : null })
            }
            Item { Layout.fillWidth: true }
            RowLayout {
                visible: root.busyText !== ""
                spacing: Kirigami.Units.smallSpacing
                Controls.BusyIndicator { running: parent.visible; Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium; Layout.preferredHeight: Layout.preferredWidth }
                Controls.Label { text: root.busyText; color: Kirigami.Theme.disabledTextColor }
            }
        }
        Kirigami.SearchField {
            id: filterField
            Layout.fillWidth: true
            placeholderText: "Filter Roon genres"
            onTextChanged: Roon.muse("editPicker", { kind: "genres", filter: text.trim() })
        }
        Controls.ScrollView {
            Layout.fillWidth: true
            Layout.preferredHeight: Kirigami.Units.gridUnit * 14
            clip: true
            ListView {
                id: treeView
                currentIndex: -1
                // Each new model (a JS array is a new model on every update) makes ListView's row 0 current again and gives it the
                // page's focus (Qt::OtherFocusReason), which Breeze draws as the focus highlight, so it looks selected: take both back.
                onModelChanged: { if (currentItem) currentItem.focus = false; currentIndex = -1; }
                model: root.tree
                boundsBehavior: Flickable.StopAtBounds
                delegate: Controls.ItemDelegate {
                    id: g
                    required property var modelData
                    width: ListView.view.width
                    highlighted: root.chosen === modelData.name
                    leftPadding: Kirigami.Units.largeSpacing + Math.max(0, (modelData.level || 1) - 1) * Kirigami.Units.gridUnit * 1.2
                    text: modelData.name
                    onClicked: root.chosen = modelData.name
                }
                Controls.BusyIndicator { anchors.centerIn: parent; running: root.loading; visible: running }
                Kirigami.PlaceholderMessage {
                    anchors.centerIn: parent
                    width: parent.width - Kirigami.Units.gridUnit * 2
                    visible: !root.loading && root.tree.length === 0
                    text: "No genres match."
                }
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            text: root.chosen !== "" ? root.row.fileGenre + "  →  " + root.chosen : "Select genre above"
            color: root.chosen !== "" ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            elide: Text.ElideRight
        }
    }
}
