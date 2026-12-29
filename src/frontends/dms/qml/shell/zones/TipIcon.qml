import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// A small status icon with a hover tooltip (Roon's private badge and not-available marker).
Item {
    id: root
    property string name
    property string tip
    property color color: Style.onSurfaceVariant
    property real size: Style.iconSizeSmall
    width: size
    height: size
    DIcon { anchors.centerIn: parent; name: root.name; size: root.size; color: root.color; filled: true }
    MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
    Loader { active: root.tip !== "" && hover.containsMouse; sourceComponent: Item { LoomTooltip { target: root; text: root.tip } } }
    Accessible.role: Accessible.StaticText
    Accessible.name: tip
}
