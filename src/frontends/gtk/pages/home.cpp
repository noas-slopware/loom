// Home (DMS HomePage.qml): greeting + library tiles, Recent activity, Listen Later, Daily Picks,
// New releases, Daily Mixes, Playlists by Roon, Recent listening, What you've been listening to,
// Popular local stations, Your recent artists, Genres for you, TIDAL playlists.
#include "pages.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

std::string hm(double minutes)
{
    const gint64 m = gint64(std::llround(minutes));
    return m >= 60 ? std::to_string(m / 60) + "h " + std::to_string(m % 60) + "m" : std::to_string(m) + "m";
}

GtkWidget *statTiles(JsonObject *stats)
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 2);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 12);
    struct T {
        const char *icon, *key, *label, *page;
    };
    for (const T &t : {T{"avatar-default-symbolic", "artists", "Artists", "artists"}, T{"media-optical-cd-audio-symbolic", "albums", "Albums", "albums"},
                       T{"audio-x-generic-symbolic", "tracks", "Tracks", "tracks"}, T{"loom-composer-symbolic", "composers", "Composers", "composers"}}) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"card", "stat-tile"});
        GtkWidget *row = hbox(14);
        GtkWidget *ic = gtk_image_new_from_icon_name(t.icon);
        gtk_image_set_pixel_size(GTK_IMAGE(ic), 20);
        gtk_widget_add_css_class(ic, "accent");
        gtk_box_append(GTK_BOX(row), ic);
        GtkWidget *col = vbox(0);
        JsonNode *n = jmember(stats, t.key);
        gtk_box_append(GTK_BOX(col), label(n ? fmtThousands(gint64(jnum(n))) : "–", {"stat-value", "numeric"}));
        gtk_box_append(GTK_BOX(col), label(t.label, {"dim-label"}));
        gtk_box_append(GTK_BOX(row), col);
        gtk_button_set_child(GTK_BUTTON(b), row);
        const std::string page = t.page;
        onClick(b, [page] { app().go(page); });
        gtk_flow_box_append(GTK_FLOW_BOX(fb), b);
    }
    return fb;
}

GtkWidget *recentShelf(JsonObject *h, std::string *tab)
{
    JsonArray *played = jarr(h, "recentPlayed"), *added = jarr(h, "recentAdded");
    if (!jlen(played) && !jlen(added))
        return nullptr;
    Shelf s = shelf("Recent activity", [tab] { app().go("homemore", {{"field", *tab == "played" ? "recentPlayed" : "recentAdded"}, {"title", "Recent activity"}, {"kind", "activity"}}); });
    GtkWidget *tg = adw_toggle_group_new();
    for (const auto &[text, name] : {std::pair{"Played", "played"}, std::pair{"Added", "added"}}) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, text);
        adw_toggle_set_name(t, name);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), t);
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), tab->c_str());
    gtk_widget_set_valign(tg, GTK_ALIGN_CENTER);
    gtk_box_insert_child_after(GTK_BOX(s.header), tg, gtk_widget_get_first_child(s.header));
    auto fill = [s, played, added, tab] {
        s.clear();
        JsonArray *rows = *tab == "played" ? played : added;
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            auto *cell = new AlbumCell(CellOptions{false, 168, true, "album"});
            cell->set(r);
            const bool track = jstr(r, "kind") == "track";
            if (track)
                cell->setLines("on " + jstr(r, "detail"), "by " + jstr(r, "subtitle"));
            else
                cell->setLines(jstr(r, "artist").empty() ? jstr(r, "subtitle") : jstr(r, "artist"), jstr(r, "format").empty() ? jstr(r, "when") : jstr(r, "format"));
            cell->onOpen = [](JsonObject *r) { app().openAlbum(jstr(r, "kind") == "track" ? jstr(r, "albumKey") : jstr(r, "key")); };
            cell->onPlay = [](JsonObject *r) {
                if (jstr(r, "kind") == "track")
                    S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
                else
                    S().call("playAlbum", J{{"key", jstr(r, "key")}, {"how", "now"}});
            };
            s.add(cell->widget());
        }
    };
    fill();
    on(tg, "notify::active-name", [tg, tab, fill] {
        *tab = adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg));
        fill();
    });
    return s.root;
}

GtkWidget *listenLater()
{
    GtkWidget *box = vbox(12);
    GtkWidget *more = gtk_button_new_with_label("More");
    gtk_widget_add_css_class(more, "flat");
    onClick(more, [] { app().go("listenlater"); });
    gtk_box_append(GTK_BOX(box), sectionHeader("Listen Later", more));
    GtkWidget *empty = statusPage(nullptr, "You're all caught up", "Add albums and tracks from their ⋯ menu to hear them later.");
    gtk_widget_add_css_class(empty, "card");
    gtk_widget_add_css_class(empty, "compact");
    Shelf s = shelf("");
    gtk_widget_set_visible(s.header, FALSE);
    gtk_box_append(GTK_BOX(box), empty);
    gtk_box_append(GTK_BOX(box), s.root);
    auto update = [s, empty](const ModelChange &) {
        Model *m = S().model("list:listenlater");
        s.clear();
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                CellOptions o;
                o.playable = jstr(r, "kind") == "album";
                s.add(albumCell(r, o));
            }
        gtk_widget_set_visible(empty, m->known && m->count() == 0);
        gtk_widget_set_visible(s.root, m->count() > 0);
    };
    S().watchModel(box, "list:listenlater", update);
    update({});
    S().call("loadList", J{{"name", "listenlater"}});
    S().fetchRows("list:listenlater", 0, 60);
    return box;
}

GtkWidget *dailyPicks(JsonArray *boxes, int *pick, bool narrow)
{
    if (!jlen(boxes))
        return nullptr;
    GtkWidget *card = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, 24);
    gtk_widget_add_css_class(card, "daily-picks");
    GtkWidget *col = vbox(6);
    gtk_widget_set_hexpand(col, TRUE);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    GtkWidget *date = label("", {"accent", "heading"});
    GtkWidget *title = label("Daily Picks", {"title-1"});
    GtkWidget *what = label("", {"title-4"});
    gtk_label_set_wrap(GTK_LABEL(what), TRUE);
    GtkWidget *why = label("", {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(why), TRUE);
    GtkWidget *pager = hbox(6);
    gtk_widget_set_margin_top(pager, 8);
    GtkWidget *prev = iconButton("go-previous-symbolic", "Previous", {"circular"});
    GtkWidget *count = label("", {"numeric", "dim-label"});
    GtkWidget *next = iconButton("go-next-symbolic", "Next", {"circular"});
    gtk_box_append(GTK_BOX(pager), prev);
    gtk_box_append(GTK_BOX(pager), count);
    gtk_box_append(GTK_BOX(pager), next);
    for (GtkWidget *w : {date, title, what, why, pager})
        gtk_box_append(GTK_BOX(col), w);
    gtk_box_append(GTK_BOX(card), col);
    GtkWidget *art = cover("", narrow ? 200 : 220, CoverShape::Square, "media-optical-cd-audio-symbolic", "large");
    gtk_widget_set_valign(art, GTK_ALIGN_CENTER);
    if (narrow) {
        gtk_widget_set_halign(art, GTK_ALIGN_CENTER);
        gtk_box_prepend(GTK_BOX(card), art);
    } else {
        gtk_box_append(GTK_BOX(card), art);
    }
    auto *keyHolder = new std::string;
    g_object_set_data_full(G_OBJECT(card), "key", keyHolder, +[](gpointer d) { delete static_cast<std::string *>(d); });
    onActivate(art, [keyHolder] { app().openAlbum(*keyHolder); });
    JsonArray *held = json_array_ref(boxes);
    g_object_set_data_full(G_OBJECT(card), "boxes", held, +[](gpointer d) { json_array_unref(static_cast<JsonArray *>(d)); });
    auto show = [=] {
        const guint n = jlen(held);
        *pick = std::clamp(*pick, 0, int(n) - 1);
        JsonObject *box = jat(held, guint(*pick));
        JsonObject *album = jlen(jarr(box, "albums")) ? jat(jarr(box, "albums"), 0) : jobj(box, "seed");
        GDateTime *dt = nullptr;
        const std::string d = jstr(box, "date");
        if (d.size() >= 10)
            dt = g_date_time_new_local(std::atoi(d.substr(0, 4).c_str()), std::atoi(d.substr(5, 2).c_str()), std::atoi(d.substr(8, 2).c_str()), 0, 0, 0);
        if (dt) {
            gchar *f = g_date_time_format(dt, "%B %-d");
            gtk_label_set_text(GTK_LABEL(date), f);
            g_free(f);
            g_date_time_unref(dt);
        }
        gtk_label_set_text(GTK_LABEL(what), (jstr(album, "title") + (jstr(album, "artist").empty() ? "" : " by " + jstr(album, "artist"))).c_str());
        gtk_label_set_text(GTK_LABEL(why), jstr(box, "reason") == "new_release" ? "New release today" : ("Because you played " + jstr(jobj(box, "seed"), "title")).c_str());
        gtk_label_set_text(GTK_LABEL(count), (std::to_string(*pick + 1) + " / " + std::to_string(n)).c_str());
        gtk_widget_set_sensitive(prev, *pick > 0);
        gtk_widget_set_sensitive(next, *pick < int(n) - 1);
        coverSetKey(art, jstr(album, "image"));
        *keyHolder = jstr(album, "key");
    };
    show();
    onClick(prev, [pick, show] { --*pick; show(); });
    onClick(next, [pick, show] { ++*pick; show(); });
    return card;
}

GtkWidget *newReleases(JsonObject *h, bool *singles)
{
    JsonArray *albums = jarr(h, "newAlbums"), *sing = jarr(h, "newSingles");
    if (!jlen(albums) && !jlen(sing))
        return nullptr;
    Shelf s = shelf("New releases for you", [singles] { app().go("homemore", {{"field", *singles ? "newSingles" : "newAlbums"}, {"title", *singles ? "New singles for you" : "New releases for you"}, {"kind", "release"}}); });
    GtkWidget *tg = adw_toggle_group_new();
    for (const auto &[text, name] : {std::pair{"Albums", "albums"}, std::pair{"Singles", "singles"}}) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_label(t, text);
        adw_toggle_set_name(t, name);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(tg), t);
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(tg), *singles ? "singles" : "albums");
    gtk_widget_set_valign(tg, GTK_ALIGN_CENTER);
    gtk_box_insert_child_after(GTK_BOX(s.header), tg, gtk_widget_get_first_child(s.header));
    auto fill = [s, albums, sing, singles] {
        s.clear();
        JsonArray *rows = *singles ? sing : albums;
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *card = hbox(14);
            addClasses(card, {"card", "release-card"});
            gtk_widget_set_size_request(card, 360, 156);
            GtkWidget *col = vbox(2);
            gtk_widget_set_hexpand(col, TRUE);
            GtkWidget *ar = label(jstr(r, "artist"), {"title-4"});
            GtkWidget *ti = label(jstr(r, "title"));
            GtkWidget *dt = label(jstr(r, "date"), {"dim-label", "caption"});
            GtkWidget *rv = label(jstr(r, "review"), {"dim-label", "caption"});
            for (GtkWidget *l : {ar, ti, dt, rv}) {
                gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
                gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
                gtk_box_append(GTK_BOX(col), l);
            }
            gtk_label_set_wrap(GTK_LABEL(rv), TRUE);
            gtk_label_set_lines(GTK_LABEL(rv), 2);
            gtk_widget_set_margin_top(rv, 4);
            gtk_widget_set_visible(rv, !jstr(r, "review").empty());
            gtk_box_append(GTK_BOX(card), col);
            GtkWidget *c = cover(jstr(r, "image"), 128);
            gtk_box_append(GTK_BOX(card), c);
            const std::string key = jstr(r, "key");
            onActivate(card, [key] { app().openAlbum(key); });
            s.add(card);
        }
    };
    fill();
    on(tg, "notify::active-name", [tg, singles, fill] {
        *singles = std::string(adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(tg))) == "singles";
        fill();
    });
    return s.root;
}

GtkWidget *mixes(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    Shelf s = shelf("Your Daily Mixes");
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *ov = gtk_overlay_new();
        gtk_widget_add_css_class(ov, "mix-card");
        gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
        GtkWidget *bg = cover(jstr(r, "image"), 300, CoverShape::Square, "loom-playlist-symbolic");
        gtk_widget_set_size_request(bg, 300, 190);
        coverSetKey(bg, jstr(r, "image"));
        gtk_overlay_set_child(GTK_OVERLAY(ov), bg);
        GtkWidget *scrim = vbox(0);
        gtk_widget_add_css_class(scrim, "mix-scrim");
        gtk_widget_set_can_target(scrim, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), scrim);
        GtkWidget *texts = vbox(0);
        gtk_widget_set_valign(texts, GTK_ALIGN_END);
        setMargins(texts, 14);
        gtk_widget_set_can_target(texts, FALSE);
        gtk_box_append(GTK_BOX(texts), label("Daily mix", {"caption-heading"}));
        GtkWidget *t = label(jstr(r, "title"), {"title-3"});
        gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(t), 1);
        gtk_box_append(GTK_BOX(texts), t);
        GtkWidget *sub = label(jstr(r, "subtitle"), {"caption"});
        gtk_label_set_wrap(GTK_LABEL(sub), TRUE);
        gtk_label_set_lines(GTK_LABEL(sub), 2);
        gtk_label_set_ellipsize(GTK_LABEL(sub), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(sub), 1);
        gtk_box_append(GTK_BOX(texts), sub);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), texts);
        GtkWidget *play = iconButton("media-playback-start-symbolic", ("Play " + jstr(r, "title")).c_str(), {"circular", "suggested-action"});
        gtk_widget_set_halign(play, GTK_ALIGN_END);
        gtk_widget_set_valign(play, GTK_ALIGN_START);
        setMargins(play, 12);
        const std::string oid = jstr(r, "oid");
        onClick(play, [oid] { S().call("playHome", J{{"kind", "mix"}, {"oid", oid}, {"how", "now"}}); });
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), play);
        s.add(ov);
    }
    return s.root;
}

// Week bars + day dots (Roon's Recent listening).
struct Listening {
    JsonObject *l;
};

void listeningDraw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    JsonObject *l = static_cast<Listening *>(data)->l;
    GdkRGBA fg, accent;
    gtk_widget_get_color(GTK_WIDGET(area), &accent);
    fg = accent;
    JsonArray *weeks = jarr(l, "weeks");
    const double maxWeek = std::max(1.0, jnum(l, "maxWeek")), maxDay = std::max(1.0, jnum(l, "maxDay"));
    const int rows = int(jlen(weeks));
    if (!rows)
        return;
    const double rowH = double(h) / rows, dotsW = 7 * 26.0, barMax = std::max(20.0, w - dotsW - 70);
    PangoLayout *pl = gtk_widget_create_pango_layout(GTK_WIDGET(area), nullptr);
    for (int i = 0; i < rows; ++i) {
        JsonObject *wk = jat(weeks, guint(i));
        const double cy = rowH * i + rowH / 2;
        const double bw = std::max(10.0, barMax * jnum(wk, "minutes") / maxWeek);
        gdk_cairo_set_source_rgba(cr, &accent);
        cairo_new_sub_path(cr);
        cairo_arc(cr, 5, cy, 5, M_PI / 2, 3 * M_PI / 2);
        cairo_arc(cr, bw - 5, cy, 5, -M_PI / 2, M_PI / 2);
        cairo_close_path(cr);
        cairo_fill(cr);
        pango_layout_set_text(pl, hm(jnum(wk, "minutes")).c_str(), -1);
        int tw, th;
        pango_layout_get_pixel_size(pl, &tw, &th);
        GdkRGBA dim = fg;
        dim.alpha = 0.6f;
        gdk_cairo_set_source_rgba(cr, &dim);
        cairo_move_to(cr, bw + 8, cy - th / 2.0);
        pango_cairo_show_layout(cr, pl);
        JsonArray *days = jarr(wk, "days");
        for (guint d = 0; d < 7; ++d) {
            const double v = jnum(jlen(days) > d ? json_array_get_element(days, d) : nullptr);
            const double r = v > 0 ? 3 + 8 * v / maxDay : 2;
            GdkRGBA c = accent;
            if (v <= 0)
                c.alpha = 0.25f;
            gdk_cairo_set_source_rgba(cr, &c);
            cairo_arc(cr, w - dotsW + 13 + d * 26, cy, r, 0, 2 * M_PI);
            cairo_fill(cr);
        }
    }
    g_object_unref(pl);
}

GtkWidget *recentListening(JsonObject *l, bool narrow)
{
    if (!l)
        return nullptr;
    GtkWidget *card = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, narrow ? 0 : 32);
    gtk_widget_add_css_class(card, "card");
    GtkWidget *left = vbox(2);
    setMargins(left, 24, 24, narrow ? 0 : 24, 24);
    gtk_widget_set_valign(left, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(left), label("Recent listening", {"heading"}));
    gtk_box_append(GTK_BOX(left), label(hm(jnum(l, "total")), {"title-1", "accent"}));
    gtk_box_append(GTK_BOX(left), label("listened in the last 4 weeks", {"dim-label"}));
    gtk_box_append(GTK_BOX(card), left);
    GtkWidget *right = vbox(4);
    gtk_widget_set_hexpand(right, TRUE);
    setMargins(right, 20, narrow ? 16 : 24, 20, narrow ? 16 : 0);
    GtkWidget *days = hbox(0);
    gtk_widget_set_halign(days, GTK_ALIGN_END);
    for (const char *d : {"M", "T", "W", "T", "F", "S", "S"}) {
        GtkWidget *dl = label(d, {"dim-label", "caption"}, 0.5f);
        gtk_widget_set_size_request(dl, 26, -1);
        gtk_box_append(GTK_BOX(days), dl);
    }
    gtk_box_append(GTK_BOX(right), days);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_add_css_class(area, "accent");
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), int(std::max<guint>(1, jlen(jarr(l, "weeks")))) * 30);
    gtk_widget_set_hexpand(area, TRUE);
    auto *data = new Listening{json_object_ref(l)};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), listeningDraw, data, +[](gpointer p) {
        auto *d = static_cast<Listening *>(p);
        json_object_unref(d->l);
        delete d;
    });
    gtk_box_append(GTK_BOX(right), area);
    gtk_box_append(GTK_BOX(card), right);
    return card;
}

struct Donut {
    JsonArray *genres;
};
const double kSteps[] = {1.0, 0.74, 0.54, 0.38, 0.26, 0.17};

void donutDraw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    JsonArray *g = static_cast<Donut *>(data)->genres;
    GdkRGBA accent;
    gtk_widget_get_color(GTK_WIDGET(area), &accent);
    double total = 0;
    for (guint i = 0; i < jlen(g); ++i)
        total += jnum(jat(g, i), "minutes");
    total = std::max(1.0, total);
    const double gap = jlen(g) > 1 ? 0.03 : 0;
    double a0 = -M_PI / 2;
    cairo_set_line_width(cr, 26);
    const double r = std::min(w, h) / 2.0 - 14;
    for (guint i = 0; i < jlen(g); ++i) {
        const double a1 = a0 + 2 * M_PI * jnum(jat(g, i), "minutes") / total;
        if (a1 - a0 > gap) {
            GdkRGBA c = accent;
            c.alpha = float(kSteps[i % 6]);
            gdk_cairo_set_source_rgba(cr, &c);
            cairo_arc(cr, w / 2.0, h / 2.0, r, a0 + gap / 2, a1 - gap / 2);
            cairo_stroke(cr);
        }
        a0 = a1;
    }
}

GtkWidget *statsCards(JsonObject *s7)
{
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(fb), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 3);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 12);
    // Genres donut
    GtkWidget *gc = vbox(12);
    gtk_widget_add_css_class(gc, "card");
    gtk_widget_set_size_request(gc, 260, 340);
    GtkWidget *gt = label("Genres", {"heading"});
    setMargins(gt, 16, 16, 0, 16);
    gtk_box_append(GTK_BOX(gc), gt);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_add_css_class(area, "accent");
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 180);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 180);
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER);
    JsonArray *genres = jarr(s7, "genres");
    auto *dd = new Donut{genres ? json_array_ref(genres) : json_array_new()};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), donutDraw, dd, +[](gpointer p) {
        json_array_unref(static_cast<Donut *>(p)->genres);
        delete static_cast<Donut *>(p);
    });
    gtk_box_append(GTK_BOX(gc), area);
    GtkWidget *legend = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(legend), 16);
    gtk_grid_set_row_spacing(GTK_GRID(legend), 4);
    gtk_widget_set_halign(legend, GTK_ALIGN_CENTER);
    setMargins(legend, 0, 16, 16, 16);
    for (guint i = 0; i < jlen(genres); ++i) {
        GtkWidget *row = hbox(6);
        GtkWidget *sw = label("●", {"accent"});
        gtk_widget_set_opacity(sw, kSteps[i % 6]);
        gtk_box_append(GTK_BOX(row), sw);
        GtkWidget *n = label(jstr(jat(genres, i), "title"), {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(n), 14);
        gtk_box_append(GTK_BOX(row), n);
        gtk_grid_attach(GTK_GRID(legend), row, int(i % 2), int(i / 2), 1, 1);
    }
    gtk_box_append(GTK_BOX(gc), legend);
    gtk_flow_box_append(GTK_FLOW_BOX(fb), gc);
    // top artists / releases
    for (bool artists : {true, false}) {
        GtkWidget *c = vbox(10);
        gtk_widget_add_css_class(c, "card");
        gtk_widget_set_size_request(c, 260, 340);
        GtkWidget *inner = vbox(10);
        setMargins(inner, 16);
        gtk_box_append(GTK_BOX(inner), label(artists ? "Your top artists" : "Your top releases", {"heading"}));
        JsonArray *rows = jarr(s7, artists ? "artists" : "albums");
        const double mx = std::max(1.0, jnum(s7, artists ? "maxArtist" : "maxAlbum"));
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *row = hbox(12);
            gtk_box_append(GTK_BOX(row), artists ? avatar(jstr(r, "title"), jstr(r, "image"), 48) : cover(jstr(r, "image"), 48));
            GtkWidget *col = vbox(4);
            gtk_widget_set_hexpand(col, TRUE);
            gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
            GtkWidget *line = hbox(6);
            GtkWidget *n = label(jstr(r, "title"), {"heading"});
            gtk_label_set_ellipsize(GTK_LABEL(n), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(n), 1);
            gtk_widget_set_hexpand(n, TRUE);
            gtk_box_append(GTK_BOX(line), n);
            gtk_box_append(GTK_BOX(line), label(hm(jnum(r, "minutes")), {"dim-label", "caption", "numeric"}));
            gtk_box_append(GTK_BOX(col), line);
            GtkWidget *bar = gtk_level_bar_new_for_interval(0, mx);
            gtk_level_bar_set_value(GTK_LEVEL_BAR(bar), jnum(r, "minutes"));
            gtk_box_append(GTK_BOX(col), bar);
            gtk_box_append(GTK_BOX(row), col);
            const std::string key = jstr(r, "key");
            onActivate(row, [key, artists] {
                if (artists)
                    app().openArtist(key);
                else
                    app().openAlbum(key);
            });
            gtk_box_append(GTK_BOX(inner), row);
        }
        gtk_box_append(GTK_BOX(c), inner);
        gtk_flow_box_append(GTK_FLOW_BOX(fb), c);
    }
    return fb;
}

GtkWidget *statsSection(JsonObject *s7)
{
    if (!s7)
        return nullptr;
    GtkWidget *box = vbox(12);
    static const std::pair<const char *, const char *> names[] = {{"week", "Last week"}, {"month", "Last month"}, {"year", "Last year"}, {"alltime", "All time"}};
    auto nameOf = [](const std::string &k) {
        for (const auto &[key, n] : names)
            if (k == key)
                return std::string(n);
        return k;
    };
    const std::string period = jstr(s7, "period");
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), nameOf(period.empty() ? "week" : period).c_str());
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    GtkWidget *pop = gtk_popover_new();
    gtk_widget_add_css_class(pop, "menu");
    GtkWidget *list = vbox(0);
    setMargins(list, 6);
    JsonArray *periods = jarr(s7, "periods");
    for (guint i = 0; i < jlen(periods); ++i) {
        const std::string k = jstrAt(periods, i);
        GtkWidget *b = gtk_button_new();
        gtk_widget_add_css_class(b, "flat");
        GtkWidget *row = hbox(12);
        GtkWidget *l = label(nameOf(k));
        gtk_widget_set_hexpand(l, TRUE);
        gtk_box_append(GTK_BOX(row), l);
        if (k == period)
            gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name("object-select-symbolic"));
        gtk_button_set_child(GTK_BUTTON(b), row);
        onClick(b, [pop, mb, k, period, nameOf] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            if (k == period)
                return;
            gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), nameOf(k).c_str());
            S().setSetting("homeStatsPeriod", Jv(k));
        });
        gtk_box_append(GTK_BOX(list), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), list);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_box_append(GTK_BOX(box), sectionHeader("What you've been listening to", mb));
    gtk_box_append(GTK_BOX(box), statsCards(s7));
    return box;
}

GtkWidget *stations(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(12);
    GtkWidget *more = gtk_button_new_with_label("More live radio");
    gtk_widget_add_css_class(more, "flat");
    onClick(more, [] { app().go("liveradio"); });
    gtk_box_append(GTK_BOX(box), sectionHeader("Popular local stations", more));
    GtkWidget *fb = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(fb), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(fb), TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(fb), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(fb), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(fb), 12);
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *r = jat(rows, i);
        GtkWidget *b = gtk_button_new();
        gtk_widget_add_css_class(b, "card");
        GtkWidget *row = hbox(12);
        setMargins(row, 8);
        gtk_box_append(GTK_BOX(row), cover(jstr(r, "image"), 56, CoverShape::Square, "loom-radio-symbolic"));
        GtkWidget *col = vbox(2);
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
        gtk_flow_box_append(GTK_FLOW_BOX(fb), b);
    }
    gtk_box_append(GTK_BOX(box), fb);
    return box;
}

GtkWidget *featured(JsonArray *rows)
{
    if (!jlen(rows))
        return nullptr;
    GtkWidget *box = vbox(12);
    gtk_box_append(GTK_BOX(box), sectionHeader("Genres for you"));
    for (guint i = 0; i < jlen(rows); ++i) {
        JsonObject *f = jat(rows, i);
        GtkWidget *card = hbox(24);
        gtk_widget_add_css_class(card, "card");
        GtkWidget *col = vbox(8);
        setMargins(col, 24);
        gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
        gtk_widget_set_hexpand(col, TRUE);
        gtk_box_append(GTK_BOX(col), label(jstr(f, "label"), {"accent", "heading"}));
        const std::string title = jstr(f, "title");
        GtkWidget *tl = jstr(f, "kind") == "covered" ? linkLabel("<a href=\"" + esc(href("artist", jstr(f, "key"))) + "\">" + esc(title) + "</a>", {"title-1"})
                                                     : label(title, {"title-1"});
        gtk_label_set_wrap(GTK_LABEL(tl), TRUE);
        gtk_box_append(GTK_BOX(col), tl);
        GtkWidget *play = gtk_button_new();
        GtkWidget *pc = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(pc), "media-playback-start-symbolic");
        adw_button_content_set_label(ADW_BUTTON_CONTENT(pc), "Play tracks");
        gtk_button_set_child(GTK_BUTTON(play), pc);
        addClasses(play, {"pill", "suggested-action"});
        gtk_widget_set_halign(play, GTK_ALIGN_START);
        gtk_widget_set_margin_top(play, 6);
        std::string ids;
        JsonArray *tracks = jarr(f, "tracks");
        for (guint k = 0; k < jlen(tracks); ++k)
            ids += (k ? "," : "") + jstrAt(tracks, k);
        gtk_widget_set_sensitive(play, !ids.empty());
        onClick(play, [ids] { S().call("playHome", J{{"kind", "tracks"}, {"oid", ids}, {"how", "now"}}); });
        gtk_box_append(GTK_BOX(col), play);
        gtk_box_append(GTK_BOX(card), col);
        GtkWidget *people = hbox(16);
        setMargins(people, 24);
        gtk_widget_set_valign(people, GTK_ALIGN_CENTER);
        JsonArray *ps = jarr(f, "people");
        for (guint k = 0; k < jlen(ps); ++k) {
            JsonObject *p = jat(ps, k);
            const std::string name = jstr(p, "title").empty() ? jstr(p, "name") : jstr(p, "title");
            GtkWidget *pc2 = vbox(6);
            gtk_widget_set_size_request(pc2, 120, -1);
            gtk_box_append(GTK_BOX(pc2), jstr(f, "kind") == "collaboration" ? avatar(name, jstr(p, "image"), 120) : cover(jstr(p, "image"), 120));
            GtkWidget *nl = linkLabel("<a href=\"" + esc(href("artist", jstr(p, "key"))) + "\">" + esc(name) + "</a>", {"heading"}, 0.5f);
            gtk_label_set_max_width_chars(GTK_LABEL(nl), 1);
            gtk_box_append(GTK_BOX(pc2), nl);
            if (!jstr(p, "subtitle").empty())
                gtk_box_append(GTK_BOX(pc2), label(jstr(p, "subtitle"), {"dim-label", "caption"}, 0.5f));
            gtk_box_append(GTK_BOX(people), pc2);
        }
        gtk_box_append(GTK_BOX(card), hscroller(people));
        gtk_box_append(GTK_BOX(box), card);
    }
    return box;
}

GtkWidget *tidalPlaylists()
{
    JsonArray *services = S().propArr("services");
    bool tidal = false;
    for (guint i = 0; i < jlen(services); ++i)
        tidal = tidal || jstr(jat(services, i), "id") == "tidal";
    if (!tidal)
        return nullptr;
    const std::string key = "tidal/GetRecommendedPlaylists";
    Shelf s = shelf("TIDAL playlists");
    S().call("shelf", J{{"service", "tidal"}, {"method", "GetRecommendedPlaylists"}, {"key", key}});
    auto fill = [s, key](const ModelChange &) {
        Model *m = S().model("shelf:" + key);
        s.clear();
        for (int i = 0; i < m->count(); ++i)
            if (JsonObject *r = m->row(i)) {
                auto *cell = new AlbumCell(CellOptions{false, 168, true, "playlist"});
                cell->set(r);
                cell->setLines("TIDAL", "");
                s.add(cell->widget());
            }
        gtk_widget_set_visible(s.root, m->count() > 0);
    };
    S().watchModel(s.root, "shelf:" + key, fill);
    fill({});
    S().fetchRows("shelf:" + key, 0, 30);
    return s.root;
}

} // namespace

AdwNavigationPage *pageHome(const NavArgs &args)
{
    Page p = makePage(args, "Home");
    GtkWidget *holder = vbox(36);
    gtk_box_append(GTK_BOX(p.body), holder);
    auto *recentTab = new std::string("played");
    auto *singles = new bool(false);
    auto *pick = new int(0);
    g_object_set_data_full(G_OBJECT(holder), "a", recentTab, +[](gpointer d) { delete static_cast<std::string *>(d); });
    g_object_set_data_full(G_OBJECT(holder), "b", singles, +[](gpointer d) { delete static_cast<bool *>(d); });
    g_object_set_data_full(G_OBJECT(holder), "c", pick, +[](gpointer d) { delete static_cast<int *>(d); });
    p.onShowing([] { S().call("loadHome"); });
    auto render = [p, holder, recentTab, singles, pick] {
        JsonObject *h = S().propObj("home");
        GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p.scroll));
        const double keep = gtk_adjustment_get_value(adj);
        clearChildren(holder);
        if (!h || json_object_get_size(h) == 0) {
            gtk_box_append(GTK_BOX(holder), spinnerPage());
            return;
        }
        GtkWidget *top = vbox(18);
        gtk_box_append(GTK_BOX(top), label(jstr(h, "greeting").empty() ? "Home" : jstr(h, "greeting"), {"title-1"}));
        gtk_box_append(GTK_BOX(top), statTiles(jobj(h, "stats")));
        gtk_box_append(GTK_BOX(holder), top);
        auto add = [holder](GtkWidget *w) {
            if (w)
                gtk_box_append(GTK_BOX(holder), w);
        };
        add(recentShelf(h, recentTab));
        if (S().propBool("listenLaterOnHome", false))
            add(listenLater());
        add(dailyPicks(jarr(h, "dailyPicks"), pick, p.narrow()));
        add(newReleases(h, singles));
        add(mixes(jarr(h, "mixes")));
        if (jlen(jarr(h, "roonPlaylists")))
            add(rowsShelf("Playlists by Roon", jarr(h, "roonPlaylists"), CellOptions{false, 168, true, "playlist"},
                          [] { app().go("homemore", {{"field", "roonPlaylists"}, {"title", "Playlists by Roon"}, {"kind", "playlist"}}); }));
        add(recentListening(jobj(h, "listening"), p.narrow()));
        add(statsSection(jobj(h, "stats7")));
        add(stations(jarr(h, "stations")));
        if (jlen(jarr(h, "recentArtists")))
            add(rowsShelf("Your recent artists", jarr(h, "recentArtists"), CellOptions{true, 150, false, "artist"},
                          [] { app().go("homemore", {{"field", "recentArtists"}, {"title", "Your recent artists"}, {"kind", "artist"}}); }));
        add(featured(jarr(h, "featured")));
        add(tidalPlaylists());
        g_idle_add_once(+[](gpointer d) {
            auto *pr = static_cast<std::pair<GtkAdjustment *, double> *>(d);
            gtk_adjustment_set_value(pr->first, pr->second);
            g_object_unref(pr->first);
            delete pr;
        }, new std::pair<GtkAdjustment *, double>(GTK_ADJUSTMENT(g_object_ref(adj)), keep));
    };
    S().watchMany(holder, {"home", "listenLaterOnHome", "services"}, render);
    auto *first = new bool(true);
    g_object_set_data_full(G_OBJECT(holder), "first", first, +[](gpointer d) { delete static_cast<bool *>(d); });
    p.onLayout(holder, [render, first](bool) {
        if (*first)
            *first = false;
        else
            render();
    });
    return p.page;
}

AdwNavigationPage *pageHomeMore(const NavArgs &args)
{
    const std::string field = args.get("field"), kind = args.get("kind");
    Page p = makePage(args, args.get("title").empty() ? "More" : args.get("title"), {true, 1200});
    GtkWidget *flow = gtk_flow_box_new();
    gtk_widget_set_name(flow, "homemore-flow");
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow), GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow), TRUE);
    gtk_flow_box_set_min_children_per_line(GTK_FLOW_BOX(flow), 1);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow), 12);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(flow), 18);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(flow), 18);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(flow), FALSE);
    gtk_box_append(GTK_BOX(p.body), flow);
    auto render = [p, flow, field, kind] {
        clearChildren(flow);
        JsonArray *rows = jarr(S().propObj("home"), field.c_str());
        p.setTitle(p.args.get("title").empty() ? "More" : p.args.get("title"), jlen(rows) ? fmtThousands(jlen(rows)) + (jlen(rows) == 1 ? " item" : " items") : "");
        if (!jlen(rows)) {
            gtk_flow_box_append(GTK_FLOW_BOX(flow), statusPage("view-list-symbolic", "Nothing here yet."));
            return;
        }
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *cellW;
            if (kind == "activity") {
                auto *cell = new AlbumCell(CellOptions{false, 168, true, "album"});
                cell->set(r);
                if (jstr(r, "kind") == "track")
                    cell->setLines("on " + jstr(r, "detail"), "by " + jstr(r, "subtitle"));
                else
                    cell->setLines(jstr(r, "artist").empty() ? jstr(r, "subtitle") : jstr(r, "artist"), jstr(r, "format").empty() ? jstr(r, "when") : jstr(r, "format"));
                cell->onOpen = [](JsonObject *r) { app().openAlbum(jstr(r, "kind") == "track" ? jstr(r, "albumKey") : jstr(r, "key")); };
                cell->onPlay = [](JsonObject *r) {
                    if (jstr(r, "kind") == "track")
                        S().call("trackAction", J{{"oid", jstr(r, "oid")}, {"action", "now"}});
                    else
                        S().call("playAlbum", J{{"key", jstr(r, "key")}, {"how", "now"}});
                };
                cellW = cell->widget();
            } else if (kind == "release") {
                cellW = albumCell(r, CellOptions{false, 168, true, "album"});
            } else if (kind == "artist") {
                cellW = albumCell(r, CellOptions{true, 150, false, "artist"});
            } else {
                cellW = albumCell(r, CellOptions{false, 168, true, "playlist"});
            }
            gtk_flow_box_append(GTK_FLOW_BOX(flow), cellW);
        }
    };
    S().watch(flow, "home", render);
    p.onShowing([] { S().call("loadHome"); });
    return p.page;
}

} // namespace loom::gtk
