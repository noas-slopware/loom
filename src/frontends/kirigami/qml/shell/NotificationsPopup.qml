import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's notifications popup under the bell (popup_notifications, topbar.broo:2001-2080): header "Notifications"; per
// Core message with a `notification` template a "New" tag while it is still Delivered, the title, the body, an action
// button (actionLabel, opens actionUrl: messageEngaged) and a dismiss X (messageDismiss). Closing the popup marks every
// Delivered one seen (messagesSeen). A bottom sheet on phones.
SheetDialog {
    id: dlg
    readonly property var items: (Roon.coreMessages.items || []).filter(m => !!m.notification)
    function openAt(anchor) { open(); }
    title: "Notifications"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    onClosed: if (items.some(m => m.status === "Delivered")) Roon.muse("messagesSeen")

    ColumnLayout {
        spacing: 0
        Kirigami.PlaceholderMessage {
            visible: dlg.items.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.gridUnit
            icon.name: "notifications"
            text: "Notifications"
        }
        Repeater {
            model: dlg.items
            delegate: ColumnLayout {
                id: msg
                required property var modelData
                required property int index
                readonly property var n: modelData.notification || ({})
                Layout.fillWidth: true
                spacing: 0
                Kirigami.Separator { Layout.fillWidth: true; visible: msg.index > 0 }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.margins: Kirigami.Units.largeSpacing
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Kirigami.Units.smallSpacing
                        RowLayout {
                            visible: msg.modelData.status === "Delivered"
                            spacing: Kirigami.Units.smallSpacing
                            Rectangle {
                                width: Kirigami.Units.smallSpacing * 2
                                height: width
                                radius: width / 2
                                color: Kirigami.Theme.highlightColor
                            }
                            Controls.Label {
                                text: "New"
                                font: Ui.smallFont
                                color: Kirigami.Theme.highlightColor
                            }
                        }
                        Kirigami.Heading {
                            Layout.fillWidth: true
                            level: 3
                            text: msg.n.title || ""
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            visible: text !== ""
                            text: msg.n.body || ""
                            wrapMode: Text.Wrap
                        }
                        Controls.Button {
                            visible: !!msg.n.actionLabel
                            text: msg.n.actionLabel || ""
                            onClicked: {
                                Roon.muse("messageEngaged", { oid: msg.modelData.oid });
                                if (msg.n.actionUrl)
                                    Qt.openUrlExternally(msg.n.actionUrl);
                            }
                        }
                    }
                    Controls.ToolButton {
                        Layout.alignment: Qt.AlignTop
                        icon.name: "window-close"
                        text: "Dismiss"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: text
                        onClicked: Roon.muse("messageDismiss", { oid: msg.modelData.oid })
                    }
                }
            }
        }
    }
}
