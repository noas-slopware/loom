// MUSE: the parametric EQ editor (frequency-response graph with draggable band dots, band list,
// pre-gain, EQ presets) and the Procedural EQ operations list. Every edit sends the whole spec
// with dspSetSpec; the editor keeps its own working copy so two quick edits do not lose each other.
#include "app.h"
#include "spacing.h"
#include "muse.h"
#include "pages/settings.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::gtk {
namespace muse {

namespace {

struct BandType {
    const char *id, *label;
    bool gain, q, slope;
    const char *description;   // popup_filter_type_picker, verbatim
};
// In the order of Roon's type picker.
const BandType kTypes[] = {
    {"equalize_frequency", "Peak/dip", true, true, false,
     "Adjust the loudness of a specific frequency. Sometimes referred to as \"Parametric\" or \"Presence\" filters."},
    {"high_shelf", "High shelf", true, true, false, "Adjust the loudness of high frequencies, without adjusting lower frequencies."},
    {"low_shelf", "Low shelf", true, true, false, "Adjust the loudness of low frequencies, without adjusting higher frequencies."},
    {"high_pass", "High pass", false, false, true, "Preserve high frequencies and attenuate low frequencies."},
    {"low_pass", "Low pass", false, false, true, "Preserve low frequencies and attenuate high frequencies."},
    {"band_pass", "Band Pass", false, true, false, "Preserve a segment of the frequency range while attenuating higher and lower frequencies"},
    {"band_stop", "Band stop", false, true, false,
     "Severely attenuate part of the frequency range, without affecting higher or lower frequencies. Steep band-stop filters are sometimes referred to as \"notch\" filters."},
};

// popup_filter_type_picker: one row per type with Roon's description; fn(type id).
void typePicker(const std::string &title, const std::string &current, std::function<void(const std::string &)> fn)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title.c_str());
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    setMargins(list, sp::m);
    for (const BandType &t : kTypes) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), t.label);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(t.description).c_str());
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
        GtkWidget *mark = gtk_image_new_from_icon_name("object-select-symbolic");
        gtk_widget_set_opacity(mark, current == t.id ? 1.0 : 0.0);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), mark);
        gtk_widget_set_name(row, (std::string("muse-type-") + t.id).c_str());
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string id = t.id;
        on(row, "activated", [d, fn, id] {
            adw_dialog_close(d);
            fn(id);
        });
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    adw_dialog_present(d, GTK_WIDGET(app().win));
}

const BandType *typeOf(const std::string &id)
{
    for (const BandType &t : kTypes)
        if (id == t.id)
            return &t;
    return &kTypes[0];
}

constexpr double kFMin = 20, kFMax = 22000;

struct EqState {
    std::string subOid;
    JsonNode *spec = nullptr;
    int sel = -1;
    GtkWidget *graph = nullptr, *bandGroup = nullptr;
    std::vector<GtkWidget *> bandRows;
    int dragBand = -1;
    bool moved = false;
    double dragFx = 0, dragFy = 0;
    std::function<void(JsonNode *)> own;   // Loom ARC's equalizer: gets every change, and its number of bands is fixed
    double preMax = 12;                    // the pre-gain's range, dB
    ~EqState()
    {
        if (spec)
            json_node_unref(spec);
    }
    JsonObject *obj() const { return json_node_get_object(spec); }
    JsonArray *bands() const { return jarr(obj(), "bands"); }
    guint count() const { return jlen(bands()); }
    JsonObject *band(int i) const { return jat(bands(), guint(i)); }
    double yRange(double *lo, double *hi) const
    {
        double maxAbs = 0;
        for (guint i = 0; i < count(); ++i)
            if (jbool(band(int(i)), "enabled", true))
                maxAbs = std::max(maxAbs, std::fabs(jnum(band(int(i)), "gainDb")));
        const double R = maxAbs > 10 ? 24 : 12;
        *lo = jhas(obj(), "yMinDb") ? jnum(obj(), "yMinDb") : -R;
        *hi = jhas(obj(), "yMaxDb") ? jnum(obj(), "yMaxDb") : R;
        if (*hi - *lo < 2) {
            *lo = -R;
            *hi = R;
        }
        return *hi - *lo;
    }
};
using EqPtr = std::shared_ptr<EqState>;

void commit(const EqPtr &st)
{
    if (st->own)
        st->own(st->spec);
    else
        S().call("dspSetSpec", J{{"oid", st->subOid}, {"spec", Jv(json_node_copy(st->spec))}, {"apply", true}});
}

void setNum(JsonObject *b, const char *key, double v)
{
    json_object_set_double_member(b, key, v);
}

// --- response ---------------------------------------------------------------------------------
double bandDb(JsonObject *b, double f)
{
    if (!jbool(b, "enabled", true))
        return 0;
    const std::string type = jstr(b, "type");
    const double f0 = std::clamp(jnum(b, "frequency", 1000), kFMin, kFMax), gain = jnum(b, "gainDb"), Q = std::max(0.01, jnum(b, "q", 1));
    if (type == "low_pass" || type == "high_pass") {
        const double n = std::clamp(jnum(b, "order", 1), 1.0, 6.0);
        const double r = type == "low_pass" ? f / f0 : f0 / f;
        return -10 * std::log10(1 + std::pow(r, 2 * n));
    }
    const double fs = 96000, w0 = 2 * G_PI * f0 / fs, cw = std::cos(w0), sw = std::sin(w0);
    const double alpha = sw / (2 * Q), A = std::pow(10, gain / 40);
    double b0, b1, b2, a0, a1, a2;
    if (type == "low_shelf") {
        const double beta = 2 * std::sqrt(A) * alpha;
        b0 = A * ((A + 1) - (A - 1) * cw + beta);
        b1 = 2 * A * ((A - 1) - (A + 1) * cw);
        b2 = A * ((A + 1) - (A - 1) * cw - beta);
        a0 = (A + 1) + (A - 1) * cw + beta;
        a1 = -2 * ((A - 1) + (A + 1) * cw);
        a2 = (A + 1) + (A - 1) * cw - beta;
    } else if (type == "high_shelf") {
        const double beta = 2 * std::sqrt(A) * alpha;
        b0 = A * ((A + 1) + (A - 1) * cw + beta);
        b1 = -2 * A * ((A - 1) + (A + 1) * cw);
        b2 = A * ((A + 1) + (A - 1) * cw - beta);
        a0 = (A + 1) - (A - 1) * cw + beta;
        a1 = 2 * ((A - 1) - (A + 1) * cw);
        a2 = (A + 1) - (A - 1) * cw - beta;
    } else if (type == "band_pass") {
        b0 = alpha;
        b1 = 0;
        b2 = -alpha;
        a0 = 1 + alpha;
        a1 = -2 * cw;
        a2 = 1 - alpha;
    } else if (type == "band_stop") {
        b0 = 1;
        b1 = -2 * cw;
        b2 = 1;
        a0 = 1 + alpha;
        a1 = -2 * cw;
        a2 = 1 - alpha;
    } else {
        b0 = 1 + alpha * A;
        b1 = -2 * cw;
        b2 = 1 - alpha * A;
        a0 = 1 + alpha / A;
        a1 = -2 * cw;
        a2 = 1 - alpha / A;
    }
    const double w = 2 * G_PI * f / fs;
    const double nr = b0 + b1 * std::cos(w) + b2 * std::cos(2 * w), ni = -(b1 * std::sin(w) + b2 * std::sin(2 * w));
    const double dr = a0 + a1 * std::cos(w) + a2 * std::cos(2 * w), di = -(a1 * std::sin(w) + a2 * std::sin(2 * w));
    const double num = nr * nr + ni * ni, den = dr * dr + di * di;
    return 10 * std::log10(std::max(1e-12, num / std::max(1e-12, den)));
}

double totalDb(const EqState &st, double f)
{
    double db = jnum(st.obj(), "gainDb");
    for (guint i = 0; i < st.count(); ++i)
        db += bandDb(st.band(int(i)), f);
    return db;
}

const unsigned kPalette[] = {0xE5A50A, 0xE66100, 0xC01C28, 0x9141AC, 0x3584E4, 0x2EC27E, 0x986A44};

struct Plot {
    double padL = 38, padR = 12, padT = 10, padB = 22, w = 0, h = 0, lo = -12, hi = 12;
    double x(double f) const { return padL + (w - padL - padR) * std::log(f / kFMin) / std::log(kFMax / kFMin); }
    double y(double db) const { return padT + (h - padT - padB) * (hi - db) / (hi - lo); }
    double freqAt(double px) const { return kFMin * std::exp((px - padL) / (w - padL - padR) * std::log(kFMax / kFMin)); }
    double dbAt(double py) const { return hi - (py - padT) / (h - padT - padB) * (hi - lo); }
};

Plot plotFor(const EqState &st, int w, int h)
{
    Plot p;
    p.w = w;
    p.h = h;
    st.yRange(&p.lo, &p.hi);
    return p;
}

double dotDb(JsonObject *b)
{
    const BandType *t = typeOf(jstr(b, "type"));
    return t->gain ? jnum(b, "gainDb") : 0;
}

void drawGraph(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer ud)
{
    auto *stp = static_cast<EqPtr *>(ud);
    EqState &st = **stp;
    GtkWidget *wd = GTK_WIDGET(area);
    GdkRGBA fg;
    gtk_widget_get_color(wd, &fg);
    const Plot p = plotFor(st, w, h);
    AdwStyleManager *mgr = adw_style_manager_get_default();
    GdkRGBA accent;
    adw_accent_color_to_rgba(adw_style_manager_get_accent_color(mgr), &accent);

    // grid
    cairo_set_line_width(cr, 1);
    PangoLayout *lay = gtk_widget_create_pango_layout(wd, "");
    auto text = [&](const std::string &t, double x, double y, double ax) {
        pango_layout_set_markup(lay, ("<span size=\"x-small\">" + t + "</span>").c_str(), -1);
        int tw, th;
        pango_layout_get_pixel_size(lay, &tw, &th);
        cairo_move_to(cr, x - tw * ax, y - th / 2.0);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.6);
        pango_cairo_show_layout(cr, lay);
    };
    const double range = p.hi - p.lo;
    double step = 24;
    for (double s : {1.0, 2.0, 3.0, 6.0, 12.0, 24.0})
        if (range / s <= 8) {
            step = s;
            break;
        }
    for (double db = std::ceil(p.lo / step) * step; db <= p.hi + 1e-6; db += step) {
        const double y = std::round(p.y(db)) + 0.5;
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, std::fabs(db) < 1e-6 ? 0.35 : 0.12);
        cairo_move_to(cr, p.padL, y);
        cairo_line_to(cr, w - p.padR, y);
        cairo_stroke(cr);
        char buf[16];
        g_snprintf(buf, sizeof buf, "%g", db);
        text(buf, p.padL - 6, y, 1.0);
    }
    for (double f : {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0}) {
        const double x = std::round(p.x(f)) + 0.5;
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.12);
        cairo_move_to(cr, x, p.padT);
        cairo_line_to(cr, x, h - p.padB);
        cairo_stroke(cr);
        char buf[16];
        if (f >= 1000)
            g_snprintf(buf, sizeof buf, "%gk", f / 1000);
        else
            g_snprintf(buf, sizeof buf, "%g", f);
        text(buf, x, h - p.padB / 2.0 + 2, 0.5);
    }
    g_object_unref(lay);

    // response curve
    cairo_save(cr);
    cairo_rectangle(cr, p.padL, p.padT, w - p.padL - p.padR, h - p.padT - p.padB);
    cairo_clip(cr);
    const int n = 240;
    const double zero = p.y(0);
    cairo_move_to(cr, p.x(kFMin), zero);
    for (int i = 0; i <= n; ++i) {
        const double f = kFMin * std::pow(kFMax / kFMin, double(i) / n);
        cairo_line_to(cr, p.x(f), std::clamp(p.y(totalDb(st, f)), p.padT - 4, double(h) - p.padB + 4));
    }
    cairo_line_to(cr, p.x(kFMax), zero);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, accent.red, accent.green, accent.blue, 0.14);
    cairo_fill(cr);
    for (int i = 0; i <= n; ++i) {
        const double f = kFMin * std::pow(kFMax / kFMin, double(i) / n);
        const double y = std::clamp(p.y(totalDb(st, f)), p.padT - 4, double(h) - p.padB + 4);
        if (i == 0)
            cairo_move_to(cr, p.x(f), y);
        else
            cairo_line_to(cr, p.x(f), y);
    }
    cairo_set_line_width(cr, 2);
    cairo_set_source_rgba(cr, accent.red, accent.green, accent.blue, 1);
    cairo_stroke(cr);
    cairo_restore(cr);

    // band dots
    for (guint i = 0; i < st.count(); ++i) {
        JsonObject *b = st.band(int(i));
        const double x = p.x(std::clamp(jnum(b, "frequency", 1000), kFMin, kFMax)), y = p.y(std::clamp(dotDb(b), p.lo, p.hi));
        const unsigned c = kPalette[i % 7];
        const double r = int(i) == st.sel ? 8 : 6;
        cairo_arc(cr, x, y, r, 0, 2 * G_PI);
        if (jbool(b, "enabled", true)) {
            cairo_set_source_rgb(cr, ((c >> 16) & 0xff) / 255.0, ((c >> 8) & 0xff) / 255.0, (c & 0xff) / 255.0);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, 1, 1, 1, 0.9);
        } else {
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.08);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.45);
        }
        cairo_set_line_width(cr, int(i) == st.sel ? 2.5 : 1.5);
        cairo_stroke(cr);
    }
}

int hitBand(const EqState &st, double x, double y, int w, int h)
{
    const Plot p = plotFor(st, w, h);
    int best = -1;
    double bestD = 18 * 18;
    for (guint i = 0; i < st.count(); ++i) {
        JsonObject *b = st.band(int(i));
        const double dx = p.x(std::clamp(jnum(b, "frequency", 1000), kFMin, kFMax)) - x, dy = p.y(std::clamp(dotDb(b), p.lo, p.hi)) - y;
        const double d = dx * dx + dy * dy;
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    return best;
}

// --- band rows --------------------------------------------------------------------------------
std::string bandSummary(JsonObject *b)
{
    const BandType *t = typeOf(jstr(b, "type"));
    char buf[96];
    const double f = jnum(b, "frequency", 1000);
    std::string fs = f >= 1000 ? std::string(g_ascii_formatd(buf, sizeof buf, "%.4g", f / 1000)) + " kHz" : std::string(g_ascii_formatd(buf, sizeof buf, "%.4g", f)) + " Hz";
    std::string out = std::string(t->label) + " · " + fs;
    if (t->gain)
        out += std::string(" · ") + g_ascii_formatd(buf, sizeof buf, "%.3g", jnum(b, "gainDb")) + " dB";
    return out;
}

void rebuildBands(const EqPtr &st);

void selectBand(const EqPtr &st, int i)
{
    st->sel = i;
    for (size_t k = 0; k < st->bandRows.size(); ++k)
        if (ADW_IS_EXPANDER_ROW(st->bandRows[k]) && adw_expander_row_get_enable_expansion(ADW_EXPANDER_ROW(st->bandRows[k])))
            adw_expander_row_set_expanded(ADW_EXPANDER_ROW(st->bandRows[k]), int(k) == i);
    gtk_widget_queue_draw(st->graph);
}

void setType(const EqPtr &st, int i, const std::string &type)
{
    JsonObject *b = st->band(i);
    const BandType *t = typeOf(type);
    json_object_set_string_member(b, "type", type.c_str());
    if (t->gain) {
        if (!jhas(b, "gainDb"))
            setNum(b, "gainDb", 0);
    } else {
        json_object_set_null_member(b, "gainDb");
    }
    if (t->q) {
        if (!jhas(b, "q"))
            setNum(b, "q", 1);
    } else {
        json_object_set_null_member(b, "q");
    }
    if (t->slope) {
        if (!jhas(b, "order"))
            json_object_set_int_member(b, "order", 1);
    } else {
        json_object_set_null_member(b, "order");
    }
    commit(st);
    rebuildBands(st);
}

void removeBand(const EqPtr &st, int i)
{
    confirmDialog("Remove band?", "Are you sure you want to remove this band? All changes to this band will be lost.", "Remove", true, [st, i] {
        if (i < 0 || guint(i) >= st->count())
            return;
        json_array_remove_element(st->bands(), guint(i));
        st->sel = -1;
        commit(st);
        rebuildBands(st);
    });
}

GtkWidget *bandRow(const EqPtr &st, int i)
{
    JsonObject *b = st->band(i);
    const BandType *t = typeOf(jstr(b, "type"));
    GtkWidget *er = adw_expander_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(er), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(er), ("Band " + std::to_string(i + 1)).c_str());
    adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(er), esc(bandSummary(b)).c_str());
    adw_expander_row_set_show_enable_switch(ADW_EXPANDER_ROW(er), TRUE);
    adw_expander_row_set_enable_expansion(ADW_EXPANDER_ROW(er), jbool(b, "enabled", true));
    gtk_widget_set_name(er, ("muse-band-" + std::to_string(i)).c_str());
    const std::string id = "muse-band" + std::to_string(i) + "-";
    auto summaryUpdate = [er, st, i] {
        if (i < int(st->count()))
            adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(er), esc(bandSummary(st->band(i))).c_str());
        gtk_widget_queue_draw(st->graph);
    };
    // type: Roon's picker with a description per type
    GtkWidget *typeRow = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(typeRow), "Type");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(typeRow), t->label);
    gtk_widget_add_css_class(typeRow, "property");
    adw_action_row_add_suffix(ADW_ACTION_ROW(typeRow), gtk_image_new_from_icon_name("pan-down-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(typeRow), TRUE);
    gtk_widget_set_name(typeRow, (id + "type").c_str());
    on(typeRow, "activated", [st, i, cur = std::string(t->id)] {
        typePicker("Type", cur, [st, i](const std::string &type) {
            if (i < int(st->count()) && jstr(st->band(i), "type") != type)
                setType(st, i, type);
        });
    });
    adw_expander_row_add_row(ADW_EXPANDER_ROW(er), typeRow);
    adw_expander_row_add_row(ADW_EXPANDER_ROW(er), spinRow((id + "freq").c_str(), "Frequency (Hz)", "", kFMin, kFMax, 1, 1, jnum(b, "frequency", 1000), [st, i, summaryUpdate](double v) {
        if (i >= int(st->count()))
            return;
        setNum(st->band(i), "frequency", v);
        commit(st);
        summaryUpdate();
    }));
    if (t->gain)
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), spinRow((id + "gain").c_str(), "Gain (dB)", "", -24, 24, 0.1, 1, jnum(b, "gainDb"), [st, i, summaryUpdate](double v) {
            if (i >= int(st->count()))
                return;
            setNum(st->band(i), "gainDb", v);
            commit(st);
            summaryUpdate();
        }));
    if (t->q)
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), spinRow((id + "q").c_str(), "Q", "", 0.01, 100, 0.01, 2, jnum(b, "q", 1), [st, i, summaryUpdate](double v) {
            if (i >= int(st->count()))
                return;
            setNum(st->band(i), "q", v);
            commit(st);
            summaryUpdate();
        }));
    if (t->slope) {
        std::vector<std::string> slopes;
        for (int o = 1; o <= 6; ++o)
            slopes.push_back(std::to_string(6 * o) + " dB/Octave");
        const int order = std::clamp(int(std::lround(jnum(b, "order", 1))), 1, 6);
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), comboRow((id + "slope").c_str(), "Slope", "", slopes, order - 1, [st, i, summaryUpdate](int k) {
            if (i >= int(st->count()))
                return;
            json_object_set_int_member(st->band(i), "order", k + 1);
            commit(st);
            summaryUpdate();
        }));
    }
    if (!st->own) {
        GtkWidget *rm = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rm), "Remove band");
        GtkWidget *rmb = gtk_button_new_with_label("Remove");
        addClasses(rmb, {"destructive-action"});
        gtk_widget_set_valign(rmb, GTK_ALIGN_CENTER);
        gtk_widget_set_name(rmb, (id + "remove").c_str());
        onClick(rmb, [st, i] { removeBand(st, i); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(rm), rmb);
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), rm);
    }
    on(er, "notify::enable-expansion", [er, st, i] {
        if (i >= int(st->count()))
            return;
        const bool on = adw_expander_row_get_enable_expansion(ADW_EXPANDER_ROW(er));
        if (on == jbool(st->band(i), "enabled", true))
            return;
        json_object_set_boolean_member(st->band(i), "enabled", on);
        commit(st);
        gtk_widget_queue_draw(st->graph);
    });
    on(er, "notify::expanded", [er, st, i] {
        if (adw_expander_row_get_expanded(ADW_EXPANDER_ROW(er)) && st->sel != i) {
            st->sel = i;
            gtk_widget_queue_draw(st->graph);
        }
    });
    return er;
}

void rebuildBands(const EqPtr &st)
{
    for (GtkWidget *r : st->bandRows)
        adw_preferences_group_remove(ADW_PREFERENCES_GROUP(st->bandGroup), r);
    st->bandRows.clear();
    for (guint i = 0; i < st->count(); ++i) {
        GtkWidget *r = bandRow(st, int(i));
        st->bandRows.push_back(r);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(st->bandGroup), r);
    }
    if (st->sel >= int(st->count()))
        st->sel = -1;
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(st->bandGroup), st->count() ? nullptr : "Tap above to add a band.");
    gtk_widget_queue_draw(st->graph);
}

void zoom(const EqPtr &st, bool in)
{
    double lo, hi;
    const double range = st->yRange(&lo, &hi);
    double R = range / 2;
    R = in ? std::max(3.0, R / 2) : std::min(48.0, R * 2);
    setNum(st->obj(), "yMinDb", -R);
    setNum(st->obj(), "yMaxDb", R);
    if (!st->own)   // arcd doesn't keep the graph's range
        commit(st);
    gtk_widget_queue_draw(st->graph);
}

GtkWidget *presetMenu(const EqPtr &st)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_name(mb, "muse-eq-presets");
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), "document-save-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(content), "Save/load EQ");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    addClasses(mb, {"flat"});
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    gtk_widget_set_size_request(box, 280, -1);
    JsonArray *presets = jarr(jobj(S().propObj("zoneDsp"), "config"), "eqPresets");
    if (jlen(presets))
        gtk_box_append(GTK_BOX(box), label("Save/load EQ", {"heading", "dim-label"}));
    for (guint i = 0; i < jlen(presets); ++i) {
        const std::string poid = jstr(jat(presets, i), "oid"), name = jstr(jat(presets, i), "name");
        GtkWidget *row = hbox(sp::toolbar);
        GtkWidget *load = gtk_button_new();
        addClasses(load, {"flat", "menu-entry"});
        gtk_widget_set_hexpand(load, TRUE);
        GtkWidget *l = label(name);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
        gtk_button_set_child(GTK_BUTTON(load), l);
        gtk_widget_set_name(load, "muse-eq-load");
        const std::string sub = st->subOid;
        onClick(load, [pop, sub, poid] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            S().call("dspEqLoadPreset", J{{"oid", sub}, {"preset", poid}});
        });
        GtkWidget *edit = iconButton("document-edit-symbolic", "Rename or delete", {"flat", "circular"});
        gtk_widget_set_name(edit, "muse-eq-edit");
        onClick(edit, [pop, poid, name] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            // dialog_edit_dsp_preset for an EQ preset: "Rename EQ" / "EQ name", Delete on the left
            presetNameDialog("Rename EQ", "EQ name", name, "New preset name", presetNames("eqPresets"),
                             [poid](const std::string &n) { S().call("dspEqRenamePreset", J{{"oid", poid}, {"name", n}}); }, [poid] {
                                 confirmDialog("Delete preset?", "Are you sure you want to delete this preset? This can't be undone", "Yes", true,
                                               [poid] { S().call("dspEqDeletePreset", J{{"oid", poid}}); });
                             });
        });
        gtk_box_append(GTK_BOX(row), load);
        gtk_box_append(GTK_BOX(row), edit);
        gtk_box_append(GTK_BOX(box), row);
    }
    if (jlen(presets))
        gtk_box_append(GTK_BOX(box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    auto entry = [&](const char *text, const char *name, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        gtk_widget_set_name(b, name);
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    const std::string sub = st->subOid;
    entry("Save EQ as…", "muse-eq-save", [sub] {
        presetNameDialog("Save preset", "Preset name", "", "", presetNames("eqPresets"),
                         [sub](const std::string &n) { S().call("dspEqSavePreset", J{{"oid", sub}, {"name", n}}); });
    });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

GtkWidget *graphArea(const EqPtr &st)
{
    st->graph = gtk_drawing_area_new();
    gtk_widget_set_name(st->graph, "muse-eq-graph");
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(st->graph), 240);
    gtk_widget_set_hexpand(st->graph, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(st->graph), drawGraph, new EqPtr(st), +[](gpointer p) { delete static_cast<EqPtr *>(p); });
    g_signal_connect_object(adw_style_manager_get_default(), "notify::dark", G_CALLBACK(gtk_widget_queue_draw), st->graph, G_CONNECT_SWAPPED);
    return st->graph;
}

GtkWidget *buildEditor(const EqPtr &st, JsonNode *spec, bool withPresets);

} // namespace

GtkWidget *eqEditor(const std::string &subOid, JsonNode *spec, bool withPresets, const std::string &)
{
    auto st = std::make_shared<EqState>();
    st->subOid = subOid;
    return buildEditor(st, spec, withPresets);
}

GtkWidget *eqEditorOwn(JsonNode *spec, double preMax, std::function<void(JsonNode *)> changed)
{
    auto st = std::make_shared<EqState>();
    st->own = std::move(changed);
    st->preMax = preMax;
    return buildEditor(st, spec, false);
}

GtkWidget *eqCurve(JsonNode *spec)
{
    auto st = std::make_shared<EqState>();
    st->spec = json_node_copy(spec);
    GtkWidget *frame = gtk_frame_new(nullptr);
    gtk_widget_add_css_class(frame, "card");
    gtk_frame_set_child(GTK_FRAME(frame), graphArea(st));
    return frame;
}

namespace {
GtkWidget *buildEditor(const EqPtr &st, JsonNode *spec, bool withPresets)
{
    st->spec = spec ? json_node_copy(spec) : json_node_new(JSON_NODE_NULL);
    if (!JSON_NODE_HOLDS_OBJECT(st->spec)) {
        json_node_unref(st->spec);
        JsonObject *o = json_object_new();
        json_object_set_array_member(o, "bands", json_array_new());
        st->spec = json_node_new(JSON_NODE_OBJECT);
        json_node_take_object(st->spec, o);
    }
    if (!jarr(st->obj(), "bands"))
        json_object_set_array_member(st->obj(), "bands", json_array_new());
    GtkWidget *box = vbox(sp::m);
    g_object_set_data_full(G_OBJECT(box), "eq", new EqPtr(st), +[](gpointer p) { delete static_cast<EqPtr *>(p); });

    // graph
    GtkWidget *frame = gtk_frame_new(nullptr);
    gtk_widget_add_css_class(frame, "card");
    graphArea(st);
    GtkGesture *drag = gtk_gesture_drag_new();
    g_signal_connect(drag, "drag-begin", cb(+[](GtkGestureDrag *gesture, double x, double y, gpointer ud) {
        auto &st = *static_cast<EqPtr *>(ud);
        GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
        const int i = hitBand(*st, x, y, gtk_widget_get_width(w), gtk_widget_get_height(w));
        st->dragBand = i;
        st->moved = false;
        if (i >= 0) {
            const Plot p = plotFor(*st, gtk_widget_get_width(w), gtk_widget_get_height(w));
            st->dragFx = p.x(std::clamp(jnum(st->band(i), "frequency", 1000), kFMin, kFMax));
            st->dragFy = p.y(std::clamp(dotDb(st->band(i)), p.lo, p.hi));
            gtk_gesture_set_state(GTK_GESTURE(gesture), GTK_EVENT_SEQUENCE_CLAIMED);
            setDragging(true);
            selectBand(st, i);
        }
    }), new EqPtr(st));
    g_signal_connect(drag, "drag-update", cb(+[](GtkGestureDrag *gesture, double dx, double dy, gpointer ud) {
        auto &st = *static_cast<EqPtr *>(ud);
        if (st->dragBand < 0 || guint(st->dragBand) >= st->count())
            return;
        GtkWidget *w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(gesture));
        const Plot p = plotFor(*st, gtk_widget_get_width(w), gtk_widget_get_height(w));
        st->moved = true;
        JsonObject *b = st->band(st->dragBand);
        setNum(b, "frequency", std::clamp(p.freqAt(st->dragFx + dx), kFMin, kFMax));
        if (typeOf(jstr(b, "type"))->gain)
            setNum(b, "gainDb", std::clamp(p.dbAt(st->dragFy + dy), -24.0, 24.0));
        gtk_widget_queue_draw(w);
    }), new EqPtr(st));
    g_signal_connect(drag, "drag-end", cb(+[](GtkGestureDrag *, double, double, gpointer ud) {
        auto &st = *static_cast<EqPtr *>(ud);
        if (st->dragBand < 0)
            return;
        const int i = st->dragBand;
        st->dragBand = -1;
        if (st->moved) {
            commit(st);
            rebuildBands(st);   // the rows show the new numbers
        }
        selectBand(st, i);
        setDragging(false);
    }), new EqPtr(st));
    gtk_widget_add_controller(st->graph, GTK_EVENT_CONTROLLER(drag));
    gtk_frame_set_child(GTK_FRAME(frame), st->graph);
    gtk_box_append(GTK_BOX(box), frame);

    GtkWidget *tools = hbox(sp::s);
    if (withPresets)
        gtk_box_append(GTK_BOX(tools), presetMenu(st));
    gtk_box_append(GTK_BOX(tools), spacer());
    GtkWidget *zo = iconButton("zoom-out-symbolic", "Zoom out", {"flat", "circular"});
    gtk_widget_set_name(zo, "muse-eq-zoom-out");
    onClick(zo, [st] { zoom(st, false); });
    GtkWidget *zi = iconButton("zoom-in-symbolic", "Zoom in", {"flat", "circular"});
    gtk_widget_set_name(zi, "muse-eq-zoom-in");
    onClick(zi, [st] { zoom(st, true); });
    gtk_box_append(GTK_BOX(tools), zo);
    gtk_box_append(GTK_BOX(tools), zi);
    gtk_box_append(GTK_BOX(box), tools);

    // pre-gain
    GtkWidget *pg = group();
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(pg), spinRow("muse-eq-pregain", "Pre-gain (dB)", "Applied before the bands.", -st->preMax, st->preMax, 0.1, 1, jnum(st->obj(), "gainDb"), [st](double v) {
        setNum(st->obj(), "gainDb", v);
        commit(st);
        gtk_widget_queue_draw(st->graph);
    }));
    gtk_box_append(GTK_BOX(box), pg);

    // bands
    st->bandGroup = group("Bands");
    GtkWidget *add = gtk_button_new();
    GtkWidget *addc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(addc), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(addc), "Add band");
    gtk_button_set_child(GTK_BUTTON(add), addc);
    addClasses(add, {"flat"});
    gtk_widget_set_name(add, "muse-eq-add-band");
    // Roon's "Add band" opens the type picker first; the new band gets that type.
    onClick(add, [st] {
        typePicker("Add band", "", [st](const std::string &type) {
            const BandType *t = typeOf(type);
            JsonObject *b = json_object_new();
            json_object_set_string_member(b, "type", t->id);
            setNum(b, "frequency", 1000);
            if (t->q)
                setNum(b, "q", 1);
            else
                json_object_set_null_member(b, "q");
            if (t->gain)
                setNum(b, "gainDb", 0);
            else
                json_object_set_null_member(b, "gainDb");
            if (t->slope)
                json_object_set_int_member(b, "order", 1);
            else
                json_object_set_null_member(b, "order");
            json_object_set_boolean_member(b, "enabled", true);
            json_array_add_object_element(st->bands(), b);
            st->sel = int(st->count()) - 1;
            commit(st);
            rebuildBands(st);
            selectBand(st, st->sel);
        });
    });
    if (st->own)
        g_object_unref(g_object_ref_sink(add));
    else
        groupSuffix(st->bandGroup, add);
    gtk_box_append(GTK_BOX(box), st->bandGroup);
    rebuildBands(st);
    return box;
}
} // namespace

// ============================================================================================
// Procedural EQ
// ============================================================================================
namespace {

std::string channelName(JsonObject *c)
{
    const std::string n = jstr(c, "name");
    return n.empty() ? "Channel " + std::to_string(jint(c, "channel", 0) + 1) : n;
}

GtkWidget *channelsGroup(JsonObject *filter, bool showAll)
{
    JsonArray *chs = jarr(filter, "channels");
    if (!jlen(chs))
        return nullptr;
    GtkWidget *grp = group("Apply to channels:");
    int shown = 0;
    for (guint i = 0; i < jlen(chs); ++i) {
        JsonObject *c = jat(chs, i);
        if (jbool(c, "hidden") && !showAll)
            continue;
        ++shown;
        const std::string oid = jstr(c, "oid");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), channelName(c).c_str());
        GtkWidget *ck = gtk_check_button_new();
        gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), jbool(c, "enabled"));
        gtk_widget_set_valign(ck, GTK_ALIGN_CENTER);
        gtk_widget_set_name(ck, ("muse-ch-" + oid).c_str());
        g_object_set_data_full(G_OBJECT(ck), "fid", g_strdup(("muse-ch-" + oid).c_str()), g_free);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), ck);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), ck);
        on(ck, "toggled", [ck, oid] { dspSet(oid, "IsEnabled", Jv(bool(gtk_check_button_get_active(GTK_CHECK_BUTTON(ck))))); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
    }
    if (!shown)
        return nullptr;
    return grp;
}

void remixEditor(GtkWidget *box, JsonObject *filter, bool showAll)
{
    (void)showAll;
    const std::string sub = jstr(filter, "subOid");
    JsonArray *rules = jarr(filter, "rules");
    GtkWidget *grp = group("Mixing rules");
    // the channel objects stay as the Core sent them; Roon's items read "1: Left", "2: Right", ...
    auto chans = std::make_shared<std::vector<std::shared_ptr<JsonNode>>>();
    std::vector<std::string> names;
    std::vector<gint64> numbers;
    JsonArray *all = jarr(filter, "allChannels");
    for (guint i = 0; i < jlen(all); ++i) {
        chans->emplace_back(json_node_copy(json_array_get_element(all, i)), json_node_unref);
        names.push_back(std::to_string(jint(jat(all, i), "channel", 0) + 1) + ": " + jstr(jat(all, i), "name"));
        numbers.push_back(jint(jat(all, i), "channel", 0));
    }
    auto indexOf = [&numbers](JsonObject *ch) {
        for (size_t k = 0; k < numbers.size(); ++k)
            if (ch && numbers[k] == jint(ch, "channel", -1))
                return int(k);
        return -1;
    };
    for (guint i = 0; i < jlen(rules); ++i) {
        JsonObject *r = jat(rules, i);
        const std::string roid = jstr(r, "oid");
        GtkWidget *er = adw_expander_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(er), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(er), (jstr(r, "input") + " → " + jstr(r, "output")).c_str());
        char buf[32];
        adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(er), (std::string(g_ascii_formatd(buf, sizeof buf, "%.3g", jnum(r, "gainDb"))) + " dB").c_str());
        for (const char *which : {"Input", "Output"}) {
            const std::string w = which, key = w == "Input" ? "inputChannel" : "outputChannel";
            adw_expander_row_add_row(ADW_EXPANDER_ROW(er), comboRow(("muse-mix-" + lower(w) + "-" + roid).c_str(), w + " channel", "", names,
                                                                indexOf(jobj(r, key.c_str())), [roid, w, chans](int k) {
                if (size_t(k) < chans->size())
                    dspSet(roid, (w + "Channel").c_str(), Jv(json_node_copy((*chans)[size_t(k)].get())));
            }));
        }
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), spinRow(("muse-mix-gain-" + roid).c_str(), "Gain (dB)", "", -60, 30, 0.1, 1, jnum(r, "gainDb"),
                                                           [roid](double v) { dspSet(roid, "GainDb", Jv(v)); }));
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), switchRow(("muse-mix-inv-" + roid).c_str(), "Invert phase", "", jbool(r, "invertPhase"),
                                                             [roid](bool on) { dspSet(roid, "InvertPhase", Jv(on)); }));
        GtkWidget *rm = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rm), "Remove mixing rule");
        GtkWidget *rb = gtk_button_new_with_label("Remove");
        addClasses(rb, {"destructive-action"});
        gtk_widget_set_valign(rb, GTK_ALIGN_CENTER);
        gtk_widget_set_name(rb, ("muse-mix-remove-" + roid).c_str());
        onClick(rb, [sub, roid] { S().call("dspRemixRemoveRule", J{{"oid", sub}, {"rule", roid}}); });
        adw_action_row_add_suffix(ADW_ACTION_ROW(rm), rb);
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), rm);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), er);
    }
    GtkWidget *add = gtk_button_new();
    GtkWidget *addc = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(addc), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(addc), "Add mixing rule");
    gtk_button_set_child(GTK_BUTTON(add), addc);
    addClasses(add, {"flat"});
    gtk_widget_set_name(add, "muse-mix-add");
    groupSuffix(grp, add);
    onClick(add, [sub, chans, names] {
        AdwDialog *d = adw_alert_dialog_new("Add mixing rule", nullptr);
        GtkWidget *rows = group();
        auto *sel = new std::array<int, 2>{0, 0};
        auto *gain = new double(0);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(rows), comboRow("muse-mix-input", "Input channel", "", names, 0, [sel](int k) { (*sel)[0] = k; }));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(rows), comboRow("muse-mix-output", "Output channel", "", names, 0, [sel](int k) { (*sel)[1] = k; }));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(rows), spinRow("muse-mix-newgain", "Gain (dB)", "", -60, 30, 0.1, 1, 0, [gain](double v) { *gain = v; }));
        adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), rows);
        adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "add", "Add", nullptr);
        adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "add", ADW_RESPONSE_SUGGESTED);
        adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
        struct Ctx2 {
            std::string sub;
            std::shared_ptr<std::vector<std::shared_ptr<JsonNode>>> chans;
            std::array<int, 2> *sel;
            double *gain;
        };
        g_signal_connect_data(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer ud) {
            auto *c = static_cast<Ctx2 *>(ud);
            if (g_strcmp0(resp, "add") == 0 && size_t((*c->sel)[0]) < c->chans->size() && size_t((*c->sel)[1]) < c->chans->size())
                S().call("dspRemixAddRule", J{{"oid", c->sub},
                                              {"input", Jv(json_node_copy((*c->chans)[size_t((*c->sel)[0])].get()))},
                                              {"output", Jv(json_node_copy((*c->chans)[size_t((*c->sel)[1])].get()))},
                                              {"gainDb", Jv(*c->gain)}});
        }), new Ctx2{sub, chans, sel, gain}, +[](gpointer p, GClosure *) {
            auto *c = static_cast<Ctx2 *>(p);
            delete c->sel;
            delete c->gain;
            delete c;
        }, GConnectFlags(0));
        adw_dialog_present(d, GTK_WIDGET(app().win));
    });
    gtk_box_append(GTK_BOX(box), grp);
}

GtkWidget *operationRow(JsonObject *f, const std::string &peqSub, bool showAll, int idx, int total, std::shared_ptr<std::vector<std::string>> order)
{
    const std::string kind = jstr(f, "kind"), oid = jstr(f, "oid"), sub = jstr(f, "subOid");
    GtkWidget *er = adw_expander_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(er), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(er), jstr(f, "title").c_str());
    // which channels it touches
    std::string chs;
    JsonArray *ca = jarr(f, "channels");
    for (guint i = 0; i < jlen(ca); ++i)
        if (jbool(jat(ca, i), "enabled") && (!jbool(jat(ca, i), "hidden") || showAll))
            chs += (chs.empty() ? "" : ", ") + channelName(jat(ca, i));
    if (!chs.empty())
        adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(er), esc(chs).c_str());
    adw_expander_row_set_show_enable_switch(ADW_EXPANDER_ROW(er), TRUE);
    adw_expander_row_set_enable_expansion(ADW_EXPANDER_ROW(er), jbool(f, "enabled"));
    gtk_widget_set_name(er, ("muse-op-" + kind).c_str());
    on(er, "notify::enable-expansion", [er, oid, f_enabled = jbool(f, "enabled")] {
        const bool on = adw_expander_row_get_enable_expansion(ADW_EXPANDER_ROW(er));
        if (on != f_enabled)
            dspSet(oid, "IsEnabled", Jv(on));
    });
    auto small = [&](const char *icon, const char *tip, const char *name, bool enabled, std::function<void()> fn) {
        GtkWidget *b = iconButton(icon, tip, {"flat", "circular"});
        gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
        gtk_widget_set_name(b, name);
        gtk_widget_set_sensitive(b, enabled);
        onClick(b, std::move(fn));
        adw_expander_row_add_suffix(ADW_EXPANDER_ROW(er), b);
    };
    // suffixes pack from the right: remove, down, up read up, down, remove
    small("user-trash-symbolic", "Remove", "muse-op-remove", true, [peqSub, oid] { S().call("dspPeqRemoveFilter", J{{"oid", peqSub}, {"filter", oid}}); });
    small("go-down-symbolic", "Move down", "muse-op-down", idx + 1 < total, [peqSub, oid] { S().call("dspPeqMoveFilter", J{{"oid", peqSub}, {"filter", oid}, {"dir", "down"}}); });
    small("go-up-symbolic", "Move up", "muse-op-up", idx > 0, [peqSub, oid] { S().call("dspPeqMoveFilter", J{{"oid", peqSub}, {"filter", oid}, {"dir", "up"}}); });
    // Roon's drag handle (peq_filterlist): a drop moves the operation step by step to where it landed
    if (total > 1) {
        GtkWidget *handle = sui::dragHandle();
        gtk_widget_set_name(handle, "muse-op-drag");
        adw_expander_row_add_prefix(ADW_EXPANDER_ROW(er), handle);
        sui::makeReorderable(er, handle, 200000 + idx, [peqSub, order](int from, int to) {
            from -= 200000;
            to -= 200000;
            if (from < 0 || to < 0 || size_t(from) >= order->size() || size_t(to) >= order->size())
                return;
            for (int k = 0; k < std::abs(to - from); ++k)
                S().call("dspPeqMoveFilter", J{{"oid", peqSub}, {"filter", (*order)[size_t(from)]}, {"dir", to > from ? "down" : "up"}});
        });
    }

    GtkWidget *inner = vbox(sp::m);
    setMargins(inner, sp::m);
    if (GtkWidget *cg = channelsGroup(f, showAll))
        gtk_box_append(GTK_BOX(inner), cg);
    if (kind == "parametricEq") {
        gtk_box_append(GTK_BOX(inner), eqEditor(sub, jmember(f, "spec"), true, sub));
    } else if (kind == "sos") {
        GtkWidget *grp = group("Parameters");
        for (const char *k : {"A1", "A2", "B0", "B1", "B2"}) {
            const std::string key = k;
            const char *low = key == "A1" ? "a1" : key == "A2" ? "a2" : key == "B0" ? "b0" : key == "B1" ? "b1" : "b2";
            const double v = jhas(f, k) ? jnum(f, k) : jnum(f, low);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), spinRow(("muse-sos-" + key).c_str(), key, "", -1000, 1000, 0.001, 4, v, [sub, key](double nv) { dspSet(sub, key.c_str(), Jv(nv)); }));
        }
        gtk_box_append(GTK_BOX(inner), grp);
    } else if (kind == "gain") {
        GtkWidget *grp = group();
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), spinRow("muse-gain", "Volume (dB)", "", -60, 30, 0.1, 1, jnum(f, "gainDb"), [sub](double v) { dspSet(sub, "GainDb", Jv(v)); }));
        gtk_box_append(GTK_BOX(inner), grp);
    } else if (kind == "delay") {
        GtkWidget *grp = group("Delay (ms)");
        JsonArray *rules = jarr(f, "rules");
        for (guint i = 0; i < jlen(rules); ++i) {
            JsonObject *r = jat(rules, i);
            if (jbool(r, "hidden") && !showAll)
                continue;
            const std::string roid = jstr(r, "oid");
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), spinRow(("muse-delay-" + roid).c_str(), channelName(r), "", 0, 1000, 0.01, 2, jnum(r, "delayMs"),
                                                                      [roid](double v) { dspSet(roid, "DelayMs", Jv(v)); }));
        }
        gtk_box_append(GTK_BOX(inner), grp);
    } else if (kind == "remix") {
        remixEditor(inner, f, showAll);
    }
    GtkWidget *holder = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(holder), FALSE);
    gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(holder), FALSE);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(holder), inner);
    adw_expander_row_add_row(ADW_EXPANDER_ROW(er), holder);
    return er;
}

} // namespace

GtkWidget *peqEditor(JsonObject *item)
{
    GtkWidget *box = vbox(sp::l);
    const std::string sub = jstr(item, "subOid");
    bool showAll = false;
    JsonArray *controls = jarr(item, "controls");
    GtkWidget *cg = group();
    for (guint i = 0; i < jlen(controls); ++i) {
        JsonObject *c = jat(controls, i);
        if (jstr(c, "type") != "switch")
            continue;
        if (jstr(c, "prop") == "ShowAllChannels")
            showAll = jbool(c, "value");
        const std::string oid = jstr(c, "oid"), prop = jstr(c, "prop");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(cg), switchRow(("muse-ctl-" + prop).c_str(), jstr(c, "label"), jstr(c, "help"), jbool(c, "value"),
                                                                    [oid, prop](bool on) { dspSet(oid, prop.c_str(), Jv(on)); }));
    }
    if (jlen(controls))
        gtk_box_append(GTK_BOX(box), cg);

    GtkWidget *fg = group("Operations");
    JsonArray *filters = jarr(item, "filters");
    auto order = std::make_shared<std::vector<std::string>>();
    for (guint i = 0; i < jlen(filters); ++i)
        order->push_back(jstr(jat(filters, i), "oid"));
    for (guint i = 0; i < jlen(filters); ++i)
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(fg), operationRow(jat(filters, i), sub, showAll, int(i), int(jlen(filters)), order));
    if (!jlen(filters))
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(fg), "You have no filters. Add filters by tapping below.");
    gtk_box_append(GTK_BOX(box), fg);

    GtkWidget *mb = gtk_menu_button_new();
    gtk_widget_set_name(mb, "muse-add-operation");
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), "list-add-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(content), "Add operation");
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), content);
    addClasses(mb, {"flat"});
    gtk_widget_set_halign(mb, GTK_ALIGN_START);
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *pbox = vbox(sp::xs);
    setMargins(pbox, sp::s);
    gtk_widget_set_size_request(pbox, 240, -1);
    JsonArray *types = jarr(item, "addFilterTypes");
    for (guint i = 0; i < jlen(types); ++i) {
        const std::string type = jstr(jat(types, i), "value");
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(jstr(jat(types, i), "label")));
        gtk_widget_set_name(b, ("muse-addop-" + type).c_str());
        onClick(b, [pop, sub, type] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            S().call("dspPeqAddFilter", J{{"oid", sub}, {"type", type}});
        });
        gtk_box_append(GTK_BOX(pbox), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), pbox);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    gtk_box_append(GTK_BOX(box), mb);
    return box;
}

} // namespace muse
} // namespace loom::gtk
