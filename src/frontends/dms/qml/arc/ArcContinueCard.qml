import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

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
    radius: Style.cornerRadiusL
    color: Style.hostChipSurface
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: "Continue listening to " + (cl.title || "")
    Keys.onPressed: ev => { if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { ArcApi.call("continueFrom"); ev.accepted = true; } }
    Rectangle { visible: card.activeFocus; anchors.fill: parent; anchors.margins: -3; radius: card.radius + 3; color: "transparent"; border.width: 2; border.color: Style.primary }
    StateLayer { id: mouse; cornerRadius: card.radius; anchors.fill: parent; onClicked: ArcApi.call("continueFrom") }
    CoverArt { id: cover; x: Style.spacingM; anchors.verticalCenter: parent.verticalCenter; width: 80; height: 80; imageKey: card.cl.image || ""; requestSize: 200 }
    Column {
        anchors.left: cover.right
        anchors.leftMargin: Style.spacingL
        anchors.right: buttons.left
        anchors.rightMargin: Style.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        LineText { width: parent.width; text: "Continue listening"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.primary }
        LineText { width: parent.width; text: card.cl.title || ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
        LineText { width: parent.width; visible: text !== ""; text: card.cl.subtitle || ""; color: Style.onSurfaceVariant }
        LineText {
            width: parent.width
            text: card.tracksLeft + (card.tracksLeft === 1 ? " track" : " tracks") + " left" + (card.cl.zoneName ? " · from " + card.cl.zoneName : "")
            font.pixelSize: Style.fontSizeSmall
            color: Style.onSurfaceVariant
        }
    }
    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: Style.spacingM
        anchors.verticalCenter: parent.verticalCenter
        spacing: Style.spacingXS
        LoomIconButton { variant: "filled"; iconName: "play_arrow"; iconFilled: true; tooltipText: "Continue"; onClicked: ArcApi.call("continueFrom") }
        LoomIconButton { iconName: "close"; tooltipText: "Dismiss"; onClicked: ArcApi.call("dismissContinueListening") }
    }
}
