import QtQuick
import Loom
import qs.DCommon.Common

// Roon's Drops info dialog (dialog_drops_info), from "Shared by": Roon's texts,
// and its Close button (Roon's "Get Drops" store link is not offered). No Core call.
LoomDialog {
    id: root
    heading: "Drops"
    dialogWidth: 420
    LineText { width: parent.width; text: "Share the part that hits."; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium; wrapMode: Text.WordWrap }
    LineText { width: parent.width; text: "Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a caption from the person who shared it, so you can hear exactly what they heard in it."; wrapMode: Text.WordWrap }
    LineText { width: parent.width; text: "Make your own Drops, save finds to collections, and follow people whose taste you love."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap }
    buttons: [
        LoomButton { variant: "text"; text: "Close"; onClicked: root.close() }
    ]
}
