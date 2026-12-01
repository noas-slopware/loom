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
    property string countText: Ui.countOf(root.artists.count, root.noun)
    property string toggleText
    property string emptyText
    // The browser behind the grid (artists | composers): its toolbar and view (docs: Browser views). "" = a plain grid
    // (a genre's artists).
    property string browserPage: ""
    signal toggled
    signal openArtist(string key)
    // The shell's "/" and Ctrl+G.
    function focusFilter() { const b = bar(); if (b && root.browserPage !== "") b.focusFilter(); }
    function toggleFocus() { const b = bar(); if (b && root.browserPage !== "") b.toggleFocus(); }
    function bar() { return grid.headerItem ? grid.headerItem.browserBar : null; }
    function shotFilter(t) { const b = bar(); if (b) b.shotFilter(t); }
    function shotFocus() { const b = bar(); if (b) b.shotFocus(); }
    function shotApply(c, v) { const b = bar(); if (b) b.shotApply(c, v); }
    function shotMore(c) { const b = bar(); if (b) b.shotMore(c); }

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
        // The header changes height (Focus panel, chips): keep the top in view unless the user scrolled away.
        property bool atTop: true
        onMovementEnded: atTop = atYBeginning
        Connections {
            target: grid.headerItem
            function onHeightChanged() { if (grid.atTop) Qt.callLater(() => grid.positionViewAtBeginning()); }
        }
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Ui.spacingXL
            spacing: Ui.spacingL
            property alias browserBar: bar
            PageHeader { title: root.title; subtitle: root.toggleText === "" ? root.countText : "" }
            BrowserBar {
                id: bar
                visible: root.browserPage !== ""
                page: root.browserPage
                noun: root.noun
                barWidth: grid.width - grid.gap
                empty: root.artists.count === 0 && !root.artists.loading
                tools: Component { SortButton { visible: root.sortPage !== ""; page: root.sortPage } }
            }
            Item {
                visible: (root.browserPage === "" && root.sortPage !== "") || root.toggleText !== ""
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
                SortButton { visible: root.sortPage !== "" && root.browserPage === ""; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; page: root.sortPage }
            }
            // Roon's empty card: "You don't have any classical composers" + Show all composers.
            Column {
                visible: root.emptyText !== "" && root.artists.count === 0 && !root.artists.loading && !bar.narrowed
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
                menuKind: root.browserPage === "composers" ? "composer" : "artist"
                menuOid: cell.model.oid || ""
                menuHint: ({ title: cell.name, image: cell.image, round: true })
            }
        }
    }
}
