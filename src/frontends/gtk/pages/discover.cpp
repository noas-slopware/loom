// Discover (Roon's Home > Discover): shelves Roon builds from the library, from prop `discover`
// (docs/ipc-protocol.md "Discover"): who was born today, what came out in the past week, a blast from your past,
// styles and decades, hot tracks. The page asks for the data when it opens and lets go of it when it closes.
#include "browse.h"
#include "home_more.h"
#include "../selection.h"
#include "pages.h"

#include "../menus.h"
#include "settings.h"

#include <cctype>

namespace loom::gtk {

namespace {

Selection *g_discoverSel = nullptr;   // Discover's boxes select (one kind at a time)


Store &S() { return app().store; }

// Every row of a shelf by kind; titles are Roon's where it has them, the rest are plain.
GtkWidget *albumShelf(const std::string &title, JsonArray *rows) { return albumsShelf(title, rows); }

// An album shelf without a heading whose albums carry a label, as Roon's explore boxes do ("Released <date>", ...).
GtkWidget *labelledAlbums(JsonArray *rows, const std::function<std::string(JsonObject *)> &labelOf)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf("");
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        CellOptions co{false, 168, true, "album"};
        co.select = g_discoverSel;
        co.selectRole = "oid";
        noteKind(g_discoverSel, jstr(r, "oid"), "album");
        auto *cell = new AlbumCell(co);
        cell->set(r);
        const std::string label = labelOf(r);
        cell->setLines(jstr(r, "artist").empty() ? jstr(r, "subtitle") : jstr(r, "artist"), label.empty() ? jstr(r, "format") : label);
        s.add(cell->widget());
    }
    return s.root;
}

GtkWidget *peopleWithLines(const std::string &title, JsonArray *rows, const char *lineField)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf(title);
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        CellOptions co{true, 150, false, "artist"};
        co.select = g_discoverSel;
        co.selectRole = "oid";
        noteKind(g_discoverSel, jstr(r, "oid"), "artist");
        auto *cell = new AlbumCell(co);
        cell->set(r);
        const std::string line = lineField ? jstr(r, lineField) : std::string();
        if (!line.empty())
            cell->setLines(line, "");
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
    if (!title.empty())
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

// `tag` is Roon's label on each tile ("Hot Track", "Featured Collaboration"); the shelf itself has no heading.
GtkWidget *hotTracks(const std::string &tag, JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(12);
    GtkWidget *list = boxedList();
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
        const std::string who = jstr(r, "subtitle").empty() ? jstr(r, "artist") : jstr(r, "subtitle");
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (tag + (who.empty() ? "" : " · " + who)).c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(r, "image"), 40));
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(jstr(r, "length"), {"dim-label", "numeric"}));
        GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_widget_set_valign(more, GTK_ALIGN_CENTER);
        J held(r);
        onClick(more, [more, held] { trackMenuFor(more, held.obj(), "home"); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), more);
        onContextMenu(row, [row, held](double x, double y) { atPointer(row, x, y, [&] { trackMenuFor(row, held.obj(), "home"); }); });
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string oid = jstr(r, "oid");
        setRowActivate(row, [oid] { S().call("trackAction", J{{"oid", oid}, {"action", "now"}}); });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_box_append(GTK_BOX(box), list);
    return box;
}

// The four digits of a date text ("21 Sep 2022" -> "2022").
std::string yearOf(const std::string &date)
{
    for (size_t i = 0; i + 4 <= date.size(); ++i)
        if (std::isdigit(static_cast<unsigned char>(date[i])) && std::isdigit(static_cast<unsigned char>(date[i + 1])) && std::isdigit(static_cast<unsigned char>(date[i + 2])) &&
            std::isdigit(static_cast<unsigned char>(date[i + 3])))
            return date.substr(i, 4);
    return {};
}

} // namespace

AdwNavigationPage *pageDiscover(const NavArgs &args)
{
    browseStyle();
    Page p = makePage(args, "Discover", {true, 1200});
    g_discoverSel = mixedSelection(p, "explore", "Select");
    onDestroy(p.widget(), [] { g_discoverSel = nullptr; });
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
        JsonObject *sh = jobj(d, "shelves");
        auto add = [holder](GtkWidget *w) {
            if (w)
                gtk_box_append(GTK_BOX(holder), w);
        };
        // Roon's explore headings; where Roon has none (added, released, tracks, labels, styles, decades) neither do we.
        add(peopleWithLines("Featured Artist", jarr(sh, "mainPerformers"), "biography"));
        // Roon's per-album labels: "Released This Week in <year>", "Added Today", "Released <date>".
        add(labelledAlbums(jarr(sh, "releasedInThePast"), [](JsonObject *r) {
            const std::string y = yearOf(jstr(r, "date"));
            return std::string(jstr(r, "period") == "month" ? "Released This Month" : "Released This Week") + (y.empty() ? "" : " in " + y);
        }));
        add(labelledAlbums(jarr(sh, "recentlyImported"), [](JsonObject *r) {
            // Roon's "Added Today" / "Added Yesterday" from the import time (local days).
            const double ms = jnum(r, "importedMs", 0);
            if (ms <= 0)
                return std::string();
            GDateTime *now = g_date_time_new_now_local(), *at = g_date_time_new_from_unix_local(gint64(ms / 1000.0));
            int days = -1;
            if (at) {
                GDate *a1 = g_date_new_dmy(GDateDay(g_date_time_get_day_of_month(now)), GDateMonth(g_date_time_get_month(now)), GDateYear(g_date_time_get_year(now)));
                GDate *a2 = g_date_new_dmy(GDateDay(g_date_time_get_day_of_month(at)), GDateMonth(g_date_time_get_month(at)), GDateYear(g_date_time_get_year(at)));
                days = int(g_date_get_julian(a1)) - int(g_date_get_julian(a2));
                g_date_free(a1);
                g_date_free(a2);
                g_date_time_unref(at);
            }
            g_date_time_unref(now);
            if (!jstr(r, "caption").empty())
                return jstr(r, "caption");   // loomd's line in Roon's words, "Added N days ago" included
            return days == 0 ? std::string("Added Today") : days == 1 ? std::string("Added Yesterday") : days > 1 ? "Added " + std::to_string(days) + " days ago" : std::string();
        }));
        add(labelledAlbums(jarr(sh, "recentlyReleased"), [](JsonObject *r) { return jstr(r, "date").empty() ? std::string() : "Released " + jstr(r, "date"); }));
        add(albumShelf("Blast from your past", jarr(sh, "blastFromPast")));
        {
            JsonArray *rows = jarr(sh, "fromMuchPlayedStyle");
            const std::string style = jstr(jat(rows, 0), "style");
            add(albumShelf(style.empty() ? "" : "You\u2019ve been listening to a lot of " + style + ", try this", rows));
        }
        add(peopleWithLines("Featured Performer", jarr(sh, "collaborators"), nullptr));
        add(hotTracks("Hot Track", jarr(sh, "hotTracks")));
        add(hotTracks("Featured Collaboration", jarr(sh, "trackCollaborations")));
        add(labelsShelf("", jarr(sh, "labels")));
        add(tilesShelf("", jarr(sh, "styles"), false));
        add(tilesShelf("", jarr(sh, "styleDecades"), false));
        add(tilesShelf("", jarr(sh, "decades"), true));
        add(worksShelf("Featured Composition", jarr(sh, "works")));
        if (!gtk_widget_get_first_child(holder) || jbool(d, "failed"))   // Roon has no failure text: it says there is too little music
            gtk_box_append(GTK_BOX(holder), statusPage("system-search-symbolic", "There isn't enough music in your library.", "", "Add Music", [] { openAddMusicDialog(); }));
    };
    S().watch(holder, "discover", render);
    return p.page;
}

} // namespace loom::gtk
