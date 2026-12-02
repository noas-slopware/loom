// Roon's playlist folder dialogs (desktopplaylistbrowser.broo): dialog_new_folder_or_rename (the folder's path over a "Name" input,
// "Enter a valid name"), dialog_delete_folder (the count line, the question and "Playlists and subfolders will be permanently
// deleted."), dialog_move_folders ("Move folder", a tree, "Move here" only where the folder can go) and dialog_playlist_folder_browser
// ("Move playlist" / "Copy playlist" with "Move here" / "Copy here"; both have a "New folder" link). Folders are the
// `playlistFolders` prop ({id, name, parentId, count, custom}); calls createPlaylistFolder, renamePlaylistFolder,
// deletePlaylistFolder, playlistFolderMove, movePlaylist and copyPlaylistToFolder (docs/ipc-protocol.md "Library browsers").
#include "lists.h"
#include "../spacing.h"

#include "../menus.h"
#include "../shell.h"

#include <adwaita.h>

#include <functional>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

JsonObject *folderById(const std::string &id)
{
    JsonArray *fl = S().propArr("playlistFolders");
    for (guint i = 0; i < jlen(fl); ++i)
        if (jstr(jat(fl, i), "id") == id)
            return jat(fl, i);
    return nullptr;
}

// "Playlists" > ... > the folder (the root is "Playlists")
std::vector<std::string> pathOf(const std::string &id)
{
    std::vector<std::string> out;
    std::string cur = id;
    for (int guard = 0; !cur.empty() && guard < 32; ++guard) {
        JsonObject *f = folderById(cur);
        if (!f)
            break;
        out.insert(out.begin(), jstr(f, "name"));
        cur = jstr(f, "parentId");
    }
    out.insert(out.begin(), "Playlists");
    return out;
}

GtkWidget *pathHeader(const std::vector<std::string> &names)
{
    GtkWidget *wb = adw_wrap_box_new();
    adw_wrap_box_set_child_spacing(ADW_WRAP_BOX(wb), sp::xs);
    for (size_t i = 0; i < names.size(); ++i) {
        if (i)
            adw_wrap_box_append(ADW_WRAP_BOX(wb), gtk_image_new_from_icon_name("go-next-symbolic"));
        adw_wrap_box_append(ADW_WRAP_BOX(wb), label(names[i], {i + 1 == names.size() ? "heading" : "dim-label"}));
    }
    return wb;
}

bool isInside(const std::string &id, const std::string &ancestor)
{
    std::string cur = id;
    for (int guard = 0; !cur.empty() && guard < 32; ++guard) {
        if (cur == ancestor)
            return true;
        JsonObject *f = folderById(cur);
        cur = f ? jstr(f, "parentId") : std::string();
    }
    return false;
}

// The folder tree as rows (indented by depth), Roon folders only; "" = the root ("Playlists").
void folderRows(GtkWidget *list, const std::string &parent, int depth, const std::function<void(GtkWidget *, const std::string &, const std::string &)> &add)
{
    JsonArray *fl = S().propArr("playlistFolders");
    for (guint i = 0; i < jlen(fl); ++i) {
        JsonObject *f = jat(fl, i);
        if (jstr(f, "parentId") != parent || !jbool(f, "custom"))
            continue;
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(f, "name").c_str());
        GtkWidget *ic = gtk_image_new_from_icon_name("folder-symbolic");
        gtk_widget_set_margin_start(ic, depth * 18);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), ic);
        add(row, jstr(f, "id"), jstr(f, "name"));
        gtk_list_box_append(GTK_LIST_BOX(list), row);
        folderRows(list, jstr(f, "id"), depth + 1, add);
    }
}

// One picker dialog for "Move folder", "Move playlist" and "Copy playlist": a tree, "New folder", the action and "Cancel".
void folderPicker(const std::string &heading, const std::string &action, std::function<bool(const std::string &)> allowed,
                  std::function<void(const std::string &)> done)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, heading.c_str());
    adw_dialog_set_content_width(d, 440);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    GtkWidget *go = gtk_button_new_with_label(action.c_str());
    gtk_widget_add_css_class(go, "suggested-action");
    gtk_widget_set_name(go, "folder-picker-go");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), go);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *newFolder = gtk_button_new_with_label("New folder");
    addClasses(newFolder, {"flat"});
    gtk_widget_set_halign(newFolder, GTK_ALIGN_START);
    gtk_widget_set_name(newFolder, "folder-picker-new");
    gtk_box_append(GTK_BOX(box), newFolder);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_name(list, "folder-picker-list");
    gtk_box_append(GTK_BOX(box), list);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    auto chosen = std::make_shared<std::string>();
    auto rebuild = std::make_shared<std::function<void()>>();
    *rebuild = [list, go, chosen, allowed] {
        clearChildren(list);
        GtkWidget *group = nullptr;
        int n = 0;
        auto add = [&group, go, chosen, allowed, &n](GtkWidget *row, const std::string &id, const std::string &) {
            GtkWidget *check = gtk_check_button_new();
            if (group)
                gtk_check_button_set_group(GTK_CHECK_BUTTON(check), GTK_CHECK_BUTTON(group));
            else
                group = check;
            gtk_widget_set_name(check, ("folder-pick-" + std::to_string(n++)).c_str());
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), id == *chosen);
            gtk_widget_set_sensitive(row, allowed(id));
            on(check, "toggled", [check, id, chosen, go, allowed] {
                if (!gtk_check_button_get_active(GTK_CHECK_BUTTON(check)))
                    return;
                *chosen = id;
                gtk_widget_set_sensitive(go, allowed(id));
            });
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), check);
            adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
        };
        GtkWidget *rootRow = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(rootRow), "Playlists");
        adw_action_row_add_prefix(ADW_ACTION_ROW(rootRow), gtk_image_new_from_icon_name("folder-symbolic"));
        add(rootRow, "", "Playlists");
        gtk_list_box_append(GTK_LIST_BOX(list), rootRow);
        folderRows(list, "", 1, add);
        gtk_widget_set_sensitive(go, allowed(*chosen));
    };
    S().watch(list, "playlistFolders", [rebuild] { (*rebuild)(); });
    onClick(newFolder, [chosen] { folderNameDialog("", *chosen, ""); });
    onClick(cancel, [d] { adw_dialog_close(d); });
    onClick(go, [d, chosen, done] {
        done(*chosen);
        adw_dialog_close(d);
    });
    app().present(d);
}

} // namespace

// dialog_new_folder_or_rename: folderId set = rename it; else a new folder under parentId.
void folderNameDialog(const std::string &folderId, const std::string &parentId, const std::string &current)
{
    const bool rename = !folderId.empty();
    AdwDialog *d = adw_alert_dialog_new(rename ? "Rename folder" : "New folder", nullptr);
    GtkWidget *box = vbox(sp::m);
    std::vector<std::string> path = pathOf(rename ? folderId : parentId);
    if (!rename)
        path.push_back("New Folder");
    gtk_box_append(GTK_BOX(box), pathHeader(path));
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Name");
    gtk_editable_set_text(GTK_EDITABLE(entry), current.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_widget_set_name(entry, "folder-name");
    gtk_box_append(GTK_BOX(box), entry);
    GtkWidget *err = label("Enter a valid name", {"error", "caption"});
    gtk_widget_set_visible(err, FALSE);
    gtk_box_append(GTK_BOX(box), err);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "save", "Save", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "save", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "save");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto check = [entry, err, d] {
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(entry));
        const bool bad = t.find_first_not_of(" \t") == std::string::npos;
        gtk_widget_set_visible(err, bad);
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "save", !bad);
    };
    on(entry, "changed", check);
    check();
    auto *ids = new std::pair<std::string, std::string>(folderId, parentId);
    g_object_set_data_full(G_OBJECT(d), "ids", ids, +[](gpointer p) { delete static_cast<std::pair<std::string, std::string> *>(p); });
    g_object_set_data(G_OBJECT(d), "entry", entry);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "save") != 0)
            return;
        auto *p = static_cast<std::pair<std::string, std::string> *>(g_object_get_data(G_OBJECT(dlg), "ids"));
        const std::string name = gtk_editable_get_text(GTK_EDITABLE(g_object_get_data(G_OBJECT(dlg), "entry")));
        if (!p->first.empty())
            S().call("renamePlaylistFolder", J{{"folderId", p->first}, {"name", name}});
        else
            S().call("createPlaylistFolder", J{{"name", name}, {"parentId", p->second}});
        busySpinner(p->first.empty() ? "Creating..." : "Renaming...", "playlistFolders");
    }), nullptr);
    app().present(d);
    gtk_widget_grab_focus(entry);
}

// dialog_delete_folder
void deleteFolderDialog(const std::string &folderId, const std::string &name)
{
    JsonObject *f = folderById(folderId);
    // ST-221: Roon's get_all_sub_playlists / get_all_sub_folders (the folder rows' subPlaylists / subFolders: everything below it)
    gint64 pl = jhas(f, "subPlaylists") ? jint(f, "subPlaylists", 0) : jint(f, "count", 0);
    gint64 subs = 0;
    if (jhas(f, "subFolders")) {
        subs = jint(f, "subFolders", 0);
    } else {
        JsonArray *fl = S().propArr("playlistFolders");
        for (guint i = 0; i < jlen(fl); ++i)
            subs += jstr(jat(fl, i), "parentId") == folderId ? 1 : 0;
    }
    std::string body;
    if (pl || subs)
        body = "This folder contains " + std::to_string(pl) + (pl == 1 ? " playlist" : " playlists") + " and " + std::to_string(subs) +
               (subs == 1 ? " subfolder" : " subfolders") + ".\n\n";
    body += "Are you sure you want to delete the folder " + esc(name) + "?\n\n<b>Playlists and subfolders will be permanently deleted.</b>";
    AdwDialog *d = adw_alert_dialog_new("Delete folder", nullptr);
    adw_alert_dialog_set_body_use_markup(ADW_ALERT_DIALOG(d), TRUE);
    adw_alert_dialog_set_body(ADW_ALERT_DIALOG(d), body.c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "delete", "Delete", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "delete", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "delete", !f || jbool(f, "custom", true));   // Roon folders only
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_object_set_data_full(G_OBJECT(d), "id", g_strdup(folderId.c_str()), g_free);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "delete") == 0) {
            S().call("deletePlaylistFolder", J{{"folderId", static_cast<const char *>(g_object_get_data(G_OBJECT(dlg), "id"))}});
            busySpinner("Deleting...", "playlistFolders");
        }
    }), nullptr);
    app().present(d);
}

// dialog_move_folders: "Move here" is off on the folder itself and inside it ($can_move)
void moveFolderDialog(const std::string &folderId)
{
    JsonObject *f = folderById(folderId);
    const std::string parent = jstr(f, "parentId");
    folderPicker("Move folder", "Move here", [folderId, parent](const std::string &dest) { return !isInside(dest, folderId) && dest != parent; },
                 [folderId](const std::string &dest) {
                     S().call("playlistFolderMove", J{{"folder", folderId}, {"destination", dest}});
                     busySpinner("Moving...", "playlistFolders");
                 });
}

// dialog_playlist_folder_browser: move ("Move here") or copy ("Copy here", smart playlists can only move)
void playlistFolderBrowser(const std::string &oid, bool copy)
{
    if (copy)
        folderPicker("Copy playlist", "Copy here", [](const std::string &) { return true; },
                     [oid](const std::string &dest) { S().call("copyPlaylistToFolder", J{{"oid", oid}, {"folder", dest}}); });
    else
        folderPicker("Move playlist", "Move here", [](const std::string &) { return true; },
                     [oid](const std::string &dest) { S().call("movePlaylist", J{{"oid", oid}, {"folderId", dest}}); });
}

} // namespace loom::gtk
