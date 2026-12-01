import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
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
    readonly property var all: h[kind] || []
    readonly property var shown: {
        const q = filterText.trim().toLowerCase();
        if (q === "")
            return all;
        return all.filter(r => [r.title, r.name, r.artist, r.subtitle, r.detail].some(f => String(f || "").toLowerCase().indexOf(q) >= 0));
    }
    readonly property bool artists: kind === "recentArtists"
    readonly property bool playlists: kind === "roonPlaylists"
    readonly property bool compact: width < Kirigami.Units.gridUnit * 36
    // Screenshot hook: "filter_<text>".
    onNavArgsChanged: if (navArgs && navArgs.shot && String(navArgs.shot).indexOf("filter_") === 0) filterText = String(navArgs.shot).substring(7)

    GridView {
        id: grid
        readonly property real gap: Kirigami.Units.largeSpacing
        readonly property int columns: Math.max(2, Math.floor(width / (Kirigami.Units.gridUnit * (pg.artists ? 9.5 : 11))))
        clip: true
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth - gap + Kirigami.Units.gridUnit * (pg.artists ? 2.2 : 4.3)
        model: pg.shown
        boundsBehavior: Flickable.StopAtBounds

        header: Item {
            width: grid.width
            height: headRow.implicitHeight + Kirigami.Units.largeSpacing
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

        delegate: Item {
            id: cell
            required property var modelData
            readonly property bool isTrack: modelData.kind === "track"
            width: grid.cellWidth
            height: grid.cellHeight
            AlbumCell {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width - grid.gap
                circle: pg.artists
                imageKey: cell.modelData.image || ""
                title: cell.modelData.title || cell.modelData.name || ""
                subtitle: pg.artists ? "" : cell.isTrack ? "on " + (cell.modelData.detail || "") : (cell.modelData.artist || cell.modelData.subtitle || "")
                // "Added 11 days ago" / "Played today" where Home has it, else the album's format line.
                detail: pg.artists ? "" : cell.isTrack ? "by " + (cell.modelData.subtitle || "") : (cell.modelData.when || cell.modelData.format || "")
                compilation: !!cell.modelData.compilation
                rating: cell.modelData.rating === undefined ? -1 : cell.modelData.rating
                isPick: !!cell.modelData.isPick
                playable: !pg.artists && (pg.playlists ? !!cell.modelData.oid : cell.isTrack ? !!cell.modelData.oid : !!cell.modelData.key)
                menuKind: pg.artists ? "artist" : pg.playlists ? "playlist" : cell.isTrack ? "track" : "album"
                menuOid: cell.modelData.oid || ""
                menuKey: cell.isTrack ? (cell.modelData.albumKey || "") : (cell.modelData.key || "")
                onClicked: {
                    if (pg.artists) root.openArtist(cell.modelData.key);
                    else if (pg.playlists) root.openPlaylist(cell.modelData.oid);
                    else root.openAlbum(cell.isTrack ? cell.modelData.albumKey : cell.modelData.key);
                }
                onPlayClicked: {
                    if (pg.playlists) Roon.playHome("playlist", cell.modelData.oid);
                    else if (cell.isTrack) Roon.trackAction(cell.modelData.oid, "now");
                    else Roon.playAlbum(cell.modelData.key, "now");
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
