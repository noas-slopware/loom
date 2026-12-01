import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `popup_document_picker`: the album's PDFs and files (`album.documents`), a row each with its name and path and an
// "Open file" button that opens the Core's /auxfile/<id> URL.
SheetDialog {
    id: root
    property var documents: []

    title: documents.length === 1 ? "1 PDF" : documents.length + " PDFs"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.Close
    padding: 0

    ListView {
        implicitHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 20)
        clip: true
        model: root.documents
        delegate: Controls.ItemDelegate {
            id: row
            required property var modelData
            width: ListView.view.width
            hoverEnabled: false
            down: false
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.fileName || row.modelData.title || ""; elide: Text.ElideMiddle }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: row.modelData.relativePath || row.modelData.subtitle || ""
                        elide: Text.ElideMiddle
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.Button {
                    text: "Open file"
                    icon.name: "document-open"
                    onClicked: Qt.openUrlExternally(row.modelData.url)
                }
            }
        }
    }
}
