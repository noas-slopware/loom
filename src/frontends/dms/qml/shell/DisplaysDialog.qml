import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Displays picker (from the volume popup): activate or stop any ZoneDisplay
// (Web display, Chromecast) for the current zone, plus the Core's Web display URL.
Popup {
    id: root
    modal: true
    dim: true
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: Math.min(500, parent ? parent.width - 48 : 500)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
        NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
    }
    exit: Transition { NumberAnimation { property: "opacity"; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects } }

    readonly property var zone: Roon.currentZone

    contentItem: Column {
        spacing: Ui.spacingL
        Column {
            width: parent.width
            spacing: Ui.spacingXS
            StyledText { text: "Displays"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText {
                width: parent.width
                visible: !!root.zone.name
                text: "Send now playing from " + (root.zone.name || "") + " to a display."
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }
        StyledText {
            visible: (Roon.displays || []).length === 0
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: Theme.onSurfaceVariant
            text: "No displays found. Open the Web display URL below in a browser or enable a Chromecast in Roon."
        }
        Column {
            visible: (Roon.displays || []).length > 0
            width: parent.width
            spacing: 2
            Repeater {
                id: dispRep
                model: Roon.displays || []
                delegate: ListRow {
                    id: dr
                    required property var modelData
                    required property int index
                    width: parent.width
                    height: 72
                    first: index === 0
                    last: index === dispRep.count - 1
                    restColor: Theme.surfaceContainerLow
                    selected: !!modelData.activeOnCurrent
                    onClicked: Roon.setDisplayActive(modelData.oid, !modelData.activeOnCurrent)
                    DIcon {
                        id: di
                        anchors.verticalCenter: parent.verticalCenter
                        name: dr.modelData.type === "Chromecast" ? "cast" : "tv"
                        color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                    }
                    Column {
                        anchors.left: di.right
                        anchors.leftMargin: Ui.spacingM
                        anchors.right: dsw.left
                        anchors.rightMargin: Ui.spacingM
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText {
                            width: parent.width
                            text: dr.modelData.name
                            font.pixelSize: Ui.fontSizeLarge
                            font.weight: Ui.fontWeightMedium
                            color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurface
                        }
                        StyledText {
                            width: parent.width
                            text: dr.modelData.activeOnCurrent ? "Showing now · " + dr.modelData.type
                                : dr.modelData.activeZoneName ? "Showing " + dr.modelData.activeZoneName + " · " + dr.modelData.type
                                : dr.modelData.type
                            font.pixelSize: Ui.fontSizeSmall
                            color: dr.selected ? Theme.onSecondaryContainer : Theme.onSurfaceVariant
                        }
                    }
                    DToggle {
                        id: dsw
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: !!dr.modelData.activeOnCurrent
                        onToggled: on => Roon.setDisplayActive(dr.modelData.oid, on)
                    }
                }
            }
        }
        ListRow {
            visible: Roon.webDisplayUrl !== ""
            width: parent.width
            height: 72
            first: true
            last: true
            interactive: false
            restColor: Theme.surfaceContainerLow
            Column {
                anchors.left: parent.left
                anchors.right: openBtn.left
                anchors.rightMargin: Ui.spacingM
                anchors.verticalCenter: parent.verticalCenter
                StyledText { text: "Web display URL"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                StyledText { width: parent.width; text: Roon.webDisplayUrl; font.weight: Ui.fontWeightMedium }
            }
            DButton {
                id: openBtn
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                variant: "tonal"
                iconName: "open_in_new"
                text: "Open"
                buttonHeight: Ui.buttonHeightXS
                onClicked: Qt.openUrlExternally(Roon.webDisplayUrl)
            }
        }
        DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: root.close() }
    }
}
