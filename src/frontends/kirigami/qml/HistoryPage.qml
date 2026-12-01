import QtQuick
import LoomKirigami

// History (survey "History"): plays under day headings (Today, Yesterday, ...), each row the time,
// cover, track, length, artist and album; a row plays the track again, ⋯ is the track menu.
TablePage {
    listName: "history"
    sortPage: "history"
    noun: "plays"
    menuKind: "track"
    menuContext: "history"
    sectionRole: "section"
    selectable: true
    filterable: true
    browserTools: false
    selectRole: "playOid"
    placeholderIcon: "view-history"
    emptyText: "No play history yet."
    columns: [
        { id: "played", role: "trailing", title: "Played", sort: "", width: 5.5, tnum: true },
        { id: "track", role: "title", title: "Track name", sort: "", flex: 3, art: true, fixed: true },
        { id: "length", role: "length", title: "Length", sort: "", width: 4, tnum: true, format: "time" },
        { id: "artist", role: "subtitle", title: "Artist", sort: "", flex: 2 },
        { id: "album", role: "albumTitle", title: "Album / Show", sort: "", flex: 2, link: true }
    ]
}
