// Settings > Backups (backup.broo): the scheduled destinations with their status and menu, the schedule editor,
// "Backup now", the restore / delete list of a backup folder, and the progress windows Roon covers the app with.
#include "settings.h"
#include "../weblinks.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

JsonObject *backups() { return st().propObj("backups"); }

// "12 AM", "N AM", "12 PM", "N PM" (Roon's hour text)
std::string hourText(int h)
{
    h = ((h % 24) + 24) % 24;
    return std::to_string(h % 12 == 0 ? 12 : h % 12) + (h < 12 ? " AM" : " PM");
}

std::string periodText(gint64 seconds)
{
    const gint64 days = std::max<gint64>(1, seconds / 86400);
    return days == 1 ? "1 day" : std::to_string(days) + " days";
}

// backup_status_immediate: the running state, then the last results (Roon's sentences).
std::string errorText(const std::string &e)
{
    if (e == "Unauthorized")
        return "Unable to create backup directory";
    if (e == "MusicPlaying")
        return "Roon cannot start a backup while music is playing";
    if (e == "AlreadyInProgress")
        return "Another backup has already started";
    if (e == "NotFound")
        return "Cannot find the backup directory";
    if (e == "NetworkError" || e == "NetworkTimeout")
        return "Unable to connect, please check your internet connection";
    if (e == "NotAvailable")
        return "Backup directory not available";
    if (e == "QuotaExceeded")
        return "Selected drive is full";
    if (e.empty())
        return "";
    return "Error backing up database";
}

std::string stateText(JsonObject *s)
{
    const std::string st2 = jstr(s, "state");
    const double pct = jnum(s, "percent", -1);
    if (st2 == "Preparing" || st2 == "Completed" || st2 == "Installing" || st2 == "Cancelling")
        return st2;
    if (st2 == "Copying" || st2 == "Transferring")
        return pct >= 0 ? std::to_string(int(std::lround(pct))) + "%" : st2;
    if (st2 == "Restarting")
        return "Unstalling after network issues";
    if (st2 == "CleaningUp")
        return "Cleaning up";
    if (st2 == "RemovingOldBackups")
        return "Removing old backups";
    if (st2 == "NetworkDelayed")
        return "Stalled due to network issues";
    return "";
}

std::string statusLines(JsonObject *s)
{
    std::vector<std::string> l;
    if (!stateText(s).empty())
        l.push_back(stateText(s));
    if (jnum(s, "lastSuccessMs") > 0)
        l.push_back("Last successful backup at " + whenText(jnum(s, "lastSuccessMs")));
    if (jnum(s, "lastFailedMs") > 0) {
        const std::string e = jstr(s, "lastFailedError");
        if (e == "Cancelled" || e == "Canceled")
            l.push_back("Backup canceled at " + whenText(jnum(s, "lastFailedMs")));
        else
            l.push_back("Backup failed at " + whenText(jnum(s, "lastFailedMs")) + (errorText(e).empty() ? "" : " / " + errorText(e)));
    }
    if (jbool(s, "retentionStalled"))
        l.push_back("Old backups are no longer being removed from this destination. Check that Roon can read and write every file there.");
    std::string out;
    for (const std::string &x : l)
        out += (out.empty() ? "" : "\n") + x;
    return out;
}

const char *kConfirmBackup = "Are you sure you want to start a backup? This process can take a while to complete, and Roon will not be accessible during the initial part "
                             "of the backup procedure. Any music playing will also stop. Are you sure you want to proceed?";

// dialog_backups_restore_items: what a backup folder holds, with Restore and Delete.
void restoreItems(const std::string &location, const std::string &where)
{
    st().call("backupsFind", J{{"location", location}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Backups found");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr, nullptr);
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), esc(where).c_str());
    gtk_widget_set_name(g, "backups-found");
    dynamicRows(g, {"backups"}, [location](std::vector<GtkWidget *> &rows) {
        JsonObject *b = backups();
        JsonArray *items = jarr(b, "items");
        // backups.itemsState (loading | error | ready) and Roon's line in itemsText; itemsFor tells whose listing it is.
        if (jstr(b, "itemsFor") != location || jstr(b, "itemsState") == "loading") {
            GtkWidget *r = actionRow("Loading");
            adw_action_row_add_prefix(ADW_ACTION_ROW(r), adw_spinner_new());
            rows.push_back(r);
            return;
        }
        if (jstr(b, "itemsState") == "error") {
            GtkWidget *r = actionRow(jstr(b, "itemsText").empty() ? "There was an error retrieving the backup listing. Please check the backup folder and try again." : jstr(b, "itemsText"));
            gtk_widget_add_css_class(r, "error");
            rows.push_back(r);
            return;
        }
        if (!jlen(items)) {
            rows.push_back(actionRow(jstr(b, "itemsText").empty() ? "No backups found. Please check the backup folder and try again." : jstr(b, "itemsText")));
            return;
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            const std::string machine = jstr(it, "machineId"), name = jstr(it, "backupName");
            GtkWidget *r = actionRow(jstr(it, "machineName"), whenText(jnum(it, "dateMs")) + "\n" + machine +
                                                                  (jstr(it, "description").empty() ? "" : "\n" + jstr(it, "description")));
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(r), 0);
            GtkWidget *restore = rowButton("Restore", [location, machine, name] {
                confirm("Confirm restore",
                        "Are you sure you want to restore this backup? This process can take a while to complete, and it cannot be undone. Restoring a backup will "
                        "permanently overwrite any changes made since your last backup. Are you sure you want to proceed?",
                        "Yes", true, [location, machine, name] { st().call("backupRestore", J{{"location", location}, {"machineId", machine}, {"backupName", name}}); });
            }, {"flat"});
            gtk_widget_set_name(restore, "backup-restore");
            gtk_widget_set_visible(restore, jbool(backups(), "restoreSupported", true));
            GtkWidget *del = rowButton("Delete", [location, machine, name] {
                confirm("Confirm delete",
                        "Are you sure you want to delete this backup? This process can take a while to complete, and it cannot be undone. Deleting a backup will not "
                        "impact any other backups you may have saved. Are you sure you want to proceed?",
                        "Yes", true, [location, machine, name] { st().call("backupDelete", J{{"location", location}, {"machineId", machine}, {"backupName", name}}); });
            }, {"flat", "error"});
            gtk_widget_set_name(del, "backup-delete");
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), restore);
            adw_action_row_add_suffix(ADW_ACTION_ROW(r), del);
            rows.push_back(r);
        }
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

// dialog_edit_backup: add (schedule == nullptr) or edit a scheduled backup.
void editSchedule(JsonObject *schedule)
{
    const bool adding = schedule == nullptr;
    struct Form {
        std::string oid, entry, path;
        AdwDialog *dlg;
        GtkWidget *days, *hour, *ampm, *kept, *where, *error;
    };
    auto f = std::make_shared<Form>();
    f->oid = jstr(schedule, "oid");
    f->path = jstr(jobj(schedule, "location"), "path");
    f->dlg = adw_dialog_new();
    adw_dialog_set_title(f->dlg, adding ? "Add scheduled backup" : "Edit scheduled backup");
    adw_dialog_set_content_width(f->dlg, 480);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    adw_header_bar_set_show_start_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *cancel = gtk_button_new_with_label("Cancel");
    onClick(cancel, [f] { adw_dialog_close(f->dlg); });
    GtkWidget *save = gtk_button_new_with_label("Save");
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_widget_set_name(save, "backup-edit-save");
    adw_header_bar_pack_start(ADW_HEADER_BAR(hdr), cancel);
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), save);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();

    GtkWidget *g1 = group(page, "Backup period",
                          "How often to conduct the backup. If the backup fails, Roon will try again the next day. If the backup succeeds, Roon will try again after this period.");
    f->days = adw_spin_row_new_with_range(1, 365, 1);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->days), "Days");
    adw_spin_row_set_value(ADW_SPIN_ROW(f->days), schedule ? std::max<gint64>(1, jint(schedule, "secondsBetweenBackups", 86400) / 86400) : 7);
    gtk_widget_set_name(f->days, "backup-edit-days");
    auto dayLabel = [f] { adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->days), adw_spin_row_get_value(ADW_SPIN_ROW(f->days)) == 1 ? "Day" : "Days"); };
    dayLabel();
    on(f->days, "notify::value", dayLabel);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), f->days);

    GtkWidget *g2 = group(page, "Time to start backups", "Backups will always start at this time.");
    const int startHour = schedule ? int(jint(schedule, "secondsAfterMidnightLocal", 0) / 3600) : 2;
    f->hour = adw_spin_row_new_with_range(1, 12, 1);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->hour), "Hour");
    adw_spin_row_set_value(ADW_SPIN_ROW(f->hour), startHour % 12 == 0 ? 12 : startHour % 12);
    gtk_widget_set_name(f->hour, "backup-edit-hour");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), f->hour);
    f->ampm = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->ampm), "AM / PM");
    const char *ap[] = {"AM", "PM", nullptr};
    GtkStringList *sl = gtk_string_list_new(ap);
    adw_combo_row_set_model(ADW_COMBO_ROW(f->ampm), G_LIST_MODEL(sl));
    g_object_unref(sl);
    adw_combo_row_set_selected(ADW_COMBO_ROW(f->ampm), startHour >= 12 ? 1 : 0);
    gtk_widget_set_name(f->ampm, "backup-edit-ampm");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), f->ampm);

    GtkWidget *g3 = group(page, "Number of backups to keep",
                          "These backups are incremental, so they shouldn't consume a lot of disk storage. Valid values are 2 - 99");
    f->kept = adw_spin_row_new_with_range(2, 99, 1);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->kept), "Backups");
    adw_spin_row_set_value(ADW_SPIN_ROW(f->kept), schedule ? jint(schedule, "backupsKept", 10) : 10);
    gtk_widget_set_name(f->kept, "backup-edit-kept");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), f->kept);

    GtkWidget *g4 = group(page, "Backup location",
                          "This is where you want your database to be backed up to. We will create a folder called \"RoonBackups\" in the folder you choose, and that folder can "
                          "support backing up multiple Roon Servers.");
    f->where = actionRow(f->path.empty() ? "No folder chosen" : f->path);
    GtkWidget *choose = rowButton("Choose folder to backup to", [f] {
        pickCoreFolder([f](const std::string &entry, const std::string &path) {
            f->entry = entry;
            f->path = path;
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(f->where), path.c_str());
        }, "Choose folder to backup to");
    });
    gtk_widget_set_name(choose, "backup-edit-folder");
    adw_action_row_add_suffix(ADW_ACTION_ROW(f->where), choose);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g4), f->where);
    f->error = label("", {"error"});
    gtk_label_set_wrap(GTK_LABEL(f->error), TRUE);
    gtk_widget_set_visible(f->error, FALSE);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g4), f->error);

    if (!adding) {
        GtkWidget *g5 = group(page, nullptr);
        GtkWidget *del = adw_button_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(del), "Delete");
        gtk_widget_add_css_class(del, "destructive-action");
        gtk_widget_set_name(del, "backup-edit-delete");
        on(del, "activated", [f] {
            confirm("Are you sure you want to remove this backup destination?", "This will not remove any backup files.", "Yes", true, [f] {
                st().call("backupScheduleRemove", J{{"oid", f->oid}});
                adw_dialog_close(f->dlg);
            });
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g5), del);
    }
    onClick(save, [f, adding] {
        if (adding && f->entry.empty()) {
            gtk_label_set_text(GTK_LABEL(f->error), "Invalid path specified");
            gtk_widget_set_visible(f->error, TRUE);
            return;
        }
        int h = int(adw_spin_row_get_value(ADW_SPIN_ROW(f->hour))) % 12;
        if (adw_combo_row_get_selected(ADW_COMBO_ROW(f->ampm)) == 1)
            h += 12;
        J a{{"secondsAfterMidnightLocal", gint64(h) * 3600}, {"secondsBetween", gint64(adw_spin_row_get_value(ADW_SPIN_ROW(f->days))) * 86400},
            {"kept", int(adw_spin_row_get_value(ADW_SPIN_ROW(f->kept)))}};
        if (!f->entry.empty())
            a.set("location", f->entry);
        if (!adding)
            a.set("oid", f->oid);
        st().call(adding ? "backupScheduleAdd" : "backupScheduleEdit", a);
        adw_dialog_close(f->dlg);
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(f->dlg, tv);
    presentOver(f->dlg);
}

GtkWidget *scheduleMenu(JsonObject *s)
{
    auto copy = std::make_shared<J>(s);
    const std::string soid = jstr(s, "oid"), loid = jstr(jobj(s, "location"), "oid"), path = jstr(jobj(s, "location"), "path");
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "view-more-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "More");
    gtk_widget_set_name(mb, "backup-menu");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(2);
    setMargins(box, 6);
    auto entry = [&](const char *text, const char *name, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        addClasses(b, {"flat", "menu-entry"});
        gtk_button_set_child(GTK_BUTTON(b), label(text));
        gtk_widget_set_name(b, name);
        onClick(b, [pop, fn] {
            gtk_popover_popdown(GTK_POPOVER(pop));
            fn();
        });
        gtk_box_append(GTK_BOX(box), b);
    };
    entry("Force backup now", "backup-force", [soid] { confirm("Confirm backup", kConfirmBackup, "Yes", false, [soid] { st().call("backupNowAutomatic", J{{"oid", soid}}); }); });
    entry("Edit", "backup-edit", [copy] { editSchedule(copy->obj()); });
    entry("Clean/restore", "backup-clean", [loid, path] { restoreItems(loid, path); });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

// The windows Roon puts over everything: the snapshot at the start of an immediate backup (win_backup_in_progress),
// the restore (win_backup_restore) and the delete progress (dialog_delete_backup).
void watchProgress()
{
    static bool watching = false;
    if (watching)
        return;
    watching = true;
    static AdwDialog *snap = nullptr, *restore = nullptr, *del = nullptr;
    st().watch(nullptr, "backups", [] {
        JsonObject *b = backups();
        // win_backup_in_progress
        const bool snapshotting = jstr(jobj(b, "immediate"), "state") == "Preparing";
        if (snapshotting && !snap) {
            snap = adw_alert_dialog_new("Snapshotting databases for backup...", "This can take a few minutes or an hour, depending on the size of your Roon Library.");
            adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(snap), adw_spinner_new());
            adw_dialog_set_can_close(snap, FALSE);
            g_object_add_weak_pointer(G_OBJECT(snap), reinterpret_cast<gpointer *>(&snap));
            app().present(snap);
        } else if (!snapshotting && snap) {
            adw_dialog_force_close(snap);
        }
        // win_backup_restore
        JsonObject *r = jobj(b, "restore");
        const std::string rt = jstr(r, "text"), rr = jstr(r, "resultText");
        if ((!rt.empty() || !rr.empty()) && !restore) {
            restore = adw_alert_dialog_new("Restoring backup", nullptr);
            adw_alert_dialog_add_response(ADW_ALERT_DIALOG(restore), "close", "Close");
            adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(restore), "close", FALSE);
            g_signal_connect(restore, "response", cb(+[](AdwAlertDialog *, const char *, gpointer) { st().call("backupRestoreClear"); }), nullptr);
            g_object_add_weak_pointer(G_OBJECT(restore), reinterpret_cast<gpointer *>(&restore));
            app().present(restore);
        }
        if (restore) {
            adw_alert_dialog_set_body(ADW_ALERT_DIALOG(restore), (rr.empty() ? rt : rr).c_str());
            adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(restore), "close", !rr.empty());
            if (rt.empty() && rr.empty())
                adw_dialog_force_close(restore);
        }
        // dialog_delete_backup
        JsonObject *dl = jobj(b, "deleting");
        const bool deleting = dl && !jstr(dl, "text").empty() && !jbool(dl, "done");
        if (deleting && !del) {
            del = adw_alert_dialog_new("Delete backup", nullptr);
            adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(del), "hide", "Hide", "retry", "Retry", "cancel", "Cancel", nullptr);
            adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(del), "cancel", ADW_RESPONSE_DESTRUCTIVE);
            adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(del), adw_spinner_new());
            adw_alert_dialog_set_prefer_wide_layout(ADW_ALERT_DIALOG(del), TRUE);
            g_signal_connect(del, "response", cb(+[](AdwAlertDialog *, const char *resp, gpointer) {
                if (g_strcmp0(resp, "hide") == 0)
                    st().call("backupDeleteClose");
                else if (g_strcmp0(resp, "retry") == 0)
                    st().call("backupDeleteRetry");
                else if (g_strcmp0(resp, "cancel") == 0)
                    st().call("backupDeleteCancel");
            }), nullptr);
            g_object_add_weak_pointer(G_OBJECT(del), reinterpret_cast<gpointer *>(&del));
            app().present(del);
        }
        if (del) {
            adw_alert_dialog_set_body(ADW_ALERT_DIALOG(del), jstr(dl, "text").c_str());
            adw_alert_dialog_set_response_enabled(ADW_ALERT_DIALOG(del), "retry", jbool(dl, "stalled"));
            if (!deleting)
                adw_dialog_force_close(del);
        }
    });
}

} // namespace

void watchBackupProgress() { watchProgress(); }

GtkWidget *backupsPrefs()
{
    watchProgress();
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *intro = group(page, nullptr,
                             "Roon backups contain a copy of your entire Roon database. This includes your account information, settings, edits, and all your profile "
                             "information, including playlists, favorites, and play history. Backup regularly to ensure your Roon library is safe. If possible, we "
                             "recommend backing up to multiple locations.");
    (void)intro;
    GtkWidget *sched = group(page, "Scheduled backups");
    GtkWidget *add = rowButton("Add", [] { editSchedule(nullptr); }, {"flat"});
    gtk_widget_set_name(add, "backups-add");
    adw_preferences_group_set_header_suffix(ADW_PREFERENCES_GROUP(sched), add);
    dynamicRows(sched, {"backups"}, [sched](std::vector<GtkWidget *> &rows) {
        JsonArray *list = jarr(backups(), "schedules");
        if (!jlen(list)) {
            GtkWidget *warn = actionRow("You do not have any scheduled backups configured.");
            GtkWidget *icon = gtk_image_new_from_icon_name("dialog-warning-symbolic");
            gtk_widget_add_css_class(icon, "warning");
            adw_action_row_add_prefix(ADW_ACTION_ROW(warn), icon);
            rows.push_back(warn);
        }
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *s = jat(list, i);
            JsonObject *loc = jobj(s, "location");
            const gint64 kept = jint(s, "backupsKept", 0);
            std::string sub = "Backing up every " + periodText(jint(s, "secondsBetweenBackups", 86400)) + " at " + hourText(int(jint(s, "secondsAfterMidnightLocal", 0) / 3600)) +
                              ", maximum " + std::to_string(kept) + " backups.";
            const std::string lines = statusLines(jobj(s, "status"));
            if (!lines.empty())
                sub += "\n" + lines;
            GtkWidget *row = actionRow(jstr(loc, "path").empty() ? jstr(loc, "name") : jstr(loc, "path"), sub);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("folder-symbolic"));
            gtk_widget_set_name(row, ("backup-" + jstr(s, "oid")).c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), scheduleMenu(s));
            rows.push_back(row);
        }
        (void)sched;
    });

    GtkWidget *manual = group(page, "Backup now",
                              "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts.");
    GtkWidget *start = actionRow("Backup status", "");
    gtk_widget_set_name(start, "backups-manual");
    GtkWidget *startBtn = rowButton("Start", [] {
        pickCoreFolder([](const std::string &entry, const std::string &) {
            confirm("Confirm backup", kConfirmBackup, "Yes", false, [entry] { st().call("backupNowManual", J{{"entry", entry}}); });
        }, "Choose folder to backup to");
    }, {"suggested-action"});
    gtk_widget_set_name(startBtn, "backups-manual-start");
    adw_action_row_add_suffix(ADW_ACTION_ROW(start), startBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(manual), start);
    st().watch(start, "backups", [start] {
        const std::string lines = statusLines(jobj(backups(), "immediate"));
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(start), 0);
        setSubtitle(start, lines);
    });

    GtkWidget *find = group(page, "Restore");
    GtkWidget *findRow = actionRow("Find backups", "Choose folder that contains your backup");
    GtkWidget *findBtn = rowButton("Find backups", [] {
        pickCoreFolder([](const std::string &entry, const std::string &path) { restoreItems(entry, path); }, "Choose folder that contains your backup");
    });
    gtk_widget_set_name(findBtn, "backups-find");
    adw_action_row_add_suffix(ADW_ACTION_ROW(findRow), findBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(find), findRow);
    return page;
}

} // namespace sui
} // namespace loom::gtk
