#include "signalpath.h"
#include "spacing.h"

#include "app.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Rgba {
    double r, g, b, a;
};

Rgba hex(unsigned v, double a = 1.0) { return {((v >> 16) & 0xff) / 255.0, ((v >> 8) & 0xff) / 255.0, (v & 0xff) / 255.0, a}; }

bool isDark() { return adw_style_manager_get_dark(adw_style_manager_get_default()); }

// Roon's dot colours (the IPC doc): purple and blue are sparkles with a white core.
Rgba toneColor(const std::string &tone)
{
    if (tone == "purple")
        return hex(0x9D88EE);
    if (tone == "blue")
        return hex(0x5D9CE1);
    if (tone == "green")
        return hex(0x57C6B9);
    if (tone == "yellow")
        return hex(0xE6BB72);
    if (tone == "red")
        return hex(0xE02954);
    return isDark() ? hex(0xFFFFFF, 0.10) : hex(0x2C2C2E, 0.40);
}

// A four point sparkle: concave sides.
void sparkle(cairo_t *cr, double cx, double cy, double R, double pinch, Rgba edge)
{
    const double d = R * pinch;
    cairo_new_path(cr);
    cairo_move_to(cr, cx, cy - R);
    cairo_curve_to(cr, cx + d, cy - d, cx + d, cy - d, cx + R, cy);
    cairo_curve_to(cr, cx + d, cy + d, cx + d, cy + d, cx, cy + R);
    cairo_curve_to(cr, cx - d, cy + d, cx - d, cy + d, cx - R, cy);
    cairo_curve_to(cr, cx - d, cy - d, cx - d, cy - d, cx, cy - R);
    cairo_close_path(cr);
    // solid in the tone colour with a hairline edge, so it holds on a light background too
    cairo_set_source_rgba(cr, edge.r, edge.g, edge.b, 1);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, edge.r * 0.72, edge.g * 0.72, edge.b * 0.72, 0.75);
    cairo_set_line_width(cr, 0.8);
    cairo_stroke(cr);
    // the white core
    cairo_pattern_t *g = cairo_pattern_create_radial(cx, cy, 0, cx, cy, R * 0.42);
    cairo_pattern_add_color_stop_rgba(g, 0.0, 1, 1, 1, 0.95);
    cairo_pattern_add_color_stop_rgba(g, 0.55, 1, 1, 1, 0.7);
    cairo_pattern_add_color_stop_rgba(g, 1.0, 1, 1, 1, 0.0);
    cairo_set_source(cr, g);
    cairo_arc(cr, cx, cy, R * 0.42, 0, 2 * G_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(g);
}

// The light: a lit dot with a soft halo, or Roon's sparkle for Lossless and Enhanced.
void drawTone(cairo_t *cr, double w, double h, const std::string &tone)
{
    const double cx = w / 2, cy = h / 2, half = std::min(w, h) / 2;
    const Rgba c = toneColor(tone);
    if (tone == "purple") {
        sparkle(cr, cx, cy, half, 0.3, c);
    } else if (tone == "blue") {
        sparkle(cr, cx, cy, half, 0.26, c);
    } else {
        const bool lit = tone == "green" || tone == "yellow" || tone == "red";
        if (lit) {
            cairo_arc(cr, cx, cy, half, 0, 2 * G_PI);   // halo
            cairo_set_source_rgba(cr, c.r, c.g, c.b, 0.22);
            cairo_fill(cr);
        }
        cairo_arc(cr, cx, cy, half * (lit ? 0.6 : 0.5), 0, 2 * G_PI);
        cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a);
        cairo_fill(cr);
    }
}

// A drawing area showing one tone; set the tone with toneSet().
GtkWidget *toneArea(int size)
{
    GtkWidget *a = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(a), size);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(a), size);
    gtk_widget_set_valign(a, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(a, GTK_ALIGN_CENTER);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(a), +[](GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer) {
        const char *t = static_cast<const char *>(g_object_get_data(G_OBJECT(area), "tone"));
        drawTone(cr, w, h, t ? t : "off");
    }, nullptr, nullptr);
    // Light and dark change the grey of the off dot.
    g_signal_connect_object(adw_style_manager_get_default(), "notify::dark", G_CALLBACK(gtk_widget_queue_draw), a, G_CONNECT_SWAPPED);
    return a;
}

void toneSet(GtkWidget *area, const std::string &tone)
{
    g_object_set_data_full(G_OBJECT(area), "tone", g_strdup(tone.c_str()), g_free);
    gtk_widget_queue_draw(area);
}

std::string qualityTip(JsonObject *o)
{
    if (jbool(o, "clipping"))
        return "Signal path: Clipping";
    const std::string l = jstr(o, "label");
    return l.empty() ? std::string() : "Signal path: " + l;
}

// --- the connector rail beside the stages -------------------------------------------------------
struct Rail {
    bool first, last;
};

GtkWidget *railArea(bool first, bool last)
{
    GtkWidget *a = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(a), 18);   // as wide as the source stage's ring: the ring starts on the popover's text edge
    gtk_widget_set_vexpand(a, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(a), +[](GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer ud) {
        const auto *r = static_cast<Rail *>(ud);
        GdkRGBA fg;
        gtk_widget_get_color(GTK_WIDGET(area), &fg);
        const double cx = w / 2.0, cy = 23;
        cairo_set_line_width(cr, 2);
        cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.28);
        cairo_move_to(cr, cx, r->first ? cy : 0);
        cairo_line_to(cr, cx, r->last ? cy : h);
        cairo_stroke(cr);
        if (r->first) {
            cairo_arc(cr, cx, cy, 7.5, 0, 2 * G_PI);
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.10);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.45);
            cairo_set_line_width(cr, 1.5);
            cairo_stroke(cr);
        } else {
            cairo_arc(cr, cx, cy, 3.5, 0, 2 * G_PI);
            cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.55);
            cairo_fill(cr);
        }
    }, new Rail{first, last}, +[](gpointer p) { delete static_cast<Rail *>(p); });
    return a;
}

std::set<std::string> g_collapsed;     // endpoint ids folded in a grouped zone
std::set<std::string> g_openStages;    // "<endpoint>/<uid>" whose Learn more is showing

std::string speedText(double v)
{
    char buf[32];
    g_ascii_formatd(buf, sizeof buf, "%.1f", v);
    std::string s = buf;
    if (s.size() > 2 && s.compare(s.size() - 2, 2, ".0") == 0)
        s.resize(s.size() - 2);
    return "Processing speed: " + s + "x";
}

GtkWidget *stageRow(const std::string &epId, JsonObject *st, bool first, bool last)
{
    const std::string key = epId + "/" + jstr(st, "uid");
    GtkWidget *wrap = hbox(sp::xs);
    gtk_box_append(GTK_BOX(wrap), railArea(first, last));
    GtkWidget *col = vbox(0);
    gtk_widget_set_hexpand(col, TRUE);
    GtkWidget *btn = gtk_button_new();
    addClasses(btn, {"flat", "stage-row"});
    gtk_widget_set_name(btn, "sp-stage");
    GtkWidget *row = hbox(sp::m);
    // Roon's leading bubble per stage (st.bubble): the streaming kind of an output, MQA, the last stage's output, or
    // for the source the format in caps
    {
        const std::string b = jstr(st, "bubble");
        static const struct {
            const char *key, *text;
        } kBubbles[] = {{"signal_path_meridian", "MERIDIAN"}, {"signal_path_airplay", "AIRPLAY"}, {"signal_path_devialet", "DEVIALET"}, {"signal_path_sonos", "SONOS"},
                        {"signal_path_kef", "KEF"}, {"signal_path_songcast_direct", "SONGCAST"}, {"signal_path_roonspeakers", "RAAT"}, {"signal_path_mqa", "MQA"}};
        std::string text;
        for (const auto &k : kBubbles)
            if (b == k.key)
                text = k.text;
        GtkWidget *bubble = nullptr;
        if (b == "signal_path_default_output")
            bubble = gtk_image_new_from_icon_name("audio-speakers-symbolic");
        else {
            if (text.empty() && first) {
                const std::string sub = jstr(st, "subtitle");
                text = sub.substr(0, sub.find(' '));
                for (char &c : text)
                    c = char(g_ascii_toupper(c));
            }
            if (!text.empty())
                bubble = label(text, {"caption-heading", "sp-bubble"}, 0.5f);
        }
        if (!bubble)
            bubble = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);   // the bubble's column, empty: every stage's title starts at the same x
        gtk_widget_set_size_request(bubble, 64, -1);
        gtk_widget_set_valign(bubble, GTK_ALIGN_CENTER);
        gtk_widget_set_name(bubble, "sp-bubble");
        gtk_box_append(GTK_BOX(row), bubble);
    }
    GtkWidget *text = vbox(sp::xs);
    gtk_widget_set_hexpand(text, TRUE);
    gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
    GtkWidget *title = label(jstr(st, "title"));
    gtk_widget_add_css_class(title, "stage-title");
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_box_append(GTK_BOX(text), title);
    if (!jstr(st, "subtitle").empty()) {
        GtkWidget *sub = label(jstr(st, "subtitle"), {"dim-label", "caption"});
        gtk_label_set_wrap(GTK_LABEL(sub), TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(sub), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(sub), 1);
        gtk_box_append(GTK_BOX(text), sub);
    }
    gtk_box_append(GTK_BOX(row), text);
    GtkWidget *dot = toneArea(16);
    toneSet(dot, jstr(st, "tone"));
    if (!jstr(st, "label").empty())
        gtk_widget_set_tooltip_text(dot, jstr(st, "label").c_str());
    gtk_box_append(GTK_BOX(row), dot);
    gtk_button_set_child(GTK_BUTTON(btn), row);
    gtk_box_append(GTK_BOX(col), btn);

    GtkWidget *rev = gtk_revealer_new();
    GtkWidget *more = label(jstr(st, "learnMore"), {"caption"});
    gtk_label_set_wrap(GTK_LABEL(more), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(more), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(more), 1);
    gtk_label_set_selectable(GTK_LABEL(more), FALSE);
    setMargins(more, 0, sp::m, sp::m, sp::m);
    gtk_widget_add_css_class(more, "stage-learn");
    gtk_revealer_set_child(GTK_REVEALER(rev), more);
    gtk_revealer_set_reveal_child(GTK_REVEALER(rev), g_openStages.count(key) > 0);
    {   // a stage with nothing to learn stays readable, it just does not react
        const bool more = !jstr(st, "learnMore").empty();
        gtk_widget_set_can_target(btn, more);
        gtk_widget_set_focusable(btn, more);
    }
    onClick(btn, [rev, key] {
        const bool open = !gtk_revealer_get_reveal_child(GTK_REVEALER(rev));
        gtk_revealer_set_reveal_child(GTK_REVEALER(rev), open);
        if (open)
            g_openStages.insert(key);
        else
            g_openStages.erase(key);
    });
    gtk_box_append(GTK_BOX(col), rev);
    gtk_box_append(GTK_BOX(wrap), col);
    return wrap;
}

void fillCard(GtkWidget *root)
{
    clearChildren(root);
    JsonObject *sp = S().propObj("signalPath");
    const std::string lab = jstr(sp, "label");
    GtkWidget *title = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(title), 0);
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_widget_add_css_class(title, "heading");
    if (lab.empty())
        gtk_label_set_text(GTK_LABEL(title), "Signal path");
    else
        gtk_label_set_markup(GTK_LABEL(title), ("Signal path: <span size=\"large\">" + esc(lab) + "</span>").c_str());
    gtk_box_append(GTK_BOX(root), title);
    gtk_box_append(GTK_BOX(root), label("Click on any stage of the path to Learn more.", {"dim-label", "caption"}));

    JsonArray *eps = jarr(sp, "endpoints");
    guint shown = 0;
    for (guint i = 0; i < jlen(eps); ++i)
        if (jbool(jat(eps, i), "available", true))
            ++shown;
    if (!shown)
        gtk_box_append(GTK_BOX(root), label("Nothing is playing.", {"dim-label"}));
    for (guint i = 0; i < jlen(eps); ++i) {
        JsonObject *ep = jat(eps, i);
        if (!jbool(ep, "available", true))
            continue;
        const std::string id = jstr(ep, "id");
        const bool fold = shown > 1;
        const bool open = !fold || g_collapsed.count(id) == 0;
        GtkWidget *block = vbox(sp::xs);
        gtk_widget_set_margin_top(block, sp::s);
        GtkWidget *head = hbox(sp::s);
        GtkWidget *name = label(jstr(ep, "name").empty() ? "Unnamed" : jstr(ep, "name"), fold ? std::initializer_list<const char *>{"heading"} : std::initializer_list<const char *>{"dim-label", "caption-heading"});
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name), 1);
        gtk_widget_set_hexpand(name, TRUE);
        GtkWidget *dot = toneArea(16);
        toneSet(dot, jstr(ep, "tone"));
        const std::string tip = qualityTip(ep);
        if (!tip.empty())
            gtk_widget_set_tooltip_text(dot, tip.c_str());
        GtkWidget *rev = gtk_revealer_new();
        GtkWidget *stages = vbox(0);
        if (fold) {
            GtkWidget *toggle = gtk_button_new();
            addClasses(toggle, {"flat", "ep-head"});
            gtk_widget_set_name(toggle, "sp-endpoint");
            gtk_widget_set_hexpand(toggle, TRUE);
            GtkWidget *tb = hbox(sp::s);
            GtkWidget *arrow = gtk_image_new_from_icon_name(open ? "pan-down-symbolic" : "pan-end-symbolic");
            gtk_box_append(GTK_BOX(tb), arrow);
            gtk_box_append(GTK_BOX(tb), name);
            gtk_box_append(GTK_BOX(tb), dot);
            gtk_button_set_child(GTK_BUTTON(toggle), tb);
            onClick(toggle, [rev, arrow, id] {
                const bool nowOpen = !gtk_revealer_get_reveal_child(GTK_REVEALER(rev));
                gtk_revealer_set_reveal_child(GTK_REVEALER(rev), nowOpen);
                gtk_image_set_from_icon_name(GTK_IMAGE(arrow), nowOpen ? "pan-down-symbolic" : "pan-end-symbolic");
                if (nowOpen)
                    g_collapsed.erase(id);
                else
                    g_collapsed.insert(id);
            });
            gtk_box_append(GTK_BOX(head), toggle);
        } else {
            gtk_box_append(GTK_BOX(head), name);
            gtk_box_append(GTK_BOX(head), dot);
        }
        if (jbool(ep, "clipping")) {
            GtkWidget *clip = label("Clipping", {"error", "caption-heading"});
            gtk_box_append(GTK_BOX(head), clip);
        }
        gtk_box_append(GTK_BOX(block), head);
        const double speed = jnum(ep, "processingSpeed", 0);
        if (speed > 0 && speed < 100)
            gtk_box_append(GTK_BOX(block), label(speedText(speed), {"dim-label", "caption"}));
        JsonArray *sts = jarr(ep, "stages");
        for (guint k = 0; k < jlen(sts); ++k)
            gtk_box_append(GTK_BOX(stages), stageRow(id, jat(sts, k), k == 0, k + 1 == jlen(sts)));
        gtk_revealer_set_child(GTK_REVEALER(rev), stages);
        gtk_revealer_set_reveal_child(GTK_REVEALER(rev), open);
        gtk_box_append(GTK_BOX(block), rev);
        // NP-99: popups.broo:4072 "View product manual" (the endpoint's own manual, and the bridge's when it has one)
        for (const char *key : {"productManualUrl", "bridgeManualUrl"}) {
            const std::string url = jstr(ep, key);
            if (url.empty())
                continue;
            GtkWidget *man = gtk_button_new_with_label("View product manual");
            addClasses(man, {"flat", "accent"});
            gtk_widget_set_halign(man, GTK_ALIGN_START);
            gtk_widget_set_name(man, (std::string("sp-manual-") + key).c_str());
            onClick(man, [url] { app().openUri(url); });
            gtk_box_append(GTK_BOX(block), man);
        }
        gtk_box_append(GTK_BOX(root), block);
    }
}

GtkWidget *g_lastPop = nullptr;

} // namespace

GtkWidget *lastSignalPopover() { return g_lastPop; }

GtkWidget *signalPathCard(bool inScroller)
{
    GtkWidget *root = vbox(sp::xs);
    gtk_widget_set_name(root, "sp-card");
    S().watch(root, "signalPath", [root] { fillCard(root); });
    if (!inScroller)
        return root;
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(sw), TRUE);
    const int winH = app().win ? gtk_widget_get_height(GTK_WIDGET(app().win)) : 800;
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), std::max(240, int(winH * 0.7)));
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), root);
    return sw;
}

void openSignalPath(GtkWidget *anchor)
{
    JsonObject *sp = S().propObj("signalPath");
    if (!jbool(sp, "clickable"))
        return;
    const int winW = app().win ? gtk_widget_get_width(GTK_WIDGET(app().win)) : 1000;
    if (winW < 560) {
        // Narrow windows: a bottom sheet.
        AdwDialog *dlg = adw_dialog_new();
        adw_dialog_set_title(dlg, "Signal path");
        GtkWidget *tv = adw_toolbar_view_new();
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
        GtkWidget *sw = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
        GtkWidget *card = signalPathCard(false);
        setMargins(card, 0, sp::l, sp::l, sp::l);
        gtk_widget_set_valign(card, GTK_ALIGN_START);   // the stages keep their own height in a tall sheet
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), card);
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
        adw_dialog_set_child(dlg, tv);
        adw_dialog_set_content_height(dlg, 520);
        app().present(dlg);
        return;
    }
    GtkWidget *pop = gtk_popover_new();
    gtk_widget_add_css_class(pop, "signal-path");
    gtk_widget_set_parent(pop, anchor);
    gtk_popover_set_position(GTK_POPOVER(pop), GTK_POS_TOP);
    GtkWidget *card = signalPathCard(true);
    setMargins(card, sp::m);
    gtk_widget_set_size_request(card, 340, -1);
    gtk_popover_set_child(GTK_POPOVER(pop), card);
    on(pop, "closed", [pop] {
        g_idle_add_once(+[](gpointer p) {
            auto *w = GTK_WIDGET(p);
            if (gtk_widget_get_parent(w))
                gtk_widget_unparent(w);
            g_object_unref(w);
        }, g_object_ref(pop));
    });
    if (!app().shot.out.empty())
        gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);   // headless screenshots have no seat to grab
    g_lastPop = pop;
    g_object_add_weak_pointer(G_OBJECT(pop), reinterpret_cast<gpointer *>(&g_lastPop));
    gtk_popover_popup(GTK_POPOVER(pop));
}

GtkWidget *signalDot(bool withLabel)
{
    GtkWidget *btn = gtk_button_new();
    addClasses(btn, withLabel ? std::initializer_list<const char *>{"signal-dot-button", "signal-pill"}
                              : std::initializer_list<const char *>{"flat", "circular", "signal-dot-button"});
    gtk_widget_set_name(btn, "signal-dot");
    gtk_widget_set_valign(btn, GTK_ALIGN_CENTER);
    GtkWidget *area = toneArea(withLabel ? 16 : 18);
    GtkWidget *name = nullptr;
    if (withLabel) {
        // the light with its words ("Lossless", "High quality", "Clipping") as one integrated control
        GtkWidget *row = hbox(sp::s);
        name = gtk_label_new(nullptr);
        gtk_widget_add_css_class(name, "signal-pill-label");
        gtk_label_set_ellipsize(GTK_LABEL(name), PANGO_ELLIPSIZE_END);
        gtk_box_append(GTK_BOX(row), area);
        gtk_box_append(GTK_BOX(row), name);
        gtk_button_set_child(GTK_BUTTON(btn), row);
    } else {
        gtk_button_set_child(GTK_BUTTON(btn), area);
    }
    // The click does nothing when the dot is not clickable (off: no tooltip, no pointer, no focus).
    onClick(btn, [btn] { openSignalPath(btn); });
    S().watch(btn, "signalPath", [btn, area, name] {
        JsonObject *sp = S().propObj("signalPath");
        const std::string tone = sp ? jstr(sp, "tone") : "off";
        toneSet(area, tone.empty() ? "off" : tone);
        if (name) {
            const std::string words = jbool(sp, "clipping") ? "Clipping" : jstr(sp, "label");
            gtk_label_set_text(GTK_LABEL(name), words.c_str());
            gtk_widget_set_visible(name, !words.empty());
            if (words.empty())
                gtk_widget_add_css_class(btn, "bare");
            else
                gtk_widget_remove_css_class(btn, "bare");
        }
        const bool clickable = jbool(sp, "clickable");
        const std::string tip = jstr(sp, "tooltip");
        gtk_widget_set_tooltip_text(btn, tip.empty() ? nullptr : tip.c_str());
        gtk_widget_set_can_focus(btn, clickable);
        gtk_widget_set_focus_on_click(btn, clickable);
        if (clickable)
            gtk_widget_remove_css_class(btn, "static");
        else
            gtk_widget_add_css_class(btn, "static");
        gtk_widget_set_can_target(btn, clickable || !tip.empty());
    });
    return btn;
}

} // namespace loom::gtk
