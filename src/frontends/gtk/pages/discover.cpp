// Discover (Roon's Home > Discover): shelves Roon builds from the library, from prop `discover`
// (docs/ipc-protocol.md "Discover"): who was born today, what came out in the past week, a blast from your past,
// styles and decades, hot tracks. The page asks for the data when it opens and lets go of it when it closes.
#include "browse.h"
#include "pages.h"

#include "../menus.h"

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// Every row of a shelf by kind; titles are Roon's where it has them, the rest are plain.
GtkWidget *albumShelf(const std::string &title, JsonArray *rows) { return albumsShelf(title, rows); }

GtkWidget *peopleWithLines(const std::string &title, JsonArray *rows, const char *lineField)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf(title);
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        auto *cell = new AlbumCell(CellOptions{true, 150, false, "artist"});
        cell->set(r);
        const std::string line = lineField ? jstr(r, lineField) : std::string();
        const std::string year = jstr(r, "year");   // the performer's birth year, when the Core has one
        if (!line.empty() || !year.empty())
            cell->setLines(line, year);
        s.add(cell->widget());
    }
    return s.root;
}

// Genres and decades: photo tiles (style, decade) that open the genre or My Albums narrowed to the decade.
GtkWidget *tilesShelf(const std::string &title, JsonArray *rows, bool decades)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(12);
    gtk_box_append(GTK_BOX(box), sectionHeader(title));
    TileGrid grid = tileGrid([decades](const std::string &name) {
        if (!decades) {
            app().openGenre(name);
            return;
        }
        // "1980s": My Albums with the decade of the Focus panel applied
        const int year = std::atoi(name.c_str());
        S().setProp("albumsView", J{{"focus", Jv::array({J{{"column", "decade"}, {"id", std::to_string(year)}, {"text", name}, {"exclude", false}}})},
                                    {"favorites", false}, {"filter", ""}});
        app().go("albums");
    });
    std::vector<std::array<std::string, 3>> out;
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        const std::string name = decades ? jstr(r, "decade") : jstr(r, "genre");
        out.push_back({name, decades ? jstr(r, "image") : jstr(r, "genreImage"), decades ? std::string() : jstr(r, "decade")});
    }
    grid.set(out);
    gtk_box_append(GTK_BOX(box), grid.widget);
    return box;
}

GtkWidget *labelsShelf(const std::string &title, JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf(title);
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        const std::string name = jstr(r, "label").empty() ? jstr(r, "title") : jstr(r, "label");
        GtkWidget *b = gtk_button_new();
        gtk_widget_add_css_class(b, "card");
        gtk_widget_set_name(b, ("discover-label-" + std::to_string(i)).c_str());
        GtkWidget *in = vbox(6);
        setMargins(in, 10);
        gtk_box_append(GTK_BOX(in), cover(jstr(r, "image"), 120));
        GtkWidget *l = label(name, {"heading"}, 0.5f);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 14);
        gtk_box_append(GTK_BOX(in), l);
        gtk_button_set_child(GTK_BUTTON(b), in);
        // a label has no page of its own: My Albums narrowed by its name
        onClick(b, [name] {
            S().setProp("albumsView", J{{"focus", Jv::array({})}, {"favorites", false}, {"filter", name}});
            app().go("albums");
        });
        s.add(b);
    }
    return s.root;
}

GtkWidget *hotTracks(const std::string &title, JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(12);
    gtk_box_append(GTK_BOX(box), sectionHeader(title));
    GtkWidget *list = boxedList();
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (jstr(r, "subtitle").empty() ? jstr(r, "artist") : jstr(r, "subtitle")).c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(r, "image"), 40));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(jstr(r, "length"), {"dim-label", "numeric"}));
        GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
        J held(r);
        onClick(more, [more, held] { trackMenuFor(more, held.obj(), ""); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), more);
        onContextMenu(row, [row, held](double x, double y) { atPointer(row, x, y, [&] { trackMenuFor(row, held.obj(), ""); }); });
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string oid = jstr(r, "oid");
        setRowActivate(row, [oid] { S().call("trackAction", J{{"oid", oid}, {"action", "now"}}); });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_box_append(GTK_BOX(box), list);
    return box;
}

std::string pastTitle(JsonObject *first)
{
    return jstr(first, "period") == "month" ? "Released in the past month" : "Released in the past week";
}

} // namespace

AdwNavigationPage *pageDiscover(const NavArgs &args)
{
    browseStyle();
    Page p = makePage(args, "Discover", {true, 1200});
    GtkWidget *holder = vbox(32);
    gtk_box_append(GTK_BOX(p.body), holder);
    p.onShowing([] { S().call("discoverLoad", J()); });
    onDestroy(p.widget(), [] { S().call("discoverClear"); });
    auto render = [p, holder] {
        clearChildren(holder);
        JsonObject *d = S().propObj("discover");
        if (!d || json_object_get_size(d) == 0 || jbool(d, "loading")) {
            gtk_box_append(GTK_BOX(holder), spinnerPage());
            return;
        }
        if (jbool(d, "failed")) {
            gtk_box_append(GTK_BOX(holder), statusPage("dialog-warning-symbolic", "Roon couldn't build Discover", "Try again in a moment.", "Try again", [] { S().call("discoverLoad", J()); }));
            return;
        }
        JsonObject *sh = jobj(d, "shelves");
        auto add = [holder](GtkWidget *w) {
            if (w)
                gtk_box_append(GTK_BOX(holder), w);
        };
        add(peopleWithLines("Featured Artist", jarr(sh, "mainPerformers"), "biography"));
        add(albumShelf(pastTitle(jat(jarr(sh, "releasedInThePast"), 0)), jarr(sh, "releasedInThePast")));
        add(albumShelf("Recently added to your library", jarr(sh, "recentlyImported")));
        add(albumShelf("Recently released", jarr(sh, "recentlyReleased")));
        add(albumShelf("Blast from your past", jarr(sh, "blastFromPast")));
        {
            JsonArray *rows = jarr(sh, "fromMuchPlayedStyle");
            const std::string style = jstr(jat(rows, 0), "style");
            add(albumShelf(style.empty() ? "From styles you play a lot" : "From " + style + ", which you play a lot", rows));
        }
        add(peopleWithLines("Featured Performer", jarr(sh, "collaborators"), nullptr));
        add(hotTracks("Hot Tracks", jarr(sh, "hotTracks")));
        add(hotTracks("Collaborations", jarr(sh, "trackCollaborations")));
        add(labelsShelf("Labels", jarr(sh, "labels")));
        add(tilesShelf("Styles", jarr(sh, "styles"), false));
        add(tilesShelf("Styles by decade", jarr(sh, "styleDecades"), false));
        add(tilesShelf("Decades", jarr(sh, "decades"), true));
        add(worksShelf("Compositions", jarr(sh, "works")));
        if (!gtk_widget_get_first_child(holder))
            gtk_box_append(GTK_BOX(holder), statusPage("system-search-symbolic", "Nothing to discover yet", "Add more music to your library and check back."));
    };
    S().watch(holder, "discover", render);
    return p.page;
}

} // namespace loom::gtk
