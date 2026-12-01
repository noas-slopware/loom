import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Add Music" dialog (dialog_add_music, offered by empty libraries and an empty Discover): "Add a folder" with
// "Choose this option to have Roon import your music, without moving or modifying your files." (the add-folder dialog
// of Settings > Folders). Roon's TIDAL sign-up block is a service prompt and is left out; dropping files on the window
// imports by copy (shell ImportFlow).
SheetDialog {
    id: dlg
    property var window: null
    title: "Add Music"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.Cancel

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.AbstractCard {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            showClickFeedback: true
            onClicked: { dlg.close(); dlg.window.openAddFolder(); }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Kirigami.Icon {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Kirigami.Units.iconSizes.large
                    source: "folder-music"
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Heading { Layout.fillWidth: true; level: 3; text: "Add a folder" }
                    Controls.Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        text: "Choose this option to have Roon import your music, without moving or modifying your files."
                    }
                }
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: "You can also drop files or folders on this window to copy them into your library."
        }
    }
}
