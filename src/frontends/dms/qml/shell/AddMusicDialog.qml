import QtQuick
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's "Add Music" dialog (dialog_add_music, offered by an empty Discover and an empty library): "Add a folder" with
// "Choose this option to have Loom import your music, without moving or modifying your files." (Settings > Storage's add
// dialog). Roon's TIDAL sign-up block is a service prompt and is left out; dropping files on the window imports by copy.
LoomDialog {
    id: root
    signal addFolder
    signal openWizard
    heading: "Add Music"
    dialogWidth: 480
    ListRow {
        width: parent.width
        height: addCol.implicitHeight + Style.spacingL * 2
        first: true; last: true
        onClicked: { root.close(); root.addFolder(); }
        DIcon { id: addIcon; anchors.verticalCenter: parent.verticalCenter; name: "create_new_folder"; size: Style.iconSizeLarge; color: Style.primary }
        Column {
            id: addCol
            anchors.left: addIcon.right; anchors.leftMargin: Style.spacingL
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: Style.spacingXS
            LineText { width: parent.width; text: "Add a folder"; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
            LineText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant; text: "Choose this option to have Loom import your music, without moving or modifying your files." }
        }
    }
    LineText {
        width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; color: Style.onSurfaceVariant
        text: "You can also drop files or folders on this window to copy them into your library."
    }
    buttons: [
        LoomButton { variant: "text"; text: "Setup wizard"; onClicked: { root.close(); root.openWizard(); } },
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
    ]
}
