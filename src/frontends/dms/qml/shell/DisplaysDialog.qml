import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Displays dialog (from the volume popup): per display Display now / Start on playback / Don't start on playback,
// rename, and the Core's enabled and lyrics switches (shell/DisplayRows.qml), plus the Core's Web display URL.
Popup {
    id: root
    focus: true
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
    function shotMenu() { rowsView.shotMenu(); }
    function shotRename() { rowsView.shotRename(); }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        Column {
            width: parent.width
            spacing: Ui.spacingL   // the headline to its supporting text, as in every DDialog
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
        Flickable {
            width: parent.width
            height: Math.min(rowsView.height, (root.parent ? root.parent.height : 800) - 380)
            contentHeight: rowsView.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollBar.vertical: ScrollBar { policy: parent.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            DisplayRows { id: rowsView; width: parent.width }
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
                onClicked: Ui.openExternal(Roon.webDisplayUrl)
            }
        }
        DButton { anchors.right: parent.right; variant: "text"; text: "Done"; onClicked: root.close() }
    }
}
