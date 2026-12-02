// Roon's drag and drop import (import.broo win_dragdrop, importlocation_picker, win_import_dups): files or folders dropped on the
// window are copied into the library's import location by loomd (importFiles), after Roon's question "Do you want to copy these files
// to your Roon library?". A drop of http(s) links or of image files only is not an import. Duplicates come back in
// importStatus.duplicates and get Roon's "Duplicate files were found while importing." dialog. docs/ipc-protocol.md "Import".
#include "shell.h"
#include "spacing.h"

#include "pages/settings.h"
#include "widgets.h"

#include <adwaita.h>

#include <memory>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

bool imageOnly(const std::vector<std::string> &paths)
{
    static const char *exts[] = {".tif", ".tiff", ".bmp", ".gif", ".jpg", ".jpeg", ".png"};
    for (const std::string &p : paths) {
        if (g_file_test(p.c_str(), G_FILE_TEST_IS_DIR))
            return false;
        const std::string l = lower(p);
        bool img = false;
        for (const char *e : exts)
            img = img || (l.size() > strlen(e) && l.compare(l.size() - strlen(e), std::string::npos, e) == 0);
        if (!img)
            return false;
    }
    return !paths.empty();
}

// The location rows (importlocation_picker): name, "N GB free", the offline reason; the chosen one is remembered on the Core.
GtkWidget *locationPicker(const std::shared_ptr<std::string> &chosen)
{
    GtkWidget *box = vbox(sp::s);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_name(list, "import-locations");
    GtkWidget *notice = label("", {"error", "caption"});
    gtk_label_set_wrap(GTK_LABEL(notice), TRUE);
    gtk_box_append(GTK_BOX(box), list);
    gtk_box_append(GTK_BOX(box), notice);
    GtkWidget *add = gtk_button_new_with_label("Add location");
    addClasses(add, {"flat"});
    gtk_widget_set_halign(add, GTK_ALIGN_START);
    gtk_widget_set_name(add, "import-add-location");
    onClick(add, [] { sui::openStorageForm(nullptr); });
    gtk_box_append(GTK_BOX(box), add);
    S().watch(list, "importLocations", [list, notice, chosen] {
        clearChildren(list);
        JsonObject *il = S().propObj("importLocations");
        JsonArray *items = jarr(il, "items");
        if (chosen->empty())
            for (guint i = 0; i < jlen(items); ++i)
                if (jbool(jat(items, i), "current") || (chosen->empty() && jbool(jat(items, i), "online")))
                    *chosen = jstr(jat(items, i), "oid");
        GtkWidget *group = nullptr;
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            const std::string oid = jstr(it, "oid");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(it, "name").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jbool(it, "online") ? jstr(it, "freeText").c_str() : jstr(it, "offlineReason").c_str());
            GtkWidget *check = gtk_check_button_new();
            if (group)
                gtk_check_button_set_group(GTK_CHECK_BUTTON(check), GTK_CHECK_BUTTON(group));
            else
                group = check;
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), oid == *chosen);
            gtk_widget_set_sensitive(row, jbool(it, "online"));
            gtk_widget_set_name(check, ("import-location-" + std::to_string(i)).c_str());
            on(check, "toggled", [check, oid, chosen] {
                if (!gtk_check_button_get_active(GTK_CHECK_BUTTON(check)) || *chosen == oid)
                    return;
                *chosen = oid;
                S().call("importLocationSet", J{{"oid", oid}});   // lastimportlocation
            });
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_label_set_text(GTK_LABEL(notice), jstr(il, "notice").c_str());
        gtk_widget_set_visible(notice, !jstr(il, "notice").empty());
    });
    return box;
}

} // namespace

void openImportDialog(const std::vector<std::string> &paths)
{
    JsonObject *il = S().propObj("importLocations");
    if (!jlen(jarr(il, "items"))) {
        AdwDialog *e = adw_alert_dialog_new("Import error", "No import locations are available. Please add or enable one before importing.");
        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(e), "ok", "OK");
        app().present(e);
        return;
    }
    int dirs = 0;
    for (const std::string &p : paths)
        dirs += g_file_test(p.c_str(), G_FILE_TEST_IS_DIR) ? 1 : 0;
    AdwDialog *d = adw_alert_dialog_new("Do you want to copy these files to your Roon library?", nullptr);
    GtkWidget *box = vbox(sp::m);
    GtkWidget *leave = markupLabel("If you would prefer to leave them where they are, you can <a href=\"loom-addfolder:\">Add A Folder</a>.", {}, 0.5f);
    gtk_label_set_wrap(GTK_LABEL(leave), TRUE);
    gtk_label_set_justify(GTK_LABEL(leave), GTK_JUSTIFY_CENTER);
    g_signal_connect_object(leave, "activate-link", cb(+[](GtkLabel *, const char *, gpointer dlg) -> gboolean {
        adw_dialog_close(ADW_DIALOG(dlg));
        sui::openStorageForm(nullptr);
        return TRUE;
    }), d, GConnectFlags(0));
    gtk_box_append(GTK_BOX(box), leave);
    gtk_box_append(GTK_BOX(box), label("Copy these files to:", {"heading"}));
    auto chosen = std::make_shared<std::string>();
    gtk_box_append(GTK_BOX(box), locationPicker(chosen));
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "copy", "Yes, copy!", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "copy", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "copy");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto *ctx = new std::pair<std::vector<std::string>, std::shared_ptr<std::string>>(paths, chosen);
    g_object_set_data_full(G_OBJECT(d), "import", ctx, +[](gpointer p) { delete static_cast<std::pair<std::vector<std::string>, std::shared_ptr<std::string>> *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "copy") != 0)
            return;
        auto *c = static_cast<std::pair<std::vector<std::string>, std::shared_ptr<std::string>> *>(g_object_get_data(G_OBJECT(dlg), "import"));
        J args{{"paths", Jv::strings(c->first)}};
        if (!c->second->empty())
            args.set("location", *c->second);
        S().call("importFiles", args);
        busySpinner("Adding...", "importStatus");
    }), nullptr);
    (void)dirs;
    app().present(d);
}

// win_import_dups: the duplicates loomd found, a check per row, "Import 1 duplicate" / "Import N duplicates" and "Cancel".
void watchImportDuplicates()
{
    auto *open = new bool(false);
    S().watch(app().win, "importStatus", [open] {
        JsonObject *is = S().propObj("importStatus");
        JsonArray *dups = jarr(is, "duplicates");
        if (!jlen(dups) || *open)
            return;
        *open = true;
        AdwDialog *d = adw_dialog_new();
        adw_dialog_set_title(d, jstr(is, "duplicatesTitle").empty() ? "Import duplicates" : jstr(is, "duplicatesTitle").c_str());
        adw_dialog_set_content_width(d, 640);
        adw_dialog_set_content_height(d, 520);
        GtkWidget *tv = adw_toolbar_view_new();
        GtkWidget *hb = adw_header_bar_new();
        adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
        GtkWidget *cancel = gtk_button_new_with_label("Cancel");
        gtk_widget_set_name(cancel, "dups-cancel");
        adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
        GtkWidget *go = gtk_button_new_with_label("");
        gtk_widget_add_css_class(go, "suggested-action");
        gtk_widget_set_name(go, "dups-import");
        adw_header_bar_pack_end(ADW_HEADER_BAR(hb), go);
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
        GtkWidget *sw = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        GtkWidget *box = vbox(sp::m);
        setMargins(box, sp::m, sp::l, sp::l, sp::l);
        GtkWidget *h = label(jstr(is, "duplicatesText").empty() ? "Duplicate files were found while importing." : jstr(is, "duplicatesText"), {"heading"});
        gtk_label_set_wrap(GTK_LABEL(h), TRUE);
        gtk_box_append(GTK_BOX(box), h);
        gtk_box_append(GTK_BOX(box), label(jstr(is, "duplicatesHint").empty() ? "Select which files you would like to import." : jstr(is, "duplicatesHint"), {"dim-label"}));
        GtkWidget *list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(list, "boxed-list");
        gtk_widget_set_name(list, "dups-list");
        auto chosen = std::make_shared<std::set<std::string>>();
        auto syncGo = [go, chosen] {
            const size_t n = chosen->size();
            gtk_button_set_label(GTK_BUTTON(go), n == 1 ? "Import 1 duplicate" : ("Import " + std::to_string(n) + " duplicates").c_str());
            gtk_widget_set_sensitive(go, n > 0);
        };
        // Roon's columns: "New file name", "Existing track", "Source" (a row's title, subtitle and suffix here)
        for (guint i = 0; i < jlen(dups); ++i) {
            JsonObject *dp = jat(dups, i);
            JsonObject *ex = jobj(dp, "existingTrack");
            const std::string path = jstr(dp, "path");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(dp, "fileName").c_str());
            std::string existing = jstr(ex, "title");
            if (!jstr(ex, "artist").empty())
                existing += " - " + jstr(ex, "artist");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), existing.c_str());
            GtkWidget *check = gtk_check_button_new();
            gtk_widget_set_name(check, ("dups-check-" + std::to_string(i)).c_str());
            on(check, "toggled", [check, path, chosen, syncGo] {
                if (gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
                    chosen->insert(path);
                else
                    chosen->erase(path);
                syncGo();
            });
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
            // SH-85: the info icon (and a double click) opens dialog_extended_track_info for the existing track
            if (!jstr(ex, "oid").empty()) {
                const std::string existingOid = jstr(ex, "oid");
                GtkWidget *info = iconButton("dialog-information-symbolic", "Track info", {"flat", "circular"});
                gtk_widget_set_valign(info, GTK_ALIGN_CENTER);
                gtk_widget_set_name(info, ("dups-info-" + std::to_string(i)).c_str());
                onClick(info, [existingOid] { S().call("itemAction", J{{"kind", "track"}, {"oid", existingOid}, {"action", "fileInfo"}}); });
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), info);
                GtkGesture *dbl = gtk_gesture_click_new();
                g_signal_connect_data(dbl, "pressed", cb(+[](GtkGestureClick *, int n, double, double, gpointer ud) {
                    if (n == 2)
                        S().call("itemAction", J{{"kind", "track"}, {"oid", *static_cast<std::string *>(ud)}, {"action", "fileInfo"}});
                }), new std::string(existingOid), +[](gpointer p, GClosure *) { delete static_cast<std::string *>(p); }, GConnectFlags(0));
                gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(dbl));
            }
            const std::string src = jstr(ex, "contentSource").empty() ? jstr(ex, "source") : jstr(ex, "contentSource");
            if (!src.empty())
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(src, {"dim-label", "caption"}));
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        GtkWidget *cols = label("New file name  ·  Existing track  ·  Source", {"caption-heading", "dim-label"});
        gtk_box_append(GTK_BOX(box), cols);
        gtk_box_append(GTK_BOX(box), list);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
        adw_dialog_set_child(d, tv);
        syncGo();
        auto *done = new bool(false);
        onClick(go, [d, chosen, done] {
            std::vector<std::string> paths(chosen->begin(), chosen->end());
            S().call("importDuplicates", J{{"paths", Jv::strings(paths)}});
            *done = true;
            adw_dialog_close(d);
        });
        onClick(cancel, [d] { adw_dialog_close(d); });
        g_object_set_data_full(G_OBJECT(d), "done", done, +[](gpointer p) { delete static_cast<bool *>(p); });
        on(d, "closed", [open, done] {
            *open = false;
            if (!*done)
                S().call("importDuplicatesDismiss");
        });
        app().present(d);
    });
}

void installImportDrop()
{
    GtkDropTarget *t = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
    g_signal_connect(t, "drop", cb(+[](GtkDropTarget *, const GValue *value, double, double, gpointer) -> gboolean {
        if (!G_VALUE_HOLDS(value, GDK_TYPE_FILE_LIST))
            return FALSE;
        std::vector<std::string> paths;
        for (GSList *l = static_cast<GSList *>(g_value_get_boxed(value)); l; l = l->next) {
            gchar *uri = g_file_get_uri(G_FILE(l->data));
            const bool web = uri && (g_str_has_prefix(uri, "http://") || g_str_has_prefix(uri, "https://"));
            g_free(uri);
            if (web)
                continue;   // Roon ignores dropped links
            if (gchar *p = g_file_get_path(G_FILE(l->data))) {
                paths.emplace_back(p);
                g_free(p);
            }
        }
        if (paths.empty() || imageOnly(paths))
            return FALSE;   // "got drop of image files only": not an import
        openImportDialog(paths);
        return TRUE;
    }), nullptr);
    gtk_widget_add_controller(GTK_WIDGET(app().win), GTK_EVENT_CONTROLLER(t));
    watchImportDuplicates();
}

// Scripted runs cannot drop files: act:import-hook=<path> opens the same dialog.
GtkWidget *importStepHook()
{
    GtkWidget *w = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_name(w, "import-hook");
    gtk_widget_set_can_target(w, FALSE);
    setStepAction(w, [](const std::string &path) { openImportDialog({path}); });
    return w;
}

} // namespace loom::gtk
