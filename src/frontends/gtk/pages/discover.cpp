// Discover (Roon's Home > Discover): shelves Roon builds from the library, from prop `discover`
// (docs/ipc-protocol.md "Discover"): who was born today, what came out in the past week, a blast from your past,
// styles and decades, hot tracks. The page asks for the data when it opens and lets go of it when it closes.
#include "browse.h"
#include "../spacing.h"
#include "home_more.h"
#include "../selection.h"
#include "pages.h"

#include "../menus.h"
#include "settings.h"

#include <cctype>
#include <functional>
#include <map>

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
    GtkWidget *box = vbox(sp::m);
    if (!title.empty())
        gtk_box_append(GTK_BOX(box), sectionHeader(title));
    // a genre box's tile (Discover's styles / style and decade boxes) opens that box's view-all page (HM-57)
    TileGrid grid = tileGrid([decades, rows](const std::string &name) {
        if (!decades) {
            for (guint i = 0; i < jlen(rows); ++i)
                if (jstr(jat(rows, i), "genre") == name) {
                    app().go("exploregenre", {{"genre", name}, {"decade", jstr(jat(rows, i), "decade")}});
                    return;
                }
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
        GtkWidget *in = vbox(sp::s);
        setMargins(in, sp::m);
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
    GtkWidget *box = vbox(sp::m);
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
    onDestroy(p.widget(), [sel = g_discoverSel] {   // a newer page may have its own by then
        if (g_discoverSel == sel)
            g_discoverSel = nullptr;
    });
    GtkWidget *holder = vbox(sp::xl);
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

namespace loom::gtk {

// HM-57 component_view_all_explore_genre: a small all-caps header, the genre as the title, the box's albums by release year in a wrap
// grid with the year as a big label over each year's albums, Filter (/), Ctrl+A / Ctrl+D (the shared selection bar). The albums are
// the Discover rows of that genre (loomd's genre boxes carry one featured album each: `styles` and `styleDecades`).
// Args: genre, decade (optional: only that decade's box), header (optional, default "Genre").
AdwNavigationPage *pageExploreGenre(const NavArgs &args)
{
    const std::string genre = args.get("genre"), decade = args.get("decade");
    Page p = makePage(args, genre, {true, 1400});
    GtkWidget *kicker = label(args.get("header").empty() ? std::string("GENRE") : args.get("header"), {"caption-heading", "dim-label"});
    gtk_widget_set_name(kicker, "explore-header");
    GtkWidget *title = label(genre + (decade.empty() ? "" : " · " + decade), {"title-1"});
    gtk_widget_set_name(title, "explore-title");
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    GtkWidget *head = vbox(sp::xs);
    gtk_box_append(GTK_BOX(head), kicker);
    gtk_box_append(GTK_BOX(head), title);
    gtk_box_append(GTK_BOX(p.body), head);
    GtkWidget *entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Filter");
    gtk_widget_set_tooltip_text(entry, "Filter  /");
    gtk_widget_set_name(entry, "explore-filter");
    gtk_widget_set_halign(entry, GTK_ALIGN_START);
    gtk_widget_set_size_request(entry, 260, -1);
    gtk_box_append(GTK_BOX(p.body), entry);
    GtkWidget *groups = vbox(sp::l);
    gtk_widget_set_name(groups, "explore-groups");
    gtk_box_append(GTK_BOX(p.body), groups);

    auto *sel = new Selection;
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    sel->surface = "explore";
    sel->kind = "album";
    sel->context = "grid";
    auto rowsNow = [genre, decade] {
        std::vector<JsonObject *> out;
        JsonObject *sh = jobj(S().propObj("discover"), "shelves");
        for (const char *shelf : {"styles", "styleDecades"}) {
            JsonArray *rows = jarr(sh, shelf);
            for (guint i = 0; i < jlen(rows); ++i) {
                JsonObject *r = jat(rows, i);
                if (jstr(r, "genre") == genre && (decade.empty() || jstr(r, "decade") == decade || jstr(r, "decade").empty()))
                    out.push_back(r);
            }
        }
        return out;
    };
    sel->allIds = [rowsNow] {
        std::vector<std::string> v;
        for (JsonObject *r : rowsNow())
            if (!jstr(r, "oid").empty())
                v.push_back(jstr(r, "oid"));
        return v;
    };
    attachSelection(p, *sel, "Select albums");
    p.onShowing([] { S().call("discoverLoad", J()); });

    auto render = [p, groups, entry, sel, rowsNow] {
        clearChildren(groups);
        const std::string filter = lower(gtk_editable_get_text(GTK_EDITABLE(entry)));
        // by release (the year is the four digits of the row's date, else of its title line), newest first
        std::map<std::string, std::vector<JsonObject *>, std::greater<std::string>> byYear;
        for (JsonObject *r : rowsNow()) {
            if (!filter.empty() && lower(jstr(r, "title") + " " + jstr(r, "artist")).find(filter) == std::string::npos)
                continue;
            std::string y = yearOf(jstr(r, "date"));
            if (y.empty())
                y = yearOf(jstr(r, "subtitle"));
            byYear[y].push_back(r);
        }
        if (byYear.empty()) {
            gtk_box_append(GTK_BOX(groups), statusPage(filter.empty() ? "view-list-symbolic" : "system-search-symbolic", filter.empty() ? "Nothing here yet." : "No albums match \"" + std::string(gtk_editable_get_text(GTK_EDITABLE(entry))) + "\""));
            return;
        }
        for (const auto &[year, rows] : byYear) {
            GtkWidget *g = vbox(sp::s);
            if (!year.empty()) {
                GtkWidget *yl = label(year, {"title-1"});
                gtk_widget_set_name(yl, "explore-year");
                gtk_widget_set_halign(yl, GTK_ALIGN_START);
                gtk_box_append(GTK_BOX(g), yl);
            }
            GtkWidget *fb = gtk_flow_box_new();
            gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
            gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
            gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 10);
            gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);
            gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);
            for (JsonObject *r : rows) {
                CellOptions o{false, 168, true, "album"};
                o.select = sel;
                o.selectRole = "oid";
                flowAppend(fb, albumCell(r, o));
            }
            gtk_box_append(GTK_BOX(g), fb);
            gtk_box_append(GTK_BOX(groups), g);
        }
    };
    on(entry, "search-changed", render);
    S().watch(groups, "discover", render);
    render();
    return p.page;
}

} // namespace loom::gtk
