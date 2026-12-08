import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Profiles: the Core's profiles (the current one has a check), Edit per profile and "Create profile".
ColumnLayout {
    id: root
    spacing: 0
    // Screenshot / deep-link hook: open one of this section's dialogs by name.
    function openDialog(which) {
        if (which === "profile") profileDialog.openCreate();
        else if (which === "profileedit") { const p = (Roon.profiles || [])[0]; if (p) profileDialog.openEdit(p); }
    }

    FormCard.FormHeader { title: "Profiles" }
    FormCard.FormCard {
        Repeater {
            model: Roon.profiles
            delegate: ColumnLayout {
                id: profWrap
                required property var modelData
                required property int index
                readonly property bool current: !!modelData && modelData.id === Roon.profileId
                Layout.fillWidth: true
                spacing: 0
                FormCard.FormDelegateSeparator { visible: profWrap.index > 0 }
                FormCard.FormButtonDelegate {
                    id: profRow
                    trailingLogo.visible: false
                    text: profWrap.modelData.name
                    description: profWrap.current ? "Library, history and picks are this profile's." : ""
                    leading: Item {
                        implicitWidth: Kirigami.Units.iconSizes.smallMedium
                        implicitHeight: implicitWidth
                        Kirigami.Icon { anchors.fill: parent; source: "checkmark"; visible: profWrap.current }
                    }
                    onClicked: if (!profWrap.current) Roon.chooseProfile(profWrap.modelData.id)
                    // "Edit profile": FormButtonDelegate.trailing (Kirigami Addons 1.8+), else the end of its content row.
                    Component {
                        id: editButton
                        Controls.ToolButton {
                            icon.name: "document-edit"
                            display: Controls.AbstractButton.IconOnly
                            text: "Edit profile"
                            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                            Controls.ToolTip.text: text
                            onClicked: profileDialog.openEdit(profWrap.modelData)
                        }
                    }
                    Component.onCompleted: {
                        if ("trailing" in profRow)
                            profRow.trailing = editButton.createObject(profRow);
                        else
                            editButton.createObject(profRow.contentItem);
                    }
                }
            }
        }
        FormCard.FormDelegateSeparator { visible: (Roon.profiles || []).length > 0 }
        FormCard.FormButtonDelegate {
            text: "Create profile"
            description: "Each profile keeps its own history, favorites, tags and picks."
            icon.name: "list-add-user"
            onClicked: profileDialog.openCreate()
        }
    }

    SettingsProfileDialog { id: profileDialog }
}
