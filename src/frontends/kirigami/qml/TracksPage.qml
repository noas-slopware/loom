import QtQuick
import LoomKirigami

// My Tracks (survey N5c, LB-52, LB-53): the gear lists Roon's columns in Roon's order: Track number, Track name, Length,
// Album artist, Artist, Composer, Album, Release date, Date added, Dynamic range, Plays, Last played, Path.
// The default ones are on; the filterable headers (track name, album artist, artist, composer, album, path) carry the
// search glyph that opens that column's text filter.
TablePage {
    listName: "tracks"
    sortPage: "tracks"
    noun: "tracks"
    singular: "track"
    menuKind: "track"
    columnFilters: true
    selectRole: "oid"
    placeholderIcon: "audio-x-generic"
    emptyText: "You don't have any tracks in your library"
    totalAll: (Roon.home && Roon.home.stats && Roon.home.stats.tracks) || 0
    columns: [
        { id: "number", role: "number", title: "#", menuTitle: "Track number", sort: "", width: 2, tnum: true, fixed: false },
        { id: "track", role: "title", title: "Track name", sort: "title", flex: 3, art: true, fixed: true, filter: "title" },
        { id: "length", role: "trailing", title: "Length", sort: "length", width: 4.5, tnum: true },
        { id: "albumArtist", role: "subtitle", title: "Album artist", sort: "album_artist", flex: 2, filter: "albumArtist" },
        { id: "trackArtist", role: "artist", title: "Artist", sort: "artist", flex: 2, off: true, filter: "artist", people: "artists" },
        { id: "composer", role: "composer", title: "Composer", sort: "composer", flex: 1.5, off: true, filter: "composer", people: "composers" },
        { id: "album", role: "albumTitle", title: "Album", sort: "album", flex: 2, link: true, filter: "album" },
        { id: "date", role: "date", title: "Release date", sort: "date", width: 6, tnum: true },
        // The gear menu's other columns: off until chosen.
        { id: "added", role: "dateAdded", title: "Date added", sort: "added", width: 7, tnum: true, off: true },
        { id: "dr", role: "dynamicRange", title: "Dynamic range", sort: "dynamic_range", width: 6.5, tnum: true, off: true },
        { id: "plays", role: "plays", title: "Plays", sort: "plays", width: 3.5, tnum: true, off: true },
        { id: "lastPlayed", role: "lastPlayed", title: "Last played", sort: "last_played", width: 7, tnum: true, off: true },
        { id: "path", role: "path", title: "Path", sort: "path", flex: 2, off: true, filter: "path" }
    ]
}
