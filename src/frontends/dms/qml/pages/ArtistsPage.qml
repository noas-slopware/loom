import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

Item {
    id: root
    readonly property real margin: Style.spacingXL
    property var artists: Roon.artists
    property string title: "My Artists"
    property string noun: "artists"
    property string sortPage: "artists"   // Roon's sort for this browser (artists | composers | "" = none)
    // Count line override (Roon's composers: "4 of 879 composers") and a switch next to it
    // ("Show all composers"); emptyText + the switch when there's nothing to show.
    readonly property var narrowView: Roon.browserViews[browserPage] || ({})
    readonly property bool narrowed: !!narrowView.filter || !!narrowView.favorites || (narrowView.focus || []).length > 0
    readonly property int libraryTotal: browserPage === "artists" && Roon.home.stats ? (Roon.home.stats.artists || -1) : -1
    property string countText: narrowed && libraryTotal > 0 ? root.artists.count.toLocaleString(Qt.locale(), "f", 0) + " of " + Ui.countOf(libraryTotal, root.noun)
                                                            : Ui.countOf(root.artists.count, root.noun)
    property string toggleText
    property string emptyText
    // The browser behind the grid (artists | composers): its toolbar and view (docs: Browser views). "" = a plain grid
    // (a genre's artists).
    property string browserPage: ""
    signal toggled
    signal openArtist(string key)
    // Roon's selection bar on the artist and composer browsers (Select, Ctrl+click): count with Select all (the whole query),
    // play, ⋯ and Merge (2 to 30, not on phones). A genre's artists (browserPage "") have none.
    readonly property bool selectable: browserPage !== ""
    readonly property alias sel: artistSel
    readonly property bool selecting: artistSel.active
    SelectionState {
        id: artistSel
        surface: root.browserPage === "composers" ? "composers" : "artists"
        kind: root.browserPage === "composers" ? "composer" : "artist"
        page: root.browserPage === "composers" ? "composers" : "artists"
        context: "grid"
    }
    function pick(cell) { const o = String(cell.model.oid || ""); if (o !== "") artistSel.toggle(o, { oid: o, key: cell.key }); }
    function closeSelection() { artistSel.close(); }
    function shotPick(n) { artistSel.begin(); for (let i = 0; i < n && i < root.artists.count; i++) { const r = root.artists.get(i); artistSel.toggle(String(r.oid), { oid: String(r.oid), key: r.key }); } }
    Keys.onEscapePressed: if (selecting) closeSelection()
    Shortcut { sequence: "Ctrl+A"; enabled: root.selecting && root.visible; onActivated: artistSel.selectAll() }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: artistSel.selectNone() }
    // The shell's "/" and Ctrl+G.
    // Type to jump (shell/ShellA.qml): the row loomd's browserJump found.
    function jumpToIndex(i) { grid.positionViewAtIndex(i, GridView.Beginning); }
    function focusFilter() { const b = bar(); if (b && root.browserPage !== "") b.focusFilter(); }
    function toggleFocus() { const b = bar(); if (b && root.browserPage !== "") b.toggleFocus(); }
    function bar() { return grid.headerItem ? grid.headerItem.browserBar : null; }
    function shotFilter(t) { const b = bar(); if (b) b.shotFilter(t); }
    function shotFocus() { const b = bar(); if (b) b.shotFocus(); }
    function shotApply(c, v) { const b = bar(); if (b) b.shotApply(c, v); }
    function shotMore(c) { const b = bar(); if (b) b.shotMore(c); }

    DGridView {
        footer: Item { width: 1; height: Ui.pageEndInset }
        id: grid
        currentIndex: -1   // no current row: new rows would take the focus from the header's search field (see TablePage)
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Style.spacingXL
        readonly property int columns: Math.max(2, Math.floor(width / (Ui.coverCell + gap)))
        cellWidth: width / columns
        cellHeight: cellWidth - gap + 48
        clip: true
        model: root.artists
        // The header changes height (Focus panel, chips): keep the top in view unless the user scrolled away.
        // "At the top" is read when the header changes, from where the view sits against the old header (the view
        // holds the first row still, or has already moved to the new top), so a wheel, the scroll bar or the keys
        // count as scrolling away too: only flicks did, and opening the queue (a narrower header that wraps) threw a
        // wheel-scrolled page back to the top (#21).
        property real headerHeight: 0
        // New cell sizes (the queue sliding in, a resize, another column count) keep the first visible cell at the
        // top; the raw offset would land rows away from where the reader was. The anchor comes only from scrolling at a
        // settled width: while the width moves, the view shifts its own offset and that is not the reader's place.
        property int topIndex: -1
        property real anchorWidth: -1
        onContentYChanged: if (width === anchorWidth) topIndex = contentY <= originY + 1 ? -1 : indexAt(cellWidth / 2, contentY + cellHeight / 2)
        onCellHeightChanged: Qt.callLater(reanchor)
        function reanchor() {
            forceLayout();
            if (topIndex >= 0)
                positionViewAtIndex(topIndex, GridView.Beginning);
            anchorWidth = width;
        }
        Connections {
            target: grid.headerItem
            function onHeightChanged() {
                const wasTop = grid.contentY <= -grid.headerHeight + 1 || grid.contentY <= grid.originY + 1;
                grid.headerHeight = grid.headerItem.height;
                if (wasTop)
                    Qt.callLater(() => grid.positionViewAtBeginning());
            }
        }
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Style.spacingXL
            spacing: Style.spacingL
            property alias browserBar: bar
            PageHeader { id: head; width: grid.width - grid.gap; title: root.title; subtitle: root.toggleText === "" ? root.countText : "" }
            BrowserBar {
                id: bar
                header: head
                visible: root.browserPage !== ""
                page: root.browserPage
                noun: root.noun
                barWidth: grid.width - grid.gap
                empty: root.artists.count === 0 && !root.artists.loading
                tools: Component {
                    Row {
                        spacing: Style.spacingS
                        LoomButton {
                            visible: root.selectable
                            variant: root.selecting ? "filled" : "tonal"
                            iconName: "checklist"
                            text: "Select"
                            buttonHeight: Style.buttonHeightXS
                            onClicked: artistSel.toggleMode()
                        }
                        SortButton { visible: root.sortPage !== ""; page: root.sortPage }
                    }
                }
            }
            Item {
                visible: (root.browserPage === "" && root.sortPage !== "") || root.toggleText !== ""
                width: grid.width - grid.gap
                height: Style.buttonHeightXS
                // Roon: "4 of 879 composers · Show all composers" on one line.
                // The switch is an inline link (a text button's padding made the gap after "·" wider).
                Row {
                    visible: root.toggleText !== ""
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Style.spacingS
                    LineText { text: root.countText; color: Style.onSurfaceVariant }
                    LineText { text: "·"; color: Style.onSurfaceVariant }
                    LinkText {
                        objectName: "composersToggle"
                        text: root.toggleText
                        color: Style.primary
                        font.weight: Style.fontWeightMedium
                        onActivated: root.toggled()
                    }
                }
                SortButton { visible: root.sortPage !== "" && root.browserPage === ""; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; page: root.sortPage }
            }
            // Roon's empty card: "You don't have any classical composers" + Show all composers.
            Column {
                visible: root.emptyText !== "" && root.artists.count === 0 && !root.artists.loading && !bar.narrowed
                topPadding: Style.spacingXL
                spacing: Style.spacingM
                LineText { text: root.emptyText; font.pixelSize: Style.fontSizeLarge; color: Style.onSurfaceVariant }
                LoomButton { visible: root.toggleText !== ""; variant: "tonal"; text: root.toggleText; onClicked: root.toggled() }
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
                onClicked: root.selecting ? root.pick(cell) : root.openArtist(cell.key)
                selecting: root.selecting
                ticked: root.selecting && artistSel.ticked(cell.model.oid)
                selectable: root.selectable
                onSelectRequested: { if (!artistSel.active) artistSel.begin(); root.pick(cell); }
                menuKind: root.browserPage === "composers" ? "composer" : "artist"
                menuOid: cell.model.oid || ""
                menuHint: ({ title: cell.name, image: cell.image, round: true })
            }
        }
    }
    SelectionBar { sel: artistSel; visible: artistSel.active }
}
