import QtQuick
import QtQuick.Controls.Basic
import Loom

// A page's loading state: the same tonal card as EmptyState with a busy indicator in the
// icon's place, so a page that is still loading and a page that is empty look alike.
Rectangle {
    id: root
    property string text: "Loading…"
    property bool running: true
    // compact: no card, a smaller indicator; for a dialog body or a short section.
    property bool compact: false

    implicitHeight: content.implicitHeight + (compact ? Ui.spacingL : Ui.spacingXXL) * 2
    radius: Theme.radius("xl")
    color: compact ? "transparent" : Theme.surfaceContainerLow
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - (root.compact ? Ui.spacingL : Ui.spacingXXL) * 2
        spacing: root.compact ? Ui.spacingS : Ui.spacingM
        BusyIndicator {
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.compact ? 32 : 48
            height: width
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
