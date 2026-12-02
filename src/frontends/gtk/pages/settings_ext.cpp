// dialog_extension_settings: an extension's own settings, drawn from the layout it sends (node-roon-api-settings: groups,
// labels, dropdowns, integers, strings, zone pickers, each with its error). Values are kept here until Save; an item
// marked needs_feedback asks the extension again (a dry run) whenever it changes.
#include "settings.h"
#include "../spacing.h"

#include <adwaita.h>

#include <algorithm>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

struct ExtCtx {
    std::string oid;
    AdwDialog *dlg = nullptr;
    GtkWidget *page = nullptr, *body = nullptr, *save = nullptr, *banner = nullptr;
    JsonNode *values = nullptr;     // the values being edited (an object)
    std::string lastLayout;
    bool closing = false, seen = false;
    ~ExtCtx()
    {
        if (values)
            json_node_unref(values);
    }
    JsonObject *vals() const { return json_node_get_object(values); }
};

JsonObject *extRow(const std::string &oid)
{
    JsonArray *a = st().propArr("extensions");
    for (guint i = 0; i < jlen(a); ++i)
        if (jstr(jat(a, i), "oid") == oid)
            return jat(a, i);
    return nullptr;
}

void sendFeedback(const std::shared_ptr<ExtCtx> &c)
{
    st().call("extensionSettingsSave", J{{"values", Jv(json_node_copy(c->values))}, {"dryRun", true}, {"feedback", J()}});
}

void setValue(const std::shared_ptr<ExtCtx> &c, const std::string &key, JsonNode *v, bool feedback)
{
    json_object_set_member(c->vals(), key.c_str(), v);
    if (feedback)
        sendFeedback(c);
}

void addItems(const std::shared_ptr<ExtCtx> &c, GtkWidget *box, JsonArray *items, int depth);

GtkWidget *errorLine(JsonObject *it)
{
    if (jstr(it, "error").empty())
        return nullptr;
    GtkWidget *l = label(jstr(it, "error"), {"error", "caption"});
    gtk_label_set_wrap(GTK_LABEL(l), TRUE);
    return l;
}

void addItem(const std::shared_ptr<ExtCtx> &c, GtkWidget *box, JsonObject *it, int depth)
{
    const std::string type = jstr(it, "type"), key = jstr(it, "setting"), title = jstr(it, "title");
    const bool feedback = jbool(it, "needs_feedback");
    GtkWidget *grp = adw_preferences_group_new();
    gtk_widget_set_margin_start(grp, depth * 12);
    if (type == "group") {
        GtkWidget *er = adw_expander_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(er), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(er), title.empty() ? "Untitled" : title.c_str());
        if (!jstr(it, "subtitle").empty())
            adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(er), esc(jstr(it, "subtitle")).c_str());
        adw_expander_row_set_expanded(ADW_EXPANDER_ROW(er), !jbool(it, "collapsable") || !jbool(it, "collapsed"));
        GtkWidget *inner = vbox(sp::m);
        setMargins(inner, sp::m);
        addItems(c, inner, jarr(it, "items"), 0);
        GtkWidget *holder = gtk_list_box_row_new();
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(holder), FALSE);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(holder), inner);
        adw_expander_row_add_row(ADW_EXPANDER_ROW(er), holder);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), er);
        gtk_box_append(GTK_BOX(box), grp);
        return;
    }
    if (type == "label") {
        GtkWidget *l = label(title);
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_box_append(GTK_BOX(box), l);
        return;
    }
    GtkWidget *row = nullptr;
    JsonNode *cur = jmember(c->vals(), key.c_str());
    if (type == "dropdown") {
        JsonArray *vs = jarr(it, "values");
        auto nodes = std::make_shared<std::vector<std::shared_ptr<JsonNode>>>();
        GtkStringList *sl = gtk_string_list_new(nullptr);
        guint sel = GTK_INVALID_LIST_POSITION;
        for (guint i = 0; i < jlen(vs); ++i) {
            JsonObject *o = jat(vs, i);
            gtk_string_list_append(sl, jstr(o, "title").c_str());
            JsonNode *v = jmember(o, "value");
            nodes->emplace_back(v ? json_node_copy(v) : json_node_new(JSON_NODE_NULL), json_node_unref);
            if (cur && v && jsonText(cur) == jsonText(v))
                sel = i;
        }
        row = adw_combo_row_new();
        adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
        g_object_unref(sl);
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), sel);
        on(row, "notify::selected", [c, row, key, nodes, feedback] {
            const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(row));
            if (i < nodes->size())
                setValue(c, key, json_node_copy((*nodes)[i].get()), feedback);
        });
    } else if (type == "zone") {
        // value {output_id, name}; the zones this client knows, by their first output
        JsonArray *zones = st().propArr("zones");
        auto outs = std::make_shared<std::vector<std::pair<std::string, std::string>>>();
        GtkStringList *sl = gtk_string_list_new(nullptr);
        guint sel = GTK_INVALID_LIST_POSITION;
        const std::string curOut = jstr(jobj(cur), "output_id");
        for (guint i = 0; i < jlen(zones); ++i) {
            JsonObject *z = jat(zones, i);
            JsonObject *o = jat(jarr(z, "outputs"), 0);
            const std::string id = jstr(o, "id").empty() ? jstr(o, "outputId") : jstr(o, "id");
            outs->push_back({id, jstr(z, "name")});
            gtk_string_list_append(sl, jstr(z, "name").c_str());
            if (id == curOut)
                sel = i;
        }
        row = adw_combo_row_new();
        adw_combo_row_set_model(ADW_COMBO_ROW(row), G_LIST_MODEL(sl));
        g_object_unref(sl);
        adw_combo_row_set_selected(ADW_COMBO_ROW(row), sel);
        on(row, "notify::selected", [c, row, key, outs, feedback] {
            const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(row));
            if (i < outs->size())
                setValue(c, key, J{{"output_id", (*outs)[i].first}, {"name", (*outs)[i].second}}.node(), feedback);
        });
    } else if (type == "integer") {
        const double lo = jhas(it, "min") ? jnum(it, "min") : -1e9, hi = jhas(it, "max") ? jnum(it, "max") : 1e9;
        row = adw_spin_row_new_with_range(lo, hi, 1);
        adw_spin_row_set_value(ADW_SPIN_ROW(row), std::clamp(cur ? jnum(cur) : 0.0, lo, hi));
        on(row, "notify::value", [c, row, key, feedback] {
            JsonNode *n = json_node_new(JSON_NODE_VALUE);
            json_node_set_int(n, gint64(adw_spin_row_get_value(ADW_SPIN_ROW(row))));
            setValue(c, key, n, feedback);
        });
    } else if (type == "string") {
        row = adw_entry_row_new();
        gtk_editable_set_text(GTK_EDITABLE(row), cur ? jstr(cur).c_str() : "");
        on(row, "changed", [c, row, key, feedback] {
            JsonNode *n = json_node_new(JSON_NODE_VALUE);
            json_node_set_string(n, gtk_editable_get_text(GTK_EDITABLE(row)));
            setValue(c, key, n, feedback);
        });
    } else if (type == "button") {
        row = adw_button_row_new();
        const std::string id = jstr(it, "buttonid").empty() ? key : jstr(it, "buttonid");
        on(row, "activated", [c, id] { st().call("extensionSettingsButton", J{{"buttonId", id}, {"values", Jv(json_node_copy(c->values))}}); });
    } else {
        return;
    }
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    if (!jstr(it, "subtitle").empty() && ADW_IS_ACTION_ROW(row))
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(it, "subtitle").c_str());
    gtk_widget_set_name(row, ("ext-setting-" + key).c_str());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), row);
    if (GtkWidget *e = errorLine(it))
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(grp), e);
    gtk_box_append(GTK_BOX(box), grp);
}

void addItems(const std::shared_ptr<ExtCtx> &c, GtkWidget *box, JsonArray *items, int depth)
{
    for (guint i = 0; i < jlen(items); ++i)
        addItem(c, box, jat(items, i), depth);
}

void render(const std::shared_ptr<ExtCtx> &c)
{
    JsonObject *row = extRow(c->oid);
    JsonObject *s = jobj(row, "settings");
    if (!s) {
        if (c->seen && !c->closing && c->dlg)
            adw_dialog_close(c->dlg);   // saved and closed by loomd, or the extension went away
        return;
    }
    c->seen = true;
    adw_dialog_set_title(c->dlg, jstr(s, "title").empty() ? jstr(row, "name").c_str() : jstr(s, "title").c_str());
    JsonObject *set = jobj(s, "settings");
    gtk_widget_set_sensitive(c->save, !jbool(s, "saving") && set);
    JsonObject *res = jobj(s, "result");
    std::string msg;
    if (res && !jbool(res, "ok")) {
        msg = jstr(res, "message");
        JsonArray *errs = jarr(res, "errors");
        for (guint i = 0; i < jlen(errs); ++i)
            msg += (msg.empty() ? "" : "\n") + jstrAt(errs, i);
        if (msg.empty() && !jbool(res, "dryRun"))
            msg = "There was an Unexpected error: " + jstr(res, "status");
    }
    adw_banner_set_title(ADW_BANNER(c->banner), msg.c_str());
    adw_banner_set_revealed(ADW_BANNER(c->banner), !msg.empty());
    // Rebuild only when the layout changed (a feedback round trip): typing must not lose the focus.
    const std::string layout = jsonText(jmember(set, "layout"));
    if (layout == c->lastLayout && c->values)
        return;
    c->lastLayout = layout;
    if (!c->values || jbool(res, "dryRun")) {
        if (c->values)
            json_node_unref(c->values);
        JsonNode *v = jmember(set, "values");
        c->values = v && JSON_NODE_HOLDS_OBJECT(v) ? json_node_copy(v) : J().node();
    }
    clearChildren(c->body);
    if (jbool(s, "loading") && !set) {
        gtk_box_append(GTK_BOX(c->body), spinnerPage());
        return;
    }
    if (!jstr(s, "version").empty())
        gtk_box_append(GTK_BOX(c->body), label(jstr(s, "version"), {"caption", "dim-label"}));
    addItems(c, c->body, jarr(set, "layout"), 0);
}

} // namespace

void extensionSettingsDialog(const std::string &oid)
{
    st().call("extensionSettingsOpen", J{{"oid", oid}});
    auto c = std::make_shared<ExtCtx>();
    c->oid = oid;
    c->dlg = adw_dialog_new();
    adw_dialog_set_title(c->dlg, jstr(extRow(oid), "name").c_str());
    adw_dialog_set_content_width(c->dlg, 480);
    adw_dialog_set_content_height(c->dlg, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    AdwDialog *dlg = c->dlg;
    onClick(cancel, [dlg] { adw_dialog_close(dlg); });
    c->save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(c->save, "suggested-action");
    gtk_widget_set_name(c->save, "ext-settings-save");
    onClick(c->save, [c] { st().call("extensionSettingsSave", J{{"values", Jv(json_node_copy(c->values))}}); });
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), c->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    c->banner = adw_banner_new("");
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), c->banner);
    c->body = vbox(sp::m);
    setMargins(c->body, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), c->body);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(c->dlg, tv);
    st().watch(c->body, "extensions", [c] { render(c); });
    on(c->dlg, "closed", [c] {
        c->closing = true;
        st().call("extensionSettingsClose");
    });
    presentOver(c->dlg);
}

} // namespace sui
} // namespace loom::gtk
