// Roon's alerts: the warning triangle in the top bar with a count, the list it opens (import and rescan progress, the
// backup that failed, stale background work, an offline storage location) and the toasts the Core's alert bar raises.
// Prop `alerts`: docs/ipc-protocol.md "Alerts".
#include "shell.h"

#include "pages/settings.h"
#include "widgets.h"

#include <adwaita.h>

#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

const char *iconFor(const std::string &severity, bool complete)
{
    if (complete)
        return "object-select-symbolic";
    if (severity == "error")
        return "dialog-error-symbolic";
    if (severity == "warning")
        return "dialog-warning-symbolic";
    if (severity == "progress")
        return "content-loading-symbolic";
    return "dialog-information-symbolic";
}

// An alert's action: a settings page of the Core, or a link.
void runAction(JsonObject *action)
{
    const std::string target = jstr(action, "target"), url = jstr(action, "url");
    if (!url.empty()) {
        app().openUri(url);
        return;
    }
    if (target == "settings/storage")
        openSettings("storage");
    else if (target == "settings/backups")
        openSettings("core/backups");
    else if (target == "settings/library")
        openSettings("core/library");
    else if (hasPrefix(target, "settings/"))
        openSettings("core");
}

void fillAlerts(GtkWidget *list, GtkWidget *empty)
{
    clearChildren(list);
    JsonArray *items = jarr(S().propObj("alerts"), "items");
    for (guint i = 0; i < jlen(items); ++i) {
        JsonObject *a = jat(items, i);
        const std::string sev = jstr(a, "severity"), id = jstr(a, "id"), kind = jstr(a, "kind");
        const bool complete = jbool(a, "complete");
        const std::string detail = jstr(a, "detail");
        JsonObject *action = jobj(a, "action");
        JsonObject *prog = jobj(a, "progress");

        GtkWidget *row;
        const bool expandable = !detail.empty() || action || kind == "bgworkStale";
        if (expandable) {
            row = adw_expander_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(a, "title").c_str());
            adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(row), jstr(a, "text").c_str());
            adw_expander_row_add_prefix(ADW_EXPANDER_ROW(row), gtk_image_new_from_icon_name(iconFor(sev, complete)));
            GtkWidget *inner = vbox(8);
            setMargins(inner, 8, 12, 12, 12);
            if (!detail.empty()) {
                GtkWidget *d = label(detail, {"dim-label"}, 0.0f);
                gtk_label_set_wrap(GTK_LABEL(d), TRUE);
                gtk_box_append(GTK_BOX(inner), d);
            }
            if (kind == "bgworkStale") {   // dialog_background_work_stale's "Next Scheduled: starting at ..." line
                const std::string st = jstr(jobj(S().propObj("alerts"), "nextScheduled"), "staleText");
                if (!st.empty()) {
                    GtkWidget *n = label(st, {"dim-label"}, 0.0f);
                    gtk_label_set_wrap(GTK_LABEL(n), TRUE);
                    gtk_widget_set_name(n, "alert-stale-next");
                    gtk_box_append(GTK_BOX(inner), n);
                }
            }
            GtkWidget *btns = hbox(8);
            gtk_widget_set_halign(btns, GTK_ALIGN_END);
            if (kind == "bgworkStale") {
                GtkWidget *learn = gtk_button_new_with_label("Learn more");
                addClasses(learn, {"flat"});
                gtk_widget_set_name(learn, "alert-learn-more");
                onClick(learn, [] { app().openUri("https://go.roonlabs.com/Roon/Help_BackgroundWork"); });
                gtk_box_append(GTK_BOX(btns), learn);
                GtkWidget *snooze = gtk_button_new_with_label("Remind Me Later");
                gtk_widget_set_name(snooze, "alert-snooze");
                onClick(snooze, [] { S().call("alertsSnooze"); });
                gtk_box_append(GTK_BOX(btns), snooze);
                if (!action) {
                    GtkWidget *sched = gtk_button_new_with_label("Change Schedule");
                    gtk_widget_add_css_class(sched, "suggested-action");
                    gtk_widget_set_name(sched, "alert-change-schedule");
                    onClick(sched, [] { openSettings("core/library"); });
                    gtk_box_append(GTK_BOX(btns), sched);
                }
            }
            if (action) {
                GtkWidget *go = gtk_button_new_with_label(jstr(action, "label").c_str());
                gtk_widget_add_css_class(go, "suggested-action");
                gtk_widget_set_name(go, ("alert-action-" + id).c_str());
                J act(action);
                onClick(go, [act] { runAction(act.obj()); });
                gtk_box_append(GTK_BOX(btns), go);
            }
            gtk_box_append(GTK_BOX(inner), btns);
            // the expander's content is a plain row that holds the inner box
            GtkWidget *content = gtk_list_box_row_new();
            gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(content), inner);
            gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(content), FALSE);
            adw_expander_row_add_row(ADW_EXPANDER_ROW(row), content);
            if (sev == "warning" || sev == "error")
                adw_expander_row_set_expanded(ADW_EXPANDER_ROW(row), TRUE);
        } else {
            row = adw_action_row_new();
            adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(a, "title").c_str());
            adw_action_row_set_subtitle(ADW_ACTION_ROW(row), jstr(a, "text").c_str());
            adw_action_row_add_prefix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name(iconFor(sev, complete)));
            if (sev == "progress" && prog && jint(prog, "total", 0) > 0) {
                GtkWidget *pb = gtk_progress_bar_new();
                gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(pb), double(jint(prog, "done", 0)) / double(jint(prog, "total", 1)));
                gtk_widget_set_valign(pb, GTK_ALIGN_CENTER);
                gtk_widget_set_size_request(pb, 90, -1);
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), pb);
            }
        }
        if (!detail.empty()) {
            GtkWidget *info = gtk_menu_button_new();
            gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(info), "help-about-symbolic");
            addClasses(info, {"flat", "circular"});
            gtk_widget_set_valign(info, GTK_ALIGN_CENTER);
            gtk_widget_set_tooltip_text(info, "More information");
            gtk_widget_set_name(info, ("alert-info-" + id).c_str());
            GtkWidget *pop = gtk_popover_new();
            gtk_widget_add_css_class(pop, "osd");
            GtkWidget *pl = label(detail);
            gtk_label_set_wrap(GTK_LABEL(pl), TRUE);
            gtk_label_set_max_width_chars(GTK_LABEL(pl), 40);
            setMargins(pl, 8);
            gtk_popover_set_child(GTK_POPOVER(pop), pl);
            gtk_menu_button_set_popover(GTK_MENU_BUTTON(info), pop);
            if (ADW_IS_EXPANDER_ROW(row))
                adw_expander_row_add_suffix(ADW_EXPANDER_ROW(row), info);
            else
                adw_action_row_add_suffix(ADW_ACTION_ROW(row), info);
        }
        gtk_widget_set_name(row, ("alert-" + id).c_str());
        gtk_list_box_append(GTK_LIST_BOX(list), row);
    }
    gtk_widget_set_visible(empty, jlen(items) == 0);
}

// Roon's Exports block of dialog_bgwork: the export run with "Clean up", "Pause all", "Resume all", "No current exports."
void fillExports(GtkWidget *box)
{
    clearChildren(box);
    JsonObject *er = S().propObj("exportRun");
    GtkWidget *head = hbox(6);
    GtkWidget *title = label("File exporter:", {"heading"});
    gtk_widget_set_hexpand(title, TRUE);
    gtk_box_append(GTK_BOX(head), title);
    const std::string st = jstr(er, "status");
    const bool running = jbool(er, "running");
    auto link = [head](const char *text, const char *name, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new_with_label(text);
        addClasses(b, {"flat"});
        gtk_widget_set_name(b, name);
        onClick(b, std::move(fn));
        gtk_box_append(GTK_BOX(head), b);
    };
    // ED-140: Roon's client queue (prop exports): failed groups first, then active, then completed
    JsonObject *ex = S().propObj("exports");
    JsonArray *failedRows = jarr(ex, "failed"), *activeRows = jarr(ex, "active"), *doneRows = jarr(ex, "completed");
    const bool queue = ex != nullptr;
    const bool has = queue ? (jlen(failedRows) + jlen(activeRows) + jlen(doneRows)) > 0 : (er && !jstr(er, "dest").empty());
    const bool pausedOrFailed = queue ? jlen(failedRows) > 0 || running : st == "Paused" || st == "Failed";
    if (queue ? jlen(doneRows) > 0 : (has && !running))
        link("Clean up", "exports-cleanup", [] { S().call("exportCleanUp"); });
    if (queue ? jbool(ex, "isActive") : running)
        link("Pause all", "exports-pause", [] { S().call("exportPauseAll"); });
    if (queue ? jlen(failedRows) > 0 || (jlen(activeRows) > 0 && !jbool(ex, "isActive")) : (has && !running && pausedOrFailed))
        link("Resume all", "exports-resume", [] { S().call("exportResumeAll"); });
    gtk_box_append(GTK_BOX(box), head);
    if (!has) {
        gtk_box_append(GTK_BOX(box), label("No current exports.", {"dim-label"}));
        return;
    }
    if (queue) {
        GtkWidget *list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
        gtk_widget_add_css_class(list, "boxed-list");
        gtk_widget_set_name(list, "exports-list");
        for (JsonArray *group : {failedRows, activeRows, doneRows}) {
            for (guint i = 0; i < jlen(group); ++i) {
                JsonObject *r = jat(group, i);
                GtkWidget *row = adw_action_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(r, "location").c_str());
                std::string sub;
                for (const char *k : {"statusText", "progressText", "failedText"}) {
                    const std::string t = jstr(r, k);
                    if (!t.empty()) sub += (sub.empty() ? "" : "  ·  ") + t;
                }
                adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
                if (const gint64 ms = jint(r, "started", 0)) {   // epoch ms
                    GDateTime *t = g_date_time_new_from_unix_local(ms / 1000);
                    gchar *txt = g_date_time_format(t, "%b %-e, %H:%M");
                    adw_action_row_add_suffix(ADW_ACTION_ROW(row), label(txt, {"dim-label", "caption"}));
                    g_free(txt);
                    g_date_time_unref(t);
                }
                gtk_widget_set_name(row, ("exports-row-" + jstr(r, "id")).c_str());
                gtk_list_box_append(GTK_LIST_BOX(list), row);
            }
        }
        gtk_box_append(GTK_BOX(box), list);
        return;
    }
    const gint64 total = jint(er, "trackCount", 0), done = jint(er, "completedTrackCount", 0), failed = jint(er, "failedTrackCount", 0);
    std::string state = running ? "Exporting" : st == "Paused" ? "Paused" : st == "Success" ? "Complete" : st == "Failed" ? "Failed" : st;
    if (st == "NotAvailable")
        state = "Failed, destination not available";
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(er, "dest").c_str());
    std::string sub = state + "  ·  " + std::to_string(done) + " of " + std::to_string(total) + " tracks";
    if (failed > 0)
        sub += "  ·  " + std::to_string(failed) + (failed == 1 ? " track failed" : " tracks failed");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
    gtk_widget_set_name(row, "exports-row");
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_list_box_append(GTK_LIST_BOX(list), row);
    gtk_box_append(GTK_BOX(box), list);
    GtkWidget *hint = label("To get a detailed view of your completed, failed, or in-progress exports, check the exports list.", {"dim-label", "caption"});
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_box_append(GTK_BOX(box), hint);
}

} // namespace

void openAlerts()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Alerts");
    adw_dialog_set_content_width(d, 520);
    adw_dialog_set_content_height(d, 560);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    GtkWidget *box = vbox(12);
    setMargins(box, 12, 18, 18, 18);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_name(list, "alerts-list");
    gtk_widget_set_valign(list, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), list);
    GtkWidget *empty = statusPage("object-select-symbolic", "Nothing needs your attention", "Roon has no alerts right now.");
    gtk_box_append(GTK_BOX(box), empty);
    GtkWidget *exports = vbox(6);
    gtk_widget_set_name(exports, "exports-block");
    gtk_box_append(GTK_BOX(box), exports);
    S().watchMany(exports, {"exportRun", "exports"}, [exports] { fillExports(exports); });
    // dialog_bgwork's "Next scheduled: Starting at 2 AM (in 5 hours)." from alerts.nextScheduled
    GtkWidget *next = label("", {"dim-label"}, 0.0f);
    gtk_label_set_wrap(GTK_LABEL(next), TRUE);
    gtk_widget_set_name(next, "alerts-next-scheduled");
    gtk_box_insert_child_after(GTK_BOX(box), next, list);
    S().watch(next, "alerts", [next] {
        const std::string t = jstr(jobj(S().propObj("alerts"), "nextScheduled"), "text");
        gtk_label_set_text(GTK_LABEL(next), t.c_str());
        gtk_widget_set_visible(next, !t.empty());
    });
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), sw);
    adw_dialog_set_child(d, tv);
    S().watch(list, "alerts", [list, empty] { fillAlerts(list, empty); });
    app().present(d);
}

// The top bar's triangle: shown while the Core has anything to say, with the count of what needs attention.
GtkWidget *alertsButton(bool headerCopy)
{
    const bool headerCopyFlag = headerCopy;
    GtkWidget *b = gtk_button_new();
    gtk_widget_add_css_class(b, "alerts-button");
    gtk_widget_set_name(b, "alerts-button");
    GtkWidget *in = hbox(4);
    GtkWidget *icon = gtk_image_new_from_icon_name("dialog-warning-symbolic");
    GtkWidget *count = label("", {"caption-heading"});
    GtkWidget *spin = adw_spinner_new();
    gtk_widget_set_size_request(spin, 16, 16);
    gtk_box_append(GTK_BOX(in), spin);
    gtk_box_append(GTK_BOX(in), icon);
    gtk_box_append(GTK_BOX(in), count);
    gtk_button_set_child(GTK_BUTTON(b), in);
    gtk_widget_add_css_class(b, "flat");
    onClick(b, [] { openAlerts(); });
    auto refresh = [b, icon, count, spin, headerCopyFlag] {
        JsonObject *a = S().propObj("alerts");
        const gint64 n = jint(a, "count", 0), total = jint(a, "total", 0);
        // Roon's top bar icon (topbar.broo 431-466): the alert (red) wins, then the spinner while work runs, then "Completed"
        // while a finished job waits; paused exports show the paused icon.
        bool working = false, completed = false;
        JsonArray *items = jarr(a, "items");
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            if (jbool(it, "complete"))
                completed = true;
            else if (jstr(it, "severity") == "progress")
                working = true;
        }
        JsonObject *er = S().propObj("exportRun");
        working = working || jbool(er, "running");
        const bool paused = !jbool(er, "running") && jstr(er, "status") == "Paused";
        completed = completed || (!jbool(er, "running") && jstr(er, "status") == "Success");
        gtk_widget_set_visible(b, (total > 0 || working || completed || paused) && !(n == 0 && headerCopyFlag && windowCollapsed()));
        gtk_label_set_text(GTK_LABEL(count), n > 0 ? std::to_string(n).c_str() : "");
        gtk_widget_set_visible(count, n > 0);
        gtk_widget_set_visible(icon, n > 0 || !working);
        gtk_widget_set_visible(spin, n == 0 && working);
        gtk_image_set_from_icon_name(GTK_IMAGE(icon), n > 0 ? "dialog-warning-symbolic" : paused ? "media-playback-pause-symbolic" : "object-select-symbolic");
        if (n > 0)
            gtk_widget_add_css_class(b, "error");
        else
            gtk_widget_remove_css_class(b, "error");
        if (n == 0 && completed && !working)
            gtk_widget_add_css_class(b, "accent");
        else
            gtk_widget_remove_css_class(b, "accent");
        gtk_widget_set_tooltip_text(b, n > 0 ? "Alerts" : working ? "Background work" : paused ? "Paused" : "Completed");
    };
    S().watchMany(b, {"alerts", "exportRun"}, refresh);
    onCollapsedChanged(b, refresh);
    return b;
}

// Toasts: every new entry of alerts.toasts (the Core's alert bar) shows once. What is there at startup is history.
void installAlerts()
{
    auto *seen = new std::set<std::string>;
    auto *first = new bool(true);
    S().watch(app().win, "alerts", [seen, first] {
        if (!S().propObj("alerts"))
            return;   // the Core's first answer is history: wait for it, then show only what comes after
        JsonArray *toasts = jarr(S().propObj("alerts"), "toasts");
        for (guint i = 0; i < jlen(toasts); ++i) {
            JsonObject *t = jat(toasts, i);
            // One toast per entry the Core pushes (its id and time): loomd already applies Roon's rules for which toasts exist
            // and what they say (`text`, no title).
            const std::string id = jstr(t, "id") + "@" + jstr(t, "atMs");
            if (!seen->insert(id).second || *first)
                continue;
            const std::string text = jstr(t, "text");
            if (text.empty())
                continue;
            AdwToast *toast = adw_toast_new(text.c_str());
            if (jbool(t, "sticky"))
                adw_toast_set_timeout(toast, 0);   // Roon's sync toasts stay until clicked
            if (lower(jstr(t, "textKey")).find("hqp") != std::string::npos || lower(jstr(t, "type")).find("hqp") != std::string::npos) {
                adw_toast_set_button_label(toast, "Learn More");
                g_signal_connect(toast, "button-clicked", cb(+[](AdwToast *, gpointer) { app().openUri("https://go.roonlabs.com/Roon/HQP_Auth"); }), nullptr);
            }
            if (app().toasts)
                adw_toast_overlay_add_toast(app().toasts, toast);
        }
        *first = false;
    }, true);
}

} // namespace loom::gtk
