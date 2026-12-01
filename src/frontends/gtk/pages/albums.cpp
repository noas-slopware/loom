// My Albums (DMS AlbumsPage.qml): "N of M albums", Play now split, one toolbar (Focus, favourites,
// the applied Focus values, Create Smart Playlist | sort, Filter), the Focus panel under it when
// open, and the paged cover grid.
#include "focus.h"
#include "lists.h"

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

JsonObject *view() { return S().propObj("albumsView"); }

GtkWidget *labelledToggle(const char *icon, const std::string &text, const std::string &tooltip)
{
    GtkWidget *b = gtk_toggle_button_new();
    GtkWidget *in = hbox(6);
    GtkWidget *ic = gtk_image_new_from_icon_name(icon);
    gtk_box_append(GTK_BOX(in), ic);
    gtk_box_append(GTK_BOX(in), label(text));
    gtk_button_set_child(GTK_BUTTON(b), in);
    gtk_widget_set_tooltip_text(b, tooltip.c_str());
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(b), "icon", ic);
    return b;
}

} // namespace

AdwNavigationPage *pageAlbums(const NavArgs &args)
{
    listsStyle();
    Page p = makePage(args, "My Albums", {false, 0});

    GtkWidget *bar = vbox(0);
    GtkWidget *tools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    setMargins(tools, 6, 18, 8, 18);
    gtk_box_append(GTK_BOX(bar), tools);
    GtkWidget *left = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(left), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(left), 8);
    gtk_widget_set_hexpand(left, TRUE);
    gtk_box_append(GTK_BOX(tools), left);
    GtkWidget *right = hbox(8);
    gtk_widget_set_valign(right, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(tools), right);

    adw_wrap_box_append(ADW_WRAP_BOX(left), playSplit("albums", [](const std::string &how) { S().call("playAlbumsView", J{{"how", how}}); }));
    GtkWidget *focusBtn = labelledToggle("pan-end-symbolic", "Focus", "Focus (Ctrl+G)");
    gtk_widget_set_name(focusBtn, "albums-focus-toggle");
    adw_wrap_box_append(ADW_WRAP_BOX(left), focusBtn);
    GtkWidget *fav = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(fav), "loom-heart-symbolic");
    gtk_widget_set_tooltip_text(fav, "Favorites only");
    gtk_widget_set_valign(fav, GTK_ALIGN_CENTER);
    adw_wrap_box_append(ADW_WRAP_BOX(left), fav);

    GtkWidget *sort = sortButton("albums");
    gtk_box_append(GTK_BOX(right), sort);
    GtkWidget *filterBtn = labelledToggle("edit-find-symbolic", "Filter", "Filter albums");
    gtk_box_append(GTK_BOX(right), filterBtn);

    // Filter: debounced, Escape closes it and clears the text.
    GtkWidget *entry = delayedEntry("Filter albums", 300, [](const std::string &t) { focus::changeView("filter", Jv(t)); });
    GtkWidget *eclamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(eclamp), 420);
    adw_clamp_set_child(ADW_CLAMP(eclamp), entry);
    GtkWidget *searchBar = gtk_search_bar_new();
    gtk_search_bar_set_child(GTK_SEARCH_BAR(searchBar), eclamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(searchBar), GTK_EDITABLE(entry));
    g_object_bind_property(filterBtn, "active", searchBar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    gtk_box_append(GTK_BOX(bar), searchBar);
    on(searchBar, "notify::search-mode-enabled", [searchBar, entry] {
        if (!gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(searchBar)) && gtk_editable_get_text(GTK_EDITABLE(entry))[0]) {
            delayedEntrySet(entry, "");
            focus::changeView("filter", Jv(""));
        }
    });

    GtkWidget *revealer = gtk_revealer_new();
    GtkWidget *panel = focus::panel();
    setMargins(panel, 0, 18, 8, 18);
    gtk_revealer_set_child(GTK_REVEALER(revealer), panel);
    gtk_box_append(GTK_BOX(bar), revealer);
    adw_toolbar_view_add_top_bar(p.toolbar, bar);

    // Focus open: the Core recomputes the columns' counts only while somebody watches.
    on(focusBtn, "toggled", [focusBtn, revealer] {
        const bool open = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(focusBtn));
        gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), open);
        gtk_image_set_from_icon_name(GTK_IMAGE(g_object_get_data(G_OBJECT(focusBtn), "icon")), open ? "pan-down-symbolic" : "pan-end-symbolic");
        S().call("watchFocus", J{{"on", open}});
    });
    // The Core recomputes the Focus counts only while the panel is open on the page you see.
    g_signal_connect(p.page, "hidden", cb(+[](AdwNavigationPage *, gpointer f) {
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(f)))
            S().call("watchFocus", J{{"on", false}});
    }), focusBtn);
    p.onShowing([focusBtn] {
        if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(focusBtn)))
            S().call("watchFocus", J{{"on", true}});
    });
    GtkShortcutController *sc = GTK_SHORTCUT_CONTROLLER(gtk_shortcut_controller_new());
    gtk_shortcut_controller_set_scope(sc, GTK_SHORTCUT_SCOPE_GLOBAL);
    gtk_shortcut_controller_add_shortcut(sc, gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_g, GDK_CONTROL_MASK),
                                         gtk_callback_action_new(+[](GtkWidget *, GVariant *, gpointer ud) -> gboolean {
        GtkWidget *btn = GTK_WIDGET(ud);
        if (!gtk_widget_get_mapped(btn))
            return FALSE;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(btn)));
        return TRUE;
    }, focusBtn, nullptr)));
    gtk_widget_add_controller(GTK_WIDGET(p.page), GTK_EVENT_CONTROLLER(sc));
    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(fav), "upd", updating, +[](gpointer d) { delete static_cast<bool *>(d); });
    on(fav, "toggled", [fav, updating] {
        if (!*updating)
            focus::changeView("favorites", Jv(bool(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(fav)))));
    });

    p.onLayout(tools, [tools, right](bool narrow) {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(tools), narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
        gtk_widget_set_halign(right, narrow ? GTK_ALIGN_START : GTK_ALIGN_END);
    });

    // The grid.
    GtkWidget *grid = cellGrid("albums", CellOptions{false, 168, true, "album"});
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), grid);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *stack = stateStack(sw, statusPage("media-optical-cd-audio-symbolic", "No albums", "Nothing in your library matches this view."));
    p.setContent(stack, GTK_SCROLLED_WINDOW(sw));

    // "777 albums" / "25 of 777 albums": the library's count (home stats or the last unnarrowed total).
    auto *libraryTotal = new int(0);
    g_object_set_data_full(G_OBJECT(stack), "total", libraryTotal, +[](gpointer d) { delete static_cast<int *>(d); });
    auto *chipWidgets = new std::vector<GtkWidget *>;
    g_object_set_data_full(G_OBJECT(left), "chips", chipWidgets, +[](gpointer d) { delete static_cast<std::vector<GtkWidget *> *>(d); });
    auto update = [p, stack, left, fav, updating, libraryTotal, chipWidgets] {
        Model *m = S().model("albums");
        JsonObject *v = view();
        const auto f = focus::applied();
        const bool narrowed = !f.empty() || jbool(v, "favorites") || !jstr(v, "filter").empty();
        if (!narrowed && m->total > 0)
            *libraryTotal = m->total;
        const int all = *libraryTotal > 0 ? *libraryTotal : int(jint(jobj(S().propObj("home"), "stats"), "albums", 0));
        const std::string sub = narrowed && all > 0 ? std::to_string(m->total) + " of " + std::to_string(all) + " albums" : std::to_string(m->total) + " albums";
        p.setTitle("My Albums", m->known ? sub : "");
        stateSet(stack, m->count() > 0 ? "content" : m->known && !m->loading ? "empty" : "loading");
        *updating = true;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(fav), jbool(v, "favorites"));
        gtk_button_set_icon_name(GTK_BUTTON(fav), jbool(v, "favorites") ? "loom-heart-filled-symbolic" : "loom-heart-symbolic");
        *updating = false;
        for (GtkWidget *w : *chipWidgets)
            adw_wrap_box_remove(ADW_WRAP_BOX(left), w);
        chipWidgets->clear();
        for (size_t i = 0; i < f.size(); ++i) {
            GtkWidget *c = focus::chip(i);
            adw_wrap_box_append(ADW_WRAP_BOX(left), c);
            chipWidgets->push_back(c);
        }
        if (!f.empty()) {
            GtkWidget *smart = gtk_button_new_with_label("Create Smart Playlist");
            gtk_widget_add_css_class(smart, "flat");
            gtk_widget_set_valign(smart, GTK_ALIGN_CENTER);
            onClick(smart, [] { focus::smartPlaylist(); });
            adw_wrap_box_append(ADW_WRAP_BOX(left), smart);
            chipWidgets->push_back(smart);
        }
    };
    S().watchModel(stack, "albums", [update](const ModelChange &) { update(); });
    S().watchMany(stack, {"albumsView", "home"}, update);
    if (args.get("focus") == "1")
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(focusBtn), TRUE);
    return p.page;
}

} // namespace loom::gtk
