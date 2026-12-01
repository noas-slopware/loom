import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's artist picker (`popup_artist_picker`, DT-86), for the metadata editors to choose or create an artist: a "Filter" field
// (focused on show), the matching performers (artistPicker {filter} fills Roon.artistPicker.rows) and a "Create artist" entry
// for the typed name. Mount it in an editor and call openPicker(); it emits picked(row) with {key, oid, name, image} or
// createRequested(name).
SheetDialog {
    id: root
    readonly property var picker: Roon.artistPicker || ({})
    readonly property var rows: picker.rows || []
    readonly property string typed: field.text.trim()
    signal picked(var row)
    signal createRequested(string name)

    title: "Artist"
    standardButtons: Kirigami.Dialog.NoButton
    preferredWidth: Kirigami.Units.gridUnit * 24
    function openPicker() { field.text = ""; open(); field.forceActiveFocus(); }
    onClosed: Roon.muse("artistPickerClear", {})
    // Screenshot hook.
    function shotFilter(text) { openPicker(); field.text = text || "pet"; ask.restart(); }
    Timer { id: ask; interval: 250; onTriggered: if (root.typed !== "") Roon.muse("artistPicker", { filter: root.typed }); else Roon.muse("artistPickerClear", {}) }

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Kirigami.SearchField {
            id: field
            Layout.fillWidth: true
            placeholderText: "Filter"
            onTextEdited: ask.restart()
        }
        Controls.BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !!root.picker.loading; running: visible }
        Repeater {
            model: root.rows
            delegate: Controls.ItemDelegate {
                id: pickRow
                required property var modelData
                Layout.fillWidth: true
                onClicked: { root.picked(pickRow.modelData); root.close(); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    PersonAvatar {
                        Layout.preferredWidth: Kirigami.Units.gridUnit * 2.4
                        Layout.preferredHeight: Layout.preferredWidth
                        name: pickRow.modelData.name || ""
                        imageKey: pickRow.modelData.image || ""
                        requestSize: 96
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: pickRow.modelData.name || ""; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; visible: !!pickRow.modelData.subtitle; text: pickRow.modelData.subtitle || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont; elide: Text.ElideRight }
                    }
                }
            }
        }
        Controls.ItemDelegate {
            Layout.fillWidth: true
            visible: root.typed !== ""
            icon.name: "list-add"
            text: "Create artist “" + root.typed + "”"
            onClicked: { root.createRequested(root.typed); root.close(); }
        }
    }
}
