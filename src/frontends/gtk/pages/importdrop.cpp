// Drag and drop import (win_dragdrop, win_import_dups): files dropped on the window are copied into an import location
// of the Core (importFiles). Images only are not an import; no import location gives Roon's "Import error".
#include "settings.h"
#include "../menus.h"
#include "../editparts.h"
#include "../wizards.h"
#include "pages.h"
#include "../sandbox.h"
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

// Screenshot hooks of group C's dialogs (--page home --key "open=<name>"); a hook only opens the dialog.
static void registerShotHooks()
{
    auto &h = pageShotHooks();
    auto st2 = [] { return &app().store; };
    h["editor-album"] = [st2]() -> GtkWidget * { openMetadataEditor("album", jstr(st2()->propObj("editInfo"), "oid")); return nullptr; };
    h["editor-track"] = []() -> GtkWidget * { openMetadataEditor("track", "8208"); return nullptr; };
    h["editor-artist"] = []() -> GtkWidget * { openMetadataEditor("artist", "26049"); return nullptr; };
    h["editor-multi"] = []() -> GtkWidget * { openMultiEditor("album", J{{"kind", "album"}, {"oids", Jv::strings({"14129", "14130"})}}); return nullptr; };
    h["identify"] = []() -> GtkWidget * { openIdentify("14129"); return nullptr; };
    h["disc-identify"] = []() -> GtkWidget * { openDiscIdentify("14129", 2, 3); return nullptr; };
    h["albumizer"] = []() -> GtkWidget * { openAlbumizer({"14129"}, {}); return nullptr; };
    h["sharecard"] = []() -> GtkWidget * { openShareCard("album", "14129"); return nullptr; };
    h["share-error"] = []() -> GtkWidget * { showShareError("NotAvailableNoServices"); return nullptr; };
    h["share-link-track"] = []() -> GtkWidget * { openShareEntry("track", "8208", true); return nullptr; };
    h["share-link-artist"] = []() -> GtkWidget * { openShareEntry("artist", "26049", true); return nullptr; };
    h["share-link"] = []() -> GtkWidget * { openShareEntry("album", "14129", true); return nullptr; };
    h["export"] = []() -> GtkWidget * { openExportCards(J{{"kind", "album"}, {"oid", "14129"}}); return nullptr; };
    h["import"] = []() -> GtkWidget * { sui::importDialog({"/home/user/Music/new album"}); return nullptr; };
    h["import-location"] = []() -> GtkWidget * { sui::importLocationPicker({}); return nullptr; };
    h["ext-settings"] = []() -> GtkWidget * {
        JsonArray *ex = app().store.propArr("extensions");
        for (guint i = 0; i < jlen(ex); ++i)
            if (jbool(jat(ex, i), "supportsSettings")) {
                sui::extensionSettingsDialog(jstr(jat(ex, i), "oid"));
                break;
            }
        return nullptr;
    };
    h["exports"] = []() -> GtkWidget * { exportsList(); return nullptr; };
    h["profile-new"] = []() -> GtkWidget * { sui::profileDialog(nullptr); return nullptr; };
    h["profile-edit"] = []() -> GtkWidget * { sui::profileDialog(jat(app().store.propArr("profiles"), 0)); return nullptr; };
    h["image"] = []() -> GtkWidget * { editImageDialog([](const std::string &) {}); return nullptr; };
    h["credits"] = []() -> GtkWidget * {
        auto cs = std::make_shared<CreditsState>();
        JsonArray *b = jarr(jobj(app().store.propObj("editInfo"), "credits"), "base");
        for (guint i = 0; i < jlen(b); ++i) {
            cs->base.push_back(J(jat(b, i)));
            cs->removed.push_back(i == 0);
        }
        editCreditsDialog("album", cs, [] {});
        return nullptr;
    };
    h["revert"] = []() -> GtkWidget * { revertEditsDialog(jarr(app().store.propObj("editInfo"), "revert"), [](const std::vector<std::string> &) {}); return nullptr; };
    h["role"] = []() -> GtkWidget * { pickRole([](const std::string &) {}); return nullptr; };
    h["tags"] = []() -> GtkWidget * { openTagPicker(GTK_WIDGET(app().win), "album", "14129"); return nullptr; };
    h["remove-tag"] = []() -> GtkWidget * {
        GtkWidget *anchor = GTK_WIDGET(app().win);
        openRemoveTagMenu(anchor, gtk_widget_get_width(anchor) / 2.0, gtk_widget_get_height(anchor) / 3.0, "Favourites", "track", "61422508");
        return nullptr;
    };
    h["genre"] = []() -> GtkWidget * { openGenreEditorRoon("J-Pop", "70002"); return nullptr; };
    h["playlist-picker"] = []() -> GtkWidget * { openPlaylistPicker("album", "14129", J(), true); return nullptr; };
    h["file-tags"] = []() -> GtkWidget * {
        JsonObject *f = jobj(app().store.propObj("nowPlayingFile"), "file");
        fileTagsDialog(jstr(f, "path"), jarr(f, "fileTags"));
        return nullptr;
    };
    // LOOM_GTK_FIXTURE=<json file> (test runs only): its top-level keys are set as props (the mock echoes setProp) before a
    // hook opens its dialog, for dialogs whose data only follows a call the mock doesn't answer.
    if (const char *fx = g_getenv("LOOM_GTK_FIXTURE"); fx && sandboxed()) {
        for (auto &[name, fn] : h) {
            auto inner = fn;
            fn = [inner, path = std::string(fx)]() -> GtkWidget * {
                if (JsonNode *n = jsonParse([&] {
                        gchar *t = nullptr;
                        g_file_get_contents(path.c_str(), &t, nullptr, nullptr);
                        std::string s = t ? t : "";
                        g_free(t);
                        return s;
                    }())) {
                    JsonObject *o = json_node_get_object(n);
                    GList *keys = json_object_get_members(o);
                    for (GList *k = keys; k; k = k->next)
                        app().store.setProp(static_cast<const char *>(k->data), Jv(json_node_copy(json_object_get_member(o, static_cast<const char *>(k->data)))));
                    g_list_free(keys);
                    json_node_unref(n);
                }
                return inner();
            };
        }
    }
}

void installImportDrop(GtkWidget *window)
{
    registerShotHooks();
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
    sui::watchBackupProgress();   // win_backup_in_progress, win_backup_restore, dialog_delete_backup
    watchShareErrors();   // group C's other app-wide dialog
}

} // namespace loom::gtk
