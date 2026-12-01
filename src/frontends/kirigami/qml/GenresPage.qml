import QtQuick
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
    // Ctrl+A / Ctrl+D select genre tiles, Esc leaves the selection (LB-76, GMS_select_all / GMS_select_none). loomd has no
    // selection bar for genres, so the page keeps the ticks itself (and Main's Ctrl+A / Ctrl+D stay enabled on this page).
    property var picked: ({})
    property bool selecting: false
    readonly property int pickedCount: Object.keys(picked).length
    function toggleTile(title) {
        const p = Object.assign({}, picked);
        if (p[title]) delete p[title]; else p[title] = true;
        picked = p;
        selecting = true;
    }
    function selectAll() {
        const p = {};
        for (const g of snap.items)
            p[g.title] = true;
        picked = p;
        selecting = true;
    }
    function selectNone() { picked = ({}); selecting = false; }
    function activateFilter() { if (bar) bar.activateFilter(); }
    function shotSelect() { selectAll(); }

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property int columns: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * 15)))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: Math.round((cellWidth - gap) * 0.56) + gap
        model: snap.items
        boundsBehavior: Flickable.StopAtBounds
        focus: true
        Component.onCompleted: forceActiveFocus()
        Keys.onEscapePressed: ev => { if (pg.selecting) { pg.selectNone(); ev.accepted = true; } else { ev.accepted = false; } }
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: grid.forceActiveFocus() }

        header: Item {
            width: grid.width
            height: headRow.implicitHeight + Kirigami.Units.largeSpacing
            ColumnLayout {
                id: headRow
                x: Kirigami.Units.smallSpacing
                width: parent.width - Kirigami.Units.smallSpacing * 2
                spacing: Kirigami.Units.smallSpacing
                RowLayout {
                    Layout.fillWidth: true
                    spacing: Kirigami.Units.smallSpacing
                    Controls.Label {
                        text: pg.selecting ? pg.pickedCount + " selected" : pg.rows.count > 0 ? Ui.plural(pg.rows.count, "genre") : ""
                        color: pg.selecting ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                        font.weight: pg.selecting ? Font.DemiBold : Font.Normal
                    }
                    Item { Layout.fillWidth: true }
                    Controls.ToolButton {
                        visible: pg.selecting
                        icon.name: "edit-select-all"
                        text: "Select all"
                        onClicked: pg.selectAll()
                    }
                    Controls.ToolButton {
                        visible: pg.selecting
                        icon.name: "edit-select-none"
                        text: "Select none"
                        onClicked: pg.selectNone()
                    }
                    Controls.ToolButton {
                        visible: pg.selecting
                        icon.name: "window-close-symbolic"
                        text: "Done"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: "Leave selection (Esc)"
                        onClicked: pg.selectNone()
                    }
                    Controls.ToolButton {
                        visible: !pg.selecting && pg.rows.count > 0
                        icon.name: "edit-select-all"
                        text: "Select"
                        display: Controls.AbstractButton.IconOnly
                        Controls.ToolTip.visible: hovered
                        Controls.ToolTip.text: "Select genres (or Ctrl+click)"
                        onClicked: pg.selecting = true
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

        delegate: Item {
            id: cell
            required property var modelData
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
                    visible: !!pg.picked[cell.modelData.title]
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
                    onClicked: if (!genreMenu.consumed) { if (pg.selecting) pg.toggleTile(cell.modelData.title); else root.openGenre(cell.modelData.title); }
                }
                // Ctrl+click ticks the tile (and starts selecting), as in any file list.
                TapHandler {
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    acceptedModifiers: Qt.ControlModifier
                    onTapped: { genreMenu.consumed = true; pg.toggleTile(cell.modelData.title); }
                }
                ContextTrigger {
                    id: genreMenu
                    menuKind: "genre"
                    menuOid: cell.modelData.oid || ""
                    menuHint: ({ title: cell.modelData.title || "", image: cell.modelData.image || "" })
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
