pragma Singleton
import QtQuick
import QtCore
import LoomKirigami

// Settings > Play actions (Roon's "customize which play options each split button shows"): per kind of
// thing, which of Play now / Shuffle / Add next / Queue / Start radio its ▾ menu offers, and which one
// the main button does ("One click action"). Client-side, remembered with the window's settings;
// PlaySplitButton reads it. Groups: albums, playlists, compositions, artists.
QtObject {
    id: root
    readonly property var all: ["now", "shuffle", "next", "queue", "radio"]
    readonly property var names: ({ now: "Play now", shuffle: "Shuffle", next: "Add next", queue: "Queue", radio: "Start radio" })
    readonly property var groups: [
        { id: "albums", title: "Albums", kind: "album", hows: ["now", "shuffle", "next", "queue", "radio"] },
        { id: "playlists", title: "Playlists and mixes", kind: "playlist", hows: ["now", "shuffle", "next", "queue"] },
        { id: "compositions", title: "Compositions", kind: "work", hows: ["now", "next", "queue"] },
        { id: "artists", title: "Composers and artists", kind: "artist", hows: ["now", "radio"] }
    ]
    readonly property var store: Settings {
        category: "playactions"
        property string cfg: "{}"
    }
    readonly property var cfg: { try { return JSON.parse(store.cfg || "{}"); } catch (e) { return ({}); } }
    function groupOfKind(kind) { const g = groups.find(x => x.kind === kind); return g ? g.id : ""; }
    // The options shown for a kind, in Roon's order; the defaults when the group was never customised.
    function options(kind, defaults) {
        const c = cfg[groupOfKind(kind)];
        if (!c || !c.hows)
            return defaults;
        const out = defaults.filter(h => c.hows.indexOf(h) >= 0);
        return out.length > 0 ? out : defaults;
    }
    function oneClick(kind, shown) {
        const c = cfg[groupOfKind(kind)];
        return c && c.one && shown.indexOf(c.one) >= 0 ? c.one : "now";
    }
    // loomd's category ids (docs "Play actions"); the play buttons and menus read Roon.playActions, so every change goes
    // there too (setSetting {key: "playActions"}: the first item is the one-click action, null is Roon's reset).
    readonly property var roonIds: ({ albums: "albums", playlists: "playlists", compositions: "compositions", artists: "composers_artists" })
    function set(group, hows, one) {
        const c = Object.assign({}, cfg);
        c[group] = { hows: hows, one: one };
        store.cfg = JSON.stringify(c);
        if (roonIds[group])
            Roon.muse("setSetting", { key: "playActions", value: { id: roonIds[group], items: [one].concat(hows.filter(h => h !== one)) } });
    }
    function reset() {
        store.cfg = "{}";
        Roon.muse("setSetting", { key: "playActions", value: Object.keys(roonIds).map(g => ({ id: roonIds[g], items: null })) });
    }
}
