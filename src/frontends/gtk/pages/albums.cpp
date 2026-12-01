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

    // The grid.
    GtkWidget *grid = cellGrid("albums", CellOptions{false, 168, true, "album"});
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
