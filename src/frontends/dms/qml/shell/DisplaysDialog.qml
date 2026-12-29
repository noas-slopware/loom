import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's Displays dialog (from the volume popup): per display Display now / Start on playback / Don't start on playback,
// rename, and the Core's enabled and lyrics switches (shell/DisplayRows.qml), plus the Core's Web display URL.
LoomDialog {
    id: root
    dialogWidth: 500

    readonly property var zone: Roon.currentZone
    function shotMenu() { rowsView.shotMenu(); }
    function shotRename() { rowsView.shotRename(); }

    heading: "Displays"
    supportingText: root.zone.name ? "Send now playing from " + root.zone.name + " to a display." : ""
    bodySpacing: Style.spacingL
    DisplayRows { id: rowsView; width: parent.width }
    ListRow {
        visible: Roon.webDisplayUrl !== ""
        width: parent.width
        height: 72
        first: true
        last: true
        interactive: false
        Column {
            anchors.left: parent.left
            anchors.right: openBtn.left
            anchors.rightMargin: Style.spacingM
            anchors.verticalCenter: parent.verticalCenter
            LineText { text: "Web display URL"; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
            LineText { width: parent.width; text: Roon.webDisplayUrl; font.weight: Style.fontWeightMedium }
        }
        LoomButton {
            id: openBtn
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            variant: "tonal"
            iconName: "open_in_new"
            text: "Open"
            buttonHeight: Style.buttonHeightXS
            onClicked: Ui.openExternal(Roon.webDisplayUrl)
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Done"; onClicked: root.close() } ]
}
