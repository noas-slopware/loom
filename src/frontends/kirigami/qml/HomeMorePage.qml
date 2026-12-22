import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQml.Models
import org.kde.kirigami as Kirigami
import LoomKirigami

// Home's MORE pages: one Home shelf in full (Recent activity, New releases for you, Playlists by Roon,
// Your recent artists), as a grid with a Filter. The rows are the ones Home already holds
// (Roon.home[kind]); recent activity rows say when ("Played today", "Added 11 days ago").
// args: { kind: "recentPlayed" | "recentAdded" | "newAlbums" | "newSingles" | "roonPlaylists" | "recentArtists", title }
Kirigami.ScrollablePage {
    id: pg
    property var navArgs: ({})
    property string kind: "recentPlayed"
    property string heading: ""
    function reload() { Roon.loadHome(); }
    title: heading

    readonly property var h: Roon.home || ({})
    property string filterText: ""
    // Every RecentItem kind where loomd has them (home.recents), else the older albums-and-tracks lists.
    readonly property var all: kind === "recentPlayed" && h.recents && h.recents.played ? h.recents.played
                             : kind === "recentAdded" && h.recents && h.recents.added ? h.recents.added : (h[kind] || [])
    readonly property var shown: {
        const q = filterText.trim().toLowerCase();
        if (q === "")
            return all;
        return all.filter(r => [r.title, r.name, r.artist, r.subtitle, r.detail].some(f => String(f || "").toLowerCase().indexOf(q) >= 0));
    }
    readonly property bool artists: kind === "recentArtists"
    readonly property bool playlists: kind === "roonPlaylists"
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    // Roon's selection bar on a Home list too: one kind at a time.
    property string selKind: "album"
    property int pickSeq: 0
    readonly property bool selectionActive: selState.active
    SelectionState { id: selState; onActiveChanged: if (!active) pg.selKind = "album" }
    function pick(kind, oid, key) {
        if (!oid)
            return;
        if (selState.has && selKind !== kind)
            selState.selectNone();
        selKind = kind;
        selState.toggle(oid, ++pickSeq, "", key || "");
    }
    function selectNone() { selState.selectNone(); }
    header: Controls.ToolBar {
        visible: selState.active
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
        contentItem: SelectionBar { sel: selState; surface: "home"; kind: pg.selKind; dropdown: false; menuContext: "home" }
    }
    // Screenshot hook: "filter_<text>".
    onNavArgsChanged: if (navArgs && navArgs.shot && String(navArgs.shot).indexOf("filter_") === 0) filterText = String(navArgs.shot).substring(7)

    GridView {
        id: grid
        currentIndex: -1   // no current cell: new rows would make cell 0 current and take the focus from the filter in the header
        HeaderFocus { view: grid }
        // With no current cell, Qt moves Down to -1 + columns (the end of row 1): start at cell 0 instead, as a list does.
        Keys.onDownPressed: ev => { if (currentIndex < 0) currentIndex = 0; else ev.accepted = false; }
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property int columns: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * (pg.artists ? 9.5 : 11))))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth - gap + Kirigami.Units.gridUnit * (pg.artists ? 2.2 : 4.3)
        // One model object for the page's life: a new array then comes in as rows removed and inserted. Given the array
        // itself, the view takes every new one as a new model, makes cell 0 current and gives it the focus, which took
        // it from the Filter in the header after one letter.
        model: DelegateModel {
            model: pg.shown
            delegate: Item {
                id: cell
                required property var modelData
                readonly property bool isTrack: modelData.kind === "track"
                width: grid.cellWidth
                height: grid.cellHeight
                RecentCell {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: parent.width - grid.gap
                    row: cell.modelData
                    forceKind: pg.artists ? "artist" : pg.playlists ? "playlist" : ""
                    selectMode: selState.active
                    picked: selState.isPicked(selOid)
                    onToggled: (kind, oid, key) => pg.pick(kind, oid, key)
                }
            }
        }
        boundsBehavior: Flickable.StopAtBounds

        header: Item {
            width: grid.width
            height: headRow.implicitHeight + Kirigami.Units.largeSpacing
            // A header that grows after the first frame must not leave the page scrolled: at the top it stays at the top.
            property real lastHeight: 0
            onHeightChanged: {
                const top = grid.contentY <= 1 - lastHeight;
                lastHeight = height;
                if (top && !grid.dragging && !grid.flicking)
                    Qt.callLater(() => { grid.contentY = grid.originY; });   // Qt 6.8's positionViewAtBeginning can leave the header above the top
            }
            RowLayout {
                id: headRow
                x: Kirigami.Units.smallSpacing
                width: parent.width - Kirigami.Units.smallSpacing * 2
                spacing: Kirigami.Units.smallSpacing
                Controls.Label {
                    text: pg.filterText.trim() !== "" ? pg.shown.length + " of " + pg.all.length : pg.all.length + (pg.artists ? " artists" : pg.playlists ? " playlists" : " albums")
                    color: Kirigami.Theme.disabledTextColor
                }
                Item { Layout.fillWidth: true }
                Kirigami.SearchField {
                    Layout.fillWidth: pg.compact
                    Layout.preferredWidth: pg.compact ? -1 : Kirigami.Units.gridUnit * 12
                    placeholderText: "Filter"
                    text: pg.filterText
                    onTextEdited: pg.filterText = text
                }
            }
        }

        EmptyState {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: grid.count === 0
            iconName: "view-filter"
            text: pg.filterText.trim() !== "" ? "Nothing matches “" + pg.filterText.trim() + "”" : "Nothing here yet."
        }
    }
}
