import QtQuick
import Loom
import "Yor.js" as Y
import qs.DCommon.Common

// One page's share card: the preview, its format, and where it goes.
LoomDialog {
    id: root
    property var page: ({})
    property int year: 0
    property bool feed: false
    readonly property bool ready: visible && card.pending === 0
    readonly property string saveName: Y.fileName(year, page.eyebrow || "")
    heading: page.eyebrow || ""
    dialogWidth: 760
    function begin(p, y) { page = p; year = y; open(); }
    function copy(done) { Tools.copyImageItem(card, card.width, card.height, done); }
    Grid {
        id: grid
        width: parent.width
        columns: Ui.compact ? 1 : 2
        spacing: Style.spacingXL
        readonly property real side: Ui.compact ? width : 260
        // The preview: a story's height for both formats, so switching doesn't move the buttons.
        Item {
            width: Ui.compact ? grid.width : grid.width - grid.side - grid.spacing
            height: Math.max(200, Math.min(560, (root.parent ? root.parent.height : 900) - (Ui.compact ? 500 : 280)))
            Rectangle {
                id: shot
                anchors.centerIn: parent
                readonly property real fit: Math.min(parent.height / card.height, parent.width / card.width)
                width: card.width * fit
                height: card.height * fit
                color: "transparent"
                opacity: card.settled ? 1 : 0
                YorCard { id: card; page: root.page; year: root.year; feed: root.feed; scale: shot.fit; transformOrigin: Item.TopLeft }
                Rectangle { anchors.fill: parent; color: "transparent"; border.width: 1; border.color: Style.outlineVariant }
            }
        }
        Column {
            id: side
            width: grid.side
            spacing: Style.spacingS
            ConnectedButtonGroup {
                options: [{ text: "Story 9:16", value: false }, { text: "Feed 4:5", value: true }]
                value: root.feed
                onSelected: v => root.feed = v
            }
            Item { width: 1; height: Style.spacingXS }
            Grid {
                id: ways
                width: parent.width
                columns: Ui.compact ? 2 : 1
                spacing: Style.spacingS
                readonly property real cell: (width - spacing * (columns - 1)) / columns
                LoomButton {
                    width: ways.cell
                    variant: "filled"; iconName: "download"; text: "Save image"
                    enabled: root.ready
                    onClicked: Tools.saveImageItem(card, card.width, card.height, root.saveName, (ok, path) => Roon.message(ok ? "Saved to " + path : "Couldn’t save the image."))
                }
                LoomButton {
                    width: ways.cell
                    variant: "tonal"; iconName: "content_copy"; text: "Copy image"
                    enabled: root.ready
                    onClicked: root.copy(ok => Roon.message(ok ? "Card copied." : "Couldn’t copy the card."))
                }
                ShareSites {
                    buttonWidth: ways.cell
                    enabled: root.ready
                    onShare: site => Ui.shareCard(site, "My Year On Record " + root.year, root.copy)
                }
            }
            LineText {
                width: parent.width
                text: "For Mastodon and Bluesky the card is copied first. Paste it into your post."
                font.pixelSize: Style.fontSizeSmall
                color: Style.onSurfaceVariant
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
        }
    }
    buttons: LoomButton { variant: "text"; text: "Done"; onClicked: root.close() }
}
