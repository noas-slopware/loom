import QtQuick
import QtQuick.Controls.Basic
import Loom

Item {
    id: root
    readonly property real margin: Ui.spacingXL
    property var artists: Roon.artists
    property string title: "My Artists"
    property string noun: "artists"
    property string sortPage: "artists"   // Roon's sort for this browser (artists | composers | "" = none)
    // Count line override (Roon's composers: "4 of 879 composers") and a switch next to it
    // ("Show all composers"); emptyText + the switch when there's nothing to show.
    property string countText: root.artists.count + " " + root.noun
    property string toggleText
    property string emptyText
    signal toggled
    signal openArtist(string key)

    GridView {
        id: grid
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Ui.spacingXL
        readonly property int columns: Math.max(2, Math.floor(width / (Ui.coverCell + gap)))
        cellWidth: width / columns
        cellHeight: cellWidth - gap + 48
        clip: true
        model: root.artists
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Ui.spacingXL
            spacing: Ui.spacingL
            PageHeader { title: root.title; subtitle: root.toggleText === "" ? root.countText : "" }
            Item {
                visible: root.sortPage !== "" || root.toggleText !== ""
                width: grid.width - grid.gap
                height: Ui.buttonHeightXS
                // Roon: "4 of 879 composers · Show all composers" on one line.
                // The switch is an inline link (a text button's padding made the gap after "·" wider).
                Row {
                    visible: root.toggleText !== ""
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Ui.spacingS
                    StyledText { text: root.countText; color: Theme.onSurfaceVariant }
                    StyledText { text: "·"; color: Theme.onSurfaceVariant }
                    LinkText {
                        objectName: "composersToggle"
                        text: root.toggleText
                        color: Theme.primary
                        font.weight: Ui.fontWeightMedium
                        onActivated: root.toggled()
                    }
                }
                SortButton { visible: root.sortPage !== ""; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; page: root.sortPage }
            }
            // Roon's empty card: "You don't have any classical composers" + Show all composers.
            Column {
                visible: root.emptyText !== "" && root.artists.count === 0 && !root.artists.loading
                topPadding: Ui.spacingXL
                spacing: Ui.spacingM
                StyledText { text: root.emptyText; font.pixelSize: Ui.fontSizeLarge; color: Theme.onSurfaceVariant }
                DButton { visible: root.toggleText !== ""; variant: "tonal"; text: root.toggleText; onClicked: root.toggled() }
            }
        }
        delegate: Item {
            id: cell
            required property string key
            required property string name
            required property string image
            required property var model
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                imageKey: cell.image
                title: cell.name
                circle: true
                onClicked: root.openArtist(cell.key)
                menuKind: "artist"
                menuOid: cell.model.oid || ""
                menuHint: ({ title: cell.name, image: cell.image, round: true })
            }
        }
    }
}
