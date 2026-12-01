pragma Singleton
import QtQuick

// Every link in the app goes through here: loom://<kind>/<key> opens that page in the window,
// web links go to the browser. Main sets `window` (it has openAlbum, openArtist, ... showPage).
// Kinds: artist, album, work, genre, tag, playlist, page (a page name for showPage).
// Roon's editorial markdown links its own artists by bare PerformerId ("[name](819294)").
QtObject {
    id: router
    property var window: null
    property double lastFire: 0        // when a right click or long press last fired (ContextTrigger)
    property var selBar: null          // the selection bar of the page that is selecting (screenshot hooks press its buttons)
    property var queuePane: null       // the queue pane that is showing (screenshot hooks drive it)

    function href(kind, key) {
        return "loom://" + kind + "/" + encodeURIComponent(String(key === undefined || key === null ? "" : key));
    }

    function open(link) {
        const s = String(link || "");
        if (s === "")
            return false;
        if (/^https?:\/\//i.test(s)) {
            Qt.openUrlExternally(s);
            return true;
        }
        if (/^\/\//.test(s)) {
            Qt.openUrlExternally("https:" + s);
            return true;
        }
        if (/^\d+$/.test(s))
            return go("artist", s);
        const m = s.match(/^loom:\/\/([a-z]+)\/(.*)$/);
        if (!m) {
            console.warn("Router: unhandled link", s);
            return false;
        }
        return go(m[1], decodeURIComponent(m[2]));
    }

    function go(kind, key) {
        const w = router.window;
        if (!w || key === "")
            return false;
        switch (kind) {
        case "artist": w.openArtist(key); return true;
        case "album": w.openAlbum(key); return true;
        case "work": w.openWork(key); return true;
        case "genre": w.openGenre(key); return true;
        case "tag": w.openTag(key); return true;
        case "playlist": w.openPlaylist(key); return true;
        case "page": w.showPage(key, ""); return true;
        }
        console.warn("Router: unknown kind", kind);
        return false;
    }
}
