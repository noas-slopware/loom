import QtQuick
import LoomKirigami

// My History (HM-70, HM-71, HM-72): "My History" and the count ("1 play" / "N plays") under it; the columns are Played
// (Roon's relative time: "Just now", "N minutes ago", ... then a date), the cover, Track name with Roon's red tags and
// marks and the "x% / m:ss" played share, Artist and Album/Show as links. The list is always newest first (the Core's
// HistoryOrdering has only DatePlayed), so no header sorts. A row plays the track again, ⋯ is the track menu.
TablePage {
    listName: "history"
    sortPage: "history"
    noun: "plays"
    singular: "play"
    menuKind: "track"
    menuContext: "history"
    filterable: true
    browserTools: false
    selectRole: "playOid"
    placeholderIcon: "view-history"
    emptyText: "No play history yet."
    totalAll: 0
    columns: [
        { id: "played", role: "trailing", title: "Played", sort: "", width: 6.5, tnum: true, format: "ago" },
        { id: "track", role: "title", title: "Track name", sort: "", flex: 3, art: true, fixed: true },
        { id: "share", role: "playedText", title: "", sort: "", width: 6.5, fixed: true, tnum: true, format: "rd" },
        { id: "artist", role: "subtitle", title: "Artist", sort: "", flex: 2, people: "artists" },
        { id: "album", role: "albumTitle", title: "Album/Show", sort: "", flex: 2, link: true }
    ]
}
