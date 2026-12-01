import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's popup_document_picker: the album's PDFs (booklets), one row each with its title and subtitle; a row opens the
// file the Core serves (`url`).
SheetDialog {
    id: root
    property var documents: []
    title: documents.length === 1 ? "1 PDF" : documents.length + " PDFs"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]
    ColumnLayout {
        spacing: 0
        Repeater {
            model: root.documents
            delegate: Controls.ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                enabled: !!modelData.url
                onClicked: Qt.openUrlExternally(modelData.url)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon { source: "application-pdf"; Layout.preferredWidth: Kirigami.Units.iconSizes.medium; Layout.preferredHeight: Kirigami.Units.iconSizes.medium }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: modelData.title || modelData.fileName || ""; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; visible: !!modelData.subtitle; text: modelData.subtitle || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont; elide: Text.ElideRight }
                    }
                    Controls.Label { text: "Open file"; color: Kirigami.Theme.linkColor }
                }
            }
        }
    }
}
