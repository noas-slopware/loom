#include "PageBar.h"

#include "AlbumParts.h"
#include "App.h"
#include "Browser.h"
#include "Dialog.h"
#include "Editors.h"
#include "Focus.h"
#include "FormRows.h"
#include "ItemMenu.h"
#include "Sheets.h"
#include "Text.h"

#include "base/Strings.h"
#include "daemon2/Ipc.h"

#include <algorithm>
#include <format>
#include <memory>
#include <set>

namespace loom::macos9 {

using base::jbool;
using base::jget;
using base::jint;
using base::jstr;

namespace {

const Json &prop(const std::string &name) { return Backend::get().prop(name); }
void call(const std::string &method, const Json &args = Json::object()) { Backend::get().call(method, args); }
std::string many(int n, const std::string &what) { return std::to_string(n) + " " + what + (n == 1 ? "" : "s"); }

std::string lasting(int seconds)
{
    if (seconds >= 86400)
        return many(seconds / 86400, "day") + ", " + many(seconds % 86400 / 3600, "hour");
    if (seconds >= 3600)
        return many(seconds / 3600, "hour") + ", " + many(seconds % 3600 / 60, "minute");
    return seconds >= 60 ? many(seconds / 60, "minute") : many(seconds, "second");
}

// Play now by default; the other ways are in its menu.
Action playMenu(std::function<void(const std::string &)> play)
{
    return {"Play", {}, true, [play = std::move(play)] {
                Entries out;
                for (const auto &[title, how] : {std::pair{"Play Now", "now"}, {"Shuffle", "shuffle"}, {"Add Next", "next"}, {"Queue", "queue"}})
                    out.push_back({.text = title, .run = [play, how = std::string(how)] { play(how); }});
                return out;
            }};
}

// The smart playlist whose Focus is being changed on the Albums or Tracks page.
struct {
    std::string oid, name, page;
} g_smart;

void editFocus(const std::string &oid)
{
    call("smartPlaylistEdit", Json{{"oid", oid}});
    const Json &f = prop("smartPlaylistFocus");
    if (jstr(f, "oid") != oid)
        return;
    g_smart = {oid, jstr(f, "name"), jstr(f, "page")};
    App::get().open(g_smart.page);
}

// What a smart playlist is in the order of, in Roon's words.
std::string sortedBy(const Json &criteria)
{
    static const std::map<std::string, const char *> names = {
        {"TrackNumber", "track number"}, {"Title", "track name"}, {"Name", "track name"}, {"Length", "length"}, {"AlbumArtist", "album artist"}, {"Album", "album"},
        {"AlbumTitle", "album title"}, {"Artist", "artist"}, {"Composer", "composer"}, {"ReleaseDate", "release date"}, {"Date", "release date"}, {"DateAdded", "date added"},
        {"DynamicRange", "dynamic range"}, {"PlayCount", "play count"}, {"LastPlayed", "last played"}, {"Popularity", "popularity"}, {"Format", "format"}, {"Path", "path"},
        {"MostPlayed", "most played"}, {"Relevance", "relevance"}, {"Random", "random"}};
    const Json &how = jget(criteria, "Ordering");
    const auto it = names.find(how.is_object() ? jstr(how, "Ordering") : jstr(criteria, "Ordering"));
    return it == names.end() ? "" : it->second;
}

// The pictures of the first rows, each once.
std::vector<std::string> firstCovers(const char *model)
{
    std::vector<std::string> out;
    if (const Model *m = Backend::get().model(model))
        for (int i = 0; i < std::min(m->count(), 40) && out.size() < 4; ++i)
            if (const std::string key = jstr(m->get(i), "image"); !key.empty() && std::find(out.begin(), out.end(), key) == out.end())
                out.push_back(key);
    if (out.size() < 4 && !out.empty())
        out.resize(1);
    return out;
}

PageBar playlistBar(const std::string &oid)
{
    const Json &info = prop("playlistInfo"), &extras = prop("playlistExtras");
    if (jstr(info, "oid") != oid)
        return {};
    const bool smart = jbool(info, "smart");
    PageBar bar;
    bar.actions.push_back(playMenu([oid](const std::string &how) { call("playPlaylist", Json{{"how", how}, {"playlist", oid}}); }));
    if (smart)
        bar.actions.push_back({"Edit Focus…", [oid] { editFocus(oid); }});
    bar.actions.push_back({"More", {}, true, [oid] {
                               const Json &info = prop("playlistInfo"), &extras = prop("playlistExtras");
                               const bool twice = jbool(info, "onlyDuplicates");
                               Entries out = {{.text = "Edit Playlist…", .run = [oid, title = jstr(info, "title")] { editItems("playlist", {oid}, Json{{"title", title}}); }},
                                              {.text = "Show Only Duplicates", .run = [oid, twice] { call("openPlaylist", Json{{"oid", oid}, {"onlyDuplicates", !twice}}); }, .checked = twice}};
                               if (jbool(extras, "supportsImprover"))
                                   out.push_back({.text = "Improve Playlist…", .run = [oid] { improvePlaylist(oid); }});
                               if (jget(extras, "folder").is_object())
                                   out.push_back({.text = "Show Its Folder", .run = [id = jstr(jget(extras, "folder"), "id")] { App::get().open("playlists", Json{{"folder", id}}); }});
                               if (const std::string url = jstr(extras, "externalLink"); !url.empty())
                                   out.push_back({.text = "More Info", .run = [url] { openInBrowser(url); }});
                               if (const Json genres = asArray(jget(extras, "genres")); !genres.empty()) {
                                   out.push_back({.text = "-"});
                                   for (const Json &g : genres) {
                                       const std::string name = g.is_string() ? g.get<std::string>() : jstr(g, "name");
                                       out.push_back({.text = name, .run = [name] { App::get().open("genre", Json{{"name", name}}); }});
                                   }
                               }
                               return out;
                           }});
    std::vector<std::string> parts;
    const auto part = [&](const std::string &t) {
        if (!t.empty())
            parts.push_back(t);
    };
    if (const std::string folder = jstr(jget(extras, "folder"), "name"); !folder.empty() && jstr(extras, "oid") == oid)
        part("in “" + folder + "”");
    part(jbool(info, "onlyDuplicates") ? "only duplicates" : "");
    part(jstr(extras, "oid") == oid ? jstr(extras, "curatedBy") : "");
    part(jstr(info, "statusText"));
    if (smart && jstr(prop("smartPlaylistFocus"), "oid") == oid)
    {
        const Json &focus = prop("smartPlaylistFocus");
        part(jstr(focus, "kind") == "track" ? "tracks" : "albums");
        part(focusText(jget(focus, "view")));
        if (const std::string sort = sortedBy(jget(focus, "criteria")); !sort.empty())
            part("sorted by " + sort);
    }
    bar.note = base::join(parts, ", ");
    const bool here = jstr(extras, "oid") == oid;
    const std::string cover = here && jbool(extras, "hasCustomCover") ? jstr(extras, "cover") : "";
    // Showing only the duplicates changes the rows, not what the playlist looks like.
    static std::pair<std::string, std::vector<std::string>> whole;
    if (auto now = firstCovers("list:playlist"); !jbool(info, "onlyDuplicates") && (!now.empty() || whole.first != oid))   // empty: the rows are on their way
        whole = {oid, std::move(now)};
    bar.pictures = !cover.empty() ? std::vector<std::string>{cover} : whole.first == oid ? whole.second : firstCovers("list:playlist");
    if (!cover.empty())
        bar.press = [cover, title = jstr(info, "title")] { showPicture(cover, title); };
    static const std::map<std::string, const char *> services = {{"tidal", "TIDAL"}, {"qobuz", "Qobuz"}, {"kkbox", "KKBOX"}, {"itunes", "iTunes"}};
    const Json &type = jget(extras, "type");
    const auto of = services.find(here && type.is_string() ? base::toLowerAscii(type.get<std::string>()) : "");
    // The length as in the list of playlists: Roon rounds it up.
    std::vector<std::string> first = {jstr(info, "subtitle").empty() ? many(jint(info, "tracks"), "track") : jstr(info, "subtitle")};
    if (of != services.end())
        first.push_back(of->second);
    else if (here && jbool(extras, "editorial"))
        first.push_back("a playlist by Roon");
    bar.about = base::join(first, ", ");
    for (const char *k : {"coverError", "description", "readOnlyNote"})
        if (const std::string t = here ? jstr(extras, k) : ""; !t.empty())
            bar.about += "\n" + t;
    return bar;
}

PageBar mixBar(const std::string &oid)
{
    const Json &mix = prop("mix");
    PageBar bar;
    if (jstr(mix, "oid") != oid)
        return bar;
    bar.actions = {playMenu([oid](const std::string &how) { call("playHome", Json{{"kind", "mix"}, {"oid", oid}, {"how", how}}); }),
                   {"Save as Playlist…", [oid, name = jstr(mix, "saveName")] {
                        askPlaylist("Save as Playlist", "Save", name, "", [oid](const std::string &n, const std::string &folder) { call("saveMix", Json{{"oid", oid}, {"name", n}, {"folder", folder}}); });
                    }}};
    std::string like;
    for (const Json &t : asArray(jget(mix, "touchstones")))
        like += (like.empty() ? "music similar to " : ", ") + (t.is_string() ? t.get<std::string>() : jstr(t, "name"));
    bar.note = !jstr(mix, "error").empty() ? jstr(mix, "error") : !jstr(mix, "itemsError").empty() ? jstr(mix, "itemsError") : !jstr(mix, "saveError").empty() ? jstr(mix, "saveError") : "";
    bar.pictures = firstCovers("list:mixItems");
    if (const std::string of = jstr(mix, "image"); !of.empty()) {
        bar.pictures = {of};
        bar.press = [of, title = jstr(mix, "title")] { showPicture(of, title); };
    }
    if (jint(mix, "trackCount"))
        bar.about = many(jint(mix, "trackCount"), "track") + ", " + lasting(jint(mix, "lengthSeconds"));
    if (!like.empty())
        bar.about += (bar.about.empty() ? "M" : "\nM") + like.substr(1);
    return bar;
}

PageBar folderBar(const Json &at)
{
    const Json &info = prop("folderInfo");
    const std::string path = jstr(at, "path"), location = jstr(at, "location");
    PageBar bar;
    // The folders above it, as a click on a window's title with the Command key shows them in the Finder.
    bar.actions.push_back({"Path", {}, true, [location, path] {
                               Entries out;
                               const Json crumbs = asArray(jget(prop("folderInfo"), "crumbs"));
                               for (size_t i = crumbs.size(); i-- > 0;)
                                   out.push_back({.text = jstr(crumbs[i], "name"), .run = [location, to = jstr(crumbs[i], "path")] { App::get().open("folder", Json{{"location", location}, {"path", to}}); },
                                                  .checked = jstr(crumbs[i], "path") == path});
                               out.push_back({.text = "Folders", .run = [] { App::get().open("folders"); }});
                               return out;
                           }});
    bar.actions.push_back(playMenu([](const std::string &how) { call("playFolder", Json{{"how", how}}); }));
    bar.actions.push_back({"More", {}, true, [] {
                               const Json &info = prop("folderInfo");
                               const bool liked = jbool(info, "favorite"), banned = jbool(info, "banned");
                               return Entries{{.text = "Favorite", .run = [liked] { call("folderHeart", Json{{"state", liked ? "none" : "favorite"}}); }, .checked = liked},
                                              {.text = "Ban This Folder", .run = [banned] { call("folderHeart", Json{{"state", banned ? "none" : "ban"}}); }, .checked = banned}};
                           }});
    bar.note = jstr(info, "countText").empty() ? jstr(info, "subtitle") : jstr(info, "countText");
    return bar;
}

PageBar foldersBar()
{
    PageBar bar;
    bar.actions = {{"Favorites", {}, true, [] {
                        Entries out;
                        if (const Model *m = Backend::get().model("list:folderFavorites"))
                            for (int i = 0; i < m->count(); ++i)
                                if (const Json r = m->get(i); !r.empty())
                                    out.push_back({.text = firstOf(r, {"title", "name"}), .run = [r] { openItem(r, "folder", false); }});
                        if (out.empty())   // how one gets there
                            out.push_back({.text = "No Favorite Folders", .run = {}, .enabled = false});
                        return out;
                    }}};
    return bar;
}

PageBar tagsBar()
{
    PageBar bar;
    bar.actions = {{"New Tag…", [] { askText("New Tag", "Name:", "", "Create", [](const std::string &n) { call("createTag", Json{{"name", n}, {"forAlbum", false}}); }); }},
                   {"Whose", {}, true, [] {
                        const Json view = prop("tagsView");
                        const std::string of = jstr(view, "profile");
                        const auto set = [](const Json &v) { return [v] { Backend::get().setTagsView(v); }; };
                        Entries out = {{.text = "My Tags", .run = set(Json{{"profile", ""}}), .checked = of.empty()}};
                        const std::string mine = prop("profileId").is_string() ? prop("profileId").get<std::string>() : "";
                        for (const Json &p : asArray(prop("profiles")))
                            if (jstr(p, "id") != mine)
                                out.push_back({.text = jstr(p, "name"), .run = set(Json{{"profile", jstr(p, "id")}}), .checked = of == jstr(p, "id")});
                        out.push_back({.text = "-"});
                        out.push_back({.text = "Shared Tags", .run = set(Json{{"shared", !jbool(view, "shared")}}), .checked = jbool(view, "shared")});
                        return out;
                    }}};
    return bar;
}

bool changeable(const Json &folder) { return jbool(folder, "custom") || jbool(folder, "isRoonFolder"); }

void moveFolder(const std::string &id)
{
    auto to = std::make_shared<Json>();
    showForm("Move Folder", 380, 90, {"playlistFolders"}, [id, to](FormDialog &d) {
        std::vector<Option> places = {{"Top level", ""}};
        for (const Json &f : asArray(prop("playlistFolders")))
            if (changeable(f) && jstr(f, "id") != id)
                places.push_back({jstr(f, "name"), jstr(f, "id")});
        d.enableDefault(!to->is_null());
        return std::vector<FormRow>{choice("to", "Move to", places, *to, [to, &d](const Json &v) {
            *to = v;
            d.redo();
        })};
    }, [id, to](FormDialog &d) {
        d.button("Move", [id, to] {
            call("playlistFolderMove", Json{{"folder", id}, {"destination", *to}});
            return true;
        });
        d.cancelButton();
    });
}

void newFolder(const std::string &in)
{
    askText("New Folder", "Name:", "", "Create", [in](const std::string &n) { call("createPlaylistFolder", Json{{"name", n}, {"parentId", in}}); });
}

PageBar playlistsBar(const std::string &folder)
{
    Json here = Json::object();
    for (const Json &f : asArray(prop("playlistFolders")))
        if (jstr(f, "id") == folder && !folder.empty())
            here = f;
    PageBar bar;
    bar.actions = {{"New Playlist…", [in = changeable(here) ? folder : ""] { newPlaylist(in); }},
                   {"Folders", {}, true, [folder, here] {
                        Entries out = {{.text = "All Playlists", .run = [] { App::get().open("playlists"); }, .checked = folder.empty()}};
                        const Json folders = asArray(prop("playlistFolders"));
                        if (!folders.empty())
                            out.push_back({.text = "-"});
                        const auto depth = [&](const Json &f) {   // as the folders lie in each other
                            size_t n = 0;
                            for (std::string up = jstr(f, "parentId"); !up.empty() && n < 8; ++n) {
                                const auto in = std::find_if(folders.begin(), folders.end(), [&](const Json &x) { return jstr(x, "id") == up; });
                                if (in == folders.end())
                                    break;
                                up = jstr(*in, "parentId");
                            }
                            return n;
                        };
                        for (const Json &f : folders)
                            out.push_back({.text = std::string(depth(f) * 3, ' ') + jstr(f, "name") + (jint(f, "count") ? " (" + std::to_string(jint(f, "count")) + ")" : ""), .run = [id = jstr(f, "id")] { App::get().open("playlists", Json{{"folder", id}}); }, .checked = jstr(f, "id") == folder});
                        out.push_back({.text = "-"});
                        out.push_back({.text = "New Folder…", .run = [in = changeable(here) ? folder : ""] { newFolder(in); }});
                        if (changeable(here)) {
                            const std::string name = jstr(here, "name");
                            out.push_back({.text = "Rename Folder…", .run = [folder, name] {
                                               askText("Rename Folder", "Name:", name, "Rename", [folder](const std::string &n) { call("renamePlaylistFolder", Json{{"folderId", folder}, {"name", n}}); });
                                           }});
                            out.push_back({.text = "Move Folder…", .run = [folder] { moveFolder(folder); }});
                            out.push_back({.text = "Delete Folder…", .run = [folder, name] {
                                               const Json now = asArray(prop("playlistFolders"));
                                               const auto f = std::find_if(now.begin(), now.end(), [&](const Json &x) { return jstr(x, "id") == folder; });
                                               const int lists = f == now.end() ? 0 : jint(*f, "subPlaylists"), subs = f == now.end() ? 0 : jint(*f, "subFolders");
                                               ask("Are you sure you want to delete the folder “" + name + "”?", "This folder contains " + many(lists, "playlist") + " and " + many(subs, "subfolder") + ". Playlists and subfolders will be permanently deleted.", {{"Cancel"}, {"Delete", [folder] {
                                                                                                               call("deletePlaylistFolder", Json{{"folderId", folder}});
                                                                                                               App::get().open("playlists");
                                                                                                           }}});
                                           }});
                        }
                        return out;
                    }}};
    return bar;
}

PageBar listenLaterBar()
{
    int played = 0;
    if (const Model *m = Backend::get().model("list:listenlater"))
        for (int i = 0; i < m->count(); ++i)
            played += jbool(m->get(i), "played");
    PageBar bar;
    bar.actions = {{"More", {}, true, [played] {
                        const bool home = prop("listenLaterOnHome") == Json(true);
                        return Entries{{.text = "Mark All as Unplayed", .run = [] { call("listenLaterMarkAllUnplayed"); }, .enabled = played > 0},
                                       {.text = "Clear All Played", .run = [] { call("listenLaterClearPlayed"); }, .enabled = played > 0},
                                       {.text = "-"},
                                       {.text = "Jump to Played Items", .run = [] { App::get().browser()->showRow([](const Json &r) { return jbool(r, "played"); }); }, .enabled = played > 0},
                                       {.text = "Back to My List", .run = [] { App::get().browser()->showRow([](const Json &) { return true; }); }, .enabled = played > 0},
                                       {.text = "-"},
                                       {.text = "Show on Home", .run = [home] { call("setSetting", Json{{"key", "listenLaterOnHome"}, {"value", !home}}); }, .checked = home}};
                    }}};
    const Model *all = Backend::get().model("list:listenlater");
    if (played)
        bar.note = (played == all->count() ? "you're all caught up, " : "") + many(played, "played item");
    return bar;
}

PageBar historyBar(const Browser &b)
{
    const bool all = b.choseAll();   // the server has them all, this Mac only the ones that were shown
    std::vector<std::string> plays;
    if (!all)
        for (const Json &r : b.chosenRows())
            if (!jstr(r, "playOid").empty())
                plays.push_back(jstr(r, "playOid"));
    const Json which = all ? Json{{"page", "history"}, {"all", true}} : Json{{"plays", plays}};
    const int n = all ? b.count() : int(plays.size());
    PageBar bar;
    bar.actions = {{"Edit…", [which, n] { editPlays(which, n); }, n > 0}};
    return bar;
}

} // namespace

PageHead::PageHead(Window &w) : View(w)
{
    Images::get().arrived.connect(m_life, [this](const ImageKey &key) {
        if (key.second == side() && std::find(m_pictures.begin(), m_pictures.end(), key.first) != m_pictures.end())
            redraw();
    });
}

bool PageHead::set(const std::vector<std::string> &pictures, const std::string &about, std::function<void()> press)
{
    m_press = std::move(press);
    if (pictures == m_pictures && about == m_about)
        return false;
    m_pictures = pictures;
    m_about = about;
    std::vector<ImageKey> keys;
    for (const std::string &p : m_pictures)
        keys.emplace_back(p, side());
    Images::get().want(this, std::move(keys));
    redraw();
    return true;
}

void PageHead::paint()
{
    int left = frame.left + 8;
    const int top = frame.top + 4, n = side();
    for (size_t i = 0; i < m_pictures.size(); ++i)
        Images::get().draw({m_pictures[i], n}, box(left + int(i % 2) * n, top + int(i / 2) * n, n, n));
    if (!m_pictures.empty()) {
        drawFrame(box(left, top, 64, 64));
        left += 64 + 12;
    }
    std::vector<Piece> pieces;
    int script = 0;
    bool cut = false;
    const int most = (kHeight - 8) / kTextLine;
    wrapText({{m_about}}, frame.right - left - 10, most, pieces, script, cut);
    ForeColor(blackColor);
    for (const Piece &p : pieces)
        drawText(cut && p.line == most - 1 && &p == &pieces.back() ? p.text + "…" : p.text, box(left + p.x, top + p.line * kTextLine, frame.right - left - p.x - 4, kTextLine), kThemeViewsFont, teFlushLeft, ScriptCode(script));
}

bool PageHead::click(const EventRecord &, Point p)
{
    const Rect art = box(frame.left + 8, frame.top + 4, 64, 64);
    if (!m_press || !PtInRect(p, &art))
        return false;
    m_press();
    return true;
}

PageBar pageBar(const Browser &b)
{
    const std::string &page = b.page();
    if (!g_smart.oid.empty() && page == g_smart.page)
        return {{{"Save Focus", [] {
                      call("updateSmartPlaylist", Json{{"oid", g_smart.oid}, {"page", g_smart.page}});
                      const std::string oid = std::exchange(g_smart.oid, "");
                      App::get().open("playlist", Json{{"oid", oid}});
                  }},
                 {"Cancel", [] {
                      const std::string oid = std::exchange(g_smart.oid, "");
                      App::get().open("playlist", Json{{"oid", oid}});
                  }}},
                "Focus of " + g_smart.name};
    if (page == "playlist")
        return playlistBar(jstr(b.args(), "oid"));
    if (page == "mix")
        return mixBar(jstr(b.args(), "oid"));
    if (page == "folders")
        return foldersBar();
    if (page == "folder")
        return folderBar(b.args());
    if (page == "tags")
        return tagsBar();
    if (page == "playlists")
        return playlistsBar(jstr(b.args(), "folder"));
    if (page == "listenlater")
        return listenLaterBar();
    if (page == "myliveradio")
        return {{{"Add Station…", [] { addStation(); }}, {"Browse Live Radio", [] { App::get().open("liveradio", Json::object(), false); }}}};
    if (page == "history")
        return historyBar(b);
    return {};
}

// What Roon would change: each can be left out.
void improvePlaylist(const std::string &oid)
{
    call("loadPlaylistImprover", Json{{"oid", oid}});
    call("playlistImproverItems", Json{{"oid", oid}});
    auto out = std::make_shared<std::set<std::string>>();   // what is left out
    showForm("Improve Playlist", 460, 280, {"playlistImproverItems", "playlistImprover"}, [oid, out](FormDialog &d) {
        const Json &all = prop("playlistImproverItems");
        const Json items = jstr(all, "oid") == oid ? asArray(jget(all, "items")) : Json::array();
        d.enableDefault(items.size() > out->size());
        if (const Json &run = prop("playlistImprover"); jstr(run, "oid") == oid && jbool(run, "failed"))
            return std::vector<FormRow>{note("Roon couldn't look for improvements. Try again later.")};
        if (jstr(all, "oid") != oid || jbool(all, "loading"))
            return std::vector<FormRow>{note("Looking for improvements…")};
        if (items.empty())
            return std::vector<FormRow>{note("There is nothing to improve.")};
        std::vector<FormRow> rows = {check("Select all " + many(int(items.size()), "improvement"), out->empty(), [out, items, &d](bool on) {
            out->clear();
            for (const Json &i : items)
                if (!on)
                    out->insert(jstr(i, "id"));
            d.redo();
        })};
        for (const Json &i : items) {
            const auto track = [](const Json &t) { return t.is_object() ? jstr(t, "title") + (firstOf(t, {"artist", "subtitle"}).empty() ? "" : " by " + firstOf(t, {"artist", "subtitle"})) + (jstr(t, "format").empty() ? "" : " (" + jstr(t, "format") + ")") : ""; };
            const std::string id = jstr(i, "id"), was = track(jget(i, "old")), now = track(jget(i, "new"));
            rows.push_back(check(jstr(i, "label"), !out->contains(id), [out, id, &d](bool on) {
                on ? void(out->erase(id)) : void(out->insert(id));
                d.redo();
            }, now.empty() ? was : was + " becomes " + now));
        }
        return rows;
    }, [oid, out](FormDialog &d) {
        d.button("Save", [oid, out] {
            Json ids = Json::array();
            for (const Json &i : asArray(jget(prop("playlistImproverItems"), "items")))
                if (!out->contains(jstr(i, "id")))
                    ids.push_back(jstr(i, "id"));
            call("commitImprovements", Json{{"oid", oid}, {"items", ids}});
            return true;
        });
        d.cancelButton();
        d.closed = [oid] { call("releasePlaylistImprover", Json{{"oid", oid}}); };
    });
}

void removeFromPlaylist(const std::vector<std::string> &items)
{
    ask("Remove " + many(int(items.size()), "item") + " from this playlist?", "", {{"Cancel"}, {"Remove", [items] { call("playlistRemoveItems", Json{{"items", items}}); }}});
}

} // namespace loom::macos9
