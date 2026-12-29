import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's profile popup: every profile on the Core (the current one first and checked), click another to switch; then
// "Manage profiles" and Settings.
LoomMenu {
    id: root
    signal openSettings
    signal manageProfiles

    Repeater {
        id: profiles
        model: Roon.profiles
        delegate: DMenuItem {
            id: profile
            required property var modelData
            text: modelData ? modelData.name : ""
            iconName: " "
            checked: !!modelData && modelData.id === Roon.profileId
            implicitHeight: Style.menuRowHeight + Style.spacingS
            onClicked: {
                if (!checked)
                    Roon.chooseProfile(modelData.id);
                root.close();
            }
            CoverArt {
                x: Style.spacingM + (Style.menuItemIconSize - width) / 2   // centred on the icon column
                anchors.verticalCenter: parent.verticalCenter
                width: 28; height: 28
                circle: true
                requestSize: 64
                imageKey: profile.modelData ? profile.modelData.image || "" : ""
                placeholderIcon: "person"
            }
        }
    }
    DMenuDivider {}
    // Roon's "Manage profiles" link (popups.broo:753): Settings, Profiles.
    DMenuItem {
        visible: Roon.features.profileEdit
        text: "Manage profiles"
        iconName: "manage_accounts"
        onClicked: { root.close(); root.manageProfiles(); }
    }
    DMenuItem {
        text: "Settings"
        iconName: "settings"
        onClicked: { root.close(); root.openSettings(); }
    }
}
