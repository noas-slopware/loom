import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// The connection strip under the top bar while no Core answers (Roon's windows, as an M3 banner):
// - never connected yet: "Looking for your Roon Server" (win_choosebroker's searching block) with
//   "Need help finding your Roon Server?";
// - a Core that was there and went away: "Waiting for your Roon Server" / "Your Roon Server doesn't seem
//   to be running." (win_localserver_disconnected) with "Select a different Roon Server" and "Need help?";
//   after Roon's resume timeout it reads "Uh oh, something’s not right" (win_resuming_connection_info) and
//   the help button explains "Loom will resume automatically as soon as your Roon Server is available."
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
    height: visible ? content.height + Style.spacingM * 2 : 0
    radius: Style.cornerRadiusL
    color: Style.hostChipSurface

    DIcon {
        id: icon
        size: Style.iconSize
        x: Style.spacingL
        y: Style.spacingM + 2
        name: root.timedOut ? "sentiment_dissatisfied" : "wifi_find"
        color: root.timedOut ? Style.error : Style.primary
    }
    Flow {
        id: content
        x: icon.x + icon.width + Style.spacingM
        y: Style.spacingM
        width: root.width - x - Style.spacingL
        spacing: Style.spacingM
        Column {
            width: Math.min(content.width, Math.max(260, content.width - buttons.width - Style.spacingM))
            LineText {
                width: parent.width
                text: !root.wasConnected ? "Looking for your Roon Server"
                    : root.timedOut ? "Uh oh, something’s not right" : "Waiting for your Roon Server"
                font.weight: Style.fontWeightMedium
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            LineText {
                width: parent.width
                font.pixelSize: Style.fontSizeSmall
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: !root.wasConnected ? "Roon Server is required to proceed. Make sure your Roon Server is powered on and connected to your network."
                    : root.timedOut ? "Make sure your Roon Server is turned on and that you’re connected to the same network."
                    : "Your Roon Server doesn't seem to be running."
            }
        }
        Row {
            id: buttons
            spacing: Style.spacingS
            LoomButton {
                visible: !root.wasConnected
                variant: "tonal"; buttonHeight: Style.buttonHeightXS; iconName: content.width < 300 ? "" : "help"   // no room for it on a phone
                text: "Need help finding your Roon Server?"
                onClicked: root.needHelpFinding()
            }
            LoomButton {
                visible: root.wasConnected
                variant: "text"; buttonHeight: Style.buttonHeightXS
                text: "Select a different Roon Server"
                onClicked: root.chooseCore()
            }
            LoomIconButton {
                id: infoBtn
                visible: root.wasConnected
                buttonSize: Style.buttonHeightXS
                iconName: "info"
                tooltipText: "Loom will resume automatically as soon as your Roon Server is available."
                onClicked: infoPop.open()
                LoomPopup {
                    id: infoPop
                    sheet: false
                    y: infoBtn.height + Style.spacingXS
                    x: infoBtn.width - width
                    width: 280
                    padding: Style.spacingM
                    contentItem: LineText {
                        text: "Loom will resume automatically as soon as your Roon Server is available."
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                }
            }
        }
    }
}
