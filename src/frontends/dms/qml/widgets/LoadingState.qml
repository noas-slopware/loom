import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A page's loading state: the same tonal card as EmptyState with a busy indicator in the
// icon's place, so a page that is still loading and a page that is empty look alike.
Rectangle {
    id: root
    property string text: "Loading…"
    property bool running: true
    // compact: no card, a smaller indicator; for a dialog body or a short section.
    property bool compact: false

    implicitHeight: content.implicitHeight + (compact ? Style.spacingL : (Style.spacingXL + Style.spacingS)) * 2
    radius: Style.cornerRadiusXL
    color: compact ? "transparent" : Style.hostChipSurface
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - (root.compact ? Style.spacingL : (Style.spacingXL + Style.spacingS)) * 2
        spacing: root.compact ? Style.spacingS : Style.spacingM
        DLoadingIndicator {
            visible: running
            anchors.horizontalCenter: parent.horizontalCenter
            size: root.compact ? 32 : 48
            running: root.visible && root.running
        }
        LineText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            color: Style.onSurfaceVariant
        }
    }
}
