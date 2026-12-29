import QtQuick
import Loom
import qs.DCommon.Common

// Roon's "Be the DJ" (dialog_mortal_combat): "Music Similar to" the radio's seed, then Roon Radio's
// next two picks side by side with "VS" between them. A card's cover opens its album (and closes the
// dialog), its add button queues it (radioAddToQueue); "Reload suggestions" asks for two others
// (radioPickAnother with both, in Roon's order).
LoomDialog {
    id: root
    signal openAlbum(string key)
    readonly property var rec: Roon.radioRecommendation || ({})
    readonly property var items: rec.items || []
    heading: items.length >= 2 ? "Be the DJ" : ""
    dialogWidth: 560
    onOpened: Roon.muse("radioRecommendation", { on: true })

    LineText {
        width: parent.width
        text: "Music Similar to " + (Roon.radioInfo.seed || "")
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    Row {
        visible: root.items.length >= 2
        width: parent.width
        spacing: Style.spacingM
        Repeater {
            model: root.items.slice(0, 2)
            delegate: Row {
                required property var modelData
                required property int index
                spacing: Style.spacingM
                LineText {
                    visible: index === 1
                    text: "VS"
                    font.pixelSize: Style.fontSizeXLarge
                    font.weight: Style.fontWeightBold
                    color: Style.primary
                    anchors.verticalCenter: parent.verticalCenter
                }
                Column {
                    width: (root.availableWidth - Style.spacingM * 3 - 40) / 2
                    spacing: Style.spacingXS
                    CoverArt {
                        width: parent.width
                        height: width
                        imageKey: modelData.image || ""
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            enabled: !!modelData.albumKey
                            onClicked: { root.close(); root.openAlbum(modelData.albumKey); }
                        }
                    }
                    LineText { width: parent.width; text: modelData.workTitle || modelData.title || ""; font.weight: Style.fontWeightBold }
                    LineText { width: parent.width; text: modelData.artist || ""; color: Style.onSurfaceVariant }
                    LoomButton { variant: "tonal"; iconName: "add"; text: "Add to queue"; buttonHeight: Style.buttonHeightXS; onClicked: Roon.muse("radioAddToQueue", { id: modelData.id }) }
                }
            }
        }
    }
    LinkText {
        visible: !!root.rec.reloadable && root.items.length >= 2
        text: "Reload suggestions"
        color: Style.primary
        onActivated: Roon.muse("radioPickAnother", { ids: [root.items[1].id, root.items[0].id] })
    }
    buttons: [ LoomButton { variant: "text"; text: "Close"; onClicked: root.close() } ]
}
