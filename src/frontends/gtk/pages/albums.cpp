// My Albums (DMS AlbumsPage.qml): "N of M albums", Play now split, one toolbar (Focus, favourites,
// the applied Focus values, Create Smart Playlist | sort, Filter), the Focus panel under it when
// open, and the paged cover grid.
#include "focus.h"
#include "lists.h"
#include "../menus.h"
#include "../selection.h"

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

JsonObject *view() { return S().propObj("albumsView"); }

} // namespace

AdwNavigationPage *pageAlbums(const NavArgs &args)
{
    listsStyle();
    Page p = makePage(args, "My Albums", {false, 0});

    GtkWidget *empty = statusPage("media-optical-cd-audio-symbolic", "No albums", "Nothing in your library matches this view.");
    focus::BarSpec spec;
    spec.page = "albums";
    spec.noun = "albums";
    spec.play = spec.focus = spec.heart = true;
    spec.end = {sortButton("albums")};
    spec.empty = empty;
    spec.emptyBase = "Nothing in your library matches this view.";
    adw_toolbar_view_add_top_bar(p.toolbar, focus::browserBar(p, spec));

    // Multi-select (Roon's selection bar): a header toggle, checks on the covers and the bar at the bottom.
    auto *sel = new Selection;
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    auto rowFor = [](const std::string &oid) -> JsonObject * {
        Model *m = S().model("albums");
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i); r && jstr(r, "oid") == oid)
                return r;
        return nullptr;
    };
    sel->allIds = [] {
        std::vector<std::string> v;
        Model *m = S().model("albums");
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i))
                v.push_back(jstr(r, "oid"));
        return v;
    };
    SelectionTarget target;
    target.kind = "album";
    target.row = rowFor;
    target.menu = [rowFor](GtkWidget *anchor, const std::string &oid) {
        J hint{{"context", "grid"}};
        if (JsonObject *r = rowFor(oid)) {
            hint.set("title", jstr(r, "title")).set("subtitle", jstr(r, "artist")).set("image", jstr(r, "image"));
            if (!jstr(r, "key").empty())
                hint.set("albumKey", jstr(r, "key"));
        }
        openItemMenu(anchor, "album", oid, hint);
    };
    librarySelectionActions(*sel, target);
    GtkWidget *toggle = gtk_toggle_button_new();
    gtk_button_set_icon_name(GTK_BUTTON(toggle), "selection-mode-symbolic");
    gtk_widget_set_name(toggle, "select-toggle");
    gtk_widget_set_tooltip_text(toggle, "Select albums");
    adw_header_bar_pack_end(ADW_HEADER_BAR(p.header), toggle);
    GtkWidget *bar = sel->bar();
    adw_toolbar_view_add_bottom_bar(p.toolbar, bar);
    adw_toolbar_view_set_reveal_bottom_bars(p.toolbar, FALSE);
    AdwToolbarView *toolbar = p.toolbar;
    sel->modeChanged = [toggle, toolbar](bool on) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(toggle), on);
        adw_toolbar_view_set_reveal_bottom_bars(toolbar, on);
    };
    on(toggle, "toggled", [toggle, sel] { sel->setOn(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(toggle))); });
    onDestroy(p.widget(), [sel] { sel->modeChanged = nullptr; });

    // The grid.
    CellOptions cellOpts{false, 168, true, "album"};
    cellOpts.select = sel;
    cellOpts.selectRole = "oid";
    GtkWidget *grid = cellGrid("albums", cellOpts);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), grid);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *stack = stateStack(sw, empty);
    p.setContent(stack, GTK_SCROLLED_WINDOW(sw));

    // "777 albums" / "25 of 777 albums": the library's count (home stats or the last unnarrowed total).
    auto *libraryTotal = new int(0);
    g_object_set_data_full(G_OBJECT(stack), "total", libraryTotal, +[](gpointer d) { delete static_cast<int *>(d); });
    auto update = [p, stack, libraryTotal] {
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
    };
    S().watchModel(stack, "albums", [update](const ModelChange &) { update(); });
    S().watchMany(stack, {"albumsView", "home"}, update);
    return p.page;
}

} // namespace loom::gtk
