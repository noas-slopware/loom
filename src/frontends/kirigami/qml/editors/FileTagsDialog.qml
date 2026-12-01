import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "File tags" dialog (dialog_file_tags). Placeholder until the wizard slice fills it.
SheetDialog {
    id: root
    property var tags: []
    function openFor(t, heading) {
        tags = t || [];
        open();
    }
    title: "File tags"
    standardButtons: Kirigami.Dialog.Close
    Controls.Label { text: root.tags.length + "" }
}
