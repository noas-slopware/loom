import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's "Connect to your Roon Server" (win_choosebroker, login.broo:1289-1550) as a full-window M3
// dialog: one card per Core found (name, "Version ...", the address, its state), "Looking for your
// Roon Server" while none answers, "Need help finding your Roon Server?", and the "Are you new to
// Roon?" tile. A card connects to that Core (chooseCore). Opened at start when no Core was chosen yet
// and by every "Select a different Roon Server".
Popup {
    id: root
    signal needHelpFinding
    modal: true
    dim: true
    focus: true
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: parent ? Math.min(720, parent.width - (Ui.compact ? Ui.spacingL * 2 : Ui.spacingXXL * 2)) : 720
    height: parent ? Math.min(contentCol.implicitHeight + Ui.spacingXXL * 2, parent.height - Ui.spacingXL * 2) : 600
    padding: Ui.compact ? Ui.spacingL : Ui.spacingXXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.5) }

    function stateText(c) {
        if (c.id !== Roon.coreId) return "";
        switch (Roon.internalLink) {
        case "connected": return "Ready";
        case "connecting": return "Connecting...";
        case "authenticating": return "Initializing...";
        default: return "Connecting...";
        }
    }

    contentItem: Flickable {
        contentHeight: contentCol.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: contentCol
            width: parent.width
            spacing: Ui.spacingL
            Item {
                width: parent.width
                height: closeBtn.height
                DIconButton { id: closeBtn; anchors.right: parent.right; icon: "close"; tooltip: "Close"; onClicked: root.close() }
            }
            StyledText {
                width: parent.width
                text: "Connect to your Roon Server"
                font.family: Ui.displayFamily(text)
                font.pixelSize: Ui.compact ? Ui.fontSizeXXLarge : Ui.fontSizeDisplay
                renderType: Text.QtRendering
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            StyledText {
                width: parent.width
                color: Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: "The Roon Server is the brain of your Roon system. It manages your Audio devices, music library, and any Roon Remotes on your network."
            }
            Repeater {
                model: Roon.cores || []
                delegate: ListRow {
                    id: card
                    required property var modelData
                    required property int index
                    width: contentCol.width
                    height: cardCol.height + Ui.spacingL * 2
                    first: true; last: true
                    selected: modelData.id === Roon.coreId
                    onClicked: { if (modelData.id !== Roon.coreId) Roon.chooseCore(modelData.id); root.close(); }
                    DIcon { id: cardIcon; anchors.verticalCenter: parent.verticalCenter; name: "dns"; color: Theme.primary }
                    Column {
                        id: cardCol
                        anchors.left: cardIcon.right; anchors.leftMargin: Ui.spacingM
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        StyledText { width: parent.width; text: card.modelData.name || ""; font.weight: Ui.fontWeightMedium; font.pixelSize: Ui.fontSizeLarge }
                        StyledText { width: parent.width; visible: !!card.modelData.version; text: "Version " + (card.modelData.version || ""); color: Theme.onSurfaceVariant }
                        StyledText { width: parent.width; visible: !!card.modelData.host; text: "/" + (card.modelData.host || ""); color: Theme.onSurfaceVariant }
                        StyledText { width: parent.width; visible: text !== ""; text: root.stateText(card.modelData); color: Theme.primary }
                    }
                }
            }
            // Nothing answers yet: Roon's searching block.
            Column {
                visible: (Roon.cores || []).length === 0
                width: parent.width
                spacing: Ui.spacingS
                BusyIndicator { running: parent.visible; anchors.horizontalCenter: parent.horizontalCenter }
                StyledText { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: "Looking for your Roon Server"; font.pixelSize: Ui.fontSizeXLarge }
                StyledText {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone
                    text: "Roon Server is required to proceed. Make sure your Roon Server is powered on and connected to your network."
                }
            }
            DButton {
                variant: "text"
                text: "Need help finding your Roon Server?"
                onClicked: { root.close(); root.needHelpFinding(); }
            }
            Rectangle {
                width: parent.width
                height: newCol.height + Ui.spacingL * 2
                radius: Theme.radius("l")
                color: Theme.primaryContainer
                Column {
                    id: newCol
                    x: Ui.spacingL; y: Ui.spacingL
                    width: parent.width - Ui.spacingL * 2
                    StyledText { width: parent.width; text: "Are you new to Roon?"; font.weight: Ui.fontWeightMedium; color: Theme.onPrimaryContainer }
                    StyledText { width: parent.width; text: "Set up your Roon Server to get started"; color: Theme.onPrimaryContainer; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                }
                StateLayer { radius: parent.radius; hovered: newArea.containsMouse; pressed: newArea.pressed }
                MouseArea { id: newArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Ui.openExternal("https://go.roonlabs.com/Roon/onboarding_new_user") }
            }
        }
    }
}
