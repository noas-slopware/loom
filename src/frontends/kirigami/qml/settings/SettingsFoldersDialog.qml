import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `dialog_settings_folders`: the Storage pane's "Folders" list and "Add folder" in a dialog. Roon opens it from
// the importer ("No import locations are available. Please add or enable one before importing.") and after a
// drag-and-drop import.
SheetDialog {
    id: root
    title: "Folders"
    preferredWidth: Kirigami.Units.gridUnit * 34
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]
    StorageSection { implicitWidth: Kirigami.Units.gridUnit * 34 }
}
