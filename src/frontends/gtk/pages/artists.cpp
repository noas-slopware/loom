// My Artists, My Composers (classical-only switch) and a genre's artists: grids of round cells.
#include "pages.h"
#include "../spacing.h"

#include "focus.h"
#include "../selection.h"

namespace loom::gtk {

namespace {
Store &S() { return app().store; }

} // namespace

// The count line under the toolbar (composers: with the classical-only switch inline).
static GtkWidget *countRow(GtkWidget *count)
{
    GtkWidget *row = hbox(0);
    gutterMargins(row, 0, sp::s);   // on the page gutter (a phone's 12 too)
    gtk_box_append(GTK_BOX(row), count);
    return row;
}

// Roon's selection bar over a grid of people (My Artists, My Composers): the toggle, checks on the avatars, the bar at the bottom.
static Selection *peopleSelection(const char *surface, const char *kind, const char *model, const char *page, CellOptions &cell)
{
    auto *sel = new Selection;
    sel->surface = surface;
    sel->kind = kind;
    sel->page = page;
    sel->context = "grid";
    const std::string modelId = model;
    sel->total = [modelId] { return S().model(modelId)->total; };
    sel->allIds = [modelId] {
        std::vector<std::string> v;
        Model *m = S().model(modelId);
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i))
                v.push_back(jstr(r, "oid"));
        return v;
    };
    sel->singleHint = [modelId, kind = std::string(kind)](const std::string &oid) {
        J hint{{"context", "grid"}};
        Model *m = S().model(modelId);
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i); r && jstr(r, "oid") == oid)
                hint.set("title", jstr(r, "name")).set("image", jstr(r, "image"));
        return hint;
    };
    cell.select = sel;
    cell.selectRole = "oid";
    return sel;
}

static void ownSelection(const Page &p, Selection *sel, const char *tip)
{
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    attachSelection(p, *sel, tip);
}

AdwNavigationPage *pageArtists(const NavArgs &args)
{
    GtkWidget *empty = statusPage("avatar-default-symbolic", "No artists");
    CellOptions cell{true, 168, false, "artist"};
    Selection *sel = peopleSelection("artists", "artist", "artists", "artists", cell);
    Page p = gridPage(args, "My Artists", "artists", "artists", cell, empty, [] { S().fetchRows("artists", 0, 125); });
    ownSelection(p, sel, "Select artists");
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
    CellOptions cell{true, 168, false, "composer"};
    Selection *sel = peopleSelection("composers", "composer", "library:composers", "composers", cell);
    Page p = gridPage(args, "My Composers", "library:composers", "", cell, empty, [] { S().fetchRows("library:composers", 0, 125); });
    ownSelection(p, sel, "Select composers");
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
    return gridPage(args, name, "library:genreArtists", "artists", CellOptions{true, 168, false, "artist"},
                    statusPage("avatar-default-symbolic", "No artists in your library for this genre."), [name] { S().call("genreArtists", J{{"name", name}}); }).page;
}

} // namespace loom::gtk
