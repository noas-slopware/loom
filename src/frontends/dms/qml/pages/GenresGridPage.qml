import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's genre browser (component_genre_browser, genrebrowser.broo:63): photo tiles, wide (16:7) on large windows and
// square on small ones, the name in the display face at the bottom; a click opens the genre. The text filter (loomd
// filters list:genres like Roon's client) and the sort sit in the browser bar. While loading a spinner; nothing at all:
// "We didn't find any genres in your library"; a filter that matches nothing: `No genres match "..."`.
Item {
    id: root
    signal openGenre(string name)
    readonly property var rows: Roon.list("genres")
    readonly property real margin: Ui.spacingXL
    property var bar: null
    function focusFilter() { if (bar) bar.focusFilter(); }
    function setFilterText(t) { if (bar) bar.shotFilter(t); }
    readonly property string filterText: Roon.browserViews.genres ? Roon.browserViews.genres.filter || "" : ""
    Component.onCompleted: Roon.loadList("genres")

    GridView {
        id: grid
        anchors.fill: parent
        anchors.leftMargin: root.margin - gap / 2
        anchors.rightMargin: root.margin - gap / 2
        readonly property real gap: Ui.spacingM
        readonly property bool wide: width > 700
        readonly property int columns: wide ? Math.max(2, Math.floor(width / 360)) : 2
        cellWidth: width / columns
        cellHeight: wide ? (cellWidth - gap) * 7 / 16 + gap : cellWidth
        clip: true
        model: root.rows
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        SmoothWheel {}
        header: Column {
            width: grid.width
            leftPadding: grid.gap / 2
            bottomPadding: Ui.spacingL
            spacing: Ui.spacingL
            PageHeader { title: "Genres"; subtitle: root.rows.count > 0 ? Ui.countOf(root.rows.count, "genres") : "" }
            BrowserBar {
                id: genresBar
                page: "genres"
                noun: "genres"
                hasFocus: false; hasHeart: false; hasPlay: false
                barWidth: grid.width - grid.gap
                Component.onCompleted: root.bar = genresBar
                tools: Component { SortButton { page: "genres" } }
            }
            BusyIndicator { visible: root.rows.loading && root.rows.count === 0; running: visible; width: 64; height: 64 }
            StyledText {
                visible: !root.rows.loading && root.rows.count === 0
                text: root.filterText !== "" ? "No genres match \"" + root.filterText + "\"" : "We didn't find any genres in your library"
                color: Theme.onSurfaceVariant
                font.pixelSize: Ui.fontSizeLarge
            }
        }
        delegate: Item {
            id: cell
            required property var model
            required property int index
            width: grid.cellWidth
            height: grid.cellHeight
            Item {
                anchors.fill: parent
                anchors.margins: grid.gap / 2
                CoverArt { anchors.fill: parent; imageKey: cell.model.image || ""; radius: Theme.radius("l"); placeholderIcon: "category"; requestSize: 640 }
                Rectangle {
                    anchors.fill: parent
                    radius: Theme.radius("l")
                    color: cell.model.image ? "transparent" : Theme.primaryContainer
                    gradient: cell.model.image ? scrim : null
                    Gradient { id: scrim; GradientStop { position: 0.35; color: "transparent" } GradientStop { position: 1.0; color: Theme.withAlpha("#000000", 0.6) } }
                }
                StyledText {
                    anchors.left: parent.left; anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: Ui.spacingL
                    text: cell.model.title || ""
                    color: cell.model.image ? "#ffffff" : Theme.onPrimaryContainer
                    font.family: Ui.displayFamily(text); font.weight: Ui.displayWeight(text)
                    font.pixelSize: grid.wide ? Ui.fontSizeXXLarge : Ui.fontSizeXLarge
                    renderType: Text.QtRendering
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                }
                StateLayer { radius: Theme.radius("l"); stateColor: "#ffffff"; hovered: area.containsMouse; pressed: area.pressed }
                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: { if (!ctx.consumeClick()) root.openGenre(cell.model.title || cell.model.key); } }
                ContextTap { id: ctx; onRequested: (x, y) => { if (cell.model.oid) Ui.contextMenu("genre", String(cell.model.oid), cell, x, y, { title: cell.model.title || cell.model.key || "", play: false }); } }
            }
        }
    }
}
