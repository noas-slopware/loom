import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `win_confirm_legacy_itunes_remove`: shown by "Remove" on a legacy iTunes location. Removing it cannot be
// undone, so Ok stays off until the box is ticked. `confirmed` fires on Ok.
SheetDialog {
    id: root
    signal confirmed
    title: "Remove iTunes library"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    onAboutToShow: understand.checked = false
    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action { text: "Ok"; icon.name: "dialog-ok"; enabled: understand.checked; onTriggered: { root.close(); root.confirmed(); } }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            linkColor: Kirigami.Theme.linkColor
            text: "Roon has a new and improved way to import your iTunes library and playlists. <a href=\"http://go.roonlabs.com/Roon/kbitunes\">Learn more here.</a>"
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            text: "You can continue to use Roon's previous iTunes integration for now, but this functionality is no longer available to new users and may eventually be phased out. Finally, because our older iTunes functionality has been replaced, <b>removing this iTunes library from Roon cannot be undone.</b>"
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
            linkColor: Kirigami.Theme.linkColor
            text: "To Learn more about switching to Roon's new iTunes integration, <a href=\"http://go.roonlabs.com/Roon/kbitunesmigrating\">click here.</a>"
            onLinkActivated: link => Qt.openUrlExternally(link)
        }
        Controls.CheckBox { id: understand; text: "I understand that I will not be able to undo this" }
    }
}
