// The Focus panel of the detail pages (dialog_minifocus, dialog_minifocus_list, menu_focus_dropdown): one row per column
// with its values as chips (count beside), a click picks a value, a right-click or long press excludes it ("Not ..."),
// Match all / Match any for the columns that take several, "More" for the whole list with a Filter.
#include "detail_more.h"
#include "../spacing.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {

namespace {

struct Pick {
    std::string column, id, text;
    bool exclude = false;
};

std::vector<Pick> picksOf(JsonObject *view)
{
    std::vector<Pick> out;
    JsonArray *f = jarr(view, "focus");
    for (guint i = 0; i < jlen(f); ++i) {
        JsonObject *o = jat(f, i);
        out.push_back({jstr(o, "column"), jstr(o, "id"), jstr(o, "text"), jbool(o, "exclude")});
    }
    return out;
}

Jv picksJson(const std::vector<Pick> &picks)
{
    std::vector<Jv> v;
    for (const Pick &p : picks)
        v.push_back(Jv(J{{"column", p.column}, {"id", p.id}, {"text", p.text}, {"exclude", p.exclude}}));
    return Jv::array(v);
}

std::string modeOf(JsonObject *view, JsonObject *column)
{
    JsonObject *m = jobj(view, "modes");
    const std::string id = jstr(column, "id");
    if (m && jhas(m, id.c_str()))
        return jstr(m, id.c_str());
    return jstr(column, "mode").empty() ? "all" : jstr(column, "mode");
}

Jv modesJson(JsonObject *view, const std::string &column, const std::string &mode)
{
    J out = jobj(view, "modes") ? J(jobj(view, "modes")) : J();
    if (!column.empty())
        out.set(column.c_str(), mode);
    return Jv(out);
}

} // namespace

GtkWidget *detailFocusPanel(JsonArray *columns, JsonObject *view, std::function<void(const Jv &focus, const Jv &modes)> apply)
{
    GtkWidget *box = vbox(sp::m);
    gtk_widget_add_css_class(box, "focus-panel");
    gtk_widget_set_name(box, "detail-focus");
    auto picks = std::make_shared<std::vector<Pick>>(picksOf(view));
    J heldView = view ? J(view) : J();
    auto send = [picks, heldView, apply](const std::string &column = {}, const std::string &mode = {}) {
        apply(picksJson(*picks), modesJson(heldView.obj(), column, mode));
    };
    auto toggle = [picks, send](const std::string &column, const std::string &id, const std::string &text, bool exclude) {
        auto it = std::find_if(picks->begin(), picks->end(), [&](const Pick &p) { return p.column == column && p.id == id; });
        if (it != picks->end() && it->exclude == exclude)
            picks->erase(it);                       // picked again: off
        else if (it != picks->end())
            it->exclude = exclude;                  // include <-> exclude
        else
            picks->push_back({column, id, text, exclude});
        send();
    };
    // what is applied, with Clear
    if (!picks->empty()) {
        GtkWidget *row = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(row), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(row), sp::s);
        for (const Pick &p : *picks) {
            GtkWidget *b = gtk_button_new();
            GtkWidget *c = adw_button_content_new();
            adw_button_content_set_label(ADW_BUTTON_CONTENT(c), ((p.exclude ? "Not " : "") + (p.text.empty() ? p.id : p.text)).c_str());
            adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), "window-close-symbolic");
            gtk_button_set_child(GTK_BUTTON(b), c);
            addClasses(b, {"pill-small", p.exclude ? "destructive-action" : "suggested-action"});
            const Pick held = p;
            onClick(b, [toggle, held] { toggle(held.column, held.id, held.text, held.exclude); });
            adw_wrap_box_append(ADW_WRAP_BOX(row), b);
        }
        GtkWidget *clear = gtk_button_new_with_label("Clear");
        addClasses(clear, {"flat"});
        gtk_widget_set_name(clear, "focus-clear");
        onClick(clear, [picks, send] {
            picks->clear();
            send();
        });
        adw_wrap_box_append(ADW_WRAP_BOX(row), clear);
        gtk_box_append(GTK_BOX(box), row);
    }
    for (guint ci = 0; ci < jlen(columns); ++ci) {
        JsonObject *col = jat(columns, ci);
        JsonArray *values = jarr(col, "values");
        JsonArray *all = jarr(col, "all");
        if (!jlen(values) && !jlen(all))
            continue;
        const std::string cid = jstr(col, "id");
        GtkWidget *head = hbox(sp::s);
        gtk_box_append(GTK_BOX(head), label(jstr(col, "title"), {"heading"}));
        if (jbool(col, "multi")) {
            // Match all / Match any (Roon's And / Or)
            const std::string mode = modeOf(view, col);
            GtkWidget *dd = gtk_drop_down_new_from_strings((const char *[]){"Match all", "Match any", nullptr});
            gtk_drop_down_set_selected(GTK_DROP_DOWN(dd), mode == "any" ? 1 : 0);
            addClasses(dd, {"flat"});
            gtk_widget_set_name(dd, ("focus-mode-" + cid).c_str());
            on(dd, "notify::selected", [dd, send, cid] { send(cid, gtk_drop_down_get_selected(GTK_DROP_DOWN(dd)) == 1 ? "any" : "all"); });
            gtk_box_append(GTK_BOX(head), dd);
        }
        gtk_box_append(GTK_BOX(box), head);
        GtkWidget *chips = adw_wrap_box_new();
        adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(chips), sp::s);
        adw_wrap_box_set_line_spacing(ADW_WRAP_BOX(chips), sp::s);
        auto chip = [&](JsonObject *v) {
            const std::string id = jstr(v, "id"), text = jstr(v, "text").empty() ? jstr(v, "id") : jstr(v, "text");
            auto it = std::find_if(picks->begin(), picks->end(), [&](const Pick &p) { return p.column == cid && p.id == id; });
            const bool on = it != picks->end() || jbool(v, "selected"), ex = (it != picks->end() && it->exclude) || jbool(v, "exclude");
            GtkWidget *b = gtk_button_new_with_label(((ex ? "Not " : "") + text + (jint(v, "count", 0) > 0 ? " (" + std::to_string(jint(v, "count", 0)) + ")" : "")).c_str());
            addClasses(b, {"pill-small"});
            if (on)
                gtk_widget_add_css_class(b, ex ? "destructive-action" : "suggested-action");
            gtk_widget_set_name(b, ("focus-" + cid + "-" + id).c_str());
            onClick(b, [toggle, cid, id, text] { toggle(cid, id, text, false); });
            onContextMenu(b, [toggle, cid, id, text](double, double) { toggle(cid, id, text, true); });
            return b;
        };
        for (guint i = 0; i < jlen(values); ++i)
            adw_wrap_box_append(ADW_WRAP_BOX(chips), chip(jat(values, i)));
        if (jlen(all) > jlen(values) || !jstr(col, "more").empty()) {
            // dialog_minifocus_list: the whole column with a Filter
            GtkWidget *more = gtk_menu_button_new();
            gtk_menu_button_set_label(GTK_MENU_BUTTON(more), "More");
            addClasses(more, {"flat"});
            gtk_widget_set_name(more, ("focus-more-" + cid).c_str());
            GtkWidget *pop = gtk_popover_new();
            GtkWidget *pb = vbox(sp::s);
            setMargins(pb, sp::s);
            GtkWidget *filter = gtk_search_entry_new();
            gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(filter), "Filter");
            gtk_box_append(GTK_BOX(pb), filter);
            GtkWidget *sw = gtk_scrolled_window_new();
            gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
            gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(sw), 280);
            gtk_scrolled_window_set_min_content_width(GTK_SCROLLED_WINDOW(sw), 260);
            GtkWidget *list = vbox(sp::xs);
            gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
            gtk_box_append(GTK_BOX(pb), sw);
            J heldCol(col);
            auto fill = [list, filter, heldCol, picks, toggle, pop, cid] {
                clearChildren(list);
                const std::string f = lower(gtk_editable_get_text(GTK_EDITABLE(filter)));
                JsonArray *all = jarr(heldCol.obj(), "all");
                for (guint i = 0; i < jlen(all); ++i) {
                    JsonObject *v = jat(all, i);
                    const std::string id = jstr(v, "id"), text = jstr(v, "text").empty() ? id : jstr(v, "text");
                    if (!f.empty() && lower(text).find(f) == std::string::npos)
                        continue;
                    const bool picked = std::any_of(picks->begin(), picks->end(), [&](const Pick &p) { return p.column == cid && p.id == id; });
                    GtkWidget *row = gtk_check_button_new_with_label((text + " (" + std::to_string(jint(v, "count", 0)) + ")").c_str());
                    gtk_check_button_set_active(GTK_CHECK_BUTTON(row), picked);
                    on(row, "toggled", [toggle, pop, cid, id, text] {
                        gtk_popover_popdown(GTK_POPOVER(pop));
                        toggle(cid, id, text, false);
                    });
                    gtk_box_append(GTK_BOX(list), row);
                }
            };
            on(filter, "search-changed", fill);
            fill();
            gtk_popover_set_child(GTK_POPOVER(pop), pb);
            gtk_menu_button_set_popover(GTK_MENU_BUTTON(more), pop);
            adw_wrap_box_append(ADW_WRAP_BOX(chips), more);
        }
        gtk_box_append(GTK_BOX(box), chips);
    }
    return box;
}

// A "Focus" toggle that shows the panel under it (the panel is rebuilt by the page).
GtkWidget *focusToggle(bool open, int applied, std::function<void(bool)> toggled)
{
    GtkWidget *t = gtk_toggle_button_new();
    GtkWidget *c = adw_button_content_new();
    adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(c), "loom-filter-symbolic");
    adw_button_content_set_label(ADW_BUTTON_CONTENT(c), applied > 0 ? ("Focus (" + std::to_string(applied) + ")").c_str() : "Focus");
    gtk_button_set_child(GTK_BUTTON(t), c);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t), open);
    gtk_widget_set_name(t, "focus-toggle");
    gtk_widget_set_tooltip_text(t, "Focus (Ctrl+G)");
    on(t, "toggled", [t, toggled] { toggled(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(t))); });
    return t;
}

} // namespace loom::gtk
