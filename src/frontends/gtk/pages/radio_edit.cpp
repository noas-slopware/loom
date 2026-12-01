// Roon's "Edit station" dialog (a station row's menu): name, description, website and stream URLs are editable, the
// rest (location, frequency, band, languages) is shown. liveRadioStationEdit loads it into liveRadio.stationEdit,
// liveRadioStationSave writes it back, liveRadioStationClose goes out when the dialog closes.
#include "lists.h"

#include <algorithm>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Editor {
    AdwDialog *dlg = nullptr;
    GtkWidget *save = nullptr, *stack = nullptr, *body = nullptr;
    GtkWidget *name = nullptr, *description = nullptr, *website = nullptr, *urlsBox = nullptr;
    std::string key, builtFor;
    std::vector<GtkWidget *> urlRows;
    bool dirty = false;
};

bool httpUrl(const std::string &u) { return hasPrefix(u, "http://") || hasPrefix(u, "https://"); }

void refresh(Editor *e)
{
    bool bad = false;
    for (GtkWidget *r : e->urlRows) {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(r));
        const bool invalid = !t.empty() && !httpUrl(t);
        bad = bad || invalid;
        if (invalid) {
            gtk_widget_add_css_class(r, "error");
            gtk_widget_set_tooltip_text(r, "Please enter a valid HTTP or HTTPS URL");
        } else {
            gtk_widget_remove_css_class(r, "error");
            gtk_widget_set_tooltip_text(r, nullptr);
        }
    }
    const std::string n = gtk_editable_get_text(GTK_EDITABLE(e->name));
    gtk_widget_set_sensitive(e->save, e->dirty && !bad && !n.empty());
}

void addUrlRow(Editor *e, const std::string &url)
{
    GtkWidget *row = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "Stream URL");
    gtk_editable_set_text(GTK_EDITABLE(row), url.c_str());
    gtk_widget_set_name(row, ("station-url-" + std::to_string(e->urlRows.size())).c_str());
    GtkWidget *rm = iconButton("list-remove-symbolic", "Remove this URL", {"flat", "circular"});
    gtk_widget_set_valign(rm, GTK_ALIGN_CENTER);
    adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), rm);
    on(row, "changed", [e] {
        e->dirty = true;
        refresh(e);
    });
    onClick(rm, [e, row] {
        e->urlRows.erase(std::remove(e->urlRows.begin(), e->urlRows.end(), row), e->urlRows.end());
        adw_preferences_group_remove(ADW_PREFERENCES_GROUP(e->urlsBox), row);
        e->dirty = true;
        refresh(e);
    });
    e->urlRows.push_back(row);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(e->urlsBox), row);
}

void build(Editor *e, JsonObject *st)
{
    clearChildren(e->body);
    e->urlRows.clear();
    e->dirty = false;
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g1 = adw_preferences_group_new();
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g1));
    auto entry = [&](const char *title, const std::string &value, const char *name) {
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        gtk_editable_set_text(GTK_EDITABLE(row), value.c_str());
        gtk_widget_set_name(row, name);
        on(row, "changed", [e] {
            e->dirty = true;
            refresh(e);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), row);
        return row;
    };
    e->name = entry("Name", jstr(st, "name"), "station-name");
    e->description = entry("Description", jstr(st, "description"), "station-description");
    e->website = entry("Website", jstr(st, "website"), "station-website");
    e->urlsBox = adw_preferences_group_new();
    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(e->urlsBox), "Stream URLs");
    GtkWidget *add = iconButton("list-add-symbolic", "Add a stream URL", {"flat", "circular"});
    gtk_widget_set_name(add, "station-add-url");
    adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(e->urlsBox), add);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(e->urlsBox));
    JsonArray *urls = jarr(st, "urls");
    for (guint i = 0; i < jlen(urls); ++i)
        addUrlRow(e, jstrAt(urls, i));
    onClick(add, [e] {
        addUrlRow(e, "");
        e->dirty = true;
        refresh(e);
    });
    GtkWidget *info = adw_preferences_group_new();
    auto fact = [&](const char *title, const std::string &v) {
        if (v.empty())
            return;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(v).c_str());
        gtk_widget_add_css_class(row, "property");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(info), row);
    };
    fact("Location", jstr(st, "location"));
    fact("Frequency", jstr(st, "frequency"));
    fact("Band", jstr(st, "band"));
    std::string langs;
    for (guint i = 0; i < jlen(jarr(st, "languages")); ++i)
        langs += (langs.empty() ? "" : ", ") + jstrAt(jarr(st, "languages"), i);
    fact("Languages", langs);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(info));
    gtk_widget_set_vexpand(page, TRUE);
    gtk_box_append(GTK_BOX(e->body), page);
    refresh(e);
}

void render(Editor *e)
{
    JsonObject *st = jobj(S().propObj("liveRadio"), "stationEdit");
    if (!st || jstr(st, "key") != e->key) {
        adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "loading");
        return;
    }
    const std::string sig = jsonText(S().prop("liveRadio"));
    if (sig != e->builtFor) {
        e->builtFor = sig;
        build(e, st);
    }
    adw_view_stack_set_visible_child_name(ADW_VIEW_STACK(e->stack), "form");
}

} // namespace

void openStationEditor(const std::string &key)
{
    if (key.empty())
        return;
    S().call("liveRadioStationEdit", J{{"key", key}});
    auto *e = new Editor;
    e->key = key;
    e->dlg = adw_dialog_new();
    adw_dialog_set_title(e->dlg, "Edit station");
    adw_dialog_set_content_width(e->dlg, 480);
    adw_dialog_set_content_height(e->dlg, 620);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    e->save = gtk_button_new_with_label("Save");
    gtk_widget_set_name(e->save, "station-save");
    addClasses(e->save, {"suggested-action"});
    gtk_widget_set_sensitive(e->save, FALSE);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), e->save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    e->stack = adw_view_stack_new();
    e->body = vbox(0);
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), spinnerPage(), "loading");
    adw_view_stack_add_named(ADW_VIEW_STACK(e->stack), e->body, "form");
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), e->stack);
    adw_dialog_set_child(e->dlg, tv);
    onClick(cancel, [e] { adw_dialog_close(e->dlg); });
    onClick(e->save, [e] {
        std::vector<std::string> urls;
        for (GtkWidget *r : e->urlRows) {
            const std::string t = gtk_editable_get_text(GTK_EDITABLE(r));
            if (!t.empty())
                urls.push_back(t);
        }
        S().call("liveRadioStationSave", J{{"key", e->key}, {"name", std::string(gtk_editable_get_text(GTK_EDITABLE(e->name)))},
                                           {"description", std::string(gtk_editable_get_text(GTK_EDITABLE(e->description)))},
                                           {"website", std::string(gtk_editable_get_text(GTK_EDITABLE(e->website)))}, {"urls", Jv::strings(urls)}});
        adw_dialog_close(e->dlg);
    });
    S().watch(e->stack, "liveRadio", [e] { render(e); });
    g_object_set_data_full(G_OBJECT(e->dlg), "editor", e, +[](gpointer p) { delete static_cast<Editor *>(p); });
    on(e->dlg, "closed", [] { S().call("liveRadioStationClose"); });
    app().present(e->dlg);
}

} // namespace loom::gtk
