import QtQuick
import LoomKirigami

// My Tracks (survey N5c): #, Track (cover + title), Length, Album artist, Album, Release date.
TablePage {
    listName: "tracks"
    sortPage: "tracks"
    noun: "tracks"
    menuKind: "track"
    filterable: true
    libraryBar: true
    selectRole: "oid"
    placeholderIcon: "audio-x-generic"
    emptyText: "No tracks found."
    columns: [
        { id: "number", role: "number", title: "#", sort: "", width: 2, tnum: true, fixed: false },
        { id: "track", role: "title", title: "Track", sort: "title", flex: 3, art: true, fixed: true },
        { id: "length", role: "trailing", title: "Length", sort: "length", width: 4.5, tnum: true },
        { id: "artist", role: "subtitle", title: "Album artist", sort: "album_artist", flex: 2 },
        { id: "album", role: "albumTitle", title: "Album", sort: "album", flex: 2, link: true },
        { id: "date", role: "date", title: "Release date", sort: "date", width: 6, tnum: true },
        // The gear menu's extra columns (Roon's table): off until chosen.
        { id: "trackArtist", role: "artist", title: "Artist", sort: "artist", flex: 2, off: true },
        { id: "composer", role: "composer", title: "Composer", sort: "composer", flex: 1.5, off: true },
        { id: "added", role: "dateAdded", title: "Date added", sort: "added", width: 7, tnum: true, off: true },
        { id: "dr", role: "dynamicRange", title: "Dynamic range", sort: "dynamic_range", width: 6.5, tnum: true, off: true },
        { id: "plays", role: "plays", title: "Plays", sort: "plays", width: 3.5, tnum: true, off: true },
        { id: "lastPlayed", role: "lastPlayed", title: "Last played", sort: "last_played", width: 7, tnum: true, off: true },
        { id: "path", role: "path", title: "Path", sort: "path", flex: 2, off: true }
    ]
}
