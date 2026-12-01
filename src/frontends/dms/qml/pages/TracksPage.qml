import QtQuick
import Loom

// My Tracks [N5c]: Roon's default columns, the column chooser (gear) with the extra columns the rows carry, and the
// selection bar (widgets/LibrarySelectionActions.qml): select all / none, Play now / Add next / Queue, more, Edit, Delete.
TablePage {
    id: root
    signal trackMenu(string oid, var item, var hint)
    rows: Roon.library("tracks"); title: "My Tracks"; noun: "tracks"; showMore: true; sortPage: "tracks"
    browserPage: "tracks"; smartPlaylist: true
    // Roon's defaults; filterKey is the column's own text search (docs: Browser views, view.columns).
    columns: [
        { role: "number", title: "#", sort: "", width: 32, tnum: true },
        { role: "title", title: "Track", sort: "title", flex: 3, art: true, filterKey: "title" },
        { role: "trailing", title: "Length", sort: "length", width: 64, tnum: true },
        { role: "subtitle", title: "Album artist", sort: "album_artist", flex: 2, filterKey: "albumArtist" },
        { role: "albumTitle", title: "Album", sort: "album", flex: 2, filterKey: "album" },
        { role: "date", title: "Release date", sort: "date", width: 96, tnum: true }
    ]
    // Off by default (Roon's gear menu); the rows carry them and sorts.tracks has the keys.
    extraColumns: [
        { role: "artist", title: "Artist", sort: "artist", flex: 2, filterKey: "artist" },
        { role: "composer", title: "Composer", sort: "composer", flex: 2, filterKey: "composer" },
        { role: "dateAdded", title: "Date added", sort: "added", width: 112, tnum: true },
        { role: "dynamicRange", title: "Dynamic range", sort: "dynamic_range", width: 120, tnum: true },
        { role: "plays", title: "Plays", sort: "plays", width: 64, tnum: true },
        { role: "lastPlayed", title: "Last played", sort: "last_played", width: 112 },
        { role: "path", title: "Path", sort: "path", flex: 3, filterKey: "path" }
    ]
    selectRole: "oid"
    onActivated: row => Roon.trackAction(row.oid, "now")
    onMoreRequested: (row, item) => root.trackMenu(row.oid, item, { context: "tracks", title: row.title, subtitle: row.subtitle, image: row.image })
    selectionActions: Component {
        LibrarySelectionActions {
            kind: "track"
            picked: root.selectedRows()
            wide: root.width >= 640
            onFinished: root.closeSelection()
        }
    }
    }
