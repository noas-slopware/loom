import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's album documents picker (popup_document_picker, albumdetails.broo:1481-1510), from the album's "1 PDF" /
// "N PDFs": one row per document (file name over its relative path, or title over subtitle) with "Open file", which
// opens the Core's /auxfile/ link. A chip on the album cover opens it (AlbumPage).
Item {
    id: root
    property var documents: []
    readonly property string label: documents.length === 1 ? "1 PDF" : documents.length + " PDFs"
    visible: documents.length > 0
    width: chip.width
    height: chip.height
    LoomChip { id: chip; iconName: "picture_as_pdf"; text: root.label; onClicked: picker.get().open() }
    Lazy {
        id: picker
        LoomDialog {
            id: picker
            heading: root.label
            Repeater {
                model: root.documents
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 64
                    first: index === 0
                    last: index === root.documents.length - 1
                    interactive: false
                    DIcon { id: di; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: "description"; color: Style.primary }
                    Column {
                        anchors.left: di.right; anchors.leftMargin: Style.spacingM
                        anchors.right: openBtn.left; anchors.rightMargin: Style.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        LineText { width: parent.width; text: modelData.fileName || modelData.title || ""; font.weight: Style.fontWeightMedium }
                        LineText { width: parent.width; text: modelData.relativePath || modelData.subtitle || ""; color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }
                    }
                    LoomButton { id: openBtn; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; variant: "tonal"; buttonHeight: Style.buttonHeightXS; text: "Open file"; onClicked: Ui.openExternal(modelData.url) }
                }
            }
            buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: picker.close() } ]
        }
    }
    function open() { picker.get().open(); }
}
