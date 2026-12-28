#include "Bookmarks.h"

#include "App.h"
#include "Browser.h"
#include "Drag.h"
#include "FormRows.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <map>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jstr;

namespace {

const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }

// Loom's page -> the bookmark's.
const std::map<std::string, std::string> kPlain = {
    {"home", "home"}, {"discover", "explore"}, {"albums", "albums"}, {"artists", "artists"}, {"composers", "composers"}, {"compositions", "works"},
    {"tracks", "tracks"}, {"genres", "genres"}, {"tags", "tags"}, {"history", "history"}, {"playlists", "playlists"}, {"liveradio", "radio"}, {"myliveradio", "radioLibrary"},
};

std::string g_waiting;   // the bookmark the Core looks up

void add(const std::string &name)
{
    const Browser &b = *App::get().browser();
    const std::string page = b.page();
    const Json args = b.args();
    const auto of = [&](const char *what, const std::string &oid) { call("bookmarkAddPage", Json{{"name", name}, {"page", what}, {"oid", oid}}); };
    if (const auto p = kPlain.find(page); p != kPlain.end() && args.empty())
        call("bookmarkAddPage", Json{{"name", name}, {"page", p->second}});
    else if (page.starts_with("service:"))
        call("bookmarkAddPage", Json{{"name", name}, {"page", page.substr(8)}});
    else if (page == "search")
        call("bookmarkAddPage", Json{{"name", name}, {"page", "search"}, {"terms", jstr(args, "terms")}});
    else if (page == "genre")
        call("bookmarkAddPage", Json{{"name", name}, {"page", "genre"}, {"genre", jstr(args, "name")}});
    else if ((page == "album" || page == "artist" || page == "work") && !jstr(prop(page), "oid").empty())
        of(page.c_str(), jstr(prop(page), "oid"));
    else if (page == "tag" && !jstr(prop("tagInfo"), "oid").empty())
        of("tag", jstr(prop("tagInfo"), "oid"));
    else if (page == "playlist" && !jstr(args, "oid").empty())
        of("playlist", jstr(args, "oid"));
    else   // a page only Loom has: Roon leaves this one alone
        call("bookmarkAdd", Json{{"name", name}, {"type", "loom:" + page}, {"data", args}});
}

void openBookmark(const Json &b)
{
    App &app = App::get();
    const std::string type = jstr(b, "type");
    if (type.starts_with("loom:"))
        return app.open(type.substr(5), jget(b, "data").is_object() ? jget(b, "data") : Json::object());
    const Json &t = jget(b, "target");
    const std::string page = jstr(t, "page");
    static const std::set<std::string> library = {"albums", "tracks", "artists", "composers", "works"}, asked = {"album", "artist", "work", "playlist", "tag", "mix"},
                                       services = {"tidal", "qobuz", "kkbox", "nugs"};
    if (asked.contains(page) || (library.contains(page) && jget(t, "focus").is_object())) {
        g_waiting = jstr(b, "id");
        app.message("Looking for “" + jstr(b, "name") + "”…");
        call("bookmarkOpen", Json{{"id", g_waiting}});
        return;
    }
    if (services.contains(page))
        return app.open("service:" + page);
    if (page == "queue")
        return app.showQueue();
    if (page == "nowPlaying")
        return app.showNowPlaying();
    if (page == "search")
        return app.open("search", Json{{"terms", jstr(t, "terms")}});
    if (page == "genre")
        return app.open("genre", Json{{"name", jstr(t, "genre")}});
    if (page == "folder" && !jstr(t, "location").empty())
        return app.open("folder", Json{{"location", jstr(t, "location")}, {"path", jstr(t, "relativePath")}});
    if (page == "folder")
        return app.open("folders");
    if (page == "radioStation")
        return app.open("station", Json{{"key", jstr(t, "channelId")}});
    if (page == "radioCategory")
        return app.open("stations", Json{{"category", jstr(t, "categoryId")}, {"title", jstr(b, "name")}});
    for (const auto &[mine, theirs] : kPlain)
        if (theirs == page)
            return app.open(mine);
    app.message("Loom Legacy can’t open “" + jstr(b, "name") + "”.");
}

void manage()
{
    const ListDialog l = listDialog("Bookmarks", 380, 260, {{"Name", 330, [](const Json &r) { return jstr(r, "name"); }}}, false);
    const auto fill = [l] {
        const Json all = asArray(jget(prop("bookmarks"), "items"));
        l.table->rows.setList(all);
        l.note->set(all.empty() ? "You don’t have any bookmarks." : "Drag them to put them in another order.");
    };
    l.table->drags = [l] {
        Dragged d{{.kind = "bookmark"}, l.table};
        for (const int i : l.table->selection())
            d.rows.push_back(jstr(l.table->rows.row(i), "id"));
        return d;
    };
    l.table->takes = [l](const Dragged &d) { return d.from == l.table; };
    l.table->take = [l](const Dragged &d, int row) {
        std::vector<std::string> ids;
        const std::set<std::string> moved(d.rows.begin(), d.rows.end());
        size_t at = std::string::npos;
        for (int i = 0; i < l.table->rows.count(); ++i) {
            if (i == row)
                at = ids.size();
            if (const std::string id = jstr(l.table->rows.row(i), "id"); !moved.contains(id))
                ids.push_back(id);
        }
        ids.insert(ids.begin() + long(std::min(at, ids.size())), d.rows.begin(), d.rows.end());
        call("bookmarkMove", Json{{"ids", ids}});
    };
    l.dialog->button("Done", {});
    l.dialog->sideButton("Rename…", [l] {
        if (const Json r = chosenRow(l.table); !r.empty())
            askText("Rename Bookmark", "Name:", jstr(r, "name"), "Rename", [id = jstr(r, "id")](const std::string &n) { call("bookmarkRename", Json{{"id", id}, {"name", n}}); });
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->sideButton("Delete", [l] {
        std::vector<std::string> ids;
        for (const int i : l.table->selection())
            ids.push_back(jstr(l.table->rows.row(i), "id"));
        if (!ids.empty())
            ask(ids.size() == 1 ? "Delete this bookmark?" : "Delete these " + std::to_string(ids.size()) + " bookmarks?", "They go away in every Roon app of this server.",
                {{"Delete", [ids] { call("bookmarkDelete", Json{{"ids", ids}}); }}, {"Cancel"}});
        return false;
    });
    l.dialog->needs(l.table);
    l.dialog->watch(std::set<std::string>{"bookmarks"}, fill);
    l.dialog->layout();
    fill();
}

} // namespace

void addBookmark() { askText("Add Bookmark", "Bookmark name:", App::get().browser()->heading(), "Add", add); }

Entries bookmarksMenu()
{
    const Json &all = prop("bookmarks");
    const bool can = jbool(all, "supported");
    Entries out = {{.text = "Edit Bookmarks…", .run = manage, .enabled = can}};
    const Json items = asArray(jget(all, "items"));
    if (!items.empty())
        out.push_back({.text = "-"});
    for (const Json &b : items)
        out.push_back({.text = jstr(b, "name"), .run = [b] { openBookmark(b); }, .enabled = jget(jget(b, "target"), "restorable") != Json(false) || jstr(b, "type").starts_with("loom:")});
    return out;
}

void bookmarksChanged(const std::set<std::string> &names)
{
    const Json &o = prop("bookmarkOpen");
    if (!names.contains("bookmarkOpen") || g_waiting.empty() || jstr(o, "id") != g_waiting)
        return;
    g_waiting.clear();
    App &app = App::get();
    const std::string page = jstr(o, "page"), key = jstr(o, "key"), oid = jstr(o, "oid");
    if (page == "albums" || page == "tracks" || page == "artists" || page == "composers")
        app.open(page);
    else if (page == "works")
        app.open("compositions");
    else if (jbool(o, "failed") || oid.empty())
        app.message("Error loading saved page");
    else if (page == "artist")
        app.open("artist", key.empty() ? Json{{"oid", oid}} : Json{{"key", key}});
    else if (page == "tag")
        app.open("tag", Json{{"id", key.empty() ? oid : key}});
    else if (page == "playlist" || page == "mix")
        app.open(page, Json{{"oid", oid}});
    else
        app.open(page, Json{{"key", key}});
}

} // namespace loom::macos9
