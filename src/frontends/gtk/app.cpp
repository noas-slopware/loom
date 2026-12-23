#include "app.h"

#include "pages/pages.h"
#include "pages/settings.h"
#include "player.h"
#include "sandbox.h"
#include "yearonrecord.h"

#include "base/HostEnvironment.h"

#include <glib/gstdio.h>

#include <cstdlib>

namespace loom::gtk {

static App *g_app = nullptr;
App &app() { return *g_app; }

App::App(backend::Kind kind)
    : art(kind == backend::Kind::Arcd ? "loom-gtk-arc" : "loom-gtk")   // Loom and Loom ARC can run at the same time
{
    if (kind == backend::Kind::Arcd)
        store.setArcMode();
    g_app = this;
    state = g_key_file_new();
    gchar *path = g_build_filename(g_get_user_config_dir(), configFolder(), "state.ini", nullptr);
    g_key_file_load_from_file(state, path, G_KEY_FILE_KEEP_COMMENTS, nullptr);
    g_free(path);
    store.watch(nullptr, "artBase", [this] { art.setArtBase(store.propStr("artBase")); }, false);
}

void App::saveState()
{
    gchar *dir = g_build_filename(g_get_user_config_dir(), configFolder(), nullptr);
    g_mkdir_with_parents(dir, 0700);
    gchar *path = g_build_filename(dir, "state.ini", nullptr);
    g_key_file_save_to_file(state, path, nullptr);
    g_free(path);
    g_free(dir);
}

// --- NavArgs ---
std::string NavArgs::toJson() const
{
    J args;
    for (const auto &[k, v] : a)
        args.set(k.c_str(), v);
    return J{{"page", page}, {"args", args}}.text();
}

NavArgs NavArgs::fromJson(const std::string &text)
{
    NavArgs out;
    JsonNode *n = jsonParse(text);
    JsonObject *o = jobj(n);
    out.page = jstr(o, "page");
    if (JsonObject *args = jobj(o, "args")) {
        GList *members = json_object_get_members(args);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            out.a[k] = jstr(json_object_get_member(args, k));
        }
        g_list_free(members);
    }
    if (n)
        json_node_unref(n);
    return out;
}

// --- bookmarks ---
std::vector<App::Bookmark> App::bookmarks() const
{
    std::vector<Bookmark> out;
    gchar *text = g_key_file_get_string(state, "bookmarks", "list", nullptr);
    JsonNode *n = jsonParse(text ? text : "");
    g_free(text);
    JsonArray *arr = jarr(n);
    for (guint i = 0; i < jlen(arr); ++i) {
        JsonObject *o = jat(arr, i);
        JsonNode *nav = jmember(o, "nav");
        out.push_back({jstr(o, "name"), NavArgs::fromJson(jsonText(nav))});
    }
    if (n)
        json_node_unref(n);
    return out;
}

void App::setBookmarks(const std::vector<Bookmark> &list)
{
    std::vector<Jv> items;
    for (const auto &b : list) {
        JsonNode *nav = jsonParse(b.args.toJson());
        items.emplace_back(J{{"name", b.name}, {"nav", Jv(nav)}});
    }
    const std::string text = jsonText(Jv::array(items).node());
    g_key_file_set_string(state, "bookmarks", "list", text.c_str());
    saveState();
    if (bookmarksChanged)
        bookmarksChanged();
}

// --- navigation ---
bool App::isRootPage(const std::string &page) const
{
    const PageDef *d = findPage(page);
    return d && d->root;
}

bool App::isServicePage(const std::string &page) const
{
    return hasPrefix(page, "service:") || page == "servicemore" || page == "servicegenre";
}

// LB-124 page memory: the scrolled window of a page that holds the longest content (its scroll position travels with the
// history entry, so Forward puts it back where Back left it; filter, Focus and selection live in the page and in loomd's views).
GtkScrolledWindow *pageScroller(GtkWidget *w)
{
    if (!w)
        return nullptr;
    if (GTK_IS_SCROLLED_WINDOW(w)) {
        GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
        if (gtk_adjustment_get_upper(adj) > gtk_adjustment_get_page_size(adj) + 1)
            return GTK_SCROLLED_WINDOW(w);
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkScrolledWindow *s = pageScroller(c))
            return s;
    return nullptr;
}

void App::navigate(const NavArgs &args)
{
    if (args.page == "settings") {   // Settings is a dialog, not a page
        openSettings(args.get("where"));
        return;
    }
    const PageDef *def = findPage(args.page);
    if (!def || !nav)
        return;
    closeYearOnRecord();
    if (!navigatingForward)
        forwardStack.clear();
    if (sheet && adw_bottom_sheet_get_open(sheet))
        adw_bottom_sheet_set_open(sheet, FALSE);
    // A root page (Home, Albums, ...) that is already the bottom of the stack with the same arguments is shown again as it is,
    // not built anew: the sidebar's Home threw the page away and built it, with all its pictures, on every click (#20).
    if (def->root) {
        GListModel *stack = adw_navigation_view_get_navigation_stack(nav);
        if (g_list_model_get_n_items(stack) > 0) {
            auto *bottom = ADW_NAVIGATION_PAGE(g_list_model_get_item(stack, 0));
            const auto *ra = static_cast<const NavArgs *>(g_object_get_data(G_OBJECT(bottom), "nav-args"));
            const bool same = ra && ra->page == args.page && ra->a == args.a;
            if (same) {
                g_object_set_data(G_OBJECT(nav), "replacing", GINT_TO_POINTER(1));   // like replace: no Forward entries
                adw_navigation_view_pop_to_page(nav, bottom);
                g_object_set_data(G_OBJECT(nav), "replacing", GINT_TO_POINTER(0));
            }
            g_object_unref(bottom);
            g_object_unref(stack);
            if (same) {
                if (split && adw_overlay_split_view_get_collapsed(split))
                    adw_overlay_split_view_set_show_sidebar(split, FALSE);
                if (onNavigated)
                    onNavigated();
                return;
            }
        } else {
            g_object_unref(stack);
        }
    }
    AdwNavigationPage *p = def->make(args);
    if (def->root) {
        g_object_set_data(G_OBJECT(nav), "replacing", GINT_TO_POINTER(1));
        adw_navigation_view_replace(nav, &p, 1);
        g_object_set_data(G_OBJECT(nav), "replacing", GINT_TO_POINTER(0));
    } else {
        adw_navigation_view_push(nav, p);
    }
    if (split && adw_overlay_split_view_get_collapsed(split))
        adw_overlay_split_view_set_show_sidebar(split, FALSE);
    if (onNavigated)
        onNavigated();
    // Forward: the page was scrolled to `scroll` when Back left it; wait (a few tries, 250 ms apart) for its content to be tall enough
    if (navigatingForward && !args.get("scroll").empty()) {
        struct Restore {
            GtkWidget *page;
            double y;
            int tries;
        };
        auto *r = new Restore{GTK_WIDGET(p), std::atof(args.get("scroll").c_str()), 12};
        g_object_add_weak_pointer(G_OBJECT(p), reinterpret_cast<gpointer *>(&r->page));
        g_timeout_add(250, +[](gpointer d) -> gboolean {
            auto *r = static_cast<Restore *>(d);
            bool done = r->page == nullptr || --r->tries <= 0;
            if (r->page) {
                if (GtkScrolledWindow *sw = pageScroller(r->page)) {
                    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(sw);
                    if (gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj) >= r->y - 1) {
                        gtk_adjustment_set_value(adj, r->y);
                        done = true;
                    }
                }
            }
            if (done) {
                if (r->page)
                    g_object_remove_weak_pointer(G_OBJECT(r->page), reinterpret_cast<gpointer *>(&r->page));
                delete r;
                return G_SOURCE_REMOVE;
            }
            return G_SOURCE_CONTINUE;
        }, r);
    }
}

void App::back()
{
    if (sheet && adw_bottom_sheet_get_open(sheet)) {
        adw_bottom_sheet_set_open(sheet, FALSE);
        return;
    }
    if (nav)
        adw_navigation_view_pop(nav);
}

void App::forward()
{
    if (forwardStack.empty())
        return;
    NavArgs next = forwardStack.back();
    forwardStack.pop_back();
    navigatingForward = true;
    navigate(next);
    navigatingForward = false;
}

NavArgs App::current() const
{
    if (!nav)
        return {};
    AdwNavigationPage *p = adw_navigation_view_get_visible_page(nav);
    if (!p)
        return {};
    if (auto *a = static_cast<NavArgs *>(g_object_get_data(G_OBJECT(p), "nav-args")))
        return *a;
    return {};
}

std::string App::currentTitle() const
{
    AdwNavigationPage *p = nav ? adw_navigation_view_get_visible_page(nav) : nullptr;
    const char *t = p ? adw_navigation_page_get_title(p) : nullptr;
    return t ? t : "";
}

void App::refreshCurrent()
{
    const NavArgs cur = current();
    if (!isServicePage(cur.page))
        return;
    store.call("refreshShelves");
    if (!isRootPage(cur.page)) {
        g_object_set_data(G_OBJECT(nav), "replacing", GINT_TO_POINTER(1));
        adw_navigation_view_pop(nav);
        g_object_set_data(G_OBJECT(nav), "replacing", GINT_TO_POINTER(0));
    }
    navigatingForward = true;
    navigate(cur);
    navigatingForward = false;
}

void App::openUri(const std::string &uri)
{
    // Test runs (screenshots, scripted steps, --dry-run, a mock loomd, LOOM_NO_EXTERNAL) never leave the sandbox: the link
    // is only logged.
    if (!shot.out.empty() || !shot.page.empty() || store.ipc().dryRun() || store.ipc().socketName().find("mock") != std::string::npos
        || std::getenv("LOOM_NO_EXTERNAL")) {
        g_printerr("loom-gtk: openUri (not opened in a test run): %s\n", uri.c_str());
        return;
    }
    if (sandboxBlocks(uri))
        return;
    if (const std::string appDir = base::appImageDir(); !appDir.empty()) {
        std::vector<std::string> vars = base::hostEnvironment(appDir);
        std::vector<gchar *> env;
        for (std::string &v : vars)
            env.push_back(v.data());
        env.push_back(nullptr);
        gchar *argv[] = {const_cast<gchar *>("xdg-open"), const_cast<gchar *>(uri.c_str()), nullptr};
        if (g_spawn_async(nullptr, argv, env.data(), G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr))
            return;
    }
    GtkUriLauncher *l = gtk_uri_launcher_new(uri.c_str());
    gtk_uri_launcher_launch(l, win ? GTK_WINDOW(win) : nullptr, nullptr, nullptr, nullptr);
    g_object_unref(l);
}

void App::restart()
{
    // A screenshot, mock or dry run never launches anything, it only quits (the same guard as openUri).
    const bool testRun = !shot.out.empty() || !shot.page.empty() || store.ipc().dryRun() || store.ipc().socketName().find("mock") != std::string::npos
                         || std::getenv("LOOM_NO_EXTERNAL") || sandboxed();
    if (testRun)
        g_printerr("loom-gtk: BLOCKED restart (test run)\n");
    else
        relaunch = true;   // main() starts the new instance once this one has let go of its application id
    g_application_quit(G_APPLICATION(gapp));
}

void App::spawnSelf()
{
    gchar *self = g_file_read_link("/proc/self/exe", nullptr);
    std::vector<gchar *> argv{self ? self : const_cast<gchar *>("loom-gtk")};
    for (auto &a : launchArgs)
        argv.push_back(const_cast<gchar *>(a.c_str()));
    argv.push_back(nullptr);
    g_spawn_async(nullptr, argv.data(), nullptr, G_SPAWN_SEARCH_PATH, nullptr, nullptr, nullptr, nullptr);
    g_free(self);
}

bool App::activateLink(const std::string &uri)
{
    if (hasPrefix(uri, "loom://")) {
        const std::string rest = uri.substr(7);
        const size_t slash = rest.find('/');
        const std::string kind = rest.substr(0, slash);
        std::string key;
        if (slash != std::string::npos) {
            gchar *u = g_uri_unescape_string(rest.substr(slash + 1).c_str(), nullptr);
            key = u ? u : "";
            g_free(u);
        }
        if (kind == "album")
            openAlbum(key);
        else if (kind == "artist")
            openArtist(key);
        else if (kind == "artistoid")
            openArtistByOid(key);
        else if (kind == "work")
            openWork(key);
        else if (kind == "playlist")
            openPlaylist(key);
        else if (kind == "genre")
            openGenre(key);
        else if (kind == "tag")
            openTag(key);
        else if (kind == "search")
            go("search", {{"terms", key}});
        else if (!kind.empty())
            go(kind);
        return true;
    }
    if (hasPrefix(uri, "http://") || hasPrefix(uri, "https://")) {
        openUri(uri);
        return true;
    }
    return false;
}

// --- shell services ---
void App::toast(const std::string &text)
{
    AdwToastOverlay *where = toasts;
    if (AdwDialog *d = win ? adw_application_window_get_visible_dialog(win) : nullptr)   // a dialog that shows its own (withDialogToasts)
        if (gpointer own = g_object_get_data(G_OBJECT(d), "toasts"))
            where = ADW_TOAST_OVERLAY(own);
    if (where && !text.empty()) {
        AdwToast *t = adw_toast_new(text.c_str());
        adw_toast_set_use_markup(t, FALSE);
        if (where != toasts)   // in a dialog they answer its buttons: the last press counts
            adw_toast_overlay_dismiss_all(where);
        adw_toast_overlay_add_toast(where, t);
    }
}

void App::present(AdwDialog *dialog) { adw_dialog_present(dialog, win ? GTK_WIDGET(win) : nullptr); }

void App::openNowPlaying(const std::string &page)
{
    if (player && !page.empty())
        player->select(page);
    if (sheet)
        adw_bottom_sheet_set_open(sheet, TRUE);
}

void App::closeNowPlaying()
{
    if (sheet)
        adw_bottom_sheet_set_open(sheet, FALSE);
}

void App::toggleNowPlaying()
{
    if (sheet)
        adw_bottom_sheet_set_open(sheet, !adw_bottom_sheet_get_open(sheet));
}

void App::search() { go("search"); }

} // namespace loom::gtk
