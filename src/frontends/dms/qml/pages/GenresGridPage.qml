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
    // Roon's genre selection (GMS_select_all / GMS_select_none): the shared bar from loomd's `selectionBar` (surface genres, kind genre).
    SelectionState {
        id: genSel
        surface: "genres"; kind: "genre"; context: "grid"
        loadedRows: function () { const out = []; for (let i = 0; i < root.rows.count; i++) { const r = root.rows.get(i); if (r && r.oid) out.push({ key: String(r.oid), row: { oid: String(r.oid) } }); } return out; }
    }
    readonly property alias sel: genSel
    readonly property bool selecting: genSel.active
    function closeSelection() { genSel.close(); }
    Shortcut { sequence: "Ctrl+A"; enabled: root.visible; onActivated: { if (!genSel.active) genSel.begin(); genSel.selectAll(); } }
    Shortcut { sequence: "Ctrl+D"; enabled: root.selecting && root.visible; onActivated: genSel.selectNone() }
    Shortcut { sequence: "Esc"; enabled: root.selecting && root.visible; onActivated: genSel.close() }
    function focusFilter() { if (bar) bar.focusFilter(); }
    function setFilterText(t) { if (bar) bar.shotFilter(t); }
    readonly property string filterText: Roon.browserViews.genres ? Roon.browserViews.genres.filter || "" : ""
    Component.onCompleted: Roon.loadList("genres")

    GridView {
        id: grid
        currentIndex: -1   // no current row: new rows would take the focus from the header's search field (see TablePage)
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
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
                tools: Component {
                    Row {
                        spacing: Ui.spacingS
                        DButton {
                            variant: genSel.active ? "filled" : "tonal"
                            iconName: "checklist"; text: "Select"; buttonHeight: Ui.buttonHeightXS
                            onClicked: genSel.toggleMode()
                        }
                        SortButton { page: "genres" }
                    }
                }
            }
            LoadingState { visible: root.rows.loading && root.rows.count === 0; width: parent.width - grid.gap }
            EmptyState {
                visible: !root.rows.loading && root.rows.count === 0
                width: parent.width - grid.gap
                icon: "category"
                text: root.filterText !== "" ? "No genres match \"" + root.filterText + "\"" : "We didn't find any genres in your library"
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
                // A picked tile: a wash of the primary colour and a tick.
                readonly property bool ticked: genSel.active && genSel.ticked(String(cell.model.oid || ""))
                Rectangle { anchors.fill: parent; radius: Theme.radius("l"); visible: parent.ticked; color: Theme.withAlpha(Theme.primary, 0.45); border.width: 3; border.color: Theme.primary }
                DIcon { visible: parent.ticked; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: Ui.spacingM; name: "check_circle"; filled: true; color: "#ffffff" }
                StateLayer { radius: Theme.radius("l"); stateColor: "#ffffff"; hovered: area.containsMouse; pressed: area.pressed }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: mouse => {
                        if (ctx.consumeClick()) return;
                        const oid = String(cell.model.oid || "");
                        if (genSel.active && oid) genSel.toggle(oid, { oid: oid });
                        else if ((mouse.modifiers & Qt.ControlModifier) && oid) { genSel.begin(); genSel.toggle(oid, { oid: oid }); }
                        else root.openGenre(cell.model.title || cell.model.key);
                    }
                }
                ContextTap { id: ctx; onRequested: (x, y) => { if (cell.model.oid) Ui.contextMenu("genre", String(cell.model.oid), cell, x, y, { title: cell.model.title || cell.model.key || "", play: false }); } }
            }
        }
    }
    SelectionBar { sel: genSel; visible: genSel.active }
}
