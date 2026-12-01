import QtQuick
import Loom

// Roon's document picker (popup_document_picker): the album's PDFs and other files, each row with
// its file name and relative path (or title and subtitle) and "Open file" (the Core's auxfile URL).
DDialog {
    id: root
    property var documents: []
    heading: documents.length === 1 ? "1 PDF" : documents.length + " PDFs"
    dialogWidth: 460
    function openWith(docs) { documents = docs || []; open(); }
    Repeater {
        model: root.documents
        delegate: Row {
            required property var modelData
            width: parent.width
            spacing: Ui.spacingM
            DIcon { name: "picture_as_pdf"; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter }
            Column {
                width: parent.width - 24 - openBtn.width - Ui.spacingM * 2
                anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: modelData.fileName || modelData.title || "" }
                StyledText { width: parent.width; visible: text !== ""; text: modelData.relativePath || modelData.subtitle || ""; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            }
            DButton { id: openBtn; variant: "tonal"; buttonHeight: Ui.buttonHeightXS; text: "Open file"; enabled: !!modelData.url; anchors.verticalCenter: parent.verticalCenter; onClicked: Ui.openWeb(modelData.url) }
        }
    }
    buttons: [ DButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
