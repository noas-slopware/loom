pragma Singleton
import QtQuick
import LoomKirigami

// Settings > Play actions (Roon's "customize which play options each play button offers"), as loomd keeps it:
// Roon.playActions = { categories: [{id, name, items, valid, defaults, customized}], labels: {how: label} }, changed
// with setSetting {key: "playActions", value: {id, items}} (items null = reset). `items` is the user's list in the
// user's order; the first is the one-click action. Actions (`how`): now, next, queue, shuffle, radio, nowFromHere,
// nextFromHere, queueFromHere.
//
// For the places that draw play buttons and menus (ST-123, the lead's):
//   PlayActions.items("albums")            the user's list for a category (array of `how`, in the user's order)
//   PlayActions.itemsOfKind("album")       same, by the kind a page or a PlaySplitButton knows
//   PlayActions.label("nowFromHere")       Roon's name for an action ("Play from here")
//   PlayActions.oneClickOf("albums")       the first of the list, "" when the list is empty
//   PlayActions.isEmpty("albums")          true when the user switched every action off: Roon then shows
//                                          "No Play actions available" and "Visit Settings to customize Play actions."
//   PlayActions.openSettings()             what that "Settings" link does (Settings > Play actions)
//   PlayActions.categoryIds                the nine ids in Roon's order
// Categories by kind: album/disc -> albums, albumTrack -> tracks_in_album, playlistItem -> tracks_in_playlist,
// track/recording -> tracks_and_performances, playlist/mix -> playlists, work/composition -> compositions,
// artist/composer -> composers_artists, tag -> tags, label -> labels.
// options(kind, defaults) and oneClick(kind, shown) are what PlaySplitButton calls; they fall back to `defaults` when
// loomd sent no categories or the list is empty.
QtObject {
    id: root
    readonly property var data: Roon.playActions || ({})
    readonly property var categories: data.categories || []
    readonly property var labels: data.labels || ({})
    readonly property var categoryIds: categories.map(c => c.id)
    readonly property var fallbackNames: ({ now: "Play now", shuffle: "Shuffle", next: "Add next", queue: "Queue", radio: "Start radio",
                                            nowFromHere: "Play from here", nextFromHere: "Add next from here", queueFromHere: "Queue from here" })
    // how -> label, Roon's own names.
    readonly property var names: Object.assign({}, fallbackNames, labels)
    readonly property var kindToCategory: ({
        album: "albums", disc: "albums", albumTrack: "tracks_in_album", playlistItem: "tracks_in_playlist",
        track: "tracks_and_performances", recording: "tracks_and_performances", playlist: "playlists", mix: "playlists",
        work: "compositions", composition: "compositions", artist: "composers_artists", composer: "composers_artists",
        tag: "tags", label: "labels"
    })

    function label(how) { return names[how] || how; }
    function category(id) { return categories.find(c => c.id === id) || null; }
    function items(id) { const c = category(id); return c ? c.items || [] : []; }
    function itemsOfKind(kind) { return items(kindToCategory[kind] || ""); }
    function oneClickOf(id) { const i = items(id); return i.length ? i[0] : ""; }
    function isEmpty(id) { const c = category(id); return !!c && (c.items || []).length === 0; }
    function openSettings() { if (Router.window) Router.window.go("settings", { section: "playactions" }); }

    // Saving: one category's list in the user's order (the first is the one-click action).
    function set(id, items) { Roon.muse("setSetting", { key: "playActions", value: { id: id, items: items } }); }
    // Roon's "Reset to default": the category's own default list again.
    function reset(id) { Roon.muse("setSetting", { key: "playActions", value: { id: id, items: null } }); }

    // PlaySplitButton: the options shown for a kind, in the user's order (the defaults when there is nothing to go by).
    function options(kind, defaults) {
        const c = category(kindToCategory[kind] || "");
        if (!c || !(c.items || []).length)
            return defaults;
        return c.items;
    }
    function oneClick(kind, shown) {
        const c = category(kindToCategory[kind] || "");
        return c && (c.items || []).length && shown.indexOf(c.items[0]) >= 0 ? c.items[0] : (shown.length ? shown[0] : "now");
    }
}
