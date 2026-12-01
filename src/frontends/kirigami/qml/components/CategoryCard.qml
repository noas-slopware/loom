import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A Live Radio category card (Roon's `radio_category_mask` image with the name under it, the filter text highlighted).
// A click opens the category page.
Item {
    id: root
    property string imageKey
    property string title
    property string filter
    signal clicked

    implicitWidth: Kirigami.Units.gridUnit * 9
    implicitHeight: col.implicitHeight

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
    ColumnLayout {
        id: col
        width: parent.width
        spacing: Kirigami.Units.smallSpacing
        CoverImage {
            Layout.fillWidth: true
            Layout.preferredHeight: width * 0.62
            imageKey: root.imageKey
            requestSize: 360
            radius: Kirigami.Units.cornerRadius * 2
            fallbackIcon: "radio"
            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: Kirigami.Theme.textColor
                opacity: hover.hovered ? 0.06 : 0
            }
        }
        HighlightLabel {
            Layout.fillWidth: true
            plain: root.title
            filter: root.filter
            elide: Text.ElideRight
            font.weight: Font.DemiBold
        }
    }
    HoverHandler { id: hover }
}
