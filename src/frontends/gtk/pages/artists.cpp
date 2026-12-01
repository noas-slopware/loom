// My Artists, My Composers (classical-only switch) and a genre's artists: grids of round cells.
#include "pages.h"

#include "focus.h"

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

} // namespace

// The count line under the toolbar (composers: with the classical-only switch inline).
static GtkWidget *countRow(GtkWidget *count)
{
    GtkWidget *row = hbox(0);
    setMargins(row, 0, 18, 6, 18);
    gtk_box_append(GTK_BOX(row), count);
    return row;
}

AdwNavigationPage *pageArtists(const NavArgs &args)
{
    GtkWidget *empty = statusPage("avatar-default-symbolic", "No artists");
    Page p = gridPage(args, "My Artists", "artists", "artists", CellOptions{true, 150, false, "artist"}, empty, [] { S().fetchRows("artists", 0, 125); });
    focus::BarSpec spec{"artists", "artists", true, true, true, {sortButton("artists")}, empty, ""};
    adw_toolbar_view_add_top_bar(p.toolbar, focus::browserBar(p, spec));
    return p.page;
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
                      [] { S().fetchRows("library:composers", 0, 125); });
    focus::BarSpec spec{"composers", "composers", true, true, true, {sortButton("composers")}, nullptr, ""};
    adw_toolbar_view_add_top_bar(p.toolbar, focus::browserBar(p, spec));
    adw_toolbar_view_add_top_bar(p.toolbar, countRow(count));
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
