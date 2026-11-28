// loom-gtk: native GNOME frontend for Loom (GTK4 + libadwaita), talking to loomd over IPC v1.
// Screenshot CLI (renders without touching the Core): --page <id> [--key <k>] [--scroll <px>]
// [--delay <ms>] [--dark] --screenshot <out.png>. --page nowplaying|queue|lyrics|credits opens the
// Now Playing sheet on that tab.
#include "app.h"
#include "pages/browse.h"
#include "pages/focus.h"
#include "pages/pages.h"
#include "pages/settings.h"
#include "player.h"
#include "menus.h"
#include "shell.h"

#include <adwaita.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace loom::gtk;

namespace {

// --key "<key>#<tab>": after the page opens, show that tab of its AdwViewStack.
std::string g_shotTab;

AdwViewStack *findTabStack(GtkWidget *w, const std::string &tab)
{
    if (!w)
        return nullptr;
    if (ADW_IS_VIEW_STACK(w) && adw_view_stack_get_child_by_name(ADW_VIEW_STACK(w), tab.c_str()))
        return ADW_VIEW_STACK(w);
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (AdwViewStack *s = findTabStack(c, tab))
            return s;
    return nullptr;
}

GtkScrolledWindow *findScroller(GtkWidget *w)
{
    if (!w || !gtk_widget_get_mapped(w))
        return nullptr;
    if (GTK_IS_SCROLLED_WINDOW(w)) {
        GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
        if (gtk_adjustment_get_upper(adj) > gtk_adjustment_get_page_size(adj) + 1)
            return GTK_SCROLLED_WINDOW(w);
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkScrolledWindow *s = findScroller(c))
            return s;
    return nullptr;
}

// LOOM_GTK_DEBUG_MIN=1: before the shot, list the widgets that ask for more width than the window.
void dumpWide(GtkWidget *w, int limit, int depth)
{
    int mn = 0, nat = 0;
    gtk_widget_measure(w, GTK_ORIENTATION_HORIZONTAL, -1, &mn, &nat, nullptr, nullptr);
    if (mn > limit) {
        const char *cls = "";
        char **classes = gtk_widget_get_css_classes(w);
        std::string all;
        for (char **c = classes; c && *c; ++c)
            all += std::string(".") + *c;
        g_strfreev(classes);
        g_printerr("%*s%s%s min=%d\n", depth, "", G_OBJECT_TYPE_NAME(w), all.c_str(), mn);
        (void)cls;
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        dumpWide(c, limit, depth + 1);
}

GtkWidget *g_shotPop = nullptr;

// --key "<key>|open=<hook>": the page's own hook opens a popover or state after it is shown
// (pageShotHooks); the popover is saved next to the shot.
GtkWidget *findSearchEntry(GtkWidget *w)
{
    if (!w)
        return nullptr;
    if (GTK_IS_SEARCH_ENTRY(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *e = findSearchEntry(c))
            return e;
    return nullptr;
}

// Screenshot fixture "popmenu:<page>:<n>": open the n-th (0-based) menu button of that page.
GtkWidget *nthMenuButton(GtkWidget *w, int &n)
{
    if (!w)
        return nullptr;
    if (GTK_IS_MENU_BUTTON(w) && gtk_widget_get_mapped(w) && n-- == 0)
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *b = nthMenuButton(c, n))
            return b;
    return nullptr;
}

GtkWidget *openPopover(GtkWidget *w)
{
    if (!w)
        return nullptr;
    if (GTK_IS_POPOVER(w) && gtk_widget_get_visible(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *p = openPopover(c))
            return p;
    return nullptr;
}

void shotNavigate(App &a)
{
    const std::string &p = a.shot.page;
    std::string k = a.shot.key, hook;
    if (const size_t bar = k.find("open="); bar != std::string::npos) {
        hook = k.substr(bar + 5);
        k = bar > 0 ? k.substr(0, bar - 1) : "";
    }
    static bool hookScheduled = false;
    if (!hook.empty() && !hookScheduled) {
        hookScheduled = true;
        g_timeout_add(2600, +[](gpointer u) -> gboolean {
            auto *name = static_cast<std::string *>(u);
            auto &hooks = pageShotHooks();
            auto it = hooks.find(*name);
            if (it != hooks.end())
                g_shotPop = it->second();
            else
                g_printerr("no shot hook %s\n", name->c_str());
            return G_SOURCE_REMOVE;
        }, new std::string(hook));
    }
    if (p == "folder") {
        JsonObject *root = a.store.model("list:folderRoots")->row(0);
        if (!root) {
            a.store.call("loadList", J{{"name", "folders"}});
            a.store.ensureRows("list:folderRoots", 0, 1);
            g_timeout_add(400, +[](gpointer u) -> gboolean {
                shotNavigate(*static_cast<App *>(u));
                return G_SOURCE_REMOVE;
            }, &a);
            return;
        }
        a.openFolder(jstr(root, "location"), k);
        return;
    }
    if (p == "servicemore") {
        // key: <method>/<kind>/<title>
        const size_t c1 = k.find('/'), c2 = k.find('/', c1 + 1);
        if (c1 != std::string::npos && c2 != std::string::npos) {
            J spec{{"service", "tidal"}, {"method", k.substr(0, c1)}, {"kind", k.substr(c1 + 1, c2 - c1 - 1)}, {"title", k.substr(c2 + 1)}};
            a.go("servicemore", {{"spec", spec.text()}});
        }
        return;
    }
    if (p == "servicegenre") {
        const bool mood = k == "mood";
        JsonObject *r = a.store.model(mood ? "shelf:tidal/GetMoods" : "shelf:tidal/GetGenres")->row(0);
        a.go("servicegenre", {{"spec", J{{"service", "tidal"}, {"kind", mood ? "mood" : "genre"}, {"name", r ? jstr(r, "title") : "Blues"}, {"path", r ? jstr(r, "path") : ""}}.text()}});
        return;
    }
    if (p == "nowplaying" || p == "queue" || p == "lyrics" || p == "credits" || p == "review" || p == "bio" || p == "composition") {
        a.openNowPlaying(p);
        return;
    }
    if (p == "album" || p == "artist" || p == "work" || p == "playlist" || p == "genre" || p == "tag" || p == "folder") {
        std::string key = k;
        if (key.empty()) {
            const char *model = p == "album" ? "albums" : p == "artist" ? "artists" : p == "work" ? "library:works" : nullptr;
            if (model) {
                key = jstr(a.store.model(model)->row(0), "key");
                if (key.empty()) {
                    // The paged model has no rows yet: ask for them and try again shortly.
                    a.store.ensureRows(model, 0, 1);
                    g_timeout_add(400, +[](gpointer u) -> gboolean {
                        shotNavigate(*static_cast<App *>(u));
                        return G_SOURCE_REMOVE;
                    }, &a);
                    return;
                }
            }
            if (p == "playlist")
                key = jstr(a.store.propArr("playlistRows") ? jat(a.store.propArr("playlistRows"), 0) : nullptr, "oid");
            if (p == "genre")
                key = "Electronic";
        }
        if (p == "album") a.openAlbum(key);
        else if (p == "artist") a.openArtist(key);
        else if (p == "work") a.openWork(key);
        else if (p == "playlist") a.openPlaylist(key);
        else if (p == "genre") a.openGenre(key);
        else if (p == "tag") a.openTag(key);
        return;
    }
    // Shell fixtures: popovers and dialogs (nothing in them is pressed).
    if (p == "settings") { openSettings(k); return; }
    if (p == "customize") { openNpCustomize(); return; }
    if (p == "settingsdialog") {   // fixtures: the dialogs Settings opens (nothing in them is pressed)
        if (k == "profile") sui::profileDialog(nullptr);
        else if (k == "profileEdit") sui::profileDialog(jat(a.store.propArr("profiles"), 0));
        else if (k == "raatflector") sui::raatflectorDialog();
        else if (k == "address") {
            sui::PromptOptions o;
            o.heading = "Find your Roon Core";
            o.body = "Enter your Roon Core's IP address or hostname (for example, a Tailscale IP like 100.x.y.z).";
            o.confirm = "Connect";
            sui::prompt(o);
        } else if (k == "forget") sui::confirm("Forget pairing?", "Loom stays unpaired until you enable it again in Roon under Settings, Extensions.", "Forget", true, [] {});
        return;
    }
    if (p == "zones") { a.player->popupZones(); return; }
    if (p == "volume") { a.player->popupVolume(); return; }
    if (p == "zonesettings") { openZoneSettings(); return; }
    if (p == "sleep") { openSleepTimer(); return; }
    if (p == "displays") { openDisplays(); return; }
    if (p == "dsp") { openDsp(); return; }
    if (p == "shortcuts") { showShortcuts(); return; }
    if (p == "about") { showAbout(); return; }
    if (p == "bookmarks") { manageBookmarksDialog(); return; }
    if (p == "tidal") { a.go("service:tidal", {{"section", k}}); return; }
    if (p == "trackmenu" || p == "albummenu") {
        // Open the first album, then its first track's (or the album's) ⋯ menu once it is there.
        const std::string key = jstr(a.store.model("albums")->row(0), "key");
        if (key.empty()) {
            a.store.ensureRows("albums", 0, 1);
            g_timeout_add(400, +[](gpointer u) -> gboolean {
                shotNavigate(*static_cast<App *>(u));
                return G_SOURCE_REMOVE;
            }, &a);
            return;
        }
        a.openAlbum(key);
        g_timeout_add(2500, +[](gpointer u) -> gboolean {
            auto *a = static_cast<App *>(u);
            JsonObject *al = a->store.propObj("album");
            GtkWidget *anchor = GTK_WIDGET(a->player->bottomBar());
            if (a->shot.page == "albummenu")
                openItemMenu(anchor, "album", "", J{{"title", jstr(al, "title")}, {"subtitle", jstr(al, "artist")}, {"image", jstr(al, "image")}});
            else if (JsonObject *t = jat(jarr(al, "tracks"), 0))
                openItemMenu(anchor, "track", jstr(t, "oid"), J{{"title", jstr(t, "title")}, {"context", "album"}});
            return G_SOURCE_REMOVE;
        }, &a);
        return;
    }
    if (p == "search") {
        // key "~text": open the empty page and type the text after a moment (the live flow).
        if (!k.empty() && k[0] == '~') {
            a.go("search");
            g_timeout_add(1500, +[](gpointer u) -> gboolean {
                auto *app_ = static_cast<App *>(u);
                if (GtkWidget *e = findSearchEntry(GTK_WIDGET(adw_navigation_view_get_visible_page(app_->nav))))
                    gtk_editable_set_text(GTK_EDITABLE(e), app_->shot.key.c_str() + 1);
                return G_SOURCE_REMOVE;
            }, &a);
            return;
        }
        const size_t bar = k.find('|');   // "terms|section": a view-all page
        a.go("search", {{"terms", k.substr(0, bar)}, {"section", bar == std::string::npos ? std::string() : k.substr(bar + 1)}});
        return;
    }
    if (p == "genrealbums" || p == "genreartists") {
        a.go(p, {{"name", k}});
        return;
    }
    if (p == "genreeditor") {
        a.openGenre(k);
        openGenreEditor(k);
        return;
    }
    if (p == "popmenu") {   // key "page:n"
        const size_t c = k.find('.');
        a.go(k.substr(0, c));
        g_timeout_add(2500, +[](gpointer u) -> gboolean {
            auto *app_ = static_cast<App *>(u);
            const std::string &key = app_->shot.key;
            int n = key.find('.') == std::string::npos ? 0 : std::atoi(key.c_str() + key.find('.') + 1);
            if (GtkWidget *b = nthMenuButton(GTK_WIDGET(adw_navigation_view_get_visible_page(app_->nav)), n))
                gtk_menu_button_popup(GTK_MENU_BUTTON(b));
            return G_SOURCE_REMOVE;
        }, &a);
        return;
    }
    if (p == "focusmore" || p == "smartplaylist") {   // Focus dialogs over My Albums
        a.go("albums", {{"focus", "1"}});
        g_timeout_add(1500, +[](gpointer u) -> gboolean {
            auto *app_ = static_cast<App *>(u);
            if (app_->shot.page == "smartplaylist") {
                focus::smartPlaylist();
                return G_SOURCE_REMOVE;
            }
            JsonArray *cols = app_->store.propArr("focusColumns");
            for (guint i = 0; i < jlen(cols); ++i)
                if (jstr(jat(cols, i), "id") == app_->shot.key)
                    focus::openMore(jat(cols, i));
            return G_SOURCE_REMOVE;
        }, &a);
        return;
    }
    if (p == "albums" && !k.empty()) {   // key "focus": the Focus panel open
        a.go("albums", {{"focus", "1"}});
        return;
    }
    if (findPage(p))
        a.go(p);
}

} // namespace

int main(int argc, char **argv)
{
    auto *a = new App();
    std::vector<char *> gtkArgv{argv[0]};
    for (int i = 1; i < argc; ++i) {
        auto arg = [&](const char *name) { return std::strcmp(argv[i], name) == 0 && i + 1 < argc; };
        if (arg("--socket"))
            a->store.ipc().setSocketName(argv[++i]);
        else if (std::strcmp(argv[i], "--dry-run") == 0)
            a->store.ipc().setDryRun(true);
        else if (arg("--page"))
            a->shot.page = argv[++i];
        else if (arg("--key")) {
            a->shot.key = argv[++i];
            if (size_t h = a->shot.key.find('#'); h != std::string::npos) {
                g_shotTab = a->shot.key.substr(h + 1);
                a->shot.key.resize(h);
            }
        }
        else if (arg("--screenshot"))
            a->shot.out = argv[++i];
        else if (arg("--delay"))
            a->shot.delayMs = std::max(200, std::atoi(argv[++i]));
        else if (arg("--scroll"))
            a->shot.scrollY = std::max(0, std::atoi(argv[++i]));
        else if (std::strcmp(argv[i], "--dark") == 0)
            a->shot.dark = true;
        else
            gtkArgv.push_back(argv[i]);
    }
    int gtkArgc = int(gtkArgv.size());

    a->gapp = adw_application_new(a->shot.out.empty() ? "codes.noa.LoomGtk" : nullptr,
                                  a->shot.out.empty() ? G_APPLICATION_DEFAULT_FLAGS : G_APPLICATION_NON_UNIQUE);
    g_signal_connect(a->gapp, "activate", cb(+[](GtkApplication *, gpointer ud) {
        auto *a = static_cast<App *>(ud);
        if (a->win) {
            gtk_window_present(GTK_WINDOW(a->win));
            return;
        }
        if (a->shot.dark)
            adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_FORCE_DARK);
        else if (!a->shot.out.empty())
            adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_FORCE_LIGHT);
        buildShell(*a);
        a->store.start();
        gtk_window_present(GTK_WINDOW(a->win));
        if (!a->shot.page.empty()) {
            g_timeout_add(guint(a->shot.delayMs / 3), +[](gpointer u) -> gboolean {
                shotNavigate(*static_cast<App *>(u));
                return G_SOURCE_REMOVE;
            }, a);
        }
        if (!g_shotTab.empty()) {
            g_timeout_add(guint(std::max(300, a->shot.delayMs - 2500)), +[](gpointer u) -> gboolean {
                auto *a = static_cast<App *>(u);
                if (AdwViewStack *s = findTabStack(GTK_WIDGET(adw_navigation_view_get_visible_page(a->nav)), g_shotTab))
                    adw_view_stack_set_visible_child_name(s, g_shotTab.c_str());
                return G_SOURCE_REMOVE;
            }, a);
        }
        if (a->shot.scrollY > 0) {
            g_timeout_add(guint(std::max(300, a->shot.delayMs - 700)), +[](gpointer u) -> gboolean {
                auto *a = static_cast<App *>(u);
                GtkWidget *root = adw_bottom_sheet_get_open(a->sheet) ? a->player->sheet() : GTK_WIDGET(adw_navigation_view_get_visible_page(a->nav));
                if (GtkWidget *dlg = settingsDialogWidget())
                    root = dlg;
                if (GtkScrolledWindow *sw = findScroller(root))
                    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(sw), a->shot.scrollY);
                return G_SOURCE_REMOVE;
            }, a);
        }
        if (!a->shot.out.empty()) {
            g_timeout_add(guint(a->shot.delayMs), +[](gpointer u) -> gboolean {
                auto *a = static_cast<App *>(u);
                GtkWidget *w = GTK_WIDGET(a->win);
                if (std::getenv("LOOM_GTK_DEBUG_MIN")) {
                    dumpWide(w, gtk_widget_get_width(w) - 40, 0);
                    g_printerr("bottom-bar-height=%d split margin=%d split h=%d win h=%d\n", adw_bottom_sheet_get_bottom_bar_height(a->sheet),
                               gtk_widget_get_margin_bottom(GTK_WIDGET(a->split)), gtk_widget_get_height(GTK_WIDGET(a->split)), gtk_widget_get_height(w));
                }
                GdkPaintable *paintable = gtk_widget_paintable_new(w);
                const int width = std::max(1, gtk_widget_get_width(w)), height = std::max(1, gtk_widget_get_height(w));
                GtkSnapshot *snap = gtk_snapshot_new();
                gdk_paintable_snapshot(paintable, snap, width, height);
                if (GskRenderNode *node = gtk_snapshot_free_to_node(snap)) {
                    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, float(width), float(height));
                    if (GdkTexture *tex = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(a->win)), node, &bounds)) {
                        gdk_texture_save_to_png(tex, a->shot.out.c_str());
                        g_object_unref(tex);
                    }
                    gsk_render_node_unref(node);
                }
                g_object_unref(paintable);
                // Popovers are their own surfaces: save the open one next to the window shot.
                GtkWidget *pop = a->shot.page == "popmenu" ? openPopover(GTK_WIDGET(a->win)) : a->shot.page == "zones" ? a->player->zonePopover() : a->shot.page == "volume" ? a->player->volumePopover()
                               : (a->shot.page == "trackmenu" || a->shot.page == "albummenu") ? lastItemMenu() : g_shotPop;
                if (pop && gtk_widget_get_visible(pop)) {
                    const int pw = std::max(1, gtk_widget_get_width(pop)), ph = std::max(1, gtk_widget_get_height(pop));
                    GdkPaintable *pp = gtk_widget_paintable_new(pop);
                    GtkSnapshot *ps = gtk_snapshot_new();
                    gdk_paintable_snapshot(pp, ps, pw, ph);
                    if (GskRenderNode *node = gtk_snapshot_free_to_node(ps)) {
                        graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, float(pw), float(ph));
                        if (GdkTexture *tex = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(pop)), node, &bounds)) {
                            std::string out = a->shot.out;
                            out = out.substr(0, out.size() - 4) + "-popover.png";
                            gdk_texture_save_to_png(tex, out.c_str());
                            g_object_unref(tex);
                        }
                        gsk_render_node_unref(node);
                    }
                    g_object_unref(pp);
                }
                g_application_quit(G_APPLICATION(a->gapp));
                return G_SOURCE_REMOVE;
            }, a);
        }
    }), a);
    const int rc = g_application_run(G_APPLICATION(a->gapp), gtkArgc, gtkArgv.data());
    a->store.ipc().stop();
    return rc;
}
