import QtQuick
import QtQuick.Controls.Basic
import Loom

// A page's loading state: the same tonal card as EmptyState with a busy indicator in the
// icon's place, so a page that is still loading and a page that is empty look alike.
Rectangle {
    id: root
    property string text: "Loading…"
    property bool running: true

    implicitHeight: content.implicitHeight + Ui.spacingXXL * 2
    radius: Theme.radius("xl")
    color: Theme.surfaceContainerLow
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - Ui.spacingXXL * 2
        spacing: Ui.spacingM
        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 48
            height: 48
            running: root.visible && root.running
        }
        StyledText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            color: Theme.onSurfaceVariant
        }
    }
}
