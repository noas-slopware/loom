import QtQuick
import Loom
import qs.DCommon.Common

// The Mastodon and Bluesky buttons of a share surface, in Ui.shareSites' order.
Repeater {
    id: root
    property real buttonWidth: 0   // 0: as wide as the label
    property real buttonHeight: Style.buttonHeightS
    property string variant: "tonal"
    signal share(string site)
    model: Ui.shareSites
    delegate: LoomButton {
        required property var modelData
        width: root.buttonWidth > 0 ? root.buttonWidth : implicitWidth
        buttonHeight: root.buttonHeight
        variant: root.variant
        enabled: root.enabled
        iconName: "share"   // holds the place of the glyph below
        iconColor: "transparent"
        text: modelData.name
        Accessible.name: "Share on " + modelData.name
        onClicked: root.share(modelData.id)
        SymbolicIcon {
            x: (parent.width - parent.implicitWidth) / 2 + parent.horizontalPadding
            anchors.verticalCenter: parent.verticalCenter
            source: "qrc:/loom/icons/loom-" + modelData.id + "-symbolic.svg"
            size: parent.iconSize
            color: parent.contentColor
        }
    }
}
