import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Drops info dialog (dialog_drops_info), opened by the item menu's "Contribute Essentials" (loomd's entry opens
// {dialog: "dropsInfo"}): Roon's texts, "Get Drops" (go.roonlabs.com/Roon/gotdrops) and "No thanks".
SheetDialog {
    id: root
    title: "Drops"
    preferredWidth: Kirigami.Units.gridUnit * 24
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "No thanks"; icon.name: "dialog-cancel"; onTriggered: root.close() },
        Kirigami.Action {
            text: "Get Drops"
            icon.name: "internet-services"
            onTriggered: { Qt.openUrlExternally("https://go.roonlabs.com/Roon/gotdrops"); root.close(); }
        }
    ]
    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 20
            wrapMode: Text.Wrap
            text: "Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly what they heard in it."
        }
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Make your own Drops, save finds to collections, and follow people whose taste you love."
        }
        Controls.Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            text: "Share the part that hits."
            font.weight: Font.DemiBold
        }
    }
}
