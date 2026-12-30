import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's document picker (popup_document_picker): the album's PDFs and other files, each row with its first page where the
// Core has one, its file name and relative path (or title and subtitle) and "Open file" (the Core's auxfile URL).
LoomDialog {
    id: root
    property var documents: []
    heading: documents.length === 1 ? "1 PDF" : documents.length + " PDFs"
    dialogWidth: 480
    bodySpacing: 2
    function openWith(docs) { documents = Ui.listOf(docs); open(); }
    Repeater {
        model: root.documents
        delegate: ListRow {
            id: row
            required property var modelData
            required property int index
            readonly property bool paged: page.status === Image.Ready
            width: parent.width
            height: paged ? 88 : 64
            first: index === 0
            last: index === root.documents.length - 1
            interactive: false
            Item {
                id: pic
                width: 52
                height: parent.height
                anchors.verticalCenter: parent.verticalCenter
                DIcon { anchors.centerIn: parent; visible: !row.paged; size: Style.iconSize; name: "picture_as_pdf"; color: Style.primary }
                Image {
                    id: page
                    anchors.centerIn: parent
                    width: 52; height: 68
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    mipmap: true
                    sourceSize.height: 200
                    source: row.modelData.preview ? Ui.imageSource(Roon.artUrl(row.modelData.preview, 0)) : ""
                    Rectangle {
                        anchors.centerIn: parent
                        visible: row.paged
                        width: page.paintedWidth; height: page.paintedHeight
                        color: "transparent"; border.width: 1; border.color: Style.outlineVariant
                    }
                }
            }
            Column {
                anchors.left: pic.right; anchors.leftMargin: Style.spacingM
                anchors.right: openBtn.left; anchors.rightMargin: Style.spacingS
                anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: row.modelData.fileName || row.modelData.title || ""; font.weight: Style.fontWeightMedium }
                LineText { width: parent.width; visible: text !== ""; text: row.modelData.relativePath || row.modelData.subtitle || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
            }
            LoomButton { id: openBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "Open file"; enabled: !!row.modelData.url; onClicked: Ui.openDocument(row.modelData.url, row.modelData.id) }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
