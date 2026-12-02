// Item menus and what they do (Roon's right-click menu entries by oid), the search results with every section, recent searches,
// and the playlist operations that need an open playlist (reorder, remove items, move / copy, the improver, duplicate check).
#include "Ext.h"

#include "base/Strings.h"

#include "client2/Text.h"

#include <algorithm>

namespace loom::cli {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;
using client2::fitCols;
using client2::sanitize;

namespace {

std::string lower(const std::string &s) { return base::toLowerAscii(s); }

// ---- loom item menu KIND OID ---------------------------------------------------------------------------------------------

void itemMenu(ExtCtx &c)
{
    App &a = c.a;
    Json hint = Json::object();
    if (a.o.values.count("select"))
        hint["context"] = a.o.value("select");
    a.ipc.call("itemMenu", Json{{"kind", c.pos[0]}, {"oid", c.pos[1]}, {"hint", hint}});
    waitProp(a, "trackMenu", [&a, oid = c.pos[1], kind = c.pos[0]] { const Json &m = a.store.prop("trackMenu"); return jstr(m, "oid") == oid && jstr(m, "kind") == kind && m.contains("menu"); }, 8000, [&a](bool ok) {
        const Json m = a.store.prop("trackMenu");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't send the menu in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(m);
            a.done(Ok);
            return;
        }
        const Json &menu = jget(m, "menu");
        const Json &h = jget(menu, "header");
        a.out(a.bold(sanitize(jstr(h, "title"))) + (jstr(h, "subtitle").empty() ? "" : a.dim("  " + sanitize(jstr(h, "subtitle")))) + (jstr(h, "heart").empty() ? "" : a.dim("  heart: " + jstr(h, "heart"))));
        for (const auto &q : jget(menu, "quick"))
            a.out(std::string(jbool(q, "enabled") ? "  [" : "  (") + sanitize(jstr(q, "label")) + (jbool(q, "enabled") ? "]" : ")") + (jbool(q, "selected") ? "  selected" : ""));
        for (const auto &e : jget(menu, "entries")) {
            std::string how;
            if (e.contains("call"))
                how = jstr(e["call"], "method") + " " + e["call"]["args"].dump();
            else if (e.contains("open"))
                how = "opens " + e["open"].dump();
            a.out("  " + fitCols(jstr(e, "id"), 18) + fitCols(sanitize(jstr(e, "label")), 30) + a.dim(how));
        }
        if (jget(menu, "play").is_array() && !menu["play"].empty()) {
            std::string p;
            for (const auto &x : menu["play"])
                p += (p.empty() ? "" : ", ") + jstr(x, "label") + " (" + jstr(x, "how") + ")";
            a.out(a.dim("Play: " + p));
        }
        a.done(Ok);
    });
}

// ---- loom item playlist KIND OID PLAYLIST_OID|new:NAME [--set excludeDuplicates=true] --------------------------------------------

void itemPlaylist(ExtCtx &c)
{
    App &a = c.a;
    Json args = Json::object();
    std::string action = "playlist";
    if (c.pos[2].starts_with("new:")) {
        action = "newPlaylist";
        args["name"] = c.pos[2].substr(4);
    } else {
        args["playlist"] = c.pos[2];
    }
    for (const std::string &t : a.o.all("set")) {
        const size_t eq = t.find('=');
        if (eq == std::string::npos) {
            a.fail(Usage, "--set takes KEY=VALUE (excludeDuplicates=true, folder=ID)");
            return;
        }
        args[t.substr(0, eq)] = parseLoose(t.substr(eq + 1));
    }
    Json call = Json{{"kind", c.pos[0]}, {"oid", c.pos[1]}, {"action", action}, {"args", args}};
    if (args.contains("excludeDuplicates"))
        call["excludeDuplicates"] = args["excludeDuplicates"];
    a.ipc.call("itemAction", call);
    finishWithMessage(a, 1500);
}

// ---- loom item tag KIND OID TAG on|off  /  item untag TAG_OID KIND OID --------------------------------------------------------------

void itemTag(ExtCtx &c)
{
    App &a = c.a;
    const bool remove = c.a.o.command == "item" && !c.a.o.args.empty() && c.a.o.args[0] == "untag";
    const std::string kind = remove ? c.pos[1] : c.pos[0], oid = remove ? c.pos[2] : c.pos[1], tagSpec = remove ? c.pos[0] : c.pos[2];
    bool on = true;
    if (!remove && (c.pos.size() < 4 || !parseSwitch(c.pos[3], &on))) {
        a.fail(Usage, "needs on or off");
        return;
    }
    a.ipc.call("loadTagsFor", Json{{"kind", kind}, {"oid", oid}});
    waitProp(a, "tags", [] { return true; }, 8000, [&a, tagSpec, on, remove](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't send the tags in time.");
            return;
        }
        const Json *tag = nullptr;
        for (const auto &t : a.store.prop("tags"))
            if (jstr(t, "oid") == tagSpec || lower(jstr(t, "name")) == lower(tagSpec))
                tag = &t;
        if (!tag) {
            std::string names;
            for (const auto &t : a.store.prop("tags"))
                names += (names.empty() ? "" : ", ") + jstr(t, "name");
            a.fail(Failed, "no tag '" + tagSpec + "' (" + names + ")");
            return;
        }
        a.ipc.call(remove ? "tagItem" : "tagTarget", Json{{"tag", jstr(*tag, "oid")}, {"on", remove ? false : on}});
        finishSent(a, std::string(remove || !on ? "Removed from " : "Added to ") + jstr(*tag, "name") + ".");
    });
}

// ---- loom item lyrics TRACK_OID ---------------------------------------------------------------------------------------------------------

void itemLyrics(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("trackAction", Json{{"oid", c.pos[0]}, {"action", "lyrics"}});
    waitProp(a, "trackSheet", [&a] { return jstr(a.store.prop("trackSheet"), "kind") == "lyrics"; }, 10000, [&a](bool ok) {
        const Json s = a.store.prop("trackSheet");
        a.ipc.call("clearTrackSheet");
        if (!ok) {
            a.fail(Failed, "Roon has no lyrics for that track.");
            return;
        }
        if (a.o.json) {
            a.printJson(s);
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(jstr(s, "title"))));
        a.out(sanitize(jstr(s, "text")));
        if (!jstr(s, "byline").empty())
            a.out(a.dim(sanitize(jstr(s, "byline"))));
        a.out(a.dim(sanitize(jstr(s, "licensedBy"))));
        a.done(Ok);
    });
}

// ---- loom item goto-folder KIND OID: Go to folder... (the library folder of an album or track) -----------------------------------------

void itemGotoFolder(ExtCtx &c)
{
    App &a = c.a;
    auto got = std::make_shared<bool>(false);
    a.store.event.connect([&a, got](const std::string &ev, const Json &msg) {
        if (ev != "folderResolved" || *got)
            return;
        *got = true;
        if (a.o.json)
            a.printJson(msg);
        else
            a.out("Location " + sanitize(jstr(msg, "location")) + "  folder " + sanitize(jstr(msg, "path")) + a.dim("  loom folder ls " + jstr(msg, "location") + " " + jstr(msg, "path")));
        a.done(Ok);
    });
    a.ipc.call("goToFolder", Json{{"kind", c.pos[0]}, {"oid", c.pos[1]}});
    a.awaitMessage(8000, [&a, got](const std::string &m) {
        if (*got)
            return;
        *got = true;
        finishWith(a, false, m.empty() ? "Roon didn't answer in time." : m);
    });
}

// ---- searches -------------------------------------------------------------------------------------------------------------------------

struct Section {
    const char *key, *title, *kind;
};
const Section kSections[] = {{"stations", "Live Radio", "station"}, {"artists", "Artists", "artist"}, {"albums", "Albums", "album"}, {"tracks", "Tracks", "track"}, {"playlists", "Playlists", "playlist"},
                             {"genres", "Genres", "genre"}, {"tags", "Tags", "tag"}, {"composers", "Composers", "composer"}, {"works", "Compositions", "work"},
                             {"labels", "Labels", "label"}, {"nugsVenues", "Venues", "venue"}, {"nugsSongs", "Songs", "song"}};

void searchFind(ExtCtx &c)
{
    App &a = c.a;
    std::string terms;
    for (size_t i = 0; i < c.pos.size(); ++i)
        terms += (i ? " " : "") + c.pos[i];
    const std::string only = a.o.value("kind");
    const bool libraryOnly = a.o.flag("library");
    a.ipc.call("search", Json{{"terms", terms}});
    waitProp(a, "searchView", [&a, terms] { const Json &v = a.store.prop("searchView"); const std::string st = jstr(v, "state"); return jstr(v, "terms") == terms && (st == "done" || st == "timeout" || st == "error"); }, a.o.timeoutMs * 2,
             [&a, terms, only, libraryOnly](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "timed out waiting for search results");
            return;
        }
        // streaming results arrive after the library ones: a quiet spell
        a.awaitMessage(500, [&a, terms, only, libraryOnly](const std::string &) {
            const Json v = a.store.prop("searchView");
            if (a.o.json) {
                a.printJson(v);
                a.done(Ok);
                return;
            }
            if (jstr(v, "state") == "timeout")
                std::fprintf(stderr, "loom: Can't connect to Roon Search. Library results only.\n");
            else if (jstr(v, "state") == "error")
                std::fprintf(stderr, "loom: Can't connect to Roon Search.\n");
            bool any = false;
            const int limit = a.o.values.count("limit") ? base::parseInt32(a.o.value("limit")).value_or(10) : 10;
            // A classical search (searchView.isClassical) puts Composers and Compositions before Live Radio; otherwise they follow Tags.
            std::vector<Section> order(std::begin(kSections), std::end(kSections));
            if (jbool(v, "isClassical")) {
                std::stable_partition(order.begin(), order.end(), [](const Section &s) { return std::string(s.kind) == "composer" || std::string(s.kind) == "work"; });
                if (!a.o.json && only.empty())
                    a.out(a.dim("Classical results first."));
            }
            for (const Section &s : order) {
                if (!only.empty() && only != s.kind)
                    continue;
                const Json &rows = jget(v, s.key);
                if (!rows.is_array() || rows.empty())
                    continue;
                std::vector<const Json *> keep;
                for (const auto &r : rows)
                    if (!libraryOnly || jget(r, "lib").is_null() || jbool(r, "lib"))
                        keep.push_back(&r);
                if (keep.empty())
                    continue;
                a.out(a.bold(s.title) + (std::string(s.kind) == "label" ? a.dim("  All label search results for \"" + sanitize(terms) + "\"") : ""));
                int n = 0;
                for (const Json *r : keep) {
                    if (limit && n++ >= limit)
                        break;
                    const std::string id = !jstr(*r, "oid").empty() ? jstr(*r, "oid") : jstr(*r, "key");
                    a.out("  " + fitCols(id, 14) + sanitize(jstr(*r, "title")) + (jstr(*r, "subtitle").empty() ? "" : a.dim(" - " + sanitize(jstr(*r, "subtitle")))));
                }
                any = true;
            }
            if (!any)
                a.out(a.dim("No results found"));
            a.done(Ok);
        });
    });
}

void recentList(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("loadRecentSearches");
    waitProp(a, "recentSearches", [] { return true; }, 3000, [&a](bool) {
        const Json &r = a.store.prop("recentSearches");
        if (a.o.json) {
            a.printJson(r);
            a.done(Ok);
            return;
        }
        a.out(a.bold("Recent"));
        if (r.empty())
            a.out(a.dim("No recent searches."));
        for (const auto &x : r)
            a.out("  " + fitCols(jstr(x, "id"), 14) + sanitize(!jstr(x, "title").empty() ? jstr(x, "title") : jstr(x, "text")) + a.dim("  " + jstr(x, "kind")));
        a.done(Ok);
    });
}

void recentForget(ExtCtx &c)
{
    for (const std::string &id : c.pos)
        c.a.ipc.call("removeRecentSearch", Json{{"id", id}});
    finishSent(c.a, "Removed.");
}

void recentClear(ExtCtx &c)
{
    c.a.ipc.call("loadRecentSearches");
    c.a.awaitMessage(500, [&a = c.a](const std::string &) {
        a.ipc.call("clearRecentSearches");
        finishSent(a, "Cleared.");
    });
}

// ---- playlists with an open page -------------------------------------------------------------------------------------------------------

void openPlaylistThen(App &a, const std::string &oid, std::function<void()> cb)
{
    a.ipc.call("openPlaylist", Json{{"oid", oid}});
    waitProp(a, "playlistInfo", [&a, oid] { const Json &p = a.store.prop("playlistInfo"); return jstr(p, "oid") == oid && jstr(p, "status") != "InProgress"; }, 8000, [&a, cb](bool ok) {
        if (!ok) {
            a.fail(TimedOut, "Roon didn't open the playlist in time.");
            return;
        }
        cb();
    });
}

void playlistRemoveItems(ExtCtx &c)
{
    App &a = c.a;
    Json items = Json::array();
    for (size_t i = 1; i < c.pos.size(); ++i)
        items.push_back(c.pos[i]);
    openPlaylistThen(a, c.pos[0], [&a, items] {
        a.ipc.call("playlistRemoveItems", Json{{"items", items}});
        finishSent(a, "Removed " + std::to_string(items.size()) + (items.size() == 1 ? " item" : " items") + " from the playlist.", 1500);
    });
}

void playlistMoveItem(ExtCtx &c)
{
    App &a = c.a;
    openPlaylistThen(a, c.pos[0], [&a, item = c.pos[1], on = c.pos[2]] {
        a.ipc.call("movePlaylistItem", Json{{"item", item}, {"on", on}});
        finishSent(a, "Moved.", 1500);
    });
}

void playlistImprove(ExtCtx &c)
{
    App &a = c.a;
    a.ipc.call("loadPlaylistImprover", Json{{"oid", c.pos[0]}});
    a.awaitMessage(800, [&a, oid = c.pos[0]](const std::string &) {
        a.ipc.call("playlistImproverItems", Json{{"oid", oid}});
        waitProp(a, "playlistImproverItems", [&a, oid] { const Json &p = a.store.prop("playlistImproverItems"); return jstr(p, "oid") == oid && !jbool(p, "loading"); }, 15000, [&a](bool ok) {
            const Json p = a.store.prop("playlistImproverItems");
            if (!ok) {
                a.fail(TimedOut, "Roon didn't finish the improver in time.");
                return;
            }
            if (a.o.json) {
                a.printJson(p);
                a.done(Ok);
                return;
            }
            const Json &items = jget(p, "items");
            if (items.empty())
                a.out("No improvements found.");
            for (const auto &i : items)
                a.out(fitCols(jstr(i, "id"), 8) + fitCols(sanitize(jstr(i, "label")), 28) + sanitize(jstr(i, "old")) + (jstr(i, "new").empty() ? "" : "  ->  " + sanitize(jstr(i, "new"))));
            if (!items.empty())
                a.out(a.dim("loom playlist improve-save OID ID... | all  saves " + std::to_string(items.size()) + " improvements."));
            a.done(Ok);
        });
    });
}

void playlistImproveSave(ExtCtx &c)
{
    App &a = c.a;
    const std::string oid = c.pos[0];
    std::vector<std::string> ids(c.pos.begin() + 1, c.pos.end());
    a.ipc.call("loadPlaylistImprover", Json{{"oid", oid}});
    a.awaitMessage(800, [&a, oid, ids](const std::string &) {
        a.ipc.call("playlistImproverItems", Json{{"oid", oid}});
        waitProp(a, "playlistImproverItems", [&a, oid] { const Json &p = a.store.prop("playlistImproverItems"); return jstr(p, "oid") == oid && !jbool(p, "loading"); }, 15000, [&a, oid, ids](bool ok) {
            if (!ok) {
                a.fail(TimedOut, "Roon didn't finish the improver in time.");
                return;
            }
            Json pick = Json::array();
            for (const auto &i : jget(a.store.prop("playlistImproverItems"), "items"))
                if (ids.size() == 1 && ids[0] == "all")
                    pick.push_back(jstr(i, "id"));
                else if (std::find(ids.begin(), ids.end(), jstr(i, "id")) != ids.end())
                    pick.push_back(jstr(i, "id"));
            if (pick.empty()) {
                a.fail(Failed, "none of those improvements exist (loom playlist improve lists them)");
                return;
            }
            a.ipc.call("commitImprovements", Json{{"oid", oid}, {"items", pick}});
            finishSent(a, "Saved " + std::to_string(pick.size()) + (pick.size() == 1 ? " improvement." : " improvements."), 1500);
        });
    });
}

void playlistDuplicates(ExtCtx &c)
{
    App &a = c.a;
    Json oids = Json::array();
    for (size_t i = 2; i < c.pos.size(); ++i)
        oids.push_back(c.pos[i]);
    Json args = Json{{"kind", c.pos[1]}, {"oids", oids}};
    if (c.pos[0].starts_with("new:"))
        args.update(Json{{"newPlaylist", true}, {"name", c.pos[0].substr(4)}});
    else
        args["playlist"] = c.pos[0];
    a.ipc.call("checkPlaylistDuplicates", args);
    waitProp(a, "playlistDuplicates", [] { return true; }, 10000, [&a](bool ok) {
        const Json p = a.store.prop("playlistDuplicates");
        a.ipc.call("clearPlaylistDuplicates");
        if (!ok) {
            a.fail(TimedOut, "Roon didn't answer in time.");
            return;
        }
        if (a.o.json) {
            a.printJson(p);
            a.done(Ok);
            return;
        }
        if (jint(p, "duplicates") == 0 && jstr(p, "title").empty()) {
            a.out("No duplicates (" + sanitize(jstr(p, "status")) + ").");
            a.done(Ok);
            return;
        }
        a.out(a.bold(sanitize(jstr(p, "title"))) + "  " + sanitize(jstr(p, "detail")));
        a.out(sanitize(jstr(p, "text")));
        std::string b;
        for (const auto &x : jget(p, "buttons"))
            b += (b.empty() ? "" : " | ") + jstr(x, "label");
        if (!b.empty())
            a.out(a.dim("Choices: " + b + "  (loom item playlist ... --set excludeDuplicates=true skips them)"));
        a.done(Ok);
    });
}

// ---- playlist folders ---------------------------------------------------------------------------------------------------------------

const Json *folderRow(App &a, const std::string &spec)
{
    for (const auto &f : a.store.prop("playlistFolders"))
        if (jstr(f, "id") == spec || lower(jstr(f, "name")) == lower(spec))
            return &f;
    return nullptr;
}

std::string plural(int n, const char *one, const char *many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

void folderDelete(ExtCtx &c)
{
    App &a = c.a;
    const Json *f = folderRow(a, c.pos[0]);
    if (!f) {
        a.fail(Failed, "no playlist folder '" + c.pos[0] + "' (loom playlist folders)");
        return;
    }
    if (!jbool(*f, "isRoonFolder") && !jbool(*f, "custom")) {
        a.fail(Failed, "This folder cannot be deleted.");
        return;
    }
    const std::string text = "This folder contains " + plural(jint(*f, "subPlaylists"), "playlist", "playlists") + " and " + plural(jint(*f, "subFolders"), "subfolder", "subfolders")
                             + ". Are you sure you want to delete the folder " + jstr(*f, "name") + "? Playlists and subfolders will be permanently deleted.";
    if (!a.o.flag("yes")) {
        a.fail(Failed, text + " Run it again with --yes to go ahead; nothing was sent.");
        return;
    }
    a.ipc.call("deletePlaylistFolder", Json{{"folderId", jstr(*f, "id")}});
    finishSent(a, "Deleted folder.");
}

void folderMove(ExtCtx &c)
{
    App &a = c.a;
    const Json *f = folderRow(a, c.pos[0]);
    if (!f) {
        a.fail(Failed, "no playlist folder '" + c.pos[0] + "' (loom playlist folders)");
        return;
    }
    std::string dest;
    if (lower(c.pos[1]) != "root") {
        const Json *d = folderRow(a, c.pos[1]);
        if (!d) {
            a.fail(Failed, "no playlist folder '" + c.pos[1] + "'");
            return;
        }
        dest = jstr(*d, "id");
        // Roon's $can_move: not into itself, not into what is inside it
        for (std::string at = dest; !at.empty();) {
            if (at == jstr(*f, "id")) {
                a.fail(Failed, "A folder can't be moved into itself or into one of its own folders.");
                return;
            }
            const Json *p = folderRow(a, at);
            at = p ? jstr(*p, "parentId") : std::string();
        }
    }
    a.ipc.call("playlistFolderMove", Json{{"folder", jstr(*f, "id")}, {"destination", dest}});
    finishSent(a, "Moved folder.");
}

} // namespace

void extItem(std::vector<ExtVerb> &out)
{
    static const ExtVerb table[] = {
        {"item", "menu", "KIND OID [--select CONTEXT]", "Show what Roon's item menu holds for an album, track, artist, composer, work, playlist, tag, genre, station or mix: the quick tiles and the entries with their calls.", "ED-003 ED-004 ED-006 ED-010 ED-019 ED-029", 2, itemMenu},
        {"item", "playlist", "KIND OID PLAYLIST_OID|new:NAME [--set excludeDuplicates=true] [--set folder=ID]", "Add an item to a playlist (the menu's Add to playlist tile), or to a new one.", "ED-004 ED-131 ED-132", 3, itemPlaylist},
        {"item", "goto-folder", "KIND OID", "Go to folder...: the library folder of an album or a track (feed it to `loom folder ls`).", "ED-021", 2, itemGotoFolder},
        {"item", "tag", "KIND OID TAG on|off", "Add an item to a tag or take it out (TAG is its name or oid).", "ED-006 ED-128", 4, itemTag},
        {"item", "untag", "TAG KIND OID", "Remove an item from the tag it is shown under (Remove from tag).", "ED-008", 3, itemTag},
        {"item", "lyrics", "TRACK_OID", "View lyrics of any track.", "ED-010 DT-47 NP-55", 1, itemLyrics},
        {"searches", "find", "TEXT... [--kind K] [--library] [--limit N]", "Search with every section Roon has (artists, albums, tracks, playlists, composers, compositions, genres, tags, Live Radio, labels, nugs venues and songs); --library leaves out streaming-only results.", "SV-82 SV-87 SV-86 SV-89", 1, searchFind},
        {"searches", "recent", "", "The recent searches (Recent).", "SV-94", 0, recentList},
        {"searches", "forget", "ID...", "Remove recent searches.", "SV-94", 1, recentForget},
        {"searches", "clear", "", "Remove every recent search.", "SV-94", 0, recentClear},
        {"playlist", "folder-delete", "FOLDER_ID|NAME --yes", "Delete a playlist folder with what is in it (Roon's confirmation sentence needs --yes).", "LB-100 ST-221", 1, folderDelete},
        {"playlist", "folder-move", "FOLDER_ID|NAME DESTINATION_ID|NAME|root", "Move a playlist folder (Move folder / Move here).", "LB-101", 2, folderMove},
        {"playlist", "remove-items", "PLAYLIST_OID ITEM_OID...", "Remove items from a playlist (the oids of `playlist tracks --json`).", "DT-106 DT-117", 2, playlistRemoveItems},
        {"playlist", "move-item", "PLAYLIST_OID ITEM_OID ON_ITEM_OID", "Move a playlist item to where another one is.", "DT-118", 3, playlistMoveItem},
        {"playlist", "improve", "PLAYLIST_OID", "Run the playlist improver and list what it would change.", "DT-113 DT-114", 1, playlistImprove},
        {"playlist", "improve-save", "PLAYLIST_OID ID...|all", "Save improvements (Save N improvements).", "DT-114", 2, playlistImproveSave},
        {"playlist", "duplicates", "PLAYLIST_OID|new:NAME media|performers|composers|performances|playlists OID...", "Check whether adding items would duplicate what a playlist holds.", "DT-121", 3, playlistDuplicates},
    };
    for (const ExtVerb &v : table)
        out.push_back(v);
}

} // namespace loom::cli
