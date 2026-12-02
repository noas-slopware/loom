import QtQuick
import Loom

// Roon's "Add Music" dialog (dialog_add_music, offered by an empty Discover and an empty library): "Add a folder" with
// "Choose this option to have Roon import your music, without moving or modifying your files." (Settings > Storage's add
// dialog). Roon's TIDAL sign-up block is a service prompt and is left out; dropping files on the window imports by copy.
DDialog {
    id: root
    signal addFolder
    signal openWizard
    heading: "Add Music"
    dialogWidth: 480
    ListRow {
        width: parent.width
        height: addCol.implicitHeight + Ui.spacingL * 2
        first: true; last: true
        restColor: Theme.surfaceContainerLow
        onClicked: { root.close(); root.addFolder(); }
        DIcon { id: addIcon; anchors.verticalCenter: parent.verticalCenter; name: "create_new_folder"; size: Ui.iconSizeLarge; color: Theme.primary }
        Column {
            id: addCol
            anchors.left: addIcon.right; anchors.leftMargin: Ui.spacingL
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Ui.spacingXS
            StyledText { width: parent.width; text: "Add a folder"; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium }
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant; text: "Choose this option to have Roon import your music, without moving or modifying your files." }
        }
    }
    StyledText {
        width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Theme.onSurfaceVariant
        text: "You can also drop files or folders on this window to copy them into your library."
    }
    buttons: [
        DButton { variant: "text"; text: "Setup wizard"; onClicked: { root.close(); root.openWizard(); } },
        DButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
    ]
}
