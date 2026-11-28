import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Extensions authorized to connect to this Core (RoonApi::Authorizations). Loom's own
// authorization is required, so it can't be revoked.
Kirigami.Dialog {
    id: root
    title: "Extension authorizations"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.maximumWidth: Kirigami.Units.gridUnit * 28
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "Extensions authorized to connect to this Roon Core. Revoking one removes its token."
        }
        Kirigami.Separator { Layout.fillWidth: true }
        ListView {
            id: rep
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, Kirigami.Units.gridUnit * 24)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: Roon.extensionAuthorizations
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                readonly property bool isSelf: modelData.extensionId === Roon.selfExtensionId
                hoverEnabled: false
                down: false
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                            text: (row.modelData.name || row.modelData.extensionId || "") + (row.modelData.version ? " · " + row.modelData.version : "")
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: Kirigami.Theme.disabledTextColor
                            font: Ui.smallFont
                            text: {
                                const p = [];
                                if (row.modelData.publisher) p.push(row.modelData.publisher);
                                if (row.modelData.lastIp) p.push(row.modelData.lastIp);
                                p.push(row.modelData.connected ? "Connected" : "Offline");
                                return p.join(" · ");
                            }
                        }
                    }
                    Controls.Button {
                        enabled: !row.isSelf
                        text: row.isSelf ? "Required" : "Revoke"
                        icon.name: row.isSelf ? "lock" : "edit-delete"
                        onClicked: Roon.revokeAuthorization(row.modelData.oid)
                    }
                }
            }
        }
        Controls.Label {
            visible: rep.count === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            color: Kirigami.Theme.disabledTextColor
            text: "No authorized extensions."
        }
    }
}
