import QtQuick
import Loom

// Roon's Drops info dialog (dialog_drops_info), from "Shared by" and "Contribute Essentials": Roon's texts,
// "No thanks" and "Get Drops" (go.roonlabs.com/Roon/gotdrops). No Core call.
DDialog {
    id: root
    heading: "Drops"
    dialogWidth: 420
    StyledText { width: parent.width; text: "Share the part that hits."; font.pixelSize: Ui.fontSizeLarge; font.weight: Ui.fontWeightMedium; wrapMode: Text.WordWrap }
    StyledText { width: parent.width; text: "Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly what they heard in it."; wrapMode: Text.WordWrap }
    StyledText { width: parent.width; text: "Make your own Drops, save finds to collections, and follow people whose taste you love."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap }
    buttons: [
        DButton { variant: "text"; text: "No thanks"; onClicked: root.close() },
        DButton { variant: "filled"; text: "Get Drops"; onClicked: { Ui.openWeb("https://go.roonlabs.com/Roon/gotdrops"); root.close(); } }
    ]
}
