import QtQuick
import Loom
import qs.DCommon.Common

// An applied Focus value, as Roon shows it next to the heart: "+ 25 Most played ✕".
// The sign toggles between keeping (+) and leaving out (−) those albums; ✕ removes it.
Rectangle {
    id: root
    property string text
    property bool exclude: false
    property bool canExclude: true
    signal toggled
    signal removed
    readonly property color contentColor: exclude ? Style.onErrorContainer : Style.onSecondaryContainer

    implicitHeight: Style.buttonHeightXS
    implicitWidth: row.implicitWidth + Style.spacingXS * 2
    radius: Style.fullRadius(width, height)
    color: exclude ? Style.errorContainer : Style.secondaryContainer

    Row {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        x: Style.spacingXS
        spacing: Style.spacingXS
        LoomIconButton {
            buttonSize: 24; iconSize: Style.iconSizeSmall; iconColor: root.contentColor
            anchors.verticalCenter: parent.verticalCenter
            iconName: root.exclude ? "remove" : "add"
            tooltipText: !root.canExclude ? "" : root.exclude ? "Include" : "Exclude"
            enabled: root.canExclude
            onClicked: root.toggled()
        }
        LineText { text: root.text; anchors.verticalCenter: parent.verticalCenter; color: root.contentColor; font.weight: Style.fontWeightMedium }
        LoomIconButton {
            buttonSize: 24; iconSize: Style.iconSizeSmall; iconColor: root.contentColor
            anchors.verticalCenter: parent.verticalCenter
            iconName: "close"; tooltipText: "Remove"
            onClicked: root.removed()
        }
    }
}
