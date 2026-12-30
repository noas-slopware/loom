import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `popup_document_picker`: the album's PDFs and files (`album.documents`), a row each with its first page where the Core has
// one, its name and path and an "Open file" button that opens the Core's /auxfile/<id> URL. The album page and Now playing open it.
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
                Item {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3
                    Layout.preferredHeight: first.status === Image.Ready ? Kirigami.Units.gridUnit * 4 : Kirigami.Units.iconSizes.medium
                    Kirigami.Icon {
                        anchors.centerIn: parent
                        visible: first.status !== Image.Ready
                        width: Kirigami.Units.iconSizes.medium
                        height: width
                        source: "application-pdf"
                    }
                    Image {
                        id: first
                        anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        mipmap: true
                        sourceSize.height: 300
                        source: {
                            Roon.artBase;   // as in CoverImage
                            return row.modelData.preview ? Roon.artUrl(row.modelData.preview, 0) : "";
                        }
                        // A white page on a white dialog.
                        Rectangle {
                            anchors.centerIn: parent
                            visible: first.status === Image.Ready
                            width: first.paintedWidth
                            height: first.paintedHeight
                            color: "transparent"
                            border.width: 1
                            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.25)
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: row.modelData.fileName || row.modelData.title || ""; elide: Text.ElideMiddle }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: row.modelData.relativePath || row.modelData.subtitle || ""
                        elide: Text.ElideMiddle
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                    }
                }
                Controls.Button {
                    text: "Open file"
                    icon.name: "document-open"
                    enabled: !!row.modelData.url
                    onClicked: Ui.openDocument(row.modelData.url, row.modelData.id)
                }
            }
        }
    }
}
