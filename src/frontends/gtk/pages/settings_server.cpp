// Settings tabs that follow the Core: Setup, Roon ARC, Services, and the Roon Server card of About. They read the
// serverSettings, updates and serviceLogins props that `coreLoad` brings in and write with the Core's own calls
// (docs/ipc-protocol.md "Core settings", "Settings that need the Core"). Backups and Library live in their own files.
// Nothing here logs in or out: the daemon has no such call.
#include "settings.h"
#include "../spacing.h"
#include "../weblinks.h"
#include "../wizards.h"

#include <adwaita.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace loom::gtk {
namespace sui {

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

AdwNavigationPage *subpageOf(const char *title, GtkWidget *page)
{
    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    return adw_navigation_page_new(tv, title);
}

GtkWidget *linkRow(const std::string &text, const std::string &url)
{
    GtkWidget *row = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
    GtkWidget *b = webButton(text, url);
    setMargins(b, sp::s, sp::m, sp::s, sp::m);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), b);
    return row;
}

namespace {

// A read-only line with Roon's copy button.
GtkWidget *copyRow(const std::string &title, std::function<std::string()> value, std::initializer_list<const char *> props)
{
    GtkWidget *row = actionRow(title, "");
    gtk_widget_add_css_class(row, "property");
    GtkWidget *copy = iconButton("edit-copy-symbolic", "Copy", {"flat", "circular"});
    gtk_widget_set_valign(copy, GTK_ALIGN_CENTER);
    onClick(copy, [value] { copyText(value()); });
    adw_action_row_add_suffix(ADW_ACTION_ROW(row), copy);
    st().watchMany(row, props, [row, value] {
        const std::string v = value();
        setSubtitle(row, v.empty() ? "Unknown" : v);
    });
    return row;
}

// ============================================================================================
// Setup
// ============================================================================================
JsonObject *setupObj() { return jobj(st().propObj("serverSettings"), "setup"); }

// dialog_configure_roonos: the Roon OS devices on this network (a SOOD scan of 10 s).
void findRoonOs()
{
    st().call("roonOsScan");
    AdwDialog *d = adw_dialog_new();
    adw_dialog_set_title(d, "Roon OS Devices");
    adw_dialog_set_content_width(d, 460);
    adw_dialog_set_content_height(d, 420);
    GtkWidget *tv = adw_toolbar_view_new();
    GtkWidget *hdr = adw_header_bar_new();
    adw_header_bar_set_show_end_title_buttons(ADW_HEADER_BAR(hdr), FALSE);
    GtkWidget *done = gtk_button_new_with_label("Done");
    gtk_widget_add_css_class(done, "suggested-action");
    onClick(done, [d] { adw_dialog_close(d); });
    adw_header_bar_pack_end(ADW_HEADER_BAR(hdr), done);
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hdr);
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g = group(page, nullptr);
    dynamicRows(g, {"roonOs"}, [](std::vector<GtkWidget *> &rows) {
        JsonObject *ro = st().propObj("roonOs");
        JsonArray *items = jarr(ro, "items");
        if (!jlen(items)) {
            GtkWidget *r = actionRow(jbool(ro, "searching") ? "Searching for Roon OS Server..." : "No Roon OS devices found",
                                     "Make sure your Nucleus or Roon OS Server is turned on and connected to your network.");
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(r), 0);
            if (jbool(ro, "searching")) {
                GtkWidget *sp = adw_spinner_new();
                adw_action_row_add_prefix(ADW_ACTION_ROW(r), sp);
            }
            rows.push_back(r);
            return;
        }
        for (guint i = 0; i < jlen(items); ++i) {
            JsonObject *it = jat(items, i);
            std::string title = jstr(it, "model").empty() ? jstr(it, "vendor") : jstr(it, "vendor") + " " + jstr(it, "model");
            GtkWidget *r = actionRow(title.empty() ? jstr(it, "ip") : title,
                                     jstr(it, "ip") + "\nVersion: " + jstr(it, "version") + "\nSerial: " + jstr(it, "serial"));
            adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(r), 0);
            const std::string url = jstr(it, "url");
            if (!url.empty()) {
                adw_action_row_add_suffix(ADW_ACTION_ROW(r), gtk_image_new_from_icon_name("adw-external-link-symbolic"));
                gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(r), TRUE);
                on(r, "activated", [url] { app().openUri(url); });
            }
            rows.push_back(r);
        }
    });
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), page);
    adw_dialog_set_child(d, tv);
    presentOver(d);
}

GtkWidget *setupPrefs()
{
    GtkWidget *page = adw_preferences_page_new();
    GtkWidget *g1 = group(page, "Roon Server");
    GtkWidget *name = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(name), "Roon Server name");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(name), TRUE);
    gtk_widget_set_name(name, "setup-name");
    auto *quiet = new bool(false);
    g_object_set_data_full(G_OBJECT(name), "quiet", quiet, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(name, "serverSettings", [name, quiet] {
        *quiet = true;
        if (!gtk_widget_has_focus(name))
            gtk_editable_set_text(GTK_EDITABLE(name), jstr(setupObj(), "name").c_str());
        *quiet = false;
    });
    on(name, "apply", [name, quiet] {
        std::string n = gtk_editable_get_text(GTK_EDITABLE(name));
        const size_t a = n.find_first_not_of(" \t"), b = n.find_last_not_of(" \t");
        n = a == std::string::npos ? std::string() : n.substr(a, b - a + 1);   // trimmed; empty goes back to the default name
        if (!*quiet)
            st().call("coreSetMachineName", J{{"name", n}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), name);

    auto remotesRow = std::make_shared<GtkWidget *>(nullptr);
    auto reverting = std::make_shared<bool>(false);
    GtkWidget *remotes = switchRow(g1, "Accept connections from remotes", "Turn this off and remotes like Loom can no longer reach this server.",
        [] { return jbool(jobj(setupObj(), "remotes"), "enabled"); },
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
                    adw_switch_row_set_active(ADW_SWITCH_ROW(**row), jbool(jobj(setupObj(), "remotes"), "enabled"));
                    **flag = false;
                }
            }), nullptr);
            presentOver(d);
        }, {"serverSettings"});
    *remotesRow = remotes;
    gtk_widget_set_name(remotes, "setup-remotes");
    st().watch(remotes, "serverSettings", [remotes] { gtk_widget_set_visible(remotes, jbool(jobj(setupObj(), "remotes"), "supported", true)); });

    GtkWidget *ros = actionRow("Roon OS", "Find Nucleus and other Roon OS devices on your network.");
    GtkWidget *rosBtn = rowButton("Find Roon OS", [] { findRoonOs(); });
    gtk_widget_set_name(rosBtn, "setup-find-roonos");
    adw_action_row_add_suffix(ADW_ACTION_ROW(ros), rosBtn);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g1), ros);

    clientGroup(page);

    GtkWidget *g2 = group(page, "Squeezebox");
    GtkWidget *squeeze = switchRow(g2, "Enable Squeezebox support", nullptr, [] { return jbool(jobj(setupObj(), "squeezebox"), "enabled"); },
                                   [](bool on) { st().call("coreSetEnableSqueezebox", J{{"on", on}}); }, {"serverSettings"});
    gtk_widget_set_name(squeeze, "setup-squeezebox");
    st().watch(g2, "serverSettings", [g2] { gtk_widget_set_visible(g2, jbool(jobj(setupObj(), "squeezebox"), "supported", true)); });

    GtkWidget *g4 = group(page, "HQPlayer", "HQPlayer is an upsampling multichannel audio player for Windows, Linux, and macOS");
    GtkWidget *host = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(host), "Add HQPlayer");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(host), TRUE);
    gtk_widget_set_tooltip_text(host, "Type the IP address of the device running HQPlayer below.");
    gtk_widget_set_name(host, "setup-hqplayer");
    on(host, "apply", [host] {
        const std::string h = gtk_editable_get_text(GTK_EDITABLE(host));
        if (!h.empty()) {
            st().call("coreAddHqPlayer", J{{"host", h}});
            gtk_editable_set_text(GTK_EDITABLE(host), "");
        }
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g4), host);
    st().watch(g4, "serverSettings", [g4] { gtk_widget_set_visible(g4, jbool(jobj(setupObj(), "hqplayer"), "supported", true)); });

    GtkWidget *g3 = group(page, "Linn streaming");
    GtkWidget *subnetRow = adw_combo_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(subnetRow), "Subnet for Linn streaming");
    gtk_widget_set_name(subnetRow, "setup-subnet");
    auto *subnets = new std::vector<std::string>;
    auto *updating = new bool(false);
    g_object_set_data_full(G_OBJECT(subnetRow), "subnets", subnets, +[](gpointer p) { delete static_cast<std::vector<std::string> *>(p); });
    g_object_set_data_full(G_OBJECT(subnetRow), "updating", updating, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(subnetRow, "serverSettings", [subnetRow, subnets, updating] {
        JsonObject *sc = jobj(setupObj(), "songcast");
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
    return page;
}

// ============================================================================================
// Roon ARC
// ============================================================================================
JsonObject *arcObj() { return jobj(st().propObj("serverSettings"), "arc"); }

std::string arcDetail(JsonObject *arc)
{
    const std::string s = jstr(arc, "status");
    if (s == "Ready")
        return "Your Roon Server was automatically configured and has been confirmed to be securely accessible by Roon ARC.";
    if (s == "ManualPortInUse")
        return "Port " + std::to_string(jint(arc, "port", 0)) + " is already in use. Either change the listening port or close any applications which may be using this port.";
    if (s == "NoInternet")
        return "Unable to test Roon ARC access. Check your Internet connection";
    return "Roon ARC was unable to securely access your Roon Server";
}

GtkWidget *arcPrefs()
{
    GtkWidget *page = adw_preferences_page_new();
    group(page, "Roon ARC", "Roon ARC reaches your Roon Server from outside your home.");

    // status block: dot, "Testing..." / "Ready" / "Not ready", Roon's sub-line, the details when not ready
    GtkWidget *g2 = group(page, nullptr);
    GtkWidget *status = adw_expander_row_new();
    gtk_widget_set_name(status, "arc-status");
    GtkWidget *dot = gtk_image_new_from_icon_name("media-record-symbolic");
    adw_expander_row_add_prefix(ADW_EXPANDER_ROW(status), dot);
    GtkWidget *detail = actionRow("", "");
    adw_action_row_set_title_lines(ADW_ACTION_ROW(detail), 0);
    adw_expander_row_add_row(ADW_EXPANDER_ROW(status), detail);
    GtkWidget *upnp = actionRow("Please ensure UPnP is enabled on all routers so Roon can automatically configure your network for ARC", "");
    adw_action_row_set_title_lines(ADW_ACTION_ROW(upnp), 0);
    adw_expander_row_add_row(ADW_EXPANDER_ROW(status), upnp);
    GtkWidget *diag = copyRow("Diagnostics data for Roon Support", [] { return jstr(arcObj(), "reason"); }, {"serverSettings"});
    gtk_widget_set_name(diag, "arc-diagnostics");
    adw_expander_row_add_row(ADW_EXPANDER_ROW(status), diag);
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), status);
    GtkWidget *test = adw_button_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(test), "Perform Connectivity Test");
    adw_button_row_set_start_icon_name(ADW_BUTTON_ROW(test), "view-refresh-symbolic");
    gtk_widget_set_name(test, "arc-test");
    on(test, "activated", [] { st().call("arcTestConnectivity"); });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), test);

    GtkWidget *tail = actionRow("Tailscale remote access", "");
    adw_action_row_set_subtitle_lines(ADW_ACTION_ROW(tail), 0);
    gtk_widget_set_name(tail, "arc-tailscale");
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g2), tail);

    st().watch(page, "serverSettings", [status, dot, detail, upnp, tail, diag, test] {
        JsonObject *arc = arcObj();
        const bool testing = jbool(arc, "testing"), ready = !testing && (jbool(arc, "ready") || jstr(arc, "status") == "Ready");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(status), testing ? "Testing..." : ready ? "Ready" : "Not ready");
        adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(status), testing ? "Checking accessibility of Roon Server"
                                                               : ready  ? "Roon ARC can securely access your Roon Server"
                                                                        : "Roon ARC will not be able to access your Roon Server");
        for (const char *c : {"success", "warning", "error"})
            gtk_widget_remove_css_class(dot, c);
        gtk_widget_add_css_class(dot, testing ? "warning" : ready ? "success" : "error");
        adw_expander_row_set_enable_expansion(ADW_EXPANDER_ROW(status), !ready && !testing);
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(detail), arcDetail(arc).c_str());
        gtk_widget_set_visible(upnp, !ready);
        gtk_widget_set_visible(diag, !jstr(arc, "reason").empty());
        gtk_widget_set_sensitive(test, !testing);
        const std::string ts = jstr(arc, "tailscale");
        gtk_widget_set_visible(tail, !ts.empty() && ts != "Unknown");
        setSubtitle(tail, jstr(arc, "tailscaleText"));
    });

    // Listening port, Reset and the advanced server information
    GtkWidget *g3 = group(page, "Listening port",
                          "Set the local port your Roon Server will listen on. This port is used for a secure connection between Roon ARC and your Roon Server.");
    GtkWidget *ip = copyRow("Roon Server IP", [] { return jstr(arcObj(), "localIp").empty() ? jstr(jobj(st().propObj("serverSettings"), "server"), "ipAddress") : jstr(arcObj(), "localIp"); },
                            {"serverSettings"});
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), ip);
    GtkWidget *port = adw_entry_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(port), "Port");
    adw_entry_row_set_show_apply_button(ADW_ENTRY_ROW(port), TRUE);
    adw_entry_row_set_input_purpose(ADW_ENTRY_ROW(port), GTK_INPUT_PURPOSE_DIGITS);
    gtk_widget_set_name(port, "arc-port");
    GtkWidget *reset = gtk_button_new_with_label("Reset");
    addClasses(reset, {"flat"});
    gtk_widget_set_valign(reset, GTK_ALIGN_CENTER);
    gtk_widget_set_name(reset, "arc-port-reset");
    onClick(reset, [] { st().call("arcSetPort", J{{"port", Jv(json_node_new(JSON_NODE_NULL))}}); });
    adw_entry_row_add_suffix(ADW_ENTRY_ROW(port), reset);
    auto *pq = new bool(false);
    g_object_set_data_full(G_OBJECT(port), "quiet", pq, +[](gpointer p) { delete static_cast<bool *>(p); });
    st().watch(port, "serverSettings", [port, pq, reset] {
        JsonObject *arc = arcObj();
        *pq = true;
        if (!gtk_widget_has_focus(port))
            gtk_editable_set_text(GTK_EDITABLE(port), jmember(arc, "port") ? std::to_string(jint(arc, "port", 0)).c_str() : "");
        *pq = false;
        if (jstr(arc, "status") == "ManualPortInUse")
            gtk_widget_add_css_class(port, "error");
        else
            gtk_widget_remove_css_class(port, "error");
        gtk_widget_set_visible(reset, jmember(arc, "port") != nullptr);
    });
    on(port, "apply", [port, pq] {
        if (*pq)
            return;
        const std::string t = gtk_editable_get_text(GTK_EDITABLE(port));
        if (t.empty()) {
            st().call("arcSetPort", J{{"port", Jv(json_node_new(JSON_NODE_NULL))}});
            return;
        }
        const int v = std::atoi(t.c_str());
        if (v != 0 && (v < 1024 || v > 65535)) {
            app().toast("Use a port from 1024 to 65535.");
            return;
        }
        st().call("arcSetPort", J{{"port", v}});
    });
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), port);

    GtkWidget *adv = adw_expander_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(adv), "Show Advanced");
    gtk_widget_set_name(adv, "arc-advanced");
    on(adv, "notify::expanded", [adv] {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(adv), adw_expander_row_get_expanded(ADW_EXPANDER_ROW(adv)) ? "Hide Advanced" : "Show Advanced");
    });
    adw_expander_row_add_row(ADW_EXPANDER_ROW(adv), actionRow("Roon Server information"));
    adw_expander_row_add_row(ADW_EXPANDER_ROW(adv), copyRow("Hostname", [] {
        JsonObject *srv = jobj(st().propObj("serverSettings"), "server");
        return jstr(srv, "coreName").empty() ? jstr(srv, "name") : jstr(srv, "coreName");
    }, {"serverSettings"}));
    adw_expander_row_add_row(ADW_EXPANDER_ROW(adv), copyRow("MAC Address", [] { return jstr(arcObj(), "mac"); }, {"serverSettings"}));
    adw_expander_row_add_row(ADW_EXPANDER_ROW(adv), copyRow("IPv6 Address", [] { return jstr(arcObj(), "externalIpv6"); }, {"serverSettings"}));
    adw_expander_row_add_row(ADW_EXPANDER_ROW(adv), copyRow("IPv4 Address", [] { return jstr(arcObj(), "externalIp"); }, {"serverSettings"}));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g3), adv);
    return page;
}

// ============================================================================================
// Services (the account dialog's rows: quality, sync, scrobbling, enable, retry, log out; signin.cpp signs in)
// ============================================================================================
std::string syncText(JsonObject *ls)
{
    if (jbool(ls, "syncing"))
        return "Syncing library now";
    if (!jstr(ls, "text").empty())
        return jstr(ls, "text");
    return jnum(ls, "lastSyncMs") > 0 ? whenText(jnum(ls, "lastSyncMs")) : "";
}

GtkWidget *servicesPrefs()
{
    GtkWidget *page = adw_preferences_page_new();
    // "Connected to your server" and "Connected to your profile" (the profile's name as the header)
    GtkWidget *server = group(page, "Connected to your server");
    GtkWidget *profile = group(page, "Connected to your profile");
    auto fill = [](GtkWidget *g, const char *which) {
        const std::string w = which;
        dynamicRows(g, {"serviceLogins", "profiles", "profileId"}, [g, w](std::vector<GtkWidget *> &rows) {
            JsonArray *list = st().propArr("serviceLogins");
            int n = 0;
            for (guint i = 0; i < jlen(list); ++i) {
                JsonObject *s = jat(list, i);
                const std::string id = jstr(s, "id");
                const std::string to = jstr(s, "connectedTo").empty() ? (id == "lastfm" || id == "listenbrainz" ? "profile" : "server") : jstr(s, "connectedTo");
                if (to != w)
                    continue;
                ++n;
                if (w == "profile" && !jstr(s, "profileName").empty())
                    adw_preferences_group_set_title(ADW_PREFERENCES_GROUP(g), ("Connected to " + jstr(s, "profileName")).c_str());
                const std::string status = jstr(s, "status");
                std::string text = jstr(s, "statusText");
                if (text.empty())
                    text = status == "NotSupported" ? "Not supported" : status == "Disabled" ? "Disabled" : status == "NoAccountConfigured" ? "Not configured" : status;
                if (jbool(s, "signedIn") && !jstr(s, "username").empty())
                    text += " · " + jstr(s, "username");
                if (!jstr(s, "upgradeText").empty())
                    text += "\n" + jstr(s, "upgradeText");
                if (!jstr(s, "signInNote").empty())
                    text += "\n" + jstr(s, "signInNote");
                GtkWidget *row = adw_expander_row_new();
                adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(row), FALSE);
                adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), jstr(s, "name").c_str());
                adw_expander_row_set_subtitle(ADW_EXPANDER_ROW(row), text.c_str());   // no markup: see above
                gtk_widget_set_name(row, ("service-" + id).c_str());
                GtkWidget *dot = gtk_image_new_from_icon_name(jbool(s, "signedIn") ? "object-select-symbolic" : "window-close-symbolic");
                gtk_widget_add_css_class(dot, jbool(s, "signedIn") ? "success" : "dim-label");
                adw_expander_row_add_suffix(ADW_EXPANDER_ROW(row), dot);
                int inner = 0;
                if (jbool(s, "canSignIn")) {
                    GtkWidget *b = rowButton("Log in", [id] { openServiceSignIn(id); }, {});
                    gtk_widget_set_name(b, ("service-login-" + id).c_str());
                    adw_expander_row_add_suffix(ADW_EXPANDER_ROW(row), b);
                }
                // Streaming quality (signed in only)
                JsonObject *q = jobj(s, "streamingQuality");
                if (jbool(s, "signedIn") && q) {
                    JsonArray *opts = jarr(q, "options");
                    if (!jlen(opts)) {
                        adw_expander_row_add_row(ADW_EXPANDER_ROW(row), actionRow("Streaming quality", jstr(q, "emptyText").empty() ? "No stream formats available" : jstr(q, "emptyText")));
                    } else {
                        GtkWidget *combo = adw_combo_row_new();
                        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(combo), "Streaming quality");
                        GtkStringList *sl = gtk_string_list_new(nullptr);
                        auto values = std::make_shared<std::vector<std::string>>();
                        guint sel = GTK_INVALID_LIST_POSITION;
                        for (guint k = 0; k < jlen(opts); ++k) {
                            gtk_string_list_append(sl, jstr(jat(opts, k), "label").c_str());
                            values->push_back(jstr(jat(opts, k), "value"));
                            if (values->back() == jstr(q, "value"))
                                sel = k;
                        }
                        adw_combo_row_set_model(ADW_COMBO_ROW(combo), G_LIST_MODEL(sl));
                        g_object_unref(sl);
                        adw_combo_row_set_selected(ADW_COMBO_ROW(combo), sel);
                        gtk_widget_set_name(combo, ("service-quality-" + id).c_str());
                        on(combo, "notify::selected", [combo, values, id, cur = jstr(q, "value")] {
                            const guint k = adw_combo_row_get_selected(ADW_COMBO_ROW(combo));
                            if (k < values->size() && (*values)[k] != cur)
                                st().call("serviceSetStreamQuality", J{{"id", id}, {"value", (*values)[k]}});
                        });
                        adw_expander_row_add_row(ADW_EXPANDER_ROW(row), combo);
                    }
                    ++inner;
                }
                // Last library sync and "Sync library now"
                JsonObject *ls = jobj(s, "librarySync");
                if (jbool(s, "signedIn") && jbool(ls, "supported")) {
                    GtkWidget *sync = actionRow("Last library sync", syncText(ls));
                    GtkWidget *b = rowButton("Sync library now", [id] { st().call("serviceSyncLibrary", J{{"id", id}}); }, {"flat"});
                    gtk_widget_set_name(b, ("service-sync-" + id).c_str());
                    gtk_widget_set_sensitive(b, !jbool(ls, "syncing"));
                    adw_action_row_add_suffix(ADW_ACTION_ROW(sync), b);
                    adw_expander_row_add_row(ADW_EXPANDER_ROW(row), sync);
                    ++inner;
                }
                // Last.fm / ListenBrainz: Scrobble tracks from Live Radio
                if ((id == "lastfm" || id == "listenbrainz") && jhas(s, "scrobbleRadio")) {
                    GtkWidget *sw = adw_switch_row_new();
                    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw), "Scrobble tracks from Live Radio");
                    adw_switch_row_set_active(ADW_SWITCH_ROW(sw), jbool(s, "scrobbleRadio"));
                    gtk_widget_set_name(sw, ("service-scrobble-" + id).c_str());
                    on(sw, "notify::active", [sw, id] {
                        st().call("profileScrobbleRadio", J{{"service", id}, {"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(sw)))}});
                    });
                    adw_expander_row_add_row(ADW_EXPANDER_ROW(row), sw);
                    ++inner;
                }
                if (jbool(s, "canDisable")) {
                    GtkWidget *sw = adw_switch_row_new();
                    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(sw), ("Enable " + jstr(s, "name")).c_str());
                    adw_switch_row_set_active(ADW_SWITCH_ROW(sw), status != "Disabled");
                    gtk_widget_set_name(sw, ("service-enable-" + id).c_str());
                    on(sw, "notify::active", [sw, id] { st().call("serviceEnable", J{{"id", id}, {"on", bool(adw_switch_row_get_active(ADW_SWITCH_ROW(sw)))}}); });
                    adw_expander_row_add_row(ADW_EXPANDER_ROW(row), sw);
                    ++inner;
                }
                if (jbool(s, "canSignOut")) {
                    const bool onProfile = to == "profile";
                    GtkWidget *acct = actionRow("Account", jstr(s, "username"));
                    if (jbool(s, "canRetry"))
                        adw_action_row_add_suffix(ADW_ACTION_ROW(acct), rowButton("Retry", [id] { st().call("serviceRetry", J{{"id", id}}); }, {"flat"}));
                    GtkWidget *out = rowButton(onProfile ? "Disconnect" : "Log out", [id, onProfile, name = jstr(s, "name")] {
                        confirm(onProfile ? "Are you sure you want to disconnect " + name + "?" : "Log out of " + name + "?",
                                onProfile ? "What you play in this profile isn't scrobbled any more." : "This logs your Roon Server out, for every app that uses it.",
                                onProfile ? "Disconnect" : "Log out", true, [id] { st().call("serviceSignOut", J{{"id", id}}); });
                    }, {"flat"});
                    gtk_widget_set_name(out, ("service-logout-" + id).c_str());
                    adw_action_row_add_suffix(ADW_ACTION_ROW(acct), out);
                    adw_expander_row_add_row(ADW_EXPANDER_ROW(row), acct);
                    ++inner;
                }
                adw_expander_row_set_enable_expansion(ADW_EXPANDER_ROW(row), inner > 0);
                rows.push_back(row);
            }
            gtk_widget_set_visible(g, n > 0);
        });
    };
    fill(server, "server");
    fill(profile, "profile");
    return page;
}

// ============================================================================================
// About: the Roon Server card (versions, updates, update mode, device info)
// ============================================================================================
// popup_device_update: the update mode as three radio rows.
GtkWidget *updateModeButton()
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "emblem-system-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Update settings");
    gtk_widget_set_name(mb, "updates-mode");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::s);
    struct M {
        const char *mode, *text;
    };
    static const M modes[] = {{"AutoAlways", "Automatically install all updates"},
                              {"AutoCompatible", "Automatically install bugfix and other minor updates"},
                              {"AskAlways", "Ask before downloading any updates"}};
    GtkWidget *first = nullptr;
    std::vector<GtkWidget *> checks;
    for (const M &m : modes) {
        GtkWidget *ck = gtk_check_button_new_with_label(m.text);
        if (first)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(ck), GTK_CHECK_BUTTON(first));
        else
            first = ck;
        gtk_widget_set_name(ck, (std::string("updates-mode-") + m.mode).c_str());
        setMargins(ck, sp::xs, sp::s, sp::xs, sp::s);
        gtk_box_append(GTK_BOX(box), ck);
        checks.push_back(ck);
    }
    auto quiet = std::make_shared<bool>(false);
    for (size_t i = 0; i < checks.size(); ++i) {
        const std::string mode = modes[i].mode;
        on(checks[i], "toggled", [ck = checks[i], mode, quiet] {
            if (!*quiet && gtk_check_button_get_active(GTK_CHECK_BUTTON(ck)))
                st().call("coreSetUpdateMode", J{{"mode", mode}});
        });
    }
    st().watch(mb, "serverSettings", [checks, quiet, mb] {
        JsonObject *u = jobj(setupObj(), "update");
        gtk_widget_set_visible(mb, jbool(u, "supported", true));
        *quiet = true;
        for (size_t i = 0; i < checks.size(); ++i)
            gtk_check_button_set_active(GTK_CHECK_BUTTON(checks[i]), jstr(u, "mode") == modes[i].mode);
        *quiet = false;
    });
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    return mb;
}

} // namespace

// popup_version_device_info: "<label>  -  <value>" lines.
GtkWidget *deviceInfoButton(std::function<std::vector<std::pair<std::string, std::string>>()> rows, std::initializer_list<const char *> props)
{
    GtkWidget *mb = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(mb), "dialog-information-symbolic");
    addClasses(mb, {"flat", "circular"});
    gtk_widget_set_valign(mb, GTK_ALIGN_CENTER);
    gtk_widget_set_tooltip_text(mb, "Device info");
    gtk_widget_set_name(mb, "device-info");
    GtkWidget *pop = gtk_popover_new();
    GtkWidget *box = vbox(sp::xs);
    setMargins(box, sp::m);
    gtk_popover_set_child(GTK_POPOVER(pop), box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(mb), pop);
    st().watchMany(box, props, [box, rows] {
        clearChildren(box);
        gtk_box_append(GTK_BOX(box), label("Device info", {"heading"}));
        for (const auto &r : rows())
            if (!r.second.empty()) {
                GtkWidget *l = label(r.first + "  -  " + r.second);
                gtk_label_set_selectable(GTK_LABEL(l), TRUE);
                gtk_box_append(GTK_BOX(box), l);
            }
    });
    return mb;
}

void serverVersionGroup(GtkWidget *page)
{
    GtkWidget *g = group(page, "Roon Server");
    GtkWidget *hw = actionRow("", "");
    adw_action_row_add_prefix(ADW_ACTION_ROW(hw), gtk_image_new_from_icon_name("network-server-symbolic"));
    adw_action_row_add_suffix(ADW_ACTION_ROW(hw), deviceInfoButton([] {
        JsonObject *srv = jobj(st().propObj("serverSettings"), "server");
        std::vector<std::pair<std::string, std::string>> r;
        r.push_back({"Roon Server version", jstr(st().propObj("updates"), "current").empty() ? st().propStr("coreVersion") : jstr(st().propObj("updates"), "current")});
        if (!jstr(srv, "hardwareModel").empty())
            r.push_back({jstr(srv, "hardwareModel") + " extension version", jstr(srv, "firmwareVersion")});
        r.push_back({"RoonOS version", jstr(srv, "roonOsVersion")});
        r.push_back({"Vendor version", jstr(srv, "vendorVersion")});
        r.push_back({"Hardware Serial number", jstr(srv, "serialNumber")});
        r.push_back({"Hardware Vendor", jstr(srv, "hardwareVendor")});
        r.push_back({"Hardware model", jstr(srv, "hardwareModel")});
        r.push_back({"IP address", jstr(srv, "ipAddress")});
        r.push_back({"OS version", jstr(srv, "osVersion").empty() ? jstr(srv, "platform") : jstr(srv, "osVersion")});
        return r;
    }, {"serverSettings", "updates", "coreVersion"}));
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), hw);
    st().watchMany(hw, {"serverSettings", "coreName"}, [hw] {
        JsonObject *srv = jobj(st().propObj("serverSettings"), "server");
        const std::string name = jstr(srv, "name").empty() ? st().propStr("coreName") : jstr(srv, "name");
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(hw), name.empty() ? "Roon Server" : name.c_str());
        std::string h;
        for (const std::string &p : {jstr(srv, "hardwareVendor"), jstr(srv, "hardwareModel"), jstr(srv, "ipAddress")})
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
    adw_action_row_add_suffix(ADW_ACTION_ROW(update), updateModeButton());
    adw_preferences_group_add(ADW_PREFERENCES_GROUP(g), update);
    GtkWidget *log = adw_expander_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(log), "Read change log");
    adw_preferences_row_set_use_markup(ADW_PREFERENCES_ROW(log), FALSE);
    gtk_widget_set_name(log, "updates-log");
    GtkWidget *logText = gtk_label_new("");
    gtk_label_set_wrap(GTK_LABEL(logText), TRUE);
    gtk_label_set_xalign(GTK_LABEL(logText), 0);
    gtk_label_set_selectable(GTK_LABEL(logText), TRUE);
    setMargins(logText, sp::m);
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
}

GtkWidget *serverTab(const std::string &id)
{
    if (id == "setup")
        return setupPrefs();
    if (id == "arc")
        return arcPrefs();
    if (id == "services")
        return servicesPrefs();
    if (id == "backups")
        return backupsPrefs();
    return libraryPrefs();
}

AdwNavigationPage *serverSubpage(const std::string &name)
{
    if (name == "setup")
        return subpageOf("Setup", setupPrefs());
    if (name == "arc")
        return subpageOf("Roon ARC", arcPrefs());
    if (name == "backups")
        return subpageOf("Backups", backupsPrefs());
    if (name == "library")
        return subpageOf("Library", libraryPrefs());
    if (name == "services")
        return subpageOf("Services", servicesPrefs());
    return librarySubpage(name);
}

// The login chooser's "Configure Roon OS devices" (login.broo:1377) opens the same dialog as Settings > Setup > Find Roon OS.
void openFindRoonOs() { findRoonOs(); }

} // namespace sui
} // namespace loom::gtk
