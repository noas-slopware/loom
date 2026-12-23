// The pages of Year On Record: one idea each, sized to the window (Ctx::W x H) and scrolling when a page has more to say.
#include "yearonrecord_story.h"

#include "app.h"
#include "spacing.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>

namespace loom::gtk::yor {

namespace {

Store &S() { return app().store; }

void setFont(GtkWidget *l, double px, int weight)
{
    PangoAttrList *a = pango_attr_list_new();
    pango_attr_list_insert(a, pango_attr_size_new_absolute(int(px * PANGO_SCALE)));
    pango_attr_list_insert(a, pango_attr_weight_new(PangoWeight(weight)));
    if (px >= 34)
        pango_attr_list_insert(a, pango_attr_line_height_new(0.89));
    gtk_label_set_attributes(GTK_LABEL(l), a);
    pango_attr_list_unref(a);
}

void wraps(GtkWidget *l, float xalign)
{
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);   // as wide as its column, never wider
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    gtk_label_set_justify(GTK_LABEL(l), xalign == 0.5f ? GTK_JUSTIFY_CENTER : xalign == 1.0f ? GTK_JUSTIFY_RIGHT : GTK_JUSTIFY_LEFT);
    gtk_widget_set_hexpand(l, TRUE);
}

GtkWidget *fixedCol(double w, int spacing)
{
    GtkWidget *b = vbox(spacing);
    gtk_widget_set_size_request(b, int(w), -1);
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    gtk_widget_set_hexpand(b, FALSE);
    return b;
}

void add(GtkWidget *box, GtkWidget *w, int top = 0)
{
    if (!w)
        return;
    if (top)
        gtk_widget_set_margin_top(w, top);
    gtk_box_append(GTK_BOX(box), w);
}

// The page's own text fields: nothing at all when empty.
GtkWidget *field(JsonObject *o, const char *key, double px, int weight = 500, const char *cls = "yor-dim", float xalign = 0)
{
    const std::string t = jstr(o, key);
    return t.empty() ? nullptr : para(t, px, weight, cls, xalign);
}

std::string accented(JsonArray *rich)
{
    std::string s;
    for (guint i = 0; i < jlen(rich); ++i) {
        const std::string t = esc(jstr(jat(rich, i), "t"));
        s += jstr(jat(rich, i), "s").empty() ? t : "<span foreground=\"@accent@\">" + t + "</span>";
    }
    return s;
}

GtkWidget *richLabel(Ctx &c, JsonArray *rich, double px, int weight, const char *cls = nullptr, float xalign = 0)
{
    if (plain(rich).empty())
        return nullptr;
    GtkWidget *l = gtk_label_new(nullptr);
    wraps(l, xalign);
    if (cls)
        gtk_widget_add_css_class(l, cls);
    setFont(l, px, weight);
    c.rich->push_back({l, accented(rich)});
    return l;
}
GtkWidget *bigRich(Ctx &c, JsonArray *rich, double width, int lines, double maxPx, double minPx, float xalign = 0)
{
    return richLabel(c, rich, fitPx(gtk_widget_get_pango_context(GTK_WIDGET(app().win)), plain(rich), width, lines, maxPx, minPx, 800), 800, nullptr, xalign);
}

GtkWidget *eyebrow(Ctx &c, float xalign = 0) { return field(c.page, "eyebrow", c.narrow ? 17 : 19, 700, "yor-accent", xalign); }

// A drawn figure in the page's colours.
GtkWidget *figure(Ctx &c, std::unique_ptr<Figure> f, double w, const std::string &says)
{
    const double h = f->height(w);
    if (h <= 0)
        return nullptr;
    struct Held {
        std::unique_ptr<Figure> f;
        const Palette *p;
    };
    GtkWidget *d = GTK_WIDGET(g_object_new(GTK_TYPE_DRAWING_AREA, "accessible-role", GTK_ACCESSIBLE_ROLE_IMG, nullptr));
    gtk_accessible_update_property(GTK_ACCESSIBLE(d), GTK_ACCESSIBLE_PROPERTY_LABEL, says.c_str(), -1);
    gtk_widget_set_size_request(d, int(w), int(std::ceil(h)));
    gtk_widget_set_halign(d, GTK_ALIGN_START);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(d), +[](GtkDrawingArea *, cairo_t *cr, int width, int, gpointer u) {
        auto *held = static_cast<Held *>(u);
        held->f->draw(cr, width, *held->p);
    }, new Held{std::move(f), c.pal}, +[](gpointer u) { delete static_cast<Held *>(u); });
    c.drawn->push_back(d);
    return d;
}

std::string nameOf(JsonObject *a)
{
    const std::string t = jstr(a, "title"), by = jstr(a, "artist");
    return by.empty() ? t : t + "\n" + by;
}

// A cover alone, the record's name in its tooltip.
GtkWidget *art(JsonObject *a, double size)
{
    GtkWidget *w = cover(jstr(a, "image"), int(size), CoverShape::Square, "media-optical-cd-audio-symbolic", size < 90 ? "small" : nullptr);
    gtk_widget_set_tooltip_text(w, nameOf(a).c_str());
    return w;
}

GtkWidget *person(const std::string &name, const std::string &image, double size)
{
    GtkWidget *a = avatar(name, image, int(size));
    gtk_widget_add_css_class(a, "yor-person");
    gtk_widget_set_halign(a, GTK_ALIGN_START);
    gtk_widget_set_valign(a, GTK_ALIGN_START);
    return a;
}

// A cover with its texts under it.
GtkWidget *tile(JsonObject *a, double size, bool withArtist = true)
{
    GtkWidget *b = fixedCol(size, sp::xs);
    gtk_widget_set_valign(b, GTK_ALIGN_START);
    add(b, art(a, size));
    const double px = size >= 180 ? 17 : 15;
    if (const std::string work = jstr(a, "work"); !work.empty())
        add(b, para(work, px, 700), sp::s);
    else
        add(b, para(jstr(a, "title"), px, 700), sp::s);
    if (withArtist)
        add(b, field(a, "artist", px - 1));
    add(b, field(a, "time", px, 700, "yor-accent"));
    return b;
}

GtkWidget *wrapBox(int gap, float align = 0)
{
    GtkWidget *w = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(w), gap);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(w), gap);
    adw_wrap_box_set_align(ADW_WRAP_BOX(w), align);
    return w;
}

// A wrap box asks for all its children in one line: it gets `width` and wraps there.
GtkWidget *within(GtkWidget *w, double width)
{
    GtkWidget *c = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(c), int(width));
    adw_clamp_set_tightening_threshold(ADW_CLAMP(c), int(width));
    adw_clamp_set_child(ADW_CLAMP(c), w);
    gtk_widget_set_size_request(c, int(width), -1);
    gtk_widget_set_halign(c, GTK_ALIGN_START);
    return c;
}

// The size at which n squares fill `width` in as few rows as fit `height`, between lo and hi.
double wallSize(int n, double width, double height, double gap, double lo, double hi)
{
    for (int cols = std::max(1, int((width + gap) / (hi + gap)));; ++cols) {
        const double s = std::floor((width - (cols - 1) * gap) / cols);
        if (s <= lo)
            return std::max(lo, s);
        const int rows = (n + cols - 1) / cols;
        if (n > cols && n % cols == 1 && cols > 3)   // no lonely cover in the last row
            continue;
        if (s <= hi && rows * s + (rows - 1) * gap <= height)
            return s;
    }
}

GtkWidget *plusTile(const std::string &text, double size)
{
    GtkWidget *l = para(text, size * 0.27, 800, "yor-tile", 0.5f);
    gtk_widget_set_hexpand(l, FALSE);
    gtk_widget_set_size_request(l, int(size), int(size));
    return l;
}

// Covers, month squares and "+N" over the whole width.
GtkWidget *wall(Ctx &c, JsonArray *tiles, gint64 more, double height)
{
    const int n = int(jlen(tiles)) + (more > 0 ? 1 : 0);
    if (!n)
        return nullptr;
    const int gap = c.narrow ? 8 : 10;
    const double size = wallSize(n, c.W, height, gap, c.narrow ? 54 : 52, c.narrow ? 110 : 148);
    GtkWidget *w = wrapBox(gap);
    for (guint i = 0; i < jlen(tiles); ++i) {
        JsonObject *a = jat(tiles, i);
        if (const std::string m = jstr(a, "month"); !m.empty()) {
            adw_wrap_box_append(ADW_WRAP_BOX(w), plusTile(m, size));
            continue;
        }
        GtkWidget *x = art(a, size);
        if (jbool(a, "lead"))
            gtk_widget_add_css_class(x, "yor-lead");
        adw_wrap_box_append(ADW_WRAP_BOX(w), x);
    }
    if (more > 0)
        adw_wrap_box_append(ADW_WRAP_BOX(w), plusTile("+" + fmtThousands(more), size));
    return within(w, c.W);
}

// ---- the pages --------------------------------------------------------------------------------------------------------------

GtkWidget *opening(Ctx &c)
{
    JsonArray *albums = jarr(c.page, "albums");
    const Mosaic m = mosaic(jlen(albums), false);
    const double side = c.narrow ? std::min(c.W, c.H * 0.54) : std::min({c.W * 0.5, c.H - 24, 620.0}), gap = c.narrow ? 6 : 10;
    GtkWidget *collage = nullptr;
    if (!m.cells.empty()) {
        const double s = std::floor((side - (m.cols - 1) * gap) / m.cols);
        collage = gtk_fixed_new();
        for (size_t i = 0; i < m.cells.size() && i < jlen(albums); ++i) {
            const auto &q = m.cells[i];
            gtk_fixed_put(GTK_FIXED(collage), art(jat(albums, guint(i)), q.span * s + (q.span - 1) * gap), q.col * (s + gap), q.row * (s + gap));
        }
        gtk_widget_set_halign(collage, GTK_ALIGN_START);
        gtk_widget_set_valign(collage, GTK_ALIGN_CENTER);
    }
    const double tw = c.narrow || !collage ? c.W : c.W - side - 56;
    GtkWidget *t = fixedCol(tw, 0);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    // the year stands out in the headline
    const std::string head = jstr(c.page, "headline"), year = std::to_string(c.year);
    GtkWidget *h = bigText(head, tw, c.narrow ? 2 : 4, c.narrow ? 46 : 96, 30, 900);
    if (const size_t at = head.find(year); at != std::string::npos)
        c.rich->push_back({h, esc(head.substr(0, at)) + "<span foreground=\"@accent@\">" + year + "</span>" + esc(head.substr(at + year.size()))});
    add(t, h);
    JsonArray *lines = jarr(c.page, "lines");
    for (guint i = 0; i < jlen(lines); ++i)
        add(t, para(jstrAt(lines, i), c.narrow ? 19 : 25, 600), i ? sp::xs : sp::xl);
    add(t, richLabel(c, jarr(c.page, "began"), c.narrow ? 16 : 19, 500, "yor-dim"), sp::xl);
    GtkWidget *b = c.narrow ? vbox(sp::xl) : hbox(56);
    if (c.narrow) {
        add(b, collage);
        add(b, t);
    } else {
        add(b, t);
        add(b, collage);
    }
    return b;
}

GtkWidget *timeWellSpent(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c));
    add(b, bigText(jstr(c.page, "minutesText"), c.W, 1, c.narrow ? 120 : std::clamp(c.H * 0.30, 120.0, 210.0), 40, 900, "yor-accent"));
    add(b, field(c.page, "unit", c.narrow ? 26 : 38, 800, nullptr));
    add(b, field(c.page, "comparison", c.narrow ? 16 : 19), sp::s);
    add(b, figure(c, yearCalendar(jobj(c.page, "calendar"), c.W >= 760), c.W, jstr(c.page, "days")), c.narrow ? sp::xl : 36);
    GtkWidget *facts = c.narrow ? vbox(sp::s) : hbox(sp::xl);
    add(facts, field(c.page, "headline", c.narrow ? 20 : 21, 800, nullptr));
    for (const char *k : {"streak", "days"})
        add(facts, field(c.page, k, c.narrow ? 16 : 18, 500, "yor-dim"));
    if (!c.narrow)
        gtk_box_set_homogeneous(GTK_BOX(facts), TRUE);
    for (GtkWidget *x = gtk_widget_get_first_child(facts); x; x = gtk_widget_get_next_sibling(x))
        gtk_widget_set_valign(x, GTK_ALIGN_BASELINE_FILL);
    add(b, facts, c.narrow ? sp::xl : 32);
    return b;
}

// A person beside (above, on a phone) their name and texts.
GtkWidget *personHead(Ctx &c, double size, const std::function<void(GtkWidget *, double)> &texts, double maxPx)
{
    const std::string name = jstr(c.page, "name");
    const double tw = c.narrow ? c.W : c.W - size - 48;
    GtkWidget *t = fixedCol(tw, 0);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    add(t, eyebrow(c));
    add(t, bigText(name, tw, c.narrow ? 3 : 2, maxPx, 28, 900), sp::xs);
    texts(t, tw);
    GtkWidget *b = c.narrow ? vbox(sp::l) : hbox(48);
    GtkWidget *who = person(name, jstr(c.page, "image"), size);
    gtk_widget_set_valign(who, GTK_ALIGN_CENTER);
    add(b, who);
    add(b, t);
    return b;
}

GtkWidget *topArtist(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, personHead(c, c.narrow ? 190 : std::clamp(c.H * 0.46, 180.0, 340.0), [&](GtkWidget *t, double) {
        add(t, field(c.page, "time", c.narrow ? 38 : 54, 800, "yor-accent"), sp::m);
        add(t, field(c.page, "share", c.narrow ? 17 : 21, 600, nullptr));
        add(t, richLabel(c, jarr(c.page, "discography"), c.narrow ? 16 : 18, 500, "yor-dim"), sp::m);
        add(t, field(c.page, "also", c.narrow ? 16 : 18), sp::xs);
    }, c.narrow ? 54 : 92));
    JsonArray *albums = jarr(c.page, "albums");
    const gint64 more = jint(c.page, "more");
    const int n = int(jlen(albums)) + (more > 0 ? 1 : 0);
    if (!n)
        return b;
    const int gap = c.narrow ? 12 : 20;
    const bool named = n <= 7;
    const double size = c.narrow ? (named ? std::floor((c.W - 2 * gap) / 3) : wallSize(n, c.W, 300, 8, 54, 110))
                        : named ? std::min(140.0, std::floor((c.W - (n - 1) * gap) / n))
                                : wallSize(n, c.W, 190, 10, 64, 110);
    GtkWidget *w = wrapBox(named ? gap : c.narrow ? 8 : 10);
    for (guint i = 0; i < jlen(albums); ++i) {
        JsonObject *a = jat(albums, i);
        GtkWidget *x = named ? tile(a, size, false) : art(a, size);
        if (jhas(a, "played") && !jbool(a, "played")) {
            GtkWidget *pic = named ? gtk_widget_get_first_child(x) : x;
            gtk_widget_add_css_class(pic, "yor-unplayed");
            gtk_widget_set_tooltip_text(pic, (nameOf(a) + "\nNot played this year").c_str());
        }
        adw_wrap_box_append(ADW_WRAP_BOX(w), x);
    }
    if (more > 0) {   // the rest of the discography: a few of its covers under the count
        GtkWidget *ov = gtk_overlay_new();
        gtk_widget_set_valign(ov, GTK_ALIGN_START);
        GtkWidget *back = gtk_fixed_new();
        const double half = std::floor(size / 2);
        for (guint i = 0; i < std::min<guint>(4, jlen(jarr(c.page, "moreImages"))); ++i) {
            GtkWidget *p = cover(jstrAt(jarr(c.page, "moreImages"), i), int(half), CoverShape::Square, "media-optical-cd-audio-symbolic", "yor-quarter");
            gtk_fixed_put(GTK_FIXED(back), p, (i % 2) * half, (i / 2) * half);
        }
        gtk_widget_set_size_request(back, int(size), int(size));
        gtk_widget_set_opacity(back, 0.3);
        gtk_overlay_set_child(GTK_OVERLAY(ov), back);
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), plusTile("+" + fmtThousands(more), size));
        gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
        gtk_widget_add_css_class(ov, "yor-round");
        adw_wrap_box_append(ADW_WRAP_BOX(w), ov);
    }
    add(b, within(w, c.W), c.narrow ? sp::xl : 40);
    return b;
}

// A cover leaning a little, on the room its corners need.
GtkWidget *leaning(JsonObject *a, double size, double degrees)
{
    const double m = std::ceil(size * 0.045);
    GtkWidget *f = gtk_fixed_new(), *x = art(a, size);
    gtk_fixed_put(GTK_FIXED(f), x, 0, 0);
    const graphene_point_t middle = GRAPHENE_POINT_INIT(float(m + size / 2), float(m + size / 2)), corner = GRAPHENE_POINT_INIT(float(-size / 2), float(-size / 2));
    GskTransform *t = gsk_transform_translate(nullptr, &middle);
    t = gsk_transform_rotate(t, float(degrees));
    t = gsk_transform_translate(t, &corner);
    gtk_fixed_set_child_transform(GTK_FIXED(f), x, t);
    gsk_transform_unref(t);
    gtk_widget_set_size_request(f, int(size + 2 * m), int(size + 2 * m));
    gtk_widget_set_halign(f, GTK_ALIGN_START);
    return f;
}

GtkWidget *soundedLike(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c));
    add(b, bigRich(c, jarr(c.page, "headline"), c.W, c.narrow ? 4 : 2, c.narrow ? 50 : 86, 28), sp::xs);
    add(b, field(c.page, "line", c.narrow ? 17 : 21), sp::m);
    JsonArray *albums = jarr(c.page, "albums");
    const int n = int(jlen(albums));
    if (!n)
        return b;
    const int gap = c.narrow ? 14 : 24, cols = c.narrow ? 2 : std::min(n, n > 6 ? (n + 1) / 2 : n);
    const double cell = std::floor((c.W - (cols - 1) * gap) / cols), size = std::floor(std::min((cell - 2) / 1.09, c.narrow ? 220.0 : 250.0));
    static const double lean[] = {-3.0, 2.2, -1.6, 3.0};
    GtkWidget *w = wrapBox(gap);
    for (int i = 0; i < n; ++i) {
        JsonObject *a = jat(albums, guint(i));
        const double m = std::ceil(size * 0.045);
        GtkWidget *t = fixedCol(size + 2 * m, sp::xs);
        gtk_widget_set_valign(t, GTK_ALIGN_START);
        add(t, leaning(a, size, lean[i % 4]));
        GtkWidget *title = para(jstr(a, "title"), c.narrow ? 15 : 17, 700), *by = field(a, "artist", c.narrow ? 14 : 16);
        for (GtkWidget *l : {title, by})
            if (l)
                gtk_widget_set_margin_start(l, int(m));
        add(t, title);
        add(t, by);
        adw_wrap_box_append(ADW_WRAP_BOX(w), t);
    }
    add(b, within(w, c.W), c.narrow ? sp::xl : 36);
    return b;
}

// Two groups of covers side by side (one under the other on a phone).
GtkWidget *halves(Ctx &c, const std::vector<std::function<GtkWidget *(double)>> &make)
{
    const size_t cols = c.narrow || make.size() < 2 ? 1 : 2;
    const double w = cols == 2 ? std::floor((c.W - 48) / 2) : c.W;
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(g), 48);
    gtk_grid_set_row_spacing(GTK_GRID(g), 28);
    for (size_t i = 0; i < make.size(); ++i) {
        GtkWidget *x = make[i](w);
        gtk_widget_set_valign(x, GTK_ALIGN_START);
        gtk_grid_attach(GTK_GRID(g), x, int(i % cols), int(i / cols), 1, 1);
    }
    return g;
}

GtkWidget *coverRow(Ctx &c, JsonArray *albums, double w, bool artist)
{
    const int n = std::max(3, std::min(5, int(jlen(albums)))), gap = c.narrow ? 12 : 16;
    const double size = std::min(c.narrow ? 200.0 : 150.0, std::floor((w - (n - 1) * gap) / n));
    GtkWidget *b = wrapBox(gap);
    for (guint i = 0; i < jlen(albums); ++i)
        adw_wrap_box_append(ADW_WRAP_BOX(b), tile(jat(albums, i), size, artist));
    return within(b, w);
}

GtkWidget *yourComposer(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, personHead(c, c.narrow ? 120 : 200, [&](GtkWidget *t, double) {
        add(t, richLabel(c, jarr(c.page, "line"), c.narrow ? 16 : 19, 500, "yor-dim"), sp::s);
        add(t, richLabel(c, jarr(c.page, "hook"), c.narrow ? 19 : 23, 700), sp::m);
    }, c.narrow ? 48 : 76));
    std::vector<std::function<GtkWidget *(double)>> parts;
    auto head = [&c](const std::string &name, const std::string &detail, const std::string &time, double w) {
        GtkWidget *row = hbox(sp::m);
        gtk_widget_set_size_request(row, int(w), -1);
        GtkWidget *t = vbox(0);
        gtk_widget_set_hexpand(t, TRUE);
        add(t, para(name, c.narrow ? 17 : 19, 700));
        if (!detail.empty())
            add(t, para(detail, c.narrow ? 15 : 16, 500, "yor-dim"));
        add(row, t);
        if (!time.empty()) {
            GtkWidget *l = label(time, {"yor-accent"});
            setFont(l, c.narrow ? 19 : 22, 800);
            gtk_widget_set_valign(l, GTK_ALIGN_START);
            add(row, l);
        }
        return row;
    };
    JsonArray *ps = jarr(c.page, "performers");
    for (guint i = 0; i < jlen(ps); ++i)
        parts.push_back([&c, head, o = jat(ps, i)](double w) {
            GtkWidget *x = vbox(sp::m);
            add(x, head(jstr(o, "name"), "", jstr(o, "time"), w));
            if (jlen(jarr(o, "albums")))
                add(x, coverRow(c, jarr(o, "albums"), w, false));
            return x;
        });
    if (JsonObject *o = jobj(c.page, "others"); o && !jstr(o, "name").empty())
        parts.push_back([head, o](double w) { return head(jstr(o, "name"), jstr(o, "detail"), jstr(o, "time"), w); });
    add(b, halves(c, parts), c.narrow ? 28 : 40);
    return b;
}

GtkWidget *creditedPerformer(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, personHead(c, c.narrow ? 160 : std::clamp(c.H * 0.36, 160.0, 260.0), [&](GtkWidget *t, double) {
        add(t, richLabel(c, jarr(c.page, "line"), c.narrow ? 18 : 23, 600), sp::s);
        add(t, field(c.page, "summary", c.narrow ? 16 : 18), sp::s);
    }, c.narrow ? 50 : 80));
    std::vector<std::function<GtkWidget *(double)>> parts;
    JsonArray *gs = jarr(c.page, "groups");
    for (guint i = 0; i < jlen(gs); ++i)
        parts.push_back([&c, o = jat(gs, i)](double w) {
            GtkWidget *x = fixedCol(w, sp::m);
            add(x, richLabel(c, jarr(o, "label"), c.narrow ? 19 : 22, 800));
            if (jlen(jarr(o, "albums")))
                add(x, coverRow(c, jarr(o, "albums"), w, true));
            return x;
        });
    add(b, halves(c, parts), c.narrow ? 28 : 40);
    return b;
}

GtkWidget *genres(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c));
    add(b, bigRich(c, jarr(c.page, "headline"), c.W, c.narrow ? 5 : 2, c.narrow ? 36 : 56, 24), sp::xs);
    add(b, richLabel(c, jarr(c.page, "line"), c.narrow ? 16 : 19, 500, "yor-dim"), sp::m);
    JsonArray *top = jarr(c.page, "top"), *rest = jarr(c.page, "rest");
    std::vector<int> shares;
    for (JsonArray *a : {top, rest})
        for (guint i = 0; i < jlen(a); ++i)
            shares.push_back(int(jint(jat(a, i), "share")));
    add(b, figure(c, shareBar(shares), c.W, "Share of your listening by genre"), 32);
    const int gap = c.narrow ? 28 : 36, n = std::max(1, int(jlen(top)));
    const double w = c.narrow ? c.W : std::floor((c.W - (n - 1) * gap) / n);
    GtkWidget *cols = c.narrow ? vbox(sp::xl) : hbox(gap);
    for (guint i = 0; i < jlen(top); ++i) {
        JsonObject *g = jat(top, i);
        GtkWidget *x = fixedCol(w, 0);
        gtk_widget_set_valign(x, GTK_ALIGN_START);
        static const double sizes[] = {92, 72, 60};
        GtkWidget *num = para(std::to_string(jint(g, "share")) + "%", (c.narrow ? 0.7 : 1) * sizes[std::min(i, 2u)], 900, "yor-accent");
        if (!c.narrow) {
            gtk_widget_set_size_request(num, -1, 112);
            gtk_label_set_yalign(GTK_LABEL(num), 1);
        }
        add(x, num);
        add(x, para(jstr(g, "name"), c.narrow ? 22 : 27, 800));
        GtkWidget *who = hbox(sp::m);
        const bool has = !jstr(g, "image").empty() || !jstr(g, "artist").empty() || !jstr(g, "album").empty();
        if (has) {
            if (jbool(g, "round"))
                add(who, person(jstr(g, "artist"), jstr(g, "image"), 72));
            else
                add(who, art(g, 72));
            GtkWidget *t = vbox(0);
            gtk_widget_set_hexpand(t, TRUE);
            gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
            add(t, field(g, "artist", 17, 700, nullptr));
            add(t, field(g, "album", 15));
            add(who, t);
            add(x, who, sp::m);
        }
        add(cols, x);
    }
    add(b, cols, c.narrow ? sp::xl : sp::s);
    if (jlen(rest) || jint(c.page, "othersShare") > 0) {
        GtkWidget *w2 = wrapBox(sp::s);
        auto chip = [&](const std::string &name, gint64 share) {
            GtkWidget *l = label(name + "  " + std::to_string(share) + "%", {"yor-chip"});
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            setFont(l, 15, 600);
            adw_wrap_box_append(ADW_WRAP_BOX(w2), l);
        };
        for (guint i = 0; i < jlen(rest); ++i)
            chip(jstr(jat(rest, i), "name"), jint(jat(rest, i), "share"));
        if (jint(c.page, "othersShare") > 0)
            chip("Others", jint(c.page, "othersShare"));
        add(b, within(w2, c.W), 32);
    }
    return b;
}

GtkWidget *wallPage(Ctx &c, const char *tiles)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c));
    add(b, bigRich(c, jarr(c.page, "headline"), c.W, c.narrow ? 4 : 2, c.narrow ? 40 : 60, 24), sp::xs);
    add(b, field(c.page, "line", c.narrow ? 17 : 20), sp::m);
    add(b, wall(c, jarr(c.page, tiles), jint(c.page, "more"), std::max(240.0, c.H - (c.narrow ? 260 : 260))), c.narrow ? sp::xl : 32);
    return b;
}

GtkWidget *listRow(Ctx &c, const std::string &rank, JsonObject *a, double size, bool showCover)
{
    GtkWidget *r = hbox(sp::m);
    if (!rank.empty()) {
        GtkWidget *n = label(rank, {"yor-accent", "numeric"}, 1.0f);
        setFont(n, c.narrow ? 17 : 19, 800);
        gtk_widget_set_size_request(n, 26, -1);
        add(r, n);
    }
    if (showCover)
        add(r, art(a, size));
    GtkWidget *t = vbox(0);
    gtk_widget_set_hexpand(t, TRUE);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    add(t, para(jstr(a, "title"), c.narrow ? 16 : 17, 700));
    add(t, field(a, "artist", 15));
    add(r, t);
    const std::string end = jstr(a, "time").empty() ? jstr(a, "plays") : jstr(a, "time");
    if (!end.empty()) {
        GtkWidget *l = label(end, {"yor-accent", "numeric"}, 1.0f);
        setFont(l, c.narrow ? 15 : 16, 700);
        add(r, l);
    }
    return r;
}

GtkWidget *biggestMonth(Ctx &c)
{
    const double calW = c.narrow ? c.W : std::min(420.0, c.W * 0.40), tw = c.narrow ? c.W : c.W - calW - 64;
    GtkWidget *t = fixedCol(tw, 0);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    add(t, eyebrow(c));
    add(t, bigText(jstr(c.page, "month"), tw, 1, c.narrow ? 84 : 132, 36, 900, "yor-accent"));
    add(t, field(c.page, "headline", c.narrow ? 26 : 36, 800, nullptr));
    add(t, richLabel(c, jarr(c.page, "line"), c.narrow ? 16 : 19, 500, "yor-dim"), sp::s);
    GtkWidget *cal = fixedCol(calW, sp::s);
    gtk_widget_set_valign(cal, GTK_ALIGN_CENTER);
    add(cal, figure(c, monthCalendar(jobj(c.page, "calendar")), calW, "Days with music in " + jstr(c.page, "month") + ": " + std::to_string(jlen(jarr(jobj(c.page, "calendar"), "played")))));
    add(cal, field(c.page, "through", 15));
    GtkWidget *rows = vbox(sp::m);
    JsonArray *albums = jarr(c.page, "albums");
    for (guint i = 0; i < jlen(albums); ++i)
        add(rows, listRow(c, "", jat(albums, i), c.narrow ? 60 : 72, true));
    add(rows, field(c.page, "note", c.narrow ? 15 : 16));
    if (c.narrow) {
        GtkWidget *b = fixedCol(c.W, sp::xl);
        add(b, t);
        add(b, cal);
        add(b, rows);
        return b;
    }
    add(t, rows, 32);
    GtkWidget *b = hbox(64);
    add(b, t);
    add(b, cal);
    return b;
}

GtkWidget *soundOfYourYear(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c));
    add(b, bigText(jstr(c.page, "headline"), c.W, c.narrow ? 4 : 2, c.narrow ? 50 : 88, 28), sp::xs);
    add(b, field(c.page, "line", c.narrow ? 17 : 21), sp::m);
    std::string says;
    for (guint i = 0; i < jlen(jarr(c.page, "bars")); ++i)
        says += (i ? ", " : "") + jstr(jat(jarr(c.page, "bars"), i), "label") + " " + std::to_string(jint(jat(jarr(c.page, "bars"), i), "share")) + "%";
    add(b, figure(c, soundBars(c.page, c.narrow ? 0.95 : 1.15), c.W, says), c.narrow ? 28 : 44);
    add(b, field(c.page, "note", c.narrow ? 15 : 16), sp::xl);
    return b;
}

GtkWidget *topAlbums(Ctx &c)
{
    JsonArray *albums = jarr(c.page, "albums");
    JsonObject *first = jat(albums, 0);
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c));
    add(b, bigText(jstr(c.page, "headline"), c.W, 2, c.narrow ? 38 : 60, 24), sp::xs);
    if (!first)
        return b;
    const bool alone = jlen(albums) == 1;
    const double lead = c.narrow ? std::min(c.W, 300.0) : std::clamp(c.H - 330, 220.0, 400.0), lw = c.narrow || alone ? c.W : lead;
    GtkWidget *one = fixedCol(lw, 0);
    gtk_widget_set_valign(one, GTK_ALIGN_START);
    add(one, art(first, lead));
    GtkWidget *line = hbox(sp::m);
    GtkWidget *names = vbox(0);
    gtk_widget_set_hexpand(names, TRUE);
    add(names, bigText(jstr(first, "title"), lw - 120, 3, c.narrow ? 24 : 30, 18, 800));
    add(names, field(first, "artist", c.narrow ? 16 : 18));
    add(line, names);
    if (GtkWidget *time = field(first, "time", c.narrow ? 22 : 28, 800, "yor-accent", 1)) {
        gtk_label_set_wrap(GTK_LABEL(time), FALSE);
        gtk_label_set_max_width_chars(GTK_LABEL(time), -1);
        gtk_widget_set_hexpand(time, FALSE);
        gtk_widget_set_valign(time, GTK_ALIGN_START);
        add(line, time);
    }
    add(one, line, sp::m);
    add(one, field(first, "note", c.narrow ? 15 : 17), sp::xs);
    GtkWidget *rows = vbox(sp::l);
    gtk_widget_set_hexpand(rows, TRUE);
    gtk_widget_set_valign(rows, GTK_ALIGN_START);
    for (guint i = 1; i < jlen(albums); ++i)
        add(rows, listRow(c, std::to_string(i + 1), jat(albums, i), c.narrow ? 64 : std::clamp(lead / 4 - 14, 64.0, 88.0), true));
    GtkWidget *both = c.narrow ? vbox(28) : hbox(48);
    add(both, one);
    if (!alone)
        add(both, rows);
    add(b, both, c.narrow ? sp::xl : 32);
    return b;
}

// A button that follows one of the prop's {state, text} objects, a failure said in `fails`.
GtkWidget *stateButton(Ctx &c, const char *prop, const char *method, const std::string &rest, const char *icon, const char *doneState, const char *name, bool filled,
                       GtkWidget *fails)
{
    GtkWidget *btn = pillButton(rest, icon, name, filled, [method] { S().call(method); });
    GtkWidget *fail = para("", 15, 600, "yor-dim");
    gtk_accessible_update_property(GTK_ACCESSIBLE(btn), GTK_ACCESSIBLE_PROPERTY_LABEL, rest.c_str(), -1);
    gtk_widget_set_margin_top(fail, sp::s);
    add(fails, fail);
    const std::string p = prop, done = doneState, still = rest, ic = icon;
    c.sync->push_back([btn, fail, p, done, still, ic] {
        JsonObject *o = jobj(S().propObj("yearOnRecord"), p.c_str());
        const std::string st = jstr(o, "state"), text = jstr(o, "text");
        const bool isDone = !done.empty() && st == done;
        const std::string says = st == "failed" || text.empty() ? still : text;
        setPill(btn, says, isDone ? "object-select-symbolic" : ic.c_str());
        gtk_accessible_update_property(GTK_ACCESSIBLE(btn), GTK_ACCESSIBLE_PROPERTY_LABEL, says.c_str(), -1);
        gtk_widget_set_sensitive(btn, st != "busy" && !isDone);
        gtk_label_set_text(GTK_LABEL(fail), st == "failed" ? text.c_str() : "");
        gtk_widget_set_visible(fail, st == "failed" && !text.empty());
    });
    return btn;
}

GtkWidget *topTracks(Ctx &c)
{
    JsonArray *tracks = jarr(c.page, "tracks");
    JsonObject *first = jat(tracks, 0);
    const double lw = c.narrow ? c.W : std::min(330.0, c.W * 0.31);
    GtkWidget *lead = fixedCol(lw, 0);
    gtk_widget_set_valign(lead, GTK_ALIGN_START);
    add(lead, bigText(jstr(c.page, "eyebrow"), lw, 2, c.narrow ? 46 : 54, 28, 900, "yor-accent"));
    if (first) {
        add(lead, art(first, c.narrow ? std::min(240.0, c.W) : std::min(lw, std::max(180.0, c.H - 400))), sp::l);
        add(lead, bigText(jstr(first, "title"), lw, 3, c.narrow ? 28 : 32, 20), sp::m);
        add(lead, field(first, "artist", c.narrow ? 16 : 18));
        if (jstr(first, "album") != jstr(first, "title"))
            add(lead, field(first, "album", c.narrow ? 15 : 16));
        const std::string line = jstr(c.page, "line");   // it starts with the first track's plays
        add(lead, para(line.empty() ? jstr(first, "plays") : line, c.narrow ? 17 : 18, 700), sp::m);
    }
    if (jbool(c.page, "canSave")) {
        GtkWidget *w = wrapBox(sp::s), *fails = vbox(0);
        adw_wrap_box_append(ADW_WRAP_BOX(w), stateButton(c, "play", "yearOnRecordPlay", "Play", "media-playback-start-symbolic", "", "yor-play", true, fails));
        adw_wrap_box_append(ADW_WRAP_BOX(w), stateButton(c, "playlist", "yearOnRecordSavePlaylist", "Save as a playlist", "list-add-symbolic", "saved", "yor-save-playlist", false, fails));
        add(lead, within(w, lw), sp::l);
        add(lead, fails);
    }
    bool art = false;
    for (guint i = 1; i < jlen(tracks); ++i)
        art = art || !jstr(jat(tracks, i), "image").empty();
    const int cols = c.narrow || c.W < 900 ? 1 : 2, n = int(jlen(tracks)) - 1, perCol = (n + cols - 1) / cols;
    const double gap = 40, cw = c.narrow ? c.W : std::floor((c.W - lw - 56 - (cols - 1) * gap) / cols);
    GtkWidget *lists = hbox(int(gap));
    gtk_widget_set_valign(lists, GTK_ALIGN_START);
    for (int k = 0; k < cols; ++k) {
        GtkWidget *col = fixedCol(cw, sp::s + 2);
        for (int i = 1 + k * perCol; i <= std::min(n, (k + 1) * perCol); ++i)
            add(col, listRow(c, std::to_string(jint(jat(tracks, guint(i)), "rank")), jat(tracks, guint(i)), 44, art));
        add(lists, col);
    }
    GtkWidget *b = c.narrow ? vbox(28) : hbox(56);
    add(b, lead);
    if (n > 0)
        add(b, lists);
    return b;
}

GtkWidget *forNext(Ctx &c)
{
    JsonObject *a = jobj(c.page, "album");
    const double size = c.narrow ? std::min(c.W, 300.0) : std::clamp(c.H * 0.68, 240.0, 460.0), tw = c.narrow ? c.W : c.W - size - 56;
    GtkWidget *t = fixedCol(tw, 0);
    gtk_widget_set_valign(t, GTK_ALIGN_CENTER);
    add(t, eyebrow(c));
    add(t, bigText(jstr(a, "title"), tw, 4, c.narrow ? 44 : 76, 26, 900), sp::xs);
    const std::string by = jstr(a, "artist"), year = jstr(c.page, "year");
    if (!by.empty() || !year.empty())
        add(t, para(by.empty() || year.empty() ? by + year : by + " · " + year, c.narrow ? 18 : 22, 600, "yor-dim"), sp::s);
    add(t, field(c.page, "headline", c.narrow ? 19 : 23, 800, nullptr), sp::xl);
    add(t, richLabel(c, jarr(c.page, "reason"), c.narrow ? 16 : 19, 500, "yor-dim"), sp::xs);
    if (jbool(c.page, "canAdd")) {
        GtkWidget *fails = vbox(0);
        add(t, stateButton(c, "listenLater", "yearOnRecordListenLater", "Add to Listen Later", "list-add-symbolic", "added", "yor-listen-later", true, fails), sp::xl);
        add(t, fails);
    }
    GtkWidget *b = c.narrow ? vbox(sp::xl) : hbox(56);
    add(b, art(a, size));
    add(b, t);
    return b;
}

GtkWidget *endCredits(Ctx &c)
{
    GtkWidget *b = fixedCol(c.W, 0);
    add(b, eyebrow(c, 0.5f));
    add(b, bigText(jstr(c.page, "headline"), c.W, 1, c.narrow ? 110 : 150, 40, 900, "yor-accent", 0.5f));
    JsonArray *rows = jarr(c.page, "rows");
    GtkWidget *g = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(g), TRUE);
    gtk_grid_set_column_spacing(GTK_GRID(g), sp::xl);
    gtk_grid_set_row_spacing(GTK_GRID(g), sp::m);
    for (guint i = 0; i < jlen(rows); ++i) {
        GtkWidget *role = para(jstr(jat(rows, i), "role"), c.narrow ? 16 : 19, 500, "yor-dim", 1.0f), *name = para(jstr(jat(rows, i), "name"), c.narrow ? 17 : 21, 800);
        for (GtkWidget *l : {role, name})
            gtk_widget_set_valign(l, GTK_ALIGN_BASELINE_FILL);
        gtk_grid_attach(GTK_GRID(g), role, 0, int(i), 1, 1);
        gtk_grid_attach(GTK_GRID(g), name, 1, int(i), 1, 1);
    }
    add(b, g, sp::l);
    JsonArray *months = jarr(c.page, "months");
    if (!jlen(months))
        return b;
    // The months read down the columns, which end at about the same height.
    const int cols = c.narrow ? 1 : std::min(3, int(jlen(months)));
    const int gap = 40;
    const double w = std::floor((c.W - (cols - 1) * gap) / cols);
    int total = 0;
    for (guint i = 0; i < jlen(months); ++i)
        total += 2 + 2 * int(jlen(jarr(jat(months, i), "tracks")));
    GtkWidget *line = hbox(gap), *col = nullptr;
    int used = 0, k = 0;
    for (guint i = 0; i < jlen(months); ++i) {
        JsonObject *m = jat(months, i);
        const int size = 2 + 2 * int(jlen(jarr(m, "tracks")));
        if (!col || (k < cols && used + size / 2 > total * k / cols)) {
            col = fixedCol(w, sp::xl);
            add(line, col);
            ++k;
        }
        used += size;
        GtkWidget *x = vbox(sp::s);
        add(x, para(jstr(m, "month"), c.narrow ? 19 : 21, 800, "yor-accent", 0.5f));
        for (guint t = 0; t < jlen(jarr(m, "tracks")); ++t) {
            JsonObject *o = jat(jarr(m, "tracks"), t);
            GtkWidget *q = vbox(0);
            add(q, para(jstr(o, "title"), 16, 700, nullptr, 0.5f));
            add(q, field(o, "artist", 15, 500, "yor-dim", 0.5f));
            add(x, q);
        }
        add(col, x);
    }
    add(b, line, 48);
    return b;
}

const std::vector<std::pair<const char *, GtkWidget *(*)(Ctx &)>> kPages = {
    {"opening", opening},
    {"timeWellSpent", timeWellSpent},
    {"topArtist", topArtist},
    {"soundedLike", soundedLike},
    {"yourComposer", yourComposer},
    {"creditedPerformer", creditedPerformer},
    {"genres", genres},
    {"shelf", [](Ctx &c) { return wallPage(c, "tiles"); }},
    {"startToFinish", [](Ctx &c) { return wallPage(c, "albums"); }},
    {"biggestMonth", biggestMonth},
    {"soundOfYourYear", soundOfYourYear},
    {"topAlbums", topAlbums},
    {"topTracks", topTracks},
    {"forNext", forNext},
    {"endCredits", endCredits},
};

} // namespace

bool knownKind(const std::string &kind)
{
    return std::any_of(kPages.begin(), kPages.end(), [&](const auto &p) { return kind == p.first; });
}

GtkWidget *buildPage(Ctx &c)
{
    const std::string kind = jstr(c.page, "kind");
    for (const auto &[k, make] : kPages)
        if (kind == k)
            return make(c);
    return nullptr;
}

GtkWidget *para(const std::string &text, double px, int weight, const char *cls, float xalign)
{
    GtkWidget *l = gtk_label_new(text.c_str());
    wraps(l, xalign);
    if (cls)
        gtk_widget_add_css_class(l, cls);
    setFont(l, px, weight);
    return l;
}

GtkWidget *bigText(const std::string &text, double width, int lines, double maxPx, double minPx, int weight, const char *cls, float xalign)
{
    if (text.empty())
        return nullptr;
    return para(text, fitPx(gtk_widget_get_pango_context(GTK_WIDGET(app().win)), text, width, lines, maxPx, minPx, weight), weight, cls, xalign);
}

GtkWidget *pillButton(const std::string &text, const char *icon, const char *name, bool filled, std::function<void()> fn)
{
    GtkWidget *b = gtk_button_new();
    GtkWidget *box = hbox(sp::s);
    GtkWidget *img = gtk_image_new(), *l = gtk_label_new(nullptr);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_box_append(GTK_BOX(box), img);
    gtk_box_append(GTK_BOX(box), l);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    gtk_button_set_child(GTK_BUTTON(b), box);
    g_object_set_data(G_OBJECT(b), "img", img);
    g_object_set_data(G_OBJECT(b), "label", l);
    addClasses(b, {"yor-pill"});
    if (filled)
        gtk_widget_add_css_class(b, "filled");
    gtk_widget_set_name(b, name);
    gtk_widget_set_halign(b, GTK_ALIGN_START);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    setPill(b, text, icon);
    onClick(b, std::move(fn));
    return b;
}

void setPill(GtkWidget *b, const std::string &text, const char *icon)
{
    auto *img = GTK_IMAGE(g_object_get_data(G_OBJECT(b), "img"));
    gtk_image_set_from_icon_name(img, icon);
    gtk_widget_set_visible(GTK_WIDGET(img), icon && *icon);
    gtk_label_set_text(GTK_LABEL(g_object_get_data(G_OBJECT(b), "label")), text.c_str());
}

} // namespace loom::gtk::yor
