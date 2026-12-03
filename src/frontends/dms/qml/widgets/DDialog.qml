import QtQuick
import QtQuick.Controls.Basic
import Loom

// M3 basic dialog, the shape DMS's other dialogs use: surfaceContainerHigh, corner XL, a
// heading, scrim. Put the body in as children and the buttons in `buttons`. A body taller than
// the window scrolls; the buttons stay put.
Popup {
    id: root
    property string heading
    property real dialogWidth: 440
    property real bodySpacing: Ui.spacingM
    default property alias body: bodyCol.data
    property alias buttons: buttonRow.data
    property bool showButtons: true
    // The shell keeps the open popups for its --press test hook.
    onAboutToShow: { const w = root.contentItem ? root.contentItem.Window.window : null; if (w && w.popupOpened) w.popupOpened(root); }
    onClosed: { const w = root.contentItem ? root.contentItem.Window.window : null; if (w && w.popupClosed) w.popupClosed(root); }
    // Screenshot hook: the body scrolled to its end.
    function scrollToEnd() { flick.contentY = Math.max(0, flick.contentHeight - flick.height); }

    modal: true
    dim: true
    focus: true
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: Math.min(dialogWidth, parent ? parent.width - Ui.spacingXL * 2 : dialogWidth)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Ui.defaultEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveDefaultEffects }
            NumberAnimation { property: "scale"; from: 0.94; to: 1; duration: Ui.fastSpatial; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveEmphasizedDecel }
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: Ui.fastEffects; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curveFastEffects }
    }

    contentItem: Column {
        spacing: Ui.spacingL
    // A popup swallows Tab, so it walks its own focus chain (the chain stops at the popup's edge).
    Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
    Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }

        StyledText {
            visible: root.heading !== ""
            width: parent.width
            text: root.heading
            font.pixelSize: Ui.fontSizeXXLarge
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Flickable {
            id: flick
            width: parent.width
            height: Math.min(bodyCol.implicitHeight, (root.parent ? root.parent.height : 800) - 260)
            contentHeight: bodyCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            ScrollBar.vertical: ScrollBar { policy: flick.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
            SmoothWheel {}
            Column {
                id: bodyCol
                width: flick.width - (flick.interactive ? Ui.spacingM : 0)
                spacing: root.bodySpacing
            }
        }
        Row {
            id: buttonRow
            visible: root.showButtons
            anchors.right: parent.right
            spacing: Ui.spacingS
        }
    }
}
