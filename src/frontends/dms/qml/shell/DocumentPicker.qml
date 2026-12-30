import QtQuick
import Loom

// The chip on the album cover, "1 PDF" / "N PDFs" (popup_document_picker, albumdetails.broo:1481-1510): it opens the album's
// documents (DocumentDialog).
Item {
    id: root
    property var documents: []
    readonly property string label: documents.length === 1 ? "1 PDF" : documents.length + " PDFs"
    visible: documents.length > 0
    width: chip.width
    height: chip.height
    LoomChip { id: chip; iconName: "picture_as_pdf"; text: root.label; onClicked: root.open() }
    Lazy { id: picker; DocumentDialog {} }
    function open() { picker.get().openWith(documents); }
}
