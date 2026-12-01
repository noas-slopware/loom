// Drag and drop import (win_dragdrop, win_import_dups): files dropped on the window are copied into an import location
// of the Core (importFiles). Images only are not an import; no import location gives Roon's "Import error".
#include "settings.h"
#include "../menus.h"
#include "../weblinks.h"

#include <adwaita.h>

#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

JsonArray *importItems()
{
    JsonArray *items = jarr(st().propObj("importLocations"), "items");
    return jlen(items) ? items : jarr(st().propObj("storage"), "importLocations");
}

bool imageOnly(const std::vector<std::string> &paths)
{
    for (const std::string &p : paths) {
        const std::string l = lower(p);
        const bool img = l.size() > 4 && (l.ends_with(".jpg") || l.ends_with(".jpeg") || l.ends_with(".png") || l.ends_with(".gif") || l.ends_with(".webp"));
        if (!img)
            return false;
    }
    return !paths.empty();
}

} // namespace

// win_dragdrop: "Do you want to copy these files to your Roon library?"
void importDialog(const std::vector<std::string> &paths)
{
    if (paths.empty() || imageOnly(paths))
        return;
    if (!jlen(importItems())) {
        AdwDialog *e = adw_alert_dialog_new("Import error", "No import locations are available. Please add or enable one before importing.");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(e), "ok", "OK");
        g_signal_connect(e, "response", cb(+[](AdwAlertDialog *, const char *, gpointer) { openSettings("storage"); }), nullptr);
        app().present(e);
        return;
    }
    struct Ctx {
        std::vector<std::string> paths;
        std::string location;
        AdwDialog *dlg;
    };
    auto c = std::make_shared<Ctx>();
    c->paths = paths;
    c->dlg = adw_dialog_new();
    adw_dialog_set_title(c->dlg, "Import");
    adw_dialog_set_content_width(c->dlg, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [c] { adw_dialog_close(c->dlg); });
    GtkWidget *copy = gtk_button_new_with_label("Yes, copy!");
    gtk_widget_add_css_class(copy, "suggested-action");
    gtk_widget_set_name(copy, "import-copy");
    onClick(copy, [c] {
        J a{{"paths", Jv::strings(c->paths)}};
        if (!c->location.empty())
            a.set("location", c->location);
        st().call("importFiles", a);
        adw_dialog_close(c->dlg);
    });
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), copy);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    group(page, nullptr, (std::string("Do you want to copy these files to your Roon library?\n\n") + std::to_string(paths.size()) +
                          (paths.size() == 1 ? " item" : " items")).c_str());
    GtkWidget *g = group(page, "Copy these files to:");
    GtkWidget *first = nullptr;
    JsonArray *items = importItems();
    for (guint i = 0; i < jlen(items); ++i) {
        JsonObject *it = jat(items, i);
        const std::string oid = jstr(it, "oid");
        GtkWidget *ck = gtk_check_button_new();
        if (first)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(ck), GTK_CHECK_BUTTON(first));
        else
            first = ck;
        if (jbool(it, "current") || jlen(items) == 1) {
            gtk_check_button_set_active(GTK_CHECK_BUTTON(ck), TRUE);
            c->location = oid;
        }
        GtkWidget *row = actionRow(jstr(it, "name"), jstr(it, "freeText"));
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), ck);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), ck);
        gtk_widget_set_sensitive(row, jbool(it, "online", true));
        gtk_widget_set_name(ck, "import-location-choice");
        on(ck, "toggled", [c, ck, oid] {
            if (gtk_check_button_get_active(GTK_CHECK_BUTTON(ck)))
                c->location = oid;
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    }
    GtkWidget *g2 = group(page, nullptr);
    GtkWidget *leave = actionRow("If you would prefer to leave them where they are, you can Add A Folder.");
    adw_action_row_set_title_lines(ADW_ACTION_ROW(leave), 0);
    GtkWidget *addFolder = rowButton("Add A Folder", [c] {
        adw_dialog_close(c->dlg);
        openStorageForm(nullptr);
    }, {"flat"});
    gtk_widget_set_name(addFolder, "import-add-folder");
    adw_action_row_add_suffix(ADW_ACTION_ROW(leave), addFolder);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), leave);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(c->dlg, tv);
    app().present(c->dlg);
}

// win_import_dups: the duplicates an import found, picked one by one.
void watchImportDuplicates()
{
    static AdwDialog *open = nullptr;
    st().watch(nullptr, "importStatus", [] {
        JsonObject *is = st().propObj("importStatus");
        JsonArray *dups = jarr(is, "duplicates");
        if (!jlen(dups) || open)
            return;
        open = adw_dialog_new();
        g_object_add_weak_pointer(G_OBJECT(open), reinterpret_cast<gpointer *>(&open));
        adw_dialog_set_title(open, jstr(is, "duplicatesTitle").empty() ? "Import duplicates" : jstr(is, "duplicatesTitle").c_str());
        adw_dialog_set_content_width(open, 560);
        adw_dialog_set_content_height(open, 560);
        GtkWidget *tv = adw_toolbar_view_new();
        GtkWidget *hdr = adw_header_bar_new();
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
        adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
        GtkWidget *cancel = gtk_button_new_with_label("Cancel");
        onClick(cancel, [] {
            st().call("importDuplicatesDismiss");
            if (open)
                adw_dialog_close(open);
        });
        GtkWidget *go = gtk_button_new_with_label("Import 0 duplicates");
        gtk_widget_add_css_class(go, "suggested-action");
        gtk_widget_set_name(go, "import-dups");
        adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
        adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), go);
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
        GtkWidget *page = adw_preferences_page_new();
        group(page, nullptr, ((jstr(is, "duplicatesText").empty() ? std::string("Duplicate files were found while importing.") : jstr(is, "duplicatesText")) + "\n" +
                              (jstr(is, "duplicatesHint").empty() ? std::string("Select which files you would like to import.") : jstr(is, "duplicatesHint"))).c_str());
        GtkWidget *g = group(page, nullptr);
        auto picked = std::make_shared<std::vector<std::pair<std::string, GtkWidget *>>>();
        auto update = [go, picked] {
            int n = 0;
            for (auto &[p, ck] : *picked)
                n += gtk_check_button_get_active(GTK_CHECK_BUTTON(ck));
            gtk_button_set_label(GTK_BUTTON(go), n == 1 ? "Import 1 duplicate" : ("Import " + std::to_string(n) + " duplicates").c_str());
            gtk_widget_set_sensitive(go, n > 0);
        };
        for (guint i = 0; i < jlen(dups); ++i) {
            JsonObject *dp = jat(dups, i);
            JsonObject *ex = jobj(dp, "existingTrack");
            GtkWidget *row = actionRow(jstr(dp, "fileName"), jstr(ex, "title") + (jstr(ex, "artist").empty() ? "" : " · " + jstr(ex, "artist")) +
                                                                 (jstr(ex, "contentSource").empty() ? "" : " · " + jstr(ex, "contentSource")));
            GtkWidget *ck = gtk_check_button_new();
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), ck);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), ck);
            picked->push_back({jstr(dp, "path"), ck});
            on(ck, "toggled", update);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
        update();
        onClick(go, [picked] {
            std::vector<std::string> paths;
            for (auto &[p, ck] : *picked)
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(ck)))
                    paths.push_back(p);
            st().call("importDuplicates", J{{"paths", Jv::strings(paths)}});
            if (open)
                adw_dialog_close(open);
        });
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
        adw_dialog_set_child(open, tv);
        app().present(open);
    });
}

} // namespace sui

void installImportDrop(GtkWidget *window)
{
    GtkDropTarget *dt = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(dt, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double, gpointer) -> gboolean {
        std::vector<std::string> paths;
        for (GSList *l = static_cast<GSList *>(g_value_get_boxed(value)); l; l = l->next) {
            char *p = g_file_get_path(G_FILE(l->data));
            if (p)
                paths.push_back(p);
            g_free(p);
        }
        sui::importDialog(paths);
        return !paths.empty();
    }), nullptr);
    gtk_widget_add_controller(window, GTK_EVENT_CONTROLLER(dt));
    sui::watchImportDuplicates();
    watchShareErrors();   // group C's other app-wide dialog
}

} // namespace loom::gtk
