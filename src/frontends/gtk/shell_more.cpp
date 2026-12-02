// The rest of Roon's shell (docs/roon-parity.md "Shell"): the notifications bell and its popup, the message hero, the library and
// database screens, the Core version screens, the "Waiting for your Roon Server" overlay, the alert bar at the bottom, the
// "Undo" play toast, the volume feedback panel, Roon's Support dialog and help links, the forward and share buttons of the top
// bar, the sidebar's keys and bottom bar, and the extra keys (Ctrl+Enter, Ctrl+[ / Ctrl+], Ctrl+/, media keys).
// Props: coreMessages, libraryStatus, coreVersionMismatch, internalLink, alerts, updates, backups, modelStatus, exportRun,
// playFeedback, zones (docs/ipc-protocol.md "Shell services", "Version mismatch", "Alerts", "Zones and outputs").
#include "shell.h"

#include "menus.h"
#include "muse.h"
#include "pages/browse.h"
#include "pages/pages.h"
#include "pages/settings.h"
#include "player.h"
#include "widgets.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <set>

namespace loom::gtk {

namespace {

Store &S() { return app().store; }

constexpr const char *kCss = R"css(
.alert-bar { background-color: @card_bg_color; border-top: 1px solid alpha(currentColor, 0.12); padding: 8px 12px; }
.alert-bar.error image.alert-icon { color: @error_color; }
.alert-bar.info image.alert-icon { color: @accent_color; }
.notif-dot { background-color: @accent_bg_color; border-radius: 9999px; min-width: 8px; min-height: 8px; margin: 4px; }
.notif-new { color: @accent_color; font-weight: 700; font-size: 0.8em; }
.volume-feedback { padding: 14px 22px; border-radius: 16px; }
.volume-feedback .volume-feedback-text { font-size: 1.6em; font-weight: 700; font-feature-settings: "tnum"; }
.shell-screen { background-color: @window_bg_color; }
.resuming-bar { padding: 10px 16px; border-radius: 12px; }
.jump-panel { padding: 10px 18px; border-radius: 14px; }
.jump-panel .jump-text { font-size: 1.8em; font-weight: 700; letter-spacing: 0.05em; }
.jump-panel progressbar trough, .jump-panel progressbar progress { min-height: 3px; }
.scroll-bubble { padding: 6px 12px; border-radius: 10px; font-weight: 700; }
)css";

GtkWidget *g_wasLostBar = nullptr;
bool g_everConnected = false;

// --- help links (Roon's URLs, docs/roon-parity.md SH-92 .. SH-98) -----------------------------------------------------------
void openWeb(const std::string &url) { app().openUri(url); }

// --- notifications (SH-40, SH-69) -------------------------------------------------------------------------------------------
void fillNotifications(GtkWidget *list, GtkWidget *pop)
{
    clearChildren(list);
    JsonArray *items = jarr(S().propObj("coreMessages"), "items");
    int shown = 0;
    for (guint i = 0; i < jlen(items); ++i) {
        JsonObject *m = jat(items, i);
        JsonObject *n = jobj(m, "notification");
        if (!n)
            continue;
        ++shown;
        const std::string oid = jstr(m, "oid");
        GtkWidget *card = vbox(4);
        gtk_widget_add_css_class(card, "card");
        setMargins(card, 0, 0, 8, 0);
        GtkWidget *inner = vbox(4);
        setMargins(inner, 10, 12, 12, 12);
        gtk_box_append(GTK_BOX(card), inner);
        GtkWidget *top = hbox(6);
        if (jstr(m, "status") == "Delivered") {
            GtkWidget *dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
            gtk_widget_add_css_class(dot, "notif-dot");
            gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
            gtk_box_append(GTK_BOX(top), dot);
            gtk_box_append(GTK_BOX(top), label("New", {"notif-new"}));
        }
        gtk_box_append(GTK_BOX(top), spacer());
        GtkWidget *x = iconButton("window-close-symbolic", "Dismiss", {"flat", "circular"});
        gtk_widget_set_name(x, ("notification-dismiss-" + oid).c_str());
        onClick(x, [oid] { S().call("messageDismiss", J{{"oid", oid}}); });
        gtk_box_append(GTK_BOX(top), x);
        gtk_box_append(GTK_BOX(inner), top);
        GtkWidget *t = label(jstr(n, "title"), {"title-4"});
        gtk_label_set_wrap(GTK_LABEL(t), TRUE);
        gtk_box_append(GTK_BOX(inner), t);
        if (!jstr(n, "body").empty()) {
            GtkWidget *b = label(jstr(n, "body"), {"dim-label"});
            gtk_label_set_wrap(GTK_LABEL(b), TRUE);
            gtk_box_append(GTK_BOX(inner), b);
        }
        const std::string actLabel = jstr(n, "actionLabel"), url = jstr(n, "actionUrl");
        if (!actLabel.empty()) {
            GtkWidget *act = gtk_button_new_with_label(actLabel.c_str());
            addClasses(act, {"pill", "suggested-action"});
            gtk_widget_set_halign(act, GTK_ALIGN_START);
            gtk_widget_set_name(act, ("notification-action-" + oid).c_str());
            onClick(act, [oid, url, pop] {
                gtk_popover_popdown(GTK_POPOVER(pop));
                S().call("messageEngaged", J{{"oid", oid}});
                if (!url.empty())
                    openWeb(url);
            });
            gtk_box_append(GTK_BOX(inner), act);
        }
        gtk_box_append(GTK_BOX(list), card);
    }
    if (!shown)
        gtk_box_append(GTK_BOX(list), label("No notifications", {"dim-label"}, 0.5f));
}

// --- the message hero (SH-70) -------------------------------------------------------------------------------------------------
void watchHero()
{
    auto *shownFor = new std::string;
    S().watch(app().win, "coreMessages", [shownFor] {
        JsonObject *hero = jobj(S().propObj("coreMessages"), "hero");
        JsonObject *h = jobj(hero, "hero");
        const std::string oid = jstr(hero, "oid");
        if (!h || oid.empty() || oid == *shownFor)
            return;
        *shownFor = oid;
        AdwDialog *d = adw_dialog_new();
        adw_dialog_set_content_width(d, 460);
        GtkWidget *tv = adw_toolbar_view_new();
        GtkWidget *hb = adw_header_bar_new();
        adw_header_bar_set_show_title(ADW_HEADER_BAR(hb), FALSE);
        adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
        adw_toolbar_view_set_top_bar_style(ADW_TOOLBAR_VIEW(tv), ADW_TOOLBAR_FLAT);
        GtkWidget *box = vbox(12);
        setMargins(box, 6, 24, 24, 24);
        GtkWidget *t = label(jstr(h, "title"), {"title-2"}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(t), TRUE);
        gtk_label_set_justify(GTK_LABEL(t), GTK_JUSTIFY_CENTER);
        gtk_box_append(GTK_BOX(box), t);
        GtkWidget *b = label(jstr(h, "body"), {}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(b), TRUE);
        gtk_label_set_justify(GTK_LABEL(b), GTK_JUSTIFY_CENTER);
        gtk_box_append(GTK_BOX(box), b);
        const std::string actLabel = jstr(h, "actionLabel"), url = jstr(h, "actionUrl");
        if (!actLabel.empty()) {
            GtkWidget *act = gtk_button_new_with_label(actLabel.c_str());
            addClasses(act, {"pill", "suggested-action"});
            gtk_widget_set_halign(act, GTK_ALIGN_CENTER);
            gtk_widget_set_name(act, "hero-action");
            onClick(act, [d, oid, url] {
                if (!url.empty())
                    openWeb(url);
                S().call("messageEngaged", J{{"oid", oid}});
                adw_dialog_close(d);
            });
            gtk_box_append(GTK_BOX(box), act);
        }
        adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), box);
        adw_dialog_set_child(d, tv);
        on(d, "closed", [oid] { S().call("messageDismiss", J{{"oid", oid}}); });
        app().present(d);
        S().call("messageSeen", J{{"oid", oid}});
    });
}

// --- library / database screens (SH-77 .. SH-79) and the Core version screens (SH-75) ------------------------------------------
GtkWidget *helpLink(const std::string &text, const std::string &url)
{
    GtkWidget *b = gtk_button_new_with_label(text.c_str());
    addClasses(b, {"flat", "accent"});
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    onClick(b, [url] { openWeb(url); });
    return b;
}

GtkWidget *switchCoreLink(const std::string &text)
{
    GtkWidget *b = gtk_button_new_with_label(text.empty() ? "Select a different Roon Server" : text.c_str());
    addClasses(b, {"flat", "accent"});
    gtk_widget_set_halign(b, GTK_ALIGN_CENTER);
    gtk_widget_set_name(b, "switch-core");
    onClick(b, [] { openSettings("core"); });
    return b;
}

void fillLibraryScreen(GtkWidget *holder)
{
    clearChildren(holder);
    JsonObject *ls = S().propObj("libraryStatus");
    const std::string state = jstr(ls, "state");
    const bool busy = state == "upgrading" || state == "cleaning";
    AdwStatusPage *sp = ADW_STATUS_PAGE(adw_status_page_new());
    adw_status_page_set_icon_name(sp, busy ? nullptr : state == "storageUnavailable" ? "drive-harddisk-symbolic" : "computer-fail-symbolic");
    adw_status_page_set_title(sp, jstr(ls, "title").c_str());
    std::string desc;
    JsonArray *lines = jarr(ls, "lines");
    for (guint i = 0; i < jlen(lines); ++i)
        desc += (desc.empty() ? "" : "\n\n") + jstrAt(lines, i);
    adw_status_page_set_description(sp, desc.c_str());
    GtkWidget *extra = vbox(6);
    gtk_widget_set_halign(extra, GTK_ALIGN_CENTER);
    if (busy) {
        GtkWidget *spin = adw_spinner_new();
        gtk_widget_set_size_request(spin, 48, 48);
        gtk_box_prepend(GTK_BOX(extra), spin);
    }
    const std::string url = jstr(ls, "helpUrl");
    if (!url.empty())
        gtk_box_append(GTK_BOX(extra), helpLink(state == "failed" || state == "corrupt" ? "Help Center" : "Let us know", url));
    if (state == "corrupt") {
        GtkWidget *restore = gtk_button_new_with_label("Restore a backup");
        addClasses(restore, {"pill", "suggested-action"});
        onClick(restore, [] { openSettings("core/backups"); });
        gtk_box_prepend(GTK_BOX(extra), restore);
    }
    if (!jstr(ls, "switchCoreLabel").empty())
        gtk_box_append(GTK_BOX(extra), switchCoreLink(jstr(ls, "switchCoreLabel")));
    adw_status_page_set_child(sp, extra);
    gtk_box_append(GTK_BOX(holder), GTK_WIDGET(sp));
}

// Roon's win_disconnected_broker for a Core that refuses this version (coreVersionMismatch.screen).
void fillVersionScreen(GtkWidget *holder)
{
    clearChildren(holder);
    JsonObject *vm = S().propObj("coreVersionMismatch");
    const std::string screen = jstr(vm, "screen");
    std::string title, text, moreUrl;
    if (screen == "softwareUpdateNeeded") {
        title = "Software update needed";
        text = "Roon is trying to connect, but it looks like one or more devices on your network need a software update.";
    } else if (screen == "incompatibleVersions") {
        title = "Incompatible versions";
        text = "Roon is trying to connect but your Roon Server and Roon Remote are running different versions.";
        moreUrl = "https://go.roonlabs.com/Roon/incompatible_versions";
    } else if (screen == "legacy") {
        title = "One of your devices is running Roon Legacy";
        moreUrl = "https://go.roonlabs.com/Roon/roon2_legacy_versions";
    } else {
        title = "Time for an upgrade";
        text = jbool(vm, "notCompatible") ? "This device does not support Roon 2.0" : "Install a new version of Roon to continue.";
        moreUrl = "https://go.roonlabs.com/Roon/roon2_incompatible";
    }
    AdwStatusPage *sp = ADW_STATUS_PAGE(adw_status_page_new());
    adw_status_page_set_icon_name(sp, "software-update-available-symbolic");
    adw_status_page_set_title(sp, title.c_str());
    adw_status_page_set_description(sp, text.c_str());
    GtkWidget *box = vbox(12);
    gtk_widget_set_halign(box, GTK_ALIGN_CENTER);
    // one card per side: the Core and this device
    JsonObject *su = jobj(vm, "serverUpdates");
    auto card = [](const std::string &name, const std::string &version, const std::string &branch, const std::string &status) {
        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), name.c_str());
        std::string sub = version;
        if (!branch.empty())
            sub += (sub.empty() ? "" : "  ·  ") + branch;
        if (!status.empty())
            sub += (sub.empty() ? "" : "\n") + status;
        adw_action_row_set_subtitle(ADW_ACTION_ROW(row), sub.c_str());
        return row;
    };
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_widget_set_size_request(list, 360, -1);
    const std::string st = jstr(su, "status");
    const std::string statusText = jbool(su, "updateWorking") ? "Updating" : jbool(su, "updateError") ? "Update failed"
                                   : jbool(su, "updateAvailable") ? "Update available" : st == "upToDate" ? "Up to date" : "";
    gtk_list_box_append(GTK_LIST_BOX(list), card(jstr(vm, "coreName").empty() ? "Roon Server" : jstr(vm, "coreName"),
                                                 jstr(jobj(su, "currentVersion"), "displayValue"), jstr(vm, "serverBranchLabel"), statusText));
    gtk_list_box_append(GTK_LIST_BOX(list), card(windowCollapsed() ? "This Phone" : "This PC", "Loom " LOOM_VERSION, jstr(vm, "localBranchLabel"), ""));
    gtk_box_append(GTK_BOX(box), list);
    if (jbool(vm, "updateNowVisible")) {
        GtkWidget *upd = gtk_button_new_with_label(st == "pending" ? "Relaunch" : "Update now");
        addClasses(upd, {"pill", "suggested-action"});
        gtk_widget_set_halign(upd, GTK_ALIGN_CENTER);
        gtk_widget_set_name(upd, "version-update-now");
        onClick(upd, [] { S().call("coreVersionUpdate"); });
        gtk_box_append(GTK_BOX(box), upd);
        GtkWidget *next = label("In order to connect, first click \"Update now\" above. For more information about resolving mismatched versions visit our Help Center.",
                                {"dim-label"}, 0.5f);
        gtk_label_set_wrap(GTK_LABEL(next), TRUE);
        gtk_label_set_justify(GTK_LABEL(next), GTK_JUSTIFY_CENTER);
        gtk_label_set_max_width_chars(GTK_LABEL(next), 50);
        gtk_box_append(GTK_BOX(box), next);
    }
    GtkWidget *check = gtk_button_new_with_label("Check for an update");
    addClasses(check, {"flat", "accent"});
    gtk_widget_set_halign(check, GTK_ALIGN_CENTER);
    gtk_widget_set_name(check, "version-check");
    onClick(check, [] { S().call("coreVersionCheck"); });
    gtk_box_append(GTK_BOX(box), check);
    if (!moreUrl.empty())
        gtk_box_append(GTK_BOX(box), helpLink("More info", moreUrl));
    gtk_box_append(GTK_BOX(box), switchCoreLink({}));
    adw_status_page_set_child(sp, box);
    gtk_box_append(GTK_BOX(holder), GTK_WIDGET(sp));
}

// --- the bar while the Core is gone after a first connection (SH-76) -----------------------------------------------------------
GtkWidget *resumingBar()
{
    GtkWidget *rev = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(rev), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_halign(rev, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(rev, GTK_ALIGN_START);
    setMargins(rev, 12, 12, 0, 12);
    GtkWidget *bar = hbox(10);
    addClasses(bar, {"osd", "resuming-bar"});
    GtkWidget *spin = adw_spinner_new();
    gtk_box_append(GTK_BOX(bar), spin);
    GtkWidget *col = vbox(2);
    GtkWidget *title = label("Waiting for your Roon Server", {"heading"});
    GtkWidget *sub = label("", {"caption"});
    gtk_label_set_wrap(GTK_LABEL(sub), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(sub), 44);
    gtk_box_append(GTK_BOX(col), title);
    gtk_box_append(GTK_BOX(col), sub);
    gtk_box_append(GTK_BOX(bar), col);
    GtkWidget *help = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(help), "help-about-symbolic");
    addClasses(help, {"flat", "circular"});
    gtk_widget_set_tooltip_text(help, "Help");
    gtk_widget_set_name(help, "resuming-help");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *pl = label("Roon will resume automatically as soon as your Roon Server is available.");
    gtk_label_set_wrap(GTK_LABEL(pl), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(pl), 32);
    setMargins(pl, 8);
    gtk_popover_set_child(GTK_POPOVER(pop), pl);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(help), pop);
    gtk_box_append(GTK_BOX(bar), help);
    GtkWidget *sw = gtk_button_new_with_label("Select a different Roon Server");
    addClasses(sw, {"flat"});
    gtk_widget_set_name(sw, "resuming-switch");
    onClick(sw, [] { openSettings("core"); });
    gtk_box_append(GTK_BOX(bar), sw);
    gtk_revealer_set_child(GTK_REVEALER(rev), bar);
    g_object_set_data(G_OBJECT(rev), "title", title);
    g_object_set_data(G_OBJECT(rev), "sub", sub);
    g_object_set_data(G_OBJECT(rev), "spin", spin);
    g_object_set_data(G_OBJECT(rev), "switch", sw);
    return rev;
}

// After connection.resume_timeout Roon swaps the bar's words (the timeout is not in the outline: 30 s here).
guint g_resumeTimer = 0;
void setResuming(bool lost)
{
    GtkWidget *rev = g_wasLostBar;
    auto *title = GTK_LABEL(g_object_get_data(G_OBJECT(rev), "title"));
    auto *sub = GTK_LABEL(g_object_get_data(G_OBJECT(rev), "sub"));
    auto *spin = GTK_WIDGET(g_object_get_data(G_OBJECT(rev), "spin"));
    auto *sw = GTK_WIDGET(g_object_get_data(G_OBJECT(rev), "switch"));
    if (g_resumeTimer) {
        g_source_remove(g_resumeTimer);
        g_resumeTimer = 0;
    }
    gtk_revealer_set_reveal_child(GTK_REVEALER(rev), lost);
    if (!lost)
        return;
    gtk_label_set_text(title, "Waiting for your Roon Server");
    gtk_widget_set_visible(GTK_WIDGET(sub), FALSE);
    gtk_widget_set_visible(spin, TRUE);
    gtk_widget_set_visible(sw, FALSE);
    g_resumeTimer = g_timeout_add_seconds(30, +[](gpointer) -> gboolean {
        g_resumeTimer = 0;
        GtkWidget *r = g_wasLostBar;
        gtk_label_set_text(GTK_LABEL(g_object_get_data(G_OBJECT(r), "title")), "Uh oh, something’s not right");
        auto *s = GTK_LABEL(g_object_get_data(G_OBJECT(r), "sub"));
        gtk_label_set_text(s, "Make sure your Roon Server is turned on and that you’re connected to the same network.");
        gtk_widget_set_visible(GTK_WIDGET(s), TRUE);
        gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(r), "spin")), FALSE);
        gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(r), "switch")), TRUE);
        return G_SOURCE_REMOVE;
    }, nullptr);
}

// --- the alert bar at the bottom (SH-64) --------------------------------------------------------------------------------------
struct BarItem {
    std::string id, severity, title, text;
    std::vector<std::pair<std::string, std::function<void()>>> buttons;
    std::function<void()> onClose;
};

std::set<std::string> &dismissedBars()
{
    static std::set<std::string> s;
    return s;
}

void reloadPage()
{
    App &a = app();
    const NavArgs cur = a.current();
    if (cur.page.empty())
        return;
    if (a.isServicePage(cur.page)) {
        a.refreshCurrent();
        return;
    }
    S().call("refreshShelves");
    if (!a.isRootPage(cur.page)) {
        g_object_set_data(G_OBJECT(a.nav), "replacing", GINT_TO_POINTER(1));
        adw_navigation_view_pop(a.nav);
        g_object_set_data(G_OBJECT(a.nav), "replacing", GINT_TO_POINTER(0));
    }
    a.navigatingForward = true;
    a.navigate(cur);
    a.navigatingForward = false;
}

std::vector<BarItem> barItems()
{
    std::vector<BarItem> out;
    JsonArray *items = jarr(S().propObj("alerts"), "items");
    for (guint i = 0; i < jlen(items); ++i)
        if (jstr(jat(items, i), "id") == "no_internet")
            out.push_back({"no_internet", "error", jstr(jat(items, i), "title"), jstr(jat(items, i), "text"), {}, {}});
    JsonObject *up = S().propObj("updates");
    const std::string ust = jstr(up, "status");
    if (jbool(up, "supported") && (ust == "available" || ust == "pending"))
        out.push_back({"update_available", "info", "Update available", "A software update is available for one or more of your devices.",
                       {{"Update all", [] { S().call("updatesInstall"); }}, {"View details", [] { openSettings("core"); }}}, {}});
    // Roon's no_backups: no backup was ever made and none is scheduled (the X hides it for good).
    JsonObject *bk = S().propObj("backups");
    if (bk && jhas(bk, "schedules") && jhas(bk, "immediate") && !jlen(jarr(bk, "schedules")) && !jlen(jarr(bk, "items"))
        && jint(jobj(bk, "immediate"), "lastSuccessMs", 0) == 0) {
        const bool hidden = g_key_file_get_boolean(app().state, "alerts", "hideBackupWarning", nullptr);
        if (!hidden)
            out.push_back({"no_backups", "backup", "You haven't backed up Roon yet!", "Regular backups keep your playlists, tags, edits, and play history safe.",
                           {{"Get started", [] { openSettings("core/backups"); }}},
                           [] {
                               g_key_file_set_boolean(app().state, "alerts", "hideBackupWarning", TRUE);
                               app().saveState();
                           }});
    }
    // page_reload: the load of the page on screen failed (its shelves on a streaming page, its lists on a Live Radio page)
    const std::string cur = app().current().page;
    const bool shelfPage = app().isServicePage(cur);
    const bool radioPage = cur == "liveradio" || cur == "radiocategory" || cur == "radioall" || cur == "myliveradio";
    if (JsonObject *ms = S().propObj("modelStatus"); ms && (shelfPage || radioPage)) {
        GList *keys = json_object_get_members(ms);
        bool any = false;
        for (GList *k = keys; k; k = k->next) {
            const std::string id = static_cast<const char *>(k->data);
            if ((shelfPage && hasPrefix(id, "shelf:")) || (radioPage && hasPrefix(id, "list:")))
                any = any || jbool(jobj(ms, id.c_str()), "failed");
        }
        g_list_free(keys);
        if (any)
            out.push_back({"page_reload", "error", "Error loading page", "Please check your network connection.", {{"Reload page", [] { reloadPage(); }}}, {}});
    }
    JsonObject *er = S().propObj("exportRun");
    const std::string est = jstr(er, "status");
    static bool sawRun = false;   // what is there at startup is history: only a run that ends while Loom watches
    if (jbool(er, "running"))
        sawRun = true;
    if (er && sawRun && !jbool(er, "running") && (est == "Success" || est == "Failed"))
        out.push_back({est == "Success" ? "export_completed" : "export_failed", est == "Success" ? "info" : "error",
                       est == "Success" ? "Export completed" : "Export failed to complete", "", {{"View", [] { openAlerts(); }}}, {}});
    return out;
}

GtkWidget *alertBar()
{
    GtkWidget *rev = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(rev), GTK_REVEALER_TRANSITION_TYPE_SLIDE_UP);
    GtkWidget *holder = vbox(0);
    gtk_revealer_set_child(GTK_REVEALER(rev), holder);
    auto rebuild = std::make_shared<std::function<void()>>();
    *rebuild = [rev, holder, rebuild] {
        clearChildren(holder);
        bool any = false;
        for (const BarItem &it : barItems()) {
            if (dismissedBars().count(it.id))
                continue;
            if (any)
                break;   // one strip at a time, as Roon's alertbar_check shows them
            any = true;
            GtkWidget *bar = hbox(12);
            addClasses(bar, {"alert-bar", it.severity.c_str()});
            gtk_widget_set_name(bar, ("alertbar-" + it.id).c_str());
            GtkWidget *ic = gtk_image_new_from_icon_name(it.severity == "error" ? "dialog-error-symbolic" : it.severity == "backup" ? "drive-harddisk-symbolic"
                                                                                                                                  : "dialog-information-symbolic");
            gtk_widget_add_css_class(ic, "alert-icon");
            gtk_box_append(GTK_BOX(bar), ic);
            GtkWidget *col = vbox(0);
            gtk_widget_set_hexpand(col, TRUE);
            gtk_box_append(GTK_BOX(col), label(it.title, {"heading"}));
            if (!it.text.empty()) {
                GtkWidget *t = label(it.text, {"dim-label", "caption"});
                gtk_label_set_wrap(GTK_LABEL(t), TRUE);
                gtk_box_append(GTK_BOX(col), t);
            }
            gtk_box_append(GTK_BOX(bar), col);
            GtkWidget *btns = gtk_flow_box_new();
            gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(btns), GTK_SELECTION_NONE);
            gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(btns), 2);
            gtk_widget_set_valign(btns, GTK_ALIGN_CENTER);
            for (size_t b = 0; b < it.buttons.size(); ++b) {
                GtkWidget *btn = gtk_button_new_with_label(it.buttons[b].first.c_str());
                if (b == 0)
                    gtk_widget_add_css_class(btn, "suggested-action");
                gtk_widget_set_name(btn, ("alertbar-" + it.id + "-" + std::to_string(b)).c_str());
                auto fn = it.buttons[b].second;
                onClick(btn, fn);
                flowAppend(btns, btn);
            }
            gtk_box_append(GTK_BOX(bar), btns);
            GtkWidget *x = iconButton("window-close-symbolic", "Dismiss", {"flat", "circular"});
            gtk_widget_set_valign(x, GTK_ALIGN_CENTER);
            gtk_widget_set_name(x, ("alertbar-close-" + it.id).c_str());
            const std::string id = it.id;
            auto onClose = it.onClose;
            onClick(x, [id, onClose, rebuild] {
                dismissedBars().insert(id);
                if (onClose)
                    onClose();
                (*rebuild)();
            });
            gtk_box_append(GTK_BOX(bar), x);
            gtk_box_append(GTK_BOX(holder), bar);
        }
        gtk_revealer_set_reveal_child(GTK_REVEALER(rev), any);
    };
    S().watchMany(rev, {"alerts", "updates", "backups", "modelStatus", "exportRun"}, [rebuild] { (*rebuild)(); });
    on(app().nav, "notify::visible-page", [rebuild] { (*rebuild)(); });
    // Roon re-checks auto-hidden items on a timer: a dismissed one comes back when it is raised again later.
    S().watchMany(rev, {"updates", "exportRun"}, [] {
        dismissedBars().erase("update_available");
        dismissedBars().erase("export_completed");
        dismissedBars().erase("export_failed");
    }, false);
    return rev;
}

// --- the Undo play toast (SH-61) -----------------------------------------------------------------------------------------------
void watchPlayFeedback()
{
    auto *last = new gint64(-1);
    S().watch(app().win, "playFeedback", [last] {
        JsonObject *f = S().propObj("playFeedback");
        if (!f)
            return;
        const gint64 seq = jint(f, "seq", 0);
        if (*last < 0 || seq == *last) {
            *last = seq;   // what is there at startup is history
            return;
        }
        *last = seq;
        const std::string text = jstr(f, "text"), zone = jstr(f, "zone");
        if (text.empty())
            return;
        bool canUndo = false;
        JsonArray *zones = S().propArr("zones");
        for (guint i = 0; i < jlen(zones); ++i)
            if (jstr(jat(zones, i), "id") == zone)
                canUndo = jbool(jat(zones, i), "canUndo");
        AdwToast *t = adw_toast_new(text.c_str());
        if (jbool(f, "undo") && canUndo) {
            adw_toast_set_button_label(t, "Undo");
            g_object_set_data_full(G_OBJECT(t), "zone", g_strdup(zone.c_str()), g_free);
            g_signal_connect(t, "button-clicked", cb(+[](AdwToast *toast, gpointer) {
                S().call("undo", J{{"zone", static_cast<const char *>(g_object_get_data(G_OBJECT(toast), "zone"))}});
            }), nullptr);
        }
        if (app().toasts)
            adw_toast_overlay_add_toast(app().toasts, t);
    });
}

// --- volume keys and the feedback panel (SH-25, SH-26) -------------------------------------------------------------------------
GtkWidget *g_volPanel = nullptr;
guint g_volHide = 0;

GtkWidget *volumePanel()
{
    GtkWidget *rev = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(rev), GTK_REVEALER_TRANSITION_TYPE_CROSSFADE);
    gtk_widget_set_halign(rev, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(rev, GTK_ALIGN_END);
    setMargins(rev, 0, 0, 36, 0);
    gtk_widget_set_can_target(rev, FALSE);
    GtkWidget *box = hbox(12);
    addClasses(box, {"osd", "volume-feedback"});
    GtkWidget *ic = gtk_image_new_from_icon_name("audio-volume-high-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(ic), 28);
    GtkWidget *col = vbox(0);
    GtkWidget *val = label("", {"volume-feedback-text"});
    GtkWidget *cap = label("", {"caption"});
    gtk_box_append(GTK_BOX(col), val);
    gtk_box_append(GTK_BOX(col), cap);
    gtk_box_append(GTK_BOX(box), ic);
    gtk_box_append(GTK_BOX(box), col);
    gtk_revealer_set_child(GTK_REVEALER(rev), box);
    g_object_set_data(G_OBJECT(rev), "icon", ic);
    g_object_set_data(G_OBJECT(rev), "value", val);
    g_object_set_data(G_OBJECT(rev), "caption", cap);
    gtk_widget_set_name(rev, "volume-feedback");
    return rev;
}

std::vector<JsonObject *> zoneOutputs()
{
    std::vector<JsonObject *> out;
    JsonArray *outs = jarr(S().currentZone(), "outputs");
    for (guint i = 0; i < jlen(outs); ++i)
        out.push_back(jat(outs, i));
    return out;
}

// What Roon's volume_feedback_panel says: the number (or + / - for incremental controls), Muted / Unmuted, Grouped volume,
// Volume control is fixed.
void showVolumeFeedback(const std::string &how)
{
    if (!g_volPanel)
        return;
    const auto outs = zoneOutputs();
    std::string value, caption;
    bool muted = false;
    if (outs.empty())
        return;
    JsonObject *o = outs[0];
    muted = jbool(o, "muted");
    if (!jbool(o, "hasVolume")) {
        value = "";
        caption = "Volume control is fixed";
    } else if (how == "mute") {
        value = muted ? "Unmuted" : "Muted";   // the state it goes to
        muted = !muted;
    } else if (outs.size() > 1) {
        value = how == "up" ? "+" : "-";
        caption = "Grouped volume";
    } else if (jstr(o, "volumeType") == "incremental") {
        value = how == "up" ? "+" : "-";
    } else {
        const double step = std::max(1.0, jnum(o, "step", 1));
        const double lim = how == "uphard" ? jnum(o, "hardMax", jnum(o, "max", 100)) : jnum(o, "softLimit", jnum(o, "max", 100));
        double v = jnum(o, "volume") + (how == "down" ? -step : step);
        v = std::clamp(v, jnum(o, "hardMin", jnum(o, "min")), lim);
        if (muted && how != "down")
            muted = false;
        const long iv = std::lround(v);
        value = std::to_string(iv);
    }
    gtk_image_set_from_icon_name(GTK_IMAGE(g_object_get_data(G_OBJECT(g_volPanel), "icon")), muted ? "audio-volume-muted-symbolic" : "audio-volume-high-symbolic");
    gtk_label_set_text(GTK_LABEL(g_object_get_data(G_OBJECT(g_volPanel), "value")), value.c_str());
    gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(g_volPanel), "value")), !value.empty());
    gtk_label_set_text(GTK_LABEL(g_object_get_data(G_OBJECT(g_volPanel), "caption")), caption.c_str());
    gtk_widget_set_visible(GTK_WIDGET(g_object_get_data(G_OBJECT(g_volPanel), "caption")), !caption.empty());
    gtk_revealer_set_reveal_child(GTK_REVEALER(g_volPanel), TRUE);
    if (g_volHide)
        g_source_remove(g_volHide);
    g_volHide = g_timeout_add(1500, +[](gpointer) -> gboolean {
        g_volHide = 0;
        if (g_volPanel)
            gtk_revealer_set_reveal_child(GTK_REVEALER(g_volPanel), FALSE);
        return G_SOURCE_REMOVE;
    }, nullptr);
}

// Ctrl+Up / Ctrl+Down: every endpoint of the zone, Roon's step (Shift: up to the hard limit). Ctrl+M: all muted or all unmuted.
void volumeKey(const std::string &how)
{
    showVolumeFeedback(how);
    const auto outs = zoneOutputs();
    if (how == "mute") {
        bool anyUnmuted = false;
        for (JsonObject *o : outs)
            anyUnmuted = anyUnmuted || !jbool(o, "muted");
        for (JsonObject *o : outs)
            if (jbool(o, "muted") != anyUnmuted)   // "mute" toggles: only the ones not yet in the target state (all muted when any was not)
                S().call("mute", J{{"output", jstr(o, "id")}});
        return;
    }
    for (JsonObject *o : outs)
        if (jbool(o, "hasVolume"))
            S().call("volumeStep", J{{"output", jstr(o, "id")}, {"dir", how == "down" ? "down" : "up"}, {"limit", how == "uphard" ? "hardlimit" : "softlimit"}});
}

// --- Support dialog (SH-56) ----------------------------------------------------------------------------------------------------
GtkWidget *linkRow(const std::string &title, const std::string &subtitle, const std::string &url, const char *name)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title.c_str());
    adw_action_row_set_subtitle(ADW_ACTION_ROW(row), subtitle.c_str());
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), TRUE);
    gtk_widget_set_name(row, name);
    on(row, "activated", [url] { openWeb(url); });
    return row;
}

// --- the sidebar's keys (SH-29) and its bottom bar (SH-53) -----------------------------------------------------------------------
void sidebarKeys()
{
    GtkEventController *k = gtk_event_controller_key_new();
    g_signal_connect(k, "key-pressed", cb(+[](GtkEventControllerKey *, guint key, guint, GdkModifierType mods, gpointer) -> gboolean {
        if (mods & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SUPER_MASK))
            return FALSE;
        if (key == GDK_KEY_Escape && adw_overlay_split_view_get_collapsed(app().split)) {
            adw_overlay_split_view_set_show_sidebar(app().split, FALSE);
            return TRUE;
        }
        int n = -1;
        if (key >= GDK_KEY_1 && key <= GDK_KEY_9)
            n = int(key - GDK_KEY_1);
        else if (key == GDK_KEY_0)
            n = 9;
        else if (key == GDK_KEY_minus)
            n = 10;
        if (n < 0)
            return FALSE;
        // the n-th entry of the sidebar, in its order (Home, Genres, the services, Live Radio, then the library pages)
        int at = 0;
        for (guint i = 0;; ++i) {
            AdwSidebarItem *it = adw_sidebar_get_item(app().sidebar, i);
            if (!it)
                break;
            auto *nav = static_cast<NavArgs *>(g_object_get_data(G_OBJECT(it), "nav"));
            if (!nav)
                continue;
            if (at++ == n) {
                if (adw_overlay_split_view_get_collapsed(app().split))
                    adw_overlay_split_view_set_show_sidebar(app().split, FALSE);
                app().navigate(*nav);
                return TRUE;
            }
        }
        return FALSE;
    }), nullptr);
    gtk_widget_add_controller(GTK_WIDGET(app().sidebar), k);
}

} // namespace

// ============================================================================================================================
bool shellWasConnected() { return g_everConnected; }

void openSupportDialog()
{
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Support");
    adw_dialog_set_content_width(d, 460);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *box = vbox(18);
    setMargins(box, 12, 24, 24, 24);
    gtk_box_append(GTK_BOX(box), label("How can we help?", {"title-2"}, 0.5f));
    GtkWidget *entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Search");
    gtk_widget_set_name(entry, "support-search");
    on(entry, "activate", [entry] {
        const std::string q = gtk_editable_get_text(GTK_EDITABLE(entry));
        if (q.empty())
            return;
        gchar *e = g_uri_escape_string(q.c_str(), nullptr, FALSE);
        openWeb(std::string("http://go.roonlabs.com/Roon/searchsupport/") + e);
        g_free(e);
    });
    gtk_box_append(GTK_BOX(box), entry);
    GtkWidget *list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
    gtk_widget_add_css_class(list, "boxed-list");
    gtk_list_box_append(GTK_LIST_BOX(list), linkRow("Roon help center", "Find help and learn more about Roon", "https://go.roonlabs.com/Roon/HelpCenter", "support-helpcenter"));
    gtk_list_box_append(GTK_LIST_BOX(list), linkRow("Roon community", "Get help from our support team and community of experts", "https://go.roonlabs.com/Roon/CommunitySupport",
                                                    "support-community"));
    gtk_box_append(GTK_BOX(box), list);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), box);
    adw_dialog_set_child(d, tv);
    app().present(d);
}

GtkWidget *notificationsButton()
{
    GtkWidget *mb = gtk_menu_button_new();
    addClasses(mb, {"flat"});
    gtk_widget_set_name(mb, "notifications-button");
    gtk_widget_set_tooltip_text(mb, "Notifications");
    GtkWidget *ov = gtk_overlay_new();
    gtk_overlay_set_child(GTK_OVERLAY(ov), gtk_image_new_from_icon_name("preferences-system-notifications-symbolic"));
    GtkWidget *dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(dot, "notif-dot");
    gtk_widget_set_halign(dot, GTK_ALIGN_END);
    gtk_widget_set_valign(dot, GTK_ALIGN_START);
    setMargins(dot, 0);
    gtk_widget_set_size_request(dot, 8, 8);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), dot);
    gtk_menu_button_set_child(GTK_MENU_BUTTON(mb), ov);
    GtkWidget *pop = gtk_popover_new();
    adaptivePopover(pop, "Notifications");
    GtkWidget *outer = vbox(8);
    setMargins(outer, 8);
    gtk_widget_set_size_request(outer, 320, -1);
    gtk_box_append(GTK_BOX(outer), label("Notifications", {"heading"}));
    GtkWidget *sw = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(sw), TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(sw), 480);
    GtkWidget *list = vbox(0);
    gtk_widget_set_name(list, "notifications-list");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sw), list);
    gtk_box_append(GTK_BOX(outer), sw);
    gtk_popover_set_child(GTK_POPOVER(pop), outer);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    // Roon marks every delivered notification seen when the popup is dismissed.
    on(pop, "closed", [] {
        if (jbool(S().propObj("coreMessages"), "unread"))
            S().call("messagesSeen");
    });
    S().watch(mb, "coreMessages", [mb, dot, list, pop] {
        JsonObject *cm = S().propObj("coreMessages");
        gtk_widget_set_visible(mb, jbool(cm, "hasMessages"));
        gtk_widget_set_visible(dot, jbool(cm, "unread"));
        fillNotifications(list, pop);
    });
    return mb;
}

GtkWidget *forwardButton()
{
    GtkWidget *b = iconButton("go-next-symbolic", "Forward", {"flat"});
    gtk_widget_set_name(b, "nav-forward");
    onClick(b, [] { app().forward(); });
    gtk_widget_set_visible(b, !app().forwardStack.empty());
    // the sidebar's copy is made before the navigation view: follow it once it is there
    g_idle_add_full(G_PRIORITY_DEFAULT, +[](gpointer w) -> gboolean {
        if (app().nav) {
            g_signal_connect_object(app().nav, "notify::visible-page", cb(+[](GObject *, GParamSpec *, gpointer btn) {
                gtk_widget_set_visible(GTK_WIDGET(btn), !app().forwardStack.empty());
            }), w, GConnectFlags(0));
            // a page popped by Back goes onto the forward stack in the shell's own "popped" handler (connected before this one)
            g_signal_connect_object(app().nav, "popped", cb(+[](GObject *, GObject *, gpointer btn) {
                gtk_widget_set_visible(GTK_WIDGET(btn), !app().forwardStack.empty());
            }), w, GConnectFlags(0));
        }
        return G_SOURCE_REMOVE;
    }, g_object_ref(b), g_object_unref);
    return b;
}

// Roon's top bar share (topbar.share): album and artist pages, when the Core can share links.
GtkWidget *shareButton(const NavArgs &args)
{
    if (args.page != "album" && args.page != "artist")
        return nullptr;
    GtkWidget *b = iconButton("send-to-symbolic", "Share", {"flat"});
    gtk_widget_set_name(b, "topbar-share");
    const std::string kind = args.page;
    onClick(b, [kind] {
        JsonObject *o = S().propObj(kind == "album" ? "album" : "artist");
        openShareDialog(kind, jstr(o, "oid"));
    });
    S().watchMany(b, {"shareSupport", "album", "artist"}, [b, kind] {
        JsonObject *o = S().propObj(kind == "album" ? "album" : "artist");
        gtk_widget_set_visible(b, jbool(S().propObj("shareSupport"), "linkSharing", true) && !jstr(o, "oid").empty());
    });
    return b;
}

// The page's title: a click scrolls the page back to the top (topbar.title_scroll).
void titleScrollsToTop(GtkWidget *title, GtkWidget *pageRoot)
{
    GtkGesture *g = gtk_gesture_click_new();
    g_signal_connect_object(g, "released", cb(+[](GtkGestureClick *, int, double, double, gpointer root) {
        std::function<GtkScrolledWindow *(GtkWidget *)> find = [&find](GtkWidget *w) -> GtkScrolledWindow * {
            if (!w || !gtk_widget_get_mapped(w))
                return nullptr;
            if (GTK_IS_SCROLLED_WINDOW(w)) {
                GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
                if (gtk_adjustment_get_upper(adj) > gtk_adjustment_get_page_size(adj) + 1)
                    return GTK_SCROLLED_WINDOW(w);
            }
            for (GtkWidget *c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
                if (GtkScrolledWindow *s = find(c))
                    return s;
            return nullptr;
        };
        if (GtkScrolledWindow *sw = find(GTK_WIDGET(root))) {
            GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(sw);
            scrollTo(adj, GTK_WIDGET(sw), gtk_adjustment_get_lower(adj), 350);
        }
    }), pageRoot, GConnectFlags(0));
    gtk_widget_add_controller(title, GTK_EVENT_CONTROLLER(g));
}

GtkWidget *wrapShellContent(GtkWidget *nav)
{
    GtkWidget *outer = vbox(0);
    GtkWidget *ov = gtk_overlay_new();
    gtk_widget_set_vexpand(ov, TRUE);
    gtk_overlay_set_child(GTK_OVERLAY(ov), nav);
    // library / database / version screens cover the pages while they apply
    GtkWidget *screen = vbox(0);
    addClasses(screen, {"shell-screen"});
    gtk_widget_set_name(screen, "shell-screen");
    gtk_widget_set_visible(screen, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), screen);
    S().watchMany(screen, {"libraryStatus", "coreVersionMismatch"}, [screen] {
        JsonObject *vm = S().propObj("coreVersionMismatch");
        const std::string state = jstr(S().propObj("libraryStatus"), "state");
        if (jbool(vm, "active")) {
            fillVersionScreen(screen);
            gtk_widget_set_visible(screen, TRUE);
        } else if (!state.empty() && state != "ready" && state != "loading") {
            fillLibraryScreen(screen);
            gtk_widget_set_visible(screen, TRUE);
        } else {
            gtk_widget_set_visible(screen, FALSE);
        }
    });
    g_wasLostBar = resumingBar();
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), g_wasLostBar);
    S().watch(g_wasLostBar, "internalLink", [] {
        const bool connected = S().propStr("internalLink") == "connected";
        if (connected)
            g_everConnected = true;
        setResuming(g_everConnected && !connected && !jbool(S().propObj("coreVersionMismatch"), "active"));
    });
    installJump(ov);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), connectScreen());
    installEdgeArrows(ov);
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), importStepHook());
    g_volPanel = volumePanel();
    gtk_overlay_add_overlay(GTK_OVERLAY(ov), g_volPanel);
    gtk_box_append(GTK_BOX(outer), ov);
    gtk_box_append(GTK_BOX(outer), alertBar());
    return outer;
}

void installShellMore(GtkShortcutController *sc, const std::function<void(GtkShortcutController *, const char *, std::function<void()>)> &shortcut)
{
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_string(css, kCss);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    // full screen also on Ctrl+Enter (SH-02); back / forward on Ctrl+[ and Ctrl+] (SH-06)
    shortcut(sc, "<Control>Return", [] {
        GtkWindow *w = GTK_WINDOW(app().win);
        if (gtk_window_is_fullscreen(w))
            gtk_window_unfullscreen(w);
        else
            gtk_window_fullscreen(w);
    });
    shortcut(sc, "<Control>bracketleft", [] { app().back(); });
    shortcut(sc, "<Control>bracketright", [] { app().forward(); });
    shortcut(sc, "XF86Back", [] { app().back(); });
    shortcut(sc, "XF86Forward", [] { app().forward(); });
    // Ctrl+/: MUSE for the zone (SH-20); again closes it
    shortcut(sc, "<Control>slash", [] {
        if (!S().currentZone())
            return;
        if (AdwDialog *d = adw_application_window_get_visible_dialog(app().win); d && g_object_get_data(G_OBJECT(d), "loom-muse")) {
            adw_dialog_close(d);
            return;
        }
        openMuse();
        if (AdwDialog *d = adw_application_window_get_visible_dialog(app().win))
            g_object_set_data(G_OBJECT(d), "loom-muse", GINT_TO_POINTER(1));
    });
    // media keys (SH-24, SH-25)
    shortcut(sc, "XF86AudioPlay", [] { S().call("playpause"); });
    shortcut(sc, "XF86AudioPause", [] { S().call("playpause"); });
    shortcut(sc, "XF86AudioNext", [] { S().call("next"); });
    shortcut(sc, "XF86AudioPrev", [] { S().call("previous"); });
    shortcut(sc, "XF86AudioRewind", [] { S().call("previous"); });
    shortcut(sc, "XF86AudioForward", [] { S().call("next"); });
    shortcut(sc, "XF86AudioStop", [] { S().call("stop"); });
    shortcut(sc, "XF86AudioRaiseVolume", [] { volumeKey("up"); });
    shortcut(sc, "XF86AudioLowerVolume", [] { volumeKey("down"); });
    shortcut(sc, "XF86AudioMute", [] { volumeKey("mute"); });
    shortcut(sc, "<Control><Shift>Up", [] { volumeKey("uphard"); });

    sidebarKeys();
    installImportDrop();
    watchHero();
    watchPlayFeedback();
}

void volumeShortcut(const std::string &how) { volumeKey(how); }

// The sidebar's bottom bar (home.broo 4842-4930): forward, background work, notifications, bookmarks, settings, profile, More.
GtkWidget *sidebarBottomBar(GtkWidget *bookmarksButton, GtkWidget *profile, GtkWidget *more)
{
    GtkWidget *bar = gtk_center_box_new();
    gtk_widget_add_css_class(bar, "toolbar");
    GtkWidget *start = hbox(2);
    gtk_box_append(GTK_BOX(start), forwardButton());
    gtk_box_append(GTK_BOX(start), alertsButton());
    gtk_box_append(GTK_BOX(start), notificationsButton());
    if (bookmarksButton)
        gtk_box_append(GTK_BOX(start), bookmarksButton);
    GtkWidget *gear = iconButton("emblem-system-symbolic", "Settings", {"flat"});
    gtk_widget_set_name(gear, "sidebar-settings");
    onClick(gear, [] { app().go("settings"); });
    gtk_box_append(GTK_BOX(start), gear);
    gtk_center_box_set_start_widget(GTK_CENTER_BOX(bar), start);
    GtkWidget *end = hbox(2);
    if (profile)
        gtk_box_append(GTK_BOX(end), profile);
    if (more)
        gtk_box_append(GTK_BOX(end), more);
    gtk_center_box_set_end_widget(GTK_CENTER_BOX(bar), end);
    return bar;
}

} // namespace loom::gtk
