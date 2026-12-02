#include "menus.h"
#include "queueextras.h"

#include "app.h"
#include "pages/browse.h"
#include "pages/lists.h"
#include "pages/detail_more.h"
#include "queue.h"
#include "selection.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>

#include <map>
#include <memory>
#include <vector>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

// --- text prompts ---------------------------------------------------------------------------
// An AdwAlertDialog with one entry: onAccept(text) runs for the suggested response.
void prompt(const std::string &heading, const std::string &body, const std::string &initial, const std::string &acceptLabel,
            std::function<void(const std::string &)> onAccept)
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.empty() ? nullptr : body.c_str());
    GtkWidget *entry = gtk_entry_new();
    gtk_widget_set_name(entry, "prompt-entry");
    gtk_editable_set_text(GTK_EDITABLE(entry), initial.c_str());
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), entry);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", acceptLabel.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    on(entry, "changed", [d, entry] {
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry))));
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", t[0] != 0);
        g_free(t);
    });
    {
        gchar *t = g_strstrip(g_strdup(initial.c_str()));
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", t[0] != 0);
        g_free(t);
    }
    auto *fn = new std::function<void(const std::string &)>(std::move(onAccept));
    g_object_set_data_full(G_OBJECT(d), "accept", fn, +[](gpointer p) { delete static_cast<std::function<void(const std::string &)> *>(p); });
    g_object_set_data(G_OBJECT(d), "entry", entry);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") != 0)
            return;
        auto *e = GTK_WIDGET(g_object_get_data(G_OBJECT(dlg), "entry"));
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(e))));
        const std::string text = t;
        g_free(t);
        if (!text.empty())
            (*static_cast<std::function<void(const std::string &)> *>(g_object_get_data(G_OBJECT(dlg), "accept")))(text);
    }), nullptr);
    app().present(d);
    gtk_widget_grab_focus(entry);
}

void confirm(const std::string &heading, const std::string &body, const std::string &acceptLabel, std::function<void()> onAccept,
             std::function<void()> onClosed = {})
{
    AdwDialog *d = adw_alert_dialog_new(heading.c_str(), body.c_str());
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", acceptLabel == "Yes" ? "No" : "Cancel", "ok", acceptLabel.c_str(), nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_DESTRUCTIVE);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto *fn = new std::function<void()>(std::move(onAccept));
    g_object_set_data_full(G_OBJECT(d), "accept", fn, +[](gpointer p) { delete static_cast<std::function<void()> *>(p); });
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") == 0)
            (*static_cast<std::function<void()> *>(g_object_get_data(G_OBJECT(dlg), "accept")))();
    }), nullptr);
    if (onClosed)
        on(d, "closed", onClosed);
    app().present(d);
}

// Roon's tag editor ("Edit tag": the name, and the Owner: "Shared (visible to all profiles)" or one profile). Only what changed is sent.
// `shared` is -1 when the caller doesn't know who owns the tag: the Owner row is then left out.
void openTagEditor(const std::string &oid, const std::string &name, int shared)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Edit tag");
    adw_dialog_set_content_width(d, 440);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hb = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hb), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    gtk_widget_set_name(cancel, "tag-edit-cancel");
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_set_name(save, "tag-edit-save");
    addClasses(save, {"suggested-action"});
    gtk_widget_set_sensitive(save, FALSE);
    adw_header_bar_pack_start(ADW_HEADER_BAR(hb), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hb), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    GtkWidget *entry = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(entry), "Rename tag");
    gtk_widget_set_name(entry, "tag-edit-name");
    gtk_editable_set_text(GTK_EDITABLE(entry), name.c_str());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), entry);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));

    // Owner: the profiles' oids sit behind the combo rows (index 0 = shared)
    auto owners = std::make_shared<std::vector<std::string>>();
    GtkWidget *owner = nullptr;
    int ownerLoaded = 0;
    if (shared >= 0) {
        GtkStringList *items = gtk_string_list_new(nullptr);
        gtk_string_list_append(items, "Shared (visible to all profiles)");
        owners->push_back("");
        int mine = 0;
        JsonArray *ps = S().propArr("profiles");
        for (guint i = 0; i < jlen(ps); ++i) {
            JsonObject *p = jat(ps, i);
            gtk_string_list_append(items, jstr(p, "name").c_str());
            owners->push_back(jstr(p, "oid").empty() ? jstr(p, "id") : jstr(p, "oid"));
            if (jstr(p, "id") == S().propStr("profileId"))
                mine = int(owners->size()) - 1;
        }
        GtkWidget *og = adw_preferences_group_new();
        owner = adw_combo_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(owner), "Owner");
        gtk_widget_set_name(owner, "tag-edit-owner");
        adw_combo_row_set_use_subtitle(ADW_COMBO_ROW(owner), TRUE);
        adw_combo_row_set_model(ADW_COMBO_ROW(owner), G_LIST_MODEL(items));
        g_object_unref(items);
        ownerLoaded = shared ? 0 : mine;   // the owner of a profile's tag isn't sent: it is the profile whose tags these are
        adw_combo_row_set_selected(ADW_COMBO_ROW(owner), guint(ownerLoaded));
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(og), owner);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(og));
    }
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    auto changed = [entry, owner, ownerLoaded, name, save] {
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry))));
        const std::string text = t;
        g_free(t);
        const bool renamed = !text.empty() && text != name;
        const bool moved = owner && int(adw_combo_row_get_selected(ADW_COMBO_ROW(owner))) != ownerLoaded;
        const bool bad = text.empty();
        if (bad)
            gtk_widget_add_css_class(entry, "error");
        else
            gtk_widget_remove_css_class(entry, "error");
        gtk_widget_set_sensitive(save, !bad && (renamed || moved));
    };
    on(entry, "changed", changed);
    if (owner)
        on(owner, "notify::selected", changed);
    auto doSave = [d, entry, owner, ownerLoaded, name, oid, owners] {
        gchar *t = g_strstrip(g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry))));
        const std::string text = t;
        g_free(t);
        if (text.empty())
            return;
        if (text != name)
            S().call("renameTag", J{{"oid", oid}, {"name", text}});
        if (owner) {
            const int sel = int(adw_combo_row_get_selected(ADW_COMBO_ROW(owner)));
            if (sel != ownerLoaded && sel >= 0 && sel < int(owners->size()))
                S().call("setTagOwner", J{{"oid", oid}, {"profileOid", (*owners)[size_t(sel)]}});
        }
        adw_dialog_close(d);
    };
    onClick(save, doSave);
    on(entry, "entry-activated", [save, doSave] {
        if (gtk_widget_get_sensitive(save))
            doSave();
    });
    onClick(cancel, [d] { adw_dialog_close(d); });
    app().present(d);
    gtk_widget_grab_focus(entry);
}

// --- the item menu ---------------------------------------------------------------------------
// loomd builds Roon's menu (docs/ipc-protocol.md "Item menus"): trackMenu.menu holds the header (with the heart), the three quick
// tiles and the entries in Roon's order. This file only draws it and maps each entry id to its handler.
struct Menu {
    GtkWidget *pop = nullptr, *anchor = nullptr, *box = nullptr;
    std::string kind, oid, token;
    J hint;
    bool focused = false;
    bool shown = false;
    // The ⋯ of a selection of two or more (selection bar): `target` is {oids} or {page, all, except}; the answer is trackMenu with
    // `selection: true` and the same count (loomd doesn't echo hint.req for it).
    bool selection = false;
    J target;
    int count = 0;
};

// The args an item action takes for this menu's item(s): {kind, oid} or {kind, <the selection's own oids | page + all + except>}.
J itemArgs(Menu *m, const std::string &kind, const char *oidKey = "oid")
{
    if (!m->selection)
        return J{{"kind", kind}, {oidKey, m->oid}};
    J a{{"kind", kind}};
    if (JsonObject *t = m->target.obj()) {
        GList *members = json_object_get_members(t);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            a.set(k, Jv(json_node_copy(json_object_get_member(t, k))));
        }
        g_list_free(members);
    }
    return a;
}

// Shows the popover once (a popover is sized when it opens: it waits for the menu so it opens at its real height).
void showMenu(Menu *m)
{
    if (m->shown)
        return;
    m->shown = true;
    gtk_popover_popup(GTK_POPOVER(m->pop));
}

// Where the next openItemMenu points (set by atPointer for a right-click or long-press).
struct Pending {
    GtkWidget *anchor = nullptr;
    double x = 0, y = 0;
} g_pending;

int g_menuToken = 0;

// The kind the item calls take: a composer is a performer.
std::string callKind(const std::string &k) { return k == "composer" ? "artist" : k; }

const char *entryIcon(const std::string &id)
{
    static const std::map<std::string, const char *> icons = {
        {"addTag", "loom-tag-symbolic"}, {"shareLink", "send-to-symbolic"}, {"share", "send-to-symbolic"},
        {"removeFromTag", "list-remove-symbolic"}, {"removeFromPlaylist", "list-remove-symbolic"},
        {"lyrics", "loom-lyrics-symbolic"}, {"credits", "system-users-symbolic"},
        {"goAlbum", "media-optical-cd-audio-symbolic"}, {"goArtist", "avatar-default-symbolic"}, {"goComposer", "avatar-default-symbolic"},
        {"goPerformer", "avatar-default-symbolic"}, {"goWork", "audio-x-generic-symbolic"},
        {"fileInfo", "dialog-information-symbolic"}, {"export", "document-save-symbolic"}, {"goFolder", "folder-open-symbolic"},
        {"viewTracks", "audio-x-generic-symbolic"}, {"viewAlbums", "media-optical-cd-audio-symbolic"},
        {"edit", "document-edit-symbolic"}, {"improveImage", "image-x-generic-symbolic"},
        {"hideEssentials", "view-conceal-symbolic"}, {"showEssentials", "view-reveal-symbolic"},
        {"deleteTag", "user-trash-symbolic"}, {"reportJunk", "dialog-warning-symbolic"},
        {"move", "folder-symbolic"}, {"copy", "edit-copy-symbolic"}, {"saveLocal", "document-save-symbolic"},
        {"saveMix", "document-save-symbolic"}, {"deletePlaylist", "user-trash-symbolic"},
        {"removeQueue", "list-remove-symbolic"}, {"dismiss", "window-close-symbolic"},
        {"ban", "action-unavailable-symbolic"}, {"unban", "action-unavailable-symbolic"},
        {"queuePlaylist", "view-list-symbolic"}, {"queueTag", "loom-tag-symbolic"}, {"queueExport", "document-save-symbolic"},
        {"radioExplicitFilter", "loom-radio-symbolic"}, {"radioLibraryOnly", "loom-radio-symbolic"}, {"radioDebugId", "edit-copy-symbolic"},
    };
    auto it = icons.find(id);
    return it == icons.end() ? "view-more-symbolic" : it->second;
}

const char *tileIcon(const std::string &id, bool selected)
{
    if (id == "library")
        return selected ? "object-select-symbolic" : "list-add-symbolic";
    if (id == "playlist")
        return "view-list-symbolic";
    if (id == "listenLater")
        return "alarm-symbolic";
    return "loom-tag-symbolic";
}

// "Go to <name>": the entry's open map carries the PerformerId as `key` (loomd reads it from the PerformerLite); without one the page
// asks loomd by the PerformerLite's `oid`.
void openArtistEntry(JsonObject *open)
{
    if (!jstr(open, "key").empty())
        app().openArtist(jstr(open, "key"));
    else
        app().openArtistByOid(jstr(open, "oid"));
}

// Opening a link in the browser; a screenshot run only says which one it would open.
void openExternal(const std::string &url)
{
    if (!app().shot.out.empty()) {
        g_printerr("OPEN-URL %s\n", url.c_str());
        return;
    }
    app().openUri(url);
}

void closeMenu(Menu *m) { gtk_popover_popdown(GTK_POPOVER(m->pop)); }

// "Select which queue items you want to add, then press continue to ...": Roon's queue picker. onContinue gets the scope.
void queueScopePicker(const std::string &then, std::function<void(const std::string &)> onContinue)
{
    JsonObject *t = S().propObj("trackMenu");
    const gint64 prev = jint(t, "previous", 0), up = jint(t, "upcoming", 0);
    const std::string body = "Select which queue items you want to add, then press continue to " + then + ".";
    AdwDialog *d = adw_alert_dialog_new("Queue", body.c_str());
    GtkWidget *box = vbox(6);
    GtkWidget *cp = gtk_check_button_new_with_label(prev == 1 ? "1 previously queued item" : (std::to_string(prev) + " previously queued items").c_str());
    GtkWidget *cu = gtk_check_button_new_with_label(up == 1 ? "1 upcoming item" : (std::to_string(up) + " upcoming items").c_str());
    gtk_widget_set_name(cp, "queue-pick-previous");
    gtk_widget_set_name(cu, "queue-pick-upcoming");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(cu), up > 0);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(cp), up <= 0 && prev > 0);
    gtk_widget_set_sensitive(cp, prev > 0);
    gtk_widget_set_sensitive(cu, up > 0);
    gtk_box_append(GTK_BOX(box), cu);
    gtk_box_append(GTK_BOX(box), cp);
    GtkWidget *hint = label("To select individual queue items, right-click or long press them in the queue.", {"dim-label", "caption"});
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(hint), 1);
    gtk_widget_set_margin_top(hint, 6);
    gtk_box_append(GTK_BOX(box), hint);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Continue", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "ok");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    auto update = [d, cp, cu] {
        adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok",
                                              gtk_check_button_get_active(GTK_CHECK_BUTTON(cp)) || gtk_check_button_get_active(GTK_CHECK_BUTTON(cu)));
    };
    on(cp, "toggled", update);
    on(cu, "toggled", update);
    update();
    auto *fn = new std::function<void(const std::string &)>(std::move(onContinue));
    g_object_set_data_full(G_OBJECT(d), "accept", fn, +[](gpointer p) { delete static_cast<std::function<void(const std::string &)> *>(p); });
    g_object_set_data(G_OBJECT(d), "previous", cp);
    g_object_set_data(G_OBJECT(d), "upcoming", cu);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") != 0)
            return;
        const bool p = gtk_check_button_get_active(GTK_CHECK_BUTTON(g_object_get_data(G_OBJECT(dlg), "previous")));
        const bool u = gtk_check_button_get_active(GTK_CHECK_BUTTON(g_object_get_data(G_OBJECT(dlg), "upcoming")));
        (*static_cast<std::function<void(const std::string &)> *>(g_object_get_data(G_OBJECT(dlg), "accept")))(p && u ? "all" : p ? "previous" : "upcoming");
    }), nullptr);
    app().present(d);
}

// The tile row: Roon's library / playlist / Listen Later (or tag) buttons.
void tileClicked(Menu *m, const std::string &id, bool selected, const std::string &title, const J &tileCall)
{
    JsonObject *t = S().propObj("trackMenu");
    const std::string kind = m->kind, ck = callKind(kind), oid = m->oid;
    GtkWidget *anchorW = m->anchor;
    if (m->selection) {
        // a list: the tile's own call (loomd built it with the resolved items), or the pickers with the selection's args
        const J target = m->target;
        closeMenu(m);
        if (id == "playlist")
            openPlaylistPicker(ck, "", J(), kind != "artist" && kind != "playlist", &target);
        else if (id == "tag")
            openTagPicker(anchorW, ck, "", &target);
        else if (JsonObject *c = tileCall.obj(); c && !jstr(c, "method").empty())
            S().call(jstr(c, "method"), J(jobj(c, "args")));
        return;
    }
    closeMenu(m);
    if (id == "library") {
        if (kind == "station") {
            if (!selected) {
                S().call("stationLibrary", J{{"oid", oid}, {"add", true}});
            } else {
                confirm("Delete station", "Are you sure you want to remove 1 station from your library?", "Delete",
                        [oid] { S().call("stationLibrary", J{{"oid", oid}, {"add", false}}); });
            }
        } else if (selected) {
            S().call("previewDelete", J{{"kind", ck}, {"oid", oid}});
        } else {
            S().call("itemAction", J{{"kind", ck}, {"oid", oid}, {"action", "addLibrary"}, {"args", J()}});
        }
    } else if (id == "playlist") {
        openPlaylistPicker(kind, oid, J(), kind != "artist" && kind != "playlist");
    } else if (id == "listenLater") {
        if (jbool(t, "listenLater")) {
            const std::string lk = kind == "queue" ? "track" : ck;
            S().call("removeListenLater", J{{"kind", lk}, {"oid", kind == "queue" ? jstr(t, "trackOid") : oid}, {"title", title}});
        } else {
            S().call("itemAction", J{{"kind", ck}, {"oid", oid}, {"action", "listenLater"}, {"args", J()}});
        }
    } else {   // tag
        openTagPicker(m->anchor, kind == "queue" ? "queue" : ck, oid);
    }
}

std::string menuTitle(JsonObject *t)
{
    JsonObject *h = jobj(jobj(t, "menu"), "header");
    return jstr(h, "title").empty() ? jstr(t, "title") : jstr(h, "title");
}

// What the menu's target is for the library edits: the row's own oid, a queue item's track, or the open album when the menu came from
// the album page's header (which has no oid of its own).
std::string menuTargetOid(Menu *m)
{
    if (m->kind == "queue")
        return jstr(S().propObj("trackMenu"), "trackOid");
    if (!m->oid.empty())
        return m->oid;
    return m->kind == "album" ? jstr(S().propObj("album"), "oid") : std::string();
}

// confirm_and_delete_tags for one tag (YESNO)
void deleteConfirm(const std::string &what, const std::string &name, std::function<void()> yes)
{
    confirm("Delete 1 " + what, "Are you sure you want to delete the " + what + " \"" + name + "\"?", "Yes", std::move(yes));
}

// dialog_drops_info, opened by the artist menu's "Contribute Essentials" (open {dialog: dropsInfo}).
static void dropsInfoDialogC()
{
    AdwDialog *d = adw_alert_dialog_new("Share the part that hits.",
                                        "Drops is a music discovery app built around short song clips. Each Drop is a 10-30 second clip of a song with visuals and a "
                                        "caption from the person who shared it, so you can hear exactly what they heard in it.\n\nMake your own Drops, save finds to "
                                        "collections, and follow people whose taste you love.");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "no", "No thanks", "get", "Get Drops", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "get", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "no");
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
        if (g_strcmp0(resp, "get") == 0)
            app().openUri("https://go.roonlabs.com/Roon/gotdrops");
    }), nullptr);
    app().present(d);
}

// An entry was chosen. e is a private copy (the menu prop may be replaced meanwhile).
void entryChosen(Menu *m, const J &entry)
{
    App &a = app();
    JsonObject *e = entry.obj();
    const std::string id = jstr(e, "id"), kind = m->kind, ck = callKind(kind), oid = m->oid;
    JsonObject *t = S().propObj("trackMenu");
    const std::string title = menuTitle(t);
    JsonObject *call = jobj(e, "call"), *open = jobj(e, "open");
    GtkWidget *anchor = m->anchor;
    closeMenu(m);
    auto sendCall = [&] {
        if (call)
            S().call(jstr(call, "method"), J(jobj(call, "args")));
    };
    if (m->selection) {
        // the entries of a list carry loomd's own calls (it resolved the items); the pickers and dialogs take them from there
        const J target = m->target;
        if (id == "addTag") {
            openTagPicker(anchor, ck, "", &target);
        } else if (id == "export") {
            openExportCards(J(jobj(call, "args")));
        } else if (id == "edit") {
            openMultiEditor(jstr(jobj(call, "args"), "kind"), J(jobj(call, "args")));
        } else if (id == "deleteTag" || id == "deletePlaylist") {
            confirmDeleteMany(kind, m->count, J(call));
        } else if (call) {
            sendCall();
        }
        return;
    }
    if (id == "queuePlaylist") {
        queueScopePicker("select a playlist", [](const std::string &scope) { openPlaylistPicker("queueAll", "", J{{"scope", scope}}, true); });
        return;
    }
    if (id == "queueTag") {
        queueScopePicker("select a tag", [](const std::string &scope) { openQueueTagDialog(scope); });
        return;
    }
    if (id == "queueExport") {
        queueScopePicker("choose export options", [](const std::string &scope) { openQueueExportDialog(scope); });
        return;
    }
    if (!jstr(e, "copy").empty()) {   // Roon Radio Debug ID: the entry says what goes on the clipboard
        gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()), jstr(e, "copy").c_str());
        app().toast("Copied to clipboard.");
        return;
    }
    if (id == "addTag") { openTagPicker(anchor, kind == "queue" ? "queue" : ck, oid); return; }
    if (id == "removeFromTag") {
        S().call("loadTagsFor", J{{"kind", ck}, {"oid", oid}});
        S().call("tagItem", J{{"tag", jstr(m->hint.obj(), "tagOid")}, {"on", false}});
        return;
    }
    if (id == "removeFromPlaylist") {
        S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", "removeFromPlaylist"}, {"args", J{{"item", jstr(m->hint.obj(), "playlistItem")}}}});
        return;
    }
    if (id == "shareLink" || id == "share") {
        JsonObject *args = jobj(call, "args");
        const std::string k = jstr(args, "kind");
        openShareEntry(k.empty() ? (ck == "album" || ck == "artist" ? ck : "track") : k, jstr(args, "oid").empty() ? oid : jstr(args, "oid"), id == "shareLink");
        return;
    }
    if (id == "export") {
        JsonObject *args = jobj(call, "args");
        openExportCards(J{{"kind", jstr(args, "kind").empty() ? kind : jstr(args, "kind")}, {"oid", jstr(args, "oid").empty() ? oid : jstr(args, "oid")}});
        return;
    }
    if (id == "goAlbum") { a.openAlbum(jstr(open, "key")); return; }
    if (id == "goArtist" || id == "goComposer" || id == "goPerformer") { openArtistEntry(open); return; }
    if (id == "goWork") { a.openWork(jstr(open, "key")); return; }
    if (id == "viewAlbums") {
        const std::string performer = jstr(open, "performer");
        S().setProp("albumsView", J{{"focus", Jv::array({J{{"column", "performers"}, {"id", performer}, {"text", title}, {"exclude", false}}})},
                                    {"favorites", false}, {"filter", ""}});
        a.go("albums");
        return;
    }
    if (id == "viewTracks") {
        a.go("tracks");
        S().call("loadList", J{{"name", "tracks"}, {"filter", title}});
        return;
    }
    if (id == "improveImage") { openExternal(jstr(open, "url")); return; }
    if (id == "edit") {
        if (kind == "track" || kind == "queue" || kind == "album") {
            const std::string target = menuTargetOid(m);
            if (!target.empty())
                openMetadataEditor(kind == "album" ? "album" : "track", target);
        } else if (kind == "artist" || kind == "composer" || kind == "work") {
            openMetadataEditor(kind, menuTargetOid(m).empty() ? oid : menuTargetOid(m));   // dialog_edit_performers / dialog_edit_works
        } else if (kind == "playlist") {
            editPlaylist(oid);
        } else if (kind == "tag") {
            JsonObject *hint = m->hint.obj();
            openTagEditor(oid, title, jhas(hint, "shared") ? (jbool(hint, "shared") ? 1 : 0) : -1);
        } else if (kind == "genre") {
            openGenreEditorRoon(title, oid);
        } else if (kind == "station") {
            openStationEditor(jstr(m->hint.obj(), "stationKey"));
        }
        return;
    }
    if (id == "deleteTag") {
        deleteConfirm("tag", title, [oid] {
            S().call("deleteTag", J{{"oid", oid}});
            S().call("loadList", J{{"name", "tags"}});
        });
        return;
    }
    if (id == "move") { movePlaylist(oid); return; }
    if (id == "copy") {   // LB-102: dialog_playlist_folder_browser as "Copy playlist" ("Copy here", "New folder", "Cancel")
        playlistFolderBrowser(oid, true);
        return;
    }
    if (id == "deletePlaylist") { confirmDeletePlaylist(oid); return; }
    if (id == "saveLocal") { sendCall(); return; }   // clonePlaylistToLocal (only on Cores without playlist parameters)
    if (call) { sendCall(); return; }
    if (open && jstr(open, "dialog") == "dropsInfo") {   // Contribute Essentials
        dropsInfoDialogC();
        return;
    }
    if (open) {
        const std::string page = jstr(open, "page");
        if (page == "album") a.openAlbum(jstr(open, "key"));
        else if (page == "artist") openArtistEntry(open);
        else if (page == "work") a.openWork(jstr(open, "key"));
        else if (!jstr(open, "url").empty()) openExternal(jstr(open, "url"));
    }
}

// Play entries stay in this menu for the rows that have no play button of their own (the doc allows it): after Roon's list, never inside it.
// Hide / Unhide, Rescan, Re-identify, Re-analyze and Delete are not here: Roon keeps them in the editor's "Your file" section and in the
// selection bar.
struct Extra {
    const char *icon, *text, *action, *tip;
    bool header;
};

void extras(Menu *m, JsonObject *t, std::vector<Extra> &out)
{
    const std::string kind = m->kind;
    auto sep = [&] { out.push_back({"", "", "", "", true}); };
    if (kind == "track") {
        sep();
        out.push_back({"media-playback-start-symbolic", "Play now", "now", "", false});
        out.push_back({"media-playlist-consecutive-symbolic", "Add next", "next", "", false});
        out.push_back({"view-list-symbolic", "Queue", "queue", "", false});
        out.push_back({"loom-radio-symbolic", "Start radio", "radio", "", false});
        // NP-21: Roon's "from here" entries on an album track (playAlbumTrack {index}) and a playlist item (playPlaylist {from})
        JsonObject *h = m->hint.obj();
        if ((jstr(h, "context") == "albumTrack" && jhas(h, "trackIndex")) || (jstr(h, "context") == "playlistItem" && !jstr(h, "playlistItem").empty())) {
            out.push_back({"media-playback-start-symbolic", "Play from here", "fh:nowFromHere", "", false});
            out.push_back({"media-playlist-consecutive-symbolic", "Add next from here", "fh:nextFromHere", "", false});
            out.push_back({"view-list-symbolic", "Queue from here", "fh:queueFromHere", "", false});
        }
    } else if (kind == "album") {
        sep();
        out.push_back({"media-playlist-shuffle-symbolic", "Shuffle", "play:shuffle", "", false});
        out.push_back({"media-playlist-consecutive-symbolic", "Add next", "play:next", "", false});
        out.push_back({"view-list-symbolic", "Queue", "play:queue", "", false});
        out.push_back({"loom-radio-symbolic", "Start radio", "play:radio", "", false});
    } else if (kind == "playlist") {
        sep();
        out.push_back({"media-playback-start-symbolic", "Play now", "play:now", "", false});
        out.push_back({"media-playlist-shuffle-symbolic", "Shuffle", "play:shuffle", "", false});
        out.push_back({"media-playlist-consecutive-symbolic", "Add next", "play:next", "", false});
        out.push_back({"view-list-symbolic", "Queue", "play:queue", "", false});
    } else if (kind == "work") {
        sep();
        out.push_back({"media-playback-start-symbolic", "Play now", "play:now", "", false});
        out.push_back({"media-playlist-consecutive-symbolic", "Add next", "play:next", "", false});
        out.push_back({"view-list-symbolic", "Queue", "play:queue", "", false});
    }
    if (kind == "performance" && jhas(t, "recordingIndex")) {
        sep();
        out.push_back({"media-playback-start-symbolic", "Play now", "rec:now", "", false});
        out.push_back({"media-playlist-consecutive-symbolic", "Add next", "rec:next", "", false});
        out.push_back({"view-list-symbolic", "Queue", "rec:queue", "", false});
    }
}

void extraChosen(Menu *m, const std::string &x)
{
    const std::string kind = m->kind, oid = m->oid;
    closeMenu(m);
    if (hasPrefix(x, "rec:")) {
        S().call("playRecording", J{{"index", int(jint(m->hint.obj(), "recordingIndex", 0))}, {"how", x.substr(4)}});
        return;
    }
    if (hasPrefix(x, "fh:")) {
        const std::string how = x.substr(3);
        JsonObject *h = m->hint.obj();
        if (jstr(h, "context") == "albumTrack")
            S().call("playAlbumTrack", J{{"index", int(jint(h, "trackIndex", 0))}, {"how", how}});
        else
            S().call("playPlaylist", J{{"how", how}, {"from", jstr(h, "playlistItem")}, {"playlist", ""}});
        return;
    }
    if (hasPrefix(x, "play:")) {
        const std::string how = x.substr(5);
        if (kind == "album") {
            // the album of this menu: its own key, never the open page's (a grid cell's menu is not the page)
            const std::string key = jstr(S().propObj("trackMenu"), "albumKey");
            const std::string k2 = !key.empty() ? key : oid.empty() ? jstr(S().propObj("album"), "key") : std::string();
            if (!k2.empty())
                S().call("playAlbum", J{{"key", k2}, {"how", how}});
        } else if (kind == "playlist") {
            S().call("playPlaylist", J{{"how", how}, {"from", ""}, {"playlist", oid}});
        } else if (kind == "work") {
            S().call("playWork", J{{"how", how}, {"oid", oid}});
        }
        return;
    }
    S().call("itemAction", J{{"kind", kind}, {"oid", oid}, {"action", x}, {"args", J()}});   // track: now / next / queue / radio
}

// checked: -1 = not a check item, 0 / 1 = a check item with that state (a check mark at the end, and the accessible "checked" state).
GtkWidget *menuButton(const std::string &name, const std::string &text, const char *icon, const std::string &tip, std::function<void()> fn,
                      bool enabled = true, int checked = -1)
{
    GtkWidget *b = gtk_button_new();
    addClasses(b, {"flat", "menu-entry"});
    gtk_widget_set_name(b, name.c_str());
    if (!tip.empty())
        gtk_widget_set_tooltip_text(b, tip.c_str());
    GtkWidget *row = hbox(12);
    gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name(icon));
    GtkWidget *l = label(text);
    gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
    gtk_widget_set_hexpand(l, TRUE);
    gtk_box_append(GTK_BOX(row), l);
    if (checked >= 0) {
        GtkWidget *tick = gtk_image_new_from_icon_name("object-select-symbolic");
        gtk_widget_set_opacity(tick, checked ? 1.0 : 0.0);   // keeps the width, so the labels don't shift
        gtk_box_append(GTK_BOX(row), tick);
        gtk_accessible_update_state(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_STATE_CHECKED, checked ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE, -1);
    }
    gtk_button_set_child(GTK_BUTTON(b), row);
    gtk_widget_set_sensitive(b, enabled);
    onClick(b, std::move(fn));
    return b;
}

GtkWidget *headerRow(Menu *m, JsonObject *hdr, JsonObject *t)
{
    const std::string kind = m->kind;
    GtkWidget *head = hbox(12);
    gtk_widget_add_css_class(head, "menu-header");
    setMargins(head, 6);
    const char *ph = kind == "artist" || kind == "composer" ? "avatar-default-symbolic"
                     : kind == "tag"                         ? "loom-tag-symbolic"
                     : kind == "station"                     ? "loom-radio-symbolic"
                     : kind == "genre"                       ? "audio-x-generic-symbolic"
                     : kind == "playlist" || kind == "mix" || kind == "queueAll" ? "view-list-symbolic"
                                                                              : "media-optical-cd-audio-symbolic";
    const std::string title = jstr(hdr, "title").empty() ? jstr(t, "title") : jstr(hdr, "title");
    const std::string image = jstr(hdr, "image").empty() ? jstr(t, "image") : jstr(hdr, "image");
    if (kind == "queueAll" || m->selection)
        ;   // the queue and a list of items have no picture: just their name
    else if (jbool(hdr, "round") || jbool(t, "round") || kind == "artist" || kind == "composer")
        gtk_box_append(GTK_BOX(head), avatar(title, image, 48));
    else
        gtk_box_append(GTK_BOX(head), cover(image, 48, CoverShape::Square, ph));
    GtkWidget *tcol = vbox(2);
    gtk_widget_set_hexpand(tcol, TRUE);
    gtk_widget_set_valign(tcol, GTK_ALIGN_CENTER);
    GtkWidget *tl = label(title, {"heading"});
    gtk_label_set_ellipsize(GTK_LABEL(tl), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(tl), 1);
    gtk_label_set_lines(GTK_LABEL(tl), 2);
    gtk_label_set_wrap(GTK_LABEL(tl), TRUE);
    gtk_box_append(GTK_BOX(tcol), tl);
    const std::string sub = jstr(hdr, "subtitle").empty() ? jstr(t, "subtitle") : jstr(hdr, "subtitle");
    if (!sub.empty()) {
        GtkWidget *sl = label(sub, {"dim-label", "caption"});
        gtk_label_set_ellipsize(GTK_LABEL(sl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(sl), 1);
        gtk_box_append(GTK_BOX(tcol), sl);
    }
    gtk_box_append(GTK_BOX(head), tcol);
    // header.heart is the action the heart sends: "favorite" (draw it empty), "unfavorite" (filled), "" (no heart)
    const std::string heart = jstr(hdr, "heart");
    if (!heart.empty()) {
        GtkWidget *h = heartButton(heart == "unfavorite", [m, heart](bool) {
            J a = itemArgs(m, callKind(m->kind));
            a.set("action", heart).set("args", J());
            S().call("itemAction", a);
            closeMenu(m);
        });
        gtk_widget_set_name(h, "menu-heart");
        gtk_widget_set_tooltip_text(h, "Favorite");
        gtk_box_append(GTK_BOX(head), h);
    }
    return head;
}

GtkWidget *focusedLeaf(GtkWidget *w)
{
    GtkWidget *f = w;
    while (GtkWidget *c = f ? gtk_widget_get_focus_child(f) : nullptr)
        f = c;
    return f == w ? nullptr : f;
}

GtkWidget *findByName(GtkWidget *w, const std::string &name)
{
    if (!w)
        return nullptr;
    if (name == gtk_widget_get_name(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = findByName(c, name))
            return f;
    return nullptr;
}

GtkWidget *firstButton(GtkWidget *w)
{
    if (GTK_IS_BUTTON(w) && gtk_widget_get_sensitive(w) && gtk_widget_get_visible(w))
        return w;
    for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
        if (GtkWidget *f = firstButton(c))
            return f;
    return nullptr;
}

// A popover parented by hand is only sized again when its parent allocates: ask for it after the content changed.
void represent(GtkWidget *pop)
{
    g_idle_add_once(+[](gpointer p) {
        auto *w = GTK_WIDGET(p);
        if (gtk_widget_get_mapped(w) && GTK_IS_POPOVER(w))
            gtk_popover_present(GTK_POPOVER(w));
        g_object_unref(w);
    }, g_object_ref(pop));
}

void menuRebuild(Menu *m)
{
    // keep the keyboard where it was across the rebuild (the menu prop arrives a moment after the popover opens)
    std::string focusName;
    if (GtkWidget *f = focusedLeaf(m->box))
        focusName = gtk_widget_get_name(f);
    clearChildren(m->box);
    JsonObject *live = S().propObj("trackMenu");
    // The entries carry calls for one item: draw them only for the answer to this very request (the hint's `req` comes back in the map).
    const bool fresh = m->selection ? live && jbool(live, "selection") && jstr(live, "kind") == m->kind && int(jint(live, "count", 0)) == m->count
                                    : live && jstr(live, "req") == m->token && jstr(live, "kind") == m->kind;
    JsonObject *menu = fresh ? jobj(live, "menu") : nullptr;
    J merged(m->hint.obj());
    if (fresh) {
        GList *members = json_object_get_members(live);
        for (GList *it = members; it; it = it->next) {
            const char *k = static_cast<const char *>(it->data);
            merged.set(k, Jv(json_node_copy(json_object_get_member(live, k))));
        }
        g_list_free(members);
    }
    JsonObject *t = merged.obj();
    gtk_box_append(GTK_BOX(m->box), headerRow(m, jobj(menu, "header"), t));
    if (!menu) {
        // not here yet: the header from the row's own hint, and a spinner under it
        GtkWidget *sp = adw_spinner_new();
        gtk_widget_set_size_request(sp, 24, 24);
        gtk_widget_set_margin_top(sp, 12);
        gtk_widget_set_margin_bottom(sp, 12);
        gtk_box_append(GTK_BOX(m->box), sp);
        represent(m->pop);
        return;
    }
    const std::string title = jstr(jobj(menu, "header"), "title").empty() ? jstr(t, "title") : jstr(jobj(menu, "header"), "title");

    // Roon's three tiles
    JsonArray *quick = jarr(menu, "quick");
    if (jlen(quick)) {
        GtkWidget *row = hbox(6);
        gtk_box_set_homogeneous(GTK_BOX(row), TRUE);
        setMargins(row, 0, 6, 6, 6);
        for (guint i = 0; i < jlen(quick); ++i) {
            JsonObject *q = jat(quick, i);
            const std::string id = jstr(q, "id"), text = jstr(q, "label");
            const bool selected = jbool(q, "selected"), enabled = jbool(q, "enabled");
            GtkWidget *b = gtk_button_new();
            gtk_widget_set_name(b, ("tile-" + id).c_str());
            GtkWidget *c = vbox(4);
            gtk_widget_set_halign(c, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(c), gtk_image_new_from_icon_name(tileIcon(id, selected)));
            GtkWidget *l = label(text, {"caption"}, 0.5f);
            gtk_label_set_wrap(GTK_LABEL(l), TRUE);
            gtk_label_set_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
            gtk_label_set_max_width_chars(GTK_LABEL(l), 1);
            gtk_label_set_lines(GTK_LABEL(l), 2);
            gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
            gtk_box_append(GTK_BOX(c), l);
            gtk_button_set_child(GTK_BUTTON(b), c);
            addClasses(b, {"quick-action"});
            if (selected)
                gtk_widget_add_css_class(b, "selected");
            gtk_widget_set_sensitive(b, enabled);
            gtk_widget_set_tooltip_text(b, text.c_str());
            J tileCall(jobj(q, "call"));
            onClick(b, [m, id, selected, title, tileCall] { tileClicked(m, id, selected, title, tileCall); });
            gtk_box_append(GTK_BOX(row), b);
        }
        gtk_box_append(GTK_BOX(m->box), row);
    }

    // Roon's list, in Roon's order
    JsonArray *entries = jarr(menu, "entries");
    if (jlen(entries))
        gtk_box_append(GTK_BOX(m->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    int artistN = 0;
    for (guint i = 0; i < jlen(entries); ++i) {
        JsonObject *e = jat(entries, i);
        const std::string id = jstr(e, "id");
        std::string name = "menu-" + id;
        if (id == "goArtist")
            name += "-" + std::to_string(artistN++);
        J copy(e);
        const int checked = jbool(e, "checkable") ? (jbool(e, "checked") ? 1 : 0) : -1;
        gtk_box_append(GTK_BOX(m->box), menuButton(name, jstr(e, "label"), entryIcon(id), "", [m, copy] { entryChosen(m, copy); },
                                                   jbool(e, "enabled", true), checked));
    }

    // what this toolkit keeps in the menu beyond Roon's list
    std::vector<Extra> ex;
    if (!m->selection)   // a list's Play is the bar's own button
        extras(m, t, ex);
    bool sepPending = false;
    for (const Extra &x : ex) {
        if (x.header) {
            gtk_box_append(GTK_BOX(m->box), gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
            if (*x.text) {
                GtkWidget *h = label(x.text, {"dim-label", "caption-heading"});
                setMargins(h, 6, 10, 2, 10);
                gtk_box_append(GTK_BOX(m->box), h);
            }
            sepPending = false;
            continue;
        }
        const std::string action = x.action;
        gtk_box_append(GTK_BOX(m->box), menuButton("menu-" + action, x.text, x.icon, x.tip, [m, action] { extraChosen(m, action); }));
    }
    (void)sepPending;

    showMenu(m);
    GtkWidget *restore = focusName.empty() ? nullptr : findByName(m->box, focusName);
    if (restore && gtk_widget_get_sensitive(restore)) {
        gtk_widget_grab_focus(restore);
    } else if (!m->focused) {
        if (GtkWidget *b = firstButton(m->box))
            gtk_widget_grab_focus(b);
    }
    m->focused = true;
    represent(m->pop);
}

} // namespace

static GtkWidget *g_lastMenu = nullptr;
GtkWidget *lastItemMenu() { return g_lastMenu; }

static void openMenuImpl(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J &hintIn, const J *target, int count);

void openItemMenu(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J &hintIn)
{
    openMenuImpl(anchor, kind, oid, hintIn, nullptr, 0);
}

void openSelectionMenu(GtkWidget *anchor, const std::string &kind, const J &target, const J &hint, int count)
{
    openMenuImpl(anchor, kind, "", hint, &target, count);
}

static void openMenuImpl(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J &hintIn, const J *target, int count)
{
    auto *m = new Menu;
    m->anchor = anchor;
    m->kind = kind;
    m->oid = oid;
    if (target) {
        m->selection = true;
        m->target = *target;
        m->count = count;
    }
    m->token = std::to_string(++g_menuToken);
    m->hint = hintIn;
    m->hint.set("smallscreen", windowCollapsed());
    m->hint.set("req", m->token);
    if (kind == "queue" && jstr(m->hint.obj(), "context").empty())
        m->hint.set("context", "queue");
    if (target) {
        J a = itemArgs(m, kind);
        a.set("hint", m->hint);
        S().call("itemMenu", a);
    } else {
        S().call("itemMenu", J{{"kind", kind}, {"oid", oid}, {"hint", m->hint}});
    }
    m->pop = gtk_popover_new();
    gtk_widget_add_css_class(m->pop, "item-menu");
    gtk_widget_set_name(m->pop, "item-menu-pop");
    gtk_widget_set_parent(m->pop, anchor);
    if (g_pending.anchor == anchor) {
        // opened by a right-click / long-press: point at the pointer, like a context menu
        const GdkRectangle r{int(g_pending.x), int(g_pending.y), 1, 1};
        gtk_popover_set_pointing_to(GTK_POPOVER(m->pop), &r);
        gtk_popover_set_has_arrow(GTK_POPOVER(m->pop), FALSE);
        gtk_widget_set_halign(m->pop, GTK_ALIGN_START);
        g_pending.anchor = nullptr;
    }
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 560);
    m->box = vbox(2);
    gtk_widget_add_css_class(m->box, "item-menu-box");
    gtk_widget_set_name(m->box, "item-menu-box");
    gtk_widget_set_size_request(m->box, 300, -1);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), m->box);
    gtk_popover_set_child(GTK_POPOVER(m->pop), sw);
    g_object_set_data_full(G_OBJECT(m->pop), "menu", m, +[](gpointer p) { delete static_cast<Menu *>(p); });
    adaptivePopover(m->pop, "Menu");   // a bottom sheet while the window is narrow
    if (!app().shot.out.empty())
        gtk_popover_set_autohide(GTK_POPOVER(m->pop), FALSE);   // headless screenshots have no seat to grab
    S().watch(m->box, "trackMenu", [m] { menuRebuild(m); });
    on(m->pop, "closed", [m] {
        g_idle_add_once(+[](gpointer p) {
            auto *pop = GTK_WIDGET(p);
            if (gtk_widget_get_parent(pop))
                gtk_widget_unparent(pop);
            g_object_unref(pop);
        }, g_object_ref(m->pop));
    });
    g_lastMenu = m->pop;
    g_object_add_weak_pointer(G_OBJECT(m->pop), reinterpret_cast<gpointer *>(&g_lastMenu));
    // the menu usually arrives within a frame or two; a slow Core still gets the header and a spinner after a moment
    g_timeout_add(450, +[](gpointer p) -> gboolean {
        auto *pop = GTK_WIDGET(p);
        if (auto *mm = static_cast<Menu *>(g_object_get_data(G_OBJECT(pop), "menu")))
            showMenu(mm);
        g_object_unref(pop);
        return G_SOURCE_REMOVE;
    }, g_object_ref(m->pop));
}

void atPointer(GtkWidget *anchor, double x, double y, const std::function<void()> &fn)
{
    g_pending = {anchor, x, y};
    fn();
    g_pending.anchor = nullptr;
}

void openItemMenuAt(GtkWidget *anchor, double x, double y, const std::string &kind, const std::string &oid, const J &hint)
{
    atPointer(anchor, x, y, [&] { openItemMenu(anchor, kind, oid, hint); });
}

bool openRowMenuAt(GtkWidget *anchor, double x, double y, const std::string &kind, JsonObject *row)
{
    static const char *kinds[] = {"album", "artist", "composer", "playlist", "work", "track", "tag", "genre", "station", "mix", "performance"};
    bool known = false;
    for (const char *k : kinds)
        known = known || kind == k;
    const std::string oid = jstr(row, "oid");
    if (!known || !row || oid.empty())
        return false;
    J hint{{"title", jstr(row, "title").empty() ? jstr(row, "name") : jstr(row, "title")},
           {"subtitle", jstr(row, "artist").empty() ? jstr(row, "subtitle") : jstr(row, "artist")},
           {"image", jstr(row, "image")}, {"context", "grid"}};
    if (kind == "album" && !jstr(row, "key").empty())
        hint.set("albumKey", jstr(row, "key"));
    if (kind == "station")
        hint.set("stationKey", jstr(row, "key")).set("context", "stationPage");
    if (kind == "tag" || kind == "genre")
        hint.set("context", "grid");
    openItemMenuAt(anchor, x, y, kind, oid, hint);
    return true;
}

// Roon's row menu of a queue row (menu_queue_row): clicking the row. Its ⋯ and right-click are the item menu.
void openQueueRowMenu(GtkWidget *anchor, double x, double y, const std::string &id, bool current, bool viewParts, const std::string &albumKey)
{
    GtkWidget *pop = gtk_popover_new();
    gtk_widget_add_css_class(pop, "item-menu");
    gtk_widget_set_parent(pop, anchor);
    const GdkRectangle r{int(x), int(y), 1, 1};
    gtk_popover_set_pointing_to(GTK_POPOVER(pop), &r);
    gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
    gtk_widget_set_halign(pop, GTK_ALIGN_START);
    GtkWidget *box = vbox(2);
    gtk_widget_add_css_class(box, "item-menu-box");
    gtk_widget_set_size_request(box, 220, -1);
    setMargins(box, 4);
    auto add = [&](const char *name, const char *text, const char *icon, const char *action) {
        const std::string a = action;
        gtk_box_append(GTK_BOX(box), menuButton(name, text, icon, "", [pop, id, a] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            S().call("itemAction", J{{"kind", "queue"}, {"oid", id}, {"action", a}, {"args", J()}});
        }));
    };
    // Roon's phone menu (phone_menu_queue_row_consuming) has capitalised words and a "Go To Album" entry (NP-66, NP-103)
    const bool phone = windowCollapsed();
    if (!current)
        add("queue-row-playnow", phone ? "Play This Now" : "Play this now", "media-playback-start-symbolic", "playNow");
    add("queue-row-playfrom", phone ? "Play From Here" : "Play from here", "media-playlist-consecutive-symbolic", "playFromHere");
    if (phone && !albumKey.empty())
        gtk_box_append(GTK_BOX(box), menuButton("queue-row-album", "Go To Album", "media-optical-cd-audio-symbolic", "", [pop, albumKey] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            app().openAlbum(albumKey);
        }));
    add("queue-row-remove", "Remove", "list-remove-symbolic", "remove");
    if (viewParts) {
        GtkWidget *b = menuButton("queue-row-parts", phone ? "View Parts" : "View parts...", "view-list-symbolic", "", [pop, id] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            openQueueParts(id);
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    on(pop, "closed", [pop] {
        g_idle_add_once(+[](gpointer p) {
            if (gtk_widget_get_parent(GTK_WIDGET(p)))
                gtk_widget_unparent(GTK_WIDGET(p));
            g_object_unref(p);
        }, g_object_ref(pop));
    });
    adaptivePopover(pop, "Menu");
    if (!app().shot.out.empty())
        gtk_popover_set_autohide(GTK_POPOVER(pop), FALSE);
    g_lastMenu = pop;
    g_object_add_weak_pointer(G_OBJECT(pop), reinterpret_cast<gpointer *>(&g_lastMenu));
    gtk_popover_popup(GTK_POPOVER(pop));
    if (GtkWidget *b = firstButton(box))
        gtk_widget_grab_focus(b);
}

// ============================================================================================
// pickers
// ============================================================================================
JsonObject *playlistRow(const std::string &oid)
{
    JsonArray *rows = S().propArr("playlistRows");
    for (guint i = 0; i < jlen(rows); ++i)
        if (jstr(jat(rows, i), "oid") == oid)
            return jat(rows, i);
    return nullptr;
}

// The itemAction a picker sends: one item {kind, oid}, or a list {kind, oids | page + all + except}.
static J pickerAction(const std::string &kind, const std::string &oid, const J *target, const char *action, const J &args)
{
    J a{{"kind", kind}};
    if (target) {
        if (JsonObject *t = target->obj()) {
            GList *members = json_object_get_members(t);
            for (GList *it = members; it; it = it->next) {
                const char *k = static_cast<const char *>(it->data);
                a.set(k, Jv(json_node_copy(json_object_get_member(t, k))));
            }
            g_list_free(members);
        }
    } else {
        a.set("oid", oid);
    }
    a.set("action", action).set("args", args);
    return a;
}

// checkPlaylistDuplicates' kind for the menu's kind, and the objects it checks.
static std::string dupKindOf(const std::string &kind)
{
    return kind == "artist" ? "performers" : kind == "composer" ? "composers" : kind == "playlist" ? "playlists" : kind == "performance" ? "performances" : "media";
}

static std::vector<std::string> pickerOids(bool many, J &target, const std::string &oid)
{
    std::vector<std::string> oids;
    if (many) {
        JsonArray *os = jarr(target.obj(), "oids");
        for (guint i = 0; i < jlen(os); ++i)
            oids.push_back(jstrAt(os, i));
    } else if (!oid.empty()) {
        oids.push_back(oid);
    }
    return oids;
}

void openPlaylistPicker(const std::string &kind, const std::string &oid, const J &args, bool canCreate, const J *targetIn)
{
    auto target = std::make_shared<J>(targetIn ? *targetIn : J());
    const bool many = targetIn != nullptr;
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Add to playlist");
    adw_dialog_set_content_width(d, 440);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    if (canCreate) {
        GtkWidget *g = adw_preferences_group_new();
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "New playlist");
        GtkWidget *create = gtk_button_new_with_label("Create");
        gtk_widget_set_name(row, "picker-new-name");
        gtk_widget_set_name(create, "picker-new-create");
        addClasses(create, {"suggested-action"});
        gtk_widget_set_valign(create, GTK_ALIGN_CENTER);
        gtk_widget_set_sensitive(create, FALSE);
        adw_entry_row_add_suffix(ADW_ENTRY_ROW(row), create);
        on(row, "changed", [row, create] { gtk_widget_set_sensitive(create, gtk_editable_get_text(GTK_EDITABLE(row))[0] != 0); });
        auto doCreate = [d, row, kind, oid, args, target, many] {
            const std::string name = gtk_editable_get_text(GTK_EDITABLE(row));
            if (name.empty())
                return;
            J a(args.obj());
            a.set("name", name);
            J skip(args.obj());
            skip.set("name", name).set("excludeDuplicates", true);
            const J act = pickerAction(kind, oid, many ? target.get() : nullptr, "newPlaylist", a);
            const J actSkip = pickerAction(kind, oid, many ? target.get() : nullptr, "newPlaylist", skip);
            // DT-121: Roon checks the selection against itself first (checkPlaylistDuplicates {newPlaylist}); "Skip duplicates"
            // puts each track in once (itemAction newPlaylist {excludeDuplicates}).
            const std::vector<std::string> oids = pickerOids(many, *target, oid);
            if (oids.empty() || kind == "tag" || kind == "genre")
                S().call("itemAction", act);
            else
                checkPlaylistDuplicateAdd("", dupKindOf(kind), oids, true, name, [act] { S().call("itemAction", act); },
                                          [actSkip] { S().call("itemAction", actSkip); }, [] {});
            adw_dialog_close(d);
        };
        onClick(create, doCreate);
        on(row, "entry-activated", doCreate);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    }
    // dialog_playlist_picker_v2: tabs "Recent" and "All" (folders, then playlists by name; a folder opens in place) and a
    // search ("Filter"). Only playlists you can add to are listed.
    auto pick = [d, kind, oid, args, target, many](const std::string &poid) {
        J a(args.obj());
        a.set("playlist", poid);
        const J act = pickerAction(kind, oid, many ? target.get() : nullptr, "playlist", a);
        // DT-121: Playlists::CheckDuplicate first (loomd's checkPlaylistDuplicates); Roon's warning when something is there already, the
        // add as asked or with excludeDuplicates ("Add only new tracks" / "Skip duplicates"), which loomd reads from the action's args
        J skipArgs(args.obj());
        skipArgs.set("playlist", poid).set("excludeDuplicates", true);
        const J actSkip = pickerAction(kind, oid, many ? target.get() : nullptr, "playlist", skipArgs);
        const std::vector<std::string> oids = pickerOids(many, *target, oid);
        auto add = [act, actSkip](bool excludeDuplicates) { S().call("itemAction", excludeDuplicates ? actSkip : act); };
        const std::string ckind = dupKindOf(kind);
        if (oids.empty() || kind == "tag" || kind == "genre")
            add(false);
        else
            checkPlaylistDuplicateAdd(poid, ckind, oids, false, "", [add] { add(false); }, [add] { add(true); }, [] {});
        adw_dialog_close(d);
    };
    auto playlistRow = [pick](JsonObject *p) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(p, "title").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(p, "subtitle").c_str());
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), cover(jstr(p, "image"), 40, CoverShape::Square, "view-list-symbolic"));
        gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
        gtk_widget_set_name(row, "picker-playlist");
        const std::string poid = jstr(p, "oid");
        on(row, "activated", [pick, poid] { pick(poid); });
        return row;
    };
    auto addable = [](JsonObject *p) { return jbool(p, "editable", true) && !jbool(p, "smart"); };
    GtkWidget *stack = adw_view_stack_new();
    GtkWidget *switcher = adw_view_switcher_new();
    adw_view_switcher_set_policy(ADW_VIEW_SWITCHER(switcher), ADW_VIEW_SWITCHER_POLICY_WIDE);
    adw_view_switcher_set_stack(ADW_VIEW_SWITCHER(switcher), ADW_VIEW_STACK(stack));
    gtk_widget_set_name(switcher, "picker-tabs");
    GtkWidget *sg = adw_preferences_group_new();
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(sg), switcher);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(sg));
    // the playlists you can add to, read afresh on every render (the rows follow playlistRows)
    auto addables = [addable] {
        std::vector<JsonObject *> v;
        JsonArray *rows = S().propArr("playlistRows");
        for (guint i = 0; i < jlen(rows); ++i)
            if (addable(jat(rows, i)))
                v.push_back(jat(rows, i));
        return v;
    };
    auto boxed = [] {
        GtkWidget *l = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(l, "boxed-list");
        return l;
    };
    // Recent: the latest changed first
    GtkWidget *recent = boxed();
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(stack), recent, "recent", "Recent", "document-open-recent-symbolic");
    // All: folders then playlists, by name, one folder at a time
    GtkWidget *all = boxed();
    auto folder = std::make_shared<std::string>();
    auto renderAll = std::make_shared<std::function<void()>>();
    *renderAll = [all, folder, renderAll, playlistRow, addables] {
        clearChildren(all);
        JsonArray *folders = S().propArr("playlistFolders");
        if (!folder->empty()) {
            std::string parent;
            for (guint i = 0; i < jlen(folders); ++i)
                if (jstr(jat(folders, i), "id") == *folder)
                    parent = jstr(jat(folders, i), "parentId");
            GtkWidget *up = adw_action_row_new();
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(up), "Back");
            adw_action_row_add_prefix(ADW_ACTION_ROW(up), gtk_image_new_from_icon_name("go-previous-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(up), TRUE);
            gtk_widget_set_name(up, "picker-back");
            on(up, "activated", [folder, parent, renderAll] {
                *folder = parent;
                (*renderAll)();
            });
            gtk_list_box_append(GTK_LIST_BOX(all), up);
        }
        std::vector<JsonObject *> fs;
        for (guint i = 0; i < jlen(folders); ++i)
            if (jstr(jat(folders, i), "parentId") == *folder && !jbool(jat(folders, i), "tidal"))
                fs.push_back(jat(folders, i));
        std::sort(fs.begin(), fs.end(), [](JsonObject *x, JsonObject *y) { return lower(jstr(x, "name")) < lower(jstr(y, "name")); });
        for (JsonObject *f : fs) {
            GtkWidget *r = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(r), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(r), jstr(f, "name").c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), gtk_image_new_from_icon_name("folder-symbolic"));
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), TRUE);
            gtk_widget_set_name(r, "picker-folder");
            const std::string id = jstr(f, "id");
            on(r, "activated", [folder, id, renderAll] {
                *folder = id;
                (*renderAll)();
            });
            gtk_list_box_append(GTK_LIST_BOX(all), r);
        }
        std::vector<JsonObject *> ps;
        for (JsonObject *pl : addables())
            if (jstr(pl, "folderId") == *folder)
                ps.push_back(pl);
        std::sort(ps.begin(), ps.end(), [](JsonObject *x, JsonObject *y) { return jstr(x, "sortKey") < jstr(y, "sortKey"); });
        for (JsonObject *pl : ps)
            gtk_list_box_append(GTK_LIST_BOX(all), playlistRow(pl));
    };
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(stack), all, "all", "All", "view-list-symbolic");
    // Search
    GtkWidget *sbox = vbox(12);
    GtkWidget *filter = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(filter), "Filter");
    gtk_widget_set_name(filter, "picker-filter");
    gtk_box_append(GTK_BOX(sbox), filter);
    GtkWidget *found = boxed();
    gtk_box_append(GTK_BOX(sbox), found);
    auto renderFound = [filter, found, addables, playlistRow] {
        clearChildren(found);
        const std::string q = lower(gtk_editable_get_text(GTK_EDITABLE(filter)));
        if (q.empty())
            return;
        for (JsonObject *pl : addables())
            if (lower(jstr(pl, "title")).find(q) != std::string::npos)
                gtk_list_box_append(GTK_LIST_BOX(found), playlistRow(pl));
    };
    on(filter, "search-changed", renderFound);
    adw_view_stack_add_titled_with_icon(ADW_VIEW_STACK(stack), sbox, "search", "Search", "system-search-symbolic");
    GtkWidget *holder = adw_preferences_group_new();
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(holder), stack);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(holder));
    S().watchMany(holder, {"playlistRows", "playlistFolders"}, [recent, holder, canCreate, addables, playlistRow, renderAll, renderFound] {
        clearChildren(recent);
        std::vector<JsonObject *> byTime = addables();
        std::stable_sort(byTime.begin(), byTime.end(), [](JsonObject *x, JsonObject *y) { return jint(x, "modified", 0) > jint(y, "modified", 0); });
        for (size_t i = 0; i < byTime.size() && i < 20; ++i)
            gtk_list_box_append(GTK_LIST_BOX(recent), playlistRow(byTime[i]));
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(holder),
                                              !byTime.empty() ? nullptr : canCreate ? "No playlists here yet. Name a new one above." : "No playlists here yet.");
        (*renderAll)();
        renderFound();
    });
    app().present(d);
}

void openTagPicker(GtkWidget *anchor, const std::string &kind, const std::string &oid, const J *target)
{
    if (kind.empty()) {
        S().call("loadTags");
    } else if (target) {
        J a = pickerAction(kind, oid, target, "", J());   // loadTagsFor takes the selection like every list call
        json_object_remove_member(a.obj(), "action");
        json_object_remove_member(a.obj(), "args");
        S().call("loadTagsFor", a);
    } else {
        S().call("loadTagsFor", J{{"kind", kind}, {"oid", oid}});
    }
    (void)anchor;
    tagPickerForm();   // popup_tag_picker: "Manage tags"
}

// ============================================================================================
// playlist actions
// ============================================================================================
void newPlaylist()
{
    prompt("Create playlist", "", "", "Create", [](const std::string &name) { S().call("createPlaylist", J{{"name", name}}); });
}

static void trackSmartDialog()
{
    AdwDialog *d = adw_alert_dialog_new("New smart playlist", "Tracks matching these criteria will automatically stay in this playlist.");
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Name");
    GtkWidget *filter = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(filter), "Text filter (optional)");
    GtkWidget *favs = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(favs), "Favourites only");
    gtk_list_box_append(GTK_LIST_BOX(list), name);
    gtk_list_box_append(GTK_LIST_BOX(list), filter);
    gtk_list_box_append(GTK_LIST_BOX(list), favs);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), list);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Create", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", FALSE);
    on(name, "changed", [d, name] { adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(d), "ok", gtk_editable_get_text(GTK_EDITABLE(name))[0] != 0); });
    g_object_set_data(G_OBJECT(d), "name", name);
    g_object_set_data(G_OBJECT(d), "filter", filter);
    g_object_set_data(G_OBJECT(d), "favs", favs);
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
        if (g_strcmp0(resp, "ok") != 0)
            return;
        auto get = [dlg](const char *k) { return std::string(gtk_editable_get_text(GTK_EDITABLE(g_object_get_data(G_OBJECT(dlg), k)))); };
        const bool favs = adw_switch_row_get_active(ADW_SWITCH_ROW(g_object_get_data(G_OBJECT(dlg), "favs")));
        S().call("createTrackSmartPlaylist", J{{"name", get("name")}, {"filter", get("filter")}, {"favorites", favs}});
    }), nullptr);
    app().present(d);
}

void newSmartPlaylist()
{
    AdwDialog *d = adw_alert_dialog_new("New smart playlist", "Smart Playlists can be made from tracks or albums. Pick one to get started.");
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "albums", "Albums", "tracks", "Tracks", nullptr);
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
    g_signal_connect(d, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
        if (g_strcmp0(resp, "albums") == 0)
            app().go("albums", {{"focus", "1"}});
        else if (g_strcmp0(resp, "tracks") == 0)
            trackSmartDialog();
    }), nullptr);
    app().present(d);
}

// Roon's folder dialogs live in pages/playlist_folders.cpp
void newPlaylistFolder(const std::string &parentId) { folderNameDialog("", parentId, ""); }

void renamePlaylistFolder(const std::string &folderId, const std::string &name) { folderNameDialog(folderId, "", name); }

void confirmDeletePlaylistFolder(const std::string &folderId, const std::string &name) { deleteFolderDialog(folderId, name); }

void editPlaylist(const std::string &oid)
{
    JsonObject *p = playlistRow(oid);
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Edit playlist");
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Rename playlist");
    gtk_widget_set_name(name, "edit-playlist-name");
    gtk_editable_set_text(GTK_EDITABLE(name), jstr(p, "title").c_str());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), name);
    // Owner: shared or one profile.
    std::vector<std::string> ownerIds{""};
    GtkStringList *owners = gtk_string_list_new(nullptr);
    gtk_string_list_append(owners, "Shared (visible to all profiles)");
    JsonArray *profiles = S().propArr("profiles");
    guint ownerSel = 0;
    for (guint i = 0; i < jlen(profiles); ++i) {
        JsonObject *pr = jat(profiles, i);
        ownerIds.push_back(jstr(pr, "oid"));
        gtk_string_list_append(owners, jstr(pr, "name").c_str());
        if (jstr(pr, "oid") == jstr(p, "owner"))
            ownerSel = i + 1;
    }
    GtkWidget *owner = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(owner), "Owner");
    adw_combo_row_set_model(ADW_COMBO_ROW(owner), G_LIST_MODEL(owners));
    adw_combo_row_set_selected(ADW_COMBO_ROW(owner), ownerSel);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), owner);
    std::vector<std::string> folderIds{""};
    GtkStringList *folders = gtk_string_list_new(nullptr);
    gtk_string_list_append(folders, "My Playlists");
    JsonArray *fl = S().propArr("playlistFolders");
    guint folderSel = 0;
    for (guint i = 0; i < jlen(fl); ++i) {
        JsonObject *f = jat(fl, i);
        if (!jbool(f, "custom"))
            continue;
        folderIds.push_back(jstr(f, "id"));
        gtk_string_list_append(folders, jstr(f, "name").c_str());
        if (jstr(f, "id") == jstr(p, "folderId"))
            folderSel = guint(folderIds.size() - 1);
    }
    GtkWidget *folder = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(folder), "Folder");
    adw_combo_row_set_model(ADW_COMBO_ROW(folder), G_LIST_MODEL(folders));
    adw_combo_row_set_selected(ADW_COMBO_ROW(folder), folderSel);
    gtk_widget_set_name(folder, "edit-playlist-folder");
    // Roon's folder row has a "Move" button (its folder browser); the drop-down stays for a quick pick
    {
        GtkWidget *mv = gtk_button_new_with_label("Move");
        addClasses(mv, {"flat"});
        gtk_widget_set_valign(mv, GTK_ALIGN_CENTER);
        gtk_widget_set_name(mv, "edit-playlist-move");
        onClick(mv, [d, oid] {
            adw_dialog_close(d);
            playlistFolderBrowser(oid, false);
        });
        adw_action_row_add_suffix(ADW_ACTION_ROW(folder), mv);
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), folder);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    // DT-120: the playlist image ("Add image" / "Change image" / "Remove image"), the read-only note with "Save a local copy",
    // and the image error; all from prop playlistExtras
    GtkWidget *gx = adw_preferences_group_new();
    GtkWidget *extras = vbox(8);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(gx), extras);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(gx));
    S().call("playlistExtras", J{{"oid", oid}});
    S().watch(extras, "playlistExtras", [extras, oid, name, owner, folder] {
        clearChildren(extras);
        JsonObject *x = S().propObj("playlistExtras");
        if (!x || jstr(x, "oid") != oid)
            return;
        const bool readOnly = jbool(x, "readOnly");
        gtk_widget_set_sensitive(name, !readOnly);
        gtk_widget_set_sensitive(owner, !readOnly);
        gtk_widget_set_sensitive(folder, !readOnly);
        if (jbool(x, "supportsCover") && !readOnly && jstr(x, "type") != "Smart") {
            GtkWidget *row = hbox(12);
            gtk_box_append(GTK_BOX(row), cover(jstr(x, "cover"), 64, CoverShape::Square, "loom-playlist-symbolic"));
            gtk_box_append(GTK_BOX(row), label("Playlist image", {"heading"}));
            GtkWidget *buttons = hbox(6);
            gtk_widget_set_hexpand(buttons, TRUE);
            gtk_widget_set_halign(buttons, GTK_ALIGN_END);
            gtk_widget_set_valign(buttons, GTK_ALIGN_CENTER);
            const bool has = jbool(x, "hasCustomCover");
            GtkWidget *pick = gtk_button_new_with_label(has ? "Change image" : "Add image");
            gtk_widget_set_name(pick, "edit-playlist-image");
            onClick(pick, [oid] {
                if (!app().shot.page.empty() || !app().shot.out.empty())
                    return;   // test runs don't open the file chooser
                GtkFileDialog *fd = gtk_file_dialog_new();
                gtk_file_dialog_set_title(fd, "Playlist image");
                gtk_file_dialog_open(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer p) {
                    auto *o = static_cast<std::string *>(p);
                    if (GFile *f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, nullptr)) {
                        gchar *path = g_file_get_path(f);
                        if (path)
                            app().store.call("playlistCover", J{{"oid", *o}, {"path", std::string(path)}});
                        g_free(path);
                        g_object_unref(f);
                    }
                    delete o;
                }, new std::string(oid));
                g_object_unref(fd);
            });
            gtk_box_append(GTK_BOX(buttons), pick);
            if (has) {
                GtkWidget *rm = gtk_button_new_with_label("Remove image");
                gtk_widget_set_name(rm, "edit-playlist-image-remove");
                onClick(rm, [oid] { S().call("playlistCover", J{{"oid", oid}, {"remove", true}}); });
                gtk_box_append(GTK_BOX(buttons), rm);
            }
            gtk_box_append(GTK_BOX(row), buttons);
            gtk_box_append(GTK_BOX(extras), row);
        }
        if (!jstr(x, "coverError").empty())
            gtk_box_append(GTK_BOX(extras), label(jstr(x, "coverError"), {"error"}));
        if (!jstr(x, "readOnlyNote").empty()) {
            GtkWidget *n = label(jstr(x, "readOnlyNote"), {"dim-label"});
            gtk_label_set_wrap(GTK_LABEL(n), TRUE);
            gtk_widget_set_name(n, "edit-playlist-readonly");
            gtk_box_append(GTK_BOX(extras), n);
            GtkWidget *copy = gtk_button_new_with_label("Save a local copy");
            addClasses(copy, {"pill"});
            gtk_widget_set_halign(copy, GTK_ALIGN_START);
            gtk_widget_set_name(copy, "edit-playlist-save-local");
            onClick(copy, [oid] { S().call("clonePlaylistToLocal", J{{"oid", oid}}); });
            gtk_box_append(GTK_BOX(extras), copy);
        }
    });
    GtkWidget *g2 = adw_preferences_group_new();
    GtkWidget *del = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(del), "Delete playlist");
    gtk_widget_add_css_class(del, "destructive-action");
    gtk_widget_set_visible(del, jbool(p, "deletable", true));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), del);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g2));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    const std::string origName = jstr(p, "title"), origOwner = jstr(p, "owner"), origFolder = jstr(p, "folderId");
    onClick(cancel, [d] { adw_dialog_close(d); });
    on(del, "activated", [d, oid] {
        adw_dialog_close(d);
        confirmDeletePlaylist(oid);
    });
    onClick(save, [d, oid, name, owner, folder, ownerIds, folderIds, origName, origOwner, origFolder] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        if (!n.empty() && n != origName)
            S().call("renamePlaylist", J{{"oid", oid}, {"name", n}});
        const std::string ow = ownerIds[std::min<size_t>(adw_combo_row_get_selected(ADW_COMBO_ROW(owner)), ownerIds.size() - 1)];
        if (ow != origOwner)
            S().call("setPlaylistOwner", J{{"oid", oid}, {"profileOid", ow}});
        const std::string fo = folderIds[std::min<size_t>(adw_combo_row_get_selected(ADW_COMBO_ROW(folder)), folderIds.size() - 1)];
        if (fo != origFolder)
            S().call("movePlaylist", J{{"oid", oid}, {"folderId", fo}});
        adw_dialog_close(d);
    });
    app().present(d);
}

void movePlaylist(const std::string &oid)
{
    playlistFolderBrowser(oid, false);   // Roon's dialog_playlist_folder_browser (pages/playlist_folders.cpp)
}

void confirmDeletePlaylist(const std::string &oid)
{
    JsonObject *p = playlistRow(oid);
    const std::string name = p ? jstr(p, "title") : jstr(S().propObj("trackMenu"), "title");
    // confirm_and_delete_playlists for one playlist (DELETECANCEL)
    confirm("Delete 1 playlist", "Are you sure you want to delete the playlist \"" + name + "\"?\n\nDeleting playlists cannot be undone.", "Delete",
            [oid] { S().call("deletePlaylist", J{{"oid", oid}}); });
}

// ============================================================================================
// global dialogs: track sheet, remove from library
// ============================================================================================
static void showTrackSheet()
{
    JsonObject *s = S().propObj("trackSheet");
    const std::string kind = jstr(s, "kind");
    if (kind.empty())
        return;
    if (showTrackWindow(s))   // Roon's lyrics, track credits and file info windows (queueextras.cpp)
        return;
    AdwDialog *d = adw_dialog_new();
    const std::string head = kind == "credits" ? "Credits" : kind == "info" ? (jstr(s, "heading").empty() ? "File info" : jstr(s, "heading")) : "Lyrics";
    adw_dialog_set_title(d, (head + " · " + jstr(s, "title")).c_str());
    adw_dialog_set_content_width(d, 440);
    adw_dialog_set_content_height(d, 640);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = adw_preferences_group_new();
    if (kind == "lyrics") {
        GtkWidget *l = label(jstr(s, "text"), {"sheet-lyrics"});
        gtk_label_set_wrap(GTK_LABEL(l), TRUE);
        gtk_label_set_selectable(GTK_LABEL(l), TRUE);
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), l);
        if (!jstr(s, "footer").empty()) {
            GtkWidget *f = label("Lyrics by " + jstr(s, "footer"), {"dim-label"});
            gtk_widget_set_margin_top(f, 12);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), f);
        }
    } else if (kind == "info" && jlen(jarr(s, "items")) > 1) {
        // several tracks (a list's "View file info..."): one group per track
        JsonArray *items = jarr(s, "items");
        for (guint k = 0; k < jlen(items); ++k) {
            JsonObject *it = jat(items, k);
            GtkWidget *gk = adw_preferences_group_new();
            adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(gk), esc(jstr(it, "title")).c_str());
            JsonArray *rows = jarr(it, "rows");
            for (guint i = 0; i < jlen(rows); ++i) {
                JsonObject *r = jat(rows, i);
                GtkWidget *row = adw_action_row_new();
                gtk_widget_add_css_class(row, "property");
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "label").c_str());
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(jstr(r, "value")).c_str());
                adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(row), TRUE);
                adw_preferences_group_add(ADW_PREFERENCES_GROUP(gk), row);
            }
            adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(gk));
        }
    } else if (kind == "info") {
        JsonArray *rows = jarr(s, "rows");
        for (guint i = 0; i < jlen(rows); ++i) {
            JsonObject *r = jat(rows, i);
            GtkWidget *row = adw_action_row_new();
            gtk_widget_add_css_class(row, "property");
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "label").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(jstr(r, "value")).c_str());
            adw_action_row_set_subtitle_selectable(ADW_ACTION_ROW(row), TRUE);
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
        if (!jstr(s, "url").empty()) {
            const std::string url = jstr(s, "url");
            GtkWidget *b = gtk_button_new_with_label(("View on " + (jstr(s, "service").empty() ? std::string("the service") : jstr(s, "service"))).c_str());
            addClasses(b, {"pill"});
            gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
            gtk_widget_set_margin_top(b, 12);
            onClick(b, [url] { app().openUri(url); });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), b);
        }
    } else {
        JsonArray *cr = jarr(s, "credits");
        for (guint i = 0; i < jlen(cr); ++i) {
            JsonObject *c = jat(cr, i);
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(c, "name").c_str());
            if (!jstr(c, "role").empty())
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), esc(jstr(c, "role")).c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), avatar(jstr(c, "name"), jstr(c, "image"), 32));
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("go-next-symbolic"));
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
            const std::string key = jstr(c, "key");
            on(row, "activated", [d, key] {
                adw_dialog_close(d);
                app().openArtist(key);
            });
            adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
        }
    }
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    on(d, "closed", [] { S().call("clearTrackSheet"); });
    app().present(d);
}

void installGlobalDialogs()
{
    S().watch(nullptr, "trackSheet", [] { showTrackSheet(); }, false);
    installDeleteFlow();
}

} // namespace loom::gtk
