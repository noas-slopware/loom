// Bookmarks as Roon keeps them: on the Core, per user, shared with every Roon client of that Core (prop `bookmarks`,
// docs/ipc-protocol.md "Shell services" and "Bookmarks: Roon's page data"). A page Roon knows is saved with Roon's own type
// (bookmarkAddPage) so Roon opens it too; a Loom-only page is a `loom:<page>` bookmark with the page's arguments. Opening one
// asks the Core where it points (bookmarkOpen) behind Roon's "Loading..." spinner, "Error loading saved page" when it fails.
// Also here: the navigation stack is saved per Core and comes back at the next start (GMS_save_blobs / GMS_restore_blobs).
// Without Core bookmarks (an old Core) the local list of app.cpp stays in use.
#include "shell.h"
#include "spacing.h"

#include "muse.h"
#include "pages/pages.h"
#include "pages/settings.h"
#include "widgets.h"

#include <adwaita.h>

#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

bool coreSupported() { return jbool(S().propObj("bookmarks"), "supported"); }

// Loom page -> Roon's page for bookmarkAddPage (plain pages without data).
std::string roonPage(const NavArgs &a)
{
    static const std::map<std::string, std::string> plain{
        {"home", "home"},           {"discover", "explore"},  {"albums", "albums"},     {"artists", "artists"},   {"composers", "composers"},
        {"compositions", "works"},  {"tracks", "tracks"},     {"tags", "tags"},         {"history", "history"},   {"liveradio", "radio"},
        {"myliveradio", "radioLibrary"}, {"folders", "folders"}, {"genres", "genres"}, {"playlists", "playlists"}};
    if (auto it = plain.find(a.page); it != plain.end())
        return it->second;
    if (hasPrefix(a.page, "service:")) {
        const std::string id = a.page.substr(8);
        if (id == "tidal" || id == "qobuz" || id == "kkbox" || id == "nugs")
            return id;
    }
    return {};
}

GtkWidget *g_spinner = nullptr;   // win_spinner while a bookmark resolves
std::string g_waitingFor;

void closeSpinner()
{
    if (g_spinner)
        adw_dialog_force_close(ADW_DIALOG(g_spinner));
    g_spinner = nullptr;
}

void navigateTarget(JsonObject *t)
{
    App &a = app();
    const std::string page = jstr(t, "page");
    if (jbool(t, "failed") || !jbool(t, "restorable", true)) {
        a.toast("Error loading saved page");
        return;
    }
    static const std::map<std::string, std::string> back{
        {"home", "home"},       {"explore", "discover"},  {"albums", "albums"},   {"artists", "artists"},     {"composers", "composers"},
        {"works", "compositions"}, {"tracks", "tracks"},  {"tags", "tags"},       {"history", "history"},     {"radio", "liveradio"},
        {"radioLibrary", "myliveradio"}, {"folders", "folders"}, {"genres", "genres"}, {"playlists", "playlists"}, {"listenLater", "listenlater"}};
    if (auto it = back.find(page); it != back.end()) {
        a.go(it->second);
        return;
    }
    if (page == "tidal" || page == "qobuz" || page == "kkbox" || page == "nugs")
        a.go("service:" + page);
    else if (page == "search")
        a.go("search", {{"terms", jstr(t, "terms")}});
    else if (page == "genre")
        a.openGenre(jstr(t, "genre"));
    else if (page == "album")
        a.openAlbum(jstr(t, "key"));
    else if (page == "artist")
        jstr(t, "key").empty() ? a.openArtistByOid(jstr(t, "oid")) : a.openArtist(jstr(t, "key"));
    else if (page == "work")   // SH-07: a composition bookmark opens the work page by its key (bookmarkOpen.key)
        jstr(t, "key").empty() ? a.toast("Error loading saved page") : a.openWork(jstr(t, "key"));
    else if (page == "playlist" || page == "mix")
        a.openPlaylist(jstr(t, "oid"));
    else if (page == "tag")
        a.openTag(jstr(t, "oid"));
    else if (page == "folder")
        a.openFolder(jstr(t, "locationId"), jstr(t, "relativePath"));
    else if (page == "queue")
        a.openNowPlaying("queue");
    else if (page == "nowPlaying")
        a.openNowPlaying("nowplaying");
    else if (page == "settings")
        openSettings();
    else if (page == "dsp")
        openMuse();
    else
        a.toast("Error loading saved page");
}

// --- the navigation stack across restarts ------------------------------------------------------------------------------------
std::string stackKey()
{
    std::string id = S().propStr("coreId");
    for (char &c : id)
        if (!g_ascii_isalnum(c))
            c = '_';
    return "stack_" + id;
}

bool g_restoring = false;

void saveStack()
{
    App &a = app();
    if (g_restoring || !a.nav || S().propStr("coreId").empty() || !a.shot.out.empty())
        return;
    GListModel *stack = adw_navigation_view_get_navigation_stack(a.nav);
    std::vector<Jv> pages;
    for (guint i = 0; i < g_list_model_get_n_items(stack); ++i) {
        GObject *p = G_OBJECT(g_list_model_get_item(stack, i));
        if (auto *args = static_cast<NavArgs *>(g_object_get_data(p, "nav-args")))
            pages.emplace_back(jsonParse(args->toJson()));
        g_object_unref(p);
    }
    g_object_unref(stack);
    const std::string text = jsonText(J{{"version", 1}, {"screens", Jv::array(pages)}}.node());
    g_key_file_set_string(a.state, "navigation", stackKey().c_str(), text.c_str());
    a.saveState();
}

} // namespace

// ============================================================================================================================
std::vector<BookmarkEntry> bookmarkEntries()
{
    std::vector<BookmarkEntry> out;
    if (coreSupported()) {
        JsonArray *items = jarr(S().propObj("bookmarks"), "items");
        for (guint i = 0; i < jlen(items); ++i)
            out.push_back({jstr(jat(items, i), "id"), jstr(jat(items, i), "name"), int(i)});
        return out;
    }
    const auto local = app().bookmarks();
    for (size_t i = 0; i < local.size(); ++i)
        out.push_back({std::to_string(i), local[i].name, int(i)});
    return out;
}

void openBookmark(const std::string &id)
{
    if (!coreSupported()) {
        const auto local = app().bookmarks();
        const size_t i = size_t(std::atoi(id.c_str()));
        if (i < local.size())
            app().navigate(local[i].args);
        return;
    }
    JsonArray *items = jarr(S().propObj("bookmarks"), "items");
    for (guint i = 0; i < jlen(items); ++i) {
        JsonObject *b = jat(items, i);
        if (jstr(b, "id") != id)
            continue;
        const std::string type = jstr(b, "type");
        if (hasPrefix(type, "loom:")) {   // a Loom page: its own arguments
            NavArgs n;
            n.page = type.substr(5);
            if (JsonObject *d = jobj(b, "data")) {
                GList *members = json_object_get_members(d);
                for (GList *m = members; m; m = m->next)
                    n.a[static_cast<const char *>(m->data)] = jstr(d, static_cast<const char *>(m->data));
                g_list_free(members);
            }
            app().navigate(n);
            return;
        }
    }
    g_waitingFor = id;
    S().call("bookmarkOpen", J{{"id", id}});
    closeSpinner();
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_can_close(d, TRUE);
    adw_dialog_set_content_width(d, 240);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::xl);
    GtkWidget *spin = adw_spinner_new();
    gtk_widget_set_size_request(spin, 40, 40);
    gtk_box_append(GTK_BOX(box), spin);
    gtk_box_append(GTK_BOX(box), label("Loading...", {"heading"}, 0.5f));
    adw_dialog_set_child(d, box);
    g_spinner = GTK_WIDGET(d);
    on(d, "closed", [] {
        g_spinner = nullptr;
        g_waitingFor.clear();
    });
    app().present(d);
}

void addBookmarkNamed(const std::string &name)
{
    App &a = app();
    const NavArgs cur = a.current();
    if (!coreSupported()) {
        auto list = a.bookmarks();
        list.push_back({name.empty() ? std::string("Bookmark") : name, cur});
        a.setBookmarks(list);
        a.toast("Bookmark added");
        return;
    }
    if (const std::string rp = roonPage(cur); !rp.empty()) {
        S().call("bookmarkAddPage", J{{"name", name}, {"page", rp}});
        return;
    }
    if (cur.page == "search" && !cur.get("terms").empty()) {
        S().call("bookmarkAddPage", J{{"name", name}, {"page", "search"}, {"terms", cur.get("terms")}});
        return;
    }
    if (cur.page == "genre") {
        S().call("bookmarkAddPage", J{{"name", name}, {"page", "genre"}, {"genre", cur.get("name")}});
        return;
    }
    std::string oid;
    if (cur.page == "album")
        oid = jstr(S().propObj("album"), "oid");
    else if (cur.page == "artist")
        oid = jstr(S().propObj("artist"), "oid");
    else if (cur.page == "playlist")
        oid = cur.get("oid");
    if (!oid.empty() && (cur.page == "album" || cur.page == "artist" || cur.page == "playlist")) {
        S().call("bookmarkAddPage", J{{"name", name}, {"page", cur.page}, {"oid", oid}});
        return;
    }
    J data;
    for (const auto &[k, v] : cur.a)
        data.set(k.c_str(), v);
    S().call("bookmarkAdd", J{{"name", name}, {"type", "loom:" + cur.page}, {"data", data}});
}

// Roon's dialog_rename_bookmark: Save / Cancel, "Enter a name for your bookmark" under an empty name.
void renameBookmarkDialog(const std::string &id, const std::string &current)
{
    AdwDialog *d = adw_alert_dialog_new("Rename", nullptr);
    GtkWidget *box = vbox(sp::s);
    GtkWidget *entry = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(entry), current.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Bookmark name");
    gtk_widget_set_name(entry, "bookmark-rename-entry");
    GtkWidget *err = label("Enter a name for your bookmark", {"error", "caption"});
    gtk_widget_set_visible(err, FALSE);
    gtk_box_append(GTK_BOX(box), entry);
    gtk_box_append(GTK_BOX(box), err);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "save", "Save", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "save", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "save");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    // An empty name keeps the dialog open with Roon's message.
    adw_alert_dialog_set_prefer_wide_layout(ADW_ALERT_DIALOG(d), FALSE);
    auto check = [entry, err, d] {
        const bool empty = std::string(gtk_editable_get_text(GTK_EDITABLE(entry))).find_first_not_of(" \t") == std::string::npos;
        gtk_widget_set_visible(err, empty);
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "save", !empty);
    };
    on(entry, "changed", check);
    check();
    g_object_set_data_full(G_OBJECT(d), "id", g_strdup(id.c_str()), g_free);
    g_object_set_data(G_OBJECT(d), "entry", entry);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "save") != 0)
            return;
        const std::string name = gtk_editable_get_text(GTK_EDITABLE(g_object_get_data(G_OBJECT(dlg), "entry")));
        const std::string bid = static_cast<const char *>(g_object_get_data(G_OBJECT(dlg), "id"));
        if (coreSupported()) {
            S().call("bookmarkRename", J{{"id", bid}, {"name", name}});
        } else {
            auto l = app().bookmarks();
            const size_t i = size_t(std::atoi(bid.c_str()));
            if (i < l.size()) {
                l[i].name = name;
                app().setBookmarks(l);
            }
        }
    }), nullptr);
    app().present(d);
    gtk_widget_grab_focus(entry);
}

// Roon's dialog_manage_bookmarks: a check per row (Ctrl+A all, Ctrl+D none), the name, "Rename", a drag handle; the delete bar
// shows with a selection; "You don't have any bookmarks" when the list is empty.
void manageBookmarks()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Bookmarks");
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_valign(list, GTK_ALIGN_START);
    gtk_widget_set_name(list, "bookmarks-list");
    GtkWidget *empty = statusPage("user-bookmarks-symbolic", "You don't have any bookmarks");
    gtk_box_append(GTK_BOX(box), list);
    gtk_box_append(GTK_BOX(box), empty);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    // the delete bar
    GtkWidget *bar = gtk_action_bar_new();
    GtkWidget *count = label("", {"heading"});
    gtk_action_bar_pack_start(GTK_ACTION_BAR(bar), count);
    GtkWidget *del = gtk_button_new_with_label("Delete");
    addClasses(del, {"destructive-action"});
    gtk_widget_set_name(del, "bookmarks-delete");
    gtk_action_bar_pack_end(GTK_ACTION_BAR(bar), del);
    gtk_action_bar_set_revealed(GTK_ACTION_BAR(bar), FALSE);
    adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), bar);
    adw_dialog_set_child(d, tv);

    auto selected = std::make_shared<std::set<std::string>>();
    auto rebuild = std::make_shared<std::function<void()>>();
    auto syncBar = [selected, bar, count] {
        gtk_action_bar_set_revealed(GTK_ACTION_BAR(bar), !selected->empty());
        gtk_label_set_text(GTK_LABEL(count), (std::to_string(selected->size()) + " selected").c_str());
    };
    *rebuild = [list, empty, selected, syncBar, rebuild] {
        clearChildren(list);
        const auto entries = bookmarkEntries();
        std::set<std::string> still;
        for (const auto &e : entries)
            if (selected->count(e.id))
                still.insert(e.id);
        *selected = still;
        gtk_widget_set_visible(list, !entries.empty());
        gtk_widget_set_visible(empty, entries.empty());
        for (size_t i = 0; i < entries.size(); ++i) {
            const BookmarkEntry e = entries[i];
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), e.name.c_str());
            gtk_widget_set_name(row, ("bookmark-row-" + std::to_string(i)).c_str());
            GtkWidget *check = gtk_check_button_new();
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), selected->count(e.id) > 0);
            gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
            gtk_widget_set_name(check, ("bookmark-check-" + std::to_string(i)).c_str());
            on(check, "toggled", [check, e, selected, syncBar] {
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
                    selected->insert(e.id);
                else
                    selected->erase(e.id);
                syncBar();
            });
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
            GtkWidget *ren = gtk_button_new_with_label("Rename");
            addClasses(ren, {"flat"});
            gtk_widget_set_valign(ren, GTK_ALIGN_CENTER);
            gtk_widget_set_name(ren, ("bookmark-rename-" + std::to_string(i)).c_str());
            onClick(ren, [e] { renameBookmarkDialog(e.id, e.name); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), ren);
            GtkWidget *handle = sui::dragHandle();
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), handle);
            sui::makeReorderable(row, handle, int(i), [](int from, int to) { moveBookmark(from, to); });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        syncBar();
    };
    onClick(del, [selected, rebuild] {
        if (selected->empty())
            return;
        if (coreSupported()) {
            std::vector<std::string> ids(selected->begin(), selected->end());
            S().call("bookmarkDelete", J{{"ids", Jv::strings(ids)}});
        } else {
            auto l = app().bookmarks();
            std::vector<App::Bookmark> keep;
            for (size_t i = 0; i < l.size(); ++i)
                if (!selected->count(std::to_string(i)))
                    keep.push_back(l[i]);
            app().setBookmarks(keep);
        }
        selected->clear();
        (*rebuild)();
    });
    // Ctrl+A selects every bookmark, Ctrl+D none
    GtkEventController *keys = gtk_shortcut_controller_new();
    auto addKey = [keys](const char *accel, std::function<void()> fn) {
        auto *f = new std::function<void()>(std::move(fn));
        GtkShortcutAction *act = gtk_callback_action_new(+[](GtkWidget *, GVariant *, gpointer ud) -> gboolean {
            (*static_cast<std::function<void()> *>(ud))();
            return TRUE;
        }, f, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
        gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(keys), gtk_shortcut_new(gtk_shortcut_trigger_parse_string(accel), act));
    };
    addKey("<Control>a", [selected, rebuild] {
        for (const auto &e : bookmarkEntries())
            selected->insert(e.id);
        (*rebuild)();
    });
    addKey("<Control>d", [selected, rebuild] {
        selected->clear();
        (*rebuild)();
    });
    gtk_widget_add_controller(GTK_WIDGET(d), keys);
    g_object_set_data(G_OBJECT(d), "loom-bookmarks", GINT_TO_POINTER(1));
    S().watch(list, "bookmarks", [rebuild] { (*rebuild)(); });
    if (!coreSupported()) {
        auto prev = app().bookmarksChanged;
        (void)prev;
    }
    g_object_set_data_full(G_OBJECT(list), "rebuild", new std::shared_ptr<std::function<void()>>(rebuild),
                           +[](gpointer p) { delete static_cast<std::shared_ptr<std::function<void()>> *>(p); });
    app().present(d);
}

void moveBookmark(int from, int to)
{
    auto entries = bookmarkEntries();
    if (from < 0 || to < 0 || size_t(from) >= entries.size() || size_t(to) >= entries.size() || from == to)
        return;
    if (coreSupported()) {
        std::vector<std::string> ids;
        for (const auto &e : entries)
            ids.push_back(e.id);
        const std::string moved = ids[size_t(from)];
        ids.erase(ids.begin() + from);
        ids.insert(ids.begin() + to, moved);
        S().call("bookmarkMove", J{{"ids", Jv::strings(ids)}});
        return;
    }
    auto l = app().bookmarks();
    const auto moved = l[size_t(from)];
    l.erase(l.begin() + from);
    l.insert(l.begin() + to, moved);
    app().setBookmarks(l);
}

void installBookmarks()
{
    App &a = app();
    // bookmarkOpen answers: go there (or say it failed)
    S().watch(a.win, "bookmarkOpen", [] {
        JsonObject *t = S().propObj("bookmarkOpen");
        if (!t || g_waitingFor.empty() || jstr(t, "id") != g_waitingFor)
            return;
        g_waitingFor.clear();
        J copy(t);
        closeSpinner();
        navigateTarget(copy.obj());
    }, false);
    S().watch(a.win, "bookmarks", [] {
        if (app().bookmarksChanged)
            app().bookmarksChanged();
    }, false);
    // the stack, saved on every move and put back once per run when the Core is there
    on(a.nav, "notify::visible-page", [] { saveStack(); });
    if ((!a.shot.page.empty() || !a.shot.out.empty()) && !g_getenv("LOOM_GTK_TEST_RESTORE"))
        return;   // test runs open the page they are asked for (LOOM_GTK_TEST_RESTORE=1 tests the restore itself)
    auto *done = new bool(false);
    S().watchMany(a.win, {"internalLink", "coreId"}, [done] {
        if (*done || S().propStr("internalLink") != "connected" || S().propStr("coreId").empty())
            return;
        *done = true;
        gchar *text = g_key_file_get_string(app().state, "navigation", stackKey().c_str(), nullptr);
        JsonNode *n = jsonParse(text ? text : "");
        g_free(text);
        JsonArray *screens = jarr(jobj(n), "screens");
        // an unknown version or no file: "going home instead" (home is already there)
        if (jint(jobj(n), "version", 0) == 1 && jlen(screens) > 0) {
            g_restoring = true;
            bool first = true;
            for (guint i = 0; i < jlen(screens); ++i) {
                NavArgs args = NavArgs::fromJson(jsonText(json_array_get_element(screens, i)));
                const PageDef *def = findPage(args.page);
                if (!def || args.page == "settings")
                    break;
                if (first && !def->root)
                    app().go("home");
                first = false;
                app().navigate(args);
            }
            g_restoring = false;
        }
        if (n)
            json_node_unref(n);
    });
}

} // namespace loom::gtk
