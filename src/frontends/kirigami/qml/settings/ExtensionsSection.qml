import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Extensions: the Core's authorizations dialog, and the Roon extensions found on the network with Roon's
// Enable / Pair / Disable button and, for one that supports settings, its own settings dialog.
ColumnLayout {
    id: root
    spacing: 0
    // Screenshot / deep-link hook: open one of this section's dialogs by name.
    function openDialog(which) {
        if (which === "auth") authDialog.open();
        else if (which === "extsettings") {
            const e = (Roon.extensions || []).find(x => x.supportsSettings);
            if (e) extDialog.openFor(e.oid);
        }
    }

    FormCard.FormHeader { title: "Extensions" }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: "Auto-approve Loom & DMS"
            description: "Automatically enable Loom and DMS Roon extensions when detected."
            checked: Roon.autoApproveExtensions
            onToggled: Roon.autoApproveExtensions = checked
        }
        FormCard.FormDelegateSeparator {}
        // Roon's row "Authorizations" with "View".
        FormCard.FormButtonDelegate {
            id: authRow
            text: "Authorizations"
            description: {
                const n = (Roon.extensionAuthorizations || []).length;
                return n === 0 ? "No saved authorizations." : n === 1 ? "1 authorized extension" : n + " authorized extensions";
            }
            icon.name: "dialog-password"
            // The row's "View" button: FormButtonDelegate.trailing (Kirigami Addons 1.8+), else the end of its content row.
            Component { id: viewButton; Controls.Button { text: "View"; onClicked: authDialog.open() } }
            Component.onCompleted: {
                if ("trailing" in authRow)
                    authRow.trailing = viewButton.createObject(authRow);
                else
                    viewButton.createObject(authRow.contentItem);
            }
            onClicked: authDialog.open()
        }
    }

    // Roon: the header shows when the list is not empty; Loom's own empty state stands in for it otherwise.
    FormCard.FormHeader { title: "Discovered Roon extensions"; visible: extList.count > 0 }
    FormCard.FormCard {
        visible: extList.count > 0
        Repeater {
            id: extList
            model: Roon.extensions
            delegate: ColumnLayout {
                id: extWrap
                required property var modelData
                required property int index
                readonly property bool isSelf: modelData.extensionId === Roon.selfExtensionId
                // Roon's rule: Enable when it needs authorizing (or you turned it off here), else Pair when it
                // needs pairing, else Disable (never for Loom itself).
                readonly property string action: (modelData.needsAuthorization || modelData.userDisabled) ? "enable"
                                                : modelData.needsPairing ? "pair" : isSelf ? "" : "disable"
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: extWrap.index > 0 }
                FormCard.AbstractFormDelegate {
                    Layout.fillWidth: true
                    hoverEnabled: false
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            Controls.Label {
                                Layout.fillWidth: true
                                text: (extWrap.modelData.name || extWrap.modelData.extensionId || "") + (extWrap.modelData.version ? " · " + extWrap.modelData.version : "")
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                visible: !!extWrap.modelData.publisher
                                text: extWrap.modelData.publisher || ""
                                font: Ui.smallFont
                                color: Kirigami.Theme.disabledTextColor
                                elide: Text.ElideRight
                            }
                            Controls.Label {
                                Layout.fillWidth: true
                                text: extWrap.modelData.status || (extWrap.action === "pair" ? "Needs pairing" : extWrap.action === "enable" ? "Waiting for approval" : "")
                                visible: text !== ""
                                font: Ui.smallFont
                                color: extWrap.modelData.statusIsError ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                                wrapMode: Text.Wrap
                            }
                        }
                        Controls.Button {
                            visible: !!extWrap.modelData.supportsSettings
                            text: "Settings"
                            icon.name: "configure"
                            onClicked: extDialog.openFor(extWrap.modelData.oid)
                        }
                        Controls.Button {
                            visible: extWrap.action !== ""
                            highlighted: extWrap.action === "enable" || extWrap.action === "pair"
                            text: extWrap.action === "enable" ? "Enable" : extWrap.action === "pair" ? "Pair" : "Disable"
                            onClicked: {
                                if (extWrap.action === "enable") Roon.authorizeExtension(extWrap.modelData.oid);
                                else if (extWrap.action === "pair") Roon.pairExtension(extWrap.modelData.oid);
                                else if (extWrap.action === "disable") Roon.deauthorizeExtension(extWrap.modelData.oid);
                            }
                        }
                    }
                }
            }
        }
    }
    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        visible: extList.count === 0
        FormCard.FormTextDelegate {
            text: "No extensions discovered"
            description: "Roon extensions running on your network appear here."
        }
    }

    SettingsAuthorizationsDialog { id: authDialog }
    SettingsExtensionDialog { id: extDialog }
}
