#include "focus.h"
#include "../spacing.h"

#include "lists.h"

#include <algorithm>
#include <map>
#include <set>

#include "home_more.h"
#include "settings.h"
#include <memory>

namespace loom::gtk::focus {

namespace {

Store &S() { return app().store; }

// The browser the functions below work on: "albums" (prop albumsView) or a browserViews page. The public
// entry points set it from their `page` argument for the time they run.
std::string g_page = "albums";
struct PageScope {
    std::string prev;
    explicit PageScope(const std::string &page) : prev(g_page)
    {
        if (!page.empty())
            g_page = page;   // "" keeps the page the caller is already working on
    }
    ~PageScope() { g_page = prev; }
};

JsonObject *view()
{
    if (g_page == "albums")
        return S().propObj("albumsView");
    return jobj(S().propObj("browserViews"), g_page.c_str());
}

// What the Focus panel says about a value it counts: albums, tracks, artists, ...
const char *thingOf()
{
    return g_page == "tracks" ? "tracks" : g_page == "artists" ? "artists" : g_page == "composers" ? "composers" : g_page == "works" ? "compositions" : "albums";
}

// Columns that hold one value: picking another replaces it.
bool singleColumn(const std::string &column, const std::string &id)
{
    return column == "decade" || column == "mostplayed" || column == "played" || column == "added" || (column == "rating" && id != "picks");
}

std::string chipText(const std::string &column, JsonObject *value)
{
    if (column == "mostplayed")
        return jstr(value, "id") + " Most played";
    if (column == "played")
        return jstr(value, "id") == "7300" ? "Played" : "Played in the last " + lower(jstr(value, "text"));
    if (column == "added")
        return "Added in the last " + lower(jstr(value, "text"));
    return jstr(value, "text");
}

bool isApplied(const std::string &column, const std::string &id)
{
    for (const J &x : applied())
        if (jstr(x.obj(), "column") == column && jstr(x.obj(), "id") == id)
            return true;
    return false;
}

std::string modeOf(const std::string &column)
{
    const std::string m = jstr(jobj(view(), "modes"), column.c_str());
    return m.empty() ? (column == "labels" ? "any" : "all") : m;
}

void applyRange(const std::string &columnId, const std::string &id, const std::string &text, int lo = 0, int hi = 0)
{
    auto f = applied();
    f.erase(std::remove_if(f.begin(), f.end(), [&](const J &x) { return jstr(x.obj(), "column") == columnId; }), f.end());
    J item{{"column", columnId}, {"id", id}, {"text", text}, {"exclude", false}};
    if (hi > 0) {
        item.set("min", lo);
        item.set("max", hi);
    }
    f.push_back(item);
    setApplied(f);
}

std::string isoDate(int daysAgo)
{
    GDateTime *now = g_date_time_new_now_local();
    GDateTime *then = g_date_time_add_days(now, -daysAgo);
    gchar *s = g_date_time_format(then, "%Y-%m-%d");
    std::string out = s ? s : "";
    g_free(s);
    g_date_time_unref(then);
    g_date_time_unref(now);
    return out;
}

bool validDate(const std::string &s)
{
    if (s.size() != 10 || s[4] != '-' || s[7] != '-')
        return false;
    for (size_t i = 0; i < 10; ++i)
        if (i != 4 && i != 7 && !g_ascii_isdigit(s[i]))
            return false;
    return true;
}

// --- the dialogs -----------------------------------------------------------------------------
AdwDialog *newDialog(const std::string &title, int width, int height, GtkWidget *content, GtkWidget *bottom, GtkWidget **headerOut = nullptr)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title.c_str());
    adw_dialog_set_content_width(d, width);
    if (height > 0)
        adw_dialog_set_content_height(d, height);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    if (headerOut)
        *headerOut = hb;
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), content);
    if (bottom)
        adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), bottom);
    adw_dialog_set_child(d, tv);
    return d;
}

GtkWidget *bottomBar(std::initializer_list<GtkWidget *> buttons)
{
    GtkWidget *box = hbox(sp::s);
    setMargins(box, sp::m);
    gtk_widget_set_halign(box, GTK_ALIGN_END);
    for (GtkWidget *b : buttons)
        gtk_box_append(GTK_BOX(box), b);
    return box;
}


// --- LB-16: the Year dialog (menu_focus_year): a histogram of the years with a min and a max handle ----------------------------
struct YearState {
    std::vector<std::pair<int, int>> bars;   // year, albums
    int minY = 0, maxY = 0, lo = 0, hi = 0, maxCount = 1;
};

struct YearClick {
    std::shared_ptr<YearState> st;
    GtkWidget *area, *mn, *mx;
};

GdkRGBA accentRgba()
{
    GdkRGBA *rgba = adw_style_manager_get_accent_color_rgba(adw_style_manager_get_default());
    GdkRGBA c = rgba ? *rgba : GdkRGBA{0.21f, 0.52f, 0.89f, 1.0f};
    if (rgba)
        gdk_rgba_free(rgba);
    return c;
}

void yearDialog(JsonObject *column)
{
    auto ys = std::make_shared<YearState>();
    JsonArray *arr = jarr(column, "years");
    for (guint i = 0; i < jlen(arr); ++i)
        ys->bars.emplace_back(int(jint(jat(arr, i), "year", 0)), int(jint(jat(arr, i), "count", 0)));
    if (ys->bars.empty())
        return;
    ys->minY = ys->bars.front().first;
    ys->maxY = ys->bars.back().first;
    for (const auto &b : ys->bars)
        ys->maxCount = std::max(ys->maxCount, b.second);
    ys->lo = ys->minY;
    ys->hi = ys->maxY;
    for (const J &x : applied())
        if (jstr(x.obj(), "column") == "decade" && jint(x.obj(), "max", 0) > 0) {
            ys->lo = std::clamp(int(jint(x.obj(), "min", ys->minY)), ys->minY, ys->maxY);
            ys->hi = std::clamp(int(jint(x.obj(), "max", ys->maxY)), ys->lo, ys->maxY);
        }
    const std::string page = g_page;
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l, sp::l, sp::s, sp::l);
    GtkWidget *summary = label("", {"title-4", "accent"}, 0.5f);
    gtk_widget_set_name(summary, "focus-year-summary");
    gtk_box_append(GTK_BOX(box), summary);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_set_name(area, "focus-year-histogram");
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 120);
    gtk_widget_set_hexpand(area, TRUE);
    gtk_accessible_update_property(GTK_ACCESSIBLE(area), GTK_ACCESSIBLE_PROPERTY_LABEL, "Albums per release year", -1);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), +[](GtkDrawingArea *a, cairo_t *cr, int w, int h, gpointer ud) {
        auto *st = static_cast<std::shared_ptr<YearState> *>(ud)->get();
        GdkRGBA fg;
        gtk_widget_get_color(GTK_WIDGET(a), &fg);
        const GdkRGBA ac = accentRgba();
        const double bw = double(w) / double(st->bars.size());
        for (size_t i = 0; i < st->bars.size(); ++i) {
            const int year = st->bars[i].first;
            const double bh = std::max(2.0, (h - 4) * double(st->bars[i].second) / double(st->maxCount));
            const bool in = year >= st->lo && year <= st->hi;
            gdk_cairo_set_source_rgba(cr, in ? &ac : &fg);
            if (!in)
                cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.22);
            cairo_rectangle(cr, double(i) * bw + std::min(1.0, bw / 4), h - bh, std::max(1.0, bw - 2 * std::min(1.0, bw / 4)), bh);
            cairo_fill(cr);
        }
    }, new std::shared_ptr<YearState>(ys), +[](gpointer d) { delete static_cast<std::shared_ptr<YearState> *>(d); });
    gtk_box_append(GTK_BOX(box), area);
    GtkWidget *minScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, ys->minY, ys->maxY, 1);
    GtkWidget *maxScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, ys->minY, ys->maxY, 1);
    gtk_widget_set_name(minScale, "focus-year-min");
    gtk_widget_set_name(maxScale, "focus-year-max");
    for (GtkWidget *sc : {minScale, maxScale}) {
        gtk_scale_set_digits(GTK_SCALE(sc), 0);
        gtk_scale_set_draw_value(GTK_SCALE(sc), TRUE);
        gtk_scale_set_value_pos(GTK_SCALE(sc), GTK_POS_TOP);
        gtk_widget_set_hexpand(sc, TRUE);
    }
    gtk_range_set_value(GTK_RANGE(minScale), ys->lo);
    gtk_range_set_value(GTK_RANGE(maxScale), ys->hi);
    // Roon's arrows step a handle by one year
    auto handleRow = [&](const char *title, GtkWidget *scale) {
        GtkWidget *row = hbox(sp::s);
        GtkWidget *t = label(title, {"dim-label", "caption"});
        gtk_widget_set_size_request(t, 64, -1);
        gtk_box_append(GTK_BOX(row), t);
        GtkWidget *dec = iconButton("go-previous-symbolic", "One year earlier", {"flat", "circular"});
        GtkWidget *inc = iconButton("go-next-symbolic", "One year later", {"flat", "circular"});
        gtk_widget_set_name(inc, (std::string(gtk_widget_get_name(scale)) + "-inc").c_str());
        onClick(dec, [scale] { gtk_range_set_value(GTK_RANGE(scale), gtk_range_get_value(GTK_RANGE(scale)) - 1); });
        onClick(inc, [scale] { gtk_range_set_value(GTK_RANGE(scale), gtk_range_get_value(GTK_RANGE(scale)) + 1); });
        gtk_box_append(GTK_BOX(row), dec);
        gtk_box_append(GTK_BOX(row), scale);
        gtk_box_append(GTK_BOX(row), inc);
        gtk_box_append(GTK_BOX(box), row);
    };
    handleRow("From", minScale);
    handleRow("To", maxScale);
    auto sync = [ys, summary, area] {
        gtk_label_set_text(GTK_LABEL(summary), (std::to_string(ys->lo) + " – " + std::to_string(ys->hi)).c_str());
        gtk_widget_queue_draw(area);
    };
    on(minScale, "value-changed", [=] {
        ys->lo = int(gtk_range_get_value(GTK_RANGE(minScale)));
        if (ys->hi < ys->lo)
            gtk_range_set_value(GTK_RANGE(maxScale), ys->lo);
        sync();
    });
    on(maxScale, "value-changed", [=] {
        ys->hi = int(gtk_range_get_value(GTK_RANGE(maxScale)));
        if (ys->lo > ys->hi)
            gtk_range_set_value(GTK_RANGE(minScale), ys->hi);
        sync();
    });
    // a click on the histogram moves the nearer handle there
    GtkGesture *click = gtk_gesture_click_new();
    auto *pr = new YearClick{ys, area, minScale, maxScale};
    g_signal_connect_data(click, "pressed", cb(+[](GtkGestureClick *, int, double x, double, gpointer ud) {
        auto *c = static_cast<YearClick *>(ud);
        const int w = std::max(1, gtk_widget_get_width(c->area));
        const int idx = std::clamp(int(x / w * double(c->st->bars.size())), 0, int(c->st->bars.size()) - 1);
        const int year = c->st->bars[size_t(idx)].first;
        gtk_range_set_value(GTK_RANGE(std::abs(year - c->st->lo) <= std::abs(year - c->st->hi) ? c->mn : c->mx), year);
    }), pr, +[](gpointer d, GClosure *) { delete static_cast<YearClick *>(d); }, GConnectFlags(0));
    gtk_widget_add_controller(area, GTK_EVENT_CONTROLLER(click));
    sync();
    GtkWidget *done = gtk_button_new_with_label("Done");
    addClasses(done, {"suggested-action", "pill"});
    gtk_widget_set_name(done, "focus-year-done");
    AdwDialog *d = newDialog("Year", 460, 0, box, bottomBar({done}));
    onClick(done, [d, ys, page] {
        PageScope sc(page);
        if (ys->lo == ys->minY && ys->hi == ys->maxY) {   // everything: no narrowing
            auto f = applied();
            f.erase(std::remove_if(f.begin(), f.end(), [](const J &x) { return jstr(x.obj(), "column") == "decade"; }), f.end());
            setApplied(f);
        } else {
            applyRange("decade", std::to_string(ys->lo), "Year: " + std::to_string(ys->lo) + "–" + std::to_string(ys->hi), ys->lo, ys->hi);
        }
        adw_dialog_close(d);
    });
    app().present(d);
}

// --- LB-22: the heat map of the import dates (menu_focus_added) --------------------------------------------------------------
struct HeatState {
    std::map<std::string, int> counts;   // YYYY-MM-DD -> albums
    std::vector<int> years;
    int maxCount = 1;
};

bool heatCell(int year, int week, int weekday, int *month, int *day)
{
    // week 0 holds January 1st at the weekday it falls on (Monday first)
    GDateTime *jan1 = g_date_time_new_local(year, 1, 1, 0, 0, 0);
    if (!jan1)
        return false;
    const int off = g_date_time_get_day_of_week(jan1) - 1;
    g_date_time_unref(jan1);
    const int doy = week * 7 + weekday - off;
    if (doy < 0)
        return false;
    GDateTime *d = g_date_time_new_local(year, 1, 1, 0, 0, 0);
    GDateTime *t = g_date_time_add_days(d, doy);
    g_date_time_unref(d);
    if (!t)
        return false;
    const bool same = g_date_time_get_year(t) == year;
    *month = g_date_time_get_month(t);
    *day = g_date_time_get_day_of_month(t);
    g_date_time_unref(t);
    return same;
}

char heatKey[16];
std::string heatDate(int year, int month, int day)
{
    g_snprintf(heatKey, sizeof heatKey, "%04d-%02d-%02d", year, month, day);
    return heatKey;
}

GtkWidget *heatMap(JsonObject *column, GtkWidget *fromEntry, GtkWidget *toEntry)
{
    auto hs = std::make_shared<HeatState>();
    JsonArray *days = jarr(column, "days");
    for (guint i = 0; i < jlen(days); ++i) {
        const std::string date = jstr(jat(days, i), "date");
        const int n = int(jint(jat(days, i), "count", 0));
        if (date.size() != 10 || n <= 0)
            continue;
        hs->counts[date] = n;
        hs->maxCount = std::max(hs->maxCount, n);
        const int y = std::atoi(date.c_str());
        if (std::find(hs->years.begin(), hs->years.end(), y) == hs->years.end())
            hs->years.push_back(y);
    }
    if (hs->years.empty())
        return nullptr;
    std::sort(hs->years.begin(), hs->years.end());
    const int cell = 6, gap = 2, labelW = 40, headH = 14;
    GtkWidget *box = vbox(sp::s);
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_set_name(area, "focus-added-heatmap");
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), labelW + 53 * (cell + gap));
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), headH + int(hs->years.size()) * (7 * (cell + gap) + 6));
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER);
    gtk_accessible_update_property(GTK_ACCESSIBLE(area), GTK_ACCESSIBLE_PROPERTY_LABEL, "Albums imported per day", -1);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), +[](GtkDrawingArea *a, cairo_t *cr, int, int, gpointer ud) {
        auto *st = static_cast<std::shared_ptr<HeatState> *>(ud)->get();
        GdkRGBA fg;
        gtk_widget_get_color(GTK_WIDGET(a), &fg);
        PangoLayout *pl = gtk_widget_create_pango_layout(GTK_WIDGET(a), nullptr);
        PangoFontDescription *fd = pango_font_description_from_string("Sans 7");
        pango_layout_set_font_description(pl, fd);
        pango_font_description_free(fd);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.7);
        static const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        for (int m = 0; m < 12; ++m) {
            cairo_move_to(cr, labelW + (m * 53.0 / 12.0) * (cell + gap), 0);
            pango_layout_set_text(pl, months[m], -1);
            pango_cairo_show_layout(cr, pl);
        }
        int row = 0;
        for (int y : st->years) {
            const int top = headH + row * (7 * (cell + gap) + 6);
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.7);
            cairo_move_to(cr, 0, top + 20);
            pango_layout_set_text(pl, std::to_string(y).c_str(), -1);
            pango_cairo_show_layout(cr, pl);
            for (int wk = 0; wk < 54; ++wk)
                for (int wd = 0; wd < 7; ++wd) {
                    int mo, dy;
                    if (!heatCell(y, wk, wd, &mo, &dy))
                        continue;
                    const auto it = st->counts.find(heatDate(y, mo, dy));
                    if (it == st->counts.end()) {
                        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.08);
                    } else {   // #AAC0FE to #5456D2
                        const double t = std::log(1.0 + it->second) / std::log(1.0 + st->maxCount);
                        cairo_set_source_rgb(cr, (0xAA + (0x54 - 0xAA) * t) / 255.0, (0xC0 + (0x56 - 0xC0) * t) / 255.0, (0xFE + (0xD2 - 0xFE) * t) / 255.0);
                    }
                    cairo_rectangle(cr, labelW + wk * (cell + gap), top + wd * (cell + gap), cell, cell);
                    cairo_fill(cr);
                }
            ++row;
        }
        g_object_unref(pl);
    }, new std::shared_ptr<HeatState>(hs), +[](gpointer d) { delete static_cast<std::shared_ptr<HeatState> *>(d); });
    // hover: the date and its count
    gtk_widget_set_has_tooltip(area, TRUE);
    g_signal_connect_data(area, "query-tooltip", cb(+[](GtkWidget *, int x, int y, gboolean, GtkTooltip *tip, gpointer ud) -> gboolean {
        auto *st = static_cast<std::shared_ptr<HeatState> *>(ud)->get();
        const int wk = (x - labelW) / (cell + gap), wd = ((y - headH) % (7 * (cell + gap) + 6)) / (cell + gap), row = (y - headH) / (7 * (cell + gap) + 6);
        if (x < labelW || y < headH || row < 0 || row >= int(st->years.size()) || wd > 6)
            return FALSE;
        int mo, dy;
        if (!heatCell(st->years[size_t(row)], wk, wd, &mo, &dy))
            return FALSE;
        const std::string date = heatDate(st->years[size_t(row)], mo, dy);
        const auto it = st->counts.find(date);
        gtk_tooltip_set_text(tip, (date + ": " + std::to_string(it == st->counts.end() ? 0 : it->second) + " added").c_str());
        return TRUE;
    }), new std::shared_ptr<HeatState>(hs), +[](gpointer d, GClosure *) { delete static_cast<std::shared_ptr<HeatState> *>(d); }, GConnectFlags(0));
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 220);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), area);
    gtk_box_append(GTK_BOX(box), sw);
    // one button per year: the whole year
    GtkWidget *yb = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(yb), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(yb), sp::s);
    for (int y : hs->years) {
        GtkWidget *b = gtk_button_new_with_label(std::to_string(y).c_str());
        addClasses(b, {"pill"});
        onClick(b, [y, fromEntry, toEntry] {
            gtk_editable_set_text(GTK_EDITABLE(fromEntry), (std::to_string(y) + "-01-01").c_str());
            gtk_editable_set_text(GTK_EDITABLE(toEntry), (std::to_string(y) + "-12-31").c_str());
        });
        adw_wrap_box_append(ADW_WRAP_BOX(yb), b);
    }
    gtk_box_append(GTK_BOX(box), yb);
    return box;
}

void dateRangeDialog(JsonObject *column)
{
    const std::string minDate = jstr(column, "minDate"), maxDate = jstr(column, "maxDate");
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l, sp::l, sp::s, sp::l);
    const std::string page = g_page;
    GtkWidget *note = label(std::string(thingOf() == std::string("albums") ? "Albums" : "Tracks") + " imported between two dates (YYYY-MM-DD).", {"dim-label"});   // Roon: "Import date"
    gtk_label_set_wrap(GTK_LABEL(note), TRUE);
    gtk_box_append(GTK_BOX(box), note);
    GtkWidget *group = adw_preferences_group_new();
    GtkWidget *from = adw_entry_row_new(), *to = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(from), "From");
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(to), "To");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), from);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(group), to);
    gtk_box_append(GTK_BOX(box), group);
    if (GtkWidget *heat = heatMap(column, from, to))
        gtk_box_prepend(GTK_BOX(box), heat);
    std::string curFrom = minDate.empty() ? isoDate(365) : minDate, curTo = maxDate.empty() ? isoDate(0) : maxDate;
    for (const J &x : applied()) {
        const std::string id = jstr(x.obj(), "id");
        if (jstr(x.obj(), "column") == "added" && id.find("..") != std::string::npos) {
            curFrom = id.substr(0, id.find(".."));
            curTo = id.substr(id.find("..") + 2);
        }
    }
    gtk_editable_set_text(GTK_EDITABLE(from), curFrom.c_str());
    gtk_editable_set_text(GTK_EDITABLE(to), curTo.c_str());

    GtkWidget *presets = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(presets), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(presets), sp::s);
    struct Preset {
        const char *label;
        int days;   // -1: this year, 0: all time
    };
    for (const Preset &p : {Preset{"Last 30 days", 30}, Preset{"Last 6 months", 182}, Preset{"This year", -1}, Preset{"All time", 0}}) {
        GtkWidget *b = gtk_button_new_with_label(p.label);
        addClasses(b, {"pill"});
        const int days = p.days;
        onClick(b, [from, to, days, minDate] {
            if (days == 0) {
                gtk_editable_set_text(GTK_EDITABLE(from), minDate.empty() ? isoDate(3650).c_str() : minDate.c_str());
                gtk_editable_set_text(GTK_EDITABLE(to), isoDate(0).c_str());
            } else if (days < 0) {
                GDateTime *now = g_date_time_new_now_local();
                gchar *y = g_date_time_format(now, "%Y-01-01");
                gtk_editable_set_text(GTK_EDITABLE(from), y);
                g_free(y);
                g_date_time_unref(now);
                gtk_editable_set_text(GTK_EDITABLE(to), isoDate(0).c_str());
            } else {
                gtk_editable_set_text(GTK_EDITABLE(from), isoDate(days).c_str());
                gtk_editable_set_text(GTK_EDITABLE(to), isoDate(0).c_str());
            }
        });
        adw_wrap_box_append(ADW_WRAP_BOX(presets), b);
    }
    gtk_box_append(GTK_BOX(box), presets);

    GtkWidget *apply = gtk_button_new_with_label("Done");
    addClasses(apply, {"suggested-action", "pill"});
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    addClasses(cancel, {"pill"});
    auto check = [from, to, apply] {
        const bool ok = validDate(gtk_editable_get_text(GTK_EDITABLE(from))) && validDate(gtk_editable_get_text(GTK_EDITABLE(to)));
        gtk_widget_set_sensitive(apply, ok);
        for (GtkWidget *r : {from, to}) {
            if (validDate(gtk_editable_get_text(GTK_EDITABLE(r))))
                gtk_widget_remove_css_class(r, "error");
            else
                gtk_widget_add_css_class(r, "error");
        }
    };
    on(from, "changed", check);
    on(to, "changed", check);
    check();
    AdwDialog *d = newDialog(jstr(column, "dialogTitle").empty() ? jstr(column, "title") : jstr(column, "dialogTitle"), 520, 0, box, bottomBar({cancel, apply}));
    onClick(cancel, [d] { adw_dialog_close(d); });
    onClick(apply, [d, from, to, page] {
        PageScope sc(page);
        const std::string a = gtk_editable_get_text(GTK_EDITABLE(from)), b = gtk_editable_get_text(GTK_EDITABLE(to));
        applyRange("added", a + ".." + b, "Added " + a + " to " + b);
        adw_dialog_close(d);
    });
    app().present(d);
}

void intRangeDialog(JsonObject *column, JsonObject *value)
{
    const std::string id = jstr(value, "id").empty() ? jstr(column, "id") : jstr(value, "id");
    const char *unit = id == "disccount" ? "discs" : id == "albumcount" ? "albums" : id == "recordingcount" ? "recordings" : "tracks";
    std::string unitTitle = unit;
    unitTitle[0] = char(g_ascii_toupper(unitTitle[0]));
    const std::string dialogTitle = id == "disccount" ? "Disc count" : id == "trackcount" ? "Track count" : jstr(column, "title").empty() ? unitTitle + " count" : jstr(column, "title");
    const std::string page = g_page;
    const int lo = int(jint(value, "rangeMin", 1)), hi = std::max(lo + 1, int(jint(value, "rangeMax", 50)));
    int curMin = lo, curMax = hi;
    for (const J &x : applied())
        if (jstr(x.obj(), "column") == id) {
            curMin = std::clamp(int(jint(x.obj(), "min", lo)), lo, hi);
            curMax = std::clamp(int(jint(x.obj(), "max", hi)), curMin, hi);
        }
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::l, sp::l, sp::s, sp::l);
    GtkWidget *summary = label("", {"title-4", "accent"});
    gtk_box_append(GTK_BOX(box), summary);
    // Roon's popup: a min input, "-", a max input and a clear link on each; the values clamp to the stat range (LB-28)
    GtkWidget *minScale = gtk_spin_button_new_with_range(lo, hi, 1);
    GtkWidget *maxScale = gtk_spin_button_new_with_range(lo, hi, 1);
    gtk_widget_set_name(minScale, "focus-number-min");
    gtk_widget_set_name(maxScale, "focus-number-max");
    gtk_accessible_update_property(GTK_ACCESSIBLE(minScale), GTK_ACCESSIBLE_PROPERTY_LABEL, "Minimum", -1);
    gtk_accessible_update_property(GTK_ACCESSIBLE(maxScale), GTK_ACCESSIBLE_PROPERTY_LABEL, "Maximum", -1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(minScale), curMin);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(maxScale), curMax);
    GtkWidget *inputs = hbox(sp::s);
    gtk_widget_set_halign(inputs, GTK_ALIGN_CENTER);
    GtkWidget *clearMin = iconButton("edit-clear-symbolic", "Clear the minimum", {"flat", "circular"});
    GtkWidget *clearMax = iconButton("edit-clear-symbolic", "Clear the maximum", {"flat", "circular"});
    onClick(clearMin, [minScale, lo] { gtk_spin_button_set_value(GTK_SPIN_BUTTON(minScale), lo); });
    onClick(clearMax, [maxScale, hi] { gtk_spin_button_set_value(GTK_SPIN_BUTTON(maxScale), hi); });
    for (GtkWidget *w : {minScale, clearMin})
        gtk_box_append(GTK_BOX(inputs), w);
    gtk_box_append(GTK_BOX(inputs), label("-", {"title-4"}));
    for (GtkWidget *w : {maxScale, clearMax})
        gtk_box_append(GTK_BOX(inputs), w);
    gtk_box_append(GTK_BOX(box), inputs);
    auto sync = [=] {
        const int a = int(gtk_spin_button_get_value(GTK_SPIN_BUTTON(minScale))), b = int(gtk_spin_button_get_value(GTK_SPIN_BUTTON(maxScale)));
        gtk_label_set_text(GTK_LABEL(summary), (std::to_string(a) + " – " + std::to_string(b) + " " + unit).c_str());
    };
    on(minScale, "value-changed", [=] {
        if (gtk_spin_button_get_value(GTK_SPIN_BUTTON(maxScale)) < gtk_spin_button_get_value(GTK_SPIN_BUTTON(minScale)))
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(maxScale), gtk_spin_button_get_value(GTK_SPIN_BUTTON(minScale)));
        sync();
    });
    on(maxScale, "value-changed", [=] {
        if (gtk_spin_button_get_value(GTK_SPIN_BUTTON(minScale)) > gtk_spin_button_get_value(GTK_SPIN_BUTTON(maxScale)))
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(minScale), gtk_spin_button_get_value(GTK_SPIN_BUTTON(maxScale)));
        sync();
    });
    sync();
    GtkWidget *apply = gtk_button_new_with_label("Apply");
    addClasses(apply, {"suggested-action", "pill"});
    gtk_widget_set_name(apply, "focus-number-apply");
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    addClasses(cancel, {"pill"});
    AdwDialog *d = newDialog(dialogTitle, 420, 0, box, bottomBar({cancel, apply}));
    onClick(cancel, [d] { adw_dialog_close(d); });
    onClick(apply, [=] {
        PageScope sc(page);
        const int a = int(gtk_spin_button_get_value(GTK_SPIN_BUTTON(minScale))), b = int(gtk_spin_button_get_value(GTK_SPIN_BUTTON(maxScale)));
        applyRange(id, std::to_string(a) + "-" + std::to_string(b), unitTitle + ": " + std::to_string(a) + "–" + std::to_string(b), a, b);
        adw_dialog_close(d);
    });
    app().present(d);
}

struct MoreState {
    J column;
    std::string genreSort = "library";   // "library" (count down) or "alpha"
    std::set<std::string> expanded;                      // LB-26: genre names whose sub-genres are shown (focus_genres.expand_arrow)
    std::map<std::string, std::vector<J>> tree;          // genre name -> its subgenres ({id, text, count, expandable}) from `genreTree`
    GtkWidget *list = nullptr, *status = nullptr;
    std::function<void()> renderAgain;
};

JsonObject *columnById(const std::string &id)
{
    JsonArray *cols = S().propArr("focusColumns");
    for (guint i = 0; i < jlen(cols); ++i)
        if (jstr(jat(cols, i), "id") == id)
            return jat(cols, i);
    return nullptr;
}

void listDialog(JsonObject *column)
{
    auto st = std::make_shared<MoreState>();
    st->column = J(column);
    const std::string cid = jstr(column, "id");
    const std::string page = g_page;
    const bool remote = jstr(column, "more") == "remote";

    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::s, sp::l);
    GtkWidget *entry = nullptr;
    // LB-29 "Focus on tags": whose tags (My Tags, each other profile) and Shared Tags; the picks ride along on every focusMore
    const bool isTags = cid.size() >= 4 && lower(cid).compare(cid.size() - 4, 4, "tags") == 0;
    struct TagAsk {
        std::string profile, filter;
        bool shared = false;
    };
    auto ask = std::make_shared<TagAsk>();
    auto send = [cid, ask, isTags] {
        J a{{"column", cid}, {"filter", ask->filter}};
        if (isTags && (!ask->profile.empty() || ask->shared))
            a.set("tagProfile", ask->profile).set("sharedTags", ask->shared);
        S().call("focusMore", a);
    };
    if (remote) {
        entry = delayedEntry("Search " + lower(jstr(column, "title")), 300, [ask, send](const std::string &t) {
            ask->filter = t;
            send();
        });
        gtk_box_append(GTK_BOX(box), entry);
    }
    if (isTags && remote) {
        GtkWidget *whose = hbox(sp::m);
        std::vector<std::pair<std::string, std::string>> owners{{"", "My Tags"}};
        JsonArray *profs = S().propArr("profiles");
        for (guint i = 0; i < jlen(profs); ++i)
            if (jstr(jat(profs, i), "id") != S().propStr("profileId"))
                owners.emplace_back(jstr(jat(profs, i), "id"), jstr(jat(profs, i), "name"));
        GtkStringList *names = gtk_string_list_new(nullptr);
        for (const auto &o : owners)
            gtk_string_list_append(names, o.second.c_str());
        GtkWidget *dd = gtk_drop_down_new(G_LIST_MODEL(names), nullptr);
        gtk_widget_set_name(dd, "focus-tags-whose");
        gtk_widget_set_hexpand(dd, TRUE);
        gtk_accessible_update_property(GTK_ACCESSIBLE(dd), GTK_ACCESSIBLE_PROPERTY_LABEL, "Whose tags", -1);
        on(dd, "notify::selected", [dd, owners, ask, send] {
            const guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(dd));
            ask->profile = i < owners.size() ? owners[i].first : std::string();
            send();
        });
        gtk_box_append(GTK_BOX(whose), dd);
        GtkWidget *shared = gtk_check_button_new_with_label("Shared Tags");
        gtk_widget_set_name(shared, "focus-tags-shared");
        on(shared, "toggled", [shared, ask, send] {
            ask->shared = gtk_check_button_get_active(GTK_CHECK_BUTTON(shared));
            send();
        });
        gtk_box_append(GTK_BOX(whose), shared);
        gtk_box_append(GTK_BOX(box), whose);
    }
    st->list = boxedList();
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *inner = vbox(0);
    gtk_box_append(GTK_BOX(inner), st->list);
    st->status = label("", {"dim-label"}, 0.5f);
    gtk_widget_set_margin_top(st->status, sp::xl);
    gtk_box_append(GTK_BOX(inner), st->status);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), inner);
    gtk_box_append(GTK_BOX(box), sw);

    std::weak_ptr<MoreState> weak = st;
    auto render = [weak, remote, cid, page] {
        auto s = weak.lock();
        if (!s)
            return;
        PageScope sc(page);
        clearChildren(s->list);
        JsonObject *col = columnById(cid);
        if (!col)
            col = s->column.obj();
        std::vector<JsonObject *> rows;
        bool loading = false;
        if (remote) {
            JsonObject *fm = S().propObj("focusMore");
            const bool mine = jstr(fm, "column") == cid;
            loading = !mine || jbool(fm, "loading");
            JsonArray *arr = mine ? jarr(fm, "rows") : nullptr;
            for (guint i = 0; i < jlen(arr); ++i)
                rows.push_back(jat(arr, i));
        } else {
            JsonArray *arr = jarr(col, "all");
            for (guint i = 0; i < jlen(arr); ++i)
                rows.push_back(jat(arr, i));
        }
        if (cid == "genres" && s->genreSort == "alpha")
            std::stable_sort(rows.begin(), rows.end(), [](JsonObject *a, JsonObject *b) {
                const int c = g_utf8_collate(jstr(a, "text").c_str(), jstr(b, "text").c_str());
                return c != 0 ? c < 0 : jint(a, "count", 0) > jint(b, "count", 0);
            });
        // A genre row and, when its arrow is open, the sub-genres under it (LB-26: Library::GetGenre(...).Subgenres, one level per ask).
        std::function<void(JsonObject *, int)> addRow = [&](JsonObject *v, int depth) {
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            const std::string vid = jstr(v, "id");
            const bool isGenres = cid == "genres";
            if (depth > 0)
                gtk_widget_set_margin_start(row, 24 * depth);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(v, "text").c_str());
            const bool range = jstr(v, "kind") == "range";
            const auto ap = applied();
            const bool on_ = range ? std::any_of(ap.begin(), ap.end(), [&](const J &x) { return jstr(x.obj(), "column") == jstr(v, "id"); })
                                   : isApplied(jstr(col, "id"), jstr(v, "id"));
            if (isGenres && (depth == 0 || jbool(v, "expandable"))) {
                const bool open = s->expanded.count(vid) > 0;
                GtkWidget *arrow = iconButton(open ? "pan-down-symbolic" : "pan-end-symbolic", open ? "Collapse" : "Expand", {"flat", "circular"});
                gtk_widget_set_name(arrow, ("focus-expand-" + vid).c_str());
                onClick(arrow, [weak, vid] {
                    auto st = weak.lock();
                    if (!st)
                        return;
                    if (!st->expanded.erase(vid)) {
                        st->expanded.insert(vid);
                        if (!st->tree.count(vid))
                            S().call("genreTree", J{{"name", vid}});
                    }
                    if (st->renderAgain)
                        st->renderAgain();
                });
                adw_action_row_add_prefix(ADW_ACTION_ROW(row), arrow);
            }
            if (jint(v, "count", -1) >= 0)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(std::to_string(jint(v, "count", 0)), {"dim-label", "numeric"}));
            if (on_) {
                GtkWidget *ic = gtk_image_new_from_icon_name("object-select-symbolic");
                gtk_widget_add_css_class(ic, "accent");
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), ic);
            }
            if (range)
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_widget_set_sensitive(row, !jbool(v, "disabled"));
            gtk_widget_set_name(row, ("focus-row-" + jstr(v, "id")).c_str());
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            J colCopy(col), valCopy(v);
            setRowActivate(row, [colCopy, valCopy, page] { toggleValue(colCopy.obj(), valCopy.obj(), page); });
            gtk_list_box_append(GTK_LIST_BOX(s->list), row);
            if (isGenres && s->expanded.count(vid)) {
                auto it = s->tree.find(vid);
                if (it == s->tree.end()) {
                    GtkWidget *wait = adw_action_row_new();
                    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(wait), "Loading…");
                    gtk_widget_set_margin_start(wait, 24 * (depth + 1));
                    gtk_widget_set_sensitive(wait, FALSE);
                    gtk_list_box_append(GTK_LIST_BOX(s->list), wait);
                } else {
                    std::vector<const J *> subs;
                    for (const J &x : it->second)
                        subs.push_back(&x);
                    if (s->genreSort == "alpha")
                        std::stable_sort(subs.begin(), subs.end(), [](const J *a, const J *b) { return g_utf8_collate(jstr(a->obj(), "text").c_str(), jstr(b->obj(), "text").c_str()) < 0; });
                    for (const J *x : subs)
                        addRow(x->obj(), depth + 1);
                }
            }
        };
        for (JsonObject *v : rows)
            addRow(v, 0);
        gtk_widget_set_visible(s->list, !rows.empty());
        gtk_widget_set_visible(s->status, rows.empty());
        gtk_label_set_text(GTK_LABEL(s->status), loading ? "Loading…" : "Nothing matches.");
    };

    GtkWidget *done = gtk_button_new_with_label("Done");
    addClasses(done, {"suggested-action", "pill"});
    GtkWidget *header = nullptr;
    // LB-25: the Sample rate dialog's "Restrict lossy files to bitrate", a min and a max input with a clear link each
    if (JsonObject *br = jobj(column, "bitrate"); br && jint(br, "max", 0) > 0) {
        const int lo = int(jint(br, "min", 0)), hi = int(jint(br, "max", 0));
        int curMin = lo, curMax = hi;
        if (JsonObject *ap = jobj(br, "applied")) {
            curMin = int(jint(ap, "min", lo));
            curMax = int(jint(ap, "max", hi));
        }
        GtkWidget *grp = adw_preferences_group_new();
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(grp), "Restrict lossy files to bitrate");
        GtkWidget *rmin = adw_spin_row_new_with_range(0, std::max(hi, 1), 1), *rmax = adw_spin_row_new_with_range(0, std::max(hi, 1), 1);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rmin), "Minimum (kbps)");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rmax), "Maximum (kbps)");
        gtk_widget_set_name(rmin, "focus-bitrate-min");
        gtk_widget_set_name(rmax, "focus-bitrate-max");
        adw_spin_row_set_value(ADW_SPIN_ROW(rmin), curMin);
        adw_spin_row_set_value(ADW_SPIN_ROW(rmax), curMax);
        for (GtkWidget *r : {rmin, rmax}) {
            GtkWidget *clr = iconButton("edit-clear-symbolic", r == rmin ? "Clear the minimum" : "Clear the maximum", {"flat", "circular"});
            onClick(clr, [r, lo, hi, rmin] { adw_spin_row_set_value(ADW_SPIN_ROW(r), r == rmin ? lo : hi); });
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), clr);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), r);
        }
        auto applyBitrate = [rmin, rmax, lo, hi, page] {
            PageScope sc(page);
            const int a = int(adw_spin_row_get_value(ADW_SPIN_ROW(rmin))), b = int(adw_spin_row_get_value(ADW_SPIN_ROW(rmax)));
            auto f = applied();
            f.erase(std::remove_if(f.begin(), f.end(), [](const J &x) { return jstr(x.obj(), "column") == "bitrate"; }), f.end());
            if (a > lo || b < hi)   // the whole range is no limit
                f.push_back(J{{"column", "bitrate"}, {"id", std::to_string(a) + "-" + std::to_string(b)}, {"text", "Lossy " + std::to_string(a) + "–" + std::to_string(b) + " kbps"},
                              {"exclude", false}, {"min", a}, {"max", std::max(b, 1)}});
            setApplied(f);
        };
        on(rmin, "notify::value", applyBitrate);
        on(rmax, "notify::value", applyBitrate);
        gtk_box_prepend(GTK_BOX(box), grp);
    }
    AdwDialog *d = newDialog(jstr(column, "dialogTitle").empty() ? jstr(column, "title") : jstr(column, "dialogTitle"), 540, 640, box, bottomBar({done}), &header);
    onClick(done, [d] { adw_dialog_close(d); });
    if (cid == "genres") {
        GtkWidget *mb = gtk_menu_button_new();
        gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), "Sort by library");
        gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(mb), TRUE);
        auto *act = new Actions;
        act->radio("sort", "library", [weak, render, mb](const std::string &v) {
            if (auto s = weak.lock())
                s->genreSort = v;
            gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), v == "alpha" ? "Sort alphabetically" : "Sort by library");
            render();
        });
        GMenu *menu = g_menu_new();
        menuItem(menu, "Sort by library", "more.sort", "library");
        menuItem(menu, "Sort alphabetically", "more.sort", "alpha");
        gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
        g_object_unref(menu);
        act->install(mb, "more");
        adw_header_bar_pack_start(ADW_HEADER_BAR(header), mb);
        g_object_set_data_full(G_OBJECT(mb), "actions", act, +[](gpointer p) { delete static_cast<Actions *>(p); });
    }
    st->renderAgain = render;
    S().watchMany(st->list, {"focusMore", "albumsView", "browserViews", "focusColumns"}, render);
    if (cid == "genres")
        S().watchMany(st->list, {"genreTree"}, [weak, render] {
            auto s = weak.lock();
            JsonObject *g = S().propObj("genreTree");
            if (!s || !g || jstr(g, "status") != "ok")
                return;
            std::vector<J> subs;
            JsonArray *arr = jarr(g, "subgenres");
            for (guint i = 0; i < jlen(arr); ++i) {
                JsonObject *x = jat(arr, i);
                subs.push_back(J{{"id", jstr(x, "name")}, {"text", jstr(x, "name")}, {"count", int(jint(x, "albums", 0))}, {"expandable", jbool(x, "expandable")}});
            }
            s->tree[jstr(g, "name")] = std::move(subs);
            render();
        });
    if (remote)
        S().call("focusMore", J{{"column", cid}, {"filter", ""}});
    g_object_set_data_full(G_OBJECT(st->list), "more-state", new std::shared_ptr<MoreState>(st), +[](gpointer p) { delete static_cast<std::shared_ptr<MoreState> *>(p); });
    app().present(d);
}

// --- the panel -------------------------------------------------------------------------------
std::string pinKey() { return g_page == "albums" ? "pinned" : "pinned-" + g_page; }
std::vector<std::string> pinned() { return stateList("focus", pinKey().c_str()); }

void togglePin(const std::string &id)
{
    auto p = pinned();
    auto it = std::find(p.begin(), p.end(), id);
    if (it != p.end())
        p.erase(it);
    else
        p.push_back(id);
    stateSetList("focus", pinKey().c_str(), p);
}

struct Panel {
    std::string page = "albums";
    GtkWidget *row = nullptr, *scroller = nullptr, *left = nullptr, *right = nullptr;
    bool wrapped = false;
    double restore = -1;
    GtkWidget *card = nullptr;
    std::function<void()> render;
};

GtkWidget *columnWidget(JsonObject *c, Panel *panel)
{
    const std::string cid = jstr(c, "id");
    const bool multi = jbool(c, "multi");
    const auto pins = pinned();
    const bool isPinned = std::find(pins.begin(), pins.end(), cid) != pins.end();
    GtkWidget *col = vbox(0);
    gtk_widget_set_size_request(col, 190, -1);

    // The header: its menu has Pin and, where Roon has it, Match all / Match any.
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_add_css_class(mb, "flat");
    gtk_widget_add_css_class(mb, "focus-head");
    gtk_widget_set_halign(mb, GTK_ALIGN_START);
    gtk_widget_set_visible(mb, !(panel->wrapped && cid == "inspector2"));   // LB-122: the small-screen Inspector is one group, its second column goes under the first's heading
    GtkWidget *in = hbox(sp::toolbar);
    if (isPinned)
        gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name("view-pin-symbolic"));
    gchar *up = g_utf8_strup(jstr(c, "title").c_str(), -1);
    GtkWidget *t = label(up, {"focus-title", "dim-label"});
    g_free(up);
    gtk_box_append(GTK_BOX(in), t);
    if (multi && modeOf(cid) == "any")
        gtk_box_append(GTK_BOX(in), label("any", {"result-badge"}));
    gtk_box_append(GTK_BOX(in), gtk_image_new_from_icon_name("pan-down-symbolic"));
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), in);
    gtk_widget_set_tooltip_text(mb, "Pin or match options");
    auto *acts = new Actions;
    acts->add("pin", [cid, panel] {
        PageScope sc(panel->page);
        togglePin(cid);   // local to this machine: the panel rebuilds itself, once the menu is closed
        auto *ref = new GWeakRef;
        g_weak_ref_init(ref, panel->card);
        g_idle_add_once(+[](gpointer d) {
            auto *r = static_cast<GWeakRef *>(d);
            if (GtkWidget *c = GTK_WIDGET(g_weak_ref_get(r))) {
                if (auto *p = static_cast<Panel *>(g_object_get_data(G_OBJECT(c), "panel")))
                    if (p->render)
                        p->render();
                g_object_unref(c);
            }
            g_weak_ref_clear(r);
            delete r;
        }, ref);
    });
    acts->radio("mode", modeOf(cid), [cid, panel](const std::string &m) {
        PageScope sc(panel->page);
        J modes(jobj(view(), "modes"));
        modes.set(cid.c_str(), m);
        changeView("modes", Jv(modes));
    });
    GMenu *menu = g_menu_new();
    GMenu *s1 = g_menu_new();
    menuItem(s1, isPinned ? "Unpin" : "Pin", "col.pin");
    g_menu_append_section(menu, nullptr, G_MENU_MODEL(s1));
    g_object_unref(s1);
    if (multi) {
        GMenu *s2 = g_menu_new();
        menuItem(s2, "Match all", "col.mode", "all");
        menuItem(s2, "Match any", "col.mode", "any");
        g_menu_append_section(menu, "Mode", G_MENU_MODEL(s2));
        g_object_unref(s2);
    }
    gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(mb), G_MENU_MODEL(menu));
    g_object_unref(menu);
    acts->install(mb, "col");
    g_object_set_data_full(G_OBJECT(mb), "actions", acts, +[](gpointer p) { delete static_cast<Actions *>(p); });
    gtk_box_append(GTK_BOX(col), mb);

    JsonArray *vals = jarr(c, "values");
    J colCopy(c);
    for (guint i = 0; i < jlen(vals); ++i) {
        JsonObject *v = jat(vals, i);
        const bool range = jstr(v, "kind") == "range";
        const std::string vid = jstr(v, "id");
        const auto ap = applied();
        const bool on_ = range ? std::any_of(ap.begin(), ap.end(), [&](const J &x) { return jstr(x.obj(), "column") == vid; }) : isApplied(cid, vid);
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "focus-value"});
        gtk_widget_set_name(b, ("focus-value-" + vid).c_str());
        if (on_)
            gtk_widget_add_css_class(b, "applied");
        GtkWidget *bl = hbox(sp::s);
        GtkWidget *name = label(jstr(v, "text"), {"focus-name"});
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name), 1);
        gtk_widget_set_hexpand(name, TRUE);
        gtk_box_append(GTK_BOX(bl), name);
        if (jint(v, "count", -1) >= 0)
            gtk_box_append(GTK_BOX(bl), label(std::to_string(jint(v, "count", 0)), {"dim-label", "numeric", "caption"}));
        gtk_button_set_child(GTK_BUTTON(b), bl);
        gtk_widget_set_sensitive(b, !jbool(v, "disabled"));
        J vcopy(v);
        onClick(b, [colCopy, vcopy, panel] { toggleValue(colCopy.obj(), vcopy.obj(), panel->page); });
        gtk_box_append(GTK_BOX(col), b);
    }
    if (!jlen(vals) && !jstr(c, "empty").empty())
        gtk_box_append(GTK_BOX(col), label(jstr(c, "empty"), {"dim-label", "caption"}));
    const bool hasYears = cid == "decade" && jlen(jarr(c, "years")) > 1, hasBitrate = jobj(c, "bitrate") && jint(jobj(c, "bitrate"), "max", 0) > 0;
    if (!jstr(c, "more").empty() || hasYears || hasBitrate) {
        GtkWidget *more = gtk_button_new_with_label("View more");
        gtk_widget_set_name(more, ("focus-more-" + cid).c_str());
        addClasses(more, {"flat", "focus-value"});
        gtk_widget_set_halign(more, GTK_ALIGN_START);
        gtk_widget_add_css_class(more, "accent");
        onClick(more, [colCopy, panel] { openMore(colCopy.obj(), panel->page); });
        gtk_box_append(GTK_BOX(col), more);
    }
    return col;
}

} // namespace

std::vector<J> applied(const std::string &page)
{
    PageScope sc(page);
    std::vector<J> out;
    JsonArray *f = jarr(view(), "focus");
    for (guint i = 0; i < jlen(f); ++i)
        out.emplace_back(jat(f, i));
    return out;
}

void setApplied(const std::vector<J> &items, const std::string &page)
{
    std::vector<Jv> v(items.begin(), items.end());
    changeView("focus", Jv::array(v), page);
}

// The Core takes a browser's whole view: albumsView by setProp, the others by `browserView {page, view}`.
void changeView(const char *key, const Jv &value, const std::string &page)
{
    PageScope sc(page);
    J v(view());
    v.set(key, value);
    if (g_page == "albums")
        S().setProp("albumsView", Jv(v));
    else
        S().call("browserView", J{{"page", g_page}, {"view", Jv(v)}});
}

JsonObject *viewOf(const std::string &page)
{
    PageScope sc(page);
    return view();
}

bool canExclude(JsonObject *f)
{
    const std::string c = jstr(f, "column"), id = jstr(f, "id");
    if (c == "trackcount" || c == "disccount")
        return false;
    return !(c == "inspector" && (id == "duplicates" || id == "hidden"));
}

void toggleValue(JsonObject *column, JsonObject *value, const std::string &page)
{
    PageScope sc(page);
    const std::string cid = jstr(column, "id");
    if (jstr(value, "kind") == "range") {
        intRangeDialog(column, value);
        return;
    }
    auto f = applied();
    const std::string id = jstr(value, "id");
    auto it = std::find_if(f.begin(), f.end(), [&](const J &x) { return jstr(x.obj(), "column") == cid && jstr(x.obj(), "id") == id; });
    if (it != f.end()) {
        f.erase(it);
    } else {
        if (singleColumn(cid, id))
            f.erase(std::remove_if(f.begin(), f.end(), [&](const J &x) { return jstr(x.obj(), "column") == cid && singleColumn(cid, jstr(x.obj(), "id")); }), f.end());
        f.push_back(J{{"column", cid}, {"id", id}, {"text", chipText(cid, value)}, {"exclude", false}});
    }
    setApplied(f);
}

GtkWidget *chip(size_t index, const std::string &page)
{
    PageScope sc(page);
    auto f = applied();
    if (index >= f.size())
        return nullptr;
    JsonObject *o = f[index].obj();
    GtkWidget *pair = hbox(0);
    addClasses(pair, {"focus-chip"});
    if (jbool(o, "exclude"))
        gtk_widget_add_css_class(pair, "exclude");
    const std::string signTip = !canExclude(o) ? std::string() : jbool(o, "exclude") ? std::string("Include these ") + thingOf() : std::string("Leave these ") + thingOf() + " out";
    GtkWidget *sign = iconButton(jbool(o, "exclude") ? "list-remove-symbolic" : "list-add-symbolic", signTip.c_str(), {"flat", "circular"});
    gtk_widget_set_sensitive(sign, canExclude(o));
    gtk_widget_set_valign(sign, GTK_ALIGN_CENTER);
    onClick(sign, [index, page] {
        auto f = applied(page);
        if (index < f.size()) {
            f[index].set("exclude", !jbool(f[index].obj(), "exclude"));
            setApplied(f, page);
        }
    });
    gtk_box_append(GTK_BOX(pair), sign);
    GtkWidget *t = label(jstr(o, "text"));
    gtk_widget_set_margin_start(t, sp::xs);
    gtk_widget_set_margin_end(t, sp::xs);
    gtk_box_append(GTK_BOX(pair), t);
    GtkWidget *x = iconButton("window-close-symbolic", "Remove", {"flat", "circular"});
    gtk_widget_set_valign(x, GTK_ALIGN_CENTER);
    onClick(x, [index, page] {
        auto f = applied(page);
        if (index < f.size()) {
            f.erase(f.begin() + long(index));
            setApplied(f, page);
        }
    });
    gtk_box_append(GTK_BOX(pair), x);
    return pair;
}

GtkWidget *panel(const std::string &page, bool wrapped)
{
    listsStyle();
    auto *pn = new Panel;
    pn->page = page;
    pn->wrapped = wrapped;
    GtkWidget *card = gtk_overlay_new();
    pn->card = card;
    gtk_widget_add_css_class(card, "focus-panel");
    pn->scroller = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pn->scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(pn->scroller), TRUE);
    if (wrapped) {   // the dialog's wrap panel: the columns flow into rows, the scroller goes up and down
        pn->row = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(pn->row), sp::l);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(pn->row), sp::m);
        adw_wrap_box_set_natural_line_length(ADW_WRAP_BOX(pn->row), 200);
        setMargins(pn->row, sp::m, sp::l, sp::m, sp::l);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(pn->scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(pn->scroller), FALSE);
        gtk_widget_set_vexpand(pn->scroller, TRUE);
    } else {
        pn->row = hbox(sp::l);
        setMargins(pn->row, sp::m, 44, sp::m, 44);
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(pn->scroller), pn->row);
    gtk_overlay_set_child(GTK_OVERLAY(card), pn->scroller);
    g_object_set_data_full(G_OBJECT(card), "panel", pn, +[](gpointer p) { delete static_cast<Panel *>(p); });

    GtkAdjustment *hadj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(pn->scroller));
    for (int side = 0; side < (wrapped ? 0 : 2); ++side) {
        GtkWidget *b = iconButton(side ? "go-next-symbolic" : "go-previous-symbolic", side ? "Scroll right" : "Scroll left", {"circular", "osd"});
        gtk_widget_set_halign(b, side ? GTK_ALIGN_END : GTK_ALIGN_START);
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        setMargins(b, 0, sp::s, 0, sp::s);
        gtk_overlay_add_overlay(GTK_OVERLAY(card), b);
        (side ? pn->right : pn->left) = b;
        GtkWidget *sc = pn->scroller;
        onClick(b, [hadj, sc, side] {
            const double page = gtk_adjustment_get_page_size(hadj) - 100;
            scrollTo(hadj, sc, std::clamp(gtk_adjustment_get_value(hadj) + (side ? page : -page), gtk_adjustment_get_lower(hadj), gtk_adjustment_get_upper(hadj) - gtk_adjustment_get_page_size(hadj)));
        });
    }
    auto arrows = [pn, hadj] {
        if (pn->wrapped)
            return;
        gtk_widget_set_sensitive(pn->left, gtk_adjustment_get_value(hadj) > 1);
        gtk_widget_set_sensitive(pn->right, gtk_adjustment_get_value(hadj) < gtk_adjustment_get_upper(hadj) - gtk_adjustment_get_page_size(hadj) - 1);
        const bool fits = gtk_adjustment_get_upper(hadj) <= gtk_adjustment_get_page_size(hadj) + 1;
        gtk_widget_set_visible(pn->left, !fits);
        gtk_widget_set_visible(pn->right, !fits);
    };
    on(hadj, "value-changed", arrows);
    g_signal_connect(hadj, "changed", cb(+[](GtkAdjustment *a, gpointer ud) {
        auto *p = static_cast<Panel *>(ud);
        if (p->restore >= 0) {
            gtk_adjustment_set_value(a, std::min(p->restore, gtk_adjustment_get_upper(a) - gtk_adjustment_get_page_size(a)));
            p->restore = -1;
        }
    }), pn);
    on(hadj, "changed", arrows);

    auto render = [pn, arrows] {
        PageScope sc(pn->page);
        pn->restore = gtk_adjustment_get_value(gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(pn->scroller)));
        clearChildren(pn->row);
        // focusColumns belongs to the page named by focusPage (one panel at a time)
        const std::string fp = S().propStr("focusPage");
        JsonArray *cols = (fp.empty() ? std::string("albums") : fp) == pn->page ? S().propArr("focusColumns") : nullptr;
        if (!jlen(cols)) {
            GtkWidget *l = hbox(sp::m);
            gtk_widget_set_halign(l, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(l), adw_spinner_new());
            if (pn->wrapped)
                adw_wrap_box_append(ADW_WRAP_BOX(pn->row), l);
            else
                gtk_box_append(GTK_BOX(pn->row), l);
            pn->restore = -1;
            return;
        }
        // Pinned columns stay at the left, in the order they were pinned.
        const auto pins = pinned();
        std::vector<JsonObject *> ordered;
        for (const std::string &id : pins)
            for (guint i = 0; i < jlen(cols); ++i)
                if (jstr(jat(cols, i), "id") == id)
                    ordered.push_back(jat(cols, i));
        for (guint i = 0; i < jlen(cols); ++i)
            if (std::find(pins.begin(), pins.end(), jstr(jat(cols, i), "id")) == pins.end())
                ordered.push_back(jat(cols, i));
        if (pn->wrapped && pn->page == "albums") {   // Roon's order in the mini-focus dialog
            static const char *roonOrder[] = {"format", "samplerate", "bitdepth", "channels", "mostplayed", "played", "rating", "added", "decade", "genres", "types", "other",
                                              "performers", "composers", "production", "labels", "storage", "inspector", "inspector2", "tags"};
            auto rank = [](JsonObject *c) {
                for (size_t i = 0; i < std::size(roonOrder); ++i)
                    if (jstr(c, "id") == roonOrder[i])
                        return int(i);
                return 99;
            };
            std::stable_sort(ordered.begin(), ordered.end(), [&](JsonObject *a, JsonObject *b) { return rank(a) < rank(b); });
        }
        for (JsonObject *c : ordered) {
            GtkWidget *cw = columnWidget(c, pn);
            if (pn->wrapped)
                adw_wrap_box_append(ADW_WRAP_BOX(pn->row), cw);
            else
                gtk_box_append(GTK_BOX(pn->row), cw);
        }
        arrows();
    };
    pn->render = render;
    S().watchMany(card, {"focusColumns", "focusPage", "albumsView", "browserViews"}, render);
    return card;
}

void openMore(JsonObject *column, const std::string &page)
{
    PageScope sc(page);
    const std::string more = jstr(column, "more");
    if (jstr(column, "id") == "decade" && jlen(jarr(column, "years")))
        yearDialog(column);
    else if (more == "daterange")
        dateRangeDialog(column);
    else if (more == "range")
        intRangeDialog(column, column);
    else
        listDialog(column);
}

namespace {
std::string g_editOid, g_editName;   // the smart playlist whose Focus the browser is editing
}

void smartPlaylistEditStart(const std::string &oid, const std::string &name)
{
    g_editOid = oid;
    g_editName = name;
}

void smartPlaylistCard(const std::string &page, const std::string &error);

// "Sorted by <what>": the shared summary text of the focus (menu text of the sort, in Roon's words).
std::string sortedByText(const std::string &page)
{
    JsonObject *cur = jobj(S().propObj("sorts"), page.c_str());
    const std::string key = jstr(cur, "key");
    JsonArray *all = jarr(S().propObj("sortOptionsAll"), page.c_str());
    std::string text = key;
    for (guint i = 0; i < jlen(all); ++i)
        if (jstr(jat(all, i), "key") == key)
            text = jstr(jat(all, i), "text");
    static const std::pair<const char *, const char *> words[] = {{"Plays", "play count"}, {"Date", "release date"}, {"Date added", "date added"},
                                                                    {"Most played", "most played"}, {"Album title", "album title"}, {"Track", "track name"}};
    for (const auto &[from, to] : words)
        if (text == from)
            return std::string("Sorted by ") + to;
    return "Sorted by " + lower(text);
}

// LB-108 (popup_create_playlist_smart): a summary card (ALBUM FOCUS / TRACK FOCUS, the focus as chips with "Not " before the excluded
// ones, the sort, "Edit Focus"), the Name input and Create / Cancel; "Enter a valid name" when it is empty.
void smartPlaylistCard(const std::string &pageArg, const std::string &error)
{
    const std::string page = pageArg.empty() ? g_page : pageArg;
    PageScope sc(page);
    const bool tracks = page == "tracks";
    AdwDialog *d = adw_alert_dialog_new("Create Smart Playlist", nullptr);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "create", "Create", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "create", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "create");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    GtkWidget *content = vbox(sp::m);
    adw_alert_dialog_set_prefer_wide_layout(ADW_ALERT_DIALOG(d), TRUE);
    GtkWidget *card = vbox(sp::s);
    addClasses(card, {"card"});
    setMargins(card, sp::m);
    gtk_widget_set_hexpand(card, TRUE);
    GtkWidget *kindLabel = label(tracks ? "TRACK FOCUS" : "ALBUM FOCUS", {"caption-heading", "dim-label"});
    gtk_box_append(GTK_BOX(card), kindLabel);
    GtkWidget *chips = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), sp::s);
    for (const J &f : applied(page)) {
        GtkWidget *c = label((jbool(f.obj(), "exclude") ? "Not " : "") + jstr(f.obj(), "text"), {"heading"});
        adw_wrap_box_append(ADW_WRAP_BOX(chips), c);
    }
    if (!applied(page).empty())
        gtk_box_append(GTK_BOX(card), chips);
    GtkWidget *sortedLabel = label(sortedByText(page), {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(sortedLabel), TRUE);
    gtk_box_append(GTK_BOX(card), sortedLabel);
    GtkWidget *edit = gtk_button_new_with_label("Edit Focus");
    addClasses(edit, {"flat", "accent"});
    gtk_widget_set_halign(edit, GTK_ALIGN_START);
    gtk_widget_set_name(edit, "smart-edit-focus");
    onClick(edit, [d, page] {
        adw_dialog_close(d);
        // back to the browser with the focus open
        if (app().current().page != (page == "albums" ? "albums" : page))
            app().go(page == "albums" ? "albums" : page, {{"focus", "1"}});
        else
            openMiniFocus(page);
    });
    gtk_box_append(GTK_BOX(card), edit);
    gtk_box_append(GTK_BOX(content), card);
    GtkWidget *name = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(name), "Name");
    gtk_widget_set_name(name, "smart-name");
    gtk_accessible_update_property(GTK_ACCESSIBLE(name), GTK_ACCESSIBLE_PROPERTY_LABEL, "Name", -1);
    gtk_entry_set_activates_default(GTK_ENTRY(name), TRUE);
    gtk_box_append(GTK_BOX(content), name);
    GtkWidget *err = label(error, {"error", "caption"});
    gtk_widget_set_visible(err, !error.empty());
    gtk_box_append(GTK_BOX(content), err);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), content);
    g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer ud) {
        auto *st = static_cast<std::tuple<GtkWidget *, GtkWidget *, bool> *>(ud);
        if (g_strcmp0(resp, "create") != 0)
            return;
        std::string n = gtk_editable_get_text(GTK_EDITABLE(std::get<0>(*st)));
        n.erase(0, n.find_first_not_of(" \t"));
        n.erase(n.find_last_not_of(" \t") + 1 > n.size() ? n.size() : n.find_last_not_of(" \t") + 1);
        if (n.empty()) {   // Roon's popup stays and says "Enter a valid name": the card opens again with the line
            (void)dlg;
            const std::string pg = std::get<2>(*st) ? "tracks" : "albums";
            g_idle_add_once(+[](gpointer p) {
                auto *pgp = static_cast<std::string *>(p);
                smartPlaylistCard(*pgp, "Enter a valid name");
                delete pgp;
            }, new std::string(pg));
            return;
        }
        if (std::get<2>(*st))
            S().call("createSmartPlaylist", J{{"name", n}, {"page", "tracks"}});
        else
            S().call("createSmartPlaylist", J{{"name", n}});
    }), new std::tuple<GtkWidget *, GtkWidget *, bool>(name, err, tracks), +[](gpointer p, GClosure *) { delete static_cast<std::tuple<GtkWidget *, GtkWidget *, bool> *>(p); }, GConnectFlags(0));
    app().present(d);
}

void smartPlaylist(const std::string &page)
{
    smartPlaylistCard(page, {});
}

void openMiniFocus(const std::string &pageArg)
{
    const std::string page = pageArg.empty() ? g_page : pageArg;
    PageScope sc(page);
    const bool sortable = page == "albums" || page == "tracks";
    GtkWidget *box = vbox(0);
    if (sortable) {
        GtkWidget *top = hbox(sp::s);
        setMargins(top, sp::s, sp::l, 0, sp::l);
        gtk_box_append(GTK_BOX(top), label("Sort by", {"heading"}));
        gtk_box_append(GTK_BOX(top), sortButton(page));
        gtk_box_append(GTK_BOX(box), top);
    }
    GtkWidget *pn = panel(page, true);
    gtk_widget_set_vexpand(pn, TRUE);
    gtk_box_append(GTK_BOX(box), pn);
    GtkWidget *done = gtk_button_new_with_label("Done");
    addClasses(done, {"suggested-action", "pill"});
    gtk_widget_set_name(done, "minifocus-done");
    std::vector<GtkWidget *> buttons;
    if (sortable && S().feature("smartPlaylists")) {
        GtkWidget *sp = gtk_button_new_with_label("Create Smart Playlist");
        addClasses(sp, {"pill"});
        gtk_widget_set_name(sp, "minifocus-smart");
        onClick(sp, [page] { smartPlaylist(page); });
        buttons.push_back(sp);
    }
    buttons.push_back(done);
    GtkWidget *bar = hbox(sp::s);
    setMargins(bar, sp::m);
    gtk_widget_set_halign(bar, GTK_ALIGN_END);
    for (GtkWidget *b : buttons)
        gtk_box_append(GTK_BOX(bar), b);
    AdwDialog *d = newDialog("Focus", 560, 640, box, bar);
    onClick(done, [d] { adw_dialog_close(d); });
    S().call("watchFocus", J{{"page", page}, {"on", true}});
    g_signal_connect_data(d, "closed", cb(+[](AdwDialog *, gpointer ud) {
        S().call("watchFocus", J{{"page", *static_cast<std::string *>(ud)}, {"on", false}});
    }), new std::string(page), +[](gpointer p, GClosure *) { delete static_cast<std::string *>(p); }, GConnectFlags(0));
    app().present(d);
}

// "Try turning off favorites" and friends: what Roon says when the view matches nothing.
std::string emptyHint(const std::string &page)
{
    PageScope sc(page);
    JsonObject *v = view();
    const bool fav = jbool(v, "favorites"), foc = !applied(page).empty();
    if (!fav && !foc && !jstr(v, "filter").empty())
        return "Nothing matches that filter.";
    if (fav && foc)
        return "Try turning off favorites, or remove some focus criteria.";
    if (fav)
        return "Try turning off favorites.";
    if (foc)
        return "Try removing some focus criteria.";
    return {};
}

// --- the toolbar -----------------------------------------------------------------------------
namespace {
GtkWidget *labelledToggle(const char *icon, const std::string &text, const std::string &tooltip)
{
    GtkWidget *b = gtk_toggle_button_new();
    GtkWidget *in = hbox(sp::s);
    GtkWidget *ic = gtk_image_new_from_icon_name(icon);
    gtk_box_append(GTK_BOX(in), ic);
    gtk_box_append(GTK_BOX(in), label(text));
    gtk_button_set_child(GTK_BUTTON(b), in);
    gtk_widget_set_tooltip_text(b, tooltip.c_str());
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    g_object_set_data(G_OBJECT(b), "icon", ic);
    return b;
}

struct Bar {
    std::string page;
    GtkWidget *left = nullptr, *fav = nullptr, *entry = nullptr, *smartHolder = nullptr;
    GtkWidget *empty = nullptr;
    std::string emptyBase;
    std::vector<GtkWidget *> chips;
    bool updating = false;
};
} // namespace

GtkWidget *browserBar(const Page &p, const BarSpec &spec)
{
    listsStyle();
    auto *bar = new Bar;
    bar->page = spec.page;
    bar->empty = spec.empty;
    bar->emptyBase = spec.emptyBase;
    const std::string page = spec.page;

    GtkWidget *box = vbox(0);
    g_object_set_data_full(G_OBJECT(box), "bar", bar, +[](gpointer d) { delete static_cast<Bar *>(d); });
    GtkWidget *tools = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, sp::m);
    gutterMargins(tools, sp::s, sp::s);
    gtk_box_append(GTK_BOX(box), tools);
    GtkWidget *left = adw_wrap_box_new();
    bar->left = left;
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(left), sp::s);
    adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(left), sp::s);
    gtk_widget_set_hexpand(left, TRUE);
    gtk_box_append(GTK_BOX(tools), left);
    GtkWidget *right = hbox(sp::s);
    gtk_widget_set_valign(right, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(tools), right);

    if (spec.play) {
        GtkWidget *split = playSplit("albums", [page](const std::string &how) {
            if (page == "albums")
                S().call("playAlbumsView", J{{"how", how}});
            else
                S().call("playBrowserView", J{{"page", page}, {"how", how}});
        });
        gtk_widget_set_name(split, (page + "-play").c_str());
        adw_wrap_box_append(ADW_WRAP_BOX(left), split);
    }
    GtkWidget *focusBtn = nullptr, *revealer = nullptr;
    if (spec.focus) {
        focusBtn = labelledToggle("pan-end-symbolic", "Focus", "Focus (Ctrl+G)");
        gtk_widget_set_name(focusBtn, (page + "-focus-toggle").c_str());
        adw_wrap_box_append(ADW_WRAP_BOX(left), focusBtn);
    }
    if (spec.heart) {
        bar->fav = gtk_toggle_button_new();
        gtk_button_set_icon_name(GTK_BUTTON(bar->fav), "loom-heart-symbolic");
        gtk_widget_set_tooltip_text(bar->fav, "Favorites only");
        gtk_widget_set_valign(bar->fav, GTK_ALIGN_CENTER);
        gtk_widget_set_name(bar->fav, (page + "-heart").c_str());
        adw_wrap_box_append(ADW_WRAP_BOX(left), bar->fav);
        on(bar->fav, "toggled", [bar, page] {
            if (!bar->updating)
                changeView("favorites", Jv(bool(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(bar->fav)))), page);
        });
    }
    for (GtkWidget *w : spec.end)
        gtk_box_append(GTK_BOX(right), w);
    GtkWidget *filterBtn = labelledToggle("loom-filter-symbolic", "Filter", "Filter " + spec.noun);
    gtk_widget_set_name(filterBtn, (page + "-filter-toggle").c_str());
    gtk_box_append(GTK_BOX(right), filterBtn);

    // Filter: debounced, Escape closes it and clears the text.
    GtkWidget *entry = delayedEntry("Filter " + spec.noun, 300, [page](const std::string &t) { changeView("filter", Jv(t), page); });
    bar->entry = entry;
    gtk_widget_set_name(entry, (page + "-filter-entry").c_str());
    GtkWidget *eclamp = adw_clamp_new();
    adw_clamp_set_maximum_size(ADW_CLAMP(eclamp), 420);
    adw_clamp_set_child(ADW_CLAMP(eclamp), entry);
    GtkWidget *searchBar = gtk_search_bar_new();
    gtk_search_bar_set_child(GTK_SEARCH_BAR(searchBar), eclamp);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(searchBar), GTK_EDITABLE(entry));
    g_object_bind_property(filterBtn, "active", searchBar, "search-mode-enabled", GBindingFlags(G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE));
    gtk_box_append(GTK_BOX(box), searchBar);
    on(searchBar, "notify::search-mode-enabled", [searchBar, entry, page] {
        if (!gtk_search_bar_get_search_mode(GTK_SEARCH_BAR(searchBar)) && gtk_editable_get_text(GTK_EDITABLE(entry))[0]) {
            delayedEntrySet(entry, "");
            changeView("filter", Jv(""), page);
        }
    });

    if (spec.focus) {
        revealer = gtk_revealer_new();
        GtkWidget *panelW = panel(page);
        setMargins(panelW, 0, sp::xl, sp::s, sp::xl);
        gtk_revealer_set_child(GTK_REVEALER(revealer), panelW);
        gtk_box_append(GTK_BOX(box), revealer);
        // Focus open: the Core recomputes the columns' counts only while somebody watches, one page at a time.
        on(focusBtn, "toggled", [focusBtn, revealer, page] {
            const bool open = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(focusBtn));
            if (open && windowCollapsed()) {   // small screens: Roon's mini-focus dialog instead of the inline panel
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(focusBtn), FALSE);
                openMiniFocus(page);
                return;
            }
            gtk_revealer_set_reveal_child(GTK_REVEALER(revealer), open);
            gtk_image_set_from_icon_name(GTK_IMAGE(g_object_get_data(G_OBJECT(focusBtn), "icon")), open ? "pan-down-symbolic" : "pan-end-symbolic");
            S().call("watchFocus", J{{"page", page}, {"on", open}});
        });
        g_signal_connect(p.page, "hidden", cb(+[](AdwNavigationPage *, gpointer f) {
            auto *btn = GTK_WIDGET(f);
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(btn)))
                S().call("watchFocus", J{{"page", *static_cast<std::string *>(g_object_get_data(G_OBJECT(btn), "focus-page"))}, {"on", false}});
        }), focusBtn);
        g_object_set_data_full(G_OBJECT(focusBtn), "focus-page", new std::string(page), +[](gpointer d) { delete static_cast<std::string *>(d); });
        p.onShowing([focusBtn, page] {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(focusBtn)))
                S().call("watchFocus", J{{"page", page}, {"on", true}});
        });
        GtkShortcutController *sc = GTK_SHORTCUT_CONTROLLER(gtk_shortcut_controller_new());
        gtk_shortcut_controller_set_scope(sc, GTK_SHORTCUT_SCOPE_GLOBAL);
        gtk_shortcut_controller_add_shortcut(sc, gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_g, GDK_CONTROL_MASK),
                                             gtk_callback_action_new(+[](GtkWidget *, GVariant *, gpointer ud) -> gboolean {
            GtkWidget *btn = GTK_WIDGET(ud);
            if (!gtk_widget_get_mapped(btn))
                return FALSE;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(btn), !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(btn)));
            return TRUE;
        }, focusBtn, nullptr)));
        gtk_widget_add_controller(GTK_WIDGET(p.page), GTK_EVENT_CONTROLLER(sc));
        if (p.args.get("focus") == "1")
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(focusBtn), TRUE);
    }

    // a page with no play / Focus / heart (Genres, History) has an empty left group: it takes no line (and no 12 px gap) on a phone
    gtk_widget_set_visible(left, gtk_widget_get_first_child(left) != nullptr);
    if (!gtk_widget_get_visible(left))
        gtk_widget_set_hexpand(right, TRUE);   // the right group takes the row and keeps to its end
    p.onLayout(tools, [tools, right](bool narrow) {
        gtk_orientable_set_orientation(GTK_ORIENTABLE(tools), narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
        gtk_widget_set_halign(right, narrow ? GTK_ALIGN_START : GTK_ALIGN_END);
    });

    // The view changed (a click here, another client, "View tracks in library"): heart, chips, the box text, the empty state.
    auto update = [bar, page, entry, filterBtn, spec] {
        JsonObject *v = viewOf(page);
        if (bar->fav) {
            bar->updating = true;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(bar->fav), jbool(v, "favorites"));
            gtk_button_set_icon_name(GTK_BUTTON(bar->fav), jbool(v, "favorites") ? "loom-heart-filled-symbolic" : "loom-heart-symbolic");
            bar->updating = false;
        }
        const std::string want = jstr(v, "filter");
        if (!gtk_widget_has_focus(gtk_widget_get_first_child(entry)) && want != gtk_editable_get_text(GTK_EDITABLE(entry))) {
            delayedEntrySet(entry, want);
            if (!want.empty())
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(filterBtn), TRUE);
        }
        if (spec.focus) {
            for (GtkWidget *w : bar->chips)
                adw_wrap_box_remove(ADW_WRAP_BOX(bar->left), w);
            bar->chips.clear();
            const auto f = applied(page);
            for (size_t i = 0; i < f.size(); ++i) {
                GtkWidget *c = chip(i, page);
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), c);
                bar->chips.push_back(c);
            }
            if (!g_editOid.empty() && (page == "albums" || page == "tracks")) {
                // LB-109: saving writes the open browser's criteria into the playlist (updateSmartPlaylist), then the playlist opens again
                GtkWidget *lbl = label("Editing the Focus of " + (g_editName.empty() ? std::string("this playlist") : g_editName), {"heading"});
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), lbl);
                bar->chips.push_back(lbl);
                GtkWidget *save = gtk_button_new_with_label("Save");
                addClasses(save, {"suggested-action", "pill-small"});
                gtk_widget_set_name(save, "smart-edit-save");
                gtk_widget_set_valign(save, GTK_ALIGN_CENTER);
                onClick(save, [page] {
                    const std::string oid = g_editOid;
                    g_editOid.clear();
                    S().call("updateSmartPlaylist", J{{"oid", oid}, {"page", page}});
                    app().openPlaylist(oid);
                });
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), save);
                bar->chips.push_back(save);
                GtkWidget *cancel = gtk_button_new_with_label("Cancel");
                addClasses(cancel, {"flat", "pill-small"});
                gtk_widget_set_name(cancel, "smart-edit-cancel");
                gtk_widget_set_valign(cancel, GTK_ALIGN_CENTER);
                onClick(cancel, [] {
                    const std::string oid = g_editOid;
                    g_editOid.clear();
                    app().openPlaylist(oid);
                });
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), cancel);
                bar->chips.push_back(cancel);
            } else if (!f.empty() && S().feature("smartPlaylists") && (page == "albums" || page == "tracks")) {
                GtkWidget *smart = gtk_button_new_with_label("Create Smart Playlist");
                gtk_widget_add_css_class(smart, "flat");
                gtk_widget_set_valign(smart, GTK_ALIGN_CENTER);
                onClick(smart, [page] { smartPlaylist(page); });
                adw_wrap_box_append(ADW_WRAP_BOX(bar->left), smart);
                bar->chips.push_back(smart);
            }
        }
        if (bar->empty) {
            const std::string hint = emptyHint(page);
            adw_status_page_set_description(ADW_STATUS_PAGE(bar->empty), esc(hint.empty() ? bar->emptyBase : hint).c_str());
            PageScope sc(page);
            const std::string filter = jstr(view(), "filter");
            if (!filter.empty()) {
                static const std::map<std::string, std::string> nouns{{"albums", "albums"}, {"artists", "artists"}, {"composers", "composers"},
                                                                      {"works", "compositions"}, {"tracks", "tracks"}, {"tags", "tags"},
                                                                      {"genres", "genres"}, {"playlists", "playlists"}};
                auto it = nouns.find(page);
                adw_status_page_set_title(ADW_STATUS_PAGE(bar->empty), (it != nouns.end() ? "No " + it->second + " match \"" + filter + "\""
                                                                                            : "No matches for \"" + filter + "\"").c_str());
            } else if (hint.empty()) {
                // nothing narrows the view: an offline storage location (Roon's library.storage_offline), else the empty library
                bool offline = false;
                JsonArray *items = jarr(S().propObj("alerts"), "items");
                for (guint i = 0; i < jlen(items); ++i)
                    offline = offline || jstr(jat(items, i), "kind") == "storage";
                static const std::map<std::string, std::string> lib{{"albums", "albums"}, {"tracks", "tracks"}, {"works", "compositions"},
                                                                    {"artists", "artists"}, {"composers", "composers"}};
                auto it = lib.find(page);
                GtkWidget *btn = nullptr;
                if (offline) {
                    adw_status_page_set_title(ADW_STATUS_PAGE(bar->empty), "It looks like one of your Storage locations could be offline.");
                    adw_status_page_set_description(ADW_STATUS_PAGE(bar->empty), "Go to Storage settings and make sure everything is connected.");
                    btn = gtk_button_new_with_label("Storage");
                    onClick(btn, [] { openSettings("storage"); });
                } else if (it != lib.end()) {
                    adw_status_page_set_title(ADW_STATUS_PAGE(bar->empty), ("You don't have any " + it->second + " in your library").c_str());
                    btn = gtk_button_new_with_label("Add Music");
                    onClick(btn, [] { openAddMusicDialog(); });
                }
                if (btn && !S().feature("coreAdmin")) {   // both lead to the server's settings
                    g_object_unref(g_object_ref_sink(btn));
                    btn = nullptr;
                }
                if (btn) {
                    addClasses(btn, {"pill", "suggested-action"});
                    gtk_widget_set_halign(btn, GTK_ALIGN_CENTER);
                    gtk_widget_set_name(btn, "empty-library-action");
                }
                adw_status_page_set_child(ADW_STATUS_PAGE(bar->empty), btn);
            }
        }
    };
    S().watchMany(box, {"albumsView", "browserViews", "alerts"}, update);
    return box;
}

} // namespace loom::gtk::focus
