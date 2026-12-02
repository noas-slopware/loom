// Roon's queue parts view (win_queue_parts): a queue item that holds the movements of one work. Opened from the queue row's click menu
// ("View parts..."): queueParts {id} fills prop queueParts, queuePartsClear goes out when the dialog closes. A part opens Roon's row menu
// without Remove: "Play this now" / "Play from here" (itemAction {kind: "queuePart", oid: part.id}). docs/ipc-protocol.md "Queue row".
#include "menus.h"
#include "spacing.h"

#include "app.h"
#include "widgets.h"

#include <adwaita.h>

#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Parts {
    AdwDialog *dlg = nullptr;
    GtkWidget *stack = nullptr, *body = nullptr;
    std::string id, sig;
};

// "Performed by" + the main performers; the names link like every credit
std::string performedBy(JsonArray *people)
{
    return peopleMarkup(people, "Performed by", "artist");
}

void openPartMenu(GtkWidget *row, const std::string &partId, bool playing)
{
    GtkWidget *pop = gtk_popover_new();
    gtk_widget_add_css_class(pop, "item-menu");
    gtk_widget_set_parent(pop, row);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
    gtk_widget_set_halign(pop, GTK_ALIGN_END);
    if (!app().shot.out.empty())
        gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);   // headless screenshots have no seat to grab
    GtkWidget *box = vbox(sp::xs);
    gtk_widget_add_css_class(box, "item-menu-box");
    gtk_widget_set_size_request(box, 220, -1);
    setMargins(box, sp::xs);
    auto add = [&](const char *name, const char *text, const char *icon, const char *action) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_widget_set_name(b, name);
        GtkWidget *r = hbox(sp::m);
        gtk_box_append(GTK_BOX(r), gtk_image_new_from_icon_name(icon));
        GtkWidget *l = label(text);
        gtk_widget_set_hexpand(l, TRUE);
        gtk_box_append(GTK_BOX(r), l);
        gtk_button_set_child(GTK_BUTTON(b), r);
        const std::string a = action;
        onClick(b, [pop, partId, a] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            S().call("itemAction", J{{"kind", "queuePart"}, {"oid", partId}, {"action", a}, {"args", J()}});
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    if (!playing)
        add("part-playnow", "Play this now", "media-playback-start-symbolic", "playNow");
    add("part-playfrom", "Play from here", "media-playlist-consecutive-symbolic", "playFromHere");
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    on(pop, "closed", [pop] {
        g_idle_add_once(+[](gpointer p) {
            if (gtk_widget_get_parent(GTK_WIDGET(p)))
                gtk_widget_unparent(GTK_WIDGET(p));
            g_object_unref(p);
        }, g_object_ref(pop));
    });
    adaptivePopover(pop, "Menu");
    gtk_popover_popup(GTK_POPOVER(pop));
    for (GtkWidget *c = gtk_widget_get_first_child(box); c; c = gtk_widget_get_next_sibling(c))
        if (GTK_IS_BUTTON(c)) {
            gtk_widget_grab_focus(c);
            break;
        }
}

void build(const std::shared_ptr<Parts> &p, JsonObject *x)
{
    GtkWidget *page = adw_preferences_page_new();
    // the work: image, title, composers, performers
    GtkWidget *head = hbox(sp::m);
    setMargins(head, sp::s, sp::m, sp::s, sp::m);
    gtk_box_append(GTK_BOX(head), cover(jstr(x, "image"), 72, CoverShape::Square, "audio-x-generic-symbolic"));
    GtkWidget *col = vbox(sp::xs);
    gtk_widget_set_valign(col, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(col, TRUE);
    GtkWidget *title = label(jstr(x, "title"), {"title-3"});
    gtk_widget_set_name(title, "parts-title");
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(title), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(title), 1);
    gtk_box_append(GTK_BOX(col), title);
    if (GtkWidget *c = creditLine(jarr(x, "composers"), "", "artist"))
        gtk_box_append(GTK_BOX(col), c);
    if (GtkWidget *c = creditLine(jarr(x, "performers"), "", "artist")) {
        gtk_widget_add_css_class(c, "dim-label");
        gtk_box_append(GTK_BOX(col), c);
    }
    gtk_box_append(GTK_BOX(head), col);
    GtkWidget *hg = adw_preferences_group_new();
    GtkWidget *headRow = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(headRow), FALSE);
    gtk_list_box_row_set_selectable(GTK_LIST_BOX_ROW(headRow), FALSE);
    gtk_widget_add_css_class(headRow, "transparent");
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(headRow), head);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(hg), headRow);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(hg));

    GtkWidget *g = adw_preferences_group_new();
    JsonArray *parts = jarr(x, "parts");
    for (guint i = 0; i < jlen(parts); ++i) {
        JsonObject *pt = jat(parts, i);
        const bool available = jbool(pt, "available", true), corrupt = jbool(pt, "corrupt"), playing = jbool(pt, "playing");
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(pt, "title").c_str());
        gtk_widget_set_name(row, ("part-" + std::to_string(i)).c_str());
        JsonArray *perf = jarr(pt, "mainPerformers");
        std::string names;
        for (guint k = 0; k < jlen(perf); ++k)
            names += (k ? ", " : "") + jstr(jat(perf, k), "name");
        if (!names.empty())
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), ("Performed by " + names).c_str());
        if (playing) {
            GtkWidget *bars = nowPlayingBars();
            gtk_widget_set_valign(bars, GTK_ALIGN_CENTER);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), bars);
        }
        GtkWidget *tail = label(!available ? "Unavailable" : corrupt ? "Corrupt" : jint(pt, "length", 0) > 0 ? fmtTime(double(jint(pt, "length", 0))) : "",
                                {"dim-label", "numeric"});
        if (!available || corrupt)
            gtk_widget_add_css_class(tail, "error");
        gtk_widget_set_valign(tail, GTK_ALIGN_CENTER);
        adw_action_row_add_suffix(ADW_ACTION_ROW(row), tail);
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        const std::string partId = jstr(pt, "id");
        on(row, "activated", [row, partId, playing] { openPartMenu(row, partId, playing); });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    clearChildren(p->body);
    gtk_widget_set_vexpand(page, TRUE);
    gtk_box_append(GTK_BOX(p->body), page);
}

void render(const std::shared_ptr<Parts> &p)
{
    JsonObject *x = S().propObj("queueParts");
    if (!x || jstr(x, "id") != p->id) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(p->stack), "loading");
        return;
    }
    if (jbool(x, "gone")) {   // the item left the queue
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(p->stack), "gone");
        return;
    }
    if (jlen(jarr(x, "parts")) == 0) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(p->stack), "loading");
        return;
    }
    // The prop follows the queue while it is open (the playing marker): rebuild only when something shown changed.
    const std::string sig = jsonText(S().prop("queueParts"));
    if (sig != p->sig) {
        p->sig = sig;
        build(p, x);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(p->stack), "parts");
}

} // namespace

void openQueueParts(const std::string &itemId)
{
    if (itemId.empty())
        return;
    S().call("queueParts", J{{"id", itemId}});
    auto p = std::make_shared<Parts>();
    p->id = itemId;
    p->dlg = adw_dialog_new();
    adw_dialog_set_title(p->dlg, "Parts");
    adw_dialog_set_content_width(p->dlg, 520);
    adw_dialog_set_content_height(p->dlg, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    p->stack = adw_view_stack_new();
    p->body = vbox(0);
    adw_view_stack_add_named(ADW_VIEW_STACK(p->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(p->stack), statusPage("view-list-symbolic", "This item left the queue."), "gone");
    adw_view_stack_add_named(ADW_VIEW_STACK(p->stack), p->body, "parts");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), p->stack);
    adw_dialog_set_child(p->dlg, tv);
    S().watch(p->stack, "queueParts", [p] { render(p); });
    g_object_set_data_full(G_OBJECT(p->dlg), "parts", new std::shared_ptr<Parts>(p), +[](gpointer d) { delete static_cast<std::shared_ptr<Parts> *>(d); });
    on(p->dlg, "closed", [] { S().call("queuePartsClear"); });
    app().present(p->dlg);
}

} // namespace loom::gtk
