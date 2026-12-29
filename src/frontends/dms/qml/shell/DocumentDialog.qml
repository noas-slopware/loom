import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's document picker (popup_document_picker): the album's PDFs and other files, each row with
// its file name and relative path (or title and subtitle) and "Open file" (the Core's auxfile URL).
LoomDialog {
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
            spacing: Style.spacingM
            DIcon { size: Style.iconSize; name: "picture_as_pdf"; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
            Column {
                width: parent.width - 24 - openBtn.width - Style.spacingM * 2
                anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: modelData.fileName || modelData.title || "" }
                LineText { width: parent.width; visible: text !== ""; text: modelData.relativePath || modelData.subtitle || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            }
            LoomButton { id: openBtn; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "Open file"; enabled: !!modelData.url; anchors.verticalCenter: parent.verticalCenter; onClicked: Ui.openWeb(modelData.url) }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
