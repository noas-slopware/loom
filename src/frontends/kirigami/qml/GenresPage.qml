import QtQuick
import QtQml.Models
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Genres (survey N11): a mosaic of photo tiles with the genre's name, sorted by number of albums
// (or by name, Roon's SORT BY menu). A tile opens the genre page.
Kirigami.ScrollablePage {
    id: pg
    title: "Genres"
    property var navArgs: ({})
    function reload() { Roon.loadList("genres"); }

    // The Core filters the list (browserView "genres", every word in the name), like Roon's GenreBrowser.
    readonly property var rows: Roon.list("genres")
    readonly property var gviews: Roon.browserViews || ({})
    readonly property string filterText: (gviews.genres || ({})).filter || ""
    RowSnapshot { id: snap; rows: pg.rows }

    // Screenshot hook (Main passes the page's key as navArgs.shot): "filter_<text>".
    property var bar: null
    onNavArgsChanged: if (navArgs && navArgs.shot) shotTimer.restart()
    Timer {
        id: shotTimer
        interval: 2500
        onTriggered: if (pg.bar) pg.bar.shot(String(pg.navArgs.shot))
    }

    Component.onCompleted: reload()
    Connections {
        target: Roon
        function onConnectionChanged() { if (Roon.internalLink === "connected") pg.reload(); }
        // The sort lives in loomd; its answer re-lists the genres.
    }

    // Screenshot hook ("genres@shotRowMenu"): the second cover's right-click menu.
    function shotRowMenu() { const it = grid.itemAtIndex(1); if (it) it.shotMenu(); }
    // Ctrl+A / Ctrl+D select genre tiles, Esc leaves the selection (LB-76, GMS_select_all / GMS_select_none). Roon's genre
    // browser uses the generic selection bar (genrebrowser.broo:1031-1066): loomd serves it for surface "genres", kind "genre".
    SelectionState {
        id: selState
        provider: function () { const out = []; for (let i = 0; i < pg.rows.count; i++) out.push({ oid: pg.rows.get(i).oid, i: i }); return out; }
    }
    readonly property bool selecting: selState.active
    readonly property bool selectionActive: selState.active
    function toggleTile(cell) { selState.active = true; selState.toggle(cell.oid, cell.index); }
    function selectAll() { selState.active = true; selState.selectAll(); }
    function selectNone() { selState.end(); }
    header: Controls.ToolBar {
        visible: selState.active
        height: visible ? implicitHeight : 0
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar {
            sel: selState
            surface: "genres"
            kind: "genre"
            menuContext: "grid"
        }
    }
    function activateFilter() { if (bar) bar.activateFilter(); }
    function shotSelect() { selState.active = true; selState.toggle(rows.get(0).oid, 0); selState.toggle(rows.get(1).oid, 1); }

    GridView {
        id: grid
        currentIndex: -1   // no current cell: new rows would make cell 0 current and take the focus from the filter in the header
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
        readonly property real gap: Kirigami.Units.largeSpacing
        // The page gutter is largeSpacing, as on Albums: the cells keep gap / 2 each, the grid's margins make up the rest
        // (the covers sat 4 px left of every other page's edge).
        readonly property real inset: Math.max(0, Kirigami.Units.largeSpacing - gap / 2)
        leftMargin: inset
        rightMargin: inset
        readonly property int columns: Math.max(2, Math.floor((width - inset * 2) / (Kirigami.Units.gridUnit * 15)))
        clip: true
        cellWidth: Math.floor((width - inset * 2) / columns)
        cellHeight: Math.round((cellWidth - gap) * 0.56) + gap
        // One model object for the page's life, so a new array comes in as rows removed and inserted (see HomeMorePage):
        // given the array itself, the view makes cell 0 current on every reload and takes the focus from the Filter.
        model: DelegateModel {
            model: snap.items
            delegate: Item {
                id: cell
                required property var modelData
                required property int index
                function shotMenu() { genreMenu.fireCentre(); }
                width: grid.cellWidth
                height: grid.cellHeight
                Item {
                    anchors.fill: parent
                    anchors.margins: grid.gap / 2
                    CoverImage {
                        anchors.fill: parent
                        imageKey: cell.modelData.image || ""
                        requestSize: 480
                        radius: Kirigami.Units.cornerRadius * 2
                        fallbackIcon: "view-media-genre"
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: Kirigami.Units.cornerRadius * 2
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.22) }
                            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.68) }
                        }
                    }
                    Controls.Label {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.largeSpacing * 2
                        horizontalAlignment: Text.AlignHCenter
                        text: cell.modelData.title || ""
                        color: "white"
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.5
                        font.weight: Font.DemiBold
                        style: Text.Raised
                        styleColor: Qt.rgba(0, 0, 0, 0.5)
                    }
                    Controls.Label {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: Kirigami.Units.smallSpacing * 1.5
                        text: cell.modelData.trailing || ""
                        color: Qt.rgba(1, 1, 1, 0.85)
                        font: Ui.smallFont
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: Kirigami.Units.cornerRadius * 2
                        color: "white"
                        opacity: tap.containsMouse ? 0.1 : 0
                    }
                    // A ticked tile: the accent border and a check.
                    Rectangle {
                        anchors.fill: parent
                        visible: selState.isPicked(cell.modelData.oid)
                        radius: Kirigami.Units.cornerRadius * 2
                        color: Kirigami.ColorUtils.tintWithAlpha("transparent", Kirigami.Theme.highlightColor, 0.25)
                        border.width: 3
                        border.color: Kirigami.Theme.highlightColor
                        Kirigami.Icon {
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.margins: Kirigami.Units.smallSpacing
                            width: Kirigami.Units.iconSizes.smallMedium
                            height: width
                            source: "emblem-ok-symbolic"
                            color: Kirigami.Theme.highlightedTextColor
                            isMask: true
                            Rectangle { anchors.fill: parent; anchors.margins: -3; z: -1; radius: width / 2; color: Kirigami.Theme.highlightColor }
                        }
                    }
                    MouseArea {
                        id: tap
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onPressed: genreMenu.consumed = false
                        onClicked: if (!genreMenu.consumed) { if (pg.selecting) pg.toggleTile({ oid: cell.modelData.oid, index: cell.index }); else root.openGenre(cell.modelData.title); }
                    }
                    // Ctrl+click ticks the tile (and starts selecting), as in any file list.
                    TapHandler {
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        acceptedModifiers: Qt.ControlModifier
                        onTapped: { genreMenu.consumed = true; pg.toggleTile({ oid: cell.modelData.oid, index: cell.index }); }
                    }
                    ContextTrigger {
                        id: genreMenu
                        menuKind: "genre"
                        menuOid: cell.modelData.oid || ""
                        menuHint: ({ title: cell.modelData.title || "", image: cell.modelData.image || "" })
                    }
                }
            }
        }
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Component.onCompleted: forceActiveFocus()
        Keys.onEscapePressed: ev => { if (pg.selecting) { pg.selectNone(); ev.accepted = true; } else { ev.accepted = false; } }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: grid.forceActiveFocus() }

        header: Item {
            width: grid.width - grid.inset * 2
            // largeSpacing to the covers, as on Albums (the cells' own gap / 2 counts).
            height: headRow.implicitHeight + Kirigami.Units.largeSpacing - grid.gap / 2
            // The bar below grows once its sort and filter are known; a grid keeps its contentY meanwhile, so the page
            // opened scrolled by that growth, with "24 genres" under the title bar. At the top it stays at the top.
            property real lastHeight: 0
            onHeightChanged: {
                const top = grid.contentY <= 1 - lastHeight;
                lastHeight = height;
                if (top && !grid.dragging && !grid.flicking)
                    Qt.callLater(() => { grid.contentY = grid.originY; });   // Qt 6.8's positionViewAtBeginning can leave the header above the top
            }
            ColumnLayout {
                id: headRow
                x: Kirigami.Units.largeSpacing - grid.inset
                width: parent.width - (Kirigami.Units.largeSpacing - grid.inset) * 2
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: pg.rows.count > 0 ? Ui.plural(pg.rows.count, "genre") : ""
                        color: Kirigami.Theme.disabledTextColor
                    }
                    Item { Layout.fillWidth: true }
                    Controls.ToolButton {
                        visible: !pg.selecting && pg.rows.count > 0
                        icon.name: "edit-select-all"
                        text: "Select"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                        Controls.ToolTip.text: "Select genres (or Ctrl+click)"
                        onClicked: selState.active = true
                    }
                }
                BrowserBar {
                    id: browserBar
                    Layout.fillWidth: true
                    page: "genres"
                    Component.onCompleted: pg.bar = browserBar
                }
            }
        }


        Controls.BusyIndicator {
            anchors.centerIn: parent
            visible: pg.rows.count === 0 && pg.rows.loading
            running: visible
        }

        // Roon's empty card (genrebrowser_empty_no_genres).
        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: snap.items.length === 0 && !pg.rows.loading
            iconName: "view-media-genre"
            text: pg.filterText !== "" ? "No genres match \"" + pg.filterText + "\"" : "We didn't find any genres in your library"
        }
    }
}
