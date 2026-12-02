// Roon's type-to-jump on the library browsers (browser.broo setup_jumpto_keys / handle_jumpto_key, main.broo jumpto_feedback_panel
// and alpha_nav) and the scroll bubble beside the list (dynamiclist.broo atom_scroll_handle_label_alpha / _date).
// A printable key (no Ctrl / Alt, not Space) on My Albums, Artists, Composers, Tracks, Compositions, History or a folder starts the
// jump text (at most 10 characters, upper case): the panel shows it with a cursor and a shrinking bar, Backspace edits, Enter and
// Escape close it. Each change asks loomd (browserJump {page, text}) and the list scrolls to `browserJump.index`; a sort that cannot
// jump answers Roon's "Can't jump" alert. Under the text the strip of next letters (browserAlphaNav) jumps with a click
// (browserAlphaNavJump). The bubble shows the section label (browserSections) of the rows on screen while the list scrolls.
// docs/ipc-protocol.md "Library browsers (parity batch 4)".
#include "shell.h"
#include "spacing.h"

#include "widgets.h"

#include <adwaita.h>

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Jump {
    GtkWidget *panel = nullptr, *text = nullptr, *bar = nullptr, *strip = nullptr, *bubble = nullptr, *bubbleText = nullptr;
    std::string typed, page;
    int count = 0;
    guint timer = 0, bubbleTimer = 0;
    GtkAdjustment *watched = nullptr;
    gulong watchedId = 0;
};
Jump g_jump;

// The loomd browser of the page on screen ("" = no type-to-jump there).
std::string browserOf(const NavArgs &n)
{
    static const std::map<std::string, std::string> pages{{"albums", "albums"}, {"artists", "artists"}, {"composers", "composers"},
                                                          {"tracks", "tracks"}, {"compositions", "works"}, {"history", "history"},
                                                          {"folder", "folder"}};
    auto it = pages.find(n.page);
    return it == pages.end() ? std::string() : it->second;
}

GtkWidget *findList(GtkWidget *w)
{
    if (!w || !gtk_widget_get_mapped(w))
        return nullptr;
    if (GTK_IS_GRID_VIEW(w) || GTK_IS_LIST_VIEW(w) || GTK_IS_COLUMN_VIEW(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findList(c))
            return f;
    return nullptr;
}

GtkWidget *pageList() { return findList(GTK_WIDGET(adw_navigation_view_get_visible_page(app().nav))); }

void scrollToIndex(int index)
{
    GtkWidget *l = pageList();
    if (!l || index < 0)
        return;
    if (GTK_IS_GRID_VIEW(l))
        gtk_grid_view_scroll_to(GTK_GRID_VIEW(l), guint(index), GTK_LIST_SCROLL_NONE, nullptr);
    else if (GTK_IS_LIST_VIEW(l))
        gtk_list_view_scroll_to(GTK_LIST_VIEW(l), guint(index), GTK_LIST_SCROLL_NONE, nullptr);
    else
        gtk_column_view_scroll_to(GTK_COLUMN_VIEW(l), guint(index), nullptr, GTK_LIST_SCROLL_NONE, nullptr);
}

void closePanel()
{
    g_jump.typed.clear();
    if (g_jump.timer)
        g_source_remove(g_jump.timer);
    g_jump.timer = 0;
    if (g_jump.panel)
        gtk_revealer_set_reveal_child(GTK_REVEALER(g_jump.panel), FALSE);
}

void fillStrip()
{
    clearChildren(g_jump.strip);
    JsonObject *an = S().propObj("browserAlphaNav");
    if (!an || jstr(an, "page") != g_jump.page || jstr(an, "prefix") != lower(g_jump.typed))
        return;
    JsonArray *chars = jarr(an, "chars");
    if (!jlen(chars)) {
        gtk_flow_box_append(GTK_FLOW_BOX(g_jump.strip), label(jstr(an, "empty").empty() ? "No suggestions available" : jstr(an, "empty"), {"caption"}));
        return;
    }
    for (guint i = 0; i < jlen(chars) && i < 40; ++i) {
        const std::string c = jstr(jat(chars, i), "char");
        gchar *up = g_utf8_strup(c.c_str(), -1);
        GtkWidget *b = gtk_button_new_with_label(up);
        g_free(up);
        addClasses(b, {"flat", "pill-small"});
        gtk_widget_set_name(b, ("jump-letter-" + std::to_string(i)).c_str());
        onClick(b, [c] {
            gchar *u = g_utf8_strup(c.c_str(), -1);
            g_jump.typed += u;
            g_free(u);
            g_jump.count = 50;
            gtk_label_set_text(GTK_LABEL(g_jump.text), (g_jump.typed + "_").c_str());
            S().call("browserAlphaNavJump", J{{"page", g_jump.page}, {"prefix", lower(g_jump.typed)}});
            S().call("browserAlphaNav", J{{"page", g_jump.page}, {"prefix", lower(g_jump.typed)}});
        });
        gtk_flow_box_append(GTK_FLOW_BOX(g_jump.strip), b);
    }
}

void typed()
{
    if (g_jump.typed.empty()) {
        closePanel();
        return;
    }
    gtk_label_set_text(GTK_LABEL(g_jump.text), (g_jump.typed + "_").c_str());
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_jump.panel), TRUE);
    g_jump.count = 50;
    gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_jump.bar), 1.0);
    if (!g_jump.timer)
        g_jump.timer = g_timeout_add(100, +[](gpointer) -> gboolean {
            if (--g_jump.count <= 0) {
                g_jump.timer = 0;
                closePanel();
                return G_SOURCE_REMOVE;
            }
            gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(g_jump.bar), g_jump.count / 50.0);
            return G_SOURCE_CONTINUE;
        }, nullptr);
    S().call("browserJump", J{{"page", g_jump.page}, {"text", g_jump.typed}});
    S().call("browserAlphaNav", J{{"page", g_jump.page}, {"prefix", lower(g_jump.typed)}});
    fillStrip();
}

bool onKey(guint key, GdkModifierType mods)
{
    if (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))
        return false;
    if (adw_application_window_get_visible_dialog(app().win) || adw_bottom_sheet_get_open(app().sheet))
        return false;
    GtkWidget *focus = gtk_window_get_focus(GTK_WINDOW(app().win));
    if (focus && (GTK_IS_EDITABLE(focus) || GTK_IS_TEXT(focus)))
        return false;
    const std::string page = browserOf(app().current());
    if (page.empty())
        return false;
    if (!g_jump.typed.empty()) {
        if (key == GDK_KEY_BackSpace) {
            const char *start = g_jump.typed.c_str();
            const char *prev = g_utf8_find_prev_char(start, start + g_jump.typed.size());
            g_jump.typed.resize(prev ? size_t(prev - start) : 0);
            typed();
            return true;
        }
        if (key == GDK_KEY_Escape) {
            closePanel();
            return true;
        }
        if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) {
            closePanel();
            return false;   // Roon: Enter closes the panel and is not eaten
        }
    }
    const gunichar u = gdk_keyval_to_unicode(key);
    if (!u || u == ' ' || !g_unichar_isprint(u))
        return false;
    if (g_utf8_strlen(g_jump.typed.c_str(), -1) >= 10)
        return true;
    if (page != g_jump.page)
        g_jump.typed.clear();
    g_jump.page = page;
    char buf[8] = {0};
    g_unichar_to_utf8(g_unichar_toupper(u), buf);
    g_jump.typed += buf;
    typed();
    return true;
}

// The bubble: the label of the section the rows on screen belong to (Roon draws it beside the scroll handle).
void showBubble(GtkAdjustment *adj)
{
    JsonObject *bs = S().propObj("browserSections");
    const std::string page = browserOf(app().current());
    if (!bs || page.empty() || jstr(bs, "page") != page)
        return;
    JsonArray *sections = jarr(bs, "sections");
    if (!jlen(sections))
        return;
    gint64 total = 0;
    for (guint i = 0; i < jlen(sections); ++i)
        total = std::max(total, jint(jat(sections, i), "start", 0) + jint(jat(sections, i), "count", 0));
    const double range = gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj);
    const double frac = range > 0 ? std::clamp(gtk_adjustment_get_value(adj) / range, 0.0, 1.0) : 0.0;
    const gint64 row = gint64(frac * double(std::max<gint64>(0, total - 1)));
    std::string text;
    for (guint i = 0; i < jlen(sections); ++i)
        if (jint(jat(sections, i), "start", 0) <= row)
            text = jstr(jat(sections, i), "label");
    if (text.empty())
        return;
    gtk_label_set_text(GTK_LABEL(g_jump.bubbleText), text.c_str());
    if (jbool(bs, "dateBubble"))
        gtk_widget_add_css_class(g_jump.bubbleText, "numeric");
    else
        gtk_widget_remove_css_class(g_jump.bubbleText, "numeric");
    const int h = gtk_widget_get_height(gtk_widget_get_parent(g_jump.bubble));
    gtk_widget_set_margin_top(g_jump.bubble, std::max(8, int(frac * std::max(0, h - 60))));
    gtk_widget_set_visible(g_jump.bubble, TRUE);
    if (g_jump.bubbleTimer)
        g_source_remove(g_jump.bubbleTimer);
    g_jump.bubbleTimer = g_timeout_add(900, +[](gpointer) -> gboolean {
        g_jump.bubbleTimer = 0;
        gtk_widget_set_visible(g_jump.bubble, FALSE);
        return G_SOURCE_REMOVE;
    }, nullptr);
}

// Follows the scroller of the browser on screen; asks for its sections when it comes on screen and after a sort or view change.
void followPage()
{
    if (g_jump.watched && g_jump.watchedId)
        g_signal_handler_disconnect(g_jump.watched, g_jump.watchedId);
    if (g_jump.watched)
        g_object_unref(g_jump.watched);
    g_jump.watched = nullptr;
    g_jump.watchedId = 0;
    closePanel();
    const std::string page = browserOf(app().current());
    if (page.empty())
        return;
    S().call("browserSections", J{{"page", page}});
    g_idle_add(+[](gpointer) -> gboolean {
        GtkWidget *l = pageList();
        GtkWidget *sw = l ? gtk_widget_get_ancestor(l, GTK_TYPE_SCROLLED_WINDOW) : nullptr;
        if (!sw)
            return G_SOURCE_REMOVE;
        GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(sw));
        g_jump.watched = GTK_ADJUSTMENT(g_object_ref(adj));
        g_jump.watchedId = g_signal_connect(adj, "value-changed", cb(+[](GtkAdjustment *a, gpointer) { showBubble(a); }), nullptr);
        return G_SOURCE_REMOVE;
    }, nullptr);
}

} // namespace

void installJump(GtkWidget *overlay)
{
    // the panel
    g_jump.panel = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(g_jump.panel), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_halign(g_jump.panel, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(g_jump.panel, GTK_ALIGN_CENTER);
    gtk_widget_set_name(g_jump.panel, "jump-panel");
    GtkWidget *box = vbox(sp::s);
    addClasses(box, {"osd", "jump-panel"});
    gtk_widget_set_size_request(box, 260, -1);
    g_jump.text = label("", {"jump-text"}, 0.5f);
    g_jump.bar = gtk_progress_bar_new();
    g_jump.strip = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(g_jump.strip), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(g_jump.strip), 10);
    gtk_widget_set_name(g_jump.strip, "jump-strip");
    gtk_box_append(GTK_BOX(box), g_jump.text);
    gtk_box_append(GTK_BOX(box), g_jump.bar);
    gtk_box_append(GTK_BOX(box), g_jump.strip);
    gtk_revealer_set_child(GTK_REVEALER(g_jump.panel), box);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), g_jump.panel);
    // scripted runs type through the panel: act:jump-panel=<text>
    setStepAction(g_jump.panel, [](const std::string &text) {
        for (const char *c = text.c_str(); *c; c = g_utf8_next_char(c))
            onKey(gdk_unicode_to_keyval(g_utf8_get_char(c)), GdkModifierType(0));
    });
    // the bubble
    g_jump.bubble = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    addClasses(g_jump.bubble, {"osd", "scroll-bubble"});
    gtk_widget_set_halign(g_jump.bubble, GTK_ALIGN_END);
    gtk_widget_set_valign(g_jump.bubble, GTK_ALIGN_START);
    gtk_widget_set_margin_end(g_jump.bubble, sp::xl);
    gtk_widget_set_can_target(g_jump.bubble, FALSE);
    gtk_widget_set_name(g_jump.bubble, "scroll-bubble");
    g_jump.bubbleText = label("", {"title-3"});
    gtk_box_append(GTK_BOX(g_jump.bubble), g_jump.bubbleText);
    gtk_widget_set_visible(g_jump.bubble, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), g_jump.bubble);

    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType mods, gpointer) -> gboolean {
        return onKey(key, mods);
    }), nullptr);
    gtk_widget_add_controller(GTK_WIDGET(app().win), k);

    S().watch(g_jump.panel, "browserJump", [] {
        JsonObject *j = S().propObj("browserJump");
        if (!j || jstr(j, "page") != g_jump.page)
            return;
        if (jstr(j, "status") == "cannotJump") {
            closePanel();
            AdwDialog *d = adw_alert_dialog_new(jstr(j, "title").empty() ? "Can't jump" : jstr(j, "title").c_str(),
                                                jstr(j, "message").empty() ? "You can't quick jump using this sort method." : jstr(j, "message").c_str());
            adw_alert_dialog_add_response(ADW_ALERT_DIALOG(d), "ok", "OK");
            app().present(d);
            return;
        }
        if (jstr(j, "text") == g_jump.typed || lower(jstr(j, "text")) == lower(g_jump.typed))
            scrollToIndex(int(jint(j, "index", -1)));
    }, false);
    S().watch(g_jump.panel, "browserAlphaNav", [] { fillStrip(); }, false);
    on(app().nav, "notify::visible-page", [] { followPage(); });
    S().watchMany(g_jump.panel, {"sorts", "browserViews"}, [] {
        const std::string page = browserOf(app().current());
        if (!page.empty())
            S().call("browserSections", J{{"page", page}});
    }, false);
}

} // namespace loom::gtk
