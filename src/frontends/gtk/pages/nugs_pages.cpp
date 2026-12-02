// Roon's nugs pages (nugs.broo, nugssongreleases.broo, nugsvenuereleases.broo, init.broo view_all_nugs_search_results): the artists
// of one performance year, the shows of a song, the shows at a venue, and the view-all of the search's Shows (Venues / Songs).
// They are shelves of loomd (`shelf {service: "nugs", method, ...}`, docs/ipc-protocol.md "Streaming catalogs and Live Radio pages").
#include "lists.h"
#include "../spacing.h"
#include "../menus.h"

#include <adwaita.h>

#include <memory>

namespace loom::gtk {

void onNearEndShows(const Page &p, const std::string &model, const J &call);

namespace {

Store &S() { return app().store; }

GtkWidget *gridFlow()
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 10);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);
    return fb;
}

// The shows of a song or a venue: header ("Song" / "Location" and the name), "1 show" / "N shows", "Live shows", Filter, the grid.
AdwNavigationPage *showsPage(const NavArgs &args, const std::string &kind, const std::string &name, J call, const std::string &key, const char *emptyText)
{
    Page p = makePage(args, name, {true, 1400});
    GtkWidget *head = vbox(sp::xs);
    gtk_box_append(GTK_BOX(head), label(kind, {"caption-heading", "dim-label"}));
    gtk_box_append(GTK_BOX(head), label(name, {"title-1"}));
    GtkWidget *count = label("", {"dim-label"});
    gtk_widget_set_name(count, "nugs-shows-count");
    gtk_box_append(GTK_BOX(head), count);
    gtk_box_append(GTK_BOX(p.body), head);
    GtkWidget *bar = hbox(sp::m);
    GtkWidget *live = label("Live shows", {"title-3"});
    gtk_widget_set_hexpand(live, TRUE);
    gtk_box_append(GTK_BOX(bar), live);
    GtkWidget *entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Filter");
    gtk_widget_set_name(entry, "nugs-filter");
    gtk_box_append(GTK_BOX(bar), entry);
    gtk_widget_set_margin_top(bar, sp::l);
    gtk_box_append(GTK_BOX(p.body), bar);
    GtkWidget *grid = gridFlow();
    gtk_widget_set_name(grid, "nugs-shows-grid");
    gtk_box_append(GTK_BOX(p.body), grid);
    const std::string model = "shelf:" + key;
    const std::string empty = emptyText;
    auto render = [grid, count, entry, model, empty] {
        clearChildren(grid);
        Model *m = S().model(model);
        const int n = std::max(m->total, m->count());
        gtk_label_set_text(GTK_LABEL(count), n == 1 ? "1 show" : (std::to_string(n) + " shows").c_str());
        const std::string f = lower(gtk_editable_get_text(GTK_EDITABLE(entry)));
        int shown = 0;
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                if (!f.empty() && lower(jstr(r, "title") + " " + jstr(r, "artist") + " " + jstr(r, "subtitle")).find(f) == std::string::npos)
                    continue;
                ++shown;
                flowAppend(grid, albumCell(r, CellOptions{false, 168, true, "album"}));
            }
        if (m->known && !m->loading && m->count() == 0)
            flowAppend(grid, label(empty, {"dim-label"}));
        else if (!shown && !f.empty())
            flowAppend(grid, label("No matches for \"" + std::string(gtk_editable_get_text(GTK_EDITABLE(entry))) + "\"", {"dim-label"}));
    };
    on(entry, "search-changed", render);
    S().watchModel(grid, model, [render](const ModelChange &) { render(); });
    call.set("key", key);
    S().call("shelf", call);
    S().fetchRows(model, 0, 100);
    onNearEndShows(p, model, call);
    render();
    return p.page;
}

} // namespace

// More shows as the page scrolls to its end (`more: true`).
void onNearEndShows(const Page &p, const std::string &model, const J &call)
{
    if (!p.scroll)
        return;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p.scroll));
    J more(call.obj());
    more.set("more", true);
    on(adj, "value-changed", [adj, model, more] {
        Model *m = S().model(model);
        if (gtk_adjustment_get_value(adj) + gtk_adjustment_get_page_size(adj) > gtk_adjustment_get_upper(adj) - 400 && !m->loading && m->count() < m->total)
            S().call("shelf", more);
    });
}

// nugs Browse: a year's artists ("<artist> (<shows>)"), component_nugs_view_artists_by_year.
AdwNavigationPage *pageNugsYear(const NavArgs &args)
{
    const std::string year = args.get("year");
    Page p = makePage(args, year, {true, 1400});
    GtkWidget *grid = gridFlow();
    gtk_widget_set_name(grid, "nugs-year-grid");
    gtk_box_append(GTK_BOX(p.body), grid);
    const std::string key = "nugs/GetArtistsByYear/" + year;
    auto render = [grid, key] {
        clearChildren(grid);
        Model *m = S().model("shelf:" + key);
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                auto *cell = new AlbumCell(CellOptions{true, 150, false, "artist"});
                cell->set(r);
                const std::string n = jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title");
                cell->setLines(jstr(r, "shows").empty() ? jstr(r, "showsText") : "(" + jstr(r, "shows") + ")", "");
                (void)n;
                flowAppend(grid, cell->widget());
            }
        if (m->known && !m->loading && m->count() == 0)
            flowAppend(grid, label("No artists available", {"dim-label"}));
    };
    S().watchModel(grid, "shelf:" + key, [render](const ModelChange &) { render(); });
    S().call("shelf", J{{"service", "nugs"}, {"method", "GetArtistsByYear"}, {"key", key}, {"year", std::atoi(year.c_str())}});
    S().fetchRows("shelf:" + key, 0, 200);
    render();
    return p.page;
}

AdwNavigationPage *pageNugsSong(const NavArgs &args)
{
    const std::string song = args.get("song");
    return showsPage(args, "Song", song, J{{"service", "nugs"}, {"method", "GetSongReleases"}, {"song", song}}, "nugs/GetSongReleases/" + song,
                     "No releases found for this song");
}

AdwNavigationPage *pageNugsVenue(const NavArgs &args)
{
    const std::string id = args.get("venue");
    return showsPage(args, "Location", args.get("name"), J{{"service", "nugs"}, {"method", "GetReleasesByVenues"}, {"venues", Jv::array({Jv(std::atoi(id.c_str()))})}},
                     "nugs/GetReleasesByVenues/" + id, "No releases found for this location");
}

// The search's Shows, every venue or song (component_view_all_nugs_search_results): tabs with counts, Filter, tiles.
AdwNavigationPage *pageNugsSearchAll(const NavArgs &args)
{
    const std::string terms = args.get("terms");
    auto tab = std::make_shared<std::string>(args.get("tab").empty() ? "venues" : args.get("tab"));
    Page p = makePage(args, "Shows", {true, 1400});
    GtkWidget *title = label("", {"title-2"});
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_box_append(GTK_BOX(p.body), title);
    GtkWidget *bar = hbox(sp::m);
    GtkWidget *tg = adw_toggle_group_new();
    gtk_widget_set_name(tg, "nugs-search-tabs");
    AdwToggle *tv = adw_toggle_new(), *ts = adw_toggle_new();
    adw_toggle_set_name(tv, "venues");
    adw_toggle_set_name(ts, "songs");
    adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), tv);
    adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), ts);
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), tab->c_str());
    gtk_box_append(GTK_BOX(bar), tg);
    gtk_box_append(GTK_BOX(bar), spacer());
    GtkWidget *entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Filter");
    gtk_box_append(GTK_BOX(bar), entry);
    gtk_box_append(GTK_BOX(p.body), bar);
    GtkWidget *list = boxedList();
    gtk_widget_set_name(list, "nugs-search-list");
    gtk_box_append(GTK_BOX(p.body), list);
    auto render = [tab, tv, ts, title, entry, list, terms] {
        JsonObject *sv = S().propObj("searchView");
        JsonArray *venues = jarr(sv, "nugsVenues"), *songs = jarr(sv, "nugsSongs");
        adw_toggle_set_label(tv, ("Venues (" + std::to_string(jlen(venues)) + ")").c_str());
        adw_toggle_set_label(ts, ("Songs (" + std::to_string(jlen(songs)) + ")").c_str());
        const bool v = *tab == "venues";
        gtk_label_set_text(GTK_LABEL(title), (std::string(v ? "All show location search results for \"" : "All show song search results for \"") + terms + "\"").c_str());
        clearChildren(list);
        const std::string f = lower(gtk_editable_get_text(GTK_EDITABLE(entry)));
        JsonArray *rows = v ? venues : songs;
        int shown = 0;
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            if (!f.empty() && lower(jstr(r, "title")).find(f) == std::string::npos)
                continue;
            ++shown;
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string id = jstr(r, "id").empty() ? jstr(r, "key") : jstr(r, "id"), t = jstr(r, "title");
            setRowActivate(row, [v, id, t] {
                if (v)
                    app().go("nugsvenue", {{"venue", id}, {"name", t}});
                else
                    app().go("nugssong", {{"song", t}});
            });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        if (!shown && !f.empty())
            gtk_list_box_append(GTK_LIST_BOX(list), label(std::string(v ? "No venues match \"" : "No songs match \"") + gtk_editable_get_text(GTK_EDITABLE(entry)) + "\"", {"dim-label"}, 0.5f));
    };
    on(tg, "notify::active-name", [tg, tab, render] {
        *tab = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg));
        render();
    });
    on(entry, "search-changed", render);
    S().watch(list, "searchView", render);
    return p.page;
}

} // namespace loom::gtk

namespace loom::gtk {

// SV-44 component_nugs_view_tracks (nugs.broo:897): "nugs Tracks", a plain list with the title and the artist per row, "No tracks available"
// when there is nothing. Roon has no Core call behind it: the caller hands the rows over as NavArgs "tracks"
// ([{title, artist, oid?, image?}]). A row with an oid plays on a click and has the track menu.
AdwNavigationPage *pageNugsTracks(const NavArgs &args)
{
    Page p = makePage(args, "nugs Tracks", {true, 900});
    JsonNode *node = jsonParse(args.get("tracks").empty() ? "[]" : args.get("tracks"));
    JsonArray *rows = node ? jarr(node) : nullptr;
    if (!jlen(rows)) {
        gtk_box_append(GTK_BOX(p.body), statusPage("audio-x-generic-symbolic", "No tracks available"));
    } else {
        GtkWidget *list = boxedList();
        gtk_widget_set_name(list, "nugs-tracks");
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            const std::string oid = jstr(r, "oid");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "title").c_str());
            if (!jstr(r, "artist").empty())
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "artist").c_str());
            if (!oid.empty()) {
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
                const J hint{{"title", jstr(r, "title")}, {"subtitle", jstr(r, "artist")}, {"image", jstr(r, "image")}, {"context", "search"}};
                setRowActivate(row, [oid] { app().store.call("trackAction", J{{"oid", oid}, {"action", "now"}}); });
                onContextMenu(row, [row, oid, hint](double x, double y) { openItemMenuAt(row, x, y, "track", oid, hint); });
            }
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_box_append(GTK_BOX(p.body), list);
    }
    if (node)
        json_node_unref(node);
    return p.page;
}

} // namespace loom::gtk
