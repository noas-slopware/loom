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
    signal configureRoonOs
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

    // Roon's status line per Core (loomd probes every discovered Core: cores[].status / statusText).
    function stateText(c) {
        if (c.id === Roon.coreId) {
            switch (Roon.internalLink) {
            case "connected": return "Ready";
            case "authenticating": return "Initializing...";
            default: return "Connecting...";
            }
        }
        return c.statusText || "";
    }
    function failed(c) { return c.id !== Roon.coreId && c.status === "connectionFailed"; }
    function needsUpdate(c) { return c.status === "updateRequired"; }
    // "Last seen <time ago>" under "Connection failed" (cores[].lastSeenMs).
    function lastSeen(c) {
        if (!c.lastSeenMs) return "";
        const s = Math.max(0, Math.round((Date.now() - c.lastSeenMs) / 1000));
        if (s < 60) return "Last seen just now";
        const m = Math.round(s / 60);
        if (m < 60) return "Last seen " + m + (m === 1 ? " minute ago" : " minutes ago");
        const h = Math.round(m / 60);
        if (h < 24) return "Last seen " + h + (h === 1 ? " hour ago" : " hours ago");
        const d = Math.round(h / 24);
        return "Last seen " + d + (d === 1 ? " day ago" : " days ago");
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
                        StyledText { width: parent.width; visible: !!card.modelData.osVersion; text: card.modelData.osVersion || ""; color: Theme.onSurfaceVariant }
                        StyledText { width: parent.width; visible: !!(card.modelData.ipAddress || card.modelData.host); text: "/" + (card.modelData.ipAddress || card.modelData.host || ""); color: Theme.onSurfaceVariant }
                        StyledText {
                            width: parent.width; visible: text !== ""
                            text: root.stateText(card.modelData)
                            color: root.failed(card.modelData) || root.needsUpdate(card.modelData) ? Theme.error : Theme.primary
                        }
                        StyledText { width: parent.width; visible: root.failed(card.modelData) && text !== ""; text: root.lastSeen(card.modelData); color: Theme.onSurfaceVariant }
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
            // "Configure Roon OS devices" (login.broo:1377): the Roon OS devices on the network.
            DButton {
                variant: "text"
                iconName: "search"
                text: "Configure Roon OS devices"
                onClicked: root.configureRoonOs()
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
