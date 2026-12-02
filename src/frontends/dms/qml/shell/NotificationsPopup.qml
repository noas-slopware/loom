import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's notifications popup (popup_notifications, topbar.broo:2001-2080): the Core's messages with a
// `notification` template, newest first. "New" while a message is still Delivered; closing the popup
// marks them seen (messagesSeen). The action button opens the template's link (messageEngaged), the X
// dismisses (messageDismiss). M3 menu surface under the bell; a bottom sheet on phones.
Popup {
    id: root
    readonly property var items: (Roon.coreMessages.items || []).filter(m => !!m.notification)
    // The bell it hangs under; the popup lives in the overlay and is placed from it when it opens.
    property Item anchorItem: null
    readonly property bool sheet: Ui.compact
    parent: Overlay.overlay
    readonly property real winW: parent ? parent.width : 800
    readonly property real winH: parent ? parent.height : 600
    width: sheet ? winW : Math.min(400, winW - Ui.spacingL * 2)
    height: Math.min(body.implicitHeight, winH * (sheet ? 0.8 : 0.7))
    property real px: 0
    property real py: 0
    x: sheet ? 0 : px
    y: sheet ? winH - height : py
    onAboutToShow: {
        if (!anchorItem) return;
        const p = anchorItem.mapToItem(parent, anchorItem.width, anchorItem.height + Ui.spacingS);
        px = Math.max(Ui.spacingS, Math.min(p.x - width, winW - width - Ui.spacingS));
        py = p.y;
    }
    padding: 0
    modal: sheet
    dim: sheet
    focus: true
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    background: Rectangle {
        color: Theme.surfaceContainer
        radius: Theme.radius(root.sheet ? "xl" : "l")
        border.width: Theme.isLight ? 0 : 1
        border.color: Theme.outlineVariant
    }
    onClosed: if (items.some(m => m.status === "Delivered")) Roon.muse("messagesSeen", {})

    contentItem: Column {
        id: body
        padding: Ui.spacingL
        spacing: Ui.spacingM
        StyledText { text: "Notifications"; font.pixelSize: Ui.fontSizeXLarge; font.weight: Ui.fontWeightMedium }
        EmptyState { compact: true; visible: root.items.length === 0; width: root.width - Ui.spacingL * 2; icon: "notifications"; text: "You have no notifications." }
        Flickable {
            width: root.width - Ui.spacingL * 2
            height: Math.min(list.height, root.winH * 0.6)
            contentHeight: list.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            Column {
                id: list
                width: parent.width
                spacing: Ui.spacingS
                Repeater {
                    model: root.items
                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        readonly property var n: modelData.notification || {}
                        width: list.width
                        height: cardCol.height + Ui.spacingL * 2
                        radius: Theme.radius("m")
                        color: Theme.surfaceContainerHigh
                        Column {
                            id: cardCol
                            x: Ui.spacingL; y: Ui.spacingL
                            width: parent.width - Ui.spacingL * 2 - closeBtn.width
                            spacing: Ui.spacingXS
                            Row {
                                visible: card.modelData.status === "Delivered"
                                spacing: Ui.spacingXS
                                Rectangle { width: 8; height: 8; radius: 4; color: Theme.primary; anchors.verticalCenter: parent.verticalCenter }
                                StyledText { text: "New"; font.pixelSize: Ui.fontSizeSmall; font.weight: Ui.fontWeightMedium; color: Theme.primary }
                            }
                            StyledText {
                                width: parent.width
                                text: card.n.title || ""
                                font.family: Ui.displayFamily(text)
                                font.weight: Ui.displayWeight(text)
                                font.pixelSize: Ui.fontSizeXLarge
                                renderType: Text.QtRendering
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                            }
                            StyledText { width: parent.width; text: card.n.body || ""; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                            Item { width: 1; height: Ui.spacingXS; visible: actionBtn.visible }
                            DButton {
                                id: actionBtn
                                visible: !!card.n.actionLabel
                                variant: "tonal"
                                buttonHeight: Ui.buttonHeightXS
                                text: card.n.actionLabel || ""
                                onClicked: {
                                    Roon.muse("messageEngaged", { oid: String(card.modelData.oid) });
                                    if (card.n.actionUrl) Ui.openExternal(card.n.actionUrl);
                                }
                            }
                        }
                        DIconButton {
                            id: closeBtn
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Ui.spacingXS
                            icon: "close"
                            tooltip: "Dismiss"
                            onClicked: Roon.muse("messageDismiss", { oid: String(card.modelData.oid) })
                        }
                    }
                }
            }
        }
    }
}
