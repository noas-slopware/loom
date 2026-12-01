// Settings > Roon: the Roon Server card (name, the signed-in account, read-only) and its subpages Setup, Roon ARC,
// Backups, Library and Services. They read the Core through the serverSettings, backups, libraryMaintenance and
// serviceLogins props that `coreLoad` brings in, and write with the Core's own calls (docs/ipc-protocol.md "Core
// settings"). Nothing here logs in or out: the daemon has no such call.
#include "settings.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::gtk {
namespace sui {

namespace {

std::string whenText(double ms)
{
    if (ms <= 0)
        return "";
    GDateTime *dt = g_date_time_new_from_unix_local(gint64(ms / 1000.0));
    if (!dt)
        return "";
    gchar *f = g_date_time_format(dt, "%Y-%m-%d %H:%M");
    std::string out = f;
    g_free(f);
    g_date_time_unref(dt);
    return out;
}

std::string clockText(gint64 seconds)
{
    char buf[16];
    std::snprintf(buf, sizeof buf, "%02d:%02d", int((seconds / 3600) % 24), int((seconds / 60) % 60));
    return buf;
}

gint64 parseClock(const std::string &t, bool *ok)
{
    int h = 0, m = 0;
    *ok = std::sscanf(t.c_str(), "%d:%d", &h, &m) == 2 && h >= 0 && h < 24 && m >= 0 && m < 60;
    return gint64(h) * 3600 + gint64(m) * 60;
}

AdwNavigationPage *subpageOf(const char *title, GtkWidget *page)
{
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    return adw_navigation_page_new(tv, title);
}

GtkWidget *infoRow(const std::string &title, const std::string &value)
{
    GtkWidget *row = actionRow(title, value.empty() ? "Unknown" : value);
    gtk_widget_add_css_class(row, "property");
    return row;
}

// ============================================================================================
// Setup
// ============================================================================================
AdwNavigationPage *setupPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g1 = group(page, "Server");
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Server name");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(name), TRUE);
    gtk_widget_set_name(name, "setup-name");
    auto *quiet = new bool(false);
    g_object_set_data_full(G_OBJECT(name), "quiet", quiet, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(name, "serverSettings", [name, quiet] {
        JsonObject *s = jobj(st().propObj("serverSettings"), "setup");
        *quiet = true;
        if (!gtk_widget_has_focus(name))
            gtk_editable_set_text(GTK_EDITABLE(name), jstr(s, "name").c_str());
        *quiet = false;
    });
    on(name, "apply", [name, quiet] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        if (!*quiet && !n.empty())
            st().call("coreSetMachineName", J{{"name", n}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), name);

    GtkWidget *g2 = group(page, "Remotes and streaming");
    GtkWidget *squeeze = switchRow(g2, "Enable Squeezebox support", nullptr,
        [] { return jbool(jobj(jobj(st().propObj("serverSettings"), "setup"), "squeezebox"), "enabled"); },
        [](bool on) { st().call("coreSetEnableSqueezebox", J{{"on", on}}); }, {"serverSettings"});
    gtk_widget_set_name(squeeze, "setup-squeezebox");
    st().watch(squeeze, "serverSettings", [squeeze] {
        JsonObject *sq = jobj(jobj(st().propObj("serverSettings"), "setup"), "squeezebox");
        gtk_widget_set_visible(squeeze, jbool(sq, "supported", true));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(squeeze), jstr(sq, "activity").c_str());
    });
    auto remotesRow = std::make_shared<GtkWidget *>(nullptr);
    auto reverting = std::make_shared<bool>(false);
    GtkWidget *remotes = switchRow(g2, "Accept connections from remotes", "Turn this off and remotes like Loom can no longer reach this server.",
        [] { return jbool(jobj(jobj(st().propObj("serverSettings"), "setup"), "remotes"), "enabled"); },
        [remotesRow, reverting](bool on) {
            if (*reverting)
                return;   // the switch going back after a cancel is not a request
            if (on) {
                st().call("coreSetEnableServer", J{{"on", true}});
                return;
            }
            // Turning it off can cut Loom itself off: confirm first, and a cancel puts the switch back.
            AdwDialog *d = adw_alert_dialog_new("Stop accepting remotes?", "Loom is a remote: it may lose its connection to this server, and only the server itself can turn this back on.");
            adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "cancel", "Cancel", "ok", "Turn off", nullptr);
            adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "ok", ADW_RESPONSE_DESTRUCTIVE);
            adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "cancel");
            g_object_set_data_full(G_OBJECT(d), "row", new std::shared_ptr<GtkWidget *>(remotesRow), +[](gpointer p) { delete static_cast<std::shared_ptr<GtkWidget *> *>(p); });
            g_object_set_data_full(G_OBJECT(d), "reverting", new std::shared_ptr<bool>(reverting), +[](gpointer p) { delete static_cast<std::shared_ptr<bool> *>(p); });
            g_signal_connect(d, "response", cb(+[](AdwAlertDialog *dlg, const char *resp, gpointer) {
                if (g_strcmp0(resp, "ok") == 0) {
                    st().call("coreSetEnableServer", J{{"on", false}});
                    return;
                }
                auto *row = static_cast<std::shared_ptr<GtkWidget *> *>(g_object_get_data(G_OBJECT(dlg), "row"));
                auto *flag = static_cast<std::shared_ptr<bool> *>(g_object_get_data(G_OBJECT(dlg), "reverting"));
                if (row && **row && GTK_IS_WIDGET(**row)) {
                    **flag = true;
                    adw_switch_row_set_active(ADW_SWITCH_ROW(**row), jbool(jobj(jobj(st().propObj("serverSettings"), "setup"), "remotes"), "enabled"));
                    **flag = false;
                }
            }), nullptr);
            presentOver(d);
        }, {"serverSettings"});
    *remotesRow = remotes;
    gtk_widget_set_name(remotes, "setup-remotes");
    st().watch(remotes, "serverSettings", [remotes] {
        gtk_widget_set_visible(remotes, jbool(jobj(jobj(st().propObj("serverSettings"), "setup"), "remotes"), "supported", true));
    });

    GtkWidget *g3 = group(page, "Linn streaming");
    GtkWidget *subnetRow = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(subnetRow), "Subnet for Linn streaming");
    gtk_widget_set_name(subnetRow, "setup-subnet");
    auto *subnets = new std::vector<std::string>;
    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(subnetRow), "subnets", subnets, +[](gpointer p) { delete static_cast<std::vector<std::string> *>(p); });
    g_object_set_data_full(G_OBJECT(subnetRow), "updating", updating, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(subnetRow, "serverSettings", [subnetRow, subnets, updating] {
        JsonObject *sc = jobj(jobj(st().propObj("serverSettings"), "setup"), "songcast");
        gtk_widget_set_visible(subnetRow, jbool(sc, "supported", true));
        subnets->clear();
        GtkStringList *sl = gtk_string_list_new(nullptr);
        guint sel = 0;
        for (guint i = 0; i < jlen(jarr(sc, "subnets")); ++i) {
            const std::string s = jstrAt(jarr(sc, "subnets"), i);
            subnets->push_back(s);
            gtk_string_list_append(sl, s.c_str());
            if (s == jstr(sc, "subnet"))
                sel = i;
        }
        *updating = true;
        adw_combo_row_set_model(ADW_COMBO_ROW(subnetRow), G_LIST_MODEL(sl));
        g_object_unref(sl);
        adw_combo_row_set_selected(ADW_COMBO_ROW(subnetRow), sel);
        *updating = false;
    });
    on(subnetRow, "notify::selected", [subnetRow, subnets, updating] {
        const guint i = adw_combo_row_get_selected(ADW_COMBO_ROW(subnetRow));
        if (!*updating && i < subnets->size())
            st().call("coreSetSongcastSubnet", J{{"subnet", (*subnets)[i]}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), subnetRow);

    GtkWidget *g4 = group(page, "HQPlayer", "Type the IP address of the device running HQPlayer below.");
    GtkWidget *host = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(host), "Add HQPlayer");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(host), TRUE);
    gtk_widget_set_name(host, "setup-hqplayer");
    on(host, "apply", [host] {
        const std::string h = gtk_editable_get_text(GTK_EDITABLE(host));
        if (!h.empty()) {
            st().call("coreAddHqPlayer", J{{"host", h}});
            gtk_editable_set_text(GTK_EDITABLE(host), "");
        }
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g4), host);
    st().watch(g4, "serverSettings", [g4] {
        gtk_widget_set_visible(g4, jbool(jobj(jobj(st().propObj("serverSettings"), "setup"), "hqplayer"), "supported", true));
    });
    return subpageOf("Setup", page);
}

// ============================================================================================
// Roon ARC (read-only)
// ============================================================================================
AdwNavigationPage *arcPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g1 = group(page, "Roon ARC", "Download Roon ARC to connect Roon from outside your home.");
    GtkWidget *status = actionRow("");
    gtk_widget_set_name(status, "arc-status");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), status);
    GtkWidget *reason = actionRow("Status", "");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), reason);
    GtkWidget *tail = actionRow("Tailscale remote access", "");
    gtk_widget_set_name(tail, "arc-tailscale");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), tail);
    GtkWidget *port = actionRow("Listening port", "");
    gtk_widget_set_name(port, "arc-port");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), port);

    GtkWidget *g2 = group(page, "Roon Server information");
    GtkWidget *host = infoRow("Hostname", ""), *mac = infoRow("MAC Address", ""), *v6 = infoRow("IPv6 Address", ""), *v4 = infoRow("IPv4 Address", "");
    for (GtkWidget *r : {host, mac, v6, v4})
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), r);
    st().watch(page, "serverSettings", [=] {
        JsonObject *arc = jobj(st().propObj("serverSettings"), "arc");
        JsonObject *srv = jobj(st().propObj("serverSettings"), "server");
        gtk_widget_set_visible(status, arc != nullptr);
        const bool ready = jbool(arc, "ready") || jstr(arc, "status") == "Ready";
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(status), ready ? "Ready" : "Not ready");
        setSubtitle(status, ready ? "Roon ARC can securely access your Roon Server" : "Roon ARC will not be able to access your Roon Server");
        setSubtitle(reason, jstr(arc, "reason").empty() ? jstr(arc, "status") : jstr(arc, "status") + ": " + jstr(arc, "reason"));
        setSubtitle(tail, jstr(arc, "tailscaleText").empty() ? jstr(arc, "tailscale") : jstr(arc, "tailscaleText"));
        std::string p = !jmember(arc, "port") ? "Automatic" : jint(arc, "port", 0) == 0 ? "Off" : std::to_string(jint(arc, "port", 0));
        setSubtitle(port, p + " · Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server.");
        setSubtitle(host, jstr(srv, "coreName").empty() ? jstr(srv, "name") : jstr(srv, "coreName"));
        setSubtitle(mac, jstr(arc, "mac"));
        setSubtitle(v6, jstr(arc, "externalIpv6"));
        setSubtitle(v4, jstr(arc, "localIp"));
    });
    return subpageOf("Roon ARC", page);
}

// ============================================================================================
// Backups
// ============================================================================================
std::string statusLines(JsonObject *s)
{
    std::vector<std::string> l;
    if (jnum(s, "lastSuccessMs") > 0)
        l.push_back("Last successful backup at " + whenText(jnum(s, "lastSuccessMs")));
    if (jnum(s, "lastFailedMs") > 0)
        l.push_back("Backup failed at " + whenText(jnum(s, "lastFailedMs")) + (jstr(s, "lastFailedError").empty() ? "" : ": " + jstr(s, "lastFailedError")));
    std::string out;
    for (const std::string &x : l)
        out += (out.empty() ? "" : "\n") + x;
    return out;
}

void backupManager(const std::string &location, const std::string &name)
{
    st().call("backupsFind", J{{"location", location}});
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Backup manager");
    adw_dialog_set_content_width(d, 480);
    adw_dialog_set_content_height(d, 520);
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, "Backups found", nullptr);
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(g), esc(name).c_str());
    dynamicRows(g, {"backups"}, [g, location](std::vector<GtkWidget *> &rows) {
        JsonObject *b = st().propObj("backups");
        JsonArray *items = jarr(b, "items");
        if (jstr(b, "itemsFor") != location || !jlen(items)) {
            GtkWidget *r = actionRow(jstr(b, "itemsFor") == location ? "No backups found." : "Looking for backups…");
            rows.push_back(r);
            return;
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            GtkWidget *r = actionRow(jstr(it, "backupName"), whenText(jnum(it, "dateMs")) + " · " + jstr(it, "machineName") +
                                                                 (jstr(it, "description").empty() ? "" : " · " + jstr(it, "description")));
            rows.push_back(r);
        }
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

AdwNavigationPage *backupsPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *sched = group(page, "Scheduled backups");
    dynamicRows(sched, {"backups"}, [sched](std::vector<GtkWidget *> &rows) {
        JsonObject *b = st().propObj("backups");
        JsonArray *list = jarr(b, "schedules");
        adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(sched), jlen(list) ? nullptr : "You do not have any scheduled backups configured.");
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *s = jat(list, i);
            JsonObject *loc = jobj(s, "location");
            const gint64 every = jint(s, "secondsBetweenBackups", 0);
            std::string cadence = every % 86400 == 0 && every > 0 ? (every == 86400 ? "Every day" : "Every " + std::to_string(every / 86400) + " days")
                                  : every > 0 ? "Every " + std::to_string(every / 3600) + " hours" : "";
            std::string sub = cadence + (cadence.empty() ? "" : " at ") + clockText(jint(s, "secondsAfterMidnightLocal", 0)) + " · keeps " + std::to_string(jint(s, "backupsKept", 0)) +
                              (jint(s, "backupsKept", 0) == 1 ? " backup" : " backups");
            const std::string lines = statusLines(jobj(s, "status"));
            if (!lines.empty())
                sub += "\n" + lines;
            GtkWidget *row = actionRow(jstr(loc, "name").empty() ? jstr(loc, "path") : jstr(loc, "name"), sub);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            const std::string soid = jstr(s, "oid"), loid = jstr(loc, "oid"), lname = jstr(loc, "path");
            GtkWidget *find = rowButton("Find backups", [loid, lname] { backupManager(loid, lname); }, {"flat"});
            gtk_widget_set_name(find, ("backups-find-" + soid).c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), find);
            GtkWidget *now = rowButton("Force backup now", [soid] { st().call("backupNowAutomatic", J{{"oid", soid}}); });
            gtk_widget_set_name(now, ("backups-now-" + soid).c_str());
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), now);
            rows.push_back(row);
        }
    });

    GtkWidget *manual = group(page, "Manual backup",
                              "Backup your Roon database immediately. Playback will stop and Roon will be unavailable for a few minutes before the backup starts.");
    GtkWidget *start = actionRow("Start a backup", "");
    gtk_widget_set_name(start, "backups-manual");
    GtkWidget *startBtn = rowButton("Start", [] {
        pickCoreFolder([](const std::string &entry, const std::string &path) {
            confirm("Confirm backup", "Are you sure you want to start a backup into " + path + "? Roon will be unavailable for a few minutes. Any music playing will also stop.", "Start", false,
                    [entry] { st().call("backupNowManual", J{{"entry", entry}}); });
        });
    }, {"suggested-action"});
    gtk_widget_set_name(startBtn, "backups-manual-start");
    adw_action_row_add_suffix(ADW_ACTION_ROW(start), startBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(manual), start);
    st().watch(start, "backups", [start] {
        JsonObject *imm = jobj(st().propObj("backups"), "immediate");
        const std::string lines = statusLines(imm);
        adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(start), 0);
        setSubtitle(start, lines.empty() ? std::string() : lines);
    });
    return subpageOf("Backups", page);
}

// ============================================================================================
// Library
// ============================================================================================
struct Flag {
    const char *member, *title;
};

AdwNavigationPage *importSettingsPage()
{
    st().call("importSettingsLoad");
    GtkWidget *page = adw_preferences_page_new();
    auto section = [&](const char *title, const char *desc, std::initializer_list<Flag> flags) {
        GtkWidget *g = group(page, title, desc);
        for (const Flag &f : flags) {
            const std::string member = f.member;
            GtkWidget *row = switchRow(g, f.title, nullptr, [member] { return jbool(jobj(st().propObj("libraryMaintenance"), "import"), member.c_str()); },
                                       [member](bool on) { st().call("importSettingsSet", J{{"changes", J{{member.c_str(), on}}}}); }, {"libraryMaintenance"});
            gtk_widget_set_name(row, ("import-" + member).c_str());
        }
    };
    section("Genre settings", "Settings relating to how your music files are imported into Roon.",
            {{"UseMetadataGenres", "Use genres from Roon's metadata database"}, {"UseLocalGenres", "Use genres extracted from file tags"}});
    section("Metadata preferences for albums", "Prefer file data over Roon's metadata for these album fields.",
            {{"AlbumPreferLocalTitle", "Title"}, {"AlbumPreferLocalOriginalReleaseDate", "Original release date"}, {"AlbumPreferLocalReleaseDate", "Release date"},
             {"AlbumPreferLocalIsCompilation", "Compilation"}, {"AlbumPreferLocalLabels", "Labels"}, {"AlbumPreferLocalProductCode", "Product code"},
             {"AlbumPreferLocalCatalogNumber", "Catalog number"}, {"AlbumPreferLocalCountry", "Release country"}, {"AlbumPreferLocalPerformedBy", "Performed by"},
             {"AlbumPreferLocalPerformanceGrouping", "Multi-part composition grouping"}});
    section("Metadata preferences for tracks", "Prefer file data over Roon's metadata for these track fields.",
            {{"TrackPreferLocalTitle", "Title"}, {"TrackPreferLocalIsLive", "Live"}, {"TrackPreferLocalLyrics", "Lyrics"}, {"TrackPreferLocalLRC", "Timecode lyrics"},
             {"TrackPreferLocalTrackNumber", "Track number"}, {"TrackPreferLocalMediaNumber", "Media number"}, {"TrackPreferLocalPerformanceLocation", "Recording location"},
             {"TrackPreferLocalPerformanceStartDate", "Recording start date"}, {"TrackPreferLocalPerformanceEndDate", "Recording end date"},
             {"TrackUseReplayGainTags", "Use ReplayGain tags"}, {"TrackPreferReplayGainTags", "Prefer ReplayGain tags"}});
    return subpageOf("Import settings", page);
}

AdwNavigationPage *skippedPage()
{
    st().call("skippedFilesLoad");
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, "Skipped files", "See a list of files that Roon skipped while importing.");
    dynamicRows(g, {"libraryMaintenance"}, [g](std::vector<GtkWidget *> &rows) {
        JsonArray *list = jarr(st().propObj("libraryMaintenance"), "skipped");
        if (!jlen(list)) {
            rows.push_back(actionRow("No skipped files."));
            return;
        }
        for (guint i = 0; i < std::min<guint>(jlen(list), 300); ++i) {
            JsonObject *f = jat(list, i);
            GtkWidget *row = actionRow(jstr(f, "path"), jstr(f, "storage") + (jstr(f, "reason").empty() ? "" : " · " + jstr(f, "reason")));
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 2);
            adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 2);
            rows.push_back(row);
        }
    });
    return subpageOf("Skipped files", page);
}

AdwNavigationPage *libraryPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *maint = group(page, "Library maintenance", "Clean up stale data in your library database.");
    dynamicRows(maint, {"libraryMaintenance"}, [](std::vector<GtkWidget *> &rows) {
        JsonObject *c = jobj(st().propObj("libraryMaintenance"), "counts");
        struct Line {
            const char *key, *one, *many, *desc;
        };
        const Line lines[] = {
            {"deleted", "Clean up 1 deleted file", "Clean up %d deleted files", "These files have been deleted via Roon, from the filesystem, or removed from a streaming service."},
            {"unconfigured", "Clean up 1 file that is not Associated with a storage location", "Clean up %d files that are not Associated with a storage location",
             "These files are unavailable because the storage location that they were Associated with no longer exists."},
            {"disabled", "Clean up 1 file that is Associated with a disabled Storage location", "Clean up %d files that are Associated with disabled Storage locations",
             "These files are unavailable because the storage location or account that they were associated is disabled."},
        };
        int total = 0;
        for (const Line &l : lines) {
            const int n = int(jint(c, l.key, 0));
            total += n;
            if (n <= 0)
                continue;
            char buf[160];
            std::snprintf(buf, sizeof buf, n == 1 ? l.one : l.many, n);
            GtkWidget *row = actionRow(buf, l.desc);
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(row), 0);
            adw_action_row_set_title_lines(ADW_ACTION_ROW(row), 0);
            rows.push_back(row);
        }
        GtkWidget *counts = actionRow("Files in your library", std::to_string(jint(c, "available", 0)) + " available of " + std::to_string(jint(c, "total", 0)));
        rows.insert(rows.begin(), counts);
        GtkWidget *clean = actionRow("Clean up library", total ? "" : "Nothing to clean up.");
        GtkWidget *btn = rowButton("Clean up library", [total] {
            confirm("Clean up library?", "This removes " + std::to_string(total) + (total == 1 ? " file" : " files") + " that Roon can no longer find from your library database.", "Clean up", true,
                    [] { st().call("libraryCleanUp"); });
        }, {"destructive-action"});
        gtk_widget_set_name(btn, "library-cleanup");
        gtk_widget_set_sensitive(btn, total > 0);
        adw_action_row_add_suffix(ADW_ACTION_ROW(clean), btn);
        rows.push_back(clean);
    });

    GtkWidget *tools = group(page, nullptr);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(tools), navRow("Skipped files", "See a list of files that Roon skipped while importing.", [] { pushSubpage(skippedPage()); }));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(tools), navRow("Import settings", "Settings relating to how your music files are imported into Roon.", [] { pushSubpage(importSettingsPage()); }));

    GtkWidget *an = group(page, "Background audio analysis speed",
                          "Music files in your library are analyzed to generate the data that drives volume leveling, crossfade, and waveform displays.");
    const std::vector<Choice> speeds = {{"Off", "Off"}, {"Normal", "Normal"}, {"Fast", "Fast"}, {"Scheduled", "Scheduled"}};
    GtkWidget *speed = comboRow(an, "Background audio analysis speed", nullptr, speeds,
        [] { return jstr(jobj(st().propObj("libraryMaintenance"), "analysis"), "speed"); },
        [](const std::string &v) { st().call("analysisSet", J{{"speed", v}}); }, {"libraryMaintenance"});
    gtk_widget_set_name(speed, "analysis-speed");
    GtkWidget *cores = adw_spin_row_new_with_range(1, 64, 1);
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(cores), "Fast cores");
    adw_action_row_set_subtitle(ADW_ACTION_ROW(cores), "How many cores Fast analysis may use.");
    gtk_widget_set_name(cores, "analysis-cores");
    auto *quiet = new bool(false);
    g_object_set_data_full(G_OBJECT(cores), "quiet", quiet, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(cores, "libraryMaintenance", [cores, quiet] {
        JsonObject *a = jobj(st().propObj("libraryMaintenance"), "analysis");
        gtk_widget_set_visible(cores, jbool(a, "parallelSupported") && jstr(a, "speed") == "Fast");
        *quiet = true;
        adw_spin_row_set_range(ADW_SPIN_ROW(cores), 1, std::max<gint64>(1, jint(a, "parallelMax", 1)));
        adw_spin_row_set_value(ADW_SPIN_ROW(cores), double(jint(a, "parallel", 1)));
        *quiet = false;
    });
    on(cores, "notify::value", [cores, quiet] {
        if (!*quiet)
            st().call("analysisSet", J{{"speed", "Fast"}, {"parallel", int(adw_spin_row_get_value(ADW_SPIN_ROW(cores)))}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(an), cores);
    GtkWidget *od = comboRow(an, "On-demand audio analysis speed", "When a music file that hasn't yet been analyzed is played, analysis is performed on-demand.", speeds,
        [] { return jstr(jobj(st().propObj("libraryMaintenance"), "analysis"), "onDemand"); },
        [](const std::string &v) { st().call("analysisSet", J{{"onDemand", v}}); }, {"libraryMaintenance"});
    gtk_widget_set_name(od, "analysis-ondemand");
    st().watch(an, "libraryMaintenance", [od, an] {
        JsonObject *a = jobj(st().propObj("libraryMaintenance"), "analysis");
        gtk_widget_set_visible(od, jbool(a, "onDemandSupported"));
        gtk_widget_set_visible(an, jbool(a, "supported", true));
    });

    GtkWidget *bg = group(page, "Background Work", "Schedule library metadata updates and system maintenance");
    GtkWidget *unsched = switchRow(bg, "Disable schedule (run continuously)", "Analysis can happen at any time, including during playback.",
        [] { return jbool(jobj(st().propObj("libraryMaintenance"), "analysis"), "scheduleDisabled"); },
        [](bool on) { st().call("analysisSet", J{{"scheduleDisabled", on}}); }, {"libraryMaintenance"});
    gtk_widget_set_name(unsched, "bg-unscheduled");
    auto timeRow = [&](const char *title, const char *member, const char *name) {
        GtkWidget *row = adw_entry_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), title);
        adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(row), TRUE);
        gtk_widget_set_name(row, name);
        const std::string m = member;
        auto *q = new bool(false);
        g_object_set_data_full(G_OBJECT(row), "quiet", q, +[](gpointer p) { delete static_cast<bool *>(p); });
        st().watch(row, "libraryMaintenance", [row, m, q] {
            JsonObject *a = jobj(st().propObj("libraryMaintenance"), "analysis");
            *q = true;
            gtk_editable_set_text(GTK_EDITABLE(row), clockText(jint(a, m.c_str(), 0)).c_str());
            gtk_widget_set_sensitive(row, !jbool(a, "scheduleDisabled"));
            *q = false;
        });
        on(row, "apply", [row, m, q] {
            bool ok = false;
            const gint64 s = parseClock(gtk_editable_get_text(GTK_EDITABLE(row)), &ok);
            if (!ok) {
                app().toast("Use a time like 02:30.");
                return;
            }
            if (!*q)
                st().call("analysisSet", J{{m.c_str(), s}});
        });
        adw_preferences_group_add(ADW_PREFERENCES_GROUP(bg), row);
    };
    timeRow("Start time", "scheduleStart", "bg-start");
    timeRow("End time", "scheduleEnd", "bg-end");
    GtkWidget *hint = actionRow("The window must be at least 4 hours long");
    gtk_widget_add_css_class(hint, "dim-label");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(bg), hint);
    return subpageOf("Library", page);
}

// ============================================================================================
// Services (read-only)
// ============================================================================================
AdwNavigationPage *servicesPage()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, "Connected to your server",
                         "What each service says about its login. Signing in or out happens in Roon itself: Loom has no login forms.");
    dynamicRows(g, {"serviceLogins"}, [](std::vector<GtkWidget *> &rows) {
        JsonArray *list = st().propArr("serviceLogins");
        if (!jlen(list)) {
            rows.push_back(actionRow("Nothing reported yet."));
            return;
        }
        for (guint i = 0; i < jlen(list); ++i) {
            JsonObject *s = jat(list, i);
            const std::string status = jstr(s, "status");
            std::string text = jstr(s, "statusText");
            if (text.empty())
                text = status == "NotSupported" ? "Not supported" : status == "Disabled" ? "Disabled" : status == "NoAccountConfigured" ? "Not configured" : status;
            std::string sub = text;
            if (jbool(s, "signedIn") && !jstr(s, "username").empty())
                sub += " · " + jstr(s, "username");
            GtkWidget *row = actionRow(jstr(s, "name"), sub);
            gtk_widget_set_name(row, ("service-" + jstr(s, "id")).c_str());
            GtkWidget *dot = gtk_image_new_from_icon_name(jbool(s, "signedIn") ? "object-select-symbolic" : "window-close-symbolic");
            gtk_widget_add_css_class(dot, jbool(s, "signedIn") ? "success" : "dim-label");
            adw_action_row_add_suffix(ADW_ACTION_ROW(row), dot);
            rows.push_back(row);
        }
    });
    return subpageOf("Services", page);
}

} // namespace

// The Roon Server card and the rows that open its subpages.
void serverGroups(GtkWidget *page)
{
    GtkWidget *g = group(page, "Roon Server");
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Server name");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(name), TRUE);
    gtk_widget_set_name(name, "server-name");
    auto *quiet = new bool(false);
    g_object_set_data_full(G_OBJECT(name), "quiet", quiet, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(name, "serverSettings", [name, quiet] {
        JsonObject *ss = st().propObj("serverSettings");
        gtk_widget_set_visible(name, ss != nullptr);
        *quiet = true;
        if (!gtk_widget_has_focus(name))
            gtk_editable_set_text(GTK_EDITABLE(name), jstr(jobj(ss, "setup"), "name").empty() ? jstr(jobj(ss, "server"), "name").c_str() : jstr(jobj(ss, "setup"), "name").c_str());
        *quiet = false;
    });
    on(name, "apply", [name, quiet] {
        const std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        if (!*quiet && !n.empty())
            st().call("coreSetMachineName", J{{"name", n}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), name);
    GtkWidget *signedIn = actionRow("Signed in as", "");
    gtk_widget_set_name(signedIn, "server-account");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), signedIn);
    GtkWidget *account = actionRow("Account", "");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), account);
    GtkWidget *hw = actionRow("Server", "");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), hw);
    st().watch(g, "serverSettings", [signedIn, account, hw] {
        JsonObject *ss = st().propObj("serverSettings");
        JsonObject *acc = jobj(ss, "account"), *srv = jobj(ss, "server");
        gtk_widget_set_visible(signedIn, ss != nullptr);
        gtk_widget_set_visible(account, ss != nullptr);
        gtk_widget_set_visible(hw, ss != nullptr);
        std::string who = jstr(acc, "firstName");
        if (!jstr(acc, "lastName").empty())
            who += (who.empty() ? "" : " ") + jstr(acc, "lastName");
        if (!jstr(acc, "email").empty())
            who += (who.empty() ? "" : " · ") + jstr(acc, "email");
        setSubtitle(signedIn, jstr(acc, "status") == "LoggedIn" ? who : "No account is signed in.");
        const std::string status = jstr(acc, "status");
        setSubtitle(account, (status == "LoggedIn" ? "Signed in" : status == "NoAccountConfigured" ? "Not configured" : status) + (jstr(acc, "country").empty() ? "" : " · " + jstr(acc, "country")));
        std::string h;
        for (const std::string &p : {jstr(srv, "hardwareVendor"), jstr(srv, "hardwareModel"), jstr(srv, "platform"), jstr(srv, "roonOsVersion")})
            if (!p.empty())
                h += (h.empty() ? "" : " · ") + p;
        setSubtitle(hw, h);
    });

    // Software version, the update status with its actions, and the change log (Broker.Updates).
    GtkWidget *version = actionRow("Software version", "");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), version);
    GtkWidget *update = actionRow("Updates", "");
    GtkWidget *spinner = adw_spinner_new();
    gtk_widget_set_valign(spinner, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(spinner, 20, 20);
    GtkWidget *bar = gtk_progress_bar_new();
    gtk_widget_set_valign(bar, GTK_ALIGN_CENTER);
    gtk_widget_set_size_request(bar, 96, -1);
    GtkWidget *check = rowButton("Check for updates", [] { st().call("updatesCheck"); });
    gtk_widget_set_name(check, "updates-check");
    GtkWidget *install = rowButton("Click here to install", [] { st().call("updatesInstall"); }, {"suggested-action"});
    gtk_widget_set_name(install, "updates-install");
    GtkWidget *relaunch = rowButton("Click here to relaunch", [] { st().call("updatesRelaunch"); }, {"suggested-action"});
    gtk_widget_set_name(relaunch, "updates-relaunch");
    for (GtkWidget *w : {spinner, bar, check, install, relaunch}) {
        adw_action_row_add_suffix(ADW_ACTION_ROW(update), w);
        gtk_widget_set_visible(w, FALSE);
    }
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), update);
    GtkWidget *log = adw_expander_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(log), "Read change log");
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(log), FALSE);
    gtk_widget_set_name(log, "updates-log");
    GtkWidget *logText = gtk_label_new("");
    gtk_label_set_wrap(GTK_LABEL(logText), TRUE);
    gtk_label_set_xalign(GTK_LABEL(logText), 0);
    gtk_label_set_selectable(GTK_LABEL(logText), TRUE);
    gtk_widget_set_margin_top(logText, 12);
    gtk_widget_set_margin_bottom(logText, 12);
    gtk_widget_set_margin_start(logText, 12);
    gtk_widget_set_margin_end(logText, 12);
    gtk_widget_set_visible(log, FALSE);
    adw_expander_row_add_row(ADW_EXPANDER_ROW(log), logText);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), log);
    on(log, "notify::expanded", [log] {
        JsonObject *u = st().propObj("updates");
        if (adw_expander_row_get_expanded(ADW_EXPANDER_ROW(log)) && jstr(u, "changeLog").empty())
            st().call("updatesChangeLog");
    });
    st().watchMany(g, {"updates", "coreVersion"}, [version, update, spinner, bar, check, install, relaunch, log, logText] {
        JsonObject *u = st().propObj("updates");
        const std::string status = jstr(u, "status");
        const bool usable = u && jbool(u, "supported") && !jbool(u, "disabled");
        std::string cur = jstr(u, "current");
        if (cur.empty())
            cur = st().propStr("coreVersion");
        if (jbool(u, "wasJustUpdated"))
            cur += (cur.empty() ? "" : " · ") + std::string("Just updated");
        gtk_widget_set_visible(version, !cur.empty());
        setSubtitle(version, cur);
        gtk_widget_set_visible(update, usable && status != "indeterminate" && !status.empty());
        gtk_widget_remove_css_class(update, "error");
        std::string text;
        bool busy = false;
        const double pct = jnum(u, "progress", -1);
        if (status == "upToDate")
            text = "You have the latest version installed.";
        else if (status == "checking")
            text = "Checking for an update", busy = true;
        else if (status == "available") {
            text = "An update is ready to be downloaded.";
            if (!jstr(u, "available").empty())
                text += " " + jstr(u, "available");
        } else if (status == "downloading" || status == "languageDownloading")
            text = "Downloading", busy = true;
        else if (status == "installing" || status == "languageInstalling")
            text = "Installing", busy = true;
        else if (status == "pending")
            text = "An update is awaiting relaunch.";
        else if (status == "error" || status == "languageError") {
            text = "There was an error checking for an update.";
            gtk_widget_add_css_class(update, "error");
        }
        if (busy && pct >= 0)
            text += " · " + std::to_string(int(std::lround(pct))) + "%";
        setSubtitle(update, text);
        const bool downloading = status == "downloading" || status == "languageDownloading";
        gtk_widget_set_visible(spinner, busy && !(downloading && pct >= 0));
        gtk_widget_set_visible(bar, downloading && pct >= 0);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), std::clamp(pct, 0.0, 100.0) / 100.0);
        gtk_widget_set_visible(install, status == "available");
        gtk_widget_set_visible(relaunch, status == "pending");
        gtk_widget_set_visible(check, status == "upToDate" || status == "error" || status == "languageError" || status == "indeterminate");
        const bool hasLog = usable && jbool(u, "hasChangeLog");
        gtk_widget_set_visible(log, hasLog);
        const std::string cl = jstr(u, "changeLog");
        gtk_label_set_text(GTK_LABEL(logText), cl.empty() ? "Loading…" : cl.c_str());
    });

    GtkWidget *more = group(page, nullptr);
    GtkWidget *setupRow = navRow("Setup", "Server name, Squeezebox, Linn streaming, HQPlayer", [] { pushSubpage(setupPage()); });
    gtk_widget_set_name(setupRow, "settings-first-focus");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(more), setupRow);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(more), navRow("Roon ARC", "Status of remote access", [] { pushSubpage(arcPage()); }));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(more), navRow("Backups", "Scheduled backups and Backup now", [] { pushSubpage(backupsPage()); }));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(more), navRow("Library", "Maintenance, skipped files, analysis, import settings", [] { pushSubpage(libraryPage()); }));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(more), navRow("Services", "Login state of your streaming and scrobbling services", [] { pushSubpage(servicesPage()); }));
}

AdwNavigationPage *serverSubpage(const std::string &name)
{
    if (name == "setup")
        return setupPage();
    if (name == "arc")
        return arcPage();
    if (name == "backups")
        return backupsPage();
    if (name == "library")
        return libraryPage();
    if (name == "services")
        return servicesPage();
    if (name == "skipped")
        return skippedPage();
    if (name == "import")
        return importSettingsPage();
    return nullptr;
}

} // namespace sui
} // namespace loom::gtk
