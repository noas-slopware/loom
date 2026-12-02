// Roon's client-made toasts (alerts.broo win_alert_*): "Added to library", "Added to Listen Later", "Added to tag" / "Created tag" /
// "Removed tag", "Added to playlist" / "Created playlist" / "Copied playlist" / "Moved playlist", "Deleted folder" / "Moved folder",
// the improver's "N tracks have been improved!" and "Saved to parametric EQ!". Roon raises them in the client after its own
// actions; Loom makes them from the command it sends (Store::onCall), so every entry point (menus, selection bar, pickers)
// gets the same toast with one line of code here.
#include "shell.h"

#include "app.h"

#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::string countText(gint64 n, const std::string &noun)
{
    return n == 1 ? "1 " + noun : std::to_string(n) + " " + noun + "s";
}

// Roon's "N albums" / "N tracks" / ... line for a selection (alerts.broo win_alert_added_to_*); "1 item" / "N items" otherwise.
std::string countOf(const std::string &kind, gint64 n, bool listenLater)
{
    std::string noun = "item";
    if (kind == "album" || kind == "albums")
        noun = "album";
    else if (kind == "track" || kind == "tracks")
        noun = "track";
    else if (kind == "performance" || kind == "work")
        noun = listenLater ? "composition" : "recording";
    else if (kind == "artist" || kind == "performer")
        noun = "artist";
    else if (kind == "composer")
        noun = "composer";
    else if (kind == "radio" || kind == "station")
        noun = listenLater ? "item" : "live radio station";
    if (!listenLater && noun == "artist")
        noun = "item";
    return countText(n, noun);
}

std::string playlistName(const std::string &oid)
{
    JsonArray *rows = S().propArr("playlistRows");
    for (guint i = 0; i < jlen(rows); ++i)
        if (jstr(jat(rows, i), "oid") == oid)
            return jstr(jat(rows, i), "title");
    return {};
}

std::string tagName(const std::string &oid)
{
    JsonArray *tags = S().propArr("tags");
    for (guint i = 0; i < jlen(tags); ++i)
        if (jstr(jat(tags, i), "oid") == oid || jstr(jat(tags, i), "id") == oid)
            return jstr(jat(tags, i), "name").empty() ? jstr(jat(tags, i), "title") : jstr(jat(tags, i), "name");
    return {};
}

std::string folderName(const std::string &id)
{
    JsonArray *fs = S().propArr("playlistFolders");
    for (guint i = 0; i < jlen(fs); ++i)
        if (jstr(jat(fs, i), "id") == id)
            return jstr(jat(fs, i), "name");
    return {};
}

void show(const std::string &head, const std::string &what)
{
    app().toast(what.empty() ? head : head + "\n" + what);
}

void onCommand(const std::string &method, JsonObject *a)
{
    if (method == "itemAction") {
        const std::string action = jstr(a, "action"), kind = jstr(a, "kind");
        if (action != "addLibrary" && action != "listenLater" && action != "playlist" && action != "newPlaylist")
            return;
        JsonObject *args = jobj(a, "args");
        JsonArray *oids = jarr(a, "oids");
        const gint64 n = jlen(oids) ? gint64(jlen(oids)) : jstr(a, "oid").empty() ? 0 : 1;
        // the item's own title when there is one: the menu's header (a single item), else Roon's count line
        std::string what = jstr(args, "title");
        if (what.empty())
            what = jstr(args, "name");
        if (what.empty() && n <= 1) {
            JsonObject *tm = S().propObj("trackMenu");
            if (tm && (jstr(tm, "oid") == jstr(a, "oid") || jstr(jobj(tm, "target"), "oid") == jstr(a, "oid")))
                what = jstr(tm, "title");
        }
        if (what.empty() && n > 0)
            what = countOf(kind, n, action == "listenLater");
        if (action == "addLibrary")
            show("Added to library", what);
        else if (action == "listenLater")
            show("Added to Listen Later", what);
        else if (action == "playlist") {
            const std::string pl = playlistName(jstr(args, "playlist"));
            show("Added to playlist", pl.empty() ? what : pl);
        } else
            show("Created playlist", jstr(args, "name"));
    } else if (method == "createPlaylist") {
        show("Created playlist", jstr(a, "name"));
    } else if (method == "createTag") {
        show("Created tag", jstr(a, "name"));
    } else if (method == "tagItem") {   // Loom only sends it to take an item out of a tag ({on: false})
        show("Removed tag", tagName(jstr(a, "tag")));
    } else if (method == "tagTarget") {   // the tag picker: {tag, on}
        show(jbool(a, "on") ? "Added to tag" : "Removed tag", tagName(jstr(a, "tag")));
    } else if (method == "copyPlaylistToFolder") {
        show("Copied playlist", playlistName(jstr(a, "oid")));
    } else if (method == "movePlaylist") {
        show("Moved playlist", playlistName(jstr(a, "oid")));
    } else if (method == "playlistFolderMove") {
        const std::string n = folderName(jstr(a, "folder"));
        show("Moved folder", n);
    } else if (method == "deletePlaylistFolder") {
        const std::string n = folderName(jstr(a, "folderId"));
        show("Deleted folder", n);
    } else if (method == "dspHeadphoneExport") {
        app().toast("Saved to parametric EQ!");
    } else if (method == "commitImprovements") {
        // win_alert_playlist_improver: duplicates removed and tracks improved are counted apart
        std::set<std::string> ids;
        JsonArray *chosen = jarr(a, "items");
        for (guint i = 0; i < jlen(chosen); ++i)
            ids.insert(jstrAt(chosen, i));
        gint64 dups = 0, improved = 0;
        JsonArray *items = jarr(S().propObj("playlistImproverItems"), "items");
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            if (!ids.count(jstr(it, "id")))
                continue;
            if (jstr(it, "label").rfind("Duplicate", 0) == 0)
                ++dups;
            else
                ++improved;
        }
        if (dups > 0)
            app().toast(std::to_string(dups) + (dups == 1 ? " duplicate track has been removed" : " duplicate tracks have been removed"));
        if (improved > 0)
            app().toast(std::to_string(improved) + (improved == 1 ? " track has been improved!" : " tracks have been improved!"));
    }
}

} // namespace

void installAddedToasts()
{
    app().store.onCall = onCommand;
}

} // namespace loom::gtk
