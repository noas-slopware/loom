import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's gallery strip right of the cover (fullscreen_nowplaying_documents_panel): an up arrow, the album's
// images as thumbnails, a down arrow, and the "1 PDF" / "<n> PDFs" button that opens the booklets. A thumbnail
// (or an arrow) shows that image on the cover and stops the cover's rotation.
// images: [{ id, url }] (Roon.albumImages), documents: [{ title, subtitle, url }].
ColumnLayout {
    id: root
    property var images: []
    property var documents: []
    property int current: -1                 // the image on the cover, -1 = the cover itself
    property int maxShown: 4
    property bool thumbs: true               // false on a phone: only the PDF button
    property int first: 0
    signal picked(int index)
    signal openDocuments

    spacing: Kirigami.Units.smallSpacing
    onCurrentChanged: {
        if (current < first) first = Math.max(0, current);
        else if (current >= first + maxShown) first = Math.max(0, current - maxShown + 1);
    }

    Controls.ToolButton {
        Layout.alignment: Qt.AlignHCenter
        visible: root.thumbs && root.images.length > 1
        icon.name: "go-up"
        text: "Previous image"
        display: Controls.AbstractButton.IconOnly
        onClicked: root.picked(root.current <= 0 ? root.images.length - 1 : root.current - 1)
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
    }
    Repeater {
        model: root.thumbs && root.images.length > 1 ? root.images.slice(root.first, root.first + root.maxShown) : []
        delegate: Rectangle {
            required property var modelData
            required property int index
            readonly property int at: root.first + index
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.gridUnit * 3.5
            Layout.preferredHeight: Layout.preferredWidth
            radius: Kirigami.Units.cornerRadius
            color: Qt.alpha(Kirigami.Theme.textColor, 0.08)
            clip: true
            border.width: root.current === at ? 2 : 0
            border.color: Kirigami.Theme.highlightColor
            Image {
                anchors.fill: parent
                source: modelData.url ? modelData.url + "?scale=160sq" : ""
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                sourceSize.width: 160
                sourceSize.height: 160
            }
            TapHandler { onTapped: root.picked(parent.at) }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
    }
    Controls.ToolButton {
        Layout.alignment: Qt.AlignHCenter
        visible: root.thumbs && root.images.length > 1
        icon.name: "go-down"
        text: "Next image"
        display: Controls.AbstractButton.IconOnly
        onClicked: root.picked(root.current + 1 >= root.images.length ? 0 : root.current + 1)
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: text
    }
    Controls.Button {
        Layout.alignment: Qt.AlignHCenter
        visible: root.documents.length > 0
        flat: true
        icon.name: "application-pdf"
        text: root.documents.length === 1 ? "1 PDF" : root.documents.length + " PDFs"
        onClicked: root.openDocuments()
    }
}
