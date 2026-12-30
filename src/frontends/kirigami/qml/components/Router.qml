pragma Singleton
import QtQuick
import LoomKirigami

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
    property var radioAlerts: null     // Roon Radio's bar and popups (qml/shell/RadioAlerts.qml): showFeedback, showAdded
    // Who needs Roon's next pick (radioRecommendation {on}): the queue card, the bar, Be the DJ. Each asks with its own key.
    property var radioWants: ({})
    function radioWant(key, on) {
        if (!!radioWants[key] === !!on)
            return;
        const w = Object.assign({}, radioWants);
        if (on) w[key] = true; else delete w[key];
        radioWants = w;
    }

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

    // Posting (ShareSites): service is "mastodon" or "bluesky"; its compose page opens with the text filled in.
    // A link goes into the text itself.
    function postLink(service, text) { Qt.openUrlExternally(Roon.shareComposeUrl(service, text)); }
    // Neither site takes a picture by link: the grabbed card goes to the clipboard to be pasted into the post. Without the
    // copy there is nothing to paste, so then nothing opens. Returns whether it was copied.
    function postCard(service, grab, text) {
        const ok = ShareImage.copy(grab);
        if (ok)
            Qt.openUrlExternally(Roon.shareComposeUrl(service, text));
        if (window)
            window.showPassiveNotification(ok ? "Card copied. Paste it into your post." : "Couldn't copy the card.");
        return ok;
    }

    // `from`: an album row's openFrom.
    function go(kind, key, from) {
        const w = router.window;
        if (!w || key === "")
            return false;
        switch (kind) {
        case "artist": w.openArtist(key); return true;
        case "album": w.openAlbum(key, "", from); return true;
        case "work": w.openWork(key); return true;
        case "genre": w.openGenre(key); return true;
        case "tag": w.openTag(key); return true;
        case "playlist": w.openPlaylist(key); return true;
        case "mix": w.openMix(key); return true;
        case "station": w.go("station", { key: key, oid: key }); return true;
        case "label": w.openLabel(key); return true;
        case "page": w.showPage(key, ""); return true;
        }
        console.warn("Router: unknown kind", kind);
        return false;
    }
}
