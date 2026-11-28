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
    signal action

    implicitHeight: content.implicitHeight + Ui.spacingXXL * 2
    radius: Theme.radius("xl")
    color: Theme.surfaceContainerLow

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - Ui.spacingXXL * 2
        spacing: Ui.spacingM
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 72
            height: 72
            radius: 36
            color: Theme.secondaryContainer
            DIcon { anchors.centerIn: parent; name: root.icon; size: Ui.iconSizeLarge; color: Theme.onSecondaryContainer }
        }
        StyledText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            font.pixelSize: Ui.fontSizeXLarge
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
