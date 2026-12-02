import QtQuick
import Loom

// An empty page's card (Roon: a big icon over one line, "You have no tags"): a tonal
// surface with the icon in a 72 px circle, the line under it, an optional hint and action.
Rectangle {
    id: root
    property string icon: "info"
    property string text
    property string hint
    property string actionText
    property string actionIcon
    // compact: no card, a smaller icon; for a dialog body or a short section.
    property bool compact: false
    signal action

    implicitHeight: content.implicitHeight + (compact ? Ui.spacingL : Ui.spacingXXL) * 2
    radius: Theme.radius("xl")
    color: compact ? "transparent" : Theme.surfaceContainerLow

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - (root.compact ? Ui.spacingL : Ui.spacingXXL) * 2
        spacing: root.compact ? Ui.spacingS : Ui.spacingM
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.compact ? 48 : 72
            height: width
            radius: width / 2
            color: Theme.secondaryContainer
            DIcon { anchors.centerIn: parent; name: root.icon; size: root.compact ? Ui.iconSize : Ui.iconSizeLarge; color: Theme.onSecondaryContainer }
        }
        StyledText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            font.pixelSize: root.compact ? Ui.fontSizeLarge : Ui.fontSizeXLarge
            wrapMode: Text.Wrap
        }
        StyledText {
            visible: root.hint !== ""
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.hint
            color: Theme.onSurfaceVariant
            wrapMode: Text.Wrap
        }
        DButton {
            visible: root.actionText !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            variant: "tonal"
            text: root.actionText
            iconName: root.actionIcon
            onClicked: root.action()
        }
    }
}
