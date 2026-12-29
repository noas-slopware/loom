import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Roon's notifications popup (popup_notifications, topbar.broo:2001-2080): the Core's messages with a
// `notification` template, newest first. "New" while a message is still Delivered; closing the popup
// marks them seen (messagesSeen). The action button opens the template's link (messageEngaged), the X
// dismisses (messageDismiss). M3 menu surface under the bell; a bottom sheet on phones.
LoomPopup {
    id: root
    readonly property var items: (Roon.coreMessages.items || []).filter(m => !!m.notification)
    // The bell it hangs under; the popup lives in the overlay and is placed from it when it opens.
    property Item anchorItem: null
    parent: Overlay.overlay
    readonly property real winW: parent ? parent.width : 800
    readonly property real winH: parent ? parent.height : 600
    width: sheet ? winW : Math.min(400, winW - Style.spacingL * 2)
    height: Math.min(body.implicitHeight, winH * (sheet ? 0.8 : 0.7))
    property real px: 0
    property real py: 0
    x: sheet ? 0 : px
    y: sheet ? winH - height : py
    onAboutToShow: {
        if (!anchorItem) return;
        const p = anchorItem.mapToItem(parent, anchorItem.width, anchorItem.height + Style.spacingS);
        px = Math.max(Style.spacingS, Math.min(p.x - width, winW - width - Style.spacingS));
        py = p.y;
    }
    padding: 0
    onClosed: if (items.some(m => m.status === "Delivered")) Roon.muse("messagesSeen", {})

    contentItem: Column {
        id: body
        padding: Style.spacingL
        spacing: Style.spacingM
        LineText { text: "Notifications"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
        EmptyState { compact: true; visible: root.items.length === 0; width: root.width - Style.spacingL * 2; icon: "notifications"; text: "You have no notifications." }
        DFlickable {
            width: root.width - Style.spacingL * 2
            height: Math.min(list.height, root.winH * 0.6)
            contentHeight: list.height
            clip: true
            interactive: contentHeight > height
            Column {
                id: list
                width: parent.width
                spacing: Style.spacingS
                Repeater {
                    model: root.items
                    delegate: Rectangle {
                        id: card
                        required property var modelData
                        readonly property var n: modelData.notification || {}
                        width: list.width
                        height: cardCol.height + Style.spacingL * 2
                        radius: Style.cornerRadiusM
                        color: Style.chipSurfaceNested
                        Column {
                            id: cardCol
                            x: Style.spacingL; y: Style.spacingL
                            width: parent.width - Style.spacingL * 2 - closeBtn.width
                            spacing: Style.spacingXS
                            Row {
                                visible: card.modelData.status === "Delivered"
                                spacing: Style.spacingXS
                                Rectangle { width: 8; height: 8; radius: 4; color: Style.primary; anchors.verticalCenter: parent.verticalCenter }
                                LineText { text: "New"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.primary }
                            }
                            LineText {
                                width: parent.width
                                text: card.n.title || ""
                                font.family: Ui.displayFamily(text)
                                font.weight: Ui.displayWeight(text)
                                font.pixelSize: Style.fontSizeXLarge
                                renderType: Text.QtRendering
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                            }
                            LineText { width: parent.width; text: card.n.body || ""; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
                            Item { width: 1; height: Style.spacingXS; visible: actionBtn.visible }
                            LoomButton {
                                id: actionBtn
                                visible: !!card.n.actionLabel
                                variant: "tonal"
                                buttonHeight: Style.buttonHeightXS
                                text: card.n.actionLabel || ""
                                onClicked: {
                                    Roon.muse("messageEngaged", { oid: String(card.modelData.oid) });
                                    if (card.n.actionUrl) Ui.openExternal(card.n.actionUrl);
                                }
                            }
                        }
                        LoomIconButton {
                            id: closeBtn
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: Style.spacingXS
                            iconName: "close"
                            tooltipText: "Dismiss"
                            onClicked: Roon.muse("messageDismiss", { oid: String(card.modelData.oid) })
                        }
                    }
                }
            }
        }
    }
}
