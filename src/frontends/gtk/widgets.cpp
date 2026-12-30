#include "widgets.h"
#include "spacing.h"
#include "selection.h"

#include "menus.h"
#include "pages/settings.h"

#include <algorithm>
#include <set>
#include <cmath>
#include <regex>

// A GtkBox that Tab can stop on. GtkBox's own focus vfunc only moves between its children and never takes the focus itself, so a
// focusable box (a cell, a tile) was reachable by click but skipped by Tab.
struct LoomFocusBox {
    GtkBox parent;
};
struct LoomFocusBoxClass {
    GtkBoxClass parent_class;
};
G_DEFINE_TYPE(LoomFocusBox, loom_focus_box, GTK_TYPE_BOX)
static gboolean loom_focus_box_focus(GtkWidget *w, GtkDirectionType dir)
{
    if (gtk_widget_get_focusable(w) && !gtk_widget_is_focus(w) && !gtk_widget_get_focus_child(w) && gtk_widget_get_mapped(w)) {
        gtk_widget_grab_focus(w);
        return TRUE;
    }
    return GTK_WIDGET_CLASS(loom_focus_box_parent_class)->focus(w, dir);
}
static void loom_focus_box_class_init(LoomFocusBoxClass *k) { GTK_WIDGET_CLASS(k)->focus = loom_focus_box_focus; }
static void loom_focus_box_init(LoomFocusBox *) {}

// A widget that is as tall as it is wide (GtkAspectFrame only fits its child into the space it is given; it does not ask for the
// height a width needs), so a cover fills its column and stays square.
struct LoomSquare {
    GtkWidget parent;
    GtkWidget *child;
    int lastWidth;
    guint idle;
    bool text;   // squareBox: the child has text, which may need more height than the width gives
};
struct LoomSquareClass {
    GtkWidgetClass parent_class;
};
G_DEFINE_TYPE(LoomSquare, loom_square, GTK_TYPE_WIDGET)
static void loom_square_measure(GtkWidget *w, GtkOrientation o, int forSize, int *min, int *nat, int *minBase, int *natBase)
{
    auto *self = reinterpret_cast<LoomSquare *>(w);
    *minBase = *natBase = -1;
    *min = *nat = 0;
    if (!self->child)
        return;
    if (o == GTK_ORIENTATION_HORIZONTAL) {
        if (ADW_IS_AVATAR(self->child)) {   // a round photo takes the width of its cell like a cover: the size it was made with is only its natural width
            *nat = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(self->child), "square-nat"));
            return;
        }
        gtk_widget_measure(self->child, o, -1, min, nat, nullptr, nullptr);
        if (self->text)
            *nat = *min;   // a long line ends with an ellipsis instead of widening the square
        return;
    }
    // A parent that measures its height before it knows the width (a shelf's row) passes -1: the width it has now is the best answer
    // (a photo not yet allocated: the size it was made with, which is what it can draw).
    int w_ = forSize > 0 ? forSize : gtk_widget_get_width(w);
    if (w_ <= 0 && ADW_IS_AVATAR(self->child))
        w_ = adw_avatar_get_size(ADW_AVATAR(self->child));
    *min = *nat = std::max(0, w_);
    if (self->text) {
        int need = 0;
        gtk_widget_measure(self->child, o, -1, &need, nullptr, nullptr, nullptr);
        *min = *nat = std::max(*min, need);
    }
}
static void loom_square_allocate(GtkWidget *w, int width, int height, int baseline)
{
    auto *self = reinterpret_cast<LoomSquare *>(w);
    if (self->child && ADW_IS_AVATAR(self->child)) {
        // An AdwAvatar draws exactly its size and cannot be given less. Until the idle below has set that size to the width given here,
        // the circle keeps the size it has, centred in the square.
        const int sz = adw_avatar_get_size(ADW_AVATAR(self->child));
        if (sz == width && sz == height) {
            gtk_widget_allocate(self->child, width, height, baseline, nullptr);
        } else {
            graphene_point_t at = GRAPHENE_POINT_INIT((width - sz) / 2.f, (height - sz) / 2.f);
            gtk_widget_allocate(self->child, sz, sz, -1, gsk_transform_translate(nullptr, &at));
        }
    } else if (self->child) {
        gtk_widget_allocate(self->child, width, height, baseline, nullptr);
    }
    const bool photo = self->child && ADW_IS_AVATAR(self->child) && adw_avatar_get_size(ADW_AVATAR(self->child)) != width;
    if ((height != width || photo) && width != self->lastWidth && !self->idle) {   // the height asked for was computed from an older width: ask again, once the allocation is over
        self->lastWidth = width;
        self->idle = g_idle_add_full(G_PRIORITY_HIGH_IDLE, +[](gpointer d) -> gboolean {
            auto *sq = static_cast<LoomSquare *>(d);
            sq->idle = 0;
            const int now = gtk_widget_get_width(GTK_WIDGET(sq));
            if (sq->child && ADW_IS_AVATAR(sq->child) && now > 0 && adw_avatar_get_size(ADW_AVATAR(sq->child)) != now)
                adw_avatar_set_size(ADW_AVATAR(sq->child), now);   // the circle follows the width it was given
            gtk_widget_queue_resize(GTK_WIDGET(sq));
            return G_SOURCE_REMOVE;
        }, self, nullptr);
    }
}
static void loom_square_dispose(GObject *o)
{
    auto *self = reinterpret_cast<LoomSquare *>(o);
    if (self->idle) {
        g_source_remove(self->idle);
        self->idle = 0;
    }
    if (self->child) {
        gtk_widget_unparent(self->child);
        self->child = nullptr;
    }
    G_OBJECT_CLASS(loom_square_parent_class)->dispose(o);
}
static void loom_square_class_init(LoomSquareClass *k)
{
    GTK_WIDGET_CLASS(k)->measure = loom_square_measure;
    GTK_WIDGET_CLASS(k)->size_allocate = loom_square_allocate;
    G_OBJECT_CLASS(k)->dispose = loom_square_dispose;
}
static void loom_square_init(LoomSquare *) {}
static GtkWidget *loomSquareNew(GtkWidget *child)
{
    auto *sq = reinterpret_cast<LoomSquare *>(g_object_new(loom_square_get_type(), nullptr));
    sq->child = child;
    gtk_widget_set_parent(child, GTK_WIDGET(sq));
    return GTK_WIDGET(sq);
}

// A GtkGridView keeps a widget for max-columns x 30 rows of items around what is on screen (GtkGridView's
// GTK_GRID_VIEW_MAX_VISIBLE_ROWS), whatever number of columns the width actually holds. A grid that allows up to 14
// columns but shows 6 built and bound 449 cells when it opened and rebound up to 130 cells in one frame while scrolling.
// This holds the scrolled window of a grid view and, before allocating it, sets the grid's max-columns to the number of
// columns its width can hold: GtkGridView fits (width + spacing) / (cell min + spacing) columns, never more than
// width / cell min, so that bound leaves the layout as it was and only drops the widgets for columns that never show.
struct LoomGridFit {
    GtkWidget parent;
    GtkWidget *child;      // the GtkScrolledWindow
    GtkGridView *grid;     // its child
    guint cap;             // the most columns the grid may have (its max-columns when it was wrapped)
};
struct LoomGridFitClass {
    GtkWidgetClass parent_class;
};
G_DEFINE_TYPE(LoomGridFit, loom_grid_fit, GTK_TYPE_WIDGET)
static void loom_grid_fit_measure(GtkWidget *w, GtkOrientation o, int forSize, int *min, int *nat, int *minBase, int *natBase)
{
    auto *self = reinterpret_cast<LoomGridFit *>(w);
    *min = *nat = 0;
    *minBase = *natBase = -1;
    if (self->child)
        gtk_widget_measure(self->child, o, forSize, min, nat, minBase, natBase);
}
static void loom_grid_fit_allocate(GtkWidget *w, int width, int height, int baseline)
{
    auto *self = reinterpret_cast<LoomGridFit *>(w);
    if (!self->child)
        return;
    // The narrowest a cell can be: one cell's minimum width (GtkGridView's column minimum is the largest of them, so this
    // can only overestimate the columns). No cell yet: the grid keeps what it has until its items come.
    GtkWidget *cell = self->grid ? gtk_widget_get_first_child(GTK_WIDGET(self->grid)) : nullptr;
    while (cell && !gtk_widget_get_visible(cell))
        cell = gtk_widget_get_next_sibling(cell);
    if (cell && width > 0) {
        int cmin = 0;
        gtk_widget_measure(cell, GTK_ORIENTATION_HORIZONTAL, -1, &cmin, nullptr, nullptr, nullptr);
        if (cmin > 0) {
            const guint fit = std::clamp(guint(width / cmin), std::max(1u, gtk_grid_view_get_min_columns(self->grid)), self->cap);
            if (fit != gtk_grid_view_get_max_columns(self->grid))
                gtk_grid_view_set_max_columns(self->grid, fit);
        }
    }
    gtk_widget_allocate(self->child, width, height, baseline, nullptr);
}
static void loom_grid_fit_dispose(GObject *o)
{
    auto *self = reinterpret_cast<LoomGridFit *>(o);
    if (self->child) {
        gtk_widget_unparent(self->child);
        self->child = nullptr;
        self->grid = nullptr;
    }
    G_OBJECT_CLASS(loom_grid_fit_parent_class)->dispose(o);
}
static void loom_grid_fit_class_init(LoomGridFitClass *k)
{
    GTK_WIDGET_CLASS(k)->measure = loom_grid_fit_measure;
    GTK_WIDGET_CLASS(k)->size_allocate = loom_grid_fit_allocate;
    G_OBJECT_CLASS(k)->dispose = loom_grid_fit_dispose;
}
static void loom_grid_fit_init(LoomGridFit *) {}

namespace loom::gtk {

// ============================================================================================
// signals
// ============================================================================================
namespace {
struct Fn {
    std::function<void()> f;
};
void fnThunk(gpointer data)
{
    auto *d = static_cast<Fn *>(data);
    if (d->f) {
        auto f = d->f;   // the handler may destroy the widget (and this closure) while running
        f();
    }
}
void fnFree(gpointer data, GClosure *) { delete static_cast<Fn *>(data); }
} // namespace

gulong on(gpointer object, const char *signal, std::function<void()> fn)
{
    return g_signal_connect_data(object, signal, G_CALLBACK(fnThunk), new Fn{std::move(fn)}, fnFree, G_CONNECT_SWAPPED);
}

void onDestroy(GtkWidget *w, std::function<void()> fn)
{
    g_object_weak_ref(G_OBJECT(w), +[](gpointer data, GObject *) {
        auto *d = static_cast<Fn *>(data);
        if (d->f)
            d->f();
        delete d;
    }, new Fn{std::move(fn)});
}

static void unparentIfAttached(GtkWidget *w)
{
    if (gtk_widget_get_parent(w))
        gtk_widget_unparent(w);
}

void attachOnce(GtkWidget *pop, GtkWidget *anchor)
{
    gtk_widget_set_parent(pop, anchor);
    // Not from inside "closed": what was clicked in it is still running. The idle holds its own reference.
    g_signal_connect(pop, "closed", G_CALLBACK(+[](GtkPopover *p, gpointer) {
        g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, +[](gpointer w) -> gboolean {
            unparentIfAttached(GTK_WIDGET(w));
            return G_SOURCE_REMOVE;
        }, g_object_ref(p), g_object_unref);
    }), nullptr);
    g_signal_connect_object(anchor, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer w) { unparentIfAttached(GTK_WIDGET(w)); }), pop, GConnectFlags(0));
}

void onActivate(GtkWidget *w, std::function<void()> fn)
{
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    auto *shared = new std::function<void()>(std::move(fn));
    g_object_set_data_full(G_OBJECT(w), "activate-fn", shared, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    g_signal_connect(click, "released", cb(+[](GtkGestureClick *, int, double, double, gpointer ud) { (*static_cast<std::function<void()> *>(ud))(); }), shared);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(click));
    gtk_widget_set_cursor_from_name(w, "pointer");
    // Keyboard: a Tab stop that Enter and Space press (a ring shows for the keyboard only, style.cpp).
    if (!g_object_get_data(G_OBJECT(w), "kb-proxy")) {
        gtk_widget_set_focusable(w, TRUE);
        gtk_widget_add_css_class(w, "kb-activatable");
    }
    GtkEventController *keys = gtk_event_controller_key_new();
    g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint keyval, guint, GdkModifierType state, gpointer ud) -> gboolean {
        if ((state & (GDK_CONTROL_MASK | GDK_ALT_MASK)) || (keyval != GDK_KEY_Return && keyval != GDK_KEY_KP_Enter && keyval != GDK_KEY_space))
            return FALSE;
        (*static_cast<std::function<void()> *>(ud))();
        return TRUE;
    }), shared);
    gtk_widget_add_controller(w, keys);
}

void addKeyboardStop(GtkWidget *overlay, GtkWidget *target)
{
    // A transparent flat button over the widget: Tab stops on it, Enter and Space press it, and it runs what onActivate(target) runs.
    // The target itself stays as it is (callers look it up by its data), and the pointer goes through to its own click gesture.
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"flat", "kb-proxy"});
    gtk_widget_set_hexpand(b, TRUE);
    gtk_widget_set_vexpand(b, TRUE);
    gtk_widget_set_can_target(b, FALSE);
    gtk_widget_set_focusable(target, FALSE);   // the proxy is the stop; the target is not a second one
    g_object_set_data(G_OBJECT(target), "kb-proxy", GINT_TO_POINTER(1));
    on(b, "clicked", [target] {
        if (auto *fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(target), "activate-fn")))
            (*fn)();
    });
    g_object_set_data(G_OBJECT(target), "kb-proxy-button", b);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), b);
}

void setKeyboardStopName(GtkWidget *target, const std::string &name)
{
    if (auto *b = static_cast<GtkWidget *>(g_object_get_data(G_OBJECT(target), "kb-proxy-button")))
        gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, name.c_str(), -1);
}

void onContextMenu(GtkWidget *w, std::function<void(double, double)> fn)
{
    using Fn2 = std::function<void(double, double)>;
    auto *shared = new Fn2(std::move(fn));
    g_object_set_data_full(G_OBJECT(w), "ctx-menu-fn", shared, +[](gpointer p) { delete static_cast<Fn2 *>(p); });
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_SECONDARY);
    g_signal_connect(click, "pressed", cb(+[](GtkGestureClick *g, int, double x, double y, gpointer ud) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
        (*static_cast<Fn2 *>(ud))(x, y);
    }), shared);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(click));
    GtkGesture *press = gtk_gesture_long_press_new();
    gtk_gesture_single_set_touch_only(GTK_GESTURE_SINGLE(press), TRUE);
    g_signal_connect(press, "pressed", cb(+[](GtkGestureLongPress *g, double x, double y, gpointer ud) {
        gtk_gesture_set_state(GTK_GESTURE(g), GTK_EVENT_SEQUENCE_CLAIMED);
        (*static_cast<Fn2 *>(ud))(x, y);
    }), shared);
    gtk_widget_add_controller(w, GTK_EVENT_CONTROLLER(press));
}

// ============================================================================================
// helpers
// ============================================================================================
void addClasses(GtkWidget *w, std::initializer_list<const char *> classes)
{
    for (const char *c : classes)
        if (c && *c)
            gtk_widget_add_css_class(w, c);
}

GtkWidget *label(const std::string &text, std::initializer_list<const char *> classes, float xalign)
{
    GtkWidget *l = gtk_label_new(text.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    addClasses(l, classes);
    return l;
}

GtkWidget *markupLabel(const std::string &markup, std::initializer_list<const char *> classes, float xalign)
{
    GtkWidget *l = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(l), markup.c_str());
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    addClasses(l, classes);
    return l;
}

GtkWidget *hbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_HORIZONTAL, spacing); }
GtkWidget *vbox(int spacing) { return gtk_box_new(GTK_ORIENTATION_VERTICAL, spacing); }
GtkWidget *hboxFocus(int spacing) { return GTK_WIDGET(g_object_new(loom_focus_box_get_type(), "orientation", GTK_ORIENTATION_HORIZONTAL, "spacing", spacing, nullptr)); }
GtkWidget *vboxFocus(int spacing) { return GTK_WIDGET(g_object_new(loom_focus_box_get_type(), "orientation", GTK_ORIENTATION_VERTICAL, "spacing", spacing, nullptr)); }
GtkWidget *focusWrap(GtkWidget *child)
{
    GtkWidget *b = vboxFocus(0);
    gtk_widget_set_halign(b, gtk_widget_get_halign(child));
    gtk_widget_set_valign(b, gtk_widget_get_valign(child));
    gtk_box_append(GTK_BOX(b), child);
    return b;
}

GtkWidget *spacer()
{
    GtkWidget *s = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(s, TRUE);
    return s;
}

void groupSuffix(GtkWidget *group, GtkWidget *suffix)
{
    gtk_widget_set_margin_start(suffix, sp::l);
    adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(group), suffix);
}

void clearChildren(GtkWidget *c)
{
    if (!c)
        return;
    if (GtkRoot *root = gtk_widget_get_root(c)) {
        if (GtkWidget *focus = gtk_root_get_focus(root); focus && (focus == c || gtk_widget_is_ancestor(focus, c)))
            gtk_root_set_focus(root, nullptr);
    }
    if (GTK_IS_LIST_BOX(c)) {
        gtk_list_box_remove_all(GTK_LIST_BOX(c));
        return;
    }
    if (GTK_IS_FLOW_BOX(c)) {
        gtk_flow_box_remove_all(GTK_FLOW_BOX(c));
        return;
    }
    if (ADW_IS_WRAP_BOX(c)) {
        adw_wrap_box_remove_all(ADW_WRAP_BOX(c));
        return;
    }
    while (GtkWidget *child = gtk_widget_get_first_child(c)) {
        if (GTK_IS_BOX(c))
            gtk_box_remove(GTK_BOX(c), child);
        else
            gtk_widget_unparent(child);
    }
}

void flowAppend(GtkWidget *fb, GtkWidget *child)
{
    gtk_flow_box_append(GTK_FLOW_BOX(fb), child);
    if (GtkWidget *wrapper = gtk_widget_get_parent(child))
        gtk_widget_set_focusable(wrapper, FALSE);
}

bool windowCollapsed() { return app().split && adw_overlay_split_view_get_collapsed(app().split); }

namespace {
struct SheetState {
    AdwDialog *dialog = nullptr;
    GtkWidget *child = nullptr;
    std::string title;
};
} // namespace

void dialogFitHeight(AdwDialog *dialog)
{
    GtkWidget *child = adw_dialog_get_child(dialog);
    if (!child)
        return;
    int width = gtk_widget_get_width(child);
    if (width <= 0)   // just presented
        width = std::min(adw_dialog_get_content_width(dialog), gtk_widget_get_width(GTK_WIDGET(app().win)));
    if (width <= 0)
        return;
    int need = 0;
    gtk_widget_measure(child, GTK_ORIENTATION_VERTICAL, width, nullptr, &need, nullptr, nullptr);
    adw_dialog_set_content_height(dialog, need);
}

void adaptivePopover(GtkWidget *pop, const std::string &title)
{
    if (!app().shot.out.empty())
        gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);   // a headless screenshot has no seat to grab (GDK criticals otherwise)
    auto *st = new SheetState{nullptr, nullptr, title};
    g_object_set_data_full(G_OBJECT(pop), "sheet-state", st, +[](gpointer p) { delete static_cast<SheetState *>(p); });
    // After the owner's own "show" handler (which fills the content).
    g_signal_connect_after(pop, "show", cb(+[](GtkWidget *popover, gpointer) {
        auto *s = static_cast<SheetState *>(g_object_get_data(G_OBJECT(popover), "sheet-state"));
        if (!s || s->dialog || !windowCollapsed())
            return;
        GtkWidget *child = gtk_popover_get_child(GTK_POPOVER(popover));
        if (!child)
            return;
        s->child = GTK_WIDGET(g_object_ref(child));
        GtkWidget *stub = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);   // a popover with no content cannot be presented
        gtk_widget_set_size_request(stub, 1, 1);
        gtk_popover_set_child(GTK_POPOVER(popover), stub);
        // The popover stays "shown" but invisible, so the content's gtk_popover_popdown() still reaches us.
        gtk_popover_set_autohide(GTK_POPOVER(popover), FALSE);
        gtk_widget_set_opacity(popover, 0);
        gtk_widget_set_can_target(popover, FALSE);
        AdwDialog *d = adw_dialog_new();
        adw_dialog_set_title(d, s->title.c_str());
        GtkWidget *tv = adw_toolbar_view_new();
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
        GtkWidget *sw = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
        gtk_widget_set_size_request(s->child, -1, -1);
        gtk_widget_set_hexpand(s->child, TRUE);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), s->child);
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
        adw_dialog_set_child(d, tv);
        adw_dialog_set_follows_content_size(d, TRUE);
        s->dialog = d;
        g_object_ref(popover);
        g_signal_connect(d, "closed", cb(+[](AdwDialog *, gpointer ud) {
            auto *pop = GTK_WIDGET(ud);
            auto *s = static_cast<SheetState *>(g_object_get_data(G_OBJECT(pop), "sheet-state"));
            if (s && s->child) {
                // The sheet's own scroller holds it (through a viewport). Start above the content: a menu's content is a scroller itself,
                // and the ancestor of a widget includes the widget, which would empty the menu instead of taking it out of the sheet.
                if (GtkWidget *up = gtk_widget_get_parent(s->child))
                    if (GtkWidget *sheet = gtk_widget_get_ancestor(up, GTK_TYPE_SCROLLED_WINDOW))
                        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sheet), nullptr);
                gtk_popover_set_child(GTK_POPOVER(pop), s->child);
                g_object_unref(s->child);
                s->child = nullptr;
            }
            if (s)
                s->dialog = nullptr;
            gtk_widget_set_opacity(pop, 1);
            gtk_widget_set_can_target(pop, TRUE);
            gtk_popover_set_autohide(GTK_POPOVER(pop), TRUE);
            gtk_popover_popdown(GTK_POPOVER(pop));
            g_object_unref(pop);
        }), popover);
        app().present(d);
    }), nullptr);
    // The content asked its popover to close: close the dialog.
    g_signal_connect(pop, "closed", cb(+[](GtkPopover *popover, gpointer) {
        auto *s = static_cast<SheetState *>(g_object_get_data(G_OBJECT(popover), "sheet-state"));
        if (s && s->dialog)
            adw_dialog_close(s->dialog);
    }), nullptr);
}

void onCollapsedChanged(GtkWidget *owner, std::function<void()> fn)
{
    if (!app().split)
        return;
    gulong id = g_signal_connect_data(app().split, "notify::collapsed", cb(+[](GObject *, GParamSpec *, gpointer ud) { (*static_cast<std::function<void()> *>(ud))(); }),
                                      new std::function<void()>(std::move(fn)), +[](gpointer p, GClosure *) { delete static_cast<std::function<void()> *>(p); }, GConnectFlags(0));
    g_object_set_data(G_OBJECT(owner), "collapse-id", GSIZE_TO_POINTER(id));
    g_signal_connect(owner, "destroy", cb(+[](GtkWidget *w, gpointer) {
        if (gulong i = GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(w), "collapse-id")))
            g_signal_handler_disconnect(app().split, i);
    }), nullptr);
}

GtkWidget *headerButton(const char *icon, const char *labelText, const char *tooltip, bool toggle)
{
    GtkWidget *b = toggle ? gtk_toggle_button_new() : gtk_button_new();
    GtkWidget *content = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(content), icon);
    gtk_button_set_child(GTK_BUTTON(b), content);
    setKeyTip(b, tooltip);
    const std::string text = labelText;
    auto sync = [content, text] { adw_button_content_set_label(ADW_BUTTON_CONTENT(content), windowCollapsed() ? "" : text.c_str()); };
    sync();
    onCollapsedChanged(b, sync);
    return b;
}

GtkWidget *iconButton(const char *icon, const char *tooltip, std::initializer_list<const char *> classes)
{
    GtkWidget *b = gtk_button_new_from_icon_name(icon);
    if (tooltip)
        setKeyTip(b, tooltip);
    addClasses(b, classes);
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    return b;
}

void setMargins(GtkWidget *w, int top, int end, int bottom, int start)
{
    gtk_widget_set_margin_top(w, top);
    gtk_widget_set_margin_end(w, end);
    gtk_widget_set_margin_bottom(w, bottom);
    gtk_widget_set_margin_start(w, start);
}
void setMargins(GtkWidget *w, int all) { setMargins(w, all, all, all, all); }

void gutterMargins(GtkWidget *w, int top, int bottom)
{
    auto apply = [w, top, bottom] {
        const int side = windowCollapsed() ? sp::gutterNarrow : sp::gutter;
        // a block at the page's top asks for the gutter there too: on a phone that is the phone's gutter (12), as at the sides
        setMargins(w, top == sp::gutter ? side : top, side, bottom == sp::gutter ? side : bottom, side);
    };
    apply();
    onCollapsedChanged(w, apply);
}

// ============================================================================================
// covers & people
// ============================================================================================
GtkWidget *cover(const std::string &key, int size, CoverShape shape, const char *placeholderIcon, const char *sizeClass)
{
    GtkWidget *ov = gtk_overlay_new();
    gtk_widget_add_css_class(ov, "cover");
    if (shape == CoverShape::Round)
        gtk_widget_add_css_class(ov, "round");
    if (sizeClass)
        gtk_widget_add_css_class(ov, sizeClass);
    else if (size > 0 && size <= 56)
        gtk_widget_add_css_class(ov, "small");
    else if (size >= 240)
        gtk_widget_add_css_class(ov, "large");
    gtk_widget_set_overflow(ov, GTK_OVERFLOW_HIDDEN);
    if (size > 0) {
        gtk_widget_set_size_request(ov, size, size);
        gtk_widget_set_halign(ov, GTK_ALIGN_START);
        gtk_widget_set_valign(ov, GTK_ALIGN_START);
    }
    GtkWidget *ph = gtk_image_new_from_icon_name(placeholderIcon ? placeholderIcon : "media-optical-cd-audio-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ph), size > 0 ? std::clamp(size / 3, 16, 64) : 48);
    gtk_widget_add_css_class(ph, "dim-label");
    gtk_overlay_set_child(GTK_OVERLAY(ov), ph);
    GtkWidget *pic = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
    gtk_picture_set_can_shrink(GTK_PICTURE(pic), TRUE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), pic);
    g_object_set_data(G_OBJECT(ov), "pic", pic);
    g_object_set_data(G_OBJECT(ov), "size", GINT_TO_POINTER(size));
    coverSetKey(ov, key);
    return ov;
}

void coverSetKey(GtkWidget *cover, const std::string &key, const std::string &aspect)
{
    auto *pic = GTK_PICTURE(g_object_get_data(G_OBJECT(cover), "pic"));
    const int size = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(cover), "size"));
    if (!pic)
        return;
    const int scale = std::max(1, gtk_widget_get_scale_factor(cover));
    const int req = size > 0 ? std::min(1200, std::max(size * std::max(scale, 2), 96)) : 600;
    app().art.loadInto(pic, key, req, aspect);
}

namespace {
bool netPunct(gunichar c)
{
    switch (g_unichar_type(c)) {
    case G_UNICODE_CONNECT_PUNCTUATION:
    case G_UNICODE_DASH_PUNCTUATION:
    case G_UNICODE_CLOSE_PUNCTUATION:
    case G_UNICODE_FINAL_PUNCTUATION:
    case G_UNICODE_INITIAL_PUNCTUATION:
    case G_UNICODE_OTHER_PUNCTUATION:
    case G_UNICODE_OPEN_PUNCTUATION:
        return true;
    default:
        return false;
    }
}
bool netSpace(gunichar c)
{
    return (c >= 0x09 && c <= 0x0D) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200A)
        || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}
std::u32string toU32(const std::string &s)
{
    std::u32string out;
    for (const char *p = s.c_str(); *p; p = g_utf8_next_char(p))
        out.push_back(g_utf8_get_char(p));
    return out;
}
std::string toUtf8(const std::u32string &s)
{
    std::string out;
    char buf[8];
    for (char32_t c : s) {
        const int n = g_unichar_to_utf8(gunichar(c), buf);
        out.append(buf, size_t(n));
    }
    return out;
}
std::u32string trimNet(const std::u32string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && netSpace(s[a]))
        ++a;
    while (b > a && netSpace(s[b - 1]))
        --b;
    return s.substr(a, b - a);
}
} // namespace

std::string initials(const std::string &name)
{
    const std::u32string src = trimNet(toU32(name));
    auto prep = [&](bool puncOk) {
        std::u32string out;
        bool space = false;
        for (char32_t c : src) {
            if (c == U'\'')
                continue;
            if (!puncOk && netPunct(gunichar(c)))
                c = U' ';
            if (netSpace(gunichar(c))) {
                if (!space)
                    out.push_back(U' ');
                space = true;
            } else {
                out.push_back(char32_t(g_unichar_toupper(gunichar(c))));
                space = false;
            }
        }
        return trimNet(out);
    };
    std::u32string s = prep(false);
    if (s.empty())
        s = prep(true);
    if (s.empty())
        return {};
    std::vector<std::u32string> all;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t sp = s.find(U' ', pos);
        if (sp == std::u32string::npos)
            sp = s.size();
        if (sp > pos)
            all.push_back(s.substr(pos, sp - pos));
        pos = sp + 1;
    }
    std::vector<std::u32string> kept;
    for (const auto &w : all)
        if (w != U"OF" && w != U"THE" && w != U"TO" && w != U"FROM" && w != U"A")
            kept.push_back(w);
    const auto &words = (kept.size() == 1 && all.size() == 2) ? all : kept;
    if (words.empty())
        return {};
    if (words.size() == 1) {
        const auto &w = words[0];
        if (w.size() == 1)
            return toUtf8(w);
        if (g_unichar_isdigit(gunichar(w[0])))
            return toUtf8(w.substr(0, 2));
        return toUtf8(std::u32string{w.front(), w.back()});
    }
    return toUtf8(std::u32string{words.front()[0], words.back()[0]});
}

// AdwAvatar takes the first letters of the first two words of its text: spaced initials make it
// show Roon's exactly.
static std::string avatarText(const std::string &name)
{
    const std::u32string ini = toU32(initials(name));
    std::u32string spaced;
    for (size_t i = 0; i < ini.size(); ++i) {
        if (i)
            spaced.push_back(U' ');
        spaced.push_back(ini[i]);
    }
    return toUtf8(spaced);
}

void avatarSet(GtkWidget *av, const std::string &name, const std::string &imageKey)
{
    adw_avatar_set_text(ADW_AVATAR(av), avatarText(name).c_str());
    adw_avatar_set_custom_image(ADW_AVATAR(av), nullptr);
    gtk_widget_set_tooltip_text(av, name.c_str());
    if (imageKey.empty())
        return;
    const int size = adw_avatar_get_size(ADW_AVATAR(av));
    g_object_set_data_full(G_OBJECT(av), "art-key", g_strdup(imageKey.c_str()), g_free);
    app().art.load(imageKey, std::max(96, size * 2), "1by1", G_OBJECT(av), [av, imageKey](GdkTexture *tex) {
        const char *cur = static_cast<const char *>(g_object_get_data(G_OBJECT(av), "art-key"));
        if (cur && imageKey == cur)
            adw_avatar_set_custom_image(ADW_AVATAR(av), GDK_PAINTABLE(tex));
    });
}

GtkWidget *avatar(const std::string &name, const std::string &imageKey, int size)
{
    GtkWidget *av = adw_avatar_new(size, nullptr, TRUE);
    avatarSet(av, name, imageKey);
    return av;
}

GtkWidget *squareBox(GtkWidget *child)
{
    GtkWidget *sq = loomSquareNew(child);
    reinterpret_cast<LoomSquare *>(sq)->text = true;
    return sq;
}

// ============================================================================================
// links
// ============================================================================================
std::string href(const std::string &kind, const std::string &key)
{
    gchar *e = g_uri_escape_string(key.c_str(), nullptr, TRUE);
    std::string out = "loom://" + kind + "/" + (e ? e : "");
    g_free(e);
    return out;
}

std::string peopleMarkup(JsonArray *people, const std::string &label, const std::string &kind)
{
    const guint n = jlen(people);
    if (n == 0)
        return {};
    bool verbatim = false;
    for (guint i = 0; i < n; ++i)
        if (jstr(jat(people, i), "key").empty() && jstr(jat(people, i), "oid").empty() && !jbool(jat(people, i), "nameOnly"))
            verbatim = true;   // text between names (" feat. "): the line has its own separators
    std::string out = label.empty() ? std::string() : esc(label) + " ";
    for (guint i = 0; i < n; ++i) {
        JsonObject *p = jat(people, i);
        std::string name = jstr(p, "name");
        if (name.empty())
            name = jstr(p, "title");
        const std::string key = jstr(p, "key");
        if (i > 0 && !verbatim)
            out += ", ";
        if (!key.empty())
            out += "<a href=\"" + esc(href(kind, key)) + "\">" + esc(name) + "</a>";
        else if (kind == "artist" && !jstr(p, "oid").empty())   // loomd knows the performer by object only: it opens by oid
            out += "<a href=\"" + esc(href("artistoid", jstr(p, "oid"))) + "\">" + esc(name) + "</a>";
        else
            out += esc(name);
    }
    return out;
}

static gboolean onLinkActivated(GtkLabel *, const char *uri, gpointer)
{
    return app().activateLink(uri ? uri : "") ? TRUE : FALSE;
}

namespace {
std::string hexColor(const GdkRGBA &c)
{
    char buf[16];
    g_snprintf(buf, sizeof buf, "#%02x%02x%02x", int(c.red * 255 + 0.5), int(c.green * 255 + 0.5), int(c.blue * 255 + 0.5));
    return buf;
}

// GtkLabel colours links from their CSS nodes only when the label's own style changes, so links
// added or restyled later keep a stale colour. Links are coloured in the markup instead: like the
// text until hovered, then the accent colour and underlined (Roon's credits). In running text ("prose": reviews,
// biographies, descriptions) they have the accent colour all the time, as in Roon: nothing else tells them apart.
void applyLinkMarkup(GtkWidget *l)
{
    const char *raw = static_cast<const char *>(g_object_get_data(G_OBJECT(l), "raw-markup"));
    const char *hot = static_cast<const char *>(g_object_get_data(G_OBJECT(l), "hot-link"));
    if (!raw)
        return;
    GdkRGBA fg;
    gtk_widget_get_color(l, &fg);
    GdkRGBA *accent = adw_style_manager_get_accent_color_rgba(adw_style_manager_get_default());
    const bool dark = adw_style_manager_get_dark(adw_style_manager_get_default());
    GdkRGBA acc;
    adw_rgba_to_standalone(accent, dark, &acc);   // Adwaita's --accent-color: readable as text on this background
    gdk_rgba_free(accent);
    const std::string normal = "<span foreground=\"" + hexColor(gtk_widget_has_css_class(l, "prose") ? acc : fg) + "\" underline=\"none\">";
    const std::string hover = "<span foreground=\"" + hexColor(acc) + "\" underline=\"single\">";
    const std::string in = raw;
    std::string out;
    size_t pos = 0;
    while (true) {
        const size_t a = in.find("<a href=\"", pos);
        if (a == std::string::npos)
            break;
        const size_t q = in.find('"', a + 9);
        const size_t close = in.find('>', q);
        const size_t end = in.find("</a>", close);
        if (q == std::string::npos || close == std::string::npos || end == std::string::npos)
            break;
        const std::string hrefEsc = in.substr(a + 9, q - a - 9);
        const bool isHot = hot && hrefEsc == hot;
        out += in.substr(pos, close + 1 - pos) + (isHot ? hover : normal) + in.substr(close + 1, end - close - 1) + "</span></a>";
        pos = end + 4;
    }
    out += in.substr(pos);
    gtk_label_set_markup(GTK_LABEL(l), out.c_str());
}
} // namespace

GtkWidget *linkLabel(const std::string &markup, std::initializer_list<const char *> classes, float xalign)
{
    GtkWidget *l = gtk_label_new(nullptr);
    gtk_label_set_xalign(GTK_LABEL(l), xalign);
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_widget_add_css_class(l, "link-text");
    addClasses(l, classes);
    g_signal_connect(l, "activate-link", G_CALLBACK(onLinkActivated), nullptr);
    linkLabelSet(l, markup);
    on(l, "map", [l] { applyLinkMarkup(l); });
    g_signal_connect_object(adw_style_manager_get_default(), "notify::dark", G_CALLBACK(+[](GObject *, GParamSpec *, gpointer w) {
        applyLinkMarkup(GTK_WIDGET(w));
    }), l, GConnectFlags(0));
    GtkEventController *motion = gtk_event_controller_motion_new();
    auto hoverUpdate = [l] {
        const char *uri = gtk_label_get_current_uri(GTK_LABEL(l));
        std::string now;
        if (uri) {
            gchar *e = g_markup_escape_text(uri, -1);
            now = e;
            g_free(e);
        }
        const char *was = static_cast<const char *>(g_object_get_data(G_OBJECT(l), "hot-link"));
        if (now == (was ? was : ""))
            return;
        g_object_set_data_full(G_OBJECT(l), "hot-link", now.empty() ? nullptr : g_strdup(now.c_str()), g_free);
        applyLinkMarkup(l);
    };
    on(motion, "motion", hoverUpdate);
    on(motion, "leave", [l] {
        if (g_object_get_data(G_OBJECT(l), "hot-link")) {
            g_object_set_data(G_OBJECT(l), "hot-link", nullptr);
            applyLinkMarkup(l);
        }
    });
    gtk_widget_add_controller(l, motion);
    return l;
}

void linkLabelSet(GtkWidget *l, const std::string &markup)
{
    g_object_set_data_full(G_OBJECT(l), "raw-markup", g_strdup(markup.c_str()), g_free);
    applyLinkMarkup(l);
}

// Right-click / long-press on a name of a link label of people: that person's menu (people carry their own oid).
void linkLabelPeopleMenu(GtkWidget *l, JsonArray *people)
{
    const bool had = g_object_get_data(G_OBJECT(l), "people-menu") != nullptr;
    g_object_set_data_full(G_OBJECT(l), "people", people ? json_array_ref(people) : nullptr, +[](gpointer p) { json_array_unref(static_cast<JsonArray *>(p)); });
    if (had)
        return;
    g_object_set_data(G_OBJECT(l), "people-menu", GINT_TO_POINTER(1));
    onContextMenu(l, [l](double x, double y) {
        auto *ppl = static_cast<JsonArray *>(g_object_get_data(G_OBJECT(l), "people"));
        const char *uri = gtk_label_get_current_uri(GTK_LABEL(l));
        const std::string u = uri ? uri : "", key = u.empty() ? std::string() : u.substr(u.rfind('/') + 1);
        for (guint i = 0; i < jlen(ppl); ++i) {
            JsonObject *p = jat(ppl, i);
            if ((key.empty() ? jlen(ppl) == 1 : jstr(p, "key") == key) && !jstr(p, "oid").empty()) {
                openRowMenuAt(l, x, y, "artist", p);
                return;
            }
        }
    });
}

GtkWidget *creditLine(JsonArray *people, const std::string &label, const std::string &kind, bool singleLine)
{
    if (jlen(people) == 0)
        return nullptr;
    GtkWidget *l = linkLabel(peopleMarkup(people, label, kind), {"credit-line"});
    if (kind == "artist")
        linkLabelPeopleMenu(l, people);
    if (singleLine) {
        gtk_label_set_wrap(GTK_LABEL(l), FALSE);
        gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    }
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    return l;
}

// ============================================================================================
// now playing bars
// ============================================================================================
bool isNowPlaying(const std::string &trackKey)
{
    return !trackKey.empty() && trackKey == jstr(app().store.propObj("nowPlayingInfo"), "trackKey");
}

namespace {
struct Bars {
    guint tick = 0;
    gint64 start = 0;
};
void barsDraw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data)
{
    auto *b = static_cast<Bars *>(data);
    GdkRGBA c;
    gtk_widget_get_color(GTK_WIDGET(area), &c);
    gdk_cairo_set_source_rgba(cr, &c);
    const double t = b->tick ? double(g_get_monotonic_time() - b->start) / 1e6 : 0.0;
    const double bw = 3.5, gap = 2.0;
    const double x0 = (w - (3 * bw + 2 * gap)) / 2.0;
    static const double rest[3] = {0.55, 0.9, 0.55};
    for (int i = 0; i < 3; ++i) {
        double f = rest[i];
        if (b->tick)
            f = 0.3 + 0.7 * std::fabs(std::sin(t * (3.1 + i * 1.3) + i * 1.7));
        const double bh = std::max(3.0, h * f);
        const double x = x0 + i * (bw + gap), y = h - bh;
        const double r = bw / 2;
        cairo_new_sub_path(cr);
        cairo_arc(cr, x + r, y + r, r, M_PI, 2 * M_PI);
        cairo_arc(cr, x + r, h - r, r, 0, M_PI);
        cairo_close_path(cr);
        cairo_fill(cr);
    }
}
} // namespace

GtkWidget *nowPlayingBars()
{
    GtkWidget *area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(area), 16);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(area), 14);
    gtk_widget_set_valign(area, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(area, GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(area, "now-playing-bars");
    auto *b = new Bars;
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(area), barsDraw, b, +[](gpointer p) { delete static_cast<Bars *>(p); });
    auto update = [area, b] {
        const bool run = app().store.playing() && gtk_widget_get_mapped(area);
        if (run && !b->tick) {
            b->start = g_get_monotonic_time();
            b->tick = gtk_widget_add_tick_callback(area, +[](GtkWidget *w, GdkFrameClock *, gpointer) -> gboolean {
                gtk_widget_queue_draw(w);
                return G_SOURCE_CONTINUE;
            }, nullptr, nullptr);
        } else if (!run && b->tick) {
            gtk_widget_remove_tick_callback(area, b->tick);
            b->tick = 0;
            gtk_widget_queue_draw(area);
        }
    };
    app().store.watch(area, "playing", update, false);
    on(area, "map", update);
    on(area, "unmap", update);
    return area;
}

// ============================================================================================
// album cell
// ============================================================================================
static void defaultOpen(JsonObject *row, const std::string &kind);
void openRowDefault(JsonObject *row, const std::string &kind) { defaultOpen(row, kind); }
static void defaultOpen(JsonObject *row, const std::string &kind)
{
    App &a = app();
    const std::string k = jstr(row, "kind").empty() ? kind : jstr(row, "kind");
    if (k == "artist" || k == "composer")
        a.openArtist(jstr(row, "key"));
    else if (k == "playlist")
        a.openPlaylist(jstr(row, "oid").empty() ? jstr(row, "key") : jstr(row, "oid"));
    else if (k == "track")
        a.openAlbum(jstr(row, "albumKey"));
    else if (k == "genre")
        a.openGenre(jstr(row, "title").empty() ? jstr(row, "name") : jstr(row, "title"));
    else if (k == "work")
        a.openWork(jstr(row, "key"));
    else if (k == "tag")
        a.openTag(jstr(row, "key"));
    else
        a.openAlbum(jstr(row, "key"), jstr(row, "openFrom"));
}

static void defaultPlay(JsonObject *row, const std::string &kind)
{
    App &a = app();
    const std::string k = jstr(row, "kind").empty() ? kind : jstr(row, "kind");
    if (k == "playlist")
        a.store.call("playHome", J{{"kind", "playlist"}, {"oid", jstr(row, "oid")}, {"how", "now"}});
    else if (k == "track")
        a.store.call("trackAction", J{{"oid", jstr(row, "oid")}, {"action", "now"}});
    else
        a.store.call("playAlbum", J{{"key", jstr(row, "key")}, {"how", "now"}});
}

AlbumCell::AlbumCell(const CellOptions &opts)
    : m_opts(opts)
{
    m_root = GTK_WIDGET(g_object_new(loom_focus_box_get_type(), "orientation", GTK_ORIENTATION_VERTICAL, "spacing", 0, nullptr));
    gtk_widget_add_css_class(m_root, "album-cell");
    gtk_widget_set_name(m_root, "album-cell");
    if (opts.round)
        gtk_widget_add_css_class(m_root, "round");
    gtk_widget_set_size_request(m_root, opts.size, -1);
    gtk_widget_set_halign(m_root, GTK_ALIGN_FILL);   // a cover cell takes its column's width (a shelf sets it): the covers of a row end on the gutter
    gtk_widget_set_valign(m_root, GTK_ALIGN_START);
    g_object_set_data(G_OBJECT(m_root), "album-cell", this);
    g_object_weak_ref(G_OBJECT(m_root), +[](gpointer p, GObject *) { delete static_cast<AlbumCell *>(p); }, this);

    GtkWidget *ov = gtk_overlay_new();
    if (opts.round) {
        m_cover = avatar("", "", opts.size);
        g_object_set_data(G_OBJECT(m_cover), "square-nat", GINT_TO_POINTER(opts.size));
        gtk_overlay_set_child(GTK_OVERLAY(ov), loomSquareNew(m_cover));   // as wide as its cell, like a cover
    } else {
        m_cover = opts.placeholder ? cover("", opts.size, CoverShape::Square, opts.placeholder) : cover("", opts.size);
        gtk_widget_set_size_request(m_cover, -1, -1);
        gtk_widget_set_halign(m_cover, GTK_ALIGN_FILL);
        gtk_widget_set_valign(m_cover, GTK_ALIGN_FILL);
        GtkWidget *square = loomSquareNew(m_cover);   // as wide as its cell and as tall as it is wide
        gtk_overlay_set_child(GTK_OVERLAY(ov), square);
    }
    m_play = gtk_button_new_from_icon_name("media-playback-start-symbolic");
    addClasses(m_play, {"circular", "suggested-action", "cell-play"});
    gtk_widget_set_tooltip_text(m_play, "Play now");
    gtk_widget_set_halign(m_play, GTK_ALIGN_END);
    gtk_widget_set_valign(m_play, GTK_ALIGN_END);
    setMargins(m_play, sp::s);
    // The play overlay is for the pointer (it shows on hover): the cell is the keyboard's stop (Enter opens, Menu or Shift+F10 shows the
    // same item menu a right click does, which has Play now), so Tab does not run through a hidden button per cell first.
    gtk_widget_set_focusable(m_play, FALSE);
    gtk_widget_set_can_focus(m_play, FALSE);
    gtk_widget_set_visible(m_play, opts.playable && !opts.round);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), m_play);
    if (opts.select) {
        // Roon's multi-select: a check on the cover while selecting. The cell stays the keyboard stop (Enter toggles it there).
        m_check = gtk_check_button_new();
        addClasses(m_check, {"selection-mode"});
        gtk_widget_set_halign(m_check, GTK_ALIGN_START);
        gtk_widget_set_valign(m_check, GTK_ALIGN_START);
        setMargins(m_check, sp::s);
        gtk_widget_set_can_target(m_check, FALSE);
        gtk_widget_set_focusable(m_check, FALSE);
        gtk_widget_set_visible(m_check, opts.select->on());
        g_object_set_data(G_OBJECT(m_check), "sel-follows-mode", GINT_TO_POINTER(1));
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), m_check);
        const std::string role = opts.selectRole.empty() ? "oid" : opts.selectRole;
        opts.select->attach(m_check, [this, role] { return m_row ? jstr(m_row, role.c_str()) : std::string(); });
    }
    m_badges = hbox(sp::xs);
    gtk_widget_set_halign(m_badges, GTK_ALIGN_START);
    gtk_widget_set_valign(m_badges, GTK_ALIGN_END);
    setMargins(m_badges, sp::s);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), m_badges);
    gtk_box_append(GTK_BOX(m_root), ov);

    const float xa = opts.round ? 0.5f : 0.0f;
    m_title = label("", {"cell-title"}, xa);
    // Roon wraps a grid cell's title to two lines and ends it with an ellipsis; a shelf's cells (Shelf::add) keep one. The tooltip has the
    // whole title. Title, subtitle and meta follow each other with the same rhythm in every cell; the room a short title leaves is under the last line.
    gtk_label_set_ellipsize(GTK_LABEL(m_title), PANGO_ELLIPSIZE_END);
    gtk_label_set_wrap(GTK_LABEL(m_title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(m_title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_lines(GTK_LABEL(m_title), 2);
    gtk_label_set_max_width_chars(GTK_LABEL(m_title), 1);
    gtk_label_set_width_chars(GTK_LABEL(m_title), 2);   // a title of one or two letters would measure narrower than the ellipsis it reserves ("min width 13 / natural 11")
    gtk_label_set_justify(GTK_LABEL(m_title), opts.round ? GTK_JUSTIFY_CENTER : GTK_JUSTIFY_LEFT);
    gtk_widget_set_margin_top(m_title, sp::s);   // cover -> title
    if (opts.titleOpen)
        g_signal_connect(m_title, "activate-link", cb(+[](GtkLabel *, const char *, gpointer ud) -> gboolean {
            auto *self = static_cast<AlbumCell *>(ud);
            // the same release may reach the cell's own click after the label: the link has answered it (an idle forgets that again,
            // whether or not the cell saw the release)
            self->m_linkFired = true;
            g_idle_add_full(G_PRIORITY_DEFAULT, +[](gpointer p) -> gboolean {   // the cell lives as long as its widget, held here
                if (AlbumCell *c = AlbumCell::from(GTK_WIDGET(p)))
                    c->m_linkFired = false;
                return G_SOURCE_REMOVE;
            }, g_object_ref(self->m_root), g_object_unref);
            if (self->m_row)
                self->m_opts.titleOpen(self->m_row);
            return TRUE;
        }), this);
    m_sub = label("", {"dim-label"}, xa);
    gtk_widget_set_margin_top(m_sub, sp::text);
    gtk_label_set_ellipsize(GTK_LABEL(m_sub), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(m_sub), 1);
    m_detail = label("", {"dim-label", "caption"}, xa);
    gtk_label_set_ellipsize(GTK_LABEL(m_detail), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(m_detail), 1);
    gtk_widget_set_margin_top(m_detail, sp::text);
    GtkWidget *text = vbox(0);
    gtk_box_append(GTK_BOX(text), m_title);
    gtk_box_append(GTK_BOX(text), m_sub);
    gtk_box_append(GTK_BOX(text), m_detail);
    // Roon's "Show album rating": this profile's stars under the format line (read only here).
    m_stars = starRating(0, {}, 12);
    gtk_widget_set_can_target(m_stars, FALSE);
    gtk_widget_set_halign(m_stars, opts.round ? GTK_ALIGN_CENTER : GTK_ALIGN_START);
    gtk_widget_set_margin_top(m_stars, sp::text);
    gtk_widget_set_visible(m_stars, FALSE);
    gtk_box_append(GTK_BOX(text), m_stars);
    // Roon's browser grid (VGridWidget, cellsizeeq, cell height $Galbum_album_artist_wrap_height) gives every cell the same height: a title
    // of one line leaves its second line empty under the cell's last line. A grid view sizes each row by its own cells, so its cells
    // (keepTitleRoom) keep that room and every row has one pitch. A stack sized by its tallest page does it with the theme's own line
    // heights: the page never shown holds the title's lines and the same lines the cell shows. A flow box of cells is homogeneous and
    // evens its rows itself; a shelf has one row.
    m_text = gtk_stack_new();
    gtk_stack_set_vhomogeneous(GTK_STACK(m_text), TRUE);
    gtk_stack_set_hhomogeneous(GTK_STACK(m_text), FALSE);
    gtk_stack_set_interpolate_size(GTK_STACK(m_text), FALSE);
    auto ghostLabel = [&](std::initializer_list<const char *> classes, int top) {
        GtkWidget *g = GTK_WIDGET(g_object_new(GTK_TYPE_LABEL, "accessible-role", GTK_ACCESSIBLE_ROLE_PRESENTATION, "label", "M国", nullptr));
        for (const char *c : classes)
            gtk_widget_add_css_class(g, c);
        gtk_label_set_max_width_chars(GTK_LABEL(g), 1);
        gtk_label_set_ellipsize(GTK_LABEL(g), PANGO_ELLIPSIZE_END);
        gtk_widget_set_margin_top(g, top);
        return g;
    };
    GtkWidget *ghost = vbox(0);
    m_ghostTitle = ghostLabel({"cell-title"}, sp::s);
    gtk_label_set_text(GTK_LABEL(m_ghostTitle), "M国");   // a Latin and a CJK glyph: a line as tall as the tallest a title can have
    m_ghostSub = ghostLabel({"dim-label"}, sp::text);
    m_ghostDetail = ghostLabel({"dim-label", "caption"}, sp::text);
    m_ghostStars = starRating(0, {}, 12);
    gtk_widget_set_margin_top(m_ghostStars, sp::text);
    gtk_widget_set_visible(m_ghostStars, FALSE);
    for (GtkWidget *g : {m_ghostTitle, m_ghostSub, m_ghostDetail, m_ghostStars})
        gtk_box_append(GTK_BOX(ghost), g);
    gtk_stack_add_child(GTK_STACK(m_text), text);
    gtk_stack_add_child(GTK_STACK(m_text), ghost);
    gtk_stack_set_visible_child(GTK_STACK(m_text), text);
    gtk_box_append(GTK_BOX(m_root), m_text);

    onActivate(m_root, [this] {
        if (!m_row || m_linkFired)
            return;
        if (m_check) {
            const std::string id = jstr(m_row, m_opts.selectRole.empty() ? "oid" : m_opts.selectRole.c_str());
            if (m_opts.select->ctrlClick(id))   // Ctrl+click starts selecting
                return;
            if (m_opts.select->on()) {   // selecting: a click picks the cell instead of opening it
                if (!id.empty())
                    m_opts.select->toggle(id);
                return;
            }
        }
        if (onOpen)
            onOpen(m_row);
        else
            if (m_opts.open)
                m_opts.open(m_row);
            else
                defaultOpen(m_row, m_opts.kind);
    });
    // Right-click and long-press open the same menu the page's ⋯ would, for this cell's item.
    onContextMenu(m_root, [this](double x, double y) {
        if (!m_row)
            return;
        const std::string k = jstr(m_row, "kind").empty() ? m_opts.kind : jstr(m_row, "kind");
        openRowMenuAt(m_root, x, y, k, m_row);
    });
    {
        GtkEventController *keys = gtk_event_controller_key_new();
        g_signal_connect(keys, "key-pressed", cb(+[](GtkEventControllerKey *, guint keyval, guint, GdkModifierType state, gpointer ud) -> gboolean {
            auto *self = static_cast<AlbumCell *>(ud);
            if (keyval != GDK_KEY_Menu && !(keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK)))
                return FALSE;
            if (!self->m_row)
                return FALSE;
            const std::string k = jstr(self->m_row, "kind").empty() ? self->m_opts.kind : jstr(self->m_row, "kind");
            openRowMenuAt(self->m_root, gtk_widget_get_width(self->m_root) / 2.0, gtk_widget_get_height(self->m_root) / 2.0, k, self->m_row);
            return TRUE;
        }), this);
        gtk_widget_add_controller(m_root, keys);
    }
    onClick(m_play, [this] {
        if (!m_row)
            return;
        if (onPlay)
            onPlay(m_row);
        else
            defaultPlay(m_row, m_opts.kind);
    });
}

AlbumCell::~AlbumCell()
{
    if (m_row)
        json_object_unref(m_row);
}

void AlbumCell::setWidth(int w)
{
    gtk_widget_set_size_request(m_root, w, -1);
}

void AlbumCell::setTitleLines(int n)
{
    gtk_label_set_wrap(GTK_LABEL(m_title), n > 1);
    gtk_label_set_lines(GTK_LABEL(m_title), n);
}

void AlbumCell::setTitleTop(int px)
{
    gtk_widget_set_margin_top(m_title, px);
    gtk_widget_set_margin_top(m_ghostTitle, px);
}

void AlbumCell::keepTitleRoom(bool on)
{
    gtk_label_set_text(GTK_LABEL(m_ghostTitle), on ? "M国\nM国" : "M国");
}

void Shelf::add(GtkWidget *item) const
{
    if (AlbumCell *ac = AlbumCell::from(item))
        ac->setTitleLines(1);
    gtk_box_append(GTK_BOX(row), item);
}

AlbumCell *AlbumCell::from(GtkWidget *w) { return static_cast<AlbumCell *>(g_object_get_data(G_OBJECT(w), "album-cell")); }

static GtkWidget *badge(const char *icon, const char *text, const char *tooltip)
{
    GtkWidget *b = icon ? gtk_image_new_from_icon_name(icon) : gtk_label_new(text);
    gtk_widget_add_css_class(b, "cell-badge");
    if (tooltip)
        gtk_widget_set_tooltip_text(b, tooltip);
    return b;
}

void AlbumCell::set(JsonObject *row)
{
    if (m_row)
        json_object_unref(m_row);
    m_row = row ? json_object_ref(row) : nullptr;
    if (m_check)
        m_opts.select->syncCheck(m_check);
    std::string title = jstr(row, "title");
    if (title.empty())
        title = jstr(row, "name");
    std::string sub = jstr(row, "artist");
    if (sub.empty())
        sub = jstr(row, "subtitle");
    const std::string detail = jstr(row, "format");
    if (m_opts.titleOpen && row && !title.empty())
        gtk_label_set_markup(GTK_LABEL(m_title), ("<a href=\"open\">" + esc(title) + "</a>").c_str());
    else
        gtk_label_set_text(GTK_LABEL(m_title), row ? title.c_str() : "");
    gtk_widget_set_tooltip_text(m_title, title.empty() ? nullptr : title.c_str());
    setLines(sub, detail);
    if (m_opts.round)
        avatarSet(m_cover, title, jstr(row, "image"));
    else
        coverSetKey(m_cover, jstr(row, "image"));
    clearChildren(m_badges);
    Store &s = app().store;
    if (!m_opts.round && row) {
        if (jbool(row, "explicit") && s.pref("albumExplicit", true))
            gtk_box_append(GTK_BOX(m_badges), badge(nullptr, "E", "Explicit"));
        if ((jbool(row, "tidal") || jstr(row, "source") == "tidal") && s.pref("albumTidal", true))
            gtk_box_append(GTK_BOX(m_badges), badge(nullptr, "TIDAL", nullptr));
        if (jbool(row, "inLibrary") && s.pref("albumInLibrary", true))
            gtk_box_append(GTK_BOX(m_badges), badge("folder-music-symbolic", nullptr, "In your library"));
        if (jbool(row, "compilation") && s.pref("albumCompilation", false))
            gtk_box_append(GTK_BOX(m_badges), badge("system-users-symbolic", nullptr, "Compilation"));
        if (jbool(row, "isPick") && s.pref("albumPick", false))
            gtk_box_append(GTK_BOX(m_badges), badge("starred-symbolic", nullptr, "Pick"));
    }
    const int rating = int(jint(row, "rating", -1));
    const bool showStars = !m_opts.round && row && rating > 0 && s.pref("albumRating", false);
    gtk_widget_set_visible(m_stars, showStars);
    gtk_widget_set_visible(m_ghostStars, showStars);
    if (showStars) {
        starRatingSet(m_stars, rating);
        // Roon's cell: the profile's own stars in the accent, an editorial rating (ratingMine false) in grey.
        const bool mine = !jhas(row, "ratingMine") || jbool(row, "ratingMine");
        if (mine)
            gtk_widget_remove_css_class(m_stars, "editorial-stars");
        else
            gtk_widget_add_css_class(m_stars, "editorial-stars");
    }
}

void AlbumCell::setLines(const std::string &sub, const std::string &detail)
{
    gtk_label_set_text(GTK_LABEL(m_sub), sub.c_str());
    gtk_widget_set_tooltip_text(m_sub, sub.empty() ? nullptr : sub.c_str());   // one line with an ellipsis: a mix's long artist list is whole in the tooltip
    gtk_widget_set_visible(m_sub, !sub.empty());
    gtk_label_set_text(GTK_LABEL(m_detail), detail.c_str());
    gtk_widget_set_visible(m_detail, !detail.empty());
    gtk_widget_set_visible(m_ghostSub, !sub.empty());
    gtk_widget_set_visible(m_ghostDetail, !detail.empty());
}

GtkWidget *albumCell(JsonObject *row, const CellOptions &opts)
{
    auto *c = new AlbumCell(opts);
    c->set(row);
    return c->widget();
}

// ============================================================================================
// scrolling
// ============================================================================================
void scrollTo(GtkAdjustment *adj, GtkWidget *owner, double value, guint durationMs)
{
    const double lo = gtk_adjustment_get_lower(adj);
    const double hi = gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj);
    value = std::clamp(value, lo, std::max(lo, hi));
    AdwAnimationTarget *target = adw_callback_animation_target_new(+[](double v, gpointer p) {
        gtk_adjustment_set_value(GTK_ADJUSTMENT(p), v);
    }, g_object_ref(adj), g_object_unref);
    AdwAnimation *anim = adw_timed_animation_new(owner, gtk_adjustment_get_value(adj), value, durationMs, target);
    adw_timed_animation_set_easing(ADW_TIMED_ANIMATION(anim), ADW_EASE_OUT_CUBIC);
    g_object_set_data_full(G_OBJECT(owner), "scroll-anim", anim, g_object_unref);
    adw_animation_play(anim);
}

GtkWidget *gridScroller(GtkWidget *grid)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), grid);
    gtk_widget_set_vexpand(sw, TRUE);
    auto *fit = reinterpret_cast<LoomGridFit *>(g_object_new(loom_grid_fit_get_type(), nullptr));
    fit->child = sw;
    fit->grid = GTK_GRID_VIEW(grid);
    fit->cap = gtk_grid_view_get_max_columns(GTK_GRID_VIEW(grid));
    // Until the first allocation says how many columns fit, the grid builds the fewest (it builds its cells as soon as it has items).
    gtk_grid_view_set_max_columns(GTK_GRID_VIEW(grid), std::max(1u, gtk_grid_view_get_min_columns(GTK_GRID_VIEW(grid))));
    gtk_widget_set_parent(sw, GTK_WIDGET(fit));
    gtk_widget_set_vexpand(GTK_WIDGET(fit), TRUE);
    return GTK_WIDGET(fit);
}

GtkScrolledWindow *gridScrollerWindow(GtkWidget *fit) { return GTK_SCROLLED_WINDOW(reinterpret_cast<LoomGridFit *>(fit)->child); }

GtkWidget *hscroller(GtkWidget *child)
{
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_EXTERNAL, GTK_POLICY_NEVER);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), child);
    gtk_widget_add_css_class(sw, "shelf-scroller");
    return sw;
}

// ============================================================================================
// shelf
// ============================================================================================
GtkWidget *sectionHeader(const std::string &title, GtkWidget *end)
{
    GtkWidget *h = hbox(sp::m);
    GtkWidget *t = label(title, {"title-4"});
    gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(h), t);
    gtk_box_append(GTK_BOX(h), spacer());
    if (end)
        gtk_box_append(GTK_BOX(h), end);
    return h;
}

Shelf shelf(const std::string &title, std::function<void()> onMore)
{
    Shelf s;
    s.root = vbox(sp::m);
    gtk_widget_add_css_class(s.root, "shelf");
    s.header = hbox(sp::m);
    gtk_widget_set_size_request(s.header, -1, 36);   // a heading row is as tall as its arrow buttons whether they show or not: shelves with and without arrows have the same header
    GtkWidget *t = label(title, {"title-4"});
    gtk_label_set_ellipsize(GTK_LABEL(t), PANGO_ELLIPSIZE_END);
    gtk_widget_set_visible(t, !title.empty());   // a shelf Roon gives no heading keeps its arrows only
    gtk_box_append(GTK_BOX(s.header), t);
    GtkWidget *gap = spacer();
    g_object_set_data(G_OBJECT(gap), "header-spacer", GINT_TO_POINTER(1));
    gtk_box_append(GTK_BOX(s.header), gap);
    GtkWidget *arrows = hbox(sp::toolbar);
    GtkWidget *prev = iconButton("go-previous-symbolic", "Previous", {"circular", "flat"});
    GtkWidget *next = iconButton("go-next-symbolic", "Next", {"circular", "flat"});
    gtk_box_append(GTK_BOX(arrows), prev);
    gtk_box_append(GTK_BOX(arrows), next);
    gtk_box_append(GTK_BOX(s.header), arrows);
    if (onMore) {
        s.more = gtk_button_new_with_label("More");
        gtk_widget_add_css_class(s.more, "flat");
        gtk_widget_set_valign(s.more, GTK_ALIGN_CENTER);
        onClick(s.more, onMore);
        gtk_box_append(GTK_BOX(s.header), s.more);
    }
    gtk_box_append(GTK_BOX(s.root), s.header);
    s.row = hbox(sp::l);
    GtkWidget *sw = hscroller(s.row);
    gtk_box_append(GTK_BOX(s.root), sw);
    GtkAdjustment *adj = gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(sw));
    if (windowCollapsed())   // phones swipe the row; the arrows would push the header wider than the screen
        g_object_set_data(G_OBJECT(arrows), "force-hidden", GINT_TO_POINTER(1));
    // A change of visibility inside a layout pass would allocate the arrows in a header that was measured without them (GTK warns of a
    // negative height under themes that pad buttons), so once the shelf is on screen it is made between two passes.
    auto setVisible = [](GtkWidget *w, bool v) {
        if (gtk_widget_get_visible(w) == v)
            return;
        if (!gtk_widget_get_mapped(w)) {
            gtk_widget_set_visible(w, v);
            return;
        }
        struct D {
            GtkWidget *w;
            bool v;
        };
        g_idle_add_once(+[](gpointer d) {
            auto *x = static_cast<D *>(d);
            gtk_widget_set_visible(x->w, x->v);
            g_object_unref(x->w);
            delete x;
        }, new D{GTK_WIDGET(g_object_ref(w)), v});
    };
    auto update = [adj, arrows, prev, next, header = s.header, setVisible] {
        const double v = gtk_adjustment_get_value(adj), up = gtk_adjustment_get_upper(adj), page = gtk_adjustment_get_page_size(adj);
        const bool arrowsOn = up > page + 1 && !g_object_get_data(G_OBJECT(arrows), "force-hidden");
        setVisible(arrows, arrowsOn);
        gtk_widget_set_sensitive(prev, v > 0.5);
        gtk_widget_set_sensitive(next, v < up - page - 0.5);
        // A shelf without a title whose arrows are hidden has nothing in its header: the header goes, with the gap it would leave.
        if (!g_object_get_data(G_OBJECT(header), "header-pinned")) {
            bool any = arrowsOn;
            for (GtkWidget *c = gtk_widget_get_first_child(header); c && !any; c = gtk_widget_get_next_sibling(c))
                any = c != arrows && gtk_widget_get_visible(c) && !g_object_get_data(G_OBJECT(c), "header-spacer");
            setVisible(header, any);
        }
    };
    on(adj, "changed", update);
    on(adj, "value-changed", update);
    update();
    // The covers of a shelf share the shelf's width out, so the last one in view ends on the page gutter like every other block
    // (a phone swipes the row, so its cells keep their size).
    auto fit = [adj, row = s.row] {
        if (windowCollapsed())
            return;
        GtkWidget *first = gtk_widget_get_first_child(row);
        AlbumCell *lead = first ? AlbumCell::from(first) : nullptr;
        // the cell's own size, or the size a card tagged "shelf-fit-width" asks for
        const int base = lead ? lead->baseSize() : first ? GPOINTER_TO_INT(g_object_get_data(G_OBJECT(first), "shelf-fit-width")) : 0;
        const int avail = int(gtk_adjustment_get_page_size(adj));
        if (base <= 0 || avail < 100)
            return;
        const int gap = sp::cell;
        const int n = std::max(1, (avail + gap) / (base + gap));
        const int spare = avail - (n - 1) * gap, w = spare / n, extra = spare % n;
        int i = 0;
        for (GtkWidget *c = first; c; c = gtk_widget_get_next_sibling(c), ++i) {
            const int cw = w + (i < extra ? 1 : 0);
            if (AlbumCell *ac = AlbumCell::from(c))
                ac->setWidth(cw);
            else if (g_object_get_data(G_OBJECT(c), "shelf-fit-width"))
                gtk_widget_set_size_request(c, cw, -1);
        }
    };
    on(adj, "changed", fit);
    onClick(prev, [adj, sw] { scrollTo(adj, sw, gtk_adjustment_get_value(adj) - gtk_adjustment_get_page_size(adj) * 0.9); });
    onClick(next, [adj, sw] { scrollTo(adj, sw, gtk_adjustment_get_value(adj) + gtk_adjustment_get_page_size(adj) * 0.9); });
    return s;
}

GtkWidget *rowsShelf(const std::string &title, JsonArray *rows, const CellOptions &opts, std::function<void()> onMore)
{
    Shelf s = shelf(title, std::move(onMore));
    for (guint i = 0; i < jlen(rows); ++i)
        if (JsonObject *r = jat(rows, i))
            s.add(albumCell(r, opts));
    gtk_widget_set_visible(s.root, jlen(rows) > 0);
    return s.root;
}

// ============================================================================================
// hearts
// ============================================================================================
void heartSet(GtkWidget *heart, bool on)
{
    g_object_set_data(G_OBJECT(heart), "on", GINT_TO_POINTER(on ? 1 : 0));
    gtk_button_set_icon_name(GTK_BUTTON(heart), on ? "loom-heart-filled-symbolic" : "loom-heart-symbolic");
    gtk_widget_set_tooltip_text(heart, on ? "Remove from favourites" : "Add to favourites");
    if (on)
        gtk_widget_add_css_class(heart, "heart-on");
    else
        gtk_widget_remove_css_class(heart, "heart-on");
}

GtkWidget *heartButton(bool on_, std::function<void(bool)> toggle, bool small)
{
    GtkWidget *b = gtk_button_new_from_icon_name("loom-heart-symbolic");
    addClasses(b, {"circular", "flat", "heart"});
    if (small)
        gtk_widget_add_css_class(b, "small-heart");
    gtk_widget_set_valign(b, GTK_ALIGN_CENTER);
    heartSet(b, on_);
    onClick(b, [b, toggle] {
        const bool cur = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "on")) != 0;
        if (toggle)
            toggle(!cur);
    });
    return b;
}

// ============================================================================================
// track row
// ============================================================================================
GtkWidget *trackCreditsButton(JsonObject *t)
{
    struct Group {
        const char *title, *field;
    };
    static const Group groups[] = {{"Composers", "composedBy"}, {"Conductors", "conductedBy"}, {"Performers", "performedBy"}, {"Ensembles", "ensembles"}};
    std::set<std::string> people;
    for (const Group &g : groups) {
        JsonArray *a = jarr(t, g.field);
        for (guint i = 0; i < jlen(a); ++i)
            people.insert(jstr(jat(a, i), "key") + "/" + jstr(jat(a, i), "name"));
    }
    if (people.size() < 4)   // a short credit line shows its names as links already
        return nullptr;
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "system-users-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Credits");
    gtk_widget_set_name(mb, "track-credits");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 420);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    for (const Group &g : groups) {
        JsonArray *a = jarr(t, g.field);
        if (!jlen(a))
            continue;
        GtkWidget *h = label(g.title, {"heading", "dim-label"});
        gtk_widget_set_margin_top(h, sp::s);
        gtk_box_append(GTK_BOX(box), h);
        for (guint i = 0; i < jlen(a); ++i) {
            const std::string key = jstr(jat(a, i), "key"), oid = jstr(jat(a, i), "oid");
            GtkWidget *b = gtk_button_new_with_label(jstr(jat(a, i), "name").c_str());
            addClasses(b, {"flat"});
            gtk_widget_set_halign(b, GTK_ALIGN_FILL);
            if (GtkWidget *l = gtk_button_get_child(GTK_BUTTON(b)))
                gtk_widget_set_halign(l, GTK_ALIGN_START);
            onClick(b, [pop, key, oid] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                if (!key.empty())
                    app().openArtist(key);
                else
                    app().openArtistByOid(oid);
            });
            gtk_box_append(GTK_BOX(box), b);
        }
    }
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    gtk_popover_set_child(GTK_POPOVER(pop), sw);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

GtkWidget *trackRow(JsonObject *t, const TrackRowOptions &opts)
{
    App &a = app();
    GtkWidget *row = gtk_list_box_row_new();
    gtk_widget_add_css_class(row, "track-row");
    gtk_widget_set_name(row, "track-row");
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    gtk_widget_set_focusable(row, FALSE);   // the row holds buttons of its own (play, heart, more): Tab goes through them, not back to the row each time
    GtkWidget *box = hbox(sp::m);
    setMargins(box, sp::s, sp::s, sp::s, sp::m);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    const std::string selId = jstr(t, "oid");
    if (opts.activate || (opts.select && !selId.empty())) {
        Selection *sel = opts.select;
        auto act = opts.activate;
        auto *fn = new std::function<void()>([sel, selId, act] {
            if (sel && !selId.empty() && sel->ctrlClick(selId))   // Ctrl+click starts selecting
                return;
            if (sel && !selId.empty() && sel->on())   // selecting: a click picks the row instead of playing it
                sel->toggle(selId);
            else if (act)
                act();
        });
        g_object_set_data_full(G_OBJECT(row), "loom-activate", fn, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    }
    if (opts.select && !selId.empty()) {
        // Roon's multi-select: a check in front of the row while selecting; it takes the keyboard too (Space).
        GtkWidget *check = gtk_check_button_new();
        addClasses(check, {"selection-mode"});
        gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
        gtk_widget_set_name(check, "track-select");
        gtk_widget_set_visible(check, opts.select->on());
        g_object_set_data(G_OBJECT(check), "sel-follows-mode", GINT_TO_POINTER(1));
        gtk_accessible_update_property(GTK_ACCESSIBLE(check), GTK_ACCESSIBLE_PROPERTY_LABEL, ("Select " + jstr(t, "title")).c_str(), -1);
        opts.select->attach(check, [selId] { return selId; });
        gtk_box_append(GTK_BOX(box), check);
    }

    const std::string trackKey = jstr(t, "trackKey").empty() ? jstr(t, "key") : jstr(t, "trackKey");
    GtkWidget *lead = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(lead), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_valign(lead, GTK_ALIGN_CENTER);
    if (opts.showCover) {
        gtk_stack_add_named(GTK_STACK(lead), cover(jstr(t, "image"), 40), "idle");
        GtkWidget *ov = gtk_overlay_new();
        gtk_overlay_set_child(GTK_OVERLAY(ov), cover(jstr(t, "image"), 40));
        GtkWidget *dim = vbox(0);
        gtk_widget_add_css_class(dim, "cover-playing");
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), dim);
        GtkWidget *bars = nowPlayingBars();
        gtk_overlay_add_overlay(GTK_OVERLAY(ov), bars);
        gtk_stack_add_named(GTK_STACK(lead), ov, "playing");
    } else {
        GtkWidget *play = gtk_image_new_from_icon_name("media-playback-start-symbolic");
        gtk_widget_add_css_class(play, "track-play");
        gtk_widget_set_size_request(play, 24, 24);
        gtk_stack_add_named(GTK_STACK(lead), play, "idle");
        gtk_stack_add_named(GTK_STACK(lead), nowPlayingBars(), "playing");
    }
    gtk_box_append(GTK_BOX(box), lead);

    if (!opts.number.empty()) {
        GtkWidget *num = label(opts.number, {"dim-label", "numeric"}, 1.0f);
        gtk_widget_set_size_request(num, 36, -1);
        gtk_box_append(GTK_BOX(box), num);
    }

    GtkWidget *text = vbox(sp::xs);
    gtk_widget_set_hexpand(text, TRUE);
    gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
    GtkWidget *title = label(jstr(t, "title") + (opts.marks && jbool(t, "isLive") ? " Live" : ""), {"track-title"});
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_widget_set_hexpand(title, TRUE);
    if (opts.marks && (jbool(t, "isPick") || jbool(t, "hasLyrics") || jbool(t, "hasLrc"))) {
        GtkWidget *tl = hbox(sp::s);
        if (jbool(t, "isPick")) {
            GtkWidget *star = gtk_image_new_from_icon_name("starred-symbolic");
            gtk_widget_set_tooltip_text(star, "Track pick");
            gtk_widget_set_name(star, "track-pick");
            gtk_box_append(GTK_BOX(tl), star);
        }
        gtk_box_append(GTK_BOX(tl), title);
        if (jbool(t, "hasLyrics") || jbool(t, "hasLrc")) {
            GtkWidget *ly = gtk_image_new_from_icon_name("loom-lyrics-symbolic");
            gtk_widget_set_tooltip_text(ly, jbool(t, "hasLrc") ? "Synced lyrics" : "Lyrics");
            gtk_box_append(GTK_BOX(tl), ly);
        }
        gtk_box_append(GTK_BOX(text), tl);
    } else {
        gtk_box_append(GTK_BOX(text), title);
    }
    if (!opts.formatLine.empty()) {
        GtkWidget *f = label(opts.formatLine, {"dim-label", "caption-heading"});
        gtk_box_append(GTK_BOX(text), f);
    }
    if (!opts.placeLine.empty()) {
        GtkWidget *pl = label(opts.placeLine, {"dim-label", "caption"});
        gtk_widget_set_name(pl, "track-place");
        gtk_label_set_wrap(GTK_LABEL(pl), TRUE);
        gtk_label_set_xalign(GTK_LABEL(pl), 0.0f);
        gtk_box_append(GTK_BOX(text), pl);
    }
    bool anyCredit = false;
    for (const auto &[lbl, people] : opts.credits) {
        if (GtkWidget *cl = creditLine(people, lbl)) {
            gtk_widget_add_css_class(cl, "caption");
            gtk_box_append(GTK_BOX(text), cl);
            anyCredit = true;
        }
    }
    for (const auto &[lbl, items] : opts.links) {
        if (GtkWidget *cl = creditLine(items.first, lbl, items.second)) {
            if (items.second == "tag")
                tagLinksRemoveMenu(cl, items.first, jstr(t, "oid"));   // popup_remove_tag
            gtk_widget_add_css_class(cl, "caption");
            gtk_box_append(GTK_BOX(text), cl);
        }
    }
    if (!anyCredit && !opts.subtitle.empty()) {
        GtkWidget *sub = label(opts.subtitle, {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(sub), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(sub), 1);
        gtk_box_append(GTK_BOX(text), sub);
    }
    if (opts.showPlays && !jstr(t, "lastPlayed").empty()) {   // DT-24: "last played" next to the plays count
        GtkWidget *lp = label("Last played " + jstr(t, "lastPlayed"), {"dim-label", "caption"});
        gtk_widget_set_name(lp, "track-last-played");
        gtk_box_append(GTK_BOX(text), lp);
    }
    gtk_box_append(GTK_BOX(box), text);

    GtkWidget *end = hbox(sp::s);
    gtk_widget_set_valign(end, GTK_ALIGN_CENTER);
    if (opts.showRecordings) {
        const bool libOnly = a.store.pref("libraryCounts", false);
        const int count = int(jint(t, libOnly ? "libraryRecordings" : "recordings", 0));
        if (count > 1) {
            GtkWidget *rb = gtk_button_new();
            GtkWidget *rbox = hbox(sp::xs);
            gtk_box_append(GTK_BOX(rbox), gtk_image_new_from_icon_name(libOnly ? "folder-music-symbolic" : "media-optical-cd-audio-symbolic"));
            gtk_box_append(GTK_BOX(rbox), label(std::to_string(count), {"numeric"}));
            gtk_button_set_child(GTK_BUTTON(rb), rbox);
            addClasses(rb, {"flat", "pill-small", "recordings"});
            gtk_widget_set_tooltip_text(rb, (std::to_string(count) + (libOnly ? " recordings in your library" : " recordings")).c_str());
            const std::string work = jstr(t, "workId");
            onClick(rb, [work] { app().openWork(work); });
            gtk_widget_set_sensitive(rb, !work.empty());
            gtk_box_append(GTK_BOX(end), rb);
        }
    }
    const std::string oid = jstr(t, "oid");
    if (opts.creditsMenu)
        if (GtkWidget *cb = trackCreditsButton(t))
            gtk_box_append(GTK_BOX(end), cb);
    if (opts.showHeart && !oid.empty()) {
        // Roon's heart / ban toggle: favorite, then banned, then none (rows that carry `banned`)
        const bool fav = jbool(t, "favorite"), banned = jbool(t, "banned"), bans = jhas(t, "banned");
        GtkWidget *heart = heartButton(fav || banned, [oid, fav, banned, bans](bool) {
            const char *act = banned ? "unban" : fav ? (bans ? "ban" : "unfavorite") : "favorite";
            if (banned || (fav && bans))
                app().store.call("itemAction", J{{"kind", "track"}, {"oid", oid}, {"action", act}, {"args", J()}});
            else
                app().store.call("trackAction", J{{"oid", oid}, {"action", act}});
        }, true);
        gtk_widget_set_tooltip_text(heart, banned ? "Banned" : fav ? "Favorite" : "Add to favorites");
        if (banned)
            gtk_widget_add_css_class(heart, "error");
        gtk_box_append(GTK_BOX(end), heart);
    }
    std::string len = jstr(t, "trailing");
    if (len.empty() && jnum(t, "length") > 0)
        len = fmtTime(jnum(t, "length"));
    else if (len.empty())
        len = jstr(t, "length");
    if (!len.empty()) {
        GtkWidget *l = label(len, {"dim-label", "numeric"}, 1.0f);
        gtk_widget_set_size_request(l, 44, -1);
        gtk_box_append(GTK_BOX(end), l);
    }
    if (opts.showPlays) {
        GtkWidget *plays = hbox(sp::xs);
        gtk_widget_set_size_request(plays, 44, -1);
        gtk_widget_add_css_class(plays, "dim-label");
        GtkWidget *pi = gtk_image_new_from_icon_name("media-playback-start-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(pi), 12);
        gtk_box_append(GTK_BOX(plays), pi);
        gtk_box_append(GTK_BOX(plays), label(std::to_string(jint(t, "plays", 0)), {"caption", "numeric"}));
        const std::string lastPlayed = jstr(t, "lastPlayed");   // DT-24: Roon's last played date on the track row
        gtk_widget_set_tooltip_text(plays, lastPlayed.empty() ? "Plays" : ("Plays. Last played: " + lastPlayed + ".").c_str());
        gtk_box_append(GTK_BOX(end), plays);
    }
    if (!oid.empty()) {
        GtkWidget *more = iconButton("view-more-horizontal-symbolic", "More", {"flat", "circular"});
        gtk_widget_set_name(more, "track-more");
        J hint = opts.menuHint;
        hint.set("title", jstr(t, "title"));
        std::string by;
        for (guint i = 0; i < jlen(jarr(t, "performedBy")); ++i)
            by += (by.empty() ? "" : ", ") + jstr(jat(jarr(t, "performedBy"), i), "name");
        if (by.empty())
            by = jstr(t, "artist");
        if (!by.empty())
            hint.set("artist", by);   // for a share's text
        if (!opts.context.empty())
            hint.set("context", opts.context);
        if (!jstr(t, "image").empty())
            hint.set("image", jstr(t, "image"));
        onClick(more, [more, oid, hint] { openItemMenu(more, "track", oid, hint); });
        onContextMenu(row, [row, oid, hint](double x, double y) { openItemMenuAt(row, x, y, "track", oid, hint); });
        gtk_box_append(GTK_BOX(end), more);
    }
    gtk_box_append(GTK_BOX(box), end);

    auto update = [row, lead, trackKey] {
        const bool np = isNowPlaying(trackKey);
        gtk_stack_set_visible_child_name(GTK_STACK(lead), np ? "playing" : "idle");
        if (np)
            gtk_widget_add_css_class(row, "now-playing");
        else
            gtk_widget_remove_css_class(row, "now-playing");
    };
    a.store.watch(row, "nowPlayingInfo", update);
    return row;
}

// ============================================================================================
// play split
// ============================================================================================
// Roon's play button (pawmasher_menu): the category's actions from prop playActions (Settings > Play actions), the first
// one on the button, every one in the menu; "Queue (<time>)" with the queue's remaining time; with none, "No Play
// actions available" and the way to Settings.
namespace {
const char *playCategory(const std::string &kind)
{
    if (kind == "album" || kind == "albums")
        return "albums";
    if (kind == "playlist" || kind == "folder" || kind == "mix")
        return "playlists";
    if (kind == "artist" || kind == "composer")
        return "composers_artists";
    if (kind == "work")
        return "compositions";
    if (kind == "tag")
        return "tags";
    if (kind == "label")
        return "labels";
    return nullptr;
}
std::vector<std::string> playItems(const std::string &kind)
{
    std::vector<std::string> items;
    if (const char *cat = playCategory(kind)) {
        JsonArray *cats = jarr(app().store.propObj("playActions"), "categories");
        for (guint i = 0; i < jlen(cats); ++i)
            if (jstr(jat(cats, i), "id") == cat) {
                JsonArray *it = jarr(jat(cats, i), "items");
                for (guint k = 0; k < jlen(it); ++k)
                    items.push_back(jstrAt(it, k));
                // Roon drops Shuffle for performers that aren't local; the rest as the category says
                return items;
            }
    }
    if (kind == "album" || kind == "albums")
        return {"now", "shuffle", "next", "queue", "radio"};
    if (kind == "artist")
        return {"now", "radio"};
    if (kind == "work")
        return {"now", "next", "queue"};
    if (kind == "genre" || kind == "tag")
        return {"shuffle", "radio"};
    return {"now", "shuffle", "next", "queue"};
}
std::string playLabel(const std::string &how)
{
    if (how == "now")
        return "Play now";
    if (how == "next")
        return "Add next";
    if (how == "queue") {
        const gint64 rem = jint(app().store.propObj("queueInfo"), "lengthSecondsRemaining", 0);
        return rem > 0 ? "Queue (" + fmtTime(double(rem)) + ")" : "Queue";
    }
    if (how == "shuffle")
        return "Shuffle";
    if (how == "radio")
        return "Start radio";
    return how;
}
} // namespace

GtkWidget *playSplit(const std::string &kind, std::function<void(const std::string &)> play)
{
    GtkWidget *split = adw_split_button_new();
    gtk_widget_add_css_class(split, "suggested-action");
    gtk_widget_set_valign(split, GTK_ALIGN_CENTER);
    gtk_widget_set_name(split, "play-split");
    adw_split_button_set_dropdown_tooltip(ADW_SPLIT_BUTTON(split), "More play options");
    GSimpleActionGroup *group = g_simple_action_group_new();
    GSimpleAction *act = g_simple_action_new("play", G_VARIANT_TYPE_STRING);
    auto *fn = new std::function<void(const std::string &)>(play);
    g_signal_connect_data(act, "activate", cb(+[](GSimpleAction *, GVariant *param, gpointer ud) {
        const std::string how = g_variant_get_string(param, nullptr);
        if (how == "settings") {
            openSettings("general");
            return;
        }
        (*static_cast<std::function<void(const std::string &)> *>(ud))(how);
    }), fn, +[](gpointer p, GClosure *) { delete static_cast<std::function<void(const std::string &)> *>(p); }, GConnectFlags(0));
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(act));
    GSimpleAction *noop = g_simple_action_new("none", nullptr);
    g_simple_action_set_enabled(noop, FALSE);
    g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(noop));
    g_object_unref(noop);
    gtk_widget_insert_action_group(split, "split", G_ACTION_GROUP(group));
    g_object_unref(group);
    auto *first = new std::string;
    g_object_set_data_full(G_OBJECT(split), "first", first, +[](gpointer p) { delete static_cast<std::string *>(p); });
    auto build = [split, kind, first] {
        const std::vector<std::string> items = playItems(kind);
        GMenu *menu = g_menu_new();
        for (const std::string &how : items) {
            GMenuItem *it = g_menu_item_new(playLabel(how).c_str(), nullptr);
            g_menu_item_set_action_and_target_value(it, "split.play", g_variant_new_string(how.c_str()));
            g_menu_append_item(menu, it);
            g_object_unref(it);
        }
        if (items.empty()) {
            g_menu_append(menu, "No Play actions available", "split.none");
            GMenuItem *it = g_menu_item_new("Visit Settings to customize Play actions.", nullptr);
            g_menu_item_set_action_and_target_value(it, "split.play", g_variant_new_string("settings"));
            g_menu_append_item(menu, it);
            g_object_unref(it);
        }
        adw_split_button_set_menu_model(ADW_SPLIT_BUTTON(split), G_MENU_MODEL(menu));
        g_object_unref(menu);
        *first = items.empty() ? std::string() : items.front();
        adw_split_button_set_label(ADW_SPLIT_BUTTON(split), items.empty() ? "Play" : playLabel(items.front()).c_str());
    };
    app().store.watchMany(split, {"playActions", "queueInfo"}, build);
    onClick(split, [play, first] {
        if (first->empty())
            app().toast("No Play actions available - Please visit Settings to customize Play actions");
        else
            play(*first);
    });
    return split;
}

// ============================================================================================
// sort
// ============================================================================================
namespace {
struct SortOpt {
    std::string key, text, button;
    bool dir;
};
std::vector<SortOpt> builtinSorts(const std::string &page)
{
    if (page == "albums")
        return {{"artist", "Artist", "By artist", true}, {"most_played", "Most played", "By most played", true},
                {"added", "Date added", "By date added", true}, {"date", "Date", "By date", true},
                {"title", "Album title", "By album title", true}, {"random", "Random", "By random", false}};
    if (page == "artists")
        return {{"name", "Name", "By name", true}, {"most_played", "Most played", "By most played", true}, {"albums", "Album count", "By number of albums", true}};
    if (page == "composers")
        return {{"name", "Name", "By name", true}, {"works", "Number of compositions", "By number of compositions", true}, {"most_played", "Most played", "By most played", true}};
    if (page == "playlists")
        return {{"name", "Name", "By name", true}, {"tracks", "Track count", "By track count", true}, {"length", "Length", "By length", true}, {"modified", "Date modified", "By date modified", true}};
    if (page == "genres")
        return {{"albums", "Number of albums", "By number of albums", true}, {"name", "Name", "By name", true}};
    if (page == "tags")
        return {{"name", "Name", "By name", true}, {"created", "Date created", "By date created", true}, {"modified", "Date modified", "By date modified", true}};
    return {};
}
std::vector<SortOpt> sortsFor(const std::string &page)
{
    JsonArray *arr = jarr(app().store.propObj("sortOptionsAll"), page.c_str());
    if (jlen(arr) == 0)
        return builtinSorts(page);
    std::vector<SortOpt> out;
    for (guint i = 0; i < jlen(arr); ++i) {
        JsonObject *o = jat(arr, i);
        out.push_back({jstr(o, "key"), jstr(o, "text"), jstr(o, "button"), jbool(o, "dir", true)});
    }
    return out;
}
} // namespace

std::vector<std::pair<std::string, std::string>> sortOptionsFor(const std::string &page, std::vector<bool> *dirs)
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto &o : sortsFor(page)) {
        out.emplace_back(o.key, o.text);
        if (dirs)
            dirs->push_back(o.dir);
    }
    return out;
}

GtkWidget *sortButton(const std::string &page)
{
    GtkWidget *box = hbox(sp::s);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_always_show_arrow(GTK_MENU_BUTTON(mb), TRUE);
    gtk_widget_set_tooltip_text(mb, "Sort by");
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Sort by");
    gtk_widget_add_css_class(pop, "menu");
    GtkWidget *list = vbox(0);
    setMargins(list, sp::s);
    gtk_popover_set_child(GTK_POPOVER(pop), list);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    GtkWidget *dice = iconButton("loom-dice-symbolic", "Randomize again", {"flat", "circular"});
    gtk_widget_set_name(dice, "sort-randomize");
    // Roon's one-time tip on My Albums (popup_random_sort_albums_tip, registry random_sort_launch_tooltip_albums)
    if (page == "albums" && app().shot.out.empty() && !g_key_file_get_boolean(app().state, "tips", "randomSortAlbums", nullptr)) {
        g_key_file_set_boolean(app().state, "tips", "randomSortAlbums", TRUE);
        app().saveState();
        // GNOME shows a one-time hint as a toast: Roon's two lines, once the page is on screen
        g_idle_add_once(+[](gpointer) { app().toast("New random sort: Your collection, reshuffled every time!"); }, nullptr);
    }
    onClick(dice, [page] { app().store.call("chooseSort", J{{"page", page}, {"key", "random"}}); });
    gtk_box_append(GTK_BOX(box), mb);
    gtk_box_append(GTK_BOX(box), dice);

    auto rebuild = [mb, pop, list, dice, page] {
        const auto opts = sortsFor(page);
        JsonObject *cur = jobj(app().store.propObj("sorts"), page.c_str());
        std::string key = jstr(cur, "key");
        const bool asc = jbool(cur, "asc", true);
        const SortOpt *sel = nullptr;
        for (const auto &o : opts)
            if (o.key == key)
                sel = &o;
        if (!sel && !opts.empty()) {
            sel = &opts.front();
            key = sel->key;
        }
        gtk_menu_button_set_label(GTK_MENU_BUTTON(mb), sel ? (sel->button.empty() ? sel->text : sel->button).c_str() : "Sort");
        gtk_widget_set_visible(dice, sel && !sel->dir);
        clearChildren(list);
        GtkWidget *head = label("Sort by", {"heading"});
        setMargins(head, sp::s, sp::m, sp::s, sp::m);
        gtk_box_append(GTK_BOX(list), head);
        for (const auto &o : opts) {
            GtkWidget *b = gtk_button_new();
            gtk_widget_add_css_class(b, "flat");
            gtk_widget_add_css_class(b, "sort-row");
            GtkWidget *row = hbox(sp::m);
            GtkWidget *t = label(o.text);
            gtk_widget_set_hexpand(t, TRUE);
            gtk_box_append(GTK_BOX(row), t);
            if (o.key == key) {
                gtk_widget_add_css_class(t, "accent");
                gtk_widget_add_css_class(t, "heading");
                if (o.dir) {
                    GtkWidget *ic = gtk_image_new_from_icon_name(asc ? "view-sort-ascending-symbolic" : "view-sort-descending-symbolic");
                    gtk_widget_add_css_class(ic, "accent");
                    gtk_widget_set_tooltip_text(ic, asc ? "Ascending" : "Descending");
                    gtk_box_append(GTK_BOX(row), ic);
                } else {
                    gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name("object-select-symbolic"));
                }
            }
            gtk_button_set_child(GTK_BUTTON(b), row);
            const std::string k = o.key;
            onClick(b, [pop, page, k] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                app().store.call("chooseSort", J{{"page", page}, {"key", k}});
            });
            gtk_box_append(GTK_BOX(list), b);
        }
    };
    app().store.watchMany(box, {"sorts", "sortOptionsAll"}, rebuild);
    return box;
}

// ============================================================================================
// states
// ============================================================================================
GtkWidget *statusPage(const char *icon, const std::string &title, const std::string &description, const std::string &buttonLabel, std::function<void()> onButton)
{
    GtkWidget *sp = adw_status_page_new();
    if (icon)
        adw_status_page_set_icon_name(ADW_STATUS_PAGE(sp), icon);
    adw_status_page_set_title(ADW_STATUS_PAGE(sp), title.c_str());
    if (!description.empty())
        adw_status_page_set_description(ADW_STATUS_PAGE(sp), esc(description).c_str());
    if (!buttonLabel.empty() && onButton) {
        GtkWidget *b = gtk_button_new_with_label(buttonLabel.c_str());
        addClasses(b, {"pill", "suggested-action"});
        gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
        onClick(b, onButton);
        adw_status_page_set_child(ADW_STATUS_PAGE(sp), b);
    }
    gtk_widget_set_vexpand(sp, TRUE);
    return sp;
}

GtkWidget *spinnerPage()
{
    GtkWidget *s = adw_spinner_new();
    gtk_widget_set_size_request(s, 32, 32);
    gtk_widget_set_halign(s, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(s, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(s, TRUE);
    setMargins(s, 48);
    return s;
}

GtkWidget *stateStack(GtkWidget *content, GtkWidget *empty, GtkWidget *loading)
{
    GtkWidget *st = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(st), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_add_named(GTK_STACK(st), loading ? loading : spinnerPage(), "loading");
    gtk_stack_add_named(GTK_STACK(st), content, "content");
    if (empty)
        gtk_stack_add_named(GTK_STACK(st), empty, "empty");
    gtk_stack_set_visible_child_name(GTK_STACK(st), "loading");
    gtk_widget_set_vexpand(st, TRUE);
    return st;
}

void stateSet(GtkWidget *stack, const char *name)
{
    if (gtk_stack_get_child_by_name(GTK_STACK(stack), name))
        gtk_stack_set_visible_child_name(GTK_STACK(stack), name);
}

// ============================================================================================
// editorial
// ============================================================================================
namespace {
std::string mapHref(const std::string &h)
{
    if (!h.empty() && std::all_of(h.begin(), h.end(), [](unsigned char c) { return std::isdigit(c); }))
        return href("artist", h);
    if (hasPrefix(h, "//"))
        return "https:" + h;
    return h;
}
std::string inlineMd(const std::string &raw)
{
    static const std::regex img(R"(!\[[^\]]*\]\([^)]*\))");
    static const std::regex link(R"(\[([^\]]+)\]\(([^()\s]*(?:\([^()\s]*\)[^()\s]*)*)\))");
    std::string s = std::regex_replace(raw, img, "");
    std::vector<std::string> tokens;
    std::string out;
    size_t last = 0;
    for (auto it = std::sregex_iterator(s.begin(), s.end(), link); it != std::sregex_iterator(); ++it) {
        const auto &m = *it;
        out += esc(s.substr(last, size_t(m.position()) - last));
        tokens.push_back("<a href=\"" + esc(mapHref(m[2].str())) + "\">" + esc(m[1].str()) + "</a>");
        out += "\x01" + std::to_string(tokens.size() - 1) + "\x02";
        last = size_t(m.position() + m.length());
    }
    out += esc(s.substr(last));   // only the text: GLib escapes control characters too, the tokens' \x01 and \x02 included
    static const std::regex bold1(R"(\*\*([^*]+)\*\*)"), bold2(R"(__([^_]+)__)"), ital(R"((^|[^\w*])\*([^*\n]+)\*)"), code("`([^`]+)`");
    out = std::regex_replace(out, bold1, "<b>$1</b>");
    out = std::regex_replace(out, bold2, "<b>$1</b>");
    out = std::regex_replace(out, ital, "$1<i>$2</i>");
    out = std::regex_replace(out, code, "<tt>$1</tt>");
    static const std::regex tok("\x01(\\d+)\x02");
    std::string res;
    last = 0;
    for (auto it = std::sregex_iterator(out.begin(), out.end(), tok); it != std::sregex_iterator(); ++it) {
        const auto &m = *it;
        res += out.substr(last, size_t(m.position()) - last);
        const size_t idx = size_t(std::stoul(m[1].str()));
        res += idx < tokens.size() ? tokens[idx] : std::string();
        last = size_t(m.position() + m.length());
    }
    res += out.substr(last);
    return res;
}
std::vector<std::vector<std::string>> mdBlocks(const std::string &md)
{
    std::string s = std::regex_replace(md, std::regex("\r\n?"), "\n");
    std::vector<std::vector<std::string>> blocks;
    std::vector<std::string> buf;
    auto flush = [&] {
        if (!buf.empty()) {
            blocks.push_back(buf);
            buf.clear();
        }
    };
    static const std::regex heading(R"(^\s{0,3}#{1,6}\s+)");
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t nl = s.find('\n', pos);
        if (nl == std::string::npos)
            nl = s.size();
        std::string line = s.substr(pos, nl - pos);
        pos = nl + 1;
        if (line.find_first_not_of(" \t") == std::string::npos)
            flush();
        else if (std::regex_search(line, heading)) {
            flush();
            blocks.push_back({line});
        } else
            buf.push_back(line);
        if (nl == s.size())
            break;
    }
    flush();
    return blocks;
}
std::string trim(const std::string &s)
{
    const size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos)
        return {};
    const size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}
} // namespace

std::string markdownToPango(const std::string &md)
{
    static const std::regex hre(R"(^(#{1,6})\s+(.+?)\s*#*$)");
    static const std::regex li(R"(^\s*[-*+]\s+)");
    std::vector<std::string> parts;
    for (const auto &b : mdBlocks(md)) {
        std::smatch m;
        const std::string first = trim(b[0]);
        if (b.size() == 1 && std::regex_match(first, m, hre)) {
            parts.push_back("<b>" + std::string(m[1].length() <= 2 ? "<big>" : "") + inlineMd(m[2].str()) + (m[1].length() <= 2 ? "</big>" : "") + "</b>");
            continue;
        }
        bool list = std::all_of(b.begin(), b.end(), [](const std::string &l) { return std::regex_search(l, li); });
        std::string para;
        for (const auto &l : b) {
            std::string t = list ? "• " + inlineMd(std::regex_replace(l, li, "")) : inlineMd(trim(l));
            if (t.empty())
                continue;
            if (!para.empty())
                para += "\n";
            para += t;
        }
        if (!para.empty())
            parts.push_back(para);
    }
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i)
            out += "\n\n";
        out += parts[i];
    }
    return out;
}

static std::string leadParagraph(const std::string &md)
{
    for (const auto &b : mdBlocks(md)) {
        const std::string first = trim(b[0]);
        if (!first.empty() && first[0] == '#')
            continue;
        std::string joined;
        for (const auto &l : b)
            joined += (joined.empty() ? "" : "\n") + l;
        std::string stripped = std::regex_replace(joined, std::regex(R"(!\[[^\]]*\]\([^)]*\))"), "");
        if (trim(stripped).empty())
            continue;
        return stripped;
    }
    return {};
}

namespace {
struct EdState {
    std::vector<std::tuple<std::string, std::string, std::string>> srcs;   // text, source, author
    size_t cur = 0;
    bool open = false;
    GtkWidget *body = nullptr, *source = nullptr, *more = nullptr, *chips = nullptr;
    int blocks = 0;
};
void edShow(EdState *e)
{
    if (e->srcs.empty())
        return;
    const auto &[text, source, author] = e->srcs[std::min(e->cur, e->srcs.size() - 1)];
    const std::string md = e->open ? text : leadParagraph(text);
    // the text ends with "\n\n - " and the author (Roon's review / biography byline)
    linkLabelSet(e->body, markdownToPango(md) + (e->open && !author.empty() ? "\n\n - " + esc(author) : std::string()));
    gtk_label_set_lines(GTK_LABEL(e->body), e->open ? -1 : 4);
    gtk_label_set_ellipsize(GTK_LABEL(e->body), e->open ? PANGO_ELLIPSIZE_NONE : PANGO_ELLIPSIZE_END);
    gtk_label_set_text(GTK_LABEL(e->source), ("From " + source + (author.empty() ? "" : " · " + author)).c_str());
    gtk_button_set_label(GTK_BUTTON(e->more), e->open ? "Show less" : "Read more");
    gtk_widget_set_visible(e->chips, e->open && e->srcs.size() > 1);
}
} // namespace

GtkWidget *editorialCard(JsonArray *texts, const std::vector<std::pair<std::string, std::string>> &facts, bool narrow)
{
    auto *e = new EdState;
    for (guint i = 0; i < jlen(texts); ++i) {
        JsonObject *o = jat(texts, i);
        const std::string t = jstr(o, "text");
        if (t.empty())
            continue;
        // Roon's source picker names the source and its language
        std::string src = jstr(o, "source").empty() ? "Roon" : jstr(o, "source");
        if (!jstr(o, "language").empty())
            src += " " + jstr(o, "language");
        e->srcs.emplace_back(t, src, jstr(o, "author"));
    }
    bool anyFact = false;
    for (const auto &f : facts)
        anyFact = anyFact || !f.second.empty();
    if (e->srcs.empty() && !anyFact) {
        delete e;
        return nullptr;
    }

    GtkWidget *card = vbox(0);
    gtk_widget_add_css_class(card, "card");
    gtk_widget_add_css_class(card, "editorial");
    g_object_set_data_full(G_OBJECT(card), "ed", e, +[](gpointer p) { delete static_cast<EdState *>(p); });

    GtkWidget *row = gtk_box_new(narrow ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, narrow ? sp::l : sp::xl);
    setMargins(row, sp::l);
    gtk_box_append(GTK_BOX(card), row);

    if (!e->srcs.empty()) {
        GtkWidget *col = vbox(sp::s);
        gtk_widget_set_hexpand(col, TRUE);
        e->body = linkLabel("", {"editorial-body", "prose"});
        gtk_label_set_max_width_chars(GTK_LABEL(e->body), 1);
        gtk_label_set_selectable(GTK_LABEL(e->body), FALSE);
        gtk_box_append(GTK_BOX(col), e->body);
        e->chips = adw_toggle_group_new();
        gtk_widget_set_halign(e->chips, GTK_ALIGN_START);
        for (size_t i = 0; i < e->srcs.size(); ++i) {
            AdwToggle *t = adw_toggle_new();
            adw_toggle_set_label(t, std::get<1>(e->srcs[i]).c_str());
            adw_toggle_group_add(ADW_TOGGLE_GROUP(e->chips), t);
        }
        on(e->chips, "notify::active", [e] {
            e->cur = adw_toggle_group_get_active(ADW_TOGGLE_GROUP(e->chips));
            edShow(e);
        });
        GtkWidget *foot = hbox(sp::s);
        e->source = label("", {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(e->source), PANGO_ELLIPSIZE_END);
        gtk_widget_set_hexpand(e->source, TRUE);
        gtk_box_append(GTK_BOX(foot), e->source);
        e->more = gtk_button_new_with_label("Read more");
        gtk_widget_add_css_class(e->more, "flat");
        onClick(e->more, [e] {
            e->open = !e->open;
            edShow(e);
        });
        gtk_box_append(GTK_BOX(foot), e->more);
        gtk_box_append(GTK_BOX(col), foot);
        gtk_box_append(GTK_BOX(col), e->chips);
        gtk_box_append(GTK_BOX(row), col);
        edShow(e);
    }
    if (anyFact) {
        GtkWidget *grid = gtk_grid_new();
        gtk_grid_set_column_spacing(GTK_GRID(grid), sp::m);
        gtk_grid_set_row_spacing(GTK_GRID(grid), sp::s);
        if (!e->srcs.empty() && !narrow)
            gtk_widget_set_size_request(grid, 220, -1);
        gtk_widget_set_valign(grid, GTK_ALIGN_START);
        int r = 0;
        for (const auto &[k, val] : facts) {
            if (val.empty())
                continue;
            // the name and its value share a size and a top edge, so each row reads on one line
            GtkWidget *kl = label(k, {"dim-label"});
            gtk_widget_set_valign(kl, GTK_ALIGN_START);
            GtkWidget *vl = label(val, {});
            gtk_widget_set_valign(vl, GTK_ALIGN_START);
            gtk_label_set_ellipsize(GTK_LABEL(vl), PANGO_ELLIPSIZE_END);
            gtk_label_set_max_width_chars(GTK_LABEL(vl), 28);
            gtk_widget_set_tooltip_text(vl, val.c_str());
            gtk_grid_attach(GTK_GRID(grid), kl, 0, r, 1, 1);
            gtk_grid_attach(GTK_GRID(grid), vl, 1, r, 1, 1);
            ++r;
        }
        gtk_box_append(GTK_BOX(row), grid);
    }
    return card;
}

// ============================================================================================
// star rating
// ============================================================================================
namespace {
struct Stars {
    int value = 0, hover = 0, size = 22;
    std::function<void(int)> rate;
};

void starPath(cairo_t *cr, double cx, double cy, double r)
{
    const double inner = r * 0.46;
    for (int i = 0; i < 10; ++i) {
        const double a = -M_PI / 2 + i * M_PI / 5, rr = i % 2 ? inner : r;
        const double x = cx + rr * std::cos(a), y = cy + rr * std::sin(a);
        if (i == 0)
            cairo_move_to(cr, x, y);
        else
            cairo_line_to(cr, x, y);
    }
    cairo_close_path(cr);
}

int starAt(GtkWidget *w, double x)
{
    const double cell = double(gtk_widget_get_width(w)) / 5.0;
    const int i = std::clamp(int(x / cell), 0, 4);
    return 2 * i + ((x - i * cell) < cell / 2 ? 1 : 2);
}
} // namespace

GtkWidget *starRating(int value, std::function<void(int)> rate, int starSize)
{
    auto *s = new Stars{std::max(0, value), 0, starSize, std::move(rate)};
    GtkWidget *da = gtk_drawing_area_new();
    gtk_widget_add_css_class(da, "star-rating");
    gtk_widget_set_name(da, "album-rating");
    gtk_widget_set_size_request(da, starSize * 5 + 4, starSize + 2);
    gtk_widget_set_cursor_from_name(da, "pointer");
    gtk_widget_set_valign(da, GTK_ALIGN_CENTER);
    gtk_accessible_update_property(GTK_ACCESSIBLE(da), GTK_ACCESSIBLE_PROPERTY_LABEL, "Rating", -1);
    g_object_set_data_full(G_OBJECT(da), "stars", s, +[](gpointer p) { delete static_cast<Stars *>(p); });
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(da), +[](GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer ud) {
        auto *st = static_cast<Stars *>(ud);
        // the widget's CSS colour is the accent (style.cpp), so light, dark and the user's accent all follow
        GdkRGBA accent;
        gtk_widget_get_color(GTK_WIDGET(area), &accent);
        const GdkRGBA dim = accent;
        const double cell = double(w) / 5.0, r = std::min(cell, double(h)) / 2.0 - 1.0;
        const int shown = st->hover > 0 ? st->hover : st->value;
        for (int i = 0; i < 5; ++i) {
            const double cx = cell * i + cell / 2.0, cy = h / 2.0;
            // empty star: outline in the text colour at low alpha
            starPath(cr, cx, cy, r);
            cairo_set_source_rgba(cr, dim.red, dim.green, dim.blue, 0.30);
            cairo_set_line_width(cr, 1.4);
            cairo_stroke_preserve(cr);
            cairo_set_source_rgba(cr, dim.red, dim.green, dim.blue, 0.10);
            cairo_fill(cr);
            const int fill = std::clamp(shown - 2 * i, 0, 2);   // 0, half or full
            if (!fill)
                continue;
            cairo_save(cr);
            cairo_rectangle(cr, cx - cell / 2.0, 0, fill == 2 ? cell : cell / 2.0, h);
            cairo_clip(cr);
            starPath(cr, cx, cy, r);
            cairo_set_source_rgba(cr, accent.red, accent.green, accent.blue, accent.alpha * (st->hover > 0 ? 0.65 : 1.0));   // the CSS colour's own alpha too (.editorial-stars)
            cairo_fill(cr);
            cairo_restore(cr);
        }
    }, s, nullptr);
    GtkEventController *motion = gtk_event_controller_motion_new();
    g_signal_connect(motion, "motion", cb(+[](GtkEventControllerMotion *, double x, double, gpointer ud) {
        auto *da = GTK_WIDGET(ud);
        static_cast<Stars *>(g_object_get_data(G_OBJECT(da), "stars"))->hover = starAt(da, x);
        gtk_widget_queue_draw(da);
    }), da);
    g_signal_connect(motion, "leave", cb(+[](GtkEventControllerMotion *, gpointer ud) {
        auto *da = GTK_WIDGET(ud);
        static_cast<Stars *>(g_object_get_data(G_OBJECT(da), "stars"))->hover = 0;
        gtk_widget_queue_draw(da);
    }), da);
    gtk_widget_add_controller(da, motion);
    GtkGesture *click = gtk_gesture_click_new();
    gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), GDK_BUTTON_PRIMARY);
    g_signal_connect(click, "released", cb(+[](GtkGestureClick *, int, double x, double, gpointer ud) {
        auto *da = GTK_WIDGET(ud);
        auto *st = static_cast<Stars *>(g_object_get_data(G_OBJECT(da), "stars"));
        const int v = starAt(da, x);
        if (st->rate)
            st->rate(v == st->value ? 0 : v);
    }), da);
    gtk_widget_add_controller(da, GTK_EVENT_CONTROLLER(click));
    setStepAction(da, [da](const std::string &arg) {
        auto *st = static_cast<Stars *>(g_object_get_data(G_OBJECT(da), "stars"));
        const int v = std::clamp(std::atoi(arg.c_str()), 0, 10);
        if (st->rate)
            st->rate(v == st->value ? 0 : v);
    });
    return da;
}

void starRatingSet(GtkWidget *stars, int value)
{
    if (auto *s = static_cast<Stars *>(g_object_get_data(G_OBJECT(stars), "stars"))) {
        s->value = std::max(0, value);
        gtk_widget_queue_draw(stars);
        const std::string tip = value > 0 ? "Rating: " + std::to_string(value / 2) + (value % 2 ? ".5" : "") + " of 5" : "Rate this album";
        gtk_widget_set_tooltip_text(stars, tip.c_str());
    }
}

void setStepAction(GtkWidget *w, std::function<void(const std::string &)> fn)
{
    using F = std::function<void(const std::string &)>;
    g_object_set_data_full(G_OBJECT(w), "loom-step-action", new F(std::move(fn)), +[](gpointer p) { delete static_cast<F *>(p); });
}

bool runStepAction(GtkWidget *w, const std::string &arg)
{
    using F = std::function<void(const std::string &)>;
    if (auto *f = static_cast<F *>(g_object_get_data(G_OBJECT(w), "loom-step-action"))) {
        (*f)(arg);
        return true;
    }
    return false;
}

} // namespace loom::gtk
