import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's `menu_albumdetails_rating`: "Editorial rating" (read-only stars) and "Your rating" (half stars from the pointer
// position, hover previews, a tap commits, a second tap on the same value clears it). Sends albumRating {oid, stars | clear}.
SheetPopup {
    id: root
    property var album: ({})
    readonly property int editorial: Math.max(0, Number(album.rating) || 0)
    readonly property int mine: Math.max(0, Number(album.profileRating) || 0)

    padding: Kirigami.Units.largeSpacing
    anchors.centerIn: sheet ? undefined : overlay
    closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Controls.Label { text: "Editorial rating"; font.weight: Font.DemiBold }
        StarRating { readOnly: true; value: root.editorial; starSize: Kirigami.Units.iconSizes.medium }
        Kirigami.Separator { Layout.fillWidth: true; Layout.topMargin: Kirigami.Units.smallSpacing; Layout.bottomMargin: Kirigami.Units.smallSpacing }
        Controls.Label { text: "Your rating"; font.weight: Font.DemiBold }
        StarRating {
            value: root.mine
            starSize: Kirigami.Units.iconSizes.medium
            onRated: stars => {
                Roon.muse("albumRating", stars > 0 ? { oid: root.album.oid, stars: stars } : { oid: root.album.oid, clear: true });
                root.close();
            }
        }
        // Pick: this profile's own Pick flag (a second press goes back to what Roon's metadata says).
        Controls.CheckBox {
            Layout.topMargin: Kirigami.Units.smallSpacing
            text: "Pick"
            checked: !!root.album.isPick
            onClicked: { Roon.muse("albumPick", { oid: root.album.oid, on: !root.album.isPick }); root.close(); }
        }
    }
}
