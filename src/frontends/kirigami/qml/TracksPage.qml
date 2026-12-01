import QtQuick
import LoomKirigami

// My Tracks (survey N5c): #, Track (cover + title), Length, Album artist, Album, Release date.
TablePage {
    listName: "tracks"
    sortPage: "tracks"
    noun: "tracks"
    menuKind: "track"
    filterable: true
    placeholderIcon: "audio-x-generic"
    emptyText: "No tracks found."
    columns: [
        { id: "number", role: "number", title: "#", sort: "", width: 2, tnum: true, fixed: false },
        { id: "track", role: "title", title: "Track", sort: "title", flex: 3, art: true, fixed: true },
        { id: "length", role: "trailing", title: "Length", sort: "length", width: 4.5, tnum: true },
        { id: "artist", role: "subtitle", title: "Album artist", sort: "album_artist", flex: 2 },
        { id: "album", role: "albumTitle", title: "Album", sort: "album", flex: 2, link: true },
        { id: "date", role: "date", title: "Release date", sort: "date", width: 6, tnum: true }
    ]
}
