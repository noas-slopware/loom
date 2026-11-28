// My Artists, My Composers (classical-only switch) and a genre's artists: grids of round cells.
#include "pages.h"

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

// Count and sort on one row; on a phone the sort wraps under the count (whose text needs the width).
GtkWidget *bar(std::initializer_list<GtkWidget *> start, std::initializer_list<GtkWidget *> end)
{
    GtkWidget *row = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(row), 8);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(row), 4);
    setMargins(row, 6, 18, 6, 18);
    for (GtkWidget *w : start) {
        gtk_widget_set_hexpand(w, TRUE);
        adw_wrap_box_append(ADW_WRAP_BOX(row), w);
    }
    for (GtkWidget *w : end) {
        gtk_widget_set_halign(w, GTK_ALIGN_END);
        adw_wrap_box_append(ADW_WRAP_BOX(row), w);
    }
    return row;
}
} // namespace

AdwNavigationPage *pageArtists(const NavArgs &args)
{
    return gridPage(args, "My Artists", "artists", "artists", CellOptions{true, 150, false, "artist"},
                    statusPage("avatar-default-symbolic", "No artists"), [] { S().fetchRows("artists", 0, 125); },
                    bar({}, {sortButton("artists")})).page;
}

AdwNavigationPage *pageComposers(const NavArgs &args)
{
    // Roon: "4 of 879 composers · Show all composers" on one line, the switch an inline link.
    GtkWidget *count = gtk_label_new(nullptr);
    gtk_widget_add_css_class(count, "dim-label");
    gtk_label_set_xalign(GTK_LABEL(count), 0.0f);

    auto toggle = [] { S().setSetting("composersClassicalOnly", Jv(!S().propBool("composersClassicalOnly", true))); };
    g_signal_connect(count, "activate-link", cb(+[](GtkLabel *, const char *, gpointer ud) -> gboolean {
        (*static_cast<std::function<void()> *>(ud))();
        return TRUE;
    }), new std::function<void()>(toggle));
    GtkWidget *empty = statusPage("loom-composer-symbolic", "", "", "Show all composers", toggle);
    Page p = gridPage(args, "My Composers", "library:composers", "", CellOptions{true, 150, false, "composer"}, empty,
                      [] { S().fetchRows("library:composers", 0, 125); }, bar({count}, {sortButton("composers")}));
    auto update = [p, count, empty] {
        const bool classical = S().propBool("composersClassicalOnly", true);
        Model *m = S().model("library:composers");
        JsonObject *c = S().propObj("composerCounts");
        p.setTitle(classical ? "My Classical Composers" : "My Composers");
        const std::string n = fmtThousands(m->count());
        const std::string text = classical && jhas(c, "all") ? n + " of " + fmtThousands(jint(c, "all", 0)) + " composers" : n + " composers";
        const std::string link = classical ? "Show all composers" : "Show only classical composers";
        gtk_label_set_markup(GTK_LABEL(count), (esc(text) + " · <a href=\"loom://toggle\">" + esc(link) + "</a>").c_str());
        adw_status_page_set_title(ADW_STATUS_PAGE(empty), classical ? "You don't have any classical composers" : "You don't have any composers in your library");
        if (GtkWidget *b = adw_status_page_get_child(ADW_STATUS_PAGE(empty)))
            gtk_widget_set_visible(b, classical);
    };
    S().watchMany(count, {"composersClassicalOnly", "composerCounts"}, update);
    S().watchModel(count, "library:composers", [update](const ModelChange &) { update(); });
    return p.page;
}

AdwNavigationPage *pageGenreArtists(const NavArgs &args)
{
    const std::string name = args.get("name");
    return gridPage(args, name, "library:genreArtists", "artists", CellOptions{true, 150, false, "artist"},
                    statusPage("avatar-default-symbolic", "No artists in your library for this genre."), [name] { S().call("genreArtists", J{{"name", name}}); }).page;
}

} // namespace loom::gtk
