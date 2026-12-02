import QtQuick
import QtQuick.Controls.Basic
import Loom

// The connection strip under the top bar while no Core answers (Roon's windows, as an M3 banner):
// - never connected yet: "Looking for your Roon Server" (win_choosebroker's searching block) with
//   "Need help finding your Roon Server?";
// - a Core that was there and went away: "Waiting for your Roon Server" / "Your Roon Server doesn't seem
//   to be running." (win_localserver_disconnected) with "Select a different Roon Server" and "Need help?";
//   after Roon's resume timeout it reads "Uh oh, something’s not right" (win_resuming_connection_info) and
//   the help button explains "Roon will resume automatically as soon as your Roon Server is available."
Rectangle {
    id: root
    property bool show: false
    property bool wasConnected: false
    signal needHelpFinding
    signal chooseCore
    // Roon's connection.resume_timeout (the length is not in the script: 30 s, inferred).
    property bool timedOut: false
    Timer { id: resumeTimer; interval: 30000; running: root.visible && root.wasConnected; onTriggered: root.timedOut = true }
    onVisibleChanged: if (!visible) timedOut = false
    visible: show && Roon.internalLink !== "connected" && !Roon.coreVersionMismatch.active
    height: visible ? content.height + Ui.spacingM * 2 : 0
    radius: Theme.radius("l")
    color: Theme.surfaceContainerHigh

    DIcon {
        id: icon
        x: Ui.spacingL
        y: Ui.spacingM + 2
        name: root.timedOut ? "sentiment_dissatisfied" : "wifi_find"
        color: root.timedOut ? Theme.error : Theme.primary
    }
    Flow {
        id: content
        x: icon.x + icon.width + Ui.spacingM
        y: Ui.spacingM
        width: root.width - x - Ui.spacingL
        spacing: Ui.spacingM
        Column {
            width: Math.min(content.width, Math.max(260, content.width - buttons.width - Ui.spacingM))
            StyledText {
                width: parent.width
                text: !root.wasConnected ? "Looking for your Roon Server"
                    : root.timedOut ? "Uh oh, something’s not right" : "Waiting for your Roon Server"
                font.weight: Ui.fontWeightMedium
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            StyledText {
                width: parent.width
                font.pixelSize: Ui.fontSizeSmall
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: !root.wasConnected ? "Roon Server is required to proceed. Make sure your Roon Server is powered on and connected to your network."
                    : root.timedOut ? "Make sure your Roon Server is turned on and that you’re connected to the same network."
                    : "Your Roon Server doesn't seem to be running."
            }
        }
        Row {
            id: buttons
            spacing: Ui.spacingS
            DButton {
                visible: !root.wasConnected
                variant: "tonal"; buttonHeight: Ui.buttonHeightXS; iconName: "help"
                text: "Need help finding your Roon Server?"
                onClicked: root.needHelpFinding()
            }
            DButton {
                visible: root.wasConnected
                variant: "text"; buttonHeight: Ui.buttonHeightXS
                text: "Select a different Roon Server"
                onClicked: root.chooseCore()
            }
            DButton {
                visible: root.wasConnected && !root.timedOut
                variant: "text"; buttonHeight: Ui.buttonHeightXS
                text: "Need help?"
                onClicked: Ui.openExternal("http://go.roonlabs.com/Roon/localroonserverhelp")
            }
            // "Hitting the road?" (win_localserver_disconnected, win_disconnected_broker): Roon ARC's store badges.
            StyledText { visible: root.wasConnected; anchors.verticalCenter: parent.verticalCenter; text: "Hitting the road?"; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }
            DButton {
                visible: root.wasConnected
                variant: "text"; buttonHeight: Ui.buttonHeightXS
                text: "App Store"
                onClicked: Ui.openExternal("https://go.roonlabs.com/Roon/ARC_appstore")
            }
            DButton {
                visible: root.wasConnected
                variant: "text"; buttonHeight: Ui.buttonHeightXS
                text: "Google Play"
                onClicked: Ui.openExternal("https://go.roonlabs.com/Roon/ARC_playstore")
            }
            DIconButton {
                id: infoBtn
                visible: root.wasConnected
                buttonSize: Ui.buttonHeightXS
                icon: "info"
                tooltip: "Roon will resume automatically as soon as your Roon Server is available."
                onClicked: infoPop.open()
                Popup {
                    id: infoPop
                    y: infoBtn.height + Ui.spacingXS
                    x: infoBtn.width - width
                    width: 280
                    padding: Ui.spacingM
                    background: Rectangle { color: Theme.inverseSurface; radius: Theme.radius("s") }
                    contentItem: StyledText {
                        text: "Roon will resume automatically as soon as your Roon Server is available."
                        color: Theme.inverseOnSurface
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                }
            }
        }
    }
}
