import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// The library's DIconButton, always as wide as it is high, with what Loom adds: a round Core picture in place of the icon
// (the profile button), and on compact windows a touch area of 44 px each way around the same look.
DIconButton {
    id: root
    // Drawn in the icon's place, 4 px larger; the icon shows until the picture has loaded.
    property string imageKey: ""
    property string placeholderIcon: ""

    width: buttonSize
    iconName: picture.item && picture.item.ready ? "" : placeholderIcon
    TouchArea { button: root }
    TooltipOnce { button: root }

    Loader {
        id: picture
        active: root.imageKey !== ""
        visible: !!item && item.ready
        anchors.centerIn: parent
        width: root.iconSize + 4
        height: width
        sourceComponent: CoverArt {
            circle: true
            requestSize: 64
            imageKey: root.imageKey
            placeholderIcon: root.placeholderIcon
            opacity: root.enabled ? 1 : 0.38
        }
    }
}
