#include "shell.h"
#include "arc.h"
#include "spacing.h"

#include "menus.h"
#include "pages/browse.h"
#include "muse.h"
#include "pages/pages.h"
#include "pages/settings.h"
#include "player.h"
#include "selection.h"
#include "style.h"
#include "wizards.h"
#include "yearonrecord.h"
#include "widgets.h"

#include <adwaita.h>

#include <map>
#include <functional>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct ShellState {
    AdwSidebarSection *browse = nullptr, *library = nullptr, *playlists = nullptr;
    GMenu *bookmarksMenu = nullptr;
    guint fallbackTimer = 0;
    AdwBanner *banner = nullptr;
    bool selecting = false;
    GMenu *fullscreenSection = nullptr;
};
ShellState g_shell;

AdwSidebarItem *sidebarItem(const char *title, const char *icon, const NavArgs &args)
{
    AdwSidebarItem *it = adw_sidebar_item_new(title);
    adw_sidebar_item_set_icon_name(it, icon);
    g_object_set_data_full(G_OBJECT(it), "nav", new NavArgs(args), +[](gpointer p) { delete static_cast<NavArgs *>(p); });
    return it;
}

// A section title ("Browse") starts where its rows' icons do. The sidebar is libadwaita's (or a theme's: Orchis pads its rows by its
// own 9 px), so the title's inset is read off the laid-out rows instead of being guessed per theme.
void alignSidebarTitles(GtkWidget *sidebar)
{
    GtkWidget *icon = nullptr;
    std::vector<GtkWidget *> titles;
    std::function<void(GtkWidget *, bool)> walk = [&](GtkWidget *w, bool inRow) {
        const char *n = gtk_widget_get_css_name(w);
        if (!inRow && !strcmp(n, "label") && gtk_widget_has_css_class(w, "heading"))
            titles.push_back(w);
        if (inRow && !icon && !strcmp(n, "image") && gtk_widget_get_mapped(w))
            icon = w;
        for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
            walk(c, inRow || !strcmp(n, "row"));
    };
    walk(sidebar, false);
    graphene_point_t at, zero = GRAPHENE_POINT_INIT(0, 0);
    if (!icon || !gtk_widget_compute_point(icon, sidebar, &zero, &at))
        return;
    for (GtkWidget *t : titles) {
        graphene_point_t tp;
        if (!gtk_widget_compute_point(t, sidebar, &zero, &tp))
            continue;
        const int diff = int(std::lround(at.x - tp.x));
        if (diff != 0)
            gtk_widget_set_margin_start(t, std::max(0, gtk_widget_get_margin_start(t) + diff));
    }
}

void rebuildBrowse()
{
    AdwSidebarSection *s = g_shell.browse;
    adw_sidebar_section_remove_all(s);
    adw_sidebar_section_append(s, sidebarItem("Home", "user-home-symbolic", {"home", {}}));
    adw_sidebar_section_append(s, sidebarItem("Genres", "view-grid-symbolic", {"genres", {}}));
    JsonArray *services = S().propArr("services");
    for (guint i = 0; i < jlen(services); ++i) {
        JsonObject *sv = jat(services, i);
        adw_sidebar_section_append(s, sidebarItem(jstr(sv, "name").c_str(), "loom-stream-symbolic", {"service:" + jstr(sv, "id"), {}}));
    }
    adw_sidebar_section_append(s, sidebarItem("Live Radio", "loom-radio-symbolic", {"liveradio", {}}));
    adw_sidebar_section_append(s, sidebarItem("Listen Later", "alarm-symbolic", {"listenlater", {}}));
    adw_sidebar_section_append(s, sidebarItem("Tags", "loom-tag-symbolic", {"tags", {}}));
    if (S().feature("history"))
        adw_sidebar_section_append(s, sidebarItem("History", "document-open-recent-symbolic", {"history", {}}));
    if (S().feature("arcOffline"))
        adw_sidebar_section_append(s, sidebarItem("Downloads", "document-save-symbolic", {"downloads", {}}));
}

void rebuildPlaylists()
{
    AdwSidebarSection *s = g_shell.playlists;
    adw_sidebar_section_remove_all(s);
    adw_sidebar_section_append(s, sidebarItem("My Playlists", "view-list-symbolic", {"playlists", {}}));
    if (!S().propBool("playlistsInRail", true))
        return;
    Model *m = S().model("railPlaylists");
    for (int i = 0; i < m->count(); ++i) {
        JsonObject *r = m->row(i);
        if (!r)
            continue;
        adw_sidebar_section_append(s, sidebarItem(jstr(r, "title").c_str(), jbool(r, "smart") ? "loom-playlist-smart-symbolic" : "loom-playlist-symbolic",
                                                  {"playlist", {{"oid", jstr(r, "oid")}}}));
    }
}

void syncSelection()
{
    AdwSidebar *sb = app().sidebar;
    AdwNavigationView *nav = app().nav;
    if (!sb || !nav)
        return;
    const NavArgs cur = app().current();
    GListModel *stack = adw_navigation_view_get_navigation_stack(nav);
    NavArgs root;
    if (g_list_model_get_n_items(stack) > 0) {
        GObject *first = G_OBJECT(g_list_model_get_item(stack, 0));
        if (auto *a = static_cast<NavArgs *>(g_object_get_data(first, "nav-args")))
            root = *a;
        g_object_unref(first);
    }
    g_object_unref(stack);
    guint pick = GTK_INVALID_LIST_POSITION;
    for (guint i = 0;; ++i) {
        AdwSidebarItem *it = adw_sidebar_get_item(sb, i);
        if (!it)
            break;
        auto *a = static_cast<NavArgs *>(g_object_get_data(G_OBJECT(it), "nav"));
        if (!a)
            continue;
        if (a->page == "playlist" && cur.page == "playlist" && a->get("oid") == cur.get("oid")) {
            pick = i;
            break;
        }
        if (a->page == root.page && a->page != "playlist" && pick == GTK_INVALID_LIST_POSITION)
            pick = i;
    }
    g_shell.selecting = true;
    adw_sidebar_set_selected(sb, pick);
    g_shell.selecting = false;
}

// --- menus --------------------------------------------------------------------------------------
void rebuildBookmarksMenu()
{
    GMenu *m = g_shell.bookmarksMenu;
    g_menu_remove_all(m);
    GMenu *add = g_menu_new();
    g_menu_append(add, "Add Bookmark…", "app.add-bookmark");
    g_menu_append_section(m, nullptr, G_MENU_MODEL(add));
    g_object_unref(add);
    const auto list = bookmarkEntries();
    if (!list.empty()) {
        GMenu *items = g_menu_new();
        for (size_t i = 0; i < list.size(); ++i) {
            GMenuItem *it = g_menu_item_new(list[i].name.c_str(), nullptr);
            g_menu_item_set_action_and_target_value(it, "app.open-bookmark", g_variant_new_string(list[i].id.c_str()));
            g_menu_append_item(items, it);
            g_object_unref(it);
        }
        g_menu_append_section(m, nullptr, G_MENU_MODEL(items));
        g_object_unref(items);
        GMenu *manage = g_menu_new();
        g_menu_append(manage, "Manage Bookmarks…", "app.manage-bookmarks");
        g_menu_append_section(m, nullptr, G_MENU_MODEL(manage));
        g_object_unref(manage);
    }
}

GtkWidget *primaryMenuButton()
{
    GMenu *menu = g_menu_new();
    g_shell.bookmarksMenu = g_menu_new();
    rebuildBookmarksMenu();
    if (S().feature("bookmarks")) {
        GMenu *s1 = g_menu_new();
        g_menu_append_submenu(s1, "Bookmarks", G_MENU_MODEL(g_shell.bookmarksMenu));
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(s1));
        g_object_unref(s1);
    }
    if (!S().arcMode()) {   // shown while the Core offers it
        GMenu *year = g_menu_new();
        GMenuItem *it = g_menu_item_new("Your Year On Record", "app.year-on-record");
        g_menu_item_set_attribute(it, "hidden-when", "s", "action-disabled");
        g_menu_append_item(year, it);
        g_menu_append_section(menu, nullptr, G_MENU_MODEL(year));
        g_object_unref(it);
        g_object_unref(year);
    }
    GMenu *s2 = g_menu_new();
    g_menu_append(s2, "Enter full screen", "app.fullscreen");
    g_shell.fullscreenSection = s2;
    g_menu_append(s2, "Settings", "app.settings");
    g_menu_append(s2, "Keyboard Shortcuts", "app.shortcuts");
    if (!S().arcMode())   // the Roon Server's page; Loom ARC has it in Settings, Account
        g_menu_append(s2, "About", "app.about-roon");
    g_menu_append(s2, S().arcMode() ? "About Loom ARC" : "About Loom", "app.about");
    g_menu_append_section(menu, nullptr, G_MENU_MODEL(s2));
    g_object_unref(s2);
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "open-menu-symbolic");
    gtk_menu_button_set_primary(GTK_MENU_BUTTON(mb), TRUE);
    gtk_widget_set_tooltip_text(mb, "Main Menu");
    gtk_widget_set_name(mb, "main-menu");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
    g_object_unref(menu);
    pageShotHooks()["main-menu"] = [mb]() -> GtkWidget * {
        gtk_menu_button_popup(GTK_MENU_BUTTON(mb));
        return GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(mb)));
    };
    return mb;
}

GtkWidget *playlistsSuffix()
{
    GtkWidget *box = hbox(0);
    GMenu *add = g_menu_new();
    g_menu_append(add, "New Playlist", "app.new-playlist");
    if (S().feature("smartPlaylists"))
        g_menu_append(add, "New Smart Playlist", "app.new-smart-playlist");
    GtkWidget *plus = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(plus), "list-add-symbolic");
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(plus), G_MENU_MODEL(add));
    gtk_widget_set_tooltip_text(plus, "New");
    gtk_widget_add_css_class(plus, "flat");
    g_object_unref(add);
    // The rail list's own sort (Roon keeps it apart from My Playlists'): picking the current key flips it.
    GtkWidget *sort = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(sort), "view-sort-descending-symbolic");
    gtk_widget_set_tooltip_text(sort, "Sort");
    gtk_widget_add_css_class(sort, "flat");
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Sort");
    gtk_widget_add_css_class(pop, "menu");
    GtkWidget *list = vbox(0);
    setMargins(list, sp::s);
    gtk_popover_set_child(GTK_POPOVER(pop), list);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(sort), pop);
    S().watch(list, "railPlaylistsSort", [list, pop] {
        clearChildren(list);
        JsonObject *cur = S().propObj("railPlaylistsSort");
        const std::string key = jstr(cur, "key").empty() ? "modified" : jstr(cur, "key");
        const bool asc = jbool(cur, "ascending", key == "name");
        GtkWidget *head = label("Sort by", {"heading"});
        setMargins(head, sp::s, sp::m, sp::s, sp::m);
        gtk_box_append(GTK_BOX(list), head);
        const std::pair<const char *, const char *> opts[] = {{"name", "Name"}, {"tracks", "Track count"}, {"length", "Length"}, {"modified", "Date modified"}};
        for (const auto &[k, text] : opts) {
            GtkWidget *b = gtk_button_new();
            gtk_widget_add_css_class(b, "flat");
            GtkWidget *row = hbox(sp::m);
            GtkWidget *t = label(text);
            gtk_widget_set_hexpand(t, TRUE);
            gtk_box_append(GTK_BOX(row), t);
            if (key == k) {
                gtk_widget_add_css_class(t, "accent");
                gtk_widget_add_css_class(t, "heading");
                GtkWidget *ic = gtk_image_new_from_icon_name(asc ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic");
                gtk_widget_add_css_class(ic, "accent");
                gtk_box_append(GTK_BOX(row), ic);
            }
            gtk_button_set_child(GTK_BUTTON(b), row);
            const std::string kk = k;
            onClick(b, [pop, kk, key, asc] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                const bool nextAsc = kk == key ? !asc : kk == "name";
                S().setSetting("railPlaylistsSort", J{{"key", kk}, {"ascending", nextAsc}});
            });
            gtk_box_append(GTK_BOX(list), b);
        }
    });
    gtk_box_append(GTK_BOX(box), plus);
    gtk_box_append(GTK_BOX(box), sort);
    S().watch(box, "playlistsInRail", [sort] { gtk_widget_set_visible(sort, S().propBool("playlistsInRail", true)); });
    return box;
}

GtkWidget *profileButton()
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_add_css_class(mb, "flat");
    gtk_widget_add_css_class(mb, "circular");
    gtk_widget_add_css_class(mb, "profile-button");
    gtk_widget_set_name(mb, "profile-button");
    GtkWidget *av = avatar("", "", 24);
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), av);
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Profile");
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    gtk_widget_set_size_request(box, 240, -1);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    S().watchMany(mb, {"profiles", "profileId"}, [mb, av, box, pop] {
        JsonArray *profiles = S().propArr("profiles");
        const std::string cur = S().propStr("profileId");
        JsonObject *me = nullptr;
        for (guint i = 0; i < jlen(profiles); ++i)
            if (jstr(jat(profiles, i), "id") == cur)
                me = jat(profiles, i);
        avatarSet(av, me ? jstr(me, "name") : "", me ? jstr(me, "image") : "");
        gtk_widget_set_tooltip_text(mb, me ? jstr(me, "name").c_str() : "Profile");
        clearChildren(box);
        for (guint i = 0; i < jlen(profiles); ++i) {
            JsonObject *p = jat(profiles, i);
            const std::string id = jstr(p, "id");
            GtkWidget *b = gtk_button_new();
            gtk_widget_add_css_class(b, "flat");
            GtkWidget *row = hbox(sp::m);
            gtk_box_append(GTK_BOX(row), avatar(jstr(p, "name"), jstr(p, "image"), 32));
            GtkWidget *n = label(jstr(p, "name"));
            gtk_widget_set_hexpand(n, TRUE);
            if (id == cur)
                gtk_widget_add_css_class(n, "heading");
            gtk_box_append(GTK_BOX(row), n);
            if (id == cur)
                gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name("object-select-symbolic"));
            gtk_button_set_child(GTK_BUTTON(b), row);
            onClick(b, [pop, id, cur] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                if (id != cur)
                    S().call("profile", J{{"id", id}});
            });
            gtk_box_append(GTK_BOX(box), b);
        }
        gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        GtkWidget *settings = gtk_button_new();
        gtk_widget_add_css_class(settings, "flat");
        GtkWidget *srow = hbox(sp::m);
        GtkWidget *sic = gtk_image_new_from_icon_name("emblem-system-symbolic");
        gtk_widget_set_size_request(sic, 32, -1);
        gtk_box_append(GTK_BOX(srow), sic);
        gtk_box_append(GTK_BOX(srow), label(S().feature("profileEdit") ? "Manage profiles" : "Account"));
        gtk_button_set_child(GTK_BUTTON(settings), srow);
        onClick(settings, [pop] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            openSettings("core");
        });
        gtk_box_append(GTK_BOX(box), settings);
    });
    return mb;
}

// --- actions & shortcuts ------------------------------------------------------------------------
void addAction(const char *name, std::function<void()> fn, const GVariantType *param = nullptr, std::function<void(GVariant *)> pfn = {})
{
    GSimpleAction *a = g_simple_action_new(name, param);
    if (param) {
        auto *f = new std::function<void(GVariant *)>(std::move(pfn));
        g_signal_connect_data(a, "activate", cb(+[](GSimpleAction *, GVariant *v, gpointer ud) {
            (*static_cast<std::function<void(GVariant *)> *>(ud))(v);
        }), f, +[](gpointer p, GClosure *) { delete static_cast<std::function<void(GVariant *)> *>(p); }, GConnectFlags(0));
    } else {
        on(a, "activate", std::move(fn));
    }
    g_action_map_add_action(G_ACTION_MAP(app().gapp), G_ACTION(a));
    g_object_unref(a);
}

GtkWidget *findByName(GtkWidget *w, const char *name)
{
    if (!w)
        return nullptr;
    if (g_strcmp0(gtk_widget_get_name(w), name) == 0)
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findByName(c, name))
            return f;
    return nullptr;
}

GtkWidget *findOfType(GtkWidget *w, GType type)
{
    if (!w || !gtk_widget_get_mapped(w))
        return nullptr;
    if (G_TYPE_CHECK_INSTANCE_TYPE(w, type))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findOfType(c, type))
            return f;
    return nullptr;
}

GtkWidget *visiblePage() { return GTK_WIDGET(adw_navigation_view_get_visible_page(app().nav)); }

// "/" : the filter of the page you are on (its search bar opens, else its search entry gets the focus).
void focusFilter()
{
    if (adw_bottom_sheet_get_open(app().sheet))
        return;
    if (GtkWidget *bar = findOfType(visiblePage(), GTK_TYPE_SEARCH_BAR)) {
        gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(bar), TRUE);
        return;
    }
    if (GtkWidget *e = findOfType(visiblePage(), GTK_TYPE_SEARCH_ENTRY))
        gtk_widget_grab_focus(e);
}

void toggleFullscreen()
{
    GtkWindow *w = GTK_WINDOW(app().win);
    if (gtk_window_is_fullscreen(w))
        gtk_window_unfullscreen(w);
    else
        gtk_window_fullscreen(w);
}

std::map<std::string, std::function<void()>> &shortcutTable()
{
    static std::map<std::string, std::function<void()>> t;
    return t;
}

// A shortcut that says whether it used the key (false lets the key carry on, e.g. Tab moving the focus).
// Plain keys (Space, Escape, /) belong to an open dialog: the window's shortcut must not act behind it.

void shortcutIf(GtkShortcutController *c, const char *accel, std::function<bool()> fn)
{
    shortcutTable()[accel] = [fn] { fn(); };
    const bool plain = accel[0] != '<';
    auto *f = new std::function<bool()>([fn = std::move(fn), plain] { return plain && app().win && adw_application_window_get_visible_dialog(app().win) ? false : fn(); });
    GtkShortcutAction *action = gtk_callback_action_new(+[](GtkWidget *, GVariant *, gpointer ud) -> gboolean {
        return (*static_cast<std::function<bool()> *>(ud))();
    }, f, +[](gpointer p) { delete static_cast<std::function<bool()> *>(p); });
    gtk_shortcut_controller_add_shortcut(c, gtk_shortcut_new(gtk_shortcut_trigger_parse_string(accel), action));
}

void shortcut(GtkShortcutController *c, const char *accel, std::function<void()> fn)
{
    shortcutTable()[accel] = fn;
    const bool plain = accel[0] != '<';
    auto *f = new std::function<bool()>([fn = std::move(fn), plain] {
        if (plain && app().win && adw_application_window_get_visible_dialog(app().win))
            return false;
        fn();
        return true;
    });
    GtkShortcutAction *action = gtk_callback_action_new(+[](GtkWidget *, GVariant *, gpointer ud) -> gboolean {
        return (*static_cast<std::function<bool()> *>(ud))();
    }, f, +[](gpointer p) { delete static_cast<std::function<bool()> *>(p); });
    gtk_shortcut_controller_add_shortcut(c, gtk_shortcut_new(gtk_shortcut_trigger_parse_string(accel), action));
}

void installShortcuts(App &a)
{
    GtkEventController *c = gtk_shortcut_controller_new();
    gtk_shortcut_controller_set_scope(GTK_SHORTCUT_CONTROLLER(c), GTK_SHORTCUT_SCOPE_GLOBAL);
    gtk_event_controller_set_propagation_phase(c, GTK_PHASE_BUBBLE);
    auto *sc = GTK_SHORTCUT_CONTROLLER(c);
    shortcut(sc, "space", [] { S().call("playpause"); });
    shortcut(sc, "<Control>j", [] { S().call("previous"); });
    shortcut(sc, "<Control>k", [] { S().call("next"); });
    shortcut(sc, "<Control>t", [] { S().call("stop"); });
    shortcut(sc, "<Control>Up", [] { volumeShortcut("up"); });
    shortcut(sc, "<Control>Down", [] { volumeShortcut("down"); });
    shortcut(sc, "<Control>m", [] { volumeShortcut("mute"); });
    shortcut(sc, "<Control>e", [] {
        if (adw_bottom_sheet_get_open(app().sheet))
            app().closeNowPlaying();
        else
            app().openNowPlaying("queue");
    });
    shortcut(sc, "<Control>s", [] { app().toggleNowPlaying(); });
    shortcut(sc, "<Control>f", [] {
        if (GtkWidget *b = findByName(visiblePage(), "topbar-search"); b && gtk_widget_get_mapped(b))
            gtk_menu_button_popup(GTK_MENU_BUTTON(b));
        else
            app().search();   // the Search page itself
    });
    if (S().feature("bookmarks"))
        shortcut(sc, "<Control>b", [] { addBookmarkDialog(); });
    if (S().feature("history"))
        shortcut(sc, "<Control>y", [] { app().go("history"); });
    shortcut(sc, "<Control>Left", [] { app().back(); });
    shortcut(sc, "<Alt>Left", [] { app().back(); });
    shortcut(sc, "F11", [] { toggleFullscreen(); });
    shortcut(sc, "F9", [] { adw_overlay_split_view_set_show_sidebar(app().split, !adw_overlay_split_view_get_show_sidebar(app().split)); });
    // Roon's Tab toggles the sidebar: only while nothing in the window has the focus, so Tab still moves between widgets
    shortcutIf(sc, "Tab", [] {
        GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(app().win));
        if (f && f != GTK_WIDGET(app().win))
            return false;
        adw_overlay_split_view_set_show_sidebar(app().split, !adw_overlay_split_view_get_show_sidebar(app().split));
        return true;
    });
    shortcut(sc, "<Control>g", [] {
        // Focus on My Albums
        if (app().current().page == "albums")
            if (GtkWidget *b = findByName(visiblePage(), "albums-focus-toggle"))
                gtk_widget_activate(b);
    });
    shortcutIf(sc, "slash", [] {
        GtkWidget *f = gtk_window_get_focus(GTK_WINDOW(app().win));
        if (f && (GTK_IS_EDITABLE(f) || GTK_IS_TEXT(f)))
            return false;   // typing a slash into a field
        focusFilter();
        return true;
    });
    shortcut(sc, "<Control>Right", [] { app().forward(); });
    shortcut(sc, "<Alt>Right", [] { app().forward(); });
    shortcut(sc, "<Control>comma", [] { app().go("settings"); });
    shortcut(sc, "F5", [] { app().refreshCurrent(); });
    shortcut(sc, "<Control>r", [] { app().refreshCurrent(); });
    shortcut(sc, "<Control>question", [] { showShortcuts(); });
    shortcut(sc, "<Control>a", [] {
        if (Selection *sel = Selection::active())
            sel->selectAll();
        else
            runSelectKeys(true);
    });
    shortcut(sc, "<Control>d", [] {
        if (Selection *sel = Selection::active())
            sel->selectNone();
        else
            runSelectKeys(false);
    });
    shortcut(sc, "<Control>i", [] {
        // Roon's editor for what the page shows: the open album, playlist or genre (tracks have Edit track… in their ⋯ menu).
        const NavArgs cur = app().current();
        if (!S().feature("metadataEdit") && cur.page != "playlist")
            return;
        if (cur.page == "album")
            openMetadataEditor("album", "");
        else if (cur.page == "playlist")
            editPlaylist(cur.get("oid"));
        else if (cur.page == "genre")
            openGenreEditor(cur.get("name"));
        else if (cur.page == "artist")   // dialog_edit_performers: the open artist or composer
            openMetadataEditor(jbool(S().propObj("artist"), "classicalComposerOnly") ? "composer" : "artist", jstr(S().propObj("artist"), "oid"));
        else if (cur.page == "work")     // dialog_edit_works
            openMetadataEditor("work", jstr(S().propObj("work"), "oid"));
    });
    shortcut(sc, "Escape", [] {
        if (Selection *sel = Selection::active()) {   // selecting: Escape stops it first
            sel->setOn(false);
            return;
        }
        if (adw_bottom_sheet_get_open(app().sheet))
            app().closeNowPlaying();
        else
            adw_navigation_view_pop(app().nav);
    });
    installShellMore(sc, [](GtkShortcutController *c2, const char *accel, std::function<void()> fn) { shortcut(c2, accel, std::move(fn)); });
    gtk_widget_add_controller(GTK_WIDGET(a.win), c);
    // Mouse forward button (back is AdwNavigationView's own).
    GtkGesture *g = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), 9);
    on(g, "pressed", [] { app().forward(); });
    gtk_widget_add_controller(GTK_WIDGET(a.win), GTK_EVENT_CONTROLLER(g));
}

// --- core fallback ------------------------------------------------------------------------------
void manualCoreDialog()
{
    AdwDialog *d = adw_alert_dialog_new("Need help finding your Roon Server?", "To connect to a Roon Server on another device, please check that:\n\nThis computer is connected to your network.\n\nThe other device is powered on and connected to your network.\n\nRoon is running on the other device.\n\nRoon on the other device is configured to accept Remote connections.\n\nIf you're sure everything else is working properly, you can also suggest an IP address or hostname for us to scan.");
    GtkWidget *entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), S().propStr("manualCoreHost").c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "IP address or hostname   (ex. 1.2.3.4)");
    GtkWidget *extra = vbox(sp::s);
    gtk_box_append(GTK_BOX(extra), entry);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), extra);
    if (!S().propStr("manualCoreHost").empty())
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "clear", "Clear");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "connect", "Scan", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "connect", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "connect");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_object_set_data(G_OBJECT(d), "entry", entry);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        auto *e = GTK_WIDGET(g_object_get_data(G_OBJECT(dlg), "entry"));
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(e))));
        if (g_strcmp0(resp, "connect") == 0 && t[0])
            S().call("connectManualCore", J{{"host", t}});
        else if (g_strcmp0(resp, "clear") == 0)
            S().call("connectManualCore", J{{"host", ""}});
        g_free(t);
    }), nullptr);
    app().present(d);
}

void updateFallback()
{
    if (S().arcMode())   // the sign-in screen and Settings, Account say how the connection is
        return;
    // the connection screen (shell_connect.cpp) covers the first connection; the banner is for a typed-in address
    const bool connected = S().propStr("internalLink") == "connected" || shellWasConnected() || S().propStr("manualCoreHost").empty();
    if (connected) {
        if (g_shell.fallbackTimer) {
            g_source_remove(g_shell.fallbackTimer);
            g_shell.fallbackTimer = 0;
        }
        adw_banner_set_revealed(g_shell.banner, FALSE);
        return;
    }
    const std::string host = S().propStr("manualCoreHost");
    adw_banner_set_use_markup(g_shell.banner, FALSE);
    adw_banner_set_title(g_shell.banner, (host.empty() ? std::string("Looking for your Roon Server. Make sure your Roon Server is powered on and connected to your network.")
                                                       : std::string("Connecting")).c_str());
    if (!adw_banner_get_revealed(g_shell.banner) && !g_shell.fallbackTimer)
        g_shell.fallbackTimer = g_timeout_add(4000, +[](gpointer) -> gboolean {
            g_shell.fallbackTimer = 0;
            if (S().propStr("internalLink") != "connected")
                adw_banner_set_revealed(g_shell.banner, TRUE);
            return G_SOURCE_REMOVE;
        }, nullptr);
}

} // namespace

void openNeedHelpFindingCore() { manualCoreDialog(); }

// ============================================================================================
bool runShortcut(const std::string &accel)
{
    auto it = shortcutTable().find(accel);
    if (it == shortcutTable().end())
        return false;
    it->second();
    return true;
}

// A row of buttons that gives way: it asks for no room of its own, and buttons that don't fit are left out, the last of `first`
// first. For copies of things that are elsewhere too: a narrow window's header must not make the window wider than the screen.
static void keepWhatFits(GtkWidget *box, std::vector<GtkWidget *> first)
{
    g_object_set_data_full(G_OBJECT(box), "keep-first", new std::vector<GtkWidget *>(std::move(first)),
                           +[](gpointer p) { delete static_cast<std::vector<GtkWidget *> *>(p); });
    static const auto width = [](GtkWidget *w) {
        int nat = 0;
        gtk_widget_measure(w, GTK_ORIENTATION_HORIZONTAL, -1, nullptr, &nat, nullptr, nullptr);
        return nat;
    };
    gtk_widget_set_layout_manager(box, gtk_custom_layout_new(nullptr,
        +[](GtkWidget *w, GtkOrientation o, int, int *min, int *nat, int *, int *) {
            int m = 0, n = 0;
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
                if (!gtk_widget_get_visible(c))
                    continue;
                int cm = 0, cn = 0;
                gtk_widget_measure(c, o, -1, &cm, &cn, nullptr, nullptr);
                if (o == GTK_ORIENTATION_HORIZONTAL)
                    n += cn + (n ? sp::toolbar : 0);
                else
                    m = std::max(m, cm), n = std::max(n, cn);
            }
            *min = m;
            *nat = n;
        },
        +[](GtkWidget *w, int width_, int height, int) {
            std::set<GtkWidget *> kept;
            int used = 0;
            for (GtkWidget *c : *static_cast<std::vector<GtkWidget *> *>(g_object_get_data(G_OBJECT(w), "keep-first"))) {
                if (!gtk_widget_get_visible(c))
                    continue;
                const int need = width(c) + (used ? sp::toolbar : 0);
                if (used + need > width_)
                    break;
                used += need;
                kept.insert(c);
            }
            const bool rtl = gtk_widget_get_direction(w) == GTK_TEXT_DIR_RTL;
            int x = width_ - used;   // at the end, next to what follows
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c)) {
                if (!gtk_widget_get_visible(c))
                    continue;
                gtk_widget_set_child_visible(c, kept.contains(c));
                if (!kept.contains(c))
                    continue;
                const int cw = width(c);
                const GtkAllocation at{rtl ? width_ - x - cw : x, 0, cw, height};
                gtk_widget_size_allocate(c, &at, -1);
                x += cw + sp::toolbar;
            }
        }));
}

void addHeaderActions(GtkWidget *header, const NavArgs &args, bool root)
{
    App &a = app();
    GtkWidget *toggle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(toggle), "sidebar-show-symbolic");
    gtk_widget_set_tooltip_text(toggle, "Toggle Sidebar");
    g_object_bind_property(a.split, "show-sidebar", toggle, "active", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    // A page you opened has its Back button: on a phone the sidebar toggle next to it would only take the title's room
    // (the sidebar still opens with an edge swipe, and from every sidebar page).
    if (!root)
        gtk_widget_set_visible(toggle, FALSE);
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), toggle);
    adw_header_bar_pack_start(ADW_HEADER_BAR(header), forwardButton());
    // The sidebar's bottom bar has the profile, background work and notifications (SH-53). Roon shows their top-bar copies
    // only when that bar isn't on screen (topbar.broo:574-685, $Gsmallscreen): here, while the sidebar is hidden or
    // collapsed into an overlay, never both at once.
    GtkWidget *profile = profileButton();
    GtkWidget *alerts = alertsButton(true);
    GtkWidget *bell = notificationsButton();
    // One box for the three, shown or hidden as a whole: the buttons keep their own show / hide logic (alerts only with
    // work, the bell only with messages), and a hidden box takes no room in the header (child-visible alone left their
    // space empty).
    GtkWidget *sidebarCopies = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, sp::toolbar);
    gtk_box_append(GTK_BOX(sidebarCopies), bell);
    gtk_box_append(GTK_BOX(sidebarCopies), alerts);
    gtk_box_append(GTK_BOX(sidebarCopies), profile);
    keepWhatFits(sidebarCopies, {alerts, bell, profile});
    adw_header_bar_pack_end(ADW_HEADER_BAR(header), sidebarCopies);
    if (!S().arcMode())
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), yearOnRecordButton());   // beside the notifications
    {
        auto sync = [sidebarCopies] {
            const bool sidebarBar = adw_overlay_split_view_get_show_sidebar(app().split) && !adw_overlay_split_view_get_collapsed(app().split);
            gtk_widget_set_visible(sidebarCopies, !sidebarBar);
        };
        on(app().split, "notify::show-sidebar", sync);
        on(app().split, "notify::collapsed", sync);
        sync();
    }
    if (GtkWidget *share = shareButton(args))
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), share);
    if (args.page != "search") {
        // Roon's popup_search over the page (the Search page is "See all results")
        GtkWidget *search = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(search), "system-search-symbolic");
        keyTooltip(search, "Search", {"Ctrl", "F"});
        gtk_widget_set_name(search, "topbar-search");
        gtk_menu_button_set_create_popup_func(GTK_MENU_BUTTON(search), +[](GtkMenuButton *mb, gpointer) { searchPopupFor(GTK_WIDGET(mb)); }, nullptr, nullptr);
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), search);
    }
    if (a.isServicePage(args.page)) {
        GtkWidget *refresh = iconButton("view-refresh-symbolic", "Refresh (F5)", {});
        onClick(refresh, [] { app().refreshCurrent(); });
        adw_header_bar_pack_end(ADW_HEADER_BAR(header), refresh);
    }
}

void showShortcuts()
{
    AdwDialog *d = adw_shortcuts_dialog_new();
    struct Item {
        const char *title, *accel;
    };
    auto section = [d](const char *title, std::initializer_list<Item> items) {
        AdwShortcutsSection *s = adw_shortcuts_section_new(title);
        for (const Item &i : items)
            if ((S().feature("history") || strcmp(i.accel, "<Control>y")) && (S().feature("bookmarks") || strcmp(i.accel, "<Control>b")))
                adw_shortcuts_section_add(s, adw_shortcuts_item_new(i.title, i.accel));
        adw_shortcuts_dialog_add(ADW_SHORTCUTS_DIALOG(d), s);
    };
    section("Playback", {{"Play or pause", "space"}, {"Previous track", "<Control>j"}, {"Next track", "<Control>k"}, {"Stop", "<Control>t"},
                         {"Volume up", "<Control>Up"}, {"Volume down", "<Control>Down"}, {"Mute", "<Control>m"}});
    section("Navigation", {{"Back", "<Control>Left"}, {"Forward", "<Control>Right"}, {"MUSE", "<Control>slash"}, {"Search", "<Control>f"}, {"History", "<Control>y"},
                           {"Now Playing", "<Control>s"}, {"Queue", "<Control>e"}, {"Refresh", "F5"}, {"Toggle sidebar", "F9"}});
    section("Browsing", {{"Filter this page", "slash"}, {"Focus (My Albums)", "<Control>g"}, {"Select all", "<Control>a"}, {"Select none", "<Control>d"},
                         {S().feature("metadataEdit") ? "Edit album" : "Edit playlist", "<Control>i"}});
    section("General", {{"Add bookmark", "<Control>b"}, {"Settings", "<Control>comma"}, {"Toggle full screen", "<Control>Return"}, {"Keyboard shortcuts", "<Control>question"}});
    app().present(d);
}

void showAbout()
{
    AdwDialog *d = adw_about_dialog_new();
    adw_about_dialog_set_application_name(ADW_ABOUT_DIALOG(d), app().name());
    adw_about_dialog_set_application_icon(ADW_ABOUT_DIALOG(d), "codes.noa.Loom");
    adw_about_dialog_set_version(ADW_ABOUT_DIALOG(d), LOOM_VERSION);
    adw_about_dialog_set_developer_name(ADW_ABOUT_DIALOG(d), "Noa Himesaka");
    adw_about_dialog_set_comments(ADW_ABOUT_DIALOG(d), S().arcMode() ? "Your Roon library on this device, at home or away.\n\nNot made by or affiliated with Roon Labs."
                                                                               : "A native Roon remote for Linux.\n\nNot made by or affiliated with Roon Labs.");
    adw_about_dialog_set_website(ADW_ABOUT_DIALOG(d), "https://github.com/noas-slopware/loom");
    adw_about_dialog_set_issue_url(ADW_ABOUT_DIALOG(d), "https://github.com/noas-slopware/loom/issues");
    adw_about_dialog_set_license_type(ADW_ABOUT_DIALOG(d), GTK_LICENSE_GPL_3_0);
    adw_about_dialog_set_copyright(ADW_ABOUT_DIALOG(d), "© 2026 Noa Himesaka");
    static const char *protocol[] = {"roon-api-reverse-engineering", "deep-roon-mcp", "rust-roon-api", nullptr};
    adw_about_dialog_add_credit_section(ADW_ABOUT_DIALOG(d), "Protocol notes", protocol);
    adw_about_dialog_add_legal_section(ADW_ABOUT_DIALOG(d), "Protocol notes",
        "roon-api-reverse-engineering and rust-roon-api are MIT licensed, deep-roon-mcp is Apache-2.0.", GTK_LICENSE_CUSTOM, nullptr);
    if (S().arcMode())
        adw_about_dialog_add_legal_section(ADW_ABOUT_DIALOG(d), "Audio",
            "FFmpeg, soxr and alsa-lib are LGPL-2.1-or-later, Apple's ALAC decoder is Apache-2.0, bs2b and PipeWire are MIT.", GTK_LICENSE_CUSTOM, nullptr);
    else
        adw_about_dialog_add_legal_section(ADW_ABOUT_DIALOG(d), "raat-endpoint", "Built-in audio output.", GTK_LICENSE_GPL_3_0, nullptr);
    adw_about_dialog_add_legal_section(ADW_ABOUT_DIALOG(d), "Lucide", "App icon: Spool.", GTK_LICENSE_CUSTOM, "ISC License");
    app().present(d);
}

void addBookmarkDialog()
{
    App &a = app();
    const NavArgs cur = a.current();
    AdwDialog *d = adw_alert_dialog_new("Add bookmark", nullptr);
    GtkWidget *entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), a.currentTitle().c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), entry);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "save", "Save", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "save", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "save");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_object_set_data(G_OBJECT(d), "entry", entry);
    g_object_set_data_full(G_OBJECT(d), "nav", new NavArgs(cur), +[](gpointer p) { delete static_cast<NavArgs *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "save") != 0)
            return;
        const std::string name = gtk_editable_get_text(GTK_EDITABLE(g_object_get_data(G_OBJECT(dlg), "entry")));
        addBookmarkNamed(name.empty() ? std::string("Bookmark") : name);
    }), nullptr);
    a.present(d);
    gtk_widget_grab_focus(entry);
}

void manageBookmarksDialog() { manageBookmarks(); }

// ============================================================================================
void buildShell(App &a)
{
    loadStyle();
    a.win = ADW_APPLICATION_WINDOW(adw_application_window_new(GTK_APPLICATION(a.gapp)));
    gtk_window_set_title(GTK_WINDOW(a.win), a.name());
    gtk_window_set_default_size(GTK_WINDOW(a.win), a.shot.width > 0 ? a.shot.width : 1280, a.shot.height > 0 ? a.shot.height : 820);
    gtk_widget_set_size_request(GTK_WIDGET(a.win), 360, 400);

    a.toasts = ADW_TOAST_OVERLAY(adw_toast_overlay_new());
    adw_application_window_set_content(a.win, GTK_WIDGET(a.toasts));
    a.sheet = ADW_BOTTOM_SHEET(adw_bottom_sheet_new());
    adw_bottom_sheet_set_full_width(a.sheet, TRUE);
    adw_bottom_sheet_set_show_drag_handle(a.sheet, FALSE);
    adw_toast_overlay_set_child(a.toasts, a.store.arcMode() ? arc::signInScreen(GTK_WIDGET(a.sheet)) : yearOnRecordHost(GTK_WIDGET(a.sheet)));
    a.split = ADW_OVERLAY_SPLIT_VIEW(adw_overlay_split_view_new());
    adw_overlay_split_view_set_min_sidebar_width(a.split, 220);
    adw_overlay_split_view_set_max_sidebar_width(a.split, 280);
    adw_bottom_sheet_set_content(a.sheet, GTK_WIDGET(a.split));

    // sidebar
    GtkWidget *stv = adw_toolbar_view_new();
    GtkWidget *shdr = adw_header_bar_new();
    {
        GtkWidget *title = adw_window_title_new(app().name(), "");
        gtk_widget_set_name(title, "sidebar-header");
        GtkGesture *g = gtk_gesture_click_new();
        on(g, "released", [] {
            for (GtkWidget *w = gtk_widget_get_first_child(GTK_WIDGET(app().sidebar)); w; w = gtk_widget_get_first_child(w))
                if (GTK_IS_SCROLLED_WINDOW(w)) {
                    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
                    scrollTo(adj, w, gtk_adjustment_get_lower(adj), 300);
                    break;
                }
            if (app().current().page == "home")
                app().go("home");
        });
        gtk_widget_add_controller(title, GTK_EVENT_CONTROLLER(g));
        adw_header_bar_set_title_widget(ADW_HEADER_BAR(shdr), title);
    }
    adw_header_bar_pack_end(ADW_HEADER_BAR(shdr), primaryMenuButton());
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(stv), shdr);
    a.sidebar = ADW_SIDEBAR(adw_sidebar_new());
    g_shell.browse = adw_sidebar_section_new();
    adw_sidebar_section_set_title(g_shell.browse, "Browse");
    g_shell.library = adw_sidebar_section_new();
    adw_sidebar_section_set_title(g_shell.library, "My Library");
    g_shell.playlists = adw_sidebar_section_new();
    adw_sidebar_section_set_title(g_shell.playlists, "Playlists");
    adw_sidebar_section_set_suffix(g_shell.playlists, playlistsSuffix());
    struct L {
        const char *title, *icon, *page;
    };
    for (const L &l : {L{"Albums", "media-optical-cd-audio-symbolic", "albums"}, L{"Artists", "avatar-default-symbolic", "artists"},
                       L{"Tracks", "audio-x-generic-symbolic", "tracks"}, L{"Composers", "loom-composer-symbolic", "composers"},
                       L{"Compositions", "loom-composition-symbolic", "compositions"}, L{"My Live Radio", "loom-radio-symbolic", "myliveradio"},
                       L{"Folders", "folder-symbolic", "folders"}})
        adw_sidebar_section_append(g_shell.library, sidebarItem(l.title, l.icon, {l.page, {}}));
    adw_sidebar_append(a.sidebar, g_shell.browse);
    adw_sidebar_append(a.sidebar, g_shell.library);
    adw_sidebar_append(a.sidebar, g_shell.playlists);
    rebuildBrowse();
    rebuildPlaylists();
    S().watch(a.sidebar, "services", [] { rebuildBrowse(); syncSelection(); }, false);
    S().watch(a.sidebar, "playlistsInRail", [] { rebuildPlaylists(); syncSelection(); }, false);
    S().watchModel(a.sidebar, "railPlaylists", [](const ModelChange &) {
        rebuildPlaylists();
        syncSelection();
    });
    g_signal_connect(a.sidebar, "activated", cb(+[](AdwSidebar *sb, guint index, gpointer) {
        if (g_shell.selecting)
            return;
        AdwSidebarItem *it = adw_sidebar_get_item(sb, index);
        if (auto *nav = it ? static_cast<NavArgs *>(g_object_get_data(G_OBJECT(it), "nav")) : nullptr)
            app().navigate(*nav);
    }), nullptr);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(stv), GTK_WIDGET(a.sidebar));
    on(a.sidebar, "map", [sb = GTK_WIDGET(a.sidebar)] { g_idle_add(+[](gpointer p) -> gboolean { alignSidebarTitles(GTK_WIDGET(p)); return G_SOURCE_REMOVE; }, sb); });
    on(gtk_settings_get_default(), "notify::gtk-theme-name", [sb = GTK_WIDGET(a.sidebar)] { g_idle_add(+[](gpointer p) -> gboolean { alignSidebarTitles(GTK_WIDGET(p)); return G_SOURCE_REMOVE; }, sb); });
    {
        GtkWidget *bm = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(bm), "user-bookmarks-symbolic");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(bm), G_MENU_MODEL(g_shell.bookmarksMenu));
        gtk_widget_set_tooltip_text(bm, "Bookmarks");
        gtk_widget_add_css_class(bm, "flat");
        gtk_widget_set_name(bm, "sidebar-bookmarks");
        gtk_widget_set_visible(bm, S().feature("bookmarks"));
        // Roon's sidebar "More" menu (sidebar_context_menu): Enter / Exit full screen (Community, Support and Roon Store are Roon identity)
        GMenu *more = g_menu_new();
        g_menu_append_section(more, nullptr, G_MENU_MODEL(g_shell.fullscreenSection));
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(more));
        g_object_unref(more);
        gtk_widget_set_tooltip_text(mb, "More");
        gtk_widget_add_css_class(mb, "flat");
        gtk_widget_set_name(mb, "sidebar-more");
        adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(stv), sidebarBottomBar(bm, profileButton(), mb));
    }
    adw_overlay_split_view_set_sidebar(a.split, stv);

    // content
    GtkWidget *content = vbox(0);
    g_shell.banner = ADW_BANNER(adw_banner_new(""));
    adw_banner_set_button_label(g_shell.banner, "Need help finding your Roon Server?");
    on(g_shell.banner, "button-clicked", [] { manualCoreDialog(); });
    gtk_box_append(GTK_BOX(content), GTK_WIDGET(g_shell.banner));
    // A loomd older than this app (prop daemonOutdated, set from the hello reply).
    {
        AdwBanner *old = ADW_BANNER(adw_banner_new(""));
        adw_banner_set_use_markup(old, FALSE);
        gtk_box_append(GTK_BOX(content), GTK_WIDGET(old));
        S().watch(GTK_WIDGET(old), "daemonOutdated", [old] {
            JsonObject *d = S().propObj("daemonOutdated");
            if (!d || !jbool(d, "outdated")) {
                adw_banner_set_revealed(old, FALSE);
                return;
            }
            const std::string t = std::string(jstr(d, "text")) + " (" + backend::daemonName(S().ipc().kind()) + " API level " + std::to_string(jint(d, "daemonLevel", 1))
                                  + ", this app needs " + std::to_string(jint(d, "appLevel", 0)) + ")";
            adw_banner_set_title(old, t.c_str());
            adw_banner_set_revealed(old, TRUE);
        });
    }
    a.nav = ADW_NAVIGATION_VIEW(adw_navigation_view_new());
    gtk_widget_set_vexpand(GTK_WIDGET(a.nav), TRUE);
    gtk_box_append(GTK_BOX(content), wrapShellContent(GTK_WIDGET(a.nav)));
    adw_overlay_split_view_set_content(a.split, content);
    g_signal_connect(a.nav, "popped", cb(+[](AdwNavigationView *nav, AdwNavigationPage *page, gpointer) {
        if (g_object_get_data(G_OBJECT(nav), "replacing"))
            return;
        if (auto *args = static_cast<NavArgs *>(g_object_get_data(G_OBJECT(page), "nav-args"))) {
            NavArgs entry = *args;
            if (GtkScrolledWindow *sw = pageScroller(GTK_WIDGET(page)))   // LB-124: where Back left the page
                entry.a["scroll"] = std::to_string(gtk_adjustment_get_value(gtk_scrolled_window_get_vadjustment(sw)));
            app().forwardStack.push_back(entry);
        }
    }), nullptr);
    on(a.nav, "notify::visible-page", [] { syncSelection(); });
    // The window came to the front: a daemon that was upgraded underneath it is replaced now, never under the music.
    on(a.win, "notify::is-active", [] {
        if (!gtk_window_is_active(GTK_WINDOW(app().win)))
            return;
        JsonArray *zones = S().propArr("zones");
        for (guint i = 0; i < jlen(zones); ++i)
            if (const std::string s = jstr(jat(zones, i), "state"); s == "playing" || s == "loading")
                return;
        S().ipc().replaceOutdatedDaemon();
    });
    a.onNavigated = [] { syncSelection(); };

    // player
    a.player = new Player(a);
    adw_bottom_sheet_set_bottom_bar(a.sheet, a.player->bottomBar());
    adw_bottom_sheet_set_sheet(a.sheet, a.player->sheet());
    // The bottom bar floats over the content: keep the pages' ends (and back-to-top) above it.
    g_object_bind_property(a.sheet, "bottom-bar-height", a.split, "margin-bottom", G_BINDING_SYNC_CREATE);
    on(a.sheet, "notify::open", [] { app().player->sheetOpened(adw_bottom_sheet_get_open(app().sheet)); });

    // narrow windows: the sidebar collapses into an overlay, the mini player drops zone/volume
    AdwBreakpoint *bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 600sp"));
    GValue t = G_VALUE_INIT;
    g_value_init(&t, G_TYPE_BOOLEAN);
    g_value_set_boolean(&t, TRUE);
    adw_breakpoint_add_setter(bp, G_OBJECT(a.split), "collapsed", &t);
    g_value_set_boolean(&t, FALSE);
    adw_breakpoint_add_setter(bp, G_OBJECT(a.player->wideOnly()), "visible", &t);
    g_value_set_boolean(&t, TRUE);
    adw_breakpoint_add_setter(bp, G_OBJECT(a.player->narrowDot()), "visible", &t);
    g_value_unset(&t);
    // Style hook for phone widths: `.narrow .page-body` (tighter side margins) and the like.
    {
        static const char *narrowClasses[] = {"narrow", nullptr};
        GValue cls = G_VALUE_INIT;
        g_value_init(&cls, G_TYPE_STRV);
        g_value_set_boxed(&cls, narrowClasses);
        adw_breakpoint_add_setter(bp, G_OBJECT(a.split), "css-classes", &cls);
        g_value_unset(&cls);
    }
    adw_application_window_add_breakpoint(a.win, bp);
    // "Always show sidebar" (railStartsExpanded): whether the sidebar starts shown on wide windows.
    S().watch(a.split, "railStartsExpanded", [] {
        if (!adw_overlay_split_view_get_collapsed(app().split))
            adw_overlay_split_view_set_show_sidebar(app().split, S().propBool("railStartsExpanded", true));
    });

    // app actions
    addAction("fullscreen", [] { toggleFullscreen(); });
    addAction("settings", [] { app().go("settings"); });
    if (!S().arcMode())
        installYearOnRecord();
    addAction("shortcuts", [] { showShortcuts(); });
    addAction("about", [] { showAbout(); });
    addAction("about-roon", [] { openSettings("core"); });   // Roon's host menu "About": Settings on the Roon Server's page
    on(a.win, "notify::fullscreened", [] {
        GMenu *fs = g_shell.fullscreenSection;
        if (!fs)
            return;
        g_menu_remove(fs, 0);
        g_menu_insert(fs, 0, gtk_window_is_fullscreen(GTK_WINDOW(app().win)) ? "Exit full screen" : "Enter full screen", "app.fullscreen");
    });
    if (S().feature("bookmarks")) {
        addAction("add-bookmark", [] { addBookmarkDialog(); });
        addAction("manage-bookmarks", [] { manageBookmarksDialog(); });
    }
    addAction("new-playlist", [] { newPlaylist(); });
    if (S().feature("smartPlaylists"))
        addAction("new-smart-playlist", [] { newSmartPlaylist(); });
    addAction("new-playlist-folder", [] { newPlaylistFolder(""); });
    addAction("open-bookmark", {}, G_VARIANT_TYPE_STRING, [](GVariant *v) { openBookmark(g_variant_get_string(v, nullptr)); });
    a.bookmarksChanged = [] { rebuildBookmarksMenu(); };
    installShortcuts(a);
    installGlobalDialogs();
    installAlerts();
    installAddedToasts();
    installBookmarks();
    applyClientPrefs();
    if (S().feature("files"))
        installImportDrop(GTK_WIDGET(a.win));   // Roon's drag and drop import
    if (S().feature("coreAdmin"))
        followOnboarding();                      // SH-80, SH-81, SH-100

    // events
    S().watchMany(a.win, {"internalLink", "manualCoreHost"}, [] { updateFallback(); });
    S().onEvent(a.win, "message", [](JsonObject *m) { app().toast(jstr(m, "text")); });
    // ED-67: "Group alternate versions" opens the grouped album when it worked (callResult versionsGroup {ok, albumKey}), else says so
    {
        auto lastSeq = std::make_shared<gint64>(jint(S().propObj("callResult"), "seq", 0));
        S().watch(a.win, "callResult", [lastSeq] {
            JsonObject *r = S().propObj("callResult");
            if (!r || jstr(r, "call") != "versionsGroup" || jint(r, "seq", 0) <= *lastSeq)
                return;
            *lastSeq = jint(r, "seq", 0);
            if (jbool(r, "ok") && !jstr(r, "albumKey").empty())
                app().openAlbum(jstr(r, "albumKey"));
            else if (!jbool(r, "ok"))
                app().toast(jstr(r, "text").empty() ? "Couldn't group these albums." : jstr(r, "text"));
        }, false);
    }
    S().onEvent(a.win, "folderResolved", [](JsonObject *m) { app().openFolder(jstr(m, "location"), jstr(m, "path")); });
    S().onEvent(a.win, "playlistDeleted", [](JsonObject *m) {
        const NavArgs cur = app().current();
        if (cur.page == "playlist" && cur.get("oid") == jstr(m, "oid"))
            app().go("playlists");
    });
    S().onEvent(a.win, "open", [](JsonObject *m) {
        App &a = app();
        gtk_window_present(GTK_WINDOW(a.win));
        JsonObject *req = jobj(m, "req");
        if (!jstr(req, "album").empty()) {
            // SH-05: a shared track link opens its album with that track highlighted (win_main: highlight_track_id)
            if (!jstr(req, "highlightTrack").empty())
                a.go("album", {{"key", jstr(req, "album")}, {"highlight", jstr(req, "highlightTrack")}});
            else
                a.openAlbum(jstr(req, "album"));
        }
        else if (!jstr(req, "artist").empty()) a.openArtist(jstr(req, "artist"));
        else if (!jstr(req, "work").empty()) a.openWork(jstr(req, "work"));
        else if (!jstr(req, "playlist").empty()) a.openPlaylist(jstr(req, "playlist"));
        else if (!jstr(req, "search").empty()) a.go("search", {{"terms", jstr(req, "search")}});
        else {
            const std::string p = jstr(req, "page");
            if (p == "queue") a.openNowPlaying("queue");
            else if (p == "lyrics") a.openNowPlaying("lyrics");
            else if (p == "nowplaying") a.openNowPlaying("nowplaying");
            else if (p == "settings" || p == "extensions") a.go("settings");
            else if (!p.empty() && findPage(p)) a.go(p);
        }
    });

    a.go("home");
}

} // namespace loom::gtk
