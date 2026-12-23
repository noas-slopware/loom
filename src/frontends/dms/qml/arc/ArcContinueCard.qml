import QtQuick
import Loom

// ARC's Continue Listening on Home: what another zone or device was playing, to go on with here.
Rectangle {
    id: card
    readonly property var cl: ArcApi.continueListening || ({})
    readonly property int tracksLeft: Math.max(0, (cl.trackIds || []).length - (cl.index || 0))
    // What there is to continue is asked for when Home opens, and again for another profile or server.
    function ask() { if (Roon.arcMode && ArcApi.connection.state === "connected") ArcApi.request("continueListening", {}); }
    readonly property string who: (ArcApi.connection.state || "") + "/" + Roon.coreId + "/" + Roon.profileId
    onWhoChanged: Qt.callLater(ask)
    Component.onCompleted: ask()

    visible: Roon.arcMode && ArcApi.continueListening !== null
    height: 104
    radius: Theme.radius("l")
    color: Theme.surfaceContainerLow
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: "Continue listening to " + (cl.title || "")
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { ArcApi.call("continueFrom"); ev.accepted = true; } }
    Rectangle { visible: card.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: card.radius + 3; color: "transparent"; border.width: 2; border.color: Theme.primary }
    StateLayer { radius: card.radius; hovered: mouse.containsMouse; pressed: mouse.pressed }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: ArcApi.call("continueFrom") }
    CoverArt { id: cover; x: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; width: 80; height: 80; imageKey: card.cl.image || ""; requestSize: 200 }
    Column {
        anchors.left: cover.right
        anchors.leftMargin: Ui.spacingL
        anchors.right: buttons.left
        anchors.rightMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        StyledText { width: parent.width; text: "Continue listening"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.primary }
        StyledText { width: parent.width; text: card.cl.title || ""; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
        StyledText { width: parent.width; visible: text !== ""; text: card.cl.subtitle || ""; color: Theme.onSurfaceVariant }
        StyledText {
            width: parent.width
            text: card.tracksLeft + (card.tracksLeft === 1 ? " track" : " tracks") + " left" + (card.cl.zoneName ? " · from " + card.cl.zoneName : "")
            font.pixelSize: Ui.fontSizeSmall
            color: Theme.onSurfaceVariant
        }
    }
    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: Ui.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Ui.spacingXS
        DIconButton { variant: "filled"; icon: "play_arrow"; iconFilled: true; tooltip: "Continue"; onClicked: ArcApi.call("continueFrom") }
        DIconButton { icon: "close"; tooltip: "Dismiss"; onClicked: ArcApi.call("dismissContinueListening") }
    }
}
