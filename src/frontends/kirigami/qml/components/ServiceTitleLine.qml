import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// A track title with its marks right after it (E for explicit, the service mark, in library): the
// title elides first when the line is short, the marks always stay in view.
Item {
    id: root
    property string title
    property string service: "tidal"
    property bool explicitContent: false
    property bool tidal: false
    property bool inLibrary: false
    property bool showSourceMarks: true     // the TIDAL / library marks (a phone row leaves them out)
    property color textColor: Kirigami.Theme.textColor

    implicitHeight: label.implicitHeight
    implicitWidth: label.implicitWidth + marks.width + (marks.width > 0 ? Kirigami.Units.smallSpacing : 0)

    Controls.Label {
        id: label
        width: Math.min(implicitWidth, Math.max(0, root.width - marks.width - (marks.width > 0 ? Kirigami.Units.smallSpacing : 0)))
        text: root.title
        elide: Text.ElideRight
        color: root.textColor
    }
    Row {
        id: marks
        x: label.width + (width > 0 ? Kirigami.Units.smallSpacing : 0)
        anchors.verticalCenter: label.verticalCenter
        spacing: Kirigami.Units.smallSpacing
        ExplicitTag { visible: root.explicitContent; anchors.verticalCenter: parent.verticalCenter }
        ServiceMark {
            visible: root.tidal && root.showSourceMarks
            service: root.service
            size: Kirigami.Units.gridUnit * 0.8
            color: Kirigami.Theme.disabledTextColor
            anchors.verticalCenter: parent.verticalCenter
        }
        Kirigami.Icon {
            visible: root.inLibrary && root.showSourceMarks
            width: Kirigami.Units.iconSizes.small
            height: width
            source: "folder-music"
            color: Kirigami.Theme.disabledTextColor
            isMask: true
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
