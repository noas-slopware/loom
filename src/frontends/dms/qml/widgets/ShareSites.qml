import QtQuick
import Loom

// The Mastodon and Bluesky buttons of a share surface, in Ui.shareSites' order.
Repeater {
    id: root
    property real buttonWidth: 0   // 0: as wide as the label
    property real buttonHeight: Ui.buttonHeightS
    property string variant: "tonal"
    signal share(string site)
    model: Ui.shareSites
    delegate: DButton {
        required property var modelData
        width: root.buttonWidth > 0 ? root.buttonWidth : implicitWidth
        buttonHeight: root.buttonHeight
        variant: root.variant
        enabled: root.enabled
        iconSource: "qrc:/loom/icons/loom-" + modelData.id + "-symbolic.svg"
        text: modelData.name
        accessibleName: "Share on " + modelData.name
        onClicked: root.share(modelData.id)
    }
}
