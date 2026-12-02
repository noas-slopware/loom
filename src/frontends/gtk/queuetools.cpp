// The queue's ⋮ menu: Add to tag (previously queued / upcoming / everything, tri-state tag rows) and Export (the list
// the Core gives for those tracks). docs/ipc-protocol.md "Queue tags and export".
#include "menus.h"
#include "spacing.h"

#include "widgets.h"

#include <adwaita.h>

#include <functional>
#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

struct Scope {
    const char *id, *text;
};
constexpr Scope kScopes[] = {{"previous", "Previously queued"}, {"upcoming", "Upcoming"}, {"all", "Everything"}};

// The scopes that have items: previous / upcoming counts come from the queue's own menu map.
std::vector<Scope> scopesNow()
{
    JsonObject *t = S().propObj("trackMenu");
    std::vector<Scope> out;
    const gint64 prev = jint(t, "previous", 0), up = jint(t, "upcoming", 0);
    for (const Scope &s : kScopes) {
        const std::string id = s.id;
        if (id == "previous" && prev <= 0)
            continue;
        if (id == "upcoming" && up <= 0)
            continue;
        out.push_back(s);
    }
    return out;
}

// Linked toggle buttons (one active): onPick(scope id) runs when she picks another.
GtkWidget *scopeGroup(const std::vector<Scope> &scopes, const std::string &current, std::function<void(const std::string &)> onPick)
{
    GtkWidget *box = hbox(0);
    gtk_widget_add_css_class(box, "linked");
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    GtkWidget *first = nullptr;
    auto *pick = new std::function<void(const std::string &)>(std::move(onPick));
    g_object_set_data_full(G_OBJECT(box), "pick", pick, +[](gpointer p) { delete static_cast<std::function<void(const std::string &)> *>(p); });
    for (const Scope &s : scopes) {
        GtkWidget *b = gtk_toggle_button_new_with_label(s.text);
        if (first)
            gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b), GTK_TOGGLE_BUTTON(first));
        else
            first = b;
        gtk_widget_set_name(b, (std::string("scope-") + s.id).c_str());
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b), current == s.id);
        const std::string id = s.id;
        on(b, "toggled", [b, id, pick] {
            if (gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)))
                (*pick)(id);
        });
        gtk_box_append(GTK_BOX(box), b);
    }
    return box;
}

std::string pickScope(const std::vector<Scope> &scopes, const std::string &want)
{
    for (const Scope &s : scopes)
        if (want == s.id)
            return want;
    return scopes.empty() ? "all" : scopes.front().id == std::string("previous") && scopes.size() > 1 ? scopes[1].id : scopes.front().id;
}

GtkWidget *boxedListBox()
{
    GtkWidget *lb = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(lb), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(lb, "boxed-list");
    gtk_widget_set_valign(lb, GTK_ALIGN_START);
    return lb;
}

AdwDialog *dialogWith(const char *title, int width, int height, GtkWidget *content)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title);
    adw_dialog_set_content_width(d, width);
    if (height > 0)
        adw_dialog_set_content_height(d, height);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), content);
    adw_dialog_set_child(d, tv);
    return d;
}

} // namespace

// --- Add to tag ------------------------------------------------------------------------------
void openQueueTagDialog(const std::string &scopeWanted)
{
    const auto scopes = scopesNow();
    auto scope = std::make_shared<std::string>(pickScope(scopes, scopeWanted));
    S().call("loadTagsFor", J{{"kind", "queueAll"}, {"scope", *scope}});

    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *sg = scopeGroup(scopes, *scope, [scope](const std::string &id) {
        if (*scope != id) {
            *scope = id;
            S().call("loadTagsFor", J{{"kind", "queueAll"}, {"scope", id}});
        }
    });
    gtk_box_append(GTK_BOX(box), sg);
    GtkWidget *entryRow = hbox(sp::s);
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "New tag");
    gtk_widget_set_hexpand(entry, TRUE);
    GtkWidget *addB = iconButton("list-add-symbolic", "Create and add", {"suggested-action"});
    gtk_widget_set_sensitive(addB, FALSE);
    on(entry, "changed", [entry, addB] { gtk_widget_set_sensitive(addB, gtk_editable_get_text(GTK_EDITABLE(entry))[0] != 0); });
    auto create = [entry] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(entry));
        if (n.empty())
            return;
        S().call("createTag", J{{"name", n}, {"forAlbum", true}});
        gtk_editable_set_text(GTK_EDITABLE(entry), "");
    };
    onClick(addB, create);
    on(entry, "activate", create);
    gtk_box_append(GTK_BOX(entryRow), entry);
    gtk_box_append(GTK_BOX(entryRow), addB);
    gtk_box_append(GTK_BOX(box), entryRow);
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(sw, TRUE);
    GtkWidget *list = boxedListBox();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    gtk_box_append(GTK_BOX(box), sw);
    GtkWidget *empty = label("No tags yet. Name one above.", {"dim-label"}, 0.5f);
    gtk_box_append(GTK_BOX(box), empty);
    S().watch(list, "tags", [list, empty, sw] {
        clearChildren(list);
        JsonArray *tags = S().propArr("tags");
        for (guint i = 0; i < jlen(tags); ++i) {
            JsonObject *tg = jat(tags, i);
            const bool editable = jbool(tg, "editable", true), checked = jbool(tg, "checked"), partial = jbool(tg, "partial");
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (jstr(tg, "name") + (editable ? "" : " · smart")).c_str());
            if (partial)
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "Some of these tracks have it");
            GtkWidget *check = gtk_check_button_new();
            gtk_check_button_set_active(GTK_CHECK_BUTTON(check), checked);
            gtk_check_button_set_inconsistent(GTK_CHECK_BUTTON(check), partial && !checked);
            gtk_widget_set_can_target(check, FALSE);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
            gtk_widget_set_sensitive(row, editable);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), editable);
            gtk_widget_set_name(row, ("queue-tag-" + jstr(tg, "oid")).c_str());
            const std::string toid = jstr(tg, "oid");
            // a tag only some tracks have is added to all of them first
            on(row, "activated", [toid, checked] { S().call("tagTarget", J{{"tag", toid}, {"on", !checked}}); });
            gtk_list_box_append(GTK_LIST_BOX(list), row);
        }
        gtk_widget_set_visible(empty, jlen(tags) == 0);
        gtk_widget_set_visible(sw, jlen(tags) > 0);
    });
    app().present(dialogWith("Add to tag", 420, 520, box));
}

// --- Export ----------------------------------------------------------------------------------
namespace {
struct ExportUi {
    GtkWidget *status = nullptr, *list = nullptr, *copy = nullptr, *save = nullptr, *sw = nullptr;
    std::string csv;
};
} // namespace

namespace {
// The export list dialog (exportInfo): `box` holds what goes above the list (the queue's scope toggle, or nothing).
AdwDialog *exportDialog(GtkWidget *box)
{
    auto ui = std::make_shared<ExportUi>();
    ui->status = label("", {"heading"}, 0.0f);
    gtk_box_append(GTK_BOX(box), ui->status);
    GtkWidget *note = label("Loom doesn't copy the audio files yet. This is the list Roon would export, with the file name each track would get.", {"dim-label", "caption"});
    gtk_label_set_wrap(GTK_LABEL(note), TRUE);
    gtk_widget_set_name(note, "queue-export-note");
    gtk_box_append(GTK_BOX(box), note);
    ui->sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(ui->sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_widget_set_vexpand(ui->sw, TRUE);
    ui->list = boxedListBox();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(ui->sw), ui->list);
    gtk_box_append(GTK_BOX(box), ui->sw);
    GtkWidget *buttons = hbox(sp::s);
    gtk_widget_set_halign(buttons, GTK_ALIGN_END);
    ui->copy = gtk_button_new_with_label("Copy list");
    gtk_widget_set_name(ui->copy, "queue-export-copy");
    ui->save = gtk_button_new_with_label("Save list…");
    gtk_widget_set_name(ui->save, "queue-export-save");
    gtk_box_append(GTK_BOX(buttons), ui->copy);
    gtk_box_append(GTK_BOX(buttons), ui->save);
    gtk_box_append(GTK_BOX(box), buttons);
    onClick(ui->copy, [ui] {
        gdk_clipboard_set_text(gtk_widget_get_clipboard(ui->copy), ui->csv.c_str());
        app().toast("Copied the export list.");
    });
    onClick(ui->save, [ui] {
        GtkFileDialog *fd = gtk_file_dialog_new();
        gtk_file_dialog_set_title(fd, "Save the export list");
        gtk_file_dialog_set_initial_name(fd, "queue-export.csv");
        gtk_file_dialog_save(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
            auto *u = static_cast<std::shared_ptr<ExportUi> *>(ud);
            GFile *f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, nullptr);
            if (f) {
                GError *err = nullptr;
                if (g_file_replace_contents(f, (*u)->csv.data(), (*u)->csv.size(), nullptr, FALSE, G_FILE_CREATE_NONE, nullptr, nullptr, &err))
                    app().toast("Saved the export list.");
                else if (err)
                    g_error_free(err);
                g_object_unref(f);
            }
            delete u;
        }, new std::shared_ptr<ExportUi>(ui));
        g_object_unref(fd);
    });
    S().watch(ui->list, "exportInfo", [ui] {
        JsonObject *x = S().propObj("exportInfo");
        clearChildren(ui->list);
        const bool loading = jbool(x, "loading"), failed = jbool(x, "failed");
        JsonArray *tracks = jarr(x, "tracks");
        const gint64 n = jint(x, "count", 0);
        ui->csv = jstr(x, "manifestCsv");
        std::string text = loading ? "Exporting…" : failed ? "Export failed to complete" : !x || json_object_get_size(x) == 0 ? "" : n == 0 ? "Nothing to export." : n == 1 ? "1 track" : std::to_string(n) + " tracks";
        gtk_label_set_text(GTK_LABEL(ui->status), text.c_str());
        for (guint i = 0; i < jlen(tracks); ++i) {
            JsonObject *t = jat(tracks, i);
            GtkWidget *row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(t, "title").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), (jstr(t, "outputPath")).c_str());
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 2);
            gtk_list_box_append(GTK_LIST_BOX(ui->list), row);
        }
        gtk_widget_set_visible(ui->sw, jlen(tracks) > 0);
        gtk_widget_set_sensitive(ui->copy, !ui->csv.empty());
        gtk_widget_set_sensitive(ui->save, !ui->csv.empty());
    });
    AdwDialog *d = dialogWith("Export", 520, 620, box);
    on(d, "closed", [] { S().call("queueExportClear"); });
    return d;
}
} // namespace

void openQueueExportDialog(const std::string &scopeWanted)
{
    const auto scopes = scopesNow();
    auto scope = std::make_shared<std::string>(pickScope(scopes, scopeWanted));
    S().call("queueExport", J{{"scope", *scope}});
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *sg = scopeGroup(scopes, *scope, [scope](const std::string &id) {
        if (*scope != id) {
            *scope = id;
            S().call("queueExport", J{{"scope", id}});
        }
    });
    gtk_box_append(GTK_BOX(box), sg);
    app().present(exportDialog(box));
}

// Export... on one item of an item menu (itemExport fills the same exportInfo).
void openItemExportDialog(const std::string &kind, const std::string &oid)
{
    S().call("itemExport", J{{"kind", kind}, {"oid", oid}});
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    app().present(exportDialog(box));
}

void openItemExportDialogArgs(const J &args)
{
    S().call("itemExport", args);
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    app().present(exportDialog(box));
}

// --- Share ----------------------------------------------------------------------------------
// The "Share…" menu entry: Roon makes a link for the album, track or artist; copying it is the share.
void openShareDialog(const std::string &kind, const std::string &oid)
{
    S().call("shareLink", J{{"kind", kind}, {"oid", oid}});
    GtkWidget *box = vbox(sp::m);
    setMargins(box, sp::m, sp::l, sp::l, sp::l);
    GtkWidget *status = label("Getting the link…", {"dim-label"}, 0.0f);
    gtk_box_append(GTK_BOX(box), status);
    GtkWidget *entry = gtk_entry_new();
    gtk_widget_set_name(entry, "share-url");
    gtk_editable_set_editable(GTK_EDITABLE(entry), FALSE);
    gtk_widget_set_visible(entry, FALSE);
    gtk_box_append(GTK_BOX(box), entry);
    GtkWidget *copy = gtk_button_new_with_label("Copy link");
    addClasses(copy, {"suggested-action", "pill"});
    gtk_widget_set_name(copy, "share-copy");
    gtk_widget_set_halign(copy, GTK_ALIGN_END);
    gtk_widget_set_sensitive(copy, FALSE);
    onClick(copy, [entry, copy] {
        gdk_clipboard_set_text(gtk_widget_get_clipboard(copy), gtk_editable_get_text(GTK_EDITABLE(entry)));
        app().toast("Copied the link.");
    });
    gtk_box_append(GTK_BOX(box), copy);
    S().watch(box, "shareLink", [status, entry, copy] {
        JsonObject *x = S().propObj("shareLink");
        const std::string url = jstr(x, "url");
        gtk_widget_set_visible(entry, !url.empty());
        gtk_editable_set_text(GTK_EDITABLE(entry), url.c_str());
        gtk_widget_set_sensitive(copy, !url.empty());
        gtk_widget_set_visible(status, url.empty());
        gtk_label_set_text(GTK_LABEL(status), jbool(x, "failed") ? "Roon couldn't make a link for this." : "Getting the link…");
    }, false);
    app().present(dialogWith("Share", 420, 0, box));
}

} // namespace loom::gtk
