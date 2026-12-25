// My Playlists (Roon [N7]): folder breadcrumbs, the sort menu (Name, Track count, Length, Date
// modified), + New (Playlist / Smart Playlist / Folder), Filter, the folders (the TIDAL group and
// your own) and the playlists with their ⋯ menus. Sorting, filtering and the open folder are this
// page's own: the Core sends every playlist and every folder.
#include "pages.h"
#include "../spacing.h"

#include "../menus.h"
#include "lists.h"
#include "../selection.h"
#include "service-common.h"

#include <algorithm>
#include <map>

namespace loom::gtk {

std::map<std::string, std::function<GtkWidget *()>> &pageShotHooks()
{
    static std::map<std::string, std::function<GtkWidget *()>> hooks;
    return hooks;
}

namespace {

Store &S() { return app().store; }

struct Pl {
    Page page;
    std::string folderId, filter;
    bool gone = false;   // the open folder was deleted: Roon's "This folder has been deleted. Please select another." with a button to the root
    GtkWidget *crumbs = nullptr, *sortBtn = nullptr, *sortPop = nullptr, *sortList = nullptr;
    GtkWidget *filterRev = nullptr, *filterEntry = nullptr, *filterToggle = nullptr;
    GtkWidget *folderList = nullptr, *plList = nullptr, *empty = nullptr, *newBtn = nullptr;
    Selection sel;   // Roon's selection bar on the playlists: Play, ⋯, Delete
};

const char *kSortKeys[] = {"name", "tracks", "length", "modified"};
const char *sortName(const std::string &k)
{
    return k == "name" ? "Name" : k == "tracks" ? "Track count" : k == "length" ? "Length" : "Date modified";
}

std::string countText(gint64 n, const char *one, const char *many) { return n == 1 ? "1 " + std::string(one) : std::to_string(n) + " " + many; }

void render(Pl *s);

// LB-94: the folder's icon by PlaylistFolderType (Custom 0, Profile 1, Shared 2, Imported 3, ITunes 4, Tidal 5, Qobuz 6, KKBox 7)
GtkWidget *folderTile(bool tidal, int type = 0)
{
    GtkWidget *tile = gtk_center_box_new();
    gtk_widget_add_css_class(tile, "cover");
    gtk_widget_set_size_request(tile, 48, 48);
    gtk_widget_set_valign(tile, GTK_ALIGN_CENTER);
    tidal = tidal || type == 5;
    const char *name = type == 2 ? "folder-publicshare-symbolic" : type == 3 ? "folder-download-symbolic" : type == 4 ? "folder-music-symbolic" : type == 6 || type == 7 ? "loom-stream-symbolic" : "folder-symbolic";
    GtkWidget *icon = tidal ? svc::tidalMark(24) : gtk_image_new_from_icon_name(name);
    if (!tidal)
        gtk_image_set_pixel_size(GTK_IMAGE(icon), 22);
    if (type == 6 || type == 7)
        gtk_widget_set_tooltip_text(icon, type == 6 ? "Qobuz" : "KKBOX");
    else if (type == 3)
        gtk_widget_set_tooltip_text(icon, "Imported");
    else if (type == 4)
        gtk_widget_set_tooltip_text(icon, "iTunes");
    gtk_center_box_set_center_widget(GTK_CENTER_BOX(tile), icon);
    return tile;
}

GtkWidget *newMenu(Pl *s)
{
    GMenu *m = g_menu_new();
    g_menu_append(m, "New playlist", "pl.playlist");
    if (app().store.feature("smartPlaylists"))
        g_menu_append(m, "New Smart Playlist", "pl.smart");
    g_menu_append(m, "New folder", "pl.folder");
    GtkWidget *mb = gtk_menu_button_new();
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(content), "New");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(m));
    g_object_unref(m);
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GSimpleActionGroup *group = g_simple_action_group_new();
    auto add = [group](const char *name, std::function<void()> fn) {
        GSimpleAction *a = g_simple_action_new(name, nullptr);
        on(a, "activate", std::move(fn));
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(a));
        g_object_unref(a);
    };
    add("playlist", [] { newPlaylist(); });
    add("smart", [] { newSmartPlaylist(); });
    add("folder", [s] { folderNameDialog("", s->folderId, ""); });
    gtk_widget_insert_action_group(mb, "pl", G_ACTION_GROUP(group));
    g_object_unref(group);
    return mb;
}

GtkWidget *sortMenu(Pl *s)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(mb), TRUE);
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Sort by");
    s->sortPop = gtk_popover_new();
    adaptivePopover(s->sortPop, "Sort by");
    gtk_widget_add_css_class(s->sortPop, "menu");
    s->sortList = vbox(0);
    setMargins(s->sortList, sp::s);
    gtk_popover_set_child(GTK_POPOVER(s->sortPop), s->sortList);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), s->sortPop);
    return mb;
}

void rebuildSort(Pl *s, const std::string &key, bool asc)
{
    gtk_menu_button_set_label(GTK_MENU_BUTTON(s->sortBtn), ("By " + lower(sortName(key))).c_str());
    clearChildren(s->sortList);
    GtkWidget *head = label("Sort by", {"heading"});
    setMargins(head, sp::s, sp::m, sp::s, sp::m);
    gtk_box_append(GTK_BOX(s->sortList), head);
    for (const char *k : kSortKeys) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "sort-row"});
        GtkWidget *row = hbox(sp::m);
        GtkWidget *t = label(sortName(k));
        gtk_widget_set_hexpand(t, TRUE);
        gtk_box_append(GTK_BOX(row), t);
        if (key == k) {
            addClasses(t, {"accent", "heading"});
            GtkWidget *ic = gtk_image_new_from_icon_name(asc ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic");
            gtk_widget_add_css_class(ic, "accent");
            gtk_widget_set_tooltip_text(ic, asc ? "Ascending" : "Descending");
            gtk_box_append(GTK_BOX(row), ic);
        }
        gtk_button_set_child(GTK_BUTTON(b), row);
        const std::string kk = k;
        GtkWidget *pop = s->sortPop;
        onClick(b, [pop, kk, key, asc] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            // The key's own direction first (name up, the rest down); the same key again flips it.
            S().setSetting("playlistsSort", J{{"key", kk}, {"ascending", kk == key ? !asc : kk == "name"}});
        });
        gtk_box_append(GTK_BOX(s->sortList), b);
    }
}

GtkWidget *folderRow(Pl *s, JsonObject *f)
{
    const std::string id = jstr(f, "id"), name = jstr(f, "name");
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), countText(jint(f, "count", 0), "playlist", "playlists").c_str());
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), folderTile(jbool(f, "tidal"), int(jint(f, "folderType", 0))));
    if (jbool(f, "custom")) {
        GMenu *m = g_menu_new();
        g_menu_append(m, "Rename...", "folder.rename");
        g_menu_append(m, "Move...", "folder.move");
        g_menu_append(m, "Delete...", "folder.delete");
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-horizontal-symbolic");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(m));
        g_object_unref(m);
        addClasses(mb, {"flat", "circular"});
        gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
        gtk_widget_set_tooltip_text(mb, "More");
        GSimpleActionGroup *group = g_simple_action_group_new();
        GSimpleAction *ren = g_simple_action_new("rename", nullptr);
        on(ren, "activate", [id, name] { folderNameDialog(id, "", name); });
        GSimpleAction *del = g_simple_action_new("delete", nullptr);
        on(del, "activate", [id, name] { deleteFolderDialog(id, name); });
        GSimpleAction *mv = g_simple_action_new("move", nullptr);
        on(mv, "activate", [id] { moveFolderDialog(id); });
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(mv));
        g_object_unref(mv);
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(ren));
        g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(del));
        g_object_unref(ren);
        g_object_unref(del);
        gtk_widget_insert_action_group(mb, "folder", G_ACTION_GROUP(group));
        g_object_unref(group);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), mb);
        if (!app().shot.out.empty()) {
            pageShotHooks()["folder-menu"] = [mb] {
                gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
                return GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)));
            };
        }
    }
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    setRowActivate(row, [s, id] {
        s->folderId = id;
        render(s);
    });
    return row;
}

GtkWidget *playlistRowWidget(Pl *s, JsonObject *r)
{
    const std::string oid = jstr(r, "oid"), title = jstr(r, "title"), sub = jstr(r, "subtitle"), image = jstr(r, "image");
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    GtkWidget *art;
    JsonArray *quarters = jarr(r, "images");
    if (jbool(r, "collage") && jlen(quarters) > 0) {
        // no custom cover and not exactly one image: Roon's four quarter covers (componentlibrary.broo:35121-35174)
        GtkWidget *grid = gtk_grid_new();
        gtk_widget_add_css_class(grid, "cover");
        gtk_widget_set_overflow(grid, GTK_OVERFLOW_HIDDEN);
        gtk_widget_set_size_request(grid, 56, 56);
        for (guint i = 0; i < 4; ++i)
            gtk_grid_attach(GTK_GRID(grid), cover(i < jlen(quarters) ? jstrAt(quarters, i) : std::string(), 28, CoverShape::Square, "loom-playlist-symbolic", "small"), int(i % 2), int(i / 2), 1, 1);
        gtk_widget_set_name(grid, "playlist-collage");
        art = grid;
    } else {
        const std::string custom = jstr(r, "coverImage");
        art = cover(custom.empty() ? image : custom, 56, CoverShape::Square, jbool(r, "smart") ? "loom-playlist-smart-symbolic" : "loom-playlist-symbolic");
    }
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    adw_action_row_add_prefix(ADW_ACTION_ROW(row), art);
    if (jbool(r, "shared")) {   // matter_global_icon: no owner, every profile sees it
        GtkWidget *g = gtk_image_new_from_icon_name("folder-publicshare-symbolic");
        gtk_widget_add_css_class(g, "dim-label");
        gtk_widget_set_tooltip_text(g, "Shared with all profiles");
        gtk_widget_set_name(g, "playlist-shared");
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), g);
    }
    if (!jstr(r, "service").empty()) {   // the service's type icon (TIDAL / Qobuz / KKBOX)
        GtkWidget *sv = jstr(r, "service") == "TIDAL" ? svc::tidalMark(16) : gtk_image_new_from_icon_name("loom-stream-symbolic");
        gtk_widget_set_tooltip_text(sv, jstr(r, "service").c_str());
        gtk_widget_set_valign(sv, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), sv);
    }
    GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
    onClick(more, [more, oid, title, sub, image] {
        S().call("openPlaylist", J{{"oid", oid}});
        openItemMenu(more, "playlist", oid, J{{"title", title}, {"subtitle", sub}, {"image", image}});
    });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), more);
    gtk_widget_set_name(row, "playlist-row");
    onContextMenu(row, [row, oid, title, sub, image](double x, double y) {
        S().call("openPlaylist", J{{"oid", oid}});
        openItemMenuAt(row, x, y, "playlist", oid, J{{"title", title}, {"subtitle", sub}, {"image", image}});
    });
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    Selection *sel = &s->sel;
    {
        // selecting: a check in front of the row, and a click picks the playlist instead of opening it
        GtkWidget *check = gtk_check_button_new();
        addClasses(check, {"selection-mode"});
        gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
        gtk_widget_set_name(check, "row-check");
        gtk_widget_set_visible(check, sel->on());
        g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
        gtk_accessible_update_property(GTK_ACCESSIBLE(check), GTK_ACCESSIBLE_PROPERTY_LABEL, ("Select " + title).c_str(), -1);
        sel->attach(check, [oid] { return oid; });
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
    }
    setRowActivate(row, [oid, sel] {
        if (sel->ctrlClick(oid))
            return;
        if (sel->on())
            sel->toggle(oid);
        else
            app().openPlaylist(oid);
    });
    return row;
}

void render(Pl *s)
{
    JsonArray *rows = S().propArr("playlistRows"), *folders = S().propArr("playlistFolders");
    JsonObject *cur = nullptr;
    for (guint i = 0; i < jlen(folders) && !s->folderId.empty(); ++i)
        if (jstr(jat(folders, i), "id") == s->folderId)
            cur = jat(folders, i);
    const bool gone = !cur && !s->folderId.empty() && jlen(folders) > 0;   // the folder was deleted under us
    if (!cur)
        s->folderId.clear();
    if (gone)   // Roon's text; the page goes back to the top level, its "select another"
        s->gone = true;
    else if (cur)
        s->gone = false;

    JsonObject *sort = S().propObj("playlistsSort");
    const std::string key = jstr(sort, "key").empty() ? "modified" : jstr(sort, "key");
    const bool asc = jbool(sort, "ascending", key == "name");
    rebuildSort(s, key, asc);

    std::vector<JsonObject *> list;
    for (guint i = 0; i < jlen(rows); ++i)
        list.push_back(jat(rows, i));
    std::stable_sort(list.begin(), list.end(), [&](JsonObject *a, JsonObject *b) {
        int c;
        if (key == "name") {
            c = g_utf8_collate(jstr(a, "sortKey").c_str(), jstr(b, "sortKey").c_str());
        } else {
            const gint64 x = jint(a, key.c_str()), y = jint(b, key.c_str());
            c = x < y ? -1 : x > y ? 1 : 0;
        }
        return asc ? c < 0 : c > 0;
    });
    std::vector<JsonObject *> shown;
    const std::string needle = lower(s->filter);
    for (JsonObject *r : list) {
        if (!needle.empty()) {
            if (lower(jstr(r, "title")).find(needle) != std::string::npos)
                shown.push_back(r);
        } else if (jstr(r, "folderId") == s->folderId) {
            shown.push_back(r);
        }
    }
    std::vector<JsonObject *> shownFolders;
    for (guint i = 0; i < jlen(folders) && needle.empty(); ++i)
        if (jstr(jat(folders, i), "parentId") == s->folderId)
            shownFolders.push_back(jat(folders, i));

    // Header: the folder's name, or My Playlists with the counts.
    const gint64 total = jlen(rows);
    std::string sub = countText(cur ? gint64(shown.size()) : total, "playlist", "playlists");
    if (!cur && !shownFolders.empty())
        sub += " · " + countText(gint64(shownFolders.size()), "folder", "folders");
    s->page.setTitle(cur ? jstr(cur, "name") : "My Playlists", sub);

    clearChildren(s->crumbs);
    gtk_widget_set_visible(s->crumbs, cur != nullptr);
    if (cur) {
        GtkWidget *home = gtk_button_new_with_label("My Playlists");
        gtk_widget_add_css_class(home, "flat");
        onClick(home, [s] {
            s->folderId.clear();
            render(s);
        });
        // folder_up_button: one level up
        GtkWidget *up = iconButton("go-up-symbolic", "Up", {"flat", "circular"});
        gtk_widget_set_name(up, "playlists-folder-up");
        const std::string parent = jstr(cur, "parentId");
        onClick(up, [s, parent] {
            s->folderId = parent;
            render(s);
        });
        gtk_box_append(GTK_BOX(s->crumbs), up);
        gtk_box_append(GTK_BOX(s->crumbs), home);
        gtk_box_append(GTK_BOX(s->crumbs), gtk_image_new_from_icon_name("go-next-symbolic"));
        gtk_box_append(GTK_BOX(s->crumbs), label(jstr(cur, "name"), {"dim-label", "heading"}));
    }

    clearChildren(s->folderList);
    clearChildren(s->plList);
    for (JsonObject *f : shownFolders)
        gtk_list_box_append(GTK_LIST_BOX(s->folderList), folderRow(s, f));
    for (JsonObject *r : shown)
        gtk_list_box_append(GTK_LIST_BOX(s->plList), playlistRowWidget(s, r));
    gtk_widget_set_visible(s->folderList, !shownFolders.empty());
    gtk_widget_set_visible(s->plList, !shown.empty());

    // LB-104: the Core has no Playlists root folder (PlaylistBrowser.ErrorLoading): Roon's browser says only this.
    const bool failed = S().propStr("playlistsError") == "MissingLibrary";
    const bool nothing = (shown.empty() && shownFolders.empty()) || failed;
    gtk_widget_set_visible(s->empty, nothing || s->gone);
    if (nothing || s->gone) {
        const std::string t = failed ? "An error has occurred."
                            : s->gone ? "This folder has been deleted. Please select another."
                            : !s->filter.empty() ? "No playlists or folders match \"" + s->filter + "\""
                            : cur ? "No playlists here yet!. Create a new playlist, or browse to another folder!"
                                  : "Your playlists will go here. Create one to get started!";
        adw_status_page_set_title(ADW_STATUS_PAGE(s->empty), t.c_str());
        if (GtkWidget *b = GTK_WIDGET(g_object_get_data(G_OBJECT(s->empty), "to-root")))
            gtk_widget_set_visible(b, s->gone);
    }
}

} // namespace

AdwNavigationPage *pagePlaylists(const NavArgs &args)
{
    svc::css();
    auto *s = new Pl;
    s->page = makePage(args, "My Playlists", {true, 1100});
    s->folderId = args.get("folder");   // a playlist page's folder link opens that folder (group B)
    Page &p = s->page;
    if (!app().shot.out.empty()) {   // screenshot hooks for Roon's folder dialogs
        pageShotHooks()["folder-new"] = []() -> GtkWidget * {
            folderNameDialog("", "", "");
            return nullptr;
        };
        pageShotHooks()["folder-delete"] = []() -> GtkWidget * {
            deleteFolderDialog("", "Road trips");
            return nullptr;
        };
        pageShotHooks()["playlist-move"] = []() -> GtkWidget * {
            Model *m = app().store.model("playlists");
            playlistFolderBrowser(m->row(0) ? jstr(m->row(0), "oid") : std::string(), false);
            return nullptr;
        };
    }
    g_object_set_data_full(G_OBJECT(p.page), "pl-state", s, +[](gpointer d) { delete static_cast<Pl *>(d); });

    {
        Selection &sel = s->sel;
        sel.surface = "playlists";
        sel.kind = "playlist";
        sel.context = "grid";
        sel.allIds = [s] {   // what the page shows: this folder's playlists, or the ones the filter keeps
            std::vector<std::string> v;
            JsonArray *rows = S().propArr("playlistRows");
            const std::string needle = lower(s->filter);
            for (guint i = 0; i < jlen(rows); ++i) {
                JsonObject *r = jat(rows, i);
                if (needle.empty() ? jstr(r, "folderId") == s->folderId : lower(jstr(r, "title")).find(needle) != std::string::npos)
                    v.push_back(jstr(r, "oid"));
            }
            return v;
        };
        sel.singleHint = [](const std::string &oid) {
            J hint{{"context", "grid"}};
            if (JsonObject *r = playlistRow(oid))
                hint.set("title", jstr(r, "title")).set("subtitle", jstr(r, "subtitle")).set("image", jstr(r, "image"));
            return hint;
        };
        attachSelection(p, sel, "Select playlists");
    }
    gtk_box_set_spacing(GTK_BOX(p.body), sp::m);
    s->crumbs = hbox(sp::xs);
    gtk_box_append(GTK_BOX(p.body), s->crumbs);

    GtkWidget *bar = hbox(sp::s);
    s->sortBtn = sortMenu(s);
    gtk_box_append(GTK_BOX(bar), s->sortBtn);
    gtk_box_append(GTK_BOX(bar), spacer());
    s->filterToggle = gtk_toggle_button_new();
    GtkWidget *fc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(fc), "loom-filter-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(fc), "Filter");
    gtk_button_set_child(GTK_BUTTON(s->filterToggle), fc);
    gtk_widget_set_valign(s->filterToggle, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(bar), s->filterToggle);
    s->newBtn = newMenu(s);
    gtk_box_append(GTK_BOX(bar), s->newBtn);
    GtkWidget *tools = vbox(0);
    gtk_box_append(GTK_BOX(tools), bar);
    gtk_box_append(GTK_BOX(p.body), tools);

    s->filterEntry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(s->filterEntry), "Filter");
    s->filterRev = gtk_revealer_new();
    gtk_revealer_set_child(GTK_REVEALER(s->filterRev), s->filterEntry);
    gtk_revealer_set_transition_type(GTK_REVEALER(s->filterRev), GTK_REVEALER_TRANSITION_TYPE_SLIDE_DOWN);
    gtk_widget_set_margin_top(s->filterEntry, sp::s);
    gtk_box_append(GTK_BOX(tools), s->filterRev);
    on(s->filterToggle, "toggled", [s] {
        const bool on = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(s->filterToggle));
        gtk_revealer_set_reveal_child(GTK_REVEALER(s->filterRev), on);
        if (on) {
            gtk_widget_grab_focus(s->filterEntry);
        } else if (!s->filter.empty()) {
            gtk_editable_set_text(GTK_EDITABLE(s->filterEntry), "");
            s->filter.clear();
            render(s);
        }
    });
    on(s->filterEntry, "search-changed", [s] {
        s->filter = gtk_editable_get_text(GTK_EDITABLE(s->filterEntry));
        render(s);
    });
    on(s->filterEntry, "stop-search", [s] { gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->filterToggle), FALSE); });

    s->folderList = boxedList();
    s->plList = boxedList();
    gtk_box_append(GTK_BOX(p.body), s->folderList);
    gtk_box_append(GTK_BOX(p.body), s->plList);
    s->empty = statusPage("loom-playlist-symbolic", "");
    gtk_widget_set_vexpand(s->empty, FALSE);
    gtk_widget_add_css_class(s->empty, "compact");
    {
        GtkWidget *toRoot = gtk_button_new_with_label("My Playlists");
        addClasses(toRoot, {"pill", "suggested-action"});
        gtk_widget_set_halign(toRoot, GTK_ALIGN_CENTER);
        gtk_widget_set_name(toRoot, "playlists-to-root");
        gtk_widget_set_visible(toRoot, FALSE);
        adw_status_page_set_child(ADW_STATUS_PAGE(s->empty), toRoot);
        g_object_set_data(G_OBJECT(s->empty), "to-root", toRoot);
        onClick(toRoot, [s] {
            s->gone = false;
            s->folderId.clear();
            render(s);
        });
    }
    gtk_box_append(GTK_BOX(p.body), s->empty);

    S().watchMany(p.page, {"playlistRows", "playlistFolders", "playlistsSort", "playlistsError"}, [s] { render(s); });

    if (!app().shot.out.empty()) {
        pageShotHooks()["sort"] = [s] {
            gtk_menu_button_popup(GTK_MENU_BUTTON(s->sortBtn));
            return s->sortPop;
        };
        pageShotHooks()["new"] = [s] {
            gtk_menu_button_popup(GTK_MENU_BUTTON(s->newBtn));
            return GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(s->newBtn)));
        };
        pageShotHooks()["filter"] = [s] {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(s->filterToggle), TRUE);
            gtk_editable_set_text(GTK_EDITABLE(s->filterEntry), "zzz");
            return static_cast<GtkWidget *>(nullptr);
        };
        pageShotHooks()["folder-tidal"] = [s] {
            JsonArray *folders = S().propArr("playlistFolders");
            for (guint i = 0; i < jlen(folders); ++i)
                if (jbool(jat(folders, i), "tidal"))
                    s->folderId = jstr(jat(folders, i), "id");
            render(s);
            return static_cast<GtkWidget *>(nullptr);
        };
        pageShotHooks()["row-menu"] = [s] {
            JsonArray *rows = S().propArr("playlistRows");
            if (JsonObject *r = jat(rows, 0)) {
                GtkWidget *row = gtk_widget_get_first_child(s->plList);
                openItemMenu(row ? row : s->plList, "playlist", jstr(r, "oid"),
                             J{{"title", jstr(r, "title")}, {"subtitle", jstr(r, "subtitle")}, {"image", jstr(r, "image")}});
            }
            return lastItemMenu();
        };
    }
    return p.page;
}

} // namespace loom::gtk
