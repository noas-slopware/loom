// loom-gtk: native GNOME frontend for Loom (GTK4 + libadwaita), talking to loomd over IPC v1.
// Screenshot CLI (renders without touching the Core): --page <id> [--key <k>] [--scroll <px>]
// [--delay <ms>] [--size <WxH>] [--dark] --screenshot <out.png>. --page nowplaying|queue|lyrics|credits opens the
// Now Playing sheet on that tab.
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <unistd.h>
#include "base/TestIsolation.h"
#include "app.h"
#include "arc.h"
#include "pages/browse.h"
#include "pages/focus.h"
#include "pages/pages.h"
#include "pages/settings.h"
#include "player.h"
#include "menus.h"
#include "selection.h"
#include "muse.h"
#include "shell.h"
#include "signalpath.h"
#include "wizards.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>

using namespace loom::gtk;

namespace {

// --key "<key>#<tab>": after the page opens, show that tab of its AdwViewStack.
std::string g_shotTab;

AdwViewStack *findTabStack(GtkWidget *w, const std::string &tab)
{
    if (!w)
        return nullptr;
    if (ADW_IS_VIEW_STACK(w) && adw_view_stack_get_child_by_name(ADW_VIEW_STACK(w), tab.c_str()))
        return ADW_VIEW_STACK(w);
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (AdwViewStack *s = findTabStack(c, tab))
            return s;
    return nullptr;
}

GtkScrolledWindow *findScroller(GtkWidget *w)
{
    if (!w || !gtk_widget_get_mapped(w))
        return nullptr;
    if (GTK_IS_SCROLLED_WINDOW(w)) {
        GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
        if (gtk_adjustment_get_upper(adj) > gtk_adjustment_get_page_size(adj) + 1)
            return GTK_SCROLLED_WINDOW(w);
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkScrolledWindow *s = findScroller(c))
            return s;
    return nullptr;
}

// LOOM_GTK_DEBUG_MIN=1: before the shot, list the widgets that ask for more width than the window.
void dumpWide(GtkWidget *w, int limit, int depth)
{
    int mn = 0, nat = 0;
    gtk_widget_measure(w, GTK_ORIENTATION_HORIZONTAL, -1, &mn, &nat, nullptr, nullptr);
    if (mn > limit) {
        const char *cls = "";
        char **classes = gtk_widget_get_css_classes(w);
        std::string all;
        for (char **c = classes; c && *c; ++c)
            all += std::string(".") + *c;
        g_strfreev(classes);
        g_printerr("%*s%s%s min=%d\n", depth, "", G_OBJECT_TYPE_NAME(w), all.c_str(), mn);
        (void)cls;
    }
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        dumpWide(c, limit, depth + 1);
}

GtkWidget *g_shotPop = nullptr;

// --key "<key>|open=<hook>": the page's own hook opens a popover or state after it is shown
// (pageShotHooks); the popover is saved next to the shot.
GtkWidget *findSearchEntry(GtkWidget *w)
{
    if (!w)
        return nullptr;
    if (GTK_IS_SEARCH_ENTRY(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *e = findSearchEntry(c))
            return e;
    return nullptr;
}

// Screenshot fixture "popmenu:<page>:<n>": open the n-th (0-based) menu button of that page.
GtkWidget *nthMenuButton(GtkWidget *w, int &n)
{
    if (!w)
        return nullptr;
    if (GTK_IS_MENU_BUTTON(w) && gtk_widget_get_mapped(w) && n-- == 0)
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *b = nthMenuButton(c, n))
            return b;
    return nullptr;
}

GtkWidget *openPopover(GtkWidget *w)
{
    if (!w)
        return nullptr;
    if (GTK_IS_POPOVER(w) && gtk_widget_get_visible(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *p = openPopover(c))
            return p;
    return nullptr;
}


// --- screenshots and scripted steps ------------------------------------------------------------
void saveWidgetPng(GtkWidget *w, GtkNative *native, const std::string &path)
{
    const int width = std::max(1, gtk_widget_get_width(w)), height = std::max(1, gtk_widget_get_height(w));
    GdkPaintable *paintable = gtk_widget_paintable_new(w);
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(paintable, snap, width, height);
    if (GskRenderNode *node = gtk_snapshot_free_to_node(snap)) {
        graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, float(width), float(height));
        if (GdkTexture *tex = gsk_renderer_render_texture(gtk_native_get_renderer(native), node, &bounds)) {
            gdk_texture_save_to_png(tex, path.c_str());
            g_object_unref(tex);
        }
        gsk_render_node_unref(node);
    }
    g_object_unref(paintable);
}

// The window plus, next to it, any open popover (its own surface).
void saveShot(App &a, const std::string &path, GtkWidget *popHint)
{
    saveWidgetPng(GTK_WIDGET(a.win), GTK_NATIVE(a.win), path);
    GtkWidget *pop = popHint && gtk_widget_get_visible(popHint) ? popHint : openPopover(GTK_WIDGET(a.win));
    if (pop && gtk_widget_get_visible(pop))
        saveWidgetPng(pop, GTK_NATIVE(pop), path.substr(0, path.size() - 4) + "-popover.png");
}

// The first widget with that name; one that is on screen wins over one on a page hidden behind it in the navigation stack.
GtkWidget *findNamedIn(GtkWidget *w, const std::string &name, bool mappedOnly)
{
    if (!w)
        return nullptr;
    if (name == gtk_widget_get_name(w) && (!mappedOnly || gtk_widget_get_mapped(w)))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findNamedIn(c, name, mappedOnly))
            return f;
    return nullptr;
}

GtkWidget *findNamed(GtkWidget *w, const std::string &name)
{
    GtkWidget *f = findNamedIn(w, name, true);
    return f ? f : findNamedIn(w, name, false);
}

GtkWidget *findType(GtkWidget *w, GType type)
{
    if (!w)
        return nullptr;
    if (G_TYPE_CHECK_INSTANCE_TYPE(w, type))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findType(c, type))
            return f;
    return nullptr;
}

void emitGesture(GtkWidget *w, bool longPress)
{
    GListModel *ctl = gtk_widget_observe_controllers(w);
    const double x = gtk_widget_get_width(w) / 2.0, y = gtk_widget_get_height(w) / 2.0;
    for (guint i = 0; i < g_list_model_get_n_items(ctl); ++i) {
        GObject *o = G_OBJECT(g_list_model_get_item(ctl, i));
        if (longPress && GTK_IS_GESTURE_LONG_PRESS(o))
            g_signal_emit_by_name(o, "pressed", x, y);
        else if (!longPress && GTK_IS_GESTURE_CLICK(o) && gtk_gesture_single_get_button(GTK_GESTURE_SINGLE(o)) == GDK_BUTTON_SECONDARY)
            g_signal_emit_by_name(o, "pressed", 1, x, y);
        g_object_unref(o);
    }
    g_object_unref(ctl);
}

// --steps "click:name;secondary:name;long:name;text:name=value;spin:name=value;combo:name=index;
//          scroll:name;wait:ms;shot:tag": runs one step every 700 ms (wait adds more), widgets are
// found by gtk_widget_set_name. shot:tag saves <out>-<tag>.png (+ -popover.png when one is open).
// step "tree:<name>": prints the widget tree under the named widget (type, css name, name, mapped, size).
void dumpTree(GtkWidget *w, int depth, int maxDepth)
{
    if (!w || depth > maxDepth)
        return;
    graphene_rect_t b;
    GtkWidget *root = GTK_WIDGET(gtk_widget_get_root(w));
    if (!root || !gtk_widget_compute_bounds(w, root, &b))
        b = GRAPHENE_RECT_INIT(0, 0, 0, 0);
    g_printerr("%*s%s '%s' %s%s [%.0f,%.0f %.0fx%.0f]\n", depth * 2, "", G_OBJECT_TYPE_NAME(w), gtk_widget_get_name(w), gtk_widget_get_mapped(w) ? "mapped" : "-",
               gtk_widget_get_visible(w) ? "" : " hidden", b.origin.x, b.origin.y, b.size.width, b.size.height);
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        dumpTree(c, depth + 1, maxDepth);
}


// --- keyboard walk (steps "tab" / "stab" / "ret"): moves the focus the way Tab does and prints where it landed -------------------
static bool gtk_widget_grab_focus_ok(GtkWidget *w) { return gtk_widget_grab_focus(w); }

GtkWidget *walkRoot(App *a, bool *inDialog)
{
    AdwDialog *d = adw_application_window_get_visible_dialog(a->win);
    *inDialog = d != nullptr;
    return GTK_WIDGET(a->win);   // Tab goes through the window, as the real key does
}

GtkWidget *walkFocus(App *a, bool inDialog)
{
    if (inDialog)
        if (AdwDialog *d = adw_application_window_get_visible_dialog(a->win))
            return adw_dialog_get_focus(d);
    return gtk_window_get_focus(GTK_WINDOW(a->win));
}

std::string describeFocus(GtkWidget *w)
{
    if (!w)
        return "(nothing)";
    std::string out = G_OBJECT_TYPE_NAME(w);
    if (*gtk_widget_get_name(w) && std::string(gtk_widget_get_name(w)) != G_OBJECT_TYPE_NAME(w))
        out += " '" + std::string(gtk_widget_get_name(w)) + "'";
    // a human label: the button's own text or the first label/tooltip nearby
    std::string text;
    if (GTK_IS_BUTTON(w) && gtk_button_get_label(GTK_BUTTON(w)))
        text = gtk_button_get_label(GTK_BUTTON(w));
    if (text.empty() && GTK_IS_BUTTON(w) && gtk_button_get_icon_name(GTK_BUTTON(w)))
        text = std::string("icon:") + gtk_button_get_icon_name(GTK_BUTTON(w));
    if (text.empty())
        if (const char *tip = gtk_widget_get_tooltip_text(w))
            text = std::string("tip:") + tip;
    for (GtkWidget *p = w; text.empty() && p && p != GTK_WIDGET(gtk_widget_get_root(w)); p = gtk_widget_get_parent(p)) {
        if (ADW_IS_PREFERENCES_ROW(p))
            text = std::string("row:") + adw_preferences_row_get_title(ADW_PREFERENCES_ROW(p));
        else if (GTK_IS_LABEL(p))
            text = std::string("label:") + gtk_label_get_text(GTK_LABEL(p));
    }
    for (GtkWidget *p = gtk_widget_get_parent(w); text.empty() && p; p = gtk_widget_get_parent(p))
        if (ADW_IS_PREFERENCES_ROW(p)) {
            text = std::string("row:") + adw_preferences_row_get_title(ADW_PREFERENCES_ROW(p));
            break;
        }
    if (text.empty()) {   // the first label inside (a cell, a tile)
        std::function<std::string(GtkWidget *)> firstLabel = [&firstLabel](GtkWidget *x) -> std::string {
            if (GTK_IS_LABEL(x) && *gtk_label_get_text(GTK_LABEL(x)))
                return gtk_label_get_text(GTK_LABEL(x));
            for (GtkWidget *c = gtk_widget_get_first_child(x); c; c = gtk_widget_get_next_sibling(c))
                if (std::string t = firstLabel(c); !t.empty())
                    return t;
            return {};
        };
        if (std::string t = firstLabel(w); !t.empty())
            text = "contains:" + t;
    }
    if (!text.empty())
        out += " [" + text.substr(0, 48) + "]";
    for (GtkWidget *p = w; p; p = gtk_widget_get_parent(p))
        if (std::string(G_OBJECT_TYPE_NAME(p)) == "GtkColumnViewRowWidget" || std::string(G_OBJECT_TYPE_NAME(p)) == "GtkGridViewChild") {
            graphene_rect_t b;
            if (gtk_widget_compute_bounds(p, GTK_WIDGET(gtk_widget_get_root(w)), &b))
                out += std::string("  {") + (G_OBJECT_TYPE_NAME(p)[3] == 'C' ? "row" : "cell") + " x=" + std::to_string(int(b.origin.x)) + " y=" + std::to_string(int(b.origin.y)) + "}";
            break;
        }
    if (!gtk_widget_get_mapped(w) || !gtk_widget_is_drawable(w))
        out += "  !!INVISIBLE";
    return out;
}

std::vector<std::string> g_steps;
size_t g_stepAt = 0;

gboolean finishShot(gpointer u);

gboolean runStep(gpointer u)
{
    auto *a = static_cast<App *>(u);
    if (g_stepAt >= g_steps.size()) {
        if (!a->shot.out.empty())
            g_timeout_add(900, finishShot, a);
        return G_SOURCE_REMOVE;
    }
    const std::string st = g_steps[g_stepAt++];
    const size_t c = st.find(':');
    const std::string op = st.substr(0, c), arg = c == std::string::npos ? "" : st.substr(c + 1);
    const size_t eq = arg.find('=');
    const std::string name = arg.substr(0, eq), val = eq == std::string::npos ? "" : arg.substr(eq + 1);
    guint next = 700;
    if (op == "wait") {
        next = guint(std::max(100, std::atoi(arg.c_str())));
    } else if (op == "menu") {
        // menu:<kind>:<oid>:<context>:<scenario>  an item menu at a fixed point of the window (the mock's scenario picks its facts)
        std::vector<std::string> f;
        for (size_t at = 0; at <= arg.size();) {
            size_t colon = arg.find(':', at);
            if (colon == std::string::npos)
                colon = arg.size();
            f.push_back(arg.substr(at, colon - at));
            at = colon + 1;
        }
        f.resize(5);
        J hint{{"context", f[2]}, {"scenario", f[3]}};
        if (f[4] == "x")
            hint.set("tagOid", "7");
        if (f[4] == "shared" || f[4] == "mine")
            hint.set("shared", f[4] == "shared");   // a tag row: who owns it
        if (std::getenv("LOOM_MENU_NOPT")) openItemMenu(GTK_WIDGET(a->player->bottomBar()), f[0], f[1], hint); else
        openItemMenuAt(GTK_WIDGET(a->win), 480, std::getenv("LOOM_MENU_Y") ? std::atoi(std::getenv("LOOM_MENU_Y")) : 140, f[0], f[1], hint);
    } else if (op == "queuerow") {
        openQueueRowMenu(GTK_WIDGET(a->win), 200, 140, "52686002", arg == "now", true, "44335");
    } else if (op == "respond") {
        // respond:<id>  answers the open AdwAlertDialog as a click on that response would
        if (AdwDialog *d = adw_application_window_get_visible_dialog(a->win); d && ADW_IS_ALERT_DIALOG(d)) {
            g_signal_emit_by_name(d, "response", arg.c_str());
            adw_dialog_force_close(d);
        } else {
            g_printerr("step %s: no alert dialog\n", st.c_str());
        }
    } else if (op == "hook") {
        // hook:<name>  runs a page's screenshot hook (pageShotHooks) as a step, so a shot after a wait sees it settled
        auto it = pageShotHooks().find(arg);
        if (it != pageShotHooks().end())
            g_shotPop = it->second();
        else
            g_printerr("step %s: no hook\n", st.c_str());
    } else if (op == "gallery") {
        openAlbumImages(arg.empty() ? "1" : arg);
    } else if (op == "closedialog") {
        // closedialog  closes the open dialog the way its close button does (the "closed" handlers run)
        if (AdwDialog *d = adw_application_window_get_visible_dialog(a->win))
            adw_dialog_close(d);
        else
            g_printerr("step %s: no dialog\n", st.c_str());
    } else if (op == "selectfirst") {
        // selectfirst:<n>  ticks the first n items of the list that is in select mode (the bar's count and buttons follow)
        if (Selection *sel = Selection::active(); sel && sel->allIds) {
            const std::vector<std::string> all = sel->allIds();
            for (size_t i = 0; i < all.size() && i < size_t(std::max(0, std::atoi(arg.c_str()))); ++i)
                sel->set(all[i], true);
        } else {
            g_printerr("step %s: no selection is on\n", st.c_str());
        }
    } else if (op == "multiedit") {
        // multiedit:<kind>:<n>  opens the multi editor for the first n items of the list in select mode (a phone has no Edit... entry)
        const size_t colon = arg.find(':');
        const std::string kind = arg.substr(0, colon);
        const int n = colon == std::string::npos ? 3 : std::atoi(arg.c_str() + colon + 1);
        if (Selection *sel = Selection::active(); sel && sel->allIds) {
            std::vector<std::string> v = sel->allIds();
            v.resize(size_t(std::min<int>(n, int(v.size()))));
            openMultiEditor(kind, J{{"kind", kind}, {"oids", Jv::strings(v)}});
        } else {
            g_printerr("step %s: no selection is on\n", st.c_str());
        }
    } else if (op == "mergedlg") {
        // mergedlg:<kind>  Merge on the list in select mode (a phone has no Merge button)
        if (Selection *sel = Selection::active()) {
            J b{{"kind", arg}, {"label", arg == "work" ? "Merge compositions" : arg == "composer" ? "Merge composers" : "Merge artists"}};
            selectionMerge(*sel, b.obj());
        } else {
            g_printerr("step %s: no selection is on\n", st.c_str());
        }
    } else if (op == "deselect") {
        // deselect:<i>  unticks the i-th loaded item (0-based) of the list in select mode (after Select all: it goes into `except`)
        if (Selection *sel = Selection::active(); sel && sel->allIds) {
            const std::vector<std::string> all = sel->allIds();
            const size_t i = size_t(std::max(0, std::atoi(arg.c_str())));
            if (i < all.size())
                sel->set(all[i], false);
        } else {
            g_printerr("step %s: no selection is on\n", st.c_str());
        }
    } else if (op == "selectall") {
        if (Selection *sel = Selection::active())
            sel->selectAll();
        else
            g_printerr("step %s: no selection is on\n", st.c_str());
    } else if (op == "respond") {
        // answers the open AdwAlertDialog with response id <arg> and closes it
        if (GtkWidget *d = findType(GTK_WIDGET(a->win), ADW_TYPE_ALERT_DIALOG)) {
            g_signal_emit_by_name(d, "response", arg.c_str());
            adw_dialog_force_close(ADW_DIALOG(d));
        } else {
            g_printerr("step %s: no alert dialog\n", st.c_str());
        }
    } else if (op == "drag") {
        // drag:<name>=x,y,dx,dy (fractions of the widget): a whole drag gesture in one step
        GtkWidget *w = findNamed(GTK_WIDGET(a->win), name);
        double v[4] = {0, 0, 0, 0};
        std::sscanf(val.c_str(), "%lf,%lf,%lf,%lf", &v[0], &v[1], &v[2], &v[3]);
        if (w) {
            GListModel *ctl = gtk_widget_observe_controllers(w);
            const double W = gtk_widget_get_width(w), H = gtk_widget_get_height(w);
            for (guint i = 0; i < g_list_model_get_n_items(ctl); ++i) {
                GObject *o = G_OBJECT(g_list_model_get_item(ctl, i));
                if (GTK_IS_GESTURE_DRAG(o)) {
                    g_signal_emit_by_name(o, "drag-begin", v[0] * W, v[1] * H);
                    g_signal_emit_by_name(o, "drag-update", v[2] * W, v[3] * H);
                    g_signal_emit_by_name(o, "drag-end", v[2] * W, v[3] * H);
                }
                g_object_unref(o);
            }
            g_object_unref(ctl);
        }
    } else if (op == "chain") {
        // chain  lists every focusable, mapped widget under the open dialog (or the window), in tree order
        bool dlg = false;
        GtkWidget *root = walkRoot(a, &dlg);
        if (AdwDialog *d = adw_application_window_get_visible_dialog(a->win))
            root = GTK_WIDGET(d);
        int n = 0;
        std::function<void(GtkWidget *)> walk = [&](GtkWidget *w) {
            if (gtk_widget_get_focusable(w) && gtk_widget_get_mapped(w) && gtk_widget_get_sensitive(w)) {
                graphene_rect_t b;
                const bool ok = gtk_widget_compute_bounds(w, GTK_WIDGET(a->win), &b);
                g_printerr("CHAIN %2d %s  (y=%d)\n", ++n, describeFocus(w).c_str(), ok ? int(b.origin.y) : -1);
            }
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                walk(c);
        };
        walk(root);
    } else if (op == "focus") {
        // focus  prints where the keyboard focus is (and its row, for a ColumnView cell)
        bool dlg = false;
        walkRoot(a, &dlg);
        GtkWidget *f = walkFocus(a, dlg);
        std::string extra;
        for (GtkWidget *p = f; p; p = gtk_widget_get_parent(p))
            if (std::string(G_OBJECT_TYPE_NAME(p)) == "GtkColumnViewRowWidget") {
                int y = 0;
                graphene_rect_t b;
                if (gtk_widget_compute_bounds(p, GTK_WIDGET(a->win), &b))
                    y = int(b.origin.y);
                extra = "  [table row at y=" + std::to_string(y) + "]";
            }
        g_printerr("FOCUS %s: %s%s\n", dlg ? "dialog" : "window", describeFocus(f).c_str(), extra.c_str());
    } else if (op == "walk") {
        // walk:<n>[,s]  presses Tab n times (Shift+Tab with ",s"), printing the focus after each press
        const int n = std::max(1, std::atoi(arg.c_str()));
        const bool back = arg.find(",s") != std::string::npos;
        GtkDirectionType dir = back ? GTK_DIR_TAB_BACKWARD : GTK_DIR_TAB_FORWARD;
        if (arg.find(",r") != std::string::npos) dir = GTK_DIR_RIGHT;
        if (arg.find(",l") != std::string::npos) dir = GTK_DIR_LEFT;
        if (arg.find(",d") != std::string::npos) dir = GTK_DIR_DOWN;
        if (arg.find(",u") != std::string::npos) dir = GTK_DIR_UP;
        bool dlg = false;
        GtkWidget *root = walkRoot(a, &dlg);
        g_printerr("WALK %s start: %s\n", dlg ? "dialog" : "window", describeFocus(walkFocus(a, dlg)).c_str());
        for (int i = 1; i <= n; ++i) {
            // the key binding itself: Tab on a GtkWindow emits "move-focus"
            g_signal_emit_by_name(root, "move-focus", dir);
            GtkWidget *wf = gtk_window_get_focus(GTK_WINDOW(a->win));
            GtkWidget *df = walkFocus(a, dlg);
            g_printerr("WALK %2d: %s%s\n", i, describeFocus(df).c_str(), df != wf ? ("   (window focus: " + describeFocus(wf) + ")").c_str() : "");
        }
    } else if (op == "grab") {
        // grab:<name>  puts the focus on the first widget with that name
        bool dlg = false;
        walkRoot(a, &dlg);
        GtkWidget *w = findNamed(GTK_WIDGET(a->win), arg);
        const bool ok = w && gtk_widget_grab_focus_ok(w);
        for (GtkWidget *p = w; p; p = gtk_widget_get_parent(p))
            g_printerr("  chain %s can_focus=%d focusable=%d sensitive=%d child_visible=%d\n", G_OBJECT_TYPE_NAME(p), gtk_widget_get_can_focus(p), gtk_widget_get_focusable(p),
                       gtk_widget_get_sensitive(p), gtk_widget_get_child_visible(p));
        g_printerr("GRAB %s: %s -> %s\n", arg.c_str(), ok ? "ok" : "refused", describeFocus(walkFocus(a, dlg)).c_str());
    } else if (op == "into") {
        // into:<name>  gtk_widget_child_focus on the PARENT of the named widget (does Tab enter that container?)
        bool dlg = false;
        walkRoot(a, &dlg);
        GtkWidget *w = findNamed(GTK_WIDGET(a->win), arg);
        GtkWidget *p = w ? gtk_widget_get_parent(w) : nullptr;
        const bool moved = p && gtk_widget_child_focus(p, GTK_DIR_TAB_FORWARD);
        g_printerr("INTO %s parent=%s moved=%d -> %s\n", arg.c_str(), p ? G_OBJECT_TYPE_NAME(p) : "-", moved, describeFocus(walkFocus(a, dlg)).c_str());
    } else if (op == "ret") {
        // ret  activates the focused widget the way Enter would
        bool dlg = false;
        walkRoot(a, &dlg);
        GtkWidget *f = walkFocus(a, dlg);
        g_printerr("RET on %s\n", describeFocus(f).c_str());
        if (f && GTK_IS_BUTTON(f))
            g_signal_emit_by_name(f, "clicked");
        else if (f) {
            GListModel *ctl = gtk_widget_observe_controllers(f);
            for (guint i = 0; i < g_list_model_get_n_items(ctl); ++i) {
                GObject *o = G_OBJECT(g_list_model_get_item(ctl, i));
                if (GTK_IS_EVENT_CONTROLLER_KEY(o)) {
                    gboolean handled = FALSE;
                    g_signal_emit_by_name(o, "key-pressed", guint(GDK_KEY_Return), guint(0), GdkModifierType(0), &handled);
                }
                g_object_unref(o);
            }
            g_object_unref(ctl);
            if (!gtk_widget_activate(f))
                g_printerr("RET: nothing activated\n");
        }
    } else if (op == "tab") {
        // tab:<name> shows that tab of the AdwViewStack on the page (or in the open dialog)
        GtkWidget *root = GTK_WIDGET(adw_navigation_view_get_visible_page(a->nav));
        AdwViewStack *s = findTabStack(GTK_WIDGET(a->win), arg);
        if (!s)
            s = findTabStack(root, arg);
        if (s)
            adw_view_stack_set_visible_child_name(s, arg.c_str());
        else
            g_printerr("step %s: no tab %s\n", st.c_str(), arg.c_str());
    } else if (op == "key") {
        if (!runShortcut(arg))
            g_printerr("step %s: no shortcut %s\n", st.c_str(), arg.c_str());
    } else if (op == "gaction") {   // gaction:<name> runs an app action (new-playlist, add-bookmark, ...)
        g_action_group_activate_action(G_ACTION_GROUP(a->gapp), arg.c_str(), nullptr);
    } else if (op == "popdown") {
        if (GtkWidget *p = openPopover(GTK_WIDGET(a->win)))
            gtk_popover_popdown(GTK_POPOVER(p));
    } else if (op == "close") {
        // closes the topmost dialog (the first AdwDialog found under the window)
        if (GtkWidget *d = findType(GTK_WIDGET(a->win), ADW_TYPE_DIALOG))
            adw_dialog_force_close(ADW_DIALOG(d));
    } else if (op == "shot") {
        std::string out = a->shot.out;
        saveShot(*a, out.substr(0, out.size() - 4) + "-" + arg + ".png", g_shotPop);
    } else {
        GtkWidget *w = findNamed(GTK_WIDGET(a->win), name);
        if (!w) {
            g_printerr("step %s: no widget named %s\n", st.c_str(), name.c_str());
        } else if (op == "popup") {   // popup:<name>  opens the dropdown of a split button or menu button
            if (ADW_IS_SPLIT_BUTTON(w))
                adw_split_button_popup(ADW_SPLIT_BUTTON(w));
            else if (GTK_IS_MENU_BUTTON(w))
                gtk_menu_button_popup(GTK_MENU_BUTTON(w));
        } else if (op == "ctrlclick") {   // ctrlclick:<name>  a click on a row or cell with Ctrl held
            selectionTestCtrl(true);
            auto *fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(w), "activate-fn"));
            if (!fn)
                fn = static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(w), "loom-activate"));
            if (fn)
                (*fn)();
            else
                g_printerr("step %s: widget has no activate function\n", st.c_str());
            selectionTestCtrl(false);
        } else if (op == "click") {
            if (ADW_IS_SPLIT_BUTTON(w))
                g_signal_emit_by_name(w, "clicked");
            else if (GTK_IS_MENU_BUTTON(w))
                gtk_menu_button_popup(GTK_MENU_BUTTON(w));
            else if (GTK_IS_SWITCH(w))
                gtk_switch_set_active(GTK_SWITCH(w), !gtk_switch_get_active(GTK_SWITCH(w)));
            else if (GTK_IS_CHECK_BUTTON(w))
                gtk_check_button_set_active(GTK_CHECK_BUTTON(w), !gtk_check_button_get_active(GTK_CHECK_BUTTON(w)));
            else if (ADW_IS_ENTRY_ROW(w))
                g_signal_emit_by_name(w, "apply");   // an entry row with an apply button: Enter
            else if (GTK_IS_BUTTON(w) && !GTK_IS_TOGGLE_BUTTON(w))
                g_signal_emit_by_name(w, "clicked");   // works for buttons inside a collapsed expander too
            else if (!gtk_widget_activate(w))
                g_signal_emit_by_name(w, "clicked");
        } else if (op == "action") {
            // action:<widget>=<action name>|<string parameter>: activates a GAction of that widget (menu items of a split button)
            const size_t bar = val.find('|');
            const std::string an = val.substr(0, bar);
            if (!gtk_widget_activate_action(w, an.c_str(), bar == std::string::npos ? nullptr : "s", bar == std::string::npos ? nullptr : val.substr(bar + 1).c_str()))
                g_printerr("step %s: action failed\n", st.c_str());
        } else if (op == "tree") {
            dumpTree(w, 0, std::max(2, std::atoi(val.c_str())));
        } else if (op == "act") {
            if (!runStepAction(w, val))
                g_printerr("step %s: widget has no step action\n", st.c_str());
        } else if (op == "secondary") {
            emitGesture(w, false);
        } else if (op == "long") {
            emitGesture(w, true);
        } else if (op == "text") {
            gtk_editable_set_text(GTK_EDITABLE(w), val.c_str());
        } else if (op == "spin") {
            if (ADW_IS_SPIN_ROW(w))
                adw_spin_row_set_value(ADW_SPIN_ROW(w), std::atof(val.c_str()));
            else if (GTK_IS_SPIN_BUTTON(w))
                gtk_spin_button_set_value(GTK_SPIN_BUTTON(w), std::atof(val.c_str()));
        } else if (op == "combo") {
            if (ADW_IS_COMBO_ROW(w))
                adw_combo_row_set_selected(ADW_COMBO_ROW(w), guint(std::atoi(val.c_str())));
            else if (GTK_IS_DROP_DOWN(w))
                gtk_drop_down_set_selected(GTK_DROP_DOWN(w), guint(std::atoi(val.c_str())));
        } else if (op == "scroll") {
            if (GtkScrolledWindow *sw = findScroller(w))
                gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(sw), std::atof(val.c_str()));
        }
    }
    g_timeout_add(next, runStep, a);
    return G_SOURCE_REMOVE;
}

// LOOM_GTK_FRAMES=1: CPU time of every frame (frame clock update to after-paint), summarised at exit.
struct FrameStats {
    gint64 begin = 0, layoutAt = 0, paintAt = 0;
    int frames = 0, over8 = 0, over16 = 0;
    double total = 0, worst = 0;
} g_frames;

void watchFrames(App &a)
{
    GdkFrameClock *fc = gtk_widget_get_frame_clock(GTK_WIDGET(a.win));
    if (!fc)
        return;
    g_signal_connect(fc, "update", cb(+[](GdkFrameClock *, gpointer) { g_frames.begin = g_get_monotonic_time(); }), nullptr);
    g_signal_connect(fc, "layout", cb(+[](GdkFrameClock *, gpointer) { g_frames.layoutAt = g_get_monotonic_time(); }), nullptr);
    g_signal_connect(fc, "paint", cb(+[](GdkFrameClock *, gpointer) { g_frames.paintAt = g_get_monotonic_time(); }), nullptr);
    g_signal_connect(fc, "after-paint", cb(+[](GdkFrameClock *, gpointer) {
        const double ms = (g_get_monotonic_time() - g_frames.begin) / 1000.0;
        if (ms > 30 && std::getenv("LOOM_GTK_FRAMES")) {
            timespec ts;
            clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
            g_printerr("slow frame %.0f ms (update %.0f layout %.0f paint %.0f; frame %d, process CPU %.0f ms)\n", ms, (g_frames.layoutAt - g_frames.begin) / 1000.0,
                       (g_frames.paintAt - g_frames.layoutAt) / 1000.0, (g_get_monotonic_time() - g_frames.paintAt) / 1000.0, g_frames.frames, ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6);
        }
        ++g_frames.frames;
        g_frames.total += ms;
        g_frames.worst = std::max(g_frames.worst, ms);
        g_frames.over8 += ms > 8;
        g_frames.over16 += ms > 16;
    }), nullptr);
}

gboolean finishShot(gpointer u)
{
    auto *a = static_cast<App *>(u);
    GtkWidget *w = GTK_WIDGET(a->win);
    if (std::getenv("LOOM_GTK_FRAMES"))
        g_printerr("frames: n=%d total=%.0fms avg=%.2fms worst=%.1fms >8ms=%d >16ms=%d\n", g_frames.frames, g_frames.total,
                   g_frames.frames ? g_frames.total / g_frames.frames : 0.0, g_frames.worst, g_frames.over8, g_frames.over16);
    if (std::getenv("LOOM_GTK_DEBUG_MIN")) {
        dumpWide(w, std::atoi(std::getenv("LOOM_GTK_DEBUG_MIN")) > 1 ? std::atoi(std::getenv("LOOM_GTK_DEBUG_MIN")) : gtk_widget_get_width(w) - 40, 0);
        g_printerr("bottom-bar-height=%d split margin=%d split h=%d win h=%d\n", adw_bottom_sheet_get_bottom_bar_height(a->sheet),
                   gtk_widget_get_margin_bottom(GTK_WIDGET(a->split)), gtk_widget_get_height(GTK_WIDGET(a->split)), gtk_widget_get_height(w));
    }
    saveWidgetPng(w, GTK_NATIVE(a->win), a->shot.out);
    // Popovers are their own surfaces: save the open one next to the window shot.
    GtkWidget *pop = a->shot.page == "popmenu" ? openPopover(GTK_WIDGET(a->win)) : a->shot.page == "zones" ? a->player->zonePopover() : a->shot.page == "volume" ? a->player->volumePopover()
                   : (a->shot.page == "trackmenu" || a->shot.page == "albummenu") ? lastItemMenu() : g_shotPop;
    if (!pop || !gtk_widget_get_visible(pop))
        pop = openPopover(w);
    if (pop && gtk_widget_get_visible(pop))
        saveWidgetPng(pop, GTK_NATIVE(pop), a->shot.out.substr(0, a->shot.out.size() - 4) + "-popover.png");
    g_application_quit(G_APPLICATION(a->gapp));
    return G_SOURCE_REMOVE;
}

void shotNavigate(App &a)
{
    const std::string &p = a.shot.page;
    std::string k = a.shot.key, hook;
    if (const size_t bar = k.find("open="); bar != std::string::npos) {
        hook = k.substr(bar + 5);
        k = bar > 0 ? k.substr(0, bar - 1) : "";
    }
    static bool hookScheduled = false;
    if (!hook.empty() && !hookScheduled) {
        hookScheduled = true;
        g_timeout_add(2600, +[](gpointer u) -> gboolean {
            auto *name = static_cast<std::string *>(u);
            auto &hooks = pageShotHooks();
            auto it = hooks.find(*name);
            if (it != hooks.end())
                g_shotPop = it->second();
            else
                g_printerr("no shot hook %s\n", name->c_str());
            return G_SOURCE_REMOVE;
        }, new std::string(hook));
    }
    if (p == "folder" && k.find("location=") == std::string::npos) {
        JsonObject *root = a.store.model("list:folderRoots")->row(0);
        if (!root) {
            a.store.call("loadList", J{{"name", "folders"}});
            a.store.ensureRows("list:folderRoots", 0, 1);
            g_timeout_add(400, +[](gpointer u) -> gboolean {
                shotNavigate(*static_cast<App *>(u));
                return G_SOURCE_REMOVE;
            }, &a);
            return;
        }
        a.openFolder(jstr(root, "location"), k);
        return;
    }
    if (p == "servicemore") {
        // key: [<service>:]<method>/<kind>/<title>
        std::string service = "tidal";
        if (const size_t colon = k.find(':'); colon != std::string::npos && colon < k.find('/')) {
            service = k.substr(0, colon);
            k = k.substr(colon + 1);
        }
        const size_t c1 = k.find('/'), c2 = k.find('/', c1 + 1);
        if (c1 != std::string::npos && c2 != std::string::npos) {
            J spec{{"service", service}, {"method", k.substr(0, c1)}, {"kind", k.substr(c1 + 1, c2 - c1 - 1)}, {"title", k.substr(c2 + 1)}};
            a.go("servicemore", {{"spec", spec.text()}});
        }
        return;
    }
    if (p == "servicegenre") {
        const bool mood = k == "mood";
        JsonObject *r = a.store.model(mood ? "shelf:tidal/GetMoods" : "shelf:tidal/GetGenres")->row(0);
        a.go("servicegenre", {{"spec", J{{"service", "tidal"}, {"kind", mood ? "mood" : "genre"}, {"name", r ? jstr(r, "title") : "Blues"}, {"path", r ? jstr(r, "path") : ""}}.text()}});
        return;
    }
    if (p == "nowplaying" || p == "queue" || p == "lyrics" || p == "credits" || p == "review" || p == "bio" || p == "composition") {
        a.openNowPlaying(p);
        return;
    }
    if (p == "album" || p == "artist" || p == "work" || p == "playlist" || p == "genre" || p == "tag" || p == "folder") {
        std::string key = k;
        if (key.empty()) {
            const char *model = p == "album" ? "albums" : p == "artist" ? "artists" : p == "work" ? "library:works" : nullptr;
            if (model) {
                key = jstr(a.store.model(model)->row(0), "key");
                if (key.empty()) {
                    // The paged model has no rows yet: ask for them and try again shortly.
                    a.store.ensureRows(model, 0, 1);
                    g_timeout_add(400, +[](gpointer u) -> gboolean {
                        shotNavigate(*static_cast<App *>(u));
                        return G_SOURCE_REMOVE;
                    }, &a);
                    return;
                }
            }
            if (p == "playlist")
                key = jstr(a.store.propArr("playlistRows") ? jat(a.store.propArr("playlistRows"), 0) : nullptr, "oid");
            if (p == "genre")
                key = "Electronic";
        }
        if (p == "album") a.openAlbum(key);
        else if (p == "artist") a.openArtist(key);
        else if (p == "work") a.openWork(key);
        else if (p == "playlist") a.openPlaylist(key);
        else if (p == "genre") a.openGenre(key);
        else if (p == "tag") a.openTag(key);
        else if (p == "folder") {   // --key "location=<id>;path=<relative path>"
            const size_t l = key.find("location="), pa = key.find(";path=");
            if (l != std::string::npos && pa != std::string::npos)
                a.openFolder(key.substr(l + 9, pa - l - 9), key.substr(pa + 6));
        }
        return;
    }
    // Shell fixtures: popovers and dialogs (nothing in them is pressed).
    if (p == "settings") { openSettings(k); return; }
    if (p == "customize") { openNpCustomize(); return; }
    if (p == "settingsdialog") {   // fixtures: the dialogs Settings opens (nothing in them is pressed)
        if (k == "profile") sui::profileDialog(nullptr);
        else if (k == "profileEdit") sui::profileDialog(jat(a.store.propArr("profiles"), 0));
        else if (k == "raatflector") sui::raatflectorDialog();
        else if (k == "address") {
            sui::PromptOptions o;
            o.heading = "Need help finding your Roon Server?";
            o.confirm = "Scan";
            sui::prompt(o);
        } else if (k == "forget") sui::confirm("Forget pairing?", "Loom stays unpaired until you enable it again in Roon under Settings, Extensions.", "Forget", true, [] {});
        return;
    }
    if (p == "signalpath") {
        if (GtkWidget *dot = findNamed(GTK_WIDGET(a.win), "signal-dot"))
            openSignalPath(dot);
        return;
    }
    if (p == "delete") {   // the delete flow over a mock/real preview: --key <kind>:<oid>
        const size_t c = k.find(':');
        a.store.call("previewDelete", J{{"kind", c == std::string::npos ? "album" : k.substr(0, c)}, {"oid", c == std::string::npos ? "1" : k.substr(c + 1)}});
        return;
    }
    if (p == "wizard") { openSetupWizard(k); return; }
    if (p == "signin") { openServiceSignIn(k); return; }
    if (p == "picker") {   // the "Add to playlist" picker: --key <kind>:<oid>
        const size_t c = k.find(':');
        openPlaylistPicker(c == std::string::npos ? "track" : k.substr(0, c), c == std::string::npos ? "1" : k.substr(c + 1), J(), true);
        return;
    }
    if (p == "zones") { a.player->popupZones(); return; }
    if (p == "volume") { a.player->popupVolume(); return; }
    if (p == "zonesettings") { openZoneSettings(); return; }
    if (p == "sleep") { openSleepTimer(); return; }
    if (p == "displays") { openDisplays(); return; }
    if (arc::active() && (p == "muse" || (p == "arc" && arc::shot(k)))) {
        if (p == "muse")
            a.go("muse");
        return;
    }
    if (p == "dsp" || p == "muse") { openMuse(k); return; }
    if (p == "shortcuts") { showShortcuts(); return; }
    if (p == "about") { showAbout(); return; }
    if (p == "editplaylist") { editPlaylist(k); return; }   // the playlist edit dialog: --key <playlist oid>
    if (p == "bookmarks") { manageBookmarksDialog(); return; }
    if (p == "tidal") { a.go("service:tidal", {{"section", k}}); return; }
    if (p == "trackmenu" || p == "albummenu") {
        // Open the first album, then its first track's (or the album's) ⋯ menu once it is there.
        const std::string key = jstr(a.store.model("albums")->row(0), "key");
        if (key.empty()) {
            a.store.ensureRows("albums", 0, 1);
            g_timeout_add(400, +[](gpointer u) -> gboolean {
                shotNavigate(*static_cast<App *>(u));
                return G_SOURCE_REMOVE;
            }, &a);
            return;
        }
        a.openAlbum(key);
        g_timeout_add(2500, +[](gpointer u) -> gboolean {
            auto *a = static_cast<App *>(u);
            JsonObject *al = a->store.propObj("album");
            GtkWidget *anchor = GTK_WIDGET(a->player->bottomBar());
            if (a->shot.page == "albummenu")
                openItemMenu(anchor, "album", "", J{{"title", jstr(al, "title")}, {"subtitle", jstr(al, "artist")}, {"image", jstr(al, "image")}});
            else if (JsonObject *t = jat(jarr(al, "tracks"), 0))
                openItemMenu(anchor, "track", jstr(t, "oid"), J{{"title", jstr(t, "title")}, {"context", "album"}});
            return G_SOURCE_REMOVE;
        }, &a);
        return;
    }
    if (p == "search") {
        // key "~text": open the empty page and type the text after a moment (the live flow).
        if (!k.empty() && k[0] == '~') {
            a.go("search");
            g_timeout_add(1500, +[](gpointer u) -> gboolean {
                auto *app_ = static_cast<App *>(u);
                if (GtkWidget *e = findSearchEntry(GTK_WIDGET(adw_navigation_view_get_visible_page(app_->nav))))
                    gtk_editable_set_text(GTK_EDITABLE(e), app_->shot.key.c_str() + 1);
                return G_SOURCE_REMOVE;
            }, &a);
            return;
        }
        const size_t bar = k.find('|');   // "terms|section": a view-all page
        a.go("search", {{"terms", k.substr(0, bar)}, {"section", bar == std::string::npos ? std::string() : k.substr(bar + 1)}});
        return;
    }
    if (p == "genrealbums" || p == "genreartists") {
        a.go(p, {{"name", k}});
        return;
    }
    if (p == "genreeditor") {
        a.openGenre(k);
        openGenreEditor(k);
        return;
    }
    if (p == "popmenu") {   // key "page:n"
        const size_t c = k.find('.');
        a.go(k.substr(0, c));
        g_timeout_add(2500, +[](gpointer u) -> gboolean {
            auto *app_ = static_cast<App *>(u);
            const std::string &key = app_->shot.key;
            int n = key.find('.') == std::string::npos ? 0 : std::atoi(key.c_str() + key.find('.') + 1);
            if (GtkWidget *b = nthMenuButton(GTK_WIDGET(adw_navigation_view_get_visible_page(app_->nav)), n))
                gtk_menu_button_popup(GTK_MENU_BUTTON(b));
            return G_SOURCE_REMOVE;
        }, &a);
        return;
    }
    if (p == "focusmore" || p == "smartplaylist") {   // Focus dialogs over My Albums
        a.go("albums", {{"focus", "1"}});
        g_timeout_add(1500, +[](gpointer u) -> gboolean {
            auto *app_ = static_cast<App *>(u);
            if (app_->shot.page == "smartplaylist") {
                focus::smartPlaylist();
                return G_SOURCE_REMOVE;
            }
            JsonArray *cols = app_->store.propArr("focusColumns");
            for (guint i = 0; i < jlen(cols); ++i)
                if (jstr(jat(cols, i), "id") == app_->shot.key)
                    focus::openMore(jat(cols, i));
            return G_SOURCE_REMOVE;
        }, &a);
        return;
    }
    if (p == "albums" && !k.empty()) {   // key "focus": the Focus panel open
        a.go("albums", {{"focus", "1"}});
        return;
    }
    if (p == "homemore") {   // --key <field>:<kind>, e.g. recentPlayed:activity
        const size_t c = k.find(':');
        a.go("homemore", {{"field", k.substr(0, c)}, {"title", "More"}, {"kind", c == std::string::npos ? "release" : k.substr(c + 1)}});
        return;
    }
    if (p == "homestats") {   // --key artists | albums
        a.go("homestats", {{"kind", k == "albums" ? "albums" : "artists"}});
        return;
    }
    if (hasPrefix(p, "service:")) {   // a streaming service page: --key <tab id>
        a.go(p, {{"section", k}});
        return;
    }
    if (findPage(p) && k.find('=') != std::string::npos) {   // --key "name=value;name=value": the page's own arguments
        std::map<std::string, std::string> args;
        for (size_t at = 0; at < k.size();) {
            size_t end = k.find(';', at);
            if (end == std::string::npos)
                end = k.size();
            const std::string kv = k.substr(at, end - at);
            if (const size_t eq = kv.find('='); eq != std::string::npos)
                args[kv.substr(0, eq)] = kv.substr(eq + 1);
            at = end + 1;
        }
        a.go(p, args);
        return;
    }
    if (findPage(p))
        a.go(p);
}

// LOOM_GTK_PERF=<page>[+scroll],...: a timed tour for benchmarks (stderr lines "PERF ..."). LOOM_PERF_T0 = CLOCK_MONOTONIC
// microseconds at exec, for the start time. Every page opens once the previous one has been quiet (no frame) for 700 ms;
// "+scroll" then scrolls its list 120 px a frame for 240 frames. After the tour, LOOM_GTK_PERF_IDLE=<page> (default: the
// last one) is shown and nothing is touched for LOOM_GTK_PERF_IDLE_S seconds (default 30): frames, CPU and context switches.
struct Perf {
    std::vector<std::string> pages;
    size_t at = 0;
    gint64 t0 = 0, navAt = 0, firstPaint = 0, lastPaint = 0, begin = 0;
    double cpuNav = 0, cpuLast = 0, worst = 0, sum = 0;
    int frames = 0;
    bool startup = true, scrolling = false, idle = false;
    int scrollFrames = 0;
    std::vector<double> scrollMs, scrollGap;
    gint64 lastScrollPaint = 0;
    int idleFrames = 0;
} g_perf;

double perfCpuMs()
{
    timespec ts;
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

long perfCtxSwitches()
{
    long total = 0;
    std::error_code ec;
    for (const auto &t : std::filesystem::directory_iterator("/proc/self/task", ec)) {
        FILE *f = std::fopen((t.path() / "status").c_str(), "r");
        if (!f)
            continue;
        char line[256];
        while (std::fgets(line, sizeof line, f))
            if (std::strncmp(line, "voluntary_ctxt_switches:", 24) == 0 || std::strncmp(line, "nonvoluntary_ctxt_switches:", 27) == 0)
                total += std::atol(std::strchr(line, ':') + 1);
        std::fclose(f);
    }
    return total;
}

std::string perfStatus(const char *key)
{
    FILE *f = std::fopen("/proc/self/status", "r");
    std::string out;
    char line[256];
    while (f && std::fgets(line, sizeof line, f))
        if (std::strncmp(line, key, std::strlen(key)) == 0)
            out = std::string(line + std::strlen(key) + 1, std::strcspn(line + std::strlen(key) + 1, "\n"));
    if (f)
        std::fclose(f);
    return out;
}

double perfPct(std::vector<double> v, double p)
{
    if (v.empty())
        return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, size_t(p * (v.size() - 1) + 0.5))];
}

GtkScrolledWindow *perfScroller(App &a)
{
    GtkWidget *root = adw_bottom_sheet_get_open(a.sheet) ? a.player->sheet() : GTK_WIDGET(adw_navigation_view_get_visible_page(a.nav));
    if (GtkWidget *dlg = settingsDialogWidget())
        root = dlg;
    return findScroller(root);
}

void perfOpen(App &a, const std::string &page)
{
    if (GtkWidget *d = findType(GTK_WIDGET(a.win), ADW_TYPE_DIALOG))
        adw_dialog_force_close(ADW_DIALOG(d));
    if (adw_bottom_sheet_get_open(a.sheet))   // a sheet page opens from a closed sheet, as from the bottom bar
        a.closeNowPlaying();
    a.shot.page = page;
    a.shot.key.clear();
    shotNavigate(a);
}

gboolean perfTick(gpointer u);

void perfNext(App &a)
{
    if (g_perf.at >= g_perf.pages.size()) {
        if (!g_perf.idle) {
            g_perf.idle = true;
            const char *ip = std::getenv("LOOM_GTK_PERF_IDLE");
            if (ip && *ip)
                perfOpen(a, ip);
            // let that page settle, then watch it doing nothing
            g_timeout_add(3000, +[](gpointer u) -> gboolean {
                auto *a = static_cast<App *>(u);
                const char *s = std::getenv("LOOM_GTK_PERF_IDLE_S");
                const int secs = s ? std::max(1, std::atoi(s)) : 30;
                struct IdleStart { App *a; double cpu; long ctx; int frames; gint64 t; };
                auto *st = new IdleStart{a, perfCpuMs(), perfCtxSwitches(), g_perf.idleFrames, g_get_monotonic_time()};
                g_timeout_add_seconds(guint(secs), +[](gpointer u) -> gboolean {
                    auto *st = static_cast<IdleStart *>(u);
                    const double sec = (g_get_monotonic_time() - st->t) / 1e6;
                    g_printerr("PERF idle secs=%.1f cpu_ms=%.1f frames=%d ctxsw=%ld rss=%s hwm=%s\n", sec, perfCpuMs() - st->cpu, g_perf.idleFrames - st->frames,
                               perfCtxSwitches() - st->ctx, perfStatus("VmRSS").c_str(), perfStatus("VmHWM").c_str());
                    g_application_quit(G_APPLICATION(st->a->gapp));
                    delete st;
                    return G_SOURCE_REMOVE;
                }, st);
                return G_SOURCE_REMOVE;
            }, &a);
        }
        return;
    }
    std::string page = g_perf.pages[g_perf.at];
    const size_t plus = page.find('+');
    if (plus != std::string::npos)
        page.resize(plus);
    g_perf.navAt = g_get_monotonic_time();
    g_perf.cpuNav = perfCpuMs();
    g_perf.firstPaint = g_perf.lastPaint = 0;
    g_perf.frames = 0;
    g_perf.worst = g_perf.sum = 0;
    perfOpen(a, page);
    g_timeout_add(100, perfTick, &a);
}

gboolean perfTick(gpointer u)
{
    auto *a = static_cast<App *>(u);
    const gint64 now = g_get_monotonic_time();
    if (g_perf.scrolling)
        return G_SOURCE_CONTINUE;
    const gint64 since = g_perf.navAt ? g_perf.navAt : g_perf.t0;
    if (now - std::max(since, g_perf.lastPaint) < (g_perf.startup ? 1000000 : 700000) && now - since < 20000000)
        return G_SOURCE_CONTINUE;
    if (g_perf.startup) {
        g_printerr("PERF startup first_frame_ms=%.1f settled_ms=%.1f frames=%d cpu_ms=%.1f worst_frame_ms=%.1f rss=%s\n", (g_perf.firstPaint - g_perf.t0) / 1000.0,
                   (g_perf.lastPaint - g_perf.t0) / 1000.0, g_perf.frames, g_perf.cpuLast, g_perf.worst, perfStatus("VmRSS").c_str());
        g_perf.startup = false;
        perfNext(*a);
        return G_SOURCE_REMOVE;
    }
    const std::string &entry = g_perf.pages[g_perf.at];
    g_printerr("PERF page=%s first_frame_ms=%.1f settled_ms=%.1f frames=%d cpu_ms=%.1f worst_frame_ms=%.1f\n", entry.c_str(),
               g_perf.firstPaint ? (g_perf.firstPaint - g_perf.navAt) / 1000.0 : -1.0, g_perf.lastPaint ? (g_perf.lastPaint - g_perf.navAt) / 1000.0 : -1.0, g_perf.frames,
               g_perf.cpuLast - g_perf.cpuNav, g_perf.worst);
    if (entry.find("+scroll") != std::string::npos && perfScroller(*a)) {
        g_perf.scrolling = true;
        g_perf.scrollFrames = 0;
        g_perf.scrollMs.clear();
        g_perf.scrollGap.clear();
        g_perf.lastScrollPaint = 0;
        gtk_widget_add_tick_callback(GTK_WIDGET(a->win), +[](GtkWidget *, GdkFrameClock *, gpointer u) -> gboolean {
            auto *a = static_cast<App *>(u);
            GtkScrolledWindow *sw = perfScroller(*a);
            if (!sw || ++g_perf.scrollFrames > 240) {
                g_printerr("PERF scroller=%s child=%s\n", sw ? gtk_widget_get_name(gtk_widget_get_parent(GTK_WIDGET(sw))) : "-",
                           sw ? G_OBJECT_TYPE_NAME(gtk_scrolled_window_get_child(sw)) : "-");
                g_printerr("PERF scroll=%s frames=%zu wall_avg_ms=%.2f wall_p95_ms=%.2f wall_worst_ms=%.1f gap_p95_ms=%.1f gap_worst_ms=%.1f over16=%d\n",
                           g_perf.pages[g_perf.at].c_str(), g_perf.scrollMs.size(),
                           g_perf.scrollMs.empty() ? 0.0 : [] { double s = 0; for (double v : g_perf.scrollMs) s += v; return s / g_perf.scrollMs.size(); }(),
                           perfPct(g_perf.scrollMs, 0.95), perfPct(g_perf.scrollMs, 1.0), perfPct(g_perf.scrollGap, 0.95), perfPct(g_perf.scrollGap, 1.0),
                           int(std::count_if(g_perf.scrollMs.begin(), g_perf.scrollMs.end(), [](double v) { return v > 16; })));
                g_perf.scrolling = false;
                ++g_perf.at;
                g_timeout_add(700, +[](gpointer u) -> gboolean { perfNext(*static_cast<App *>(u)); return G_SOURCE_REMOVE; }, a);
                return G_SOURCE_REMOVE;
            }
            GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(sw);
            if (g_perf.scrollFrames == 1)
                g_printerr("PERF scroll_target=%s upper=%.0f page=%.0f\n", G_OBJECT_TYPE_NAME(gtk_scrolled_window_get_child(sw)), gtk_adjustment_get_upper(adj), gtk_adjustment_get_page_size(adj));
            const double maxV = gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj);
            const int n = g_perf.scrollFrames;
            // down 120 px a frame, bouncing at either end
            const double span = std::max(1.0, maxV);
            const double step = std::getenv("LOOM_GTK_PERF_STEP") ? std::atof(std::getenv("LOOM_GTK_PERF_STEP")) : 120.0;
            double pos = std::fmod(n * step, 2 * span);
            if (pos > span)
                pos = 2 * span - pos;
            gtk_adjustment_set_value(adj, pos);
            return G_SOURCE_CONTINUE;
        }, a, nullptr);
        return G_SOURCE_REMOVE;
    }
    ++g_perf.at;
    perfNext(*a);
    return G_SOURCE_REMOVE;
}

void startPerf(App &a)
{
    const char *t0 = std::getenv("LOOM_PERF_T0");
    g_perf.t0 = t0 ? std::atoll(t0) : g_get_monotonic_time();
    std::string all = std::getenv("LOOM_GTK_PERF");
    for (size_t pos = 0; pos <= all.size();) {
        size_t c = all.find(',', pos);
        if (c == std::string::npos)
            c = all.size();
        if (c > pos)
            g_perf.pages.push_back(all.substr(pos, c - pos));
        pos = c + 1;
    }
    GdkFrameClock *fc = gtk_widget_get_frame_clock(GTK_WIDGET(a.win));
    g_signal_connect(fc, "update", cb(+[](GdkFrameClock *, gpointer) { g_perf.begin = g_get_monotonic_time(); }), nullptr);
    g_signal_connect(fc, "after-paint", cb(+[](GdkFrameClock *, gpointer) {
        const gint64 now = g_get_monotonic_time();
        const double ms = (now - g_perf.begin) / 1000.0;
        if (g_perf.idle) {
            ++g_perf.idleFrames;
            return;
        }
        if (g_perf.scrolling) {
            g_perf.scrollMs.push_back(ms);
            if (g_perf.lastScrollPaint)
                g_perf.scrollGap.push_back((now - g_perf.lastScrollPaint) / 1000.0);
            g_perf.lastScrollPaint = now;
            return;
        }
        if (!g_perf.firstPaint)
            g_perf.firstPaint = now;
        g_perf.lastPaint = now;
        g_perf.cpuLast = perfCpuMs();
        ++g_perf.frames;
        g_perf.worst = std::max(g_perf.worst, ms);
    }), nullptr);
    g_timeout_add(100, perfTick, &a);
}

} // namespace


int main(int argc, char **argv)
{
    loom::isolateTestRun(argc, argv);   // base/TestIsolation.h: test runs never touch the user's config, cache or data
    const auto kind = loom::backend::arcRequested(argc, argv) ? loom::backend::Kind::Arcd : loom::backend::Kind::Loomd;
    const bool arcMode = kind == loom::backend::Kind::Arcd;
    auto *a = new App(kind);
    std::vector<char *> gtkArgv{argv[0]};
    for (int i = 1; i < argc; ++i)
        a->launchArgs.push_back(argv[i]);
    for (int i = 1; i < argc; ++i) {
        auto arg = [&](const char *name) { return std::strcmp(argv[i], name) == 0 && i + 1 < argc; };
        if (arg("--socket")) {
            a->store.ipc().setSocketName(argv[++i]);
            if (std::strstr(argv[i], "mock"))
                g_setenv("LOOM_NO_EXTERNAL", "1", TRUE);   // a mock daemon: URLs are only logged
        } else if (std::strcmp(argv[i], "--arc") == 0)
            ;   // read above
        else if (std::strcmp(argv[i], "--dry-run") == 0)
            a->store.ipc().setDryRun(true), g_setenv("LOOM_NO_EXTERNAL", "1", TRUE);   // test runs never open URLs
        else if (arg("--page"))
            a->shot.page = argv[++i];
        else if (arg("--key")) {
            a->shot.key = argv[++i];
            if (size_t h = a->shot.key.find('#'); h != std::string::npos) {
                g_shotTab = a->shot.key.substr(h + 1);
                a->shot.key.resize(h);
            }
        }
        else if (arg("--screenshot"))
            a->shot.out = argv[++i];
        else if (arg("--size"))
            std::sscanf(argv[++i], "%dx%d", &a->shot.width, &a->shot.height);
        else if (arg("--delay"))
            a->shot.delayMs = std::max(200, std::atoi(argv[++i]));
        else if (arg("--scroll"))
            a->shot.scrollY = std::max(0, std::atoi(argv[++i]));
        else if (arg("--steps")) {
            std::string all = argv[++i];
            size_t pos = 0;
            while (pos <= all.size()) {
                size_t semi = all.find(';', pos);
                if (semi == std::string::npos)
                    semi = all.size();
                if (semi > pos)
                    g_steps.push_back(all.substr(pos, semi - pos));
                pos = semi + 1;
            }
        }
        else if (std::strcmp(argv[i], "--dark") == 0)
            a->shot.dark = true;
        else
            gtkArgv.push_back(argv[i]);
    }
    int gtkArgc = int(gtkArgv.size());
    for (int i = 1; i < argc; ++i)   // test runs never launch anything (sandbox.h)
        if (std::strcmp(argv[i], "--screenshot") == 0 || std::strcmp(argv[i], "--dry-run") == 0 || std::strstr(argv[i], "loomd-mock"))
            g_setenv("LOOM_GTK_SANDBOX", "1", TRUE);

    const char *flatpakId = g_getenv("FLATPAK_ID");
    const std::string inFlatpak = flatpakId && *flatpakId ? std::string(flatpakId) + (arcMode ? ".Arc" : "") : std::string();
    const char *appId = !inFlatpak.empty() ? inFlatpak.c_str() : arcMode ? "codes.noa.LoomGtk.Arc" : "codes.noa.LoomGtk";
    a->gapp = adw_application_new(a->shot.out.empty() ? appId : nullptr,
                                  a->shot.out.empty() ? G_APPLICATION_DEFAULT_FLAGS : G_APPLICATION_NON_UNIQUE);
    g_signal_connect(a->gapp, "activate", cb(+[](GtkApplication *, gpointer ud) {
        auto *a = static_cast<App *>(ud);
        if (a->win) {
            gtk_window_present(GTK_WINDOW(a->win));
            return;
        }
        if (a->shot.dark)
            adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_FORCE_DARK);
        else if (!a->shot.out.empty())
            adw_style_manager_set_color_scheme(adw_style_manager_get_default(), ADW_COLOR_SCHEME_FORCE_LIGHT);
        if (!a->shot.out.empty() && !std::getenv("LOOM_GTK_REAL_ICONS"))   // screenshots show what a stock GNOME gets: the Adwaita icon theme (LOOM_GTK_REAL_ICONS=1 keeps the desktop one)
            g_object_set(gtk_settings_get_default(), "gtk-icon-theme-name", "Adwaita", nullptr);
        const double cpu0 = [] { timespec ts; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; }();
        buildShell(*a);
        if (std::getenv("LOOM_GTK_FRAMES")) {
            timespec ts;
            clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
            g_printerr("process CPU before buildShell %.0f ms, buildShell took %.0f ms\n", cpu0, ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6 - cpu0);
        }
        a->store.start();
        if (std::getenv("LOOM_GTK_FOCUSLOG")) {   // every keyboard focus change, for a real-key walk (wtype)
            g_signal_connect(a->win, "notify::focus-widget", cb(+[](GObject *, GParamSpec *, gpointer ud) {
                auto *app_ = static_cast<App *>(ud);
                bool dlg = false;
                walkRoot(app_, &dlg);
                g_printerr("FOCUSLOG %s: %s\n", dlg ? "dialog" : "window", describeFocus(walkFocus(app_, dlg)).c_str());
            }), a);
        }
        gtk_window_present(GTK_WINDOW(a->win));
        if (std::getenv("LOOM_GTK_FRAMES"))
            watchFrames(*a);
        if (std::getenv("LOOM_GTK_PERF"))
            startPerf(*a);
        if (!a->shot.page.empty()) {
            g_timeout_add(guint(a->shot.delayMs / 3), +[](gpointer u) -> gboolean {
                shotNavigate(*static_cast<App *>(u));
                return G_SOURCE_REMOVE;
            }, a);
        }
        if (!g_steps.empty())
            g_timeout_add(guint(std::max(300, a->shot.delayMs / 3 + 1500)), runStep, a);
        if (!g_shotTab.empty()) {
            g_timeout_add(guint(std::max(300, a->shot.delayMs - 2500)), +[](gpointer u) -> gboolean {
                auto *a = static_cast<App *>(u);
                if (AdwViewStack *s = findTabStack(GTK_WIDGET(adw_navigation_view_get_visible_page(a->nav)), g_shotTab))
                    adw_view_stack_set_visible_child_name(s, g_shotTab.c_str());
                return G_SOURCE_REMOVE;
            }, a);
        }
        if (a->shot.scrollY > 0) {
            g_timeout_add(guint(std::max(300, a->shot.delayMs - 700)), +[](gpointer u) -> gboolean {
                auto *a = static_cast<App *>(u);
                GtkWidget *root = adw_bottom_sheet_get_open(a->sheet) ? a->player->sheet() : GTK_WIDGET(adw_navigation_view_get_visible_page(a->nav));
                if (GtkWidget *dlg = settingsDialogWidget())
                    root = dlg;
                if (GtkScrolledWindow *sw = findScroller(root))
                    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(sw), a->shot.scrollY);
                return G_SOURCE_REMOVE;
            }, a);
        }
        if (!a->shot.out.empty() && g_steps.empty())
            g_timeout_add(guint(a->shot.delayMs), finishShot, a);
    }), a);
    const int rc = g_application_run(G_APPLICATION(a->gapp), gtkArgc, gtkArgv.data());
    a->art.saveCache();
    a->store.ipc().stop();
    if (a->relaunch)   // "Restart now": the application id is free again, so the new instance becomes the primary one
        a->spawnSelf();
    return rc;
}
