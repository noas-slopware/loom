// The item menu's Export... (dialog_export with Roon's three cards, dialog_export_to_folder, dialog_exports) and
// Share... (popup_share_link / dialog_share_link with Copy link, Email, Mastodon and Bluesky; the image card when link sharing is off).
#include "menus.h"
#include "spacing.h"

#include "app.h"
#include "sandbox.h"
#include "socialshare.h"
#include "weblinks.h"
#include "widgets.h"
#include "wizards.h"

#include <adwaita.h>

#include <memory>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

AdwDialog *plainDialog(const std::string &title, int w, int h, GtkWidget **body)
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, title.c_str());
    adw_dialog_set_content_width(d, w);
    if (h > 0)
        adw_dialog_set_content_height(d, h);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    *body = page;
    return d;
}

GtkWidget *addGroup(GtkWidget *page, const char *title, const char *desc = nullptr)
{
    GtkWidget *g = adw_preferences_group_new();
    if (title)
        adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), title);
    if (desc)
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), desc);
    adw_preferences_page_add(ADW_PREFERENCES_PAGE(page), ADW_PREFERENCES_GROUP(g));
    return g;
}

std::string pluralKind(const std::string &kind)
{
    return kind == "artist" ? "artists" : kind == "album" ? "albums" : kind == "track" ? "tracks" : kind == "work" ? "compositions" : kind == "composer" ? "composers" : "items";
}

} // namespace

// dialog_exports: the running export (exportRun) with Roon's state texts.
void exportsList()
{
    GtkWidget *page;
    AdwDialog *d = plainDialog("Exports", 460, 420, &page);
    GtkWidget *g = addGroup(page, nullptr);
    GtkWidget *tools = hbox(sp::s);
    for (const auto &[text, call] : {std::pair<const char *, const char *>{"Clean up", "exportCleanUp"}, {"Pause all", "exportPauseAll"}, {"Resume all", "exportResumeAll"}}) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, (std::string("exports-") + call).c_str());
        const std::string c = call;
        onClick(b, [c] { S().call(c); });
        gtk_box_append(GTK_BOX(tools), b);
    }
    groupSuffix(g, tools);
    GtkWidget *row = adw_action_row_new();
    gtk_widget_set_name(row, "exports-row");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), row);
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_widget_set_valign(bar, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(bar, 100, -1);
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), bar);
    S().watch(row, "exportRun", [row, bar] {
        JsonObject *r = S().propObj("exportRun");
        const std::string status = jstr(r, "status");
        if (!r || status.empty()) {
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), "No current exports.");
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), "");
            gtk_widget_set_visible(bar, FALSE);
            return;
        }
        const std::string state = status == "InProgress" ? "Exporting" : status == "Queued" ? "Queued" : status == "NotAvailable" ? "Failed, destination not available"
                                : status == "OutOfSpace" ? "Failed, out of space" : status == "Unauthorized" ? "Failed, not authorized" : status == "Failed" ? "Failed"
                                : jstr(r, "title");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), (jstr(r, "dest") + "  " + state).c_str());
        const gint64 done = jint(r, "completedTrackCount", 0), total = jint(r, "trackCount", 0), failed = jint(r, "failedTrackCount", 0);
        std::string sub = std::to_string(done) + (total == 1 ? " of 1 track" : " of " + std::to_string(total) + " tracks");
        if (failed)
            sub += failed == 1 ? ", 1 track failed" : ", " + std::to_string(failed) + " tracks failed";
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        gtk_widget_set_visible(bar, total > 0);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), total ? double(done) / double(total) : 0);
    });
    app().present(d);
}

namespace {

// dialog_export_to_folder
void exportToFolder(const std::string &kind)
{
    GtkWidget *page;
    AdwDialog *d = plainDialog("Export to folder", 440, 0, &page);
    GtkWidget *g = addGroup(page, nullptr);
    GtkWidget *count = adw_action_row_new();
    gtk_widget_set_name(count, "export-folder-count");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), count);
    S().watch(count, "exportInfo", [count, kind] {
        const std::string itemsText = jstr(S().propObj("exportInfo"), "itemsText");
        if (!itemsText.empty()) {   // loomd words it as Roon does ("N playlists will be exported" for artists, sic)
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(count), itemsText.c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(count), "Streaming content will not be exported");
            return;
        }
        const gint64 n = jint(S().propObj("exportInfo"), "count", 0);
        std::string noun = kind == "artist" ? "artist" : kind == "album" ? "album" : kind == "work" ? "composition" : kind == "playlist" ? "playlist" : kind == "composer" ? "composer" : kind == "track" ? "track" : "item";
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(count), (std::to_string(n) + " " + noun + (n == 1 ? "" : "s") + " will be exported").c_str());
        adw_action_row_set_subtitle(ADW_ACTION_ROW(count), "Streaming content will not be exported");
    });
    auto dest = std::make_shared<std::string>();
    GtkWidget *folder = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(folder), "No folder chosen");
    GtkWidget *choose = gtk_button_new_with_label("Choose folder");
    gtk_widget_set_valign(choose, GTK_ALIGN_CENTER);
    gtk_widget_set_name(choose, "export-folder-choose");
    adw_action_row_add_suffix(ADW_ACTION_ROW(folder), choose);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), folder);
    GtkWidget *clean = adw_switch_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(clean), "Clean up duplicates");
    gtk_widget_set_name(clean, "export-folder-clean");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), clean);
    GtkWidget *g2 = addGroup(page, nullptr);
    GtkWidget *go = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(go), "Export");
    gtk_widget_add_css_class(go, "suggested-action");
    gtk_widget_set_name(go, "export-folder-go");
    gtk_widget_set_sensitive(go, FALSE);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), go);
    struct C {
        std::shared_ptr<std::string> dest;
        GtkWidget *folder, *go;
    };
    onClick(choose, [dest, folder, go] {
        if (sandboxBlocks("the folder chooser"))
            return;
        GtkFileDialog *fd = gtk_file_dialog_new();
        gtk_file_dialog_set_title(fd, "Select destination folder for export");
        gtk_file_dialog_select_folder(fd, GTK_WINDOW(app().win), nullptr, +[](GObject *src, GAsyncResult *res, gpointer ud) {
            auto *c = static_cast<C *>(ud);
            if (GFile *f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, nullptr)) {
                char *p = g_file_get_path(f);
                if (p) {
                    *c->dest = p;
                    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(c->folder), p);
                    gtk_widget_set_sensitive(c->go, TRUE);
                }
                g_free(p);
                g_object_unref(f);
            }
            delete c;
        }, new C{dest, folder, go});
        g_object_unref(fd);
    });
    on(go, "activated", [d, dest, clean] {
        S().call("exportRun", J{{"dest", *dest}, {"cleanUp", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(clean)))}});
        adw_dialog_close(d);
        exportsList();
    });
    app().present(d);
}

} // namespace

// dialog_export: Folder, Soundiiz and Excel, each when Roon shows it.
void openExportCards(const J &args)
{
    S().call("itemExport", args);
    JsonObject *a = args.obj();
    const std::string kind = jstr(a, "kind");
    J target;
    target.set("kind", kind);
    if (jhas(a, "oids"))
        target.set("oids", Jv(json_node_copy(jmember(a, "oids"))));
    else
        target.set("oid", jstr(a, "oid"));
    GtkWidget *page;
    AdwDialog *d = plainDialog("Export", 460, 0, &page);
    JsonObject *sup = S().propObj("shareSupport");
    const bool playlist = kind == "playlist";
    // Folder: an exportable local item
    GtkWidget *folder = addGroup(page, "Folder", playlist ? "Exports local media and generates an M3U file" : "Exports local media");
    GtkWidget *save = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(save), "Save to...");
    gtk_widget_set_name(save, "export-folder");
    on(save, "activated", [d, kind] {
        adw_dialog_close(d);
        exportToFolder(kind);
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(folder), save);
    S().watch(folder, "exportInfo", [folder] {
        JsonObject *x = S().propObj("exportInfo");
        gtk_widget_set_visible(folder, jbool(x, "loading") || jint(x, "count", 0) > 0);
    });
    // Soundiiz (no compositions)
    if (jbool(sup, "soundiiz", true) && kind != "work") {
        const bool list = kind == "artist" || kind == "album" || kind == "track" || kind == "composer";
        GtkWidget *sz = addGroup(page, "Soundiiz");
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(sz), webLabel(linkMarkup(list ? "Generate a CSV list of " + pluralKind(kind) + " for importing to " : "Generate a CSV for importing to ",
                                                                                  "Soundiiz", "https://soundiiz.com/"),
                                                                       {"dim-label"}));
        GtkWidget *b = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(b), "Save to desktop");
        gtk_widget_set_name(b, "export-soundiiz");
        on(b, "activated", [target] {
            J t = target;
            t.set("format", "soundiiz");
            S().call("spreadsheetExport", t);
            app().toast("Saving to desktop");
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(sz), b);
    }
    // Excel
    if (jbool(sup, "excel", true)) {
        GtkWidget *xl = addGroup(page, "Excel", ("Detailed information about these " + pluralKind(kind)).c_str());
        GtkWidget *b = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(b), "Save to desktop");
        gtk_widget_set_name(b, "export-excel");
        on(b, "activated", [target] {
            J t = target;
            t.set("format", "excel");
            S().call("spreadsheetExport", t);
            app().toast("Saving to desktop");
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(xl), b);
    }
    on(d, "closed", [] { S().call("queueExportClear"); });
    app().present(d);
}

// Share...: a link when the Core shares links (dialog_share_link: Copy link, Email, and Loom's Mastodon and Bluesky), else Roon's image card.
void openShareEntry(const std::string &kind, const std::string &oid, bool linkEntry, const J &hint)
{
    if (!linkEntry && !jbool(S().propObj("shareSupport"), "linkSharing")) {
        openShareCard(kind, oid, hint);
        return;
    }
    const ShareFacts facts = shareFacts(kind, oid, hint);
    S().call("shareLink", J{{"kind", kind}, {"oid", oid}});
    GtkWidget *page;
    AdwDialog *d = plainDialog(kind == "artist" ? "Share artist" : kind == "album" ? "Share album" : "Share track", 400, 0, &page);
    GtkWidget *g = addGroup(page, nullptr);
    GtkWidget *head = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(head), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(head), facts.title.c_str());
    adw_action_row_set_subtitle(ADW_ACTION_ROW(head), facts.artist.c_str());   // no markup: see use-markup above
    gtk_widget_set_visible(head, !facts.title.empty());
    adw_action_row_add_prefix(ADW_ACTION_ROW(head), cover(facts.image, 48, kind == "artist" ? CoverShape::Round : CoverShape::Square));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), head);
    GtkWidget *status = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(status), FALSE);   // a link has '&'s
    adw_preferences_row_set_title_selectable(ADW_PREFERENCES_ROW(status), TRUE);
    gtk_widget_set_name(status, "share-url");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), status);
    GtkWidget *g2 = addGroup(page, nullptr);
    GtkWidget *copy = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(copy), "Copy link");
    adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(copy), "edit-copy-symbolic");
    gtk_widget_set_name(copy, "share-copy");
    GtkWidget *mail = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(mail), "Email");
    adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(mail), "mail-send-symbolic");
    gtk_widget_set_name(mail, "share-email");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), copy);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), mail);
    on(copy, "activated", [] { copyText(jstr(S().propObj("shareLink"), "url")); });
    on(mail, "activated", [] {
        gchar *body = g_uri_escape_string(jstr(S().propObj("shareLink"), "url").c_str(), nullptr, FALSE);
        app().openUri(std::string("mailto:?body=") + body);
        g_free(body);
    });
    std::vector<GtkWidget *> social;
    for (const SocialService &s : socialServices()) {
        const std::string id = s.id, line = facts.line();
        GtkWidget *row = socialRow(s, "share", [id, line] {
            const std::string url = jstr(S().propObj("shareLink"), "url");
            shareText(id, line.empty() ? url : line + "\n" + url);
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), row);
        social.push_back(row);
    }
    S().watch(status, "shareLink", [status, copy, mail, social] {
        JsonObject *x = S().propObj("shareLink");
        for (GtkWidget *row : social)
            gtk_widget_set_sensitive(row, !jstr(x, "url").empty());
        const std::string url = jstr(x, "url");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(status), url.empty() ? (jbool(x, "failed") ? "Roon couldn't make a link for this." : "Getting the link…") : url.c_str());
        gtk_widget_set_sensitive(copy, !url.empty());
        gtk_widget_set_sensitive(mail, !url.empty());
    });
    {   // "Copied to clipboard" shows in the dialog
        GtkWidget *content = GTK_WIDGET(g_object_ref(adw_dialog_get_child(d)));
        adw_dialog_set_child(d, nullptr);
        adw_dialog_set_child(d, withDialogToasts(d, content));
        g_object_unref(content);
    }
    app().present(d);
}

// dialog_share_error when an opened share link can't be shown (shareLinkOpen.error).
void watchShareErrors()
{
    S().watch(nullptr, "shareLinkOpen", [] {
        static std::string last;
        const std::string err = jstr(jobj(S().propObj("shareLinkOpen"), "error"), "state");
        if (!err.empty() && err != last)
            showShareError(err);
        last = err;
    }, false);
}

} // namespace loom::gtk
