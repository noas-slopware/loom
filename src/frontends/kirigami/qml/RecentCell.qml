import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// One cell of Home's Recent activity (Roon's RecentItem kinds, HM-05): album and show album, track and show
// track, performer, work, playlist, tag, radio channel and genre. `row` is a home.recents row (or the older
// recentPlayed / recentAdded row, which is an album or a track). A click opens the item, the cover's Play
// button plays it, right click / long press is the item's menu, Ctrl+click or the page's Select mode ticks it.
AlbumCell {
    id: cell
    required property var row
    property string forceKind: ""      // a page whose rows carry no kind says it (Playlists by Roon)
    // The kind Roon's selection bar knows (a show is an album, a channel is a station).
    readonly property string k: forceKind !== "" ? forceKind : row.kind === "show" ? "album" : (row.kind || "album")
    readonly property bool person: k === "artist" || k === "composer"
    readonly property string selOid: String(row.oid || "")
    // The page's selection hook: (kind, oid, key).
    signal toggled(string kind, string oid, string key)

    circle: person
    imageKey: row.image || ""
    title: row.title || row.name || ""
    subtitle: k === "track" ? "on " + (row.detail || "")
            : k === "album" ? (row.artist || row.subtitle || "")
            : k === "station" || k === "work" || k === "playlist" ? (row.subtitle || "")
            : ""
    // "Played today" / "Added 11 days ago" where Home says when, else the format line.
    detail: k === "track" ? "by " + (row.subtitle || "") : k === "album" ? (row.when || row.format || "") : (row.when || "")
    compilation: !!row.compilation
    rating: row.rating === undefined ? -1 : row.rating
    ratingMine: row.ratingMine !== false
    isPick: !!row.isPick
    fallbackIcon: k === "station" ? "radio" : k === "playlist" ? "media-playlist-audio" : k === "tag" ? "tag"
                : k === "genre" ? "view-media-genre" : k === "work" ? "view-media-playlist" : "media-optical-audio"
    playable: (k === "track" && !!row.oid) || (k === "album" && !!row.key) || (k === "playlist" && !!row.oid) || (k === "station" && !!row.key)
    menuKind: k === "album" || k === "track" || k === "artist" || k === "work" || k === "playlist" || k === "tag" ? k : ""
    menuOid: row.oid || ""
    menuContext: "home"
    menuKey: k === "track" ? (row.albumKey || "") : (row.key || "")

    function open() {
        switch (k) {
        case "track": root.openAlbum(row.albumKey, row.key); break;
        case "artist": case "composer": root.openArtist(row.key); break;
        case "work": root.openWork(row.key); break;
        case "playlist": root.openPlaylist(row.oid); break;
        case "tag": root.openTag(row.key || row.oid); break;
        case "station": Roon.activateRow(row); break;
        case "genre": root.openGenre(row.title || row.name || row.key); break;
        default: root.openAlbum(row.key);
        }
    }
    onClicked: if (selectMode) toggled(k, selOid, menuKey); else open()
    onCtrlClicked: toggled(k, selOid, menuKey)
    onPlayClicked: {
        if (k === "track") Roon.trackAction(row.oid, "now");
        else if (k === "playlist") Roon.playHome("playlist", row.oid);
        else if (k === "station") Roon.activateRow(row);
        else Roon.playAlbum(row.key, "now");
    }
}
