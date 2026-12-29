import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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

    implicitHeight: content.implicitHeight + (compact ? Style.spacingL : (Style.spacingXL + Style.spacingS)) * 2
    radius: Style.cornerRadiusXL
    color: compact ? "transparent" : Style.hostChipSurface

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - (root.compact ? Style.spacingL : (Style.spacingXL + Style.spacingS)) * 2
        spacing: root.compact ? Style.spacingS : Style.spacingM
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.compact ? 48 : 72
            height: width
            radius: width / 2
            color: Style.secondaryContainer
            DIcon { anchors.centerIn: parent; name: root.icon; size: root.compact ? Style.iconSize : Style.iconSizeLarge; color: Style.onSecondaryContainer }
        }
        LineText {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.text
            font.pixelSize: root.compact ? Style.fontSizeLarge : Style.fontSizeXLarge
            wrapMode: Text.Wrap
        }
        LineText {
            visible: root.hint !== ""
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: root.hint
            color: Style.onSurfaceVariant
            wrapMode: Text.Wrap
        }
        LoomButton {
            visible: root.actionText !== ""
            anchors.horizontalCenter: parent.horizontalCenter
            variant: "tonal"
            text: root.actionText
            iconName: root.actionIcon
            onClicked: root.action()
        }
    }
}
