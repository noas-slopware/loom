// Roon's Continue Listening tile, the first of Recent activity's Played row: what the profile played in another zone, or on a phone in
// Roon ARC, and did not finish. A click goes on with it in the selected zone; the X takes it away.
#include "home_more.h"
#include "../spacing.h"

#include <algorithm>
#include <cmath>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

constexpr int kDial = 80;

struct Ring {
    double progress = 0;
    bool radio = false;   // a station has no end: dots instead of a progress
};

GtkWidget *ring(JsonObject *session)
{
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_add_css_class(da, "continue-ring");
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(da), kDial);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(da), kDial);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), +[](GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer ud) {
        const Ring *r = static_cast<Ring *>(ud);
        const double width = 4, radius = std::min(w, h) / 2.0 - width / 2, round = 2 * G_PI * radius;
        GdkRGBA c;
        gtk_widget_get_color(GTK_WIDGET(area), &c);
        cairo_translate(cr, w / 2.0, h / 2.0);
        cairo_set_line_width(cr, width);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        if (r->radio) {
            const double step = round / std::round(round / 10);
            const double dash[] = {2, step - 2};
            cairo_set_dash(cr, dash, 2, 0);
        } else {
            cairo_set_source_rgba(cr, c.red, c.green, c.blue, c.alpha * 0.22);
            cairo_arc(cr, 0, 0, radius, 0, 2 * G_PI);
            cairo_stroke(cr);
            if (r->progress <= 0)
                return;
        }
        gdk_cairo_set_source_rgba(cr, &c);
        cairo_arc(cr, 0, 0, radius, -G_PI / 2, -G_PI / 2 + 2 * G_PI * (r->radio ? 1 : std::min(1.0, r->progress)));
        cairo_stroke(cr);
    }, new Ring{jnum(session, "progress"), jbool(session, "radio")}, +[](gpointer p) { delete static_cast<Ring *>(p); });
    return da;
}

// One face fills the ring, two stand side by side, three make a triangle; nobody known: the cover.
GtkWidget *faces(JsonObject *session)
{
    GtkWidget *fixed = gtk_fixed_new();
    gtk_widget_set_size_request(fixed, kDial, kDial);
    JsonArray *people = jarr(session, "portraits");
    const int n = std::min(3, int(jlen(people)));
    if (n <= 1) {
        GtkWidget *one = n ? avatar(jstr(jat(people, 0), "name"), jstr(jat(people, 0), "image"), 64)
                           : cover(jstr(session, "image"), 64, CoverShape::Round, "audio-x-generic-symbolic");
        gtk_fixed_put(GTK_FIXED(fixed), one, 8, 8);
        return fixed;
    }
    struct At {
        int x, y;
    };
    static const At two[] = {{3, 21}, {39, 21}}, three[] = {{22, 5}, {6, 34}, {38, 34}};
    const int size = n == 2 ? 34 : 32;
    for (int i = n - 1; i >= 0; --i) {   // the first one on top
        GtkWidget *face = hbox(0);
        gtk_widget_add_css_class(face, "continue-face");
        gtk_box_append(GTK_BOX(face), avatar(jstr(jat(people, guint(i)), "name"), jstr(jat(people, guint(i)), "image"), size));
        const At &at = n == 2 ? two[i] : three[i];
        gtk_fixed_put(GTK_FIXED(fixed), face, at.x, at.y);
    }
    return fixed;
}

GtkWidget *centred(const std::string &text, std::initializer_list<const char *> classes)
{
    GtkWidget *l = label(text, classes, 0.5f);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    return l;
}

// The shelf's row asks its cells for the width that suits its height, and a wrapped label answers with its whole text on one line: alone on
// the shelf the tile would grow to that. In here the label only ever asks for its smallest width and wraps in the width of the tile.
GtkWidget *columnWide(GtkWidget *text)
{
    GtkWidget *box = vbox(0);
    gtk_box_append(GTK_BOX(box), text);
    gtk_widget_set_layout_manager(box, gtk_custom_layout_new(
        +[](GtkWidget *) { return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH; },
        +[](GtkWidget *w, GtkOrientation o, int forSize, int *min, int *nat, int *, int *) {
            const bool across = o == GTK_ORIENTATION_HORIZONTAL;
            if (!across && forSize < 0)   // the row's height comes before its width: the lines the tile's own width needs
                gtk_widget_get_size_request(gtk_widget_get_ancestor(w, GTK_TYPE_OVERLAY), &forSize, nullptr);
            gtk_widget_measure(gtk_widget_get_first_child(w), o, across ? -1 : forSize, min, nat, nullptr, nullptr);
            if (across)
                *nat = *min;
        },
        +[](GtkWidget *w, int width, int height, int baseline) {
            if (GtkWidget *c = gtk_widget_get_first_child(w); gtk_widget_should_layout(c))
                gtk_widget_allocate(c, width, height, baseline, nullptr);
        }));
    return box;
}

GtkWidget *card(JsonObject *session, const std::string &from)
{
    GtkWidget *box = vbox(0);
    gtk_widget_add_css_class(box, "continue-card");
    gtk_widget_set_overflow(box, GTK_OVERFLOW_HIDDEN);
    GtkWidget *head = label("CONTINUE", {"caption-heading"});
    setMargins(head, sp::m, sp::m, sp::xs, sp::m);
    gtk_box_append(GTK_BOX(box), head);
    GtkWidget *dial = gtk_overlay_new();
    gtk_widget_set_halign(dial, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(dial, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(dial, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(dial), ring(session));
    gtk_overlay_add_overlay(GTK_OVERLAY(dial), faces(session));
    gtk_box_append(GTK_BOX(box), dial);
    GtkWidget *foot = vbox(0);
    setMargins(foot, sp::xs, sp::s, sp::s, sp::s);
    gtk_box_append(GTK_BOX(foot), centred(jstr(session, "countText"), {"heading"}));
    if (!from.empty()) {
        GtkWidget *row = hbox(sp::xs);
        gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
        if (jbool(session, "arc")) {
            GtkWidget *phone = gtk_image_new_from_icon_name("phone-symbolic");
            gtk_image_set_pixel_size(GTK_IMAGE(phone), 12);
            gtk_box_append(GTK_BOX(row), phone);
        }
        gtk_box_append(GTK_BOX(row), centred(from, {"caption"}));
        gtk_box_append(GTK_BOX(foot), row);
    }
    gtk_box_append(GTK_BOX(box), foot);
    return box;
}

} // namespace

JsonObject *continueSession()
{
    JsonObject *c = S().arcMode() ? nullptr : S().propObj("continueListening");
    return jbool(c, "supported") && jbool(c, "enabled") ? jobj(c, "session") : nullptr;
}

GtkWidget *continueTile(JsonObject *session, std::function<bool()> asleep)
{
    const std::string zone = jstr(session, "zoneName"), from = zone.empty() ? "" : "from " + zone;
    GtkWidget *tile = gtk_overlay_new();
    gtk_widget_set_name(tile, "continue-tile");
    gtk_widget_add_css_class(tile, "continue-tile");
    gtk_widget_set_valign(tile, GTK_ALIGN_START);
    gtk_widget_set_size_request(tile, 168, -1);
    g_object_set_data(G_OBJECT(tile), "shelf-fit-width", GINT_TO_POINTER(168));

    GtkWidget *body = vboxFocus(0);
    gtk_widget_set_name(body, "continue-play");
    gtk_box_append(GTK_BOX(body), squareBox(card(session, from)));
    GtkWidget *title = label("Continue Listening", {"cell-title"});
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_widget_set_margin_top(title, sp::s);
    gtk_box_append(GTK_BOX(body), title);
    std::string line;
    JsonArray *parts = jarr(session, "line");
    for (guint i = 0; i < jlen(parts); ++i) {
        const std::string text = esc(jstr(jat(parts, i), "text"));   // names are the Core's text: nothing in them is markup
        line += jbool(jat(parts, i), "strong") ? "<b>" + text + "</b>" : text;
    }
    GtkWidget *what = markupLabel(line, {"dim-label"});
    gtk_label_set_wrap(GTK_LABEL(what), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(what), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(what), 2);
    gtk_label_set_ellipsize(GTK_LABEL(what), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(what), 1);
    gtk_widget_set_tooltip_text(what, jstr(session, "text").c_str());
    gtk_widget_set_margin_top(what, sp::text);
    gtk_widget_set_visible(what, !line.empty());
    gtk_box_append(GTK_BOX(body), columnWide(what));
    onActivate(body, [asleep] {
        if (!asleep())
            S().call("continueListeningPlay");
    });
    std::string name = "Continue Listening";
    for (const std::string &part : {jstr(session, "text"), jstr(session, "countText"), from})
        if (!part.empty())
            name += ", " + part;
    setKeyboardStopName(body, name);
    gtk_overlay_set_child(GTK_OVERLAY(tile), body);

    GtkWidget *x = iconButton("window-close-symbolic", "Dismiss", {"circular", "flat"});
    gtk_widget_set_name(x, "continue-dismiss");
    gtk_widget_set_halign(x, GTK_ALIGN_END);
    gtk_widget_set_valign(x, GTK_ALIGN_START);
    setMargins(x, sp::xs);
    onClick(x, [asleep] {
        if (!asleep())
            S().call("continueListeningDismiss");
    });
    gtk_overlay_add_overlay(GTK_OVERLAY(tile), x);
    return tile;
}

} // namespace loom::gtk
