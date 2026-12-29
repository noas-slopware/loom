import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// Roon's nugs pages that list one shelf:
// - artists of a performance year (component_nugs_view_artists_by_year): artist cards "Name (N)", "No artists available";
// - a song's shows (component_nugs_song_releases) and a venue's shows (component_nugs_venue_releases): the header "Song" /
//   "Location" over the title, "1 show" / "N shows", "Live shows", the Filter ("/"), the show grid, "No releases found for
//   this song" / "... for this location", and `No matches for "..."` when the filter finds nothing.
DFlickable {
    id: root
    property string mode: "year"          // year | song | venue
    property var args: ({})
    signal openAlbum(string key)
    signal openArtist(string key)
    readonly property real margin: Style.spacingXL
    readonly property var shelf: mode === "year" ? Roon.shelf("nugs", "GetArtistsByYear", { year: Number(args.year), path: "y" + args.year })
                               : mode === "song" ? Roon.shelf("nugs", "GetSongReleases", { song: args.song || "", path: "s:" + (args.song || "") })
                               : Roon.shelf("nugs", "GetReleasesByVenues", { venues: [Number(args.venue)], path: "v" + args.venue })
    property string filter: ""
    function focusFilter() { ff.open = true; }
    RowsArray { id: rows; source: root.shelf; text: root.filter }
    contentHeight: col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true
    // Song and venue pages page through the shows as they scroll.
    onAtYEndChanged: if (atYEnd && mode !== "year" && shelf && shelf.count < shelf.total) Roon.shelfMore("nugs", mode === "song" ? "GetSongReleases" : "GetReleasesByVenues", mode === "song" ? { song: args.song, path: "s:" + args.song } : { venues: [Number(args.venue)], path: "v" + args.venue })

    Column {
        id: col
        x: root.margin
        width: root.width - root.margin * 2
        spacing: Style.spacingL
        // The label sits on the title (the display face's tall line box already holds it off), not a section gap above it.
        Column {
            spacing: Style.spacingS
            LineText { visible: root.mode !== "year"; text: root.mode === "song" ? "SONG" : "LOCATION"; font.pixelSize: Style.fontSizeSmall; font.weight: Style.fontWeightMedium; color: Style.primary; font.letterSpacing: 1; topPadding: Style.spacingM }
            PageHeader {
                title: root.mode === "year" ? String(root.args.year || "") : root.mode === "song" ? (root.args.song || "") : (root.args.name || "")
                subtitle: root.mode === "year" ? "" : !root.shelf ? "" : root.shelf.total === 1 ? "1 show" : root.shelf.total + " shows"
            }
        }
        Row {
            visible: root.mode !== "year"
            spacing: Style.spacingM
            LineText { anchors.verticalCenter: parent.verticalCenter; text: "Live shows"; font.pixelSize: Style.fontSizeXLarge; font.weight: Style.fontWeightMedium }
            FilterField { id: ff; anchors.verticalCenter: parent.verticalCenter; text: root.filter; onChanged: t => root.filter = t }
        }
        EmptyState {
            visible: !!root.shelf && !root.shelf.loading && root.shelf.count === 0
            width: parent.width
            icon: "event"
            text: root.mode === "year" ? "No artists available" : root.mode === "song" ? "No releases found for this song" : "No releases found for this location"
        }
        LineText {
            visible: root.filter !== "" && rows.rows.length === 0 && !!root.shelf && root.shelf.count > 0
            text: "No matches for \"" + root.filter + "\""
            color: Style.onSurfaceVariant
            font.pixelSize: Style.fontSizeLarge
        }
        LoadingState { visible: !!root.shelf && root.shelf.loading && root.shelf.count === 0; width: parent.width }
        Flow {
            id: grid
            width: parent.width
            spacing: Style.spacingL
            readonly property int columns: Math.max(2, Math.floor((width + spacing) / (Ui.coverCell + spacing)))
            readonly property real cellWidth: (width - (columns - 1) * spacing) / columns
            Repeater {
                model: rows.rows
                delegate: AlbumCell {
                    required property var modelData
                    width: grid.cellWidth
                    readonly property bool artist: root.mode === "year"
                    circle: artist
                    imageKey: modelData.image || ""
                    // Roon's year page: the artist with the year's show count in parentheses.
                    title: artist ? (modelData.title || modelData.name || "") + (modelData.shows ? " (" + modelData.shows + ")" : "") : (modelData.title || "")
                    subtitle: artist ? "" : modelData.artist || ""
                    overline: artist ? "" : modelData.date || ""
                    onClicked: artist ? root.openArtist(modelData.key) : root.openAlbum(modelData.key)
                    menuKind: artist ? "artist" : "album"
                    menuOid: modelData.oid || ""
                    menuHint: artist ? ({ title: modelData.title || "", image: modelData.image || "", round: true }) : ({ title: modelData.title || "", subtitle: modelData.artist || "", image: modelData.image || "", albumKey: modelData.key || "" })
                    playable: !artist
                    onPlayClicked: Roon.playAlbum(modelData.key, "now")
                }
            }
        }
    }
}
