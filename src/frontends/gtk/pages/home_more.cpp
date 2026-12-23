// Home's newer boxes and dialogs (docs/ipc-protocol.md "Home (parity batch 5)"): the Discover tile, the listening details dialog
// for a span of the calendar, Genres for you, Recommended artists, the Qobuz / TIDAL playlist rows, the Radio card's Recent /
// Local tabs, the Daily Picks view-all page, Home's empty state, and Roon's relative times ("Just now", "N minutes ago", ...).
#include "home_more.h"
#include "../spacing.h"

#include "../menus.h"
#include "../selection.h"

#include <map>

#include <adwaita.h>

#include <algorithm>
#include <ctime>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::string hm(double minutes)
{
    const int m = int(minutes + 0.5);
    return m >= 60 ? std::to_string(m / 60) + "h " + std::to_string(m % 60) + "m" : std::to_string(m) + "m";
}

bool hasService(const char *id)
{
    JsonArray *services = S().propArr("services");
    for (guint i = 0; i < jlen(services); ++i)
        if (jstr(jat(services, i), "id") == id)
            return true;
    return false;
}

// One list of the listening details dialog: rows with a bar scaled to the longest.
GtkWidget *detailsList(JsonArray *rows, double max, const std::string &kind)
{
    GtkWidget *list = boxedList();
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        const std::string title = jstr(r, "title").empty() ? jstr(r, "name") : jstr(r, "title");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
        if (kind == "albums")
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(r, "artist").c_str());
        if (kind == "performers")
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(title, jstr(r, "image"), 40));
        else if (kind == "albums")
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(r, "image"), 40));
        GtkWidget *end = vbox(sp::xs);
        gtk_widget_set_valign(end, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(end), label(hm(jnum(r, "minutes")), {"dim-label", "caption", "numeric"}, 1.0f));
        GtkWidget *lb = gtk_level_bar_new_for_interval(0, std::max(1.0, max));
        gtk_level_bar_set_value(GTK_LEVEL_BAR(lb), jnum(r, "minutes"));
        gtk_widget_set_size_request(lb, 90, -1);
        gtk_box_append(GTK_BOX(end), lb);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), end);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string key = jstr(r, "key");
        setRowActivate(row, [kind, key, title] {
            if (kind == "performers")
                app().openArtist(key);
            else if (kind == "albums")
                app().openAlbum(key);
            else
                app().openGenre(title);
        });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    if (!jlen(rows))
        gtk_list_box_append(GTK_LIST_BOX(list), label("Nothing played in this period.", {"dim-label"}, 0.5f));
    return list;
}

} // namespace

Selection *mixedSelection(const Page &p, const std::string &surface, const char *tip)
{
    auto *sel = new Selection;
    auto *kinds = new std::map<std::string, std::string>;
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    g_object_set_data_full(G_OBJECT(p.page), "selection-kinds", kinds, +[](gpointer d) { delete static_cast<std::map<std::string, std::string> *>(d); });
    g_object_set_data(G_OBJECT(sel->bar()), "kinds", kinds);
    sel->surface = surface;
    sel->kind = "album";
    sel->context = "grid";
    sel->allIds = [kinds, sel] {
        std::vector<std::string> v;
        for (const auto &[id, k] : *kinds)
            if (k == sel->kind)
                v.push_back(id);
        return v;
    };
    sel->beforeSelect = [sel, kinds](const std::string &id) {
        auto it = kinds->find(id);
        if (it == kinds->end() || it->second == sel->kind)
            return;
        sel->ids.clear();
        sel->kind = it->second;
    };
    attachSelection(p, *sel, tip);
    return sel;
}

void noteKind(Selection *sel, const std::string &oid, const std::string &kind)
{
    if (!sel || oid.empty())
        return;
    auto *kinds = static_cast<std::map<std::string, std::string> *>(g_object_get_data(G_OBJECT(sel->bar()), "kinds"));
    if (kinds)
        (*kinds)[oid] = kind == "show" ? "album" : kind == "composer" ? "artist" : kind;
}

void openAddMusicDialog()
{
    AdwDialog *d = adw_alert_dialog_new("Add music", nullptr);
    GtkWidget *tile = gtk_button_new();
    addClasses(tile, {"card"});
    gtk_widget_set_name(tile, "add-music-folder");
    GtkWidget *tb = vbox(sp::xs);
    setMargins(tb, sp::m);
    gtk_box_append(GTK_BOX(tb), label("Add a folder", {"heading"}));
    GtkWidget *t = label("Choose this option to have Roon import your music, without moving or modifying your files.", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_box_append(GTK_BOX(tb), t);
    gtk_button_set_child(GTK_BUTTON(tile), tb);
    onClick(tile, [d] {
        adw_dialog_close(d);
        sui::openStorageForm(nullptr);
    });
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), tile);
    adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "cancel", "Cancel");
    app().present(d);
}

std::string relativeTime(const std::string &iso)
{
    if (iso.empty())
        return {};
    GTimeZone *utc = g_time_zone_new_utc();
    GDateTime *t = g_date_time_new_from_iso8601(iso.c_str(), utc);
    g_time_zone_unref(utc);
    if (!t)
        return {};
    GDateTime *now = g_date_time_new_now_local();
    const gint64 secs = g_date_time_difference(now, t) / G_TIME_SPAN_SECOND;
    std::string out;
    if (secs < 60)
        out = "Just now";
    else if (secs < 3600)
        out = secs < 120 ? "1 minute ago" : std::to_string(secs / 60) + " minutes ago";
    else if (secs < 86400)
        out = secs < 7200 ? "1 hour ago" : std::to_string(secs / 3600) + " hours ago";
    else if (secs < 7 * 86400)
        out = secs < 2 * 86400 ? "1 day ago" : std::to_string(secs / 86400) + " days ago";
    else {
        GDateTime *loc = g_date_time_to_local(t);
        gchar *f = g_date_time_format(loc, g_date_time_get_year(loc) == g_date_time_get_year(now) ? "%b %-d" : "%b %-d, %Y");
        out = f;
        g_free(f);
        g_date_time_unref(loc);
    }
    g_date_time_unref(now);
    g_date_time_unref(t);
    return out;
}

// Roon's blue Discover tile (home.broo): the serif "Discover", the sentence and an arrow; opens Discover.
GtkWidget *homeDiscoverTile()
{
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"card", "discover-tile"});
    gtk_widget_set_name(b, "home-discover");
    GtkWidget *row = hbox(sp::l);
    setMargins(row, sp::m, sp::l, sp::m, sp::l);
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_hexpand(col, TRUE);
    gtk_box_append(GTK_BOX(col), label("Discover", {"title-3"}));
    GtkWidget *t = label("Loom’s classic way to explore your library and re-discover music you’ve collected.", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(t), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(t), 1);   // wraps to the tile's width instead of asking for the whole sentence
    gtk_box_append(GTK_BOX(col), t);
    gtk_box_append(GTK_BOX(row), col);
    GtkWidget *arrow = gtk_image_new_from_icon_name("go-next-symbolic");
    gtk_widget_set_valign(arrow, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(row), arrow);
    gtk_button_set_child(GTK_BUTTON(b), row);
    onClick(b, [] { app().go("discover"); });
    return b;
}

// dialog_profile_listening_details: the span's header and range, tabs Genres / Performers / Albums.
void openListeningDetails(int first, int last, const std::string &tab)
{
    S().call("listeningDetails", J{{"first", first}, {"last", last}, {"tab", tab}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Listening");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    AdwWindowTitle *wt = ADW_WINDOW_TITLE(adw_window_title_new("", ""));
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(hb), GTK_WIDGET(wt));
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *stack = adw_view_stack_new();
    GtkWidget *sw = adw_view_switcher_new();
    adw_view_switcher_set_stack(ADW_VIEW_SWITCHER(sw), ADW_VIEW_STACK(stack));
    adw_view_switcher_set_policy(ADW_VIEW_SWITCHER(sw), ADW_VIEW_SWITCHER_POLICY_WIDE);
    gtk_widget_set_halign(sw, GTK_ALIGN_CENTER);
    setMargins(sw, sp::s, sp::m, sp::s, sp::m);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), sw);
    GtkWidget *holders[3];
    const char *names[3] = {"Genres", "Performers", "Albums"};
    for (int i = 0; i < 3; ++i) {
        GtkWidget *scroll = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        holders[i] = vbox(sp::m);
        setMargins(holders[i], sp::m, sp::l, sp::l, sp::l);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), holders[i]);
        adw_view_stack_add_titled(ADW_VIEW_STACK(stack), scroll, names[i], names[i]);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(stack), tab.empty() ? "Genres" : tab.c_str());
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), stack);
    adw_dialog_set_child(d, tv);
    GtkWidget *g = holders[0], *p = holders[1], *a = holders[2];
    S().watch(stack, "listeningDetails", [wt, g, p, a] {
        JsonObject *ld = S().propObj("listeningDetails");
        adw_window_title_set_title(wt, jstr(ld, "header").c_str());
        adw_window_title_set_subtitle(wt, jstr(ld, "range").c_str());
        for (GtkWidget *h : {g, p, a})
            clearChildren(h);
        if (!ld || jbool(ld, "loading")) {
            gtk_box_append(GTK_BOX(g), spinnerPage());
            return;
        }
        gtk_box_append(GTK_BOX(g), detailsList(jarr(ld, "genres"), 0, "genres"));
        double maxG = 0;
        for (guint i = 0; i < jlen(jarr(ld, "genres")); ++i)
            maxG = std::max(maxG, jnum(jat(jarr(ld, "genres"), i), "minutes"));
        clearChildren(g);
        gtk_box_append(GTK_BOX(g), detailsList(jarr(ld, "genres"), maxG, "genres"));
        gtk_box_append(GTK_BOX(p), detailsList(jarr(ld, "performers"), jnum(ld, "maxPerformer"), "performers"));
        gtk_box_append(GTK_BOX(a), detailsList(jarr(ld, "albums"), jnum(ld, "maxAlbum"), "albums"));
    });
    on(d, "closed", [] { S().call("listeningDetailsClear"); });
    app().present(d);
}

// "Genres for you": genre photo tiles, the first one wide, the name in white; a tile opens the genre.
GtkWidget *genresForYou(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(sp::m);
    gtk_box_append(GTK_BOX(box), sectionHeader("Genres for you"));
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 8);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_widget_set_name(fb, "home-genres-for-you");
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        const std::string name = jstr(r, "name").empty() ? jstr(r, "title") : jstr(r, "name");
        GtkWidget *ov = gtk_overlay_new();
        gtk_widget_add_css_class(ov, "mix-card");
        gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
        const int w = i == 0 ? 2 * 160 + 12 : 160;
        GtkWidget *bg = cover(jstr(r, "image"), w, CoverShape::Square, "view-grid-symbolic");
        gtk_widget_set_size_request(bg, w, 160);
        gtk_overlay_set_child(GTK_OVERLAY(ov), bg);
        GtkWidget *scrim = vbox(0);
        gtk_widget_add_css_class(scrim, "mix-scrim");
        gtk_widget_set_can_target(scrim, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
        GtkWidget *t = label(name, {"title-3"});
        gtk_widget_set_valign(t, GTK_ALIGN_END);
        setMargins(t, sp::m);
        gtk_widget_set_can_target(t, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), t);
        GtkWidget *stop = focusWrap(ov);
        onActivate(stop, [name] { app().openGenre(name); });
        onContextMenu(ov, [ov, held = J(r)](double x, double y) { openItemMenuAt(ov, x, y, "genre", jstr(held.obj(), "oid"), J{{"title", jstr(held.obj(), "name")}}); });
        flowAppend(fb, stop);
    }
    gtk_box_append(GTK_BOX(box), fb);
    return box;
}

// "Recommended artists": people with Roon's "If you like A, B, and C" line.
GtkWidget *recommendedArtists(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf("Recommended artists");
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        auto *cell = new AlbumCell(CellOptions{true, 150, false, "artist"});
        cell->set(r);
        cell->setLines(jstr(r, "subtitle"), "");
        s.add(cell->widget());
    }
    return s.root;
}

// Home's "Qobuz Playlists" (while Qobuz is signed in) and "TIDAL Playlists" rows: shelf {service, method, count: 30}.
GtkWidget *servicePlaylists(const char *service, const char *method, const char *title)
{
    if (!hasService(service))
        return nullptr;
    const std::string key = std::string(service) + "/" + method;
    Shelf s = shelf(title);
    gtk_widget_set_name(s.root, (std::string("home-") + service + "-playlists").c_str());
    S().call("shelf", J{{"service", service}, {"method", method}, {"key", key}, {"count", 30}});
    const std::string svc = service == std::string("tidal") ? "TIDAL" : "Qobuz";
    auto fill = [s, key, svc](const ModelChange &) {
        Model *m = S().model("shelf:" + key);
        s.clear();
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                auto *cell = new AlbumCell(CellOptions{false, 168, true, "playlist"});
                cell->set(r);
                cell->setLines(svc, "");
                s.add(cell->widget());
            }
        gtk_widget_set_visible(s.root, m->count() > 0);
    };
    S().watchModel(s.root, "shelf:" + key, fill);
    fill({});
    S().fetchRows("shelf:" + key, 0, 30);
    return s.root;
}

// The Radio card: Recent / Local tabs (Recent first when there are recently played stations), Roon's headings.
GtkWidget *radioCard(JsonObject *radio, JsonArray *fallback)
{
    JsonArray *recent = jarr(radio, "recent"), *local = jarr(radio, "local");
    if (!radio)
        local = fallback;
    if (!jlen(recent) && !jlen(local))
        return nullptr;
    GtkWidget *box = vbox(sp::m);
    auto tab = std::make_shared<std::string>(!jstr(radio, "tab").empty() ? jstr(radio, "tab") : jlen(recent) ? "Recent" : "Local");
    GtkWidget *heading = label("", {"title-4"});
    GtkWidget *tg = adw_toggle_group_new();
    for (const char *t : {"Recent", "Local"}) {
        AdwToggle *tt = adw_toggle_new();
        adw_toggle_set_label(tt, t);
        adw_toggle_set_name(tt, t);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), tt);
    }
    gtk_widget_set_name(tg, "home-radio-tabs");
    gtk_widget_set_valign(tg, GTK_ALIGN_CENTER);
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), tab->c_str());
    GtkWidget *head = hbox(sp::m);
    gtk_widget_set_hexpand(heading, TRUE);
    gtk_box_append(GTK_BOX(head), heading);
    gtk_box_append(GTK_BOX(head), tg);
    gtk_box_append(GTK_BOX(box), head);
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_box_append(GTK_BOX(box), fb);
    J held(radio ? radio : json_object_new());
    JsonArray *fbArr = fallback ? json_array_ref(fallback) : nullptr;
    g_object_set_data_full(G_OBJECT(fb), "fallback", fbArr, fbArr ? +[](gpointer p) { json_array_unref(static_cast<JsonArray *>(p)); } : nullptr);
    auto fill = [fb, heading, tab, held, fbArr] {
        clearChildren(fb);
        const bool rec = *tab == "Recent";
        JsonObject *r0 = held.obj();
        JsonArray *rows = rec ? jarr(r0, "recent") : (jarr(r0, "local") ? jarr(r0, "local") : fbArr);
        const std::string h = rec ? jstr(r0, "recentHeading") : jstr(r0, "localHeading");
        gtk_label_set_text(GTK_LABEL(heading), !h.empty() ? h.c_str() : rec ? "Recently played stations" : "Popular local stations");
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *b = gtk_button_new();
            gtk_widget_add_css_class(b, "card");
            GtkWidget *row = hbox(sp::m);
            setMargins(row, sp::s);
            gtk_box_append(GTK_BOX(row), cover(jstr(r, "image"), 56, CoverShape::Square, "loom-radio-symbolic"));
            GtkWidget *col = vbox(sp::xs);
            gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
            gtk_widget_set_hexpand(col, TRUE);
            for (auto [t, cls] : {std::pair{jstr(r, "title"), "heading"}, std::pair{jstr(r, "subtitle"), "dim-label"}}) {
                GtkWidget *l = label(t, {cls});
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
                gtk_box_append(GTK_BOX(col), l);
            }
            gtk_box_append(GTK_BOX(row), col);
            gtk_button_set_child(GTK_BUTTON(b), row);
            J rowCopy(r);
            onClick(b, [rowCopy] { S().call("activateRow", rowCopy); });
            flowAppend(fb, b);
        }
    };
    fill();
    on(tg, "notify::active-name", [tg, tab, fill] {
        *tab = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg));
        fill();
    });
    return box;
}

// Home with no music (home.broo 198-201): Roon's lines and the two tiles.
GtkWidget *homeEmptyState()
{
    GtkWidget *box = vbox(sp::l);
    GtkWidget *t = label("You need to add music to start experiencing Loom!", {"title-2"});
    gtk_label_set_wrap(GTK_LABEL(t), TRUE);
    gtk_box_append(GTK_BOX(box), t);
    GtkWidget *s = label("Connect your favorite services, discover live shows, or add your own files — it only takes a minute to start listening.", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(s), TRUE);
    gtk_box_append(GTK_BOX(box), s);
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 3);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::m);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::m);
    struct Tile {
        const char *title, *text, *button;
        std::function<void()> fn;
    };
    const Tile tiles[] = {
        {"YOUR FILES", "Roon will monitor folders for new music. Your files are left in the folder and won't be copied or modified in any way.", "Add folder",
         [] { openSettings("storage"); }},
        {"Add some music", "Loom helps you explore your music library like nothing else. To start building your library, add albums from TIDAL or Qobuz to your library, or add your local music to start exploring.",
         "Search", [] { app().search(); }},
        {"Play some music", "As you listen to music, Roon learns what you love and makes recommendations just for you. Your recommendations will appear here, so get started by searching for your favorites now!",
         "Search", [] { app().search(); }},
    };
    for (const Tile &tl : tiles) {
        if (&tl == tiles && !S().feature("coreAdmin"))   // folders are the server's settings
            continue;
        GtkWidget *c = vbox(sp::s);
        gtk_widget_add_css_class(c, "card");
        GtkWidget *in = vbox(sp::s);
        setMargins(in, sp::l);
        gtk_box_append(GTK_BOX(in), label(tl.title, {"heading"}));
        GtkWidget *x = label(tl.text, {"dim-label"});
        gtk_label_set_wrap(GTK_LABEL(x), TRUE);
        gtk_box_append(GTK_BOX(in), x);
        GtkWidget *b = gtk_button_new_with_label(tl.button);
        addClasses(b, {"pill"});
        gtk_widget_set_halign(b, GTK_ALIGN_START);
        onClick(b, tl.fn);
        gtk_box_append(GTK_BOX(in), b);
        gtk_box_append(GTK_BOX(c), in);
        flowAppend(fb, c);
    }
    gtk_box_append(GTK_BOX(box), fb);
    return box;
}

// component_view_all_daily_picks: "Your Daily Picks (N)", the box's date, Filter (/), the album grid.
AdwNavigationPage *pageDailyPicksAll(const NavArgs &args)
{
    Page p = makePage(args, "Your Daily Picks", {true, 1400});
    const int index = std::atoi(args.get("box").c_str());
    GtkWidget *date = label("", {"dim-label"});
    gtk_box_append(GTK_BOX(p.body), date);
    GtkWidget *entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Filter");
    gtk_widget_set_tooltip_text(entry, "Filter  /");
    gtk_widget_set_name(entry, "dailypicks-filter");
    gtk_widget_set_halign(entry, GTK_ALIGN_START);
    gtk_widget_set_size_request(entry, 260, -1);
    gtk_box_append(GTK_BOX(p.body), entry);
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 10);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), sp::cell);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), sp::cell);
    gtk_widget_set_name(fb, "dailypicks-grid");
    gtk_box_append(GTK_BOX(p.body), fb);
    auto *sel = new Selection;
    g_object_set_data_full(G_OBJECT(p.page), "selection", sel, +[](gpointer d) { delete static_cast<Selection *>(d); });
    sel->surface = "dailyPicks";
    sel->kind = "album";
    sel->context = "grid";
    sel->allIds = [index] {
        std::vector<std::string> v;
        JsonArray *boxes = jarr(S().propObj("home"), "dailyPicksBoxes");
        JsonArray *albums = index >= 0 && guint(index) < jlen(boxes) ? jarr(jat(boxes, guint(index)), "albums") : nullptr;
        for (guint i = 0; i < jlen(albums); ++i)
            v.push_back(jstr(jat(albums, i), "oid"));
        return v;
    };
    attachSelection(p, *sel, "Select albums");
    auto render = [p, fb, date, entry, index, sel] {
        clearChildren(fb);
        JsonArray *boxes = jarr(S().propObj("home"), "dailyPicksBoxes");
        JsonObject *box = index >= 0 && guint(index) < jlen(boxes) ? jat(boxes, guint(index)) : nullptr;
        JsonArray *albums = jarr(box, "albums");
        p.setTitle(jstr(box, "viewAllTitle").empty() ? "Your Daily Picks (" + std::to_string(jlen(albums)) + ")" : jstr(box, "viewAllTitle"));
        std::string ds = jstr(box, "date");
        if (ds.size() >= 10) {
            GDateTime *dt = g_date_time_new_local(std::atoi(ds.substr(0, 4).c_str()), std::atoi(ds.substr(5, 2).c_str()), std::atoi(ds.substr(8, 2).c_str()), 0, 0, 0);
            if (dt) {
                gchar *f = g_date_time_format(dt, "%B %-d, %Y");
                ds = f;
                g_free(f);
                g_date_time_unref(dt);
            }
        } else {
            GDateTime *now = g_date_time_new_now_local();   // no date from the Core: the local clock
            gchar *f = g_date_time_format(now, "%B %-d, %Y");
            ds = f;
            g_free(f);
            g_date_time_unref(now);
        }
        gtk_label_set_text(GTK_LABEL(date), ds.c_str());
        const std::string filter = lower(gtk_editable_get_text(GTK_EDITABLE(entry)));
        int shown = 0;
        for (guint i = 0; i < jlen(albums); ++i) {
            JsonObject *a = jat(albums, i);
            if (!filter.empty() && lower(jstr(a, "title") + " " + jstr(a, "artist")).find(filter) == std::string::npos)
                continue;
            ++shown;
            CellOptions o{false, 168, true, "album"};
            o.select = sel;
            o.selectRole = "oid";
            flowAppend(fb, albumCell(a, o));
        }
        if (!shown && !filter.empty())
            flowAppend(fb, label("No albums match \"" + std::string(gtk_editable_get_text(GTK_EDITABLE(entry))) + "\"", {"dim-label"}));
    };
    on(entry, "search-changed", render);
    S().watch(fb, "home", render);
    return p.page;
}

} // namespace loom::gtk
